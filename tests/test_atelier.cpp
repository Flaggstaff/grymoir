// GrymoiR : essais de l'atelier (docs/atelier.md, jalon A1), sans fenêtre.
#include "coloration.h"
#include "theme.h"
#include "vue_ecran.h"
#include "editeur.h"
#include "execution.h"
#include "aide.h"
#include <QToolButton>
#include <QMenu>
#include "fabrication.h"
#include "projet.h"
#include "rapport.h"
#include <QTextEdit>
#include <QPlainTextEdit>
#include <cmath>
#include <memory>
#include <chrono>
#include <thread>
#include <QThread>
#include "transcription.h"
QString texte_avancement(int fait, int total, qint64 passe_ms);   // src/atelier/execution.cpp
#include "voix.h"
#include <QFontMetrics>
#include "relecture.h"
#include "son.h"
#include "micro.h"
#include "video_son.h"
#include <QBuffer>
#include <QClipboard>
#include <QTemporaryFile>
#include <QDir>
#include <QDirIterator>
#include "ecoute.h"
#include <QTextBrowser>
#include <QDialog>
#include <QTimer>
#include "schema.h"
#include "fenetre.h"
#include "reecriture.h"
#include "lien.h"
#include "onglet_ecrans.h"
#include "contenu.h"
#include <QRadioButton>
#include "importation.h"
#include "panneau.h"
#include "secours.h"
#include "recherche.h"
#include "agenda.h"
#include "ligne_temps.h"
#include "apercu.h"
#include "arrangement.h"
#ifdef GRYMOIR_GES
#include "moteur_film.h"
#endif
#include "palette_montage.h"
#include "traduction.h"
#include <QLineEdit>
#include <QSlider>
extern "C" {
#include "morse.h"
#include "texte.h"
}
#include <atomic>
#include <string>
#include <QSettings>
#include <QMessageBox>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QUrl>
#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QTabBar>
#include <QTabWidget>
#include <QRegularExpression>
#include <QMimeData>
#include <QDropEvent>
#include <QTreeWidget>
#include <QTableWidget>
#include <QGroupBox>
#include <QGridLayout>

#include <QAbstractItemView>
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QScrollBar>
#include <QWheelEvent>
#include <QScrollArea>
#include <QCalendarWidget>
#include <QAction>
#include <QDate>
#include <QBoxLayout>
#include <QHeaderView>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QElapsedTimer>
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QMap>
#include <QFileInfo>
#include <QPixmap>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>
#include <QStandardPaths>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QTemporaryDir>
#include <QListWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextLayout>
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <functional>

extern "C" {
#include "compilateur.h"
#include "vm.h"
}

volatile std::sig_atomic_t grym_fermeture_demandee = 0;   // défini par principal.cpp dans l'atelier

static int total = 0, echecs = 0;

// Le guetteur (6 décembre 2026) : sous ctest, sur un Mac, l'essai s'est bloqué deux fois sans rien dire, jusqu'à la limite.
// Chaque vérification note sa ligne ; un fil regarde : rien de neuf pendant quatre minutes, il dit la dernière ligne
// vérifiée et arrête l'essai.
static std::atomic<int> derniere_ligne{0};
static std::atomic<long long> derniere_fois{0};
static long long secondes_ecoulees() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void guetter() {
    derniere_fois = secondes_ecoulees();
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            if (secondes_ecoulees() - derniere_fois.load() >= 240) {
                std::fprintf(stderr, "\nBLOQUÉ : aucune vérification depuis 4 minutes ; la dernière, ligne %d de tests/test_atelier.cpp\n",
                             derniere_ligne.load());
                std::fflush(stderr);
                std::fflush(stdout);
                // GRYM_GUETTEUR_PILES : la pile de chaque fil, par gdb, pour savoir où l'essai attend (mise au point)
                if (qEnvironmentVariableIsSet("GRYM_GUETTEUR_PILES")) {
                    const QByteArray c = "gdb -p " + QByteArray::number(QCoreApplication::applicationPid())
                                         + " -batch -ex 'thread apply all bt 25' 1>&2 2>/dev/null";
                    if (std::system(c.constData()) != 0) std::fprintf(stderr, "(gdb n'a pas pu lire les piles)\n");
                }
                std::_Exit(3);
            }
        }
    }).detach();
}

static void verifier(int ligne, bool ok, const char *quoi) {
    derniere_ligne = ligne;
    derniere_fois = secondes_ecoulees();
    total++;
    if (!ok) {
        echecs++;
        std::printf("ÉCHEC (test ligne %d) : %s\n", ligne, quoi);
    }
}
#define VERIFIER(c) verifier(__LINE__, (c), #c)

// Exécute `source` dans la fenêtre d'exécution, sans écran. À chaque question, `repondre(numero, fenetre)`
// remplit les champs ; il rend faux pour cliquer « Annuler », vrai pour « Envoyer ». Rend le fil affiché.
static QString executer(const QString &source, const std::function<bool(int, QWidget &)> &repondre,
                        QString *etat = nullptr, int arreter_apres_ms = -1) {
    QTemporaryDir dossier;
    const QString chemin = dossier.filePath("essai.grym");
    QFile f(chemin);
    VERIFIER(f.open(QIODevice::WriteOnly));
    f.write(source.toUtf8());
    f.close();
    Execution e(chemin);
    e.demarrer();
    QPushButton *envoyer = nullptr, *annuler = nullptr, *arreter = nullptr;
    for (QPushButton *b : e.findChildren<QPushButton *>()) {
        if (b->text() == "Envoyer") envoyer = b;
        if (b->text() == "Annuler") annuler = b;
        if (b->text() == "Arrêter") arreter = b;
    }
    QLabel *libelle_etat = nullptr;
    for (QLabel *l : e.findChildren<QLabel *>())
        if (l->text() == "En cours…") libelle_etat = l;
    // un changement du chrome fait échouer cet essai, au lieu de planter tout test_atelier
    VERIFIER(envoyer && annuler && arreter && libelle_etat && e.findChild<QTextBrowser *>());
    if (!(envoyer && annuler && arreter && libelle_etat && e.findChild<QTextBrowser *>())) { e.close(); return QString(); }
    QElapsedTimer montre;
    montre.start();
    int numero = 0;
    while (montre.elapsed() < 10000) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (libelle_etat->text().startsWith("Terminé")) break;
        if (arreter_apres_ms >= 0 && montre.elapsed() > arreter_apres_ms && arreter->isEnabled()) arreter->click();
        if (envoyer->isEnabled()) {
            if (repondre(numero++, e)) envoyer->click();
            else annuler->click();
        }
    }
    if (etat) *etat = libelle_etat->text();
    const QString fil = e.findChild<QTextBrowser *>()->toPlainText();
    e.close();
    return fil;
}

// Les champs de saisie actifs de la question en cours, dans l'ordre.
static QList<QLineEdit *> lignes(QWidget &w) {
    QList<QLineEdit *> r;
    for (QLineEdit *l : w.findChildren<QLineEdit *>())
        if (l->isEnabled() && !qobject_cast<QComboBox *>(l->parent())) r << l;
    return r;
}

// La sorte de chaque caractère de `ligne` ; « . » pour aucune couleur, sinon la première lettre de la sorte.
static QString dessin(const QString &ligne, bool compacte = false) {
    static const char lettres[] = "cmntroNad";
    QString r;
    for (int s : Coloration::sortes(ligne, compacte)) r += s < 0 ? QChar('.') : QChar(lettres[s]);
    return r;
}


// Un dossier et ce qu'il contient, sous-dossiers compris (la bibliothèque de Praxis, 26 octobre 2026).
static void copier_arbre(const QString &de, const QString &vers) {
    QDir().mkpath(vers);
    for (const QFileInfo &i : QDir(de).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (i.isDir()) copier_arbre(i.filePath(), vers + "/" + i.fileName());
        else QFile::copy(i.filePath(), vers + "/" + i.fileName());
    }
}

// Praxis et ses données d'essai (21 octobre 2026) : l'application livrée part vide ; l'essai en fait une copie, où les
// données d'essai (tests/praxis/essais.grym) sont branchées avant l'accueil, comme dans test_serveur.c.
static bool copier_praxis_essai(const QString &vers) {
    const QString source = QString(GRYM_SOURCE) + "/projets/Praxis/Nicolas";
    // ni la base du projet, ni ses clés (« Praxis.grymd.clés ») : celles d'un développeur qui a lancé Praxis feraient
    // échouer l'essai sur « Mot de passe faux » (23 octobre 2026)
    for (const QString &n : QDir(source).entryList(QDir::Files))
        if (!n.contains(".grymd") && !n.endsWith(".grymb")) QFile::copy(source + "/" + n, vers + "/" + n);
    for (const QString &sous : {QString("images"), QString("polices")}) {
        QDir().mkpath(vers + "/" + sous);
        for (const QString &n : QDir(source + "/" + sous).entryList(QDir::Files))
            QFile::copy(source + "/" + sous + "/" + n, vers + "/" + sous + "/" + n);
    }
    copier_arbre(source + QString::fromUtf8("/bibliothèques"), vers + QString::fromUtf8("/bibliothèques"));   // « Suisse santé »
    if (!QFile::copy(QString(GRYM_SOURCE) + "/tests/praxis/essais.grym", vers + "/essais.grym")) return false;
    QFile f(vers + "/Praxis.grym");
    if (!f.open(QIODevice::ReadOnly)) return false;
    QString s = QString::fromUtf8(f.readAll());
    f.close();
    const QString u = QString::fromUtf8("Utiliser « actions ».\n");
    const int i = s.indexOf(QString::fromUtf8("Remarque : l'accueil de la maquette"));
    if (!s.contains(u) || i < 0) return false;
    s.insert(i, QString::fromUtf8("Si le nombre de patients conservés est nul, remplir les essais.\n\n"));
    s.replace(u, u + QString::fromUtf8("Utiliser « essais ».\n"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(s.toUtf8());
    return true;
}

// Le film (atelier 1.37, chantier 9) : projets/HyperClap de bout en bout, avec grym-film à côté de l'atelier. Un fichier
// glissé sur le lot y laisse son chemin ; « Ajouter les fichiers » le fait mesurer et le range ; « Lancer le rendu »
// écrit la feuille de rendu et lance grym-film, qui part du dossier du programme : le film arrive dans « Films ».
// Deux rendus de suite : le second s'écrit à côté. Sans GES, ou sans grym-film construit, l'essai est sauté.
#ifdef GRYMOIR_GES
extern "C" void gst_object_unref(void *);
#endif

// Le mode « Arranger » (grammaire 3.118, atelier 1.112) : « Les boutons se déplacent. » laisse la personne changer l'ordre
// des boutons et les passer d'un groupe à l'autre ; le rangement est gardé, « Version d'origine » le défait. Sans la
// phrase, rien ne bouge.
static void essai_des_boutons_mobiles() {
    QTemporaryDir dossier;
    auto attendre = [](const std::function<bool()> &cond, int ms = 20000) {
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < ms && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        return cond();
    };
    const char *ecran =
        "L'écran des essais, « Boutons mobiles d'essai », montre :\n"
        "    un compte (nombre entier), 0 au départ,\n"
        "    côte à côte :\n"
        "        le groupe « Premier » :\n"
        "            un bouton « Un », à la touche « U »,\n"
        "            un bouton « Deux », au clavier « D »,\n"
        "            un bouton « Trois »,\n"
        "        le groupe « Second » :\n"
        "            un bouton « Quatre »,\n"
        "    un bouton « Fermer », qui ferme l'écran.\n\n"
        "Quand on clique sur « Un » dans l'écran des essais :\n    Le compte de l'écran devient le compte de l'écran + 1.\n\n"
        "Quand on clique sur « Deux » dans l'écran des essais :\n    Le compte de l'écran devient le compte de l'écran + 10.\n\n"
        "Quand on clique sur « Trois » dans l'écran des essais :\n    Le compte de l'écran devient le compte de l'écran + 100.\n\n"
        "Quand on clique sur « Quatre » dans l'écran des essais :\n    Le compte de l'écran devient le compte de l'écran + 1000.\n\n"
        "Ouvrir l'écran des essais.\n";
    const QChar sep(0x1f);
    auto ecrire = [&](const QString &nom, bool mobiles) {
        QFile f(dossier.filePath(nom));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write((QString::fromUtf8(mobiles ? "Les boutons se déplacent.\n\n" : "") + QString::fromUtf8(ecran)).toUtf8());
    };
    ecrire("mobiles.grym", true);
    ecrire("figes.grym", false);
    QSettings().remove(QString::fromUtf8("boutons rangés"));
    auto ouvrir = [&](Execution &e) {
        e.resize(1000, 700);
        e.show();
        e.demarrer();
        return attendre([&] {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == "Quatre" && b->isVisible()) return true;
            return false;
        });
    };
    auto bouton = [](Execution &e, const char *t) -> QPushButton * {
        for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == QString::fromUtf8(t) && b->isVisible()) return b;
        return nullptr;
    };
    auto compte = [](Execution &e) -> QString {
        for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->isVisible()) return l->text();
        return QString();
    };
    auto souris = [](QWidget *w, QEvent::Type sorte, const QPoint &global) {
        QMouseEvent ev(sorte, QPointF(w->mapFromGlobal(global)), QPointF(global), Qt::LeftButton,
                       sorte == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(w, &ev);
    };
    auto touche = [](Execution &e, int code, const char *texte) {
        QKeyEvent ev(QEvent::KeyPress, code, Qt::NoModifier, QString::fromUtf8(texte));
        QApplication::sendEvent(&e, &ev);
    };
    auto raccourci_de = [](QPushButton *b) {
        if (b) for (QShortcut *r : b->findChildren<QShortcut *>()) emit r->activated();
    };
    auto echap = [](Execution &e) {
        for (QShortcut *r : e.findChildren<QShortcut *>()) if (r->key() == QKeySequence(Qt::Key_Escape)) { emit r->activated(); break; }
    };
    auto entree = [](Execution &e) -> QPushButton * {
        for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->objectName() == "arranger-ouvrir") return b;
        return nullptr;
    };
    auto rang = [&](std::initializer_list<const char *> l) {
        QStringList r;
        for (const char *x : l) r << QString(QChar(x[0])) + sep + QString::fromUtf8(x + 1);
        return r;
    };
    auto dire = [&](const QStringList &r) { fprintf(stderr, "rangement : %s\n", qPrintable(QStringList(r).join(" | ").replace(sep, ':'))); };
    {
        Execution e(dossier.filePath("mobiles.grym"));
        VERIFIER(ouvrir(e));
        Arrangement *a = e.arrangement_des_boutons();
        VERIFIER(a != nullptr);
        if (!a) return;
        VERIFIER(a->rangement() == rang({"0Un", "0Deux", "0Trois", "1Quatre", "2Fermer"}));
        if (a->rangement() != rang({"0Un", "0Deux", "0Trois", "1Quatre", "2Fermer"})) dire(a->rangement());
        VERIFIER(!a->en_cours() && !a->bandeau()->isVisible());
        // atelier 1.115 : le mode s'annonce à l'écran, par un bouton « Arranger » sur la ligne du titre
        VERIFIER(entree(e) && entree(e)->isVisible() && entree(e)->text() == "Arranger");
        QPushButton *un = bouton(e, "Un"), *trois = bouton(e, "Trois"), *deux = bouton(e, "Deux"), *quatre = bouton(e, "Quatre");
        VERIFIER(un && deux && trois && quatre);
        if (!(un && deux && trois && quatre)) return;
        // en mode « Arranger », un clic ne joue pas le bouton : il se laisse tirer
        a->commencer();
        VERIFIER(a->en_cours() && a->bandeau()->isVisible() && un->property("arranger").toBool());
        souris(un, QEvent::MouseButtonPress, un->mapToGlobal(QPoint(5, 5)));
        souris(un, QEvent::MouseButtonRelease, un->mapToGlobal(QPoint(5, 5)));
        attendre([] { return false; }, 300);
        VERIFIER(compte(e) == "0");
        VERIFIER(a->rangement() == rang({"0Un", "0Deux", "0Trois", "1Quatre", "2Fermer"}));
        // atelier 1.115 : en mode « Arranger », la touche d'un bouton (« à la touche « U » ») et son raccourci (« au
        // clavier « D » ») ne le jouent pas non plus
        touche(e, Qt::Key_U, "u");
        raccourci_de(deux);
        attendre([] { return false; }, 300);
        VERIFIER(compte(e) == "0");
        // le mode s'annonce : tant qu'il est ouvert, le bouton « Arranger » de la ligne du titre s'efface devant le bandeau
        VERIFIER(entree(e) && !entree(e)->isVisible());
        // Échap termine le mode et laisse l'écran ouvert ; « Arranger », revenu, le rouvre
        echap(e);
        attendre([] { return false; }, 200);
        VERIFIER(!a->en_cours() && bouton(e, "Un") == un);
        VERIFIER(entree(e) && entree(e)->isVisible());
        if (entree(e)) entree(e)->click();
        VERIFIER(a->en_cours() && a->bandeau()->isVisible());
        // tirer « Trois » sur la moitié gauche de « Un » : il passe devant
        souris(trois, QEvent::MouseButtonPress, trois->mapToGlobal(QPoint(5, 5)));
        souris(trois, QEvent::MouseMove, un->mapToGlobal(QPoint(4, un->height() / 2)));
        VERIFIER(un->property("cible").toBool());
        souris(trois, QEvent::MouseButtonRelease, un->mapToGlobal(QPoint(4, un->height() / 2)));
        VERIFIER(a->rangement() == rang({"0Trois", "0Un", "0Deux", "1Quatre", "2Fermer"}));
        if (a->rangement() != rang({"0Trois", "0Un", "0Deux", "1Quatre", "2Fermer"})) dire(a->rangement());
        // « Deux » dans le second groupe, après « Quatre »
        attendre([] { return false; }, 200);
        souris(deux, QEvent::MouseButtonPress, deux->mapToGlobal(QPoint(5, 5)));
        souris(deux, QEvent::MouseButtonRelease, quatre->mapToGlobal(QPoint(quatre->width() - 3, quatre->height() / 2)));
        VERIFIER(a->rangement() == rang({"0Trois", "0Un", "1Quatre", "1Deux", "2Fermer"}));
        if (a->rangement() != rang({"0Trois", "0Un", "1Quatre", "1Deux", "2Fermer"})) dire(a->rangement());
        attendre([] { return false; }, 200);
        VERIFIER(trois->x() < un->x() && deux->parentWidget() == quatre->parentWidget() && deux->isVisible());
        // « Terminer » : les boutons refont ce qu'ils faisaient, là où ils sont
        for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->objectName() == "arranger-terminer") b->click();
        VERIFIER(!a->en_cours() && !a->bandeau()->isVisible() && !un->property("arranger").toBool());
        deux->click();
        VERIFIER(attendre([&] { return compte(e) == "10"; }));
        // le mode fermé, la touche et le raccourci rejouent leur bouton (l'écran a été redessiné : les boutons sont neufs)
        touche(e, Qt::Key_U, "u");
        VERIFIER(attendre([&] { return compte(e) == "11"; }));
        raccourci_de(bouton(e, "Deux"));
        VERIFIER(attendre([&] { return compte(e) == "21"; }));
        // l'écran, redessiné après l'événement, garde le rangement
        a = e.arrangement_des_boutons();
        VERIFIER(a && a->rangement() == rang({"0Trois", "0Un", "1Quatre", "1Deux", "2Fermer"}));
        if (QPushButton *f = bouton(e, "Fermer")) f->click();
        attendre([] { return false; }, 300);
    }
    {   // rouvert, l'écran reprend le rangement gardé ; « Version d'origine » le défait et l'oublie
        Execution e(dossier.filePath("mobiles.grym"));
        VERIFIER(ouvrir(e));
        Arrangement *a = e.arrangement_des_boutons();
        VERIFIER(a && a->rangement() == rang({"0Trois", "0Un", "1Quatre", "1Deux", "2Fermer"}));
        if (a) {
            a->commencer();
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->objectName() == "arranger-origine") b->click();
            VERIFIER(a->rangement() == rang({"0Un", "0Deux", "0Trois", "1Quatre", "2Fermer"}));
            if (a->rangement() != rang({"0Un", "0Deux", "0Trois", "1Quatre", "2Fermer"})) dire(a->rangement());
            VERIFIER(QSettings().value(QString::fromUtf8("boutons rangés/Boutons mobiles d'essai")).toStringList().isEmpty());
            a->terminer();
        }
        if (QPushButton *f = bouton(e, "Fermer")) f->click();
        attendre([] { return false; }, 300);
    }
    {   // sans la phrase, aucun bouton n'est mobile : le mode ne s'ouvre pas
        Execution e(dossier.filePath("figes.grym"));
        VERIFIER(ouvrir(e));
        Arrangement *a = e.arrangement_des_boutons();
        VERIFIER(a && a->rangement().isEmpty());
        if (a) { a->commencer(); VERIFIER(!a->en_cours()); }
        VERIFIER(!entree(e) || !entree(e)->isVisible());   // rien à arranger : rien ne l'annonce
        if (QPushButton *f = bouton(e, "Fermer")) f->click();
        attendre([] { return false; }, 300);
    }
    {   // 3.133 : un rangement fait en français vaut en allemand ; la clé est le titre français, les noms aussi, et rien
        // de traduit ne se range dans les réglages
        {
            QFile f(dossier.filePath("allemand.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            QString src = QString::fromUtf8(ecran);
            src.replace(QString::fromUtf8("Ouvrir l'écran des essais.\n"),
                        QString::fromUtf8("Passer l'application en allemand.\nOuvrir l'écran des essais.\n"));
            f.write((QString::fromUtf8("L'application parle français et allemand.\nLes boutons se déplacent.\n"
                                       "En allemand, « Boutons mobiles d'essai » se dit « Bewegliche Testknöpfe ».\n"
                                       "En allemand, « Un » se dit « Eins ».\nEn allemand, « Trois » se dit « Drei ».\n"
                                       "En allemand, « Fermer » se dit « Schliessen ».\n\n") + src).toUtf8());
        }
        const QStringList en_francais = rang({"0Trois", "0Un", "1Quatre", "1Deux", "2Fermer"});
        QSettings().setValue(QString::fromUtf8("boutons rangés/Boutons mobiles d'essai"), en_francais);
        Execution e(dossier.filePath("allemand.grym"));
        VERIFIER(ouvrir(e));
        VERIFIER(bouton(e, "Drei") && bouton(e, "Eins") && !bouton(e, "Un"));
        Arrangement *a = e.arrangement_des_boutons();
        VERIFIER(a && a->rangement() == en_francais);
        if (a && a->rangement() != en_francais) dire(a->rangement());
        if (QPushButton *drei = bouton(e, "Drei"), *eins = bouton(e, "Eins"), *deux = bouton(e, "Deux"), *quatre = bouton(e, "Quatre");
            drei && eins && deux && quatre)
            VERIFIER(drei->x() < eins->x() && deux->parentWidget() == quatre->parentWidget());
        VERIFIER(!QSettings().contains(QString::fromUtf8("boutons rangés/Bewegliche Testknöpfe")));
        // 3.143 : le chrome d'« Arranger » (bouton, bandeau) suit la langue de session
        VERIFIER(entree(e) && entree(e)->text() == "Anordnen");
        if (a) {
            a->commencer();
            bool bandeau = false;
            for (QLabel *l : a->bandeau()->findChildren<QLabel *>())
                if (l->text() == QString::fromUtf8("Ziehen Sie eine Schaltfläche auf eine andere, um sie davor oder in eine Gruppe zu setzen.")) bandeau = true;
            VERIFIER(bandeau);
            for (QPushButton *b : a->bandeau()->findChildren<QPushButton *>()) {
                if (b->objectName() == "arranger-origine") VERIFIER(b->text() == "Originalversion");
                if (b->objectName() == "arranger-terminer") VERIFIER(b->text() == "Fertig");
            }
            // et dans l'autre sens : un rangement fait en allemand se garde sous le titre et les noms français
            QPushButton *drei = bouton(e, "Drei"), *quatre = bouton(e, "Quatre");
            VERIFIER(drei && quatre && a->deplacer(quatre, drei, false));
            VERIFIER(a->rangement() == rang({"0Quatre", "0Trois", "0Un", "1Deux", "2Fermer"}));
            VERIFIER(QSettings().value(QString::fromUtf8("boutons rangés/Boutons mobiles d'essai")).toStringList()
                     == rang({"0Quatre", "0Trois", "0Un", "1Deux", "2Fermer"}));
            VERIFIER(!QSettings().contains(QString::fromUtf8("boutons rangés/Bewegliche Testknöpfe")));
            a->terminer();
        }
        if (QPushButton *f = bouton(e, "Schliessen")) f->click();
        attendre([] { return false; }, 300);
        {   // le même programme en français : le rangement fait en allemand s'y applique
            Execution fr(dossier.filePath("mobiles.grym"));
            VERIFIER(ouvrir(fr));
            Arrangement *b = fr.arrangement_des_boutons();
            VERIFIER(b && b->rangement() == rang({"0Quatre", "0Trois", "0Un", "1Deux", "2Fermer"}));
            VERIFIER(entree(fr) && entree(fr)->text() == "Arranger");
            QPushButton *t = bouton(fr, "Trois"), *u = bouton(fr, "Un"), *q = bouton(fr, "Quatre");
            VERIFIER(t && u && q && q->x() < t->x() && t->x() < u->x());
            if (QPushButton *f = bouton(fr, "Fermer")) f->click();
            attendre([] { return false; }, 300);
        }
        QSettings().remove(QString::fromUtf8("boutons rangés"));
    }
}

static void essai_du_film() {
    // atelier 1.88 (5 décembre 2026) : un outil livré avec l'atelier (grym-film) se trouve à côté de lui ; sous macOS,
    // l'atelier vit dans « X.app/Contents/MacOS » et la construction pose l'outil à côté du paquet « X.app » : il s'y
    // trouve aussi (« La commande « grym-film » est introuvable. », sur le Mac du 5 décembre)
    {
        QTemporaryDir d;
        QDir(d.path()).mkpath("Atelier.app/Contents/MacOS");
        auto poser = [&](const QString &ou) {
            QFile f(d.filePath(ou));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("#!/bin/sh\n");
            f.close();
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        };
        const QString paquet = d.filePath("Atelier.app/Contents/MacOS");
        VERIFIER(outil_livre("grym-film", paquet).isEmpty());                         // nulle part
        poser("grym-film");
        VERIFIER(outil_livre("grym-film", paquet) == d.filePath("grym-film"));        // à côté du paquet
        VERIFIER(outil_livre("grym-film", d.path()) == d.filePath("grym-film"));      // à côté de l'atelier
        poser("Atelier.app/Contents/MacOS/grym-film");
        VERIFIER(outil_livre("grym-film", paquet) == d.filePath("Atelier.app/Contents/MacOS/grym-film"));   // dans le paquet d'abord
        VERIFIER(outil_livre("autre", paquet).isEmpty());
        VERIFIER(outil_livre("../grym-film", paquet).isEmpty());                      // un nom, pas un chemin
    }
#ifdef GRYMOIR_GES
    // les titres dessinés se gardent (4 décembre 2026) : chaque geste du banc remonte le film pour l'aperçu ; un titre
    // déjà dessiné, à la même taille, ne se redessine ni ne se remesure (vingt titres coûtaient deux secondes par geste)
    {
        Film::initialiser();
        auto montage = [](const QString &second) {
            return QString::fromUtf8("{\"app\":\"le-clap\",\"version\":2,\"projet\":{\"nom\":\"essai\",\"format\":\"16:9\",\"cadence\":\"30\",\"medias\":[],"
                                     "\"pistes\":[{\"id\":\"v\",\"genre\":\"principale\",\"plans\":[{\"id\":\"c1\",\"type\":\"carton\",\"duree\":60,\"carton\":{\"texte\":\"Fond\"}}]},"
                                     "{\"id\":\"t\",\"genre\":\"titres\",\"plans\":[{\"id\":\"t1\",\"debut\":0,\"duree\":20,\"texte\":\"Premier\",\"position\":\"tiers\"},"
                                     "{\"id\":\"t2\",\"debut\":30,\"duree\":20,\"texte\":\"%1\",\"position\":\"bas\"}]}]}}").arg(second).toUtf8();
        };
        auto monter = [&](const QString &second, int lignes) {
            Film::Rendu film;
            QString erreur;
            VERIFIER(film.lire(montage(second), QDir::tempPath(), &erreur));
            void *ligne = film.monter(lignes);
            const int rendus = film.bilan().rendus;
            if (ligne) gst_object_unref(ligne);
            return rendus;
        };
        const int avant = Film::titres_dessines();
        VERIFIER(monter("Second", 180) == 3 && Film::titres_dessines() == avant + 2);
        VERIFIER(monter("Second", 180) == 3 && Film::titres_dessines() == avant + 2);    // le même montage : rien à redessiner
        VERIFIER(monter("Deuxième", 180) == 3 && Film::titres_dessines() == avant + 3);  // un texte changé : celui-là seul
        VERIFIER(monter("Deuxième", 360) == 3 && Film::titres_dessines() == avant + 5);  // une autre taille : d'autres images
        VERIFIER(monter("Second", 180) == 3 && Film::titres_dessines() == avant + 5);    // revenu au premier texte : gardé
    }
    if (QFileInfo(QCoreApplication::applicationDirPath() + "/grym-film").isFile()
        || QFileInfo(QCoreApplication::applicationDirPath() + "/grym-film.exe").isFile()) {
        QTemporaryDir dossier;
        for (const QString &f : QDir(QString(GRYM_SOURCE) + "/projets/HyperClap").entryList({"*.grym", "*.png"}))
            VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/projets/HyperClap/" + f, dossier.filePath(f)));
        QDir().mkpath(dossier.filePath("rushes"));
        QImage rouge(320, 180, QImage::Format_RGB32);
        rouge.fill(QColor(220, 20, 20));
        const QString image = QDir::toNativeSeparators(dossier.filePath("rushes/rouge.png"));
        VERIFIER(rouge.save(image));
        qputenv("GRYM_FILM_FERMER", "1");
        Execution e(dossier.filePath("HyperClap.grym"));
        e.resize(1200, 900);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond, int ms = 20000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        // l'écran du dessus seulement : un clic fait par programme traverserait la fenêtre qui couvre les autres
        auto dessus = [&]() -> QWidget * { return QApplication::activeModalWidget() ? QApplication::activeModalWidget() : &e; };
        auto bouton = [&](const QString &texte) -> QPushButton * {
            for (QPushButton *b : dessus()->findChildren<QPushButton *>())
                if (b->text() == texte && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        auto cliquer = [&](const QString &texte) {
            // actif : un écran occupé (la machine travaille) est grisé, et un clic sur lui se perdrait (6 décembre 2026)
            // et la machine à l'écoute (« L'écran attend. ») : un clic qui la devance se garde, mais se perdait si l'écran se
            // redessinait entre-temps (une fois sous ctest, l'écran des réglages et son aperçu, 6 décembre 2026)
            const bool la = attendre([&] {
                QPushButton *b = bouton(texte);
                if (!b || !b->isEnabled()) return false;
                for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) return true;
                return false;
            });
            if (la) bouton(texte)->click();
            return la;
        };
        // un montage neuf : la première zone de texte de l'écran des projets est son nom
        VERIFIER(attendre([&] { return bouton("Nouveau montage") != nullptr; }));
        VERIFIER(Theme::courant().mode() == Theme::Sombre);   // « Les écrans sont sombres. » (3.85) : quel que soit le système
        VERIFIER(Theme::courant().hex("accent").compare("#E5B12E", Qt::CaseInsensitive) == 0);   // le jaune de Le Clap (3.88)
        QLineEdit *nom = nullptr;   // les valeurs de départ arrivent après les boutons : la cadence montre « 30 », le nom est vide
        VERIFIER(attendre([&] {
            bool cadence = false;
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) cadence |= l->isVisible() && l->text() == "30";
            return cadence;
        }));
        for (QLineEdit *l : e.findChildren<QLineEdit *>())
            if (l->isVisible() && !l->isReadOnly() && l->text().isEmpty() && !nom) nom = l;
        VERIFIER(nom != nullptr);
        if (nom) { nom->setText("Essai"); nom->setModified(true); }
        VERIFIER(cliquer("Nouveau montage"));
        VERIFIER(cliquer(QString::fromUtf8("Médiathèque")));
        VERIFIER(attendre([&] { return bouton("Ajouter les fichiers") != nullptr; }));
        QPlainTextEdit *lot = nullptr;
        for (QPlainTextEdit *p : dessus()->findChildren<QPlainTextEdit *>())
            if (p->isVisible() && !p->isReadOnly()) lot = p;
        VERIFIER(lot != nullptr);
        if (lot) {   // le fichier glissé depuis le bureau : son chemin, sur sa ligne
            QMimeData m;
            m.setUrls({ QUrl::fromLocalFile(dossier.filePath("rushes/rouge.png")) });
            const QPoint ou = lot->viewport()->rect().center();
            QDragEnterEvent entre(ou, Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(lot->viewport(), &entre);
            VERIFIER(entre.isAccepted());
            QDropEvent lache(QPointF(ou), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(lot->viewport(), &lache);
            VERIFIER(lot->toPlainText().trimmed() == image);
            VERIFIER(lot->document()->isModified());   // une frappe : la zone part quand on la quitte
        }
        if (QPushButton *b = bouton("Ajouter les fichiers")) b->setFocus();   // quitter la zone, comme le fait le clic d'une souris
        VERIFIER(cliquer("Ajouter les fichiers"));
        // mesuré par grym-film, rangé : sa ligne paraît dans la liste des médias
        QTableWidget *medias = nullptr;
        VERIFIER(attendre([&] {
            for (QTableWidget *t : dessus()->findChildren<QTableWidget *>())
                if (t->isVisible() && t->rowCount() == 1 && t->item(0, 0) && t->item(0, 0)->text() == "rouge.png") medias = t;
            return medias != nullptr;
        }));
        // choisir le média, jusqu'à ce que « Source » s'allume : sur une machine chargée, un choix fait pendant que la machine
        // relit l'écran se perdait (une fois sur un clone neuf, 7 décembre 2026) ; on le refait, une fois par seconde au plus,
        // quand l'écran attend
        QElapsedTimer depuis;
        depuis.start();
        qint64 dernier = -1000;
        VERIFIER(attendre([&] {
            if (QPushButton *b = bouton("Source"); b && b->isEnabled()) return true;
            bool ecoute = false;
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) ecoute = true;
            if (!ecoute || depuis.elapsed() - dernier < 1000) return false;
            dernier = depuis.elapsed();
            for (QTableWidget *t : dessus()->findChildren<QTableWidget *>())
                if (t->isVisible() && t->rowCount() == 1 && t->item(0, 0) && t->item(0, 0)->text() == "rouge.png") {
                    t->selectRow(0);
                    emit t->cellActivated(0, 0);
                }
            return false;
        }));
        // 7 décembre 2026 : l'écran de la source (le moniteur source) ; l'aperçu du film y montre le média seul. La touche
        // « I » marque l'entrée à la tête de lecture (0), qui s'écrit dans sa zone ; « Tout » l'efface ; « Ajouter au
        // montage » pose l'extrait au bout de V1, comme celui de la médiathèque
        VERIFIER(cliquer("Source"));
        VERIFIER(attendre([&] { return bouton("Insérer") != nullptr && bouton(QString::fromUtf8("Écraser")) != nullptr; }));
        VERIFIER(dessus()->findChild<Apercu *>() != nullptr);
        auto zone_entree = [&]() -> QString {   // la première zone en lecture seule : l'entrée choisie
            for (QLineEdit *l : dessus()->findChildren<QLineEdit *>()) if (l->isVisible() && l->isReadOnly()) return l->text();
            return QString("?");
        };
        VERIFIER(zone_entree().isEmpty());
        {
            QKeyEvent i(QEvent::KeyPress, Qt::Key_I, Qt::NoModifier, "i");
            QApplication::sendEvent(&e, &i);
        }
        VERIFIER(attendre([&] { return zone_entree() == "0"; }));
        VERIFIER(cliquer("Tout"));
        VERIFIER(attendre([&] { return zone_entree().isEmpty(); }));
        VERIFIER(cliquer("Ajouter au montage"));
        VERIFIER(attendre([&] {
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->property("message").toString() == "signal" && l->isVisible() && l->text() == QString::fromUtf8("Ajouté au bout de V1.")) return true;
            return false;
        }));
        VERIFIER(cliquer("Fermer"));   // la source fermée, la médiathèque revient
        VERIFIER(attendre([&] { return bouton("Ajouter les fichiers") != nullptr; }));
        VERIFIER(cliquer("Fermer"));   // la médiathèque fermée, l'écran du montage revient
        {   // 3.91 : l'image posée sur V1, la ligne de temps écrit le nom de sa piste, pas son rang
            LigneDeTemps *lt = nullptr;
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(0).isNull(); }));
            if (lt) VERIFIER(lt->nom_de_piste(3) == QString::fromUtf8("V1 Vidéo"));
            // grammaire 3.136, atelier 1.131 : le plan se dessine d'après son fichier ; l'image rouge se voit sur V1
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->dessin(0) == "image"; }, 60000));
            if (lt && lt->dessin(0) == "image") {
                const QImage vue = lt->grab().toImage();
                const QColor c = vue.pixelColor(lt->place(0).center().x(), lt->place(0).bottom() - 5);
                VERIFIER(c.red() > 150 && c.green() < 90 && c.blue() < 90);
            } else if (lt) fprintf(stderr, "dessin de l'image : « %s »\n", qPrintable(lt->dessin(0)));
            // atelier 1.88 : une zone sur plusieurs lignes se voit, bordée comme une zone d'une ligne (le dépôt de fichiers
            // ne se voyait pas sur le fond sombre)
            {
                QPlainTextEdit *zone = nullptr;
                for (QPlainTextEdit *p2 : dessus()->findChildren<QPlainTextEdit *>()) if (p2->isVisible() && !p2->isReadOnly()) zone = p2;
                VERIFIER(zone && zone->property("role").toString() == "zone");
                if (zone) {
                    const QImage vue = zone->grab().toImage();
                    const QColor bord = vue.pixelColor(vue.width() / 2, 0), dedans = vue.pixelColor(vue.width() / 2, vue.height() / 2);
                    VERIFIER(qAbs(bord.lightness() - dedans.lightness()) >= 20);
                    if (qAbs(bord.lightness() - dedans.lightness()) < 20) fprintf(stderr, "zone : bord %d, dedans %d\n", bord.lightness(), dedans.lightness());
                }
            }
            // 3.109 : toutes les pistes du montage sont dessinées et nommées, même vides (une seule porte un plan)
            if (lt) {
                VERIFIER(lt->pistes() == 5);
                VERIFIER(lt->nom_de_piste(5).startsWith("A2"));
                VERIFIER(lt->nom_de_piste(1) != "1" && lt->nom_de_piste(4).startsWith("A1"));
                if (lt->pistes() != 5) fprintf(stderr, "pistes : %d (%s)\n", lt->pistes(), qPrintable(lt->nom_de_piste(5)));
            }
            // atelier 1.76 : un écran qui porte une ligne de temps est un banc ; il prend toute la largeur de la fenêtre,
            // sans la colonne de lecture des autres écrans, et la fenêtre s'agrandit à tout l'écran
            if (lt) {
                VERIFIER(e.isMaximized());
                QWidget *cadre = lt->parentWidget();
                while (cadre && !qobject_cast<QScrollArea *>(cadre)) cadre = cadre->parentWidget();
                VERIFIER(cadre != nullptr);
                if (cadre) VERIFIER(attendre([&] { return cadre->width() >= e.width() - 120; }, 3000));
                if (cadre && cadre->width() < e.width() - 120) fprintf(stderr, "banc : %d sur %d\n", cadre->width(), e.width());
            }
        }
        {   // Les réglages du plan choisi (4 décembre 2026) : l'écran s'ouvre sur ce que le plan porte, « Appliquer »
            // l'écrit, et le rouvrir le montre. Les zones de saisie, dans l'ordre de l'écran : vitesse, volume, lumière…
            LigneDeTemps *lt = e.findChild<LigneDeTemps *>();
            // 6 décembre 2026 : tant que rien n'est choisi dans la ligne de temps, les boutons du plan choisi sont grisés ;
            // « Couper », qui tranche V1 sous la tête, reste actif. Un plan cliqué les rend.
            auto etat = [&](const char *libelle) -> int {   // 1 actif, 0 grisé, −1 introuvable
                for (QPushButton *b : dessus()->findChildren<QPushButton *>())
                    if (b->isVisible() && b->text() == QString::fromUtf8(libelle)) return b->isEnabled() ? 1 : 0;
                return -1;
            };
            VERIFIER(etat("Réglages") == 0 && etat("Dupliquer") == 0 && etat("Lier") == 0 && etat("Enlever") == 0);
            VERIFIER(etat("Couper") == 1 && etat("Titre") == 1);
            if (lt) {
                const QPoint ou = lt->place(0).center();
                QMouseEvent appui(QEvent::MouseButtonPress, QPointF(ou), QPointF(lt->mapToGlobal(ou)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent relache(QEvent::MouseButtonRelease, QPointF(ou), QPointF(lt->mapToGlobal(ou)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(lt, &appui);
                QApplication::sendEvent(lt, &relache);
            }
            VERIFIER(attendre([&] { return etat("Réglages") == 1 && etat("Dupliquer") == 1 && etat("Lier") == 1 && etat("Enlever") == 1; }, 10000));
            // grammaire 3.124, atelier 1.118 : les poignées de fondu. L'image posée sur V1 porte deux poignées rondes, à 2 points
            // de son haut, l'entrée à gauche et la sortie à droite ; sans fondu, elles sont aux deux bords. Tirer celle
            // d'entrée vers la droite envoie « Quand on fond un plan » : la règle de L'HyperClap écrit l'ouverture au noir,
            // que la ligne de temps relit. Un double clic sur la poignée remet le fondu à 0.
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->poignee(0, false).isNull(); }, 10000));
            if (lt && !lt->poignee(0, false).isNull()) {
                auto souris = [&](QEvent::Type sorte, QPoint ou) {
                    QMouseEvent ev(sorte, QPointF(ou), QPointF(lt->mapToGlobal(ou)), sorte == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                                   sorte == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(lt, &ev);
                };
                const QRect plan = lt->place(0);
                const QRect entree = lt->poignee(0, false), sortie = lt->poignee(0, true);
                VERIFIER(lt->fondu(0, false) == 0 && lt->fondu(0, true) == 0);
                VERIFIER(entree == QRect(plan.left(), plan.top() + 2, 13, 13));
                VERIFIER(sortie == QRect(plan.left() + plan.width() - 13, plan.top() + 2, 13, 13));
                if (entree != QRect(plan.left(), plan.top() + 2, 13, 13))
                    fprintf(stderr, "poignée : %d,%d %dx%d dans %d,%d %dx%d\n", entree.x(), entree.y(), entree.width(), entree.height(),
                            plan.x(), plan.y(), plan.width(), plan.height());
                // la machine a répondu au geste d'avant : la ligne de temps reçoit de nouveau la souris
                auto prete = [&] { return attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled(); }, 10000); };
                // un simple clic sur la poignée, sans bouger : rien ne change
                VERIFIER(prete());
                souris(QEvent::MouseButtonPress, entree.center());
                souris(QEvent::MouseButtonRelease, entree.center());
                VERIFIER(prete() && lt->fondu(0, false) == 0);
                // tirée de 40 points vers la droite : autant d'images qu'en comptent 40 points à cette échelle
                const int tire = 40;
                const int attendu = (int)std::lround(tire / lt->pixels_par_image());
                VERIFIER(attendu > 0 && attendu < 100);
                const QPoint de = entree.center(), a = de + QPoint(tire, 0);
                souris(QEvent::MouseButtonPress, de);
                souris(QEvent::MouseMove, de + QPoint(tire / 2, 0));
                souris(QEvent::MouseMove, a);
                // pendant le geste, la poignée suit : son centre est au bout du fondu en cours
                VERIFIER(lt->poignee(0, false).left() == plan.left() + (int)(attendu * lt->pixels_par_image()) - 7);
                VERIFIER(lt->fondu(0, false) == 0);   // rien n'est écrit avant le lâcher
                souris(QEvent::MouseButtonRelease, a);
                const bool fondu = attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(0, false) == attendu; }, 10000);
                VERIFIER(fondu);
                if (!fondu && lt) fprintf(stderr, "fondu : %d au lieu de %d (échelle %g)\n", lt->fondu(0, false), attendu, lt->pixels_par_image());
                if (lt) {
                    VERIFIER(lt->fondu(0, true) == 0);
                    VERIFIER(lt->poignee(0, false).left() == lt->place(0).left() + (int)(attendu * lt->pixels_par_image()) - 7);
                    VERIFIER(lt->choisi() == 0);   // le geste choisit le plan
                    // le double clic : l'événement de double clic de Qt, sur la poignée là où elle est à présent
                    VERIFIER(prete());
                    const QPoint sur = lt->poignee(0, false).center();
                    souris(QEvent::MouseButtonPress, sur);
                    souris(QEvent::MouseButtonRelease, sur);
                    VERIFIER(prete());
                    souris(QEvent::MouseButtonDblClick, sur);
                    souris(QEvent::MouseButtonRelease, sur);
                    VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(0, false) == 0; }, 10000));
                    if (lt) VERIFIER(lt->poignee(0, false).left() == lt->place(0).left());
                }
                VERIFIER(attendre([&] { return etat("Réglages") == 1; }, 10000));   // le plan reste choisi pour la suite
            }
            auto zones = [&]() {
                QVector<QLineEdit *> v;
                for (QLineEdit *l : dessus()->findChildren<QLineEdit *>()) if (l->isVisible() && !l->isReadOnly()) v << l;
                return v;
            };
            auto textes = [&]() { QStringList t; for (QLineEdit *l : zones()) t << l->text(); return t; };
            VERIFIER(cliquer(QString::fromUtf8("Réglages")));
            const bool ouvert = attendre([&] { return bouton("Appliquer") != nullptr && textes().contains("#00b140"); });
            VERIFIER(ouvert);
            if (ouvert) {
                const QStringList t = textes();
                VERIFIER(t.size() == 22);   // 3.141 : la tête de lecture de l'aperçu, la dernière ; 3.151 : l'opacité des clés avant elle
                // film 0.12 : la transition avec le plan d'avant, son menu (les noms de Le Clap) et sa durée en secondes
                auto menu_genre = [&]() -> QComboBox * {   // à chercher chaque fois : l'écran se redessine après un refus
                    for (QComboBox *c : dessus()->findChildren<QComboBox *>())
                        if (c->isVisible() && c->findText(QString::fromUtf8("Glissement")) >= 0) return c;
                    return nullptr;
                };
                QComboBox *genre = menu_genre();
                VERIFIER(genre != nullptr && genre->findText(QString::fromUtf8("Flou")) >= 0 && genre->currentText() == "Aucune");
                if (t.size() == 22) {
                    VERIFIER(t[0] == "1");        // la vitesse du plan, zone liée
                    VERIFIER(t[5] == "1");        // la durée d'une transition : une seconde, comme Le Clap au premier choix
                    VERIFIER(t[6] == "0");        // la lumière : rien de réglé
                    VERIFIER(t[10] == "1");       // le grossissement
                    VERIFIER(t[18] == "0,35");    // la tolérance du fond vert, celle de Le Clap
                }
                // le premier plan de V1 n'a pas de plan d'avant : « Glissement » est refusé, et l'écran reste ouvert
                if (genre) {
                    { const int i = genre->findText(QString::fromUtf8("Glissement")); genre->setCurrentIndex(i); emit genre->activated(i); }   // un choix de l'utilisateur, pas un réglage du programme
                    // la machine reçoit le choix, l'écran grisé le temps qu'elle le prenne : la souris attend le bouton
                    VERIFIER(attendre([&] { QPushButton *b = bouton("Appliquer"); return b && b->isEnabled(); }));
                    if (QPushButton *b = bouton("Appliquer")) { b->setFocus(); b->click(); }
                    auto dit = [&](const char *quoi) {
                        for (QLabel *l : dessus()->findChildren<QLabel *>()) if (l->isVisible() && l->text().contains(QString::fromUtf8(quoi))) return true;
                        return false;
                    };
                    VERIFIER(attendre([&] { return dit("Choisis le 2e plan de V1"); }, 10000));
                    // l'écran se redessine après le refus : le bouton revient, actif, quand la machine attend de nouveau
                    VERIFIER(attendre([&] { QPushButton *b = bouton("Appliquer"); return b && b->isEnabled(); }));
                    genre = menu_genre();
                    VERIFIER(genre != nullptr);
                    if (genre) { const int i = genre->findText("Aucune"); genre->setCurrentIndex(i); emit genre->activated(i); }
                    VERIFIER(attendre([&] { QPushButton *b = bouton("Appliquer"); return b && b->isEnabled(); }));
                }
                {
                    const auto z = zones();
                    VERIFIER(z.size() == 22);
                    if (z.size() != 22) fprintf(stderr, "réglages après le refus : %d zones\n", (int)z.size());
                    if (z.size() == 22) {
                        z[6]->setFocus();
                        z[6]->setText("0,3");
                        z[6]->setModified(true);
                    }
                }
                // le clic d'une souris : le bouton prend le focus, la zone part la première, le clic suit
                if (QPushButton *b = bouton("Appliquer")) { b->setFocus(); b->click(); }
                VERIFIER(attendre([&] { return bouton("Film") != nullptr; }));   // l'écran du montage revient
                VERIFIER(cliquer(QString::fromUtf8("Réglages")));
                VERIFIER(attendre([&] { return bouton("Appliquer") != nullptr && textes().size() == 22 && textes()[6] == "0,3"; }));
                // 3.141 : les réglages sont des curseurs, aux bornes et aux pas de Le Clap ; celui de la lumière, tiré à 0,4
                {
                    QSlider *lum = nullptr;
                    int curseurs = 0;
                    for (QSlider *g : dessus()->findChildren<QSlider *>("curseur"))
                        if (g->isVisible()) { curseurs++; if (g->accessibleName() == QString::fromUtf8("Lumière")) lum = g; }
                    VERIFIER(curseurs == 20 && lum && lum->maximum() == 120 && lum->value() == 90);
                    if (lum) {
                        lum->setSliderDown(true);
                        lum->setValue(100);
                        lum->setSliderDown(false);
                        VERIFIER(textes().value(6) == "0,4");
                        VERIFIER(attendre([&] { QPushButton *b = bouton("Appliquer"); return b && b->isEnabled(); }));
                        if (QPushButton *b = bouton("Appliquer")) { b->setFocus(); b->click(); }
                        VERIFIER(attendre([&] { return bouton("Film") != nullptr; }));
                        VERIFIER(cliquer(QString::fromUtf8("Réglages")));
                        VERIFIER(attendre([&] { return bouton("Appliquer") != nullptr && textes().size() == 22 && textes()[6] == "0,4"; }));
                        // 3.141 : « Essayer » applique sans fermer ; l'aperçu de l'écran montre le plan, à son début
                        VERIFIER(textes().value(21) == "0");   // le premier plan commence à 0
                        if (Apercu *ar = dessus()->findChild<Apercu *>(); ar && ar->moteur())   // l'aperçu seul, sans ligne de temps
                            VERIFIER(attendre([&] { return ar->du_film() && ar->plans_rendus() >= 1; }));
                        VERIFIER(dessus()->findChild<Apercu *>() != nullptr);
                        if (QSlider *l2 = [&]() -> QSlider * { for (QSlider *g : dessus()->findChildren<QSlider *>("curseur")) if (g->accessibleName() == QString::fromUtf8("Lumière")) return g; return nullptr; }()) {
                            l2->setValue(110);   // au clavier : la zone part aussitôt
                            VERIFIER(textes().value(6) == "0,5");
                            VERIFIER(attendre([&] { QPushButton *b = bouton("Essayer"); return b && b->isEnabled(); }));
                            if (QPushButton *b = bouton("Essayer")) { b->setFocus(); b->click(); }
                            VERIFIER(attendre([&] { QPushButton *b = bouton("Appliquer"); return b && b->isEnabled() && textes().value(6) == "0,5"; }));
                            VERIFIER(bouton("Film") == nullptr);   // l'écran des réglages reste ouvert
                            VERIFIER(cliquer("Fermer"));
                            VERIFIER(attendre([&] { return bouton("Film") != nullptr; }));
                            VERIFIER(cliquer(QString::fromUtf8("Réglages")));
                            VERIFIER(attendre([&] { return bouton("Appliquer") != nullptr && textes().size() == 22 && textes()[6] == "0,5"; }));
                        }
                    }
                }
                // 3.151 : une image clé, posée à la tête de lecture (le début du plan) ; la ligne de temps en montre le losange
                VERIFIER(cliquer(QString::fromUtf8("Poser une clé")));
                VERIFIER(attendre([&] {
                    for (QLabel *l : dessus()->findChildren<QLabel *>()) if (l->isVisible() && l->text() == QString::fromUtf8("Clé posée : Position X à 0,5.")) return true;
                    return false;
                }));
                VERIFIER(cliquer("Fermer"));
                // l'écran des réglages parti pour de bon : grisé pendant que la machine le ferme, son bouton « Appliquer » se
                // voit encore (bouton() ne prend qu'un bouton actif), et ses zones avec lui
                VERIFIER(attendre([&] {
                    for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == "Appliquer" && b->isVisible()) return false;
                    return bouton("Film") != nullptr;
                }));
                VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->cles_de(0) == QList<int>({0}) && !lt->losange(0, 0).isNull(); }));
            }
            // Écrire : le texte, puis « Titre » ; un second plan paraît, sur la première piste des titres. La zone se cherche
            // quand la machine écoute : l'écran redessiné après un geste remplace ses zones (7 décembre 2026)
            VERIFIER(attendre([&] {
                QPushButton *b = bouton("Titre");
                if (!b || !b->isEnabled()) return false;
                for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) return true;
                return false;
            }));
            QLineEdit *ecrit = nullptr;
            for (QLineEdit *l : zones()) if (l->text().isEmpty() && !ecrit) ecrit = l;
            VERIFIER(ecrit != nullptr);
            if (ecrit && lt) {
                ecrit->setFocus();
                ecrit->setText("Bonjour");
                ecrit->setModified(true);
                if (QPushButton *b = bouton("Titre")) { b->setFocus(); b->click(); }
                VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(1).isNull(); }));
                if (lt) VERIFIER(lt->textes_de(0) == QStringList{"Bonjour"} || lt->textes_de(1) == QStringList{"Bonjour"});
            }
            // film 0.13 : les animations du titre, dans l'écran de son texte (les menus « Entrée » et « Sortie » de Le Clap et
            // la durée) ; un titre neuf, sans fondu : « Aucune », 0,6 seconde. Une durée de 4 secondes est refusée.
            if (lt) {
                const int rang_titre = lt->textes_de(0) == QStringList{"Bonjour"} ? 0 : 1;
                emit lt->choisir(rang_titre);
                VERIFIER(attendre([&] { QPushButton *b = bouton(QString::fromUtf8("Réglages")); return b && b->isEnabled(); }));
                VERIFIER(cliquer(QString::fromUtf8("Réglages")));
                auto menus = [&]() {
                    QList<QComboBox *> m;
                    for (QComboBox *c : dessus()->findChildren<QComboBox *>())
                        if (c->isVisible() && c->findText(QString::fromUtf8("Machine à écrire")) >= 0) m << c;
                    return m;
                };
                auto duree = [&]() -> QLineEdit * {
                    for (QLineEdit *l : zones()) if (l->text() == "0,6" || l->text() == "0,8" || l->text() == "4") return l;
                    return nullptr;
                };
                const bool ouvert = attendre([&] { return bouton("Enregistrer") != nullptr && menus().size() == 2 && duree() != nullptr; });
                VERIFIER(ouvert);
                if (ouvert) {
                    VERIFIER(menus()[0]->currentText() == "Aucune" && menus()[1]->currentText() == "Aucune" && duree()->text() == "0,6");
                    auto choisir = [&](int k, const char *nom) {
                        QComboBox *m = menus().value(k);
                        if (!m) return;
                        const int i = m->findText(QString::fromUtf8(nom));
                        m->setCurrentIndex(i);
                        emit m->activated(i);   // un choix de l'utilisateur
                        attendre([&] { QPushButton *b = bouton("Enregistrer"); return b && b->isEnabled(); });
                    };
                    choisir(0, "Zoom");
                    choisir(1, "Machine à écrire");
                    auto taper = [&](const char *v) {
                        if (QLineEdit *l = duree()) { l->setFocus(); l->setText(v); l->setModified(true); }
                    };
                    taper("4");
                    if (QPushButton *b = bouton("Enregistrer")) { b->setFocus(); b->click(); }
                    auto dit = [&](const char *quoi) {
                        for (QLabel *l : dessus()->findChildren<QLabel *>()) if (l->isVisible() && l->text().contains(QString::fromUtf8(quoi))) return true;
                        return false;
                    };
                    VERIFIER(attendre([&] { return dit("va de 0,1 à 3"); }, 10000));
                    VERIFIER(attendre([&] { QPushButton *b = bouton("Enregistrer"); return b && b->isEnabled() && duree() != nullptr; }));
                    taper("0,8");
                    if (QPushButton *b = bouton("Enregistrer")) { b->setFocus(); b->click(); }
                    VERIFIER(attendre([&] { return bouton("Film") != nullptr; }));   // l'écran du montage revient
                    emit lt->choisir(rang_titre);
                    VERIFIER(attendre([&] { QPushButton *b = bouton(QString::fromUtf8("Réglages")); return b && b->isEnabled(); }));
                    VERIFIER(cliquer(QString::fromUtf8("Réglages")));
                    VERIFIER(attendre([&] { return menus().size() == 2 && menus()[0]->currentText() == "Zoom"
                                                   && menus()[1]->currentText() == QString::fromUtf8("Machine à écrire") && duree() && duree()->text() == "0,8"; }));
                    VERIFIER(cliquer("Fermer"));
                    VERIFIER(attendre([&] { return bouton("Film") != nullptr; }));
                }
                lt = e.findChild<LigneDeTemps *>();
                // 6 décembre 2026 : « Sous-titrer » ; le plan choisi est une image, qui n'a pas de parole
                if (lt) {
                    emit lt->choisir(1 - rang_titre);
                    VERIFIER(attendre([&] { QPushButton *b = bouton("Sous-titrer"); return b && b->isEnabled(); }));
                    if (QPushButton *b = bouton("Sous-titrer")) { b->setFocus(); b->click(); }
                    VERIFIER(attendre([&] {
                        for (QLabel *l : dessus()->findChildren<QLabel *>())
                            if (l->isVisible() && l->text().contains(QString::fromUtf8("Une image n'a pas de parole à sous-titrer."))) return true;
                        return false;
                    }, 10000));
                    lt = e.findChild<LigneDeTemps *>();
                }
                // 3.146 (7 décembre 2026) : les rognages. La touche « U » choisit l'outil Slide ; « V » revient à la
                // sélection. Alt tenue en glissant l'image demande un slip, que la règle refuse : la touche arrive bien
                if (lt) {
                    auto outil = [&]() -> QString {   // quatre valeurs : des boutons radio (§ 22.7)
                        for (QRadioButton *b : dessus()->findChildren<QRadioButton *>())
                            if (b->isVisible() && b->isChecked() && QStringList{QString::fromUtf8("Sélection"), "Roll", "Slip", "Slide"}.contains(b->text())) return b->text();
                        return QString();
                    };
                    VERIFIER(outil() == QString::fromUtf8("Sélection"));
                    {
                        QKeyEvent u(QEvent::KeyPress, Qt::Key_U, Qt::NoModifier, "u");
                        QApplication::sendEvent(&e, &u);
                    }
                    VERIFIER(attendre([&] { return outil() == "Slide"; }));
                    {
                        QKeyEvent v(QEvent::KeyPress, Qt::Key_V, Qt::NoModifier, "v");
                        QApplication::sendEvent(&e, &v);
                    }
                    VERIFIER(attendre([&] { return outil() == QString::fromUtf8("Sélection"); }));
                    VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled() && !lt->place(1 - rang_titre).isNull(); }));
                    if (lt) {
                        const QRect r = lt->place(1 - rang_titre);
                        const QPoint de = r.center(), a = r.center() + QPoint(30, 0);
                        for (auto [sorte, ou] : { std::pair{QEvent::MouseButtonPress, de}, std::pair{QEvent::MouseMove, (de + a) / 2},
                                                   std::pair{QEvent::MouseMove, a}, std::pair{QEvent::MouseButtonRelease, a} }) {
                            QMouseEvent m(sorte, QPointF(ou), lt->mapToGlobal(QPointF(ou)), sorte == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                                          sorte == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::AltModifier);
                            QApplication::sendEvent(lt, &m);
                        }
                    }
                    VERIFIER(attendre([&] {
                        for (QLabel *l : dessus()->findChildren<QLabel *>())
                            if (l->isVisible() && l->text().contains(QString::fromUtf8("Seule une vidéo ou un son a un contenu à faire glisser."))) return true;
                        return false;
                    }, 10000));
                    lt = e.findChild<LigneDeTemps *>();
                }
            }
            // l'aperçu du banc est celui du film (3.100) : il a reçu le montage entier, l'image et son titre
            if (Apercu *ap = e.findChild<Apercu *>(); ap && ap->moteur()) {
                VERIFIER(attendre([&] { return ap->du_film() && ap->plans_rendus() == 2; }));
                VERIFIER(ap->fichiers_introuvables() == 0);
                // atelier 1.103 : la capture de Le Clap ; l'image du montage sous la tête, rendue en 1080 lignes, s'écrit en
                // PNG dans le dossier des images (ici celui de l'essai), sous le nom du montage et le temps de la tête ;
                // l'écran le signale
                {
                    qputenv("GRYM_DOSSIER_CAPTURES", dossier.path().toUtf8());
                    const QString ecrit = ap->capturer();
                    VERIFIER(!ecrit.isEmpty() && QFileInfo(ecrit).isFile());
                    VERIFIER(QFileInfo(ecrit).absolutePath() == QFileInfo(dossier.path()).absoluteFilePath() && QFileInfo(ecrit).fileName().startsWith("Essai-"));
                    const QImage prise(ecrit);
                    VERIFIER(prise.height() == 1080 && prise.width() == 1920);
                    if (!prise.isNull()) {
                        const QColor c = prise.pixelColor(prise.width() / 2, prise.height() / 4 + prise.height() / 8);
                        VERIFIER(c.red() > 150 && c.blue() < 90);
                    }
                    bool dit = false;
                    for (QLabel *l : e.findChildren<QLabel *>()) dit = dit || (l->isVisible() && l->text().contains(QString::fromUtf8("Image capturée en 1920 × 1080")));
                    VERIFIER(dit);
                    VERIFIER(ap->capturer() != ecrit);   // au même instant : un autre nom, rien n'est écrasé
                    qunsetenv("GRYM_DOSSIER_CAPTURES");
                }
                // atelier 1.100 : l'aperçu en plein écran, la touche F de Le Clap ; l'image du film y remplit l'écran, sur
                // fond noir ; F ou Échap en sort
                VERIFIER(!ap->en_plein_ecran());
                auto touche = [&](QWidget *vers, int t, const QString &texte) {
                    QKeyEvent appui(QEvent::KeyPress, t, Qt::NoModifier, texte);
                    QApplication::sendEvent(vers, &appui);
                };
                // atelier 1.136 : J recule d'une seconde, K met en pause (la lecture de Le Clap n'a pas ces touches)
                if (QPushButton *ailleurs = bouton("Couper"); ailleurs && ap->position() >= 0) {
                    ap->aller_a(45);
                    ailleurs->setFocus();
                    touche(ailleurs, Qt::Key_J, "j");
                    VERIFIER(ap->position() == 15 && !ap->en_lecture());
                    touche(ailleurs, Qt::Key_J, "j");
                    VERIFIER(ap->position() == 0);
                    ap->lire();
                    VERIFIER(ap->en_lecture());
                    touche(ailleurs, Qt::Key_K, "k");
                    VERIFIER(!ap->en_lecture());
                    ap->aller_a(0);
                }
                if (QPushButton *ailleurs = bouton("Couper")) {
                    ailleurs->setFocus();
                    touche(ailleurs, Qt::Key_F, "f");
                    VERIFIER(attendre([&] { return ap->en_plein_ecran(); }, 3000));
                    QWidget *plein = nullptr;
                    for (QWidget *w : QApplication::topLevelWidgets()) if (w->objectName() == "apercu-plein" && w->isVisible()) plein = w;
                    VERIFIER(plein != nullptr);
                    if (plein) {
                        VERIFIER(plein->isFullScreen());
                        // l'image rouge du montage, au plus grand : au quart de l'écran (le titre est écrit plus bas)
                        auto rouge_au_quart = [&]() {
                            const QImage vue = plein->grab().toImage();
                            const QColor c = vue.pixelColor(vue.width() / 2, vue.height() / 4 + vue.height() / 8);
                            return c.red() > 150 && c.blue() < 90;
                        };
                        VERIFIER(attendre(rouge_au_quart, 5000));
                        VERIFIER(e.windowTitle() != QString::fromUtf8("L'HyperClap"));   // le banc, pas l'accueil
                        touche(plein, Qt::Key_Escape, QString());
                        VERIFIER(attendre([&] { Apercu *x = e.findChild<Apercu *>(); return x && !x->en_plein_ecran(); }, 3000));
                        attendre([] { return false; }, 300);
                        VERIFIER(bouton("Couper") != nullptr);   // Échap a quitté le plein écran, pas le banc
                    }
                    // par son bouton aussi ; l'écran a pu se redessiner : l'aperçu d'à présent
                    if (Apercu *apres = e.findChild<Apercu *>()) {
                        apres->plein_ecran(true);
                        VERIFIER(apres->en_plein_ecran());
                        apres->plein_ecran(false);
                        VERIFIER(!apres->en_plein_ecran());
                    }
                }
            }
            // 3.106 : l'onglet de la tête coupe. La règle cliquée au tiers de l'image de V1 y mène la tête ; l'onglet,
            // marqué de ciseaux, cliqué sans glisser, fait le clic de « Couper » : un plan de plus
            lt = e.findChild<LigneDeTemps *>();
            if (lt) {
                VERIFIER(lt->coupe_permise());
                auto souris = [&](QEvent::Type sorte, QPoint ou) {
                    QMouseEvent ev(sorte, QPointF(ou), QPointF(lt->mapToGlobal(ou)), Qt::LeftButton,
                                   sorte == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(lt, &ev);
                };
                int v1 = -1;
                for (int r = 0; r < 2; r++) if (lt->textes_de(r) != QStringList{"Bonjour"}) v1 = r;
                const QRect image = v1 >= 0 ? lt->place(v1) : QRect();
                VERIFIER(!image.isNull());
                const QPoint dans_la_regle(image.left() + image.width() / 3, 8);
                souris(QEvent::MouseButtonPress, dans_la_regle);
                souris(QEvent::MouseButtonRelease, dans_la_regle);
                VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->tete() > 0 && !lt->onglet().isNull(); }));
                if (lt && !lt->onglet().isNull()) {
                    VERIFIER(lt->place(2).isNull());
                    const QPoint sur_l_onglet = lt->onglet().center();
                    souris(QEvent::MouseButtonPress, sur_l_onglet);
                    souris(QEvent::MouseButtonRelease, sur_l_onglet);
                    VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(2).isNull(); }));
                }
            }
            // atelier 1.82 : la molette seule grossit ou réduit la ligne de temps, autour de la souris (l'image sous elle ne
            // bouge pas) ; avec Maj, elle laisse défiler
            lt = e.findChild<LigneDeTemps *>();
            if (lt && !lt->place(0).isNull()) {
                QWidget *cadre = lt->parentWidget();
                while (cadre && !qobject_cast<QScrollArea *>(cadre)) cadre = cadre->parentWidget();
                auto *defile = qobject_cast<QScrollArea *>(cadre);
                VERIFIER(defile != nullptr);
                auto molette = [&](QPoint ou, int cran, Qt::KeyboardModifiers m) {
                    QWheelEvent w(QPointF(ou), QPointF(lt->mapToGlobal(ou)), QPoint(), QPoint(0, cran), Qt::NoButton, m, Qt::NoScrollPhase, false);
                    QApplication::sendEvent(lt, &w);
                    attendre([] { return false; }, 200);
                };
                if (defile) {
                    e.showNormal();   // une fenêtre étroite : le montage grossi dépassera le cadre, quel que soit l'écran de l'essai
                    e.resize(900, 800);
                    attendre([] { return false; }, 300);
                    const double avant = lt->echelle();
                    const int y = lt->place(0).bottom() - 4;
                    auto fin_du_plan = [&]() { return QPoint(lt->place(0).right(), y); };
                    // huit crans : le montage dépasse le cadre, qui peut alors défiler
                    // jusqu'à ce que le montage dépasse le cadre, trois crans au moins, huit au plus
                    for (int k = 0; k < 8 && (k < 3 || defile->horizontalScrollBar()->maximum() == 0); k++) molette(fin_du_plan(), 120, Qt::NoModifier);
                    VERIFIER(lt->echelle() > avant * 1.9);
                    // l'ancrage ne se voit que si le montage dépasse le cadre, qui peut alors défiler : selon la largeur de
                    // la fenêtre de l'essai, ce n'est pas toujours le cas (vu deux fois le 5 décembre 2026) ; alors rien à
                    // vérifier là, le grossissement l'a été
                    if (defile->horizontalScrollBar()->maximum() > 0 && lt->echelle() < 23.9) {
                        const int vu = fin_du_plan().x() - defile->horizontalScrollBar()->value();
                        molette(fin_du_plan(), 120, Qt::NoModifier);   // un cran de plus : la fin du plan reste sous la souris
                        const int revu = fin_du_plan().x() - defile->horizontalScrollBar()->value();
                        VERIFIER(qAbs(revu - vu) <= 3);
                        if (qAbs(revu - vu) > 3) fprintf(stderr, "molette : %d puis %d\n", vu, revu);
                    }
                    const double grossi = lt->echelle();
                    molette(fin_du_plan(), -120, Qt::ShiftModifier);   // avec Maj : rien ne grossit
                    VERIFIER(lt->echelle() == grossi);
                    molette(fin_du_plan(), -120, Qt::NoModifier);   // vers le bas : elle réduit
                    VERIFIER(lt->echelle() < grossi);
                    for (int k = 0; k < 12 && lt->echelle() > avant * 1.01; k++) molette(fin_du_plan(), -120, Qt::NoModifier);
                    VERIFIER(lt->echelle() <= avant * 1.01);
                    // atelier 1.115 : « Tout voir », dans la barre de lecture. Le montage grossi jusqu'à dépasser le cadre, puis le
                    // bouton : le montage entier tient dans le cadre, depuis son début, et en occupe au moins la moitié
                    for (int k = 0; k < 10 && lt->echelle() < 23.9; k++) molette(fin_du_plan(), 120, Qt::NoModifier);
                    QPushButton *tout = nullptr;
                    for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->objectName() == "apercu-tout-voir" && b->isVisible()) tout = b;
                    VERIFIER(tout != nullptr);
                    if (tout) {
                        tout->click();
                        attendre([] { return false; }, 300);
                        const int cadre = defile->viewport()->width(), bout = lt->x_de_image(lt->fin());
                        VERIFIER(defile->horizontalScrollBar()->value() == 0);
                        VERIFIER(bout <= cadre);
                        VERIFIER(bout >= cadre / 2 || lt->echelle() > 23.9);
                        if (bout > cadre || (bout < cadre / 2 && lt->echelle() <= 23.9)) fprintf(stderr, "tout voir : fin à %d, cadre de %d, échelle %.3f\n", bout, cadre, lt->echelle());
                    }
                    for (int k = 0; k < 40 && lt->echelle() > avant * 1.01; k++) molette(fin_du_plan(), -120, Qt::NoModifier);
                }
            }
            // le dépôt du banc (4 décembre 2026) : un chemin dans la zone, « Ajouter ces fichiers » ; le fichier, mesuré et
            // rangé, se pose à la fin du montage : un plan de plus
            {
                // la zone du groupe où est le bouton : en remontant du bouton, la première zone sur plusieurs lignes
                QPlainTextEdit *depot = nullptr;
                VERIFIER(attendre([&] { return bouton("Ajouter ces fichiers") != nullptr; }));
                for (QWidget *w = bouton("Ajouter ces fichiers") ? bouton("Ajouter ces fichiers")->parentWidget() : nullptr; w && !depot; w = w->parentWidget())
                    for (QPlainTextEdit *p2 : w->findChildren<QPlainTextEdit *>())
                        if (p2->isVisible() && !p2->isReadOnly() && !depot) depot = p2;
                VERIFIER(depot != nullptr);
                if (depot) {
                    {   // le fichier glissé depuis le bureau, comme dans la médiathèque
                        QMimeData m;
                        m.setUrls({ QUrl::fromLocalFile(dossier.filePath("rushes/rouge.png")) });
                        const QPoint ou = depot->viewport()->rect().center();
                        QDragEnterEvent entre(ou, Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
                        QApplication::sendEvent(depot->viewport(), &entre);
                        QDropEvent lache(QPointF(ou), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
                        QApplication::sendEvent(depot->viewport(), &lache);
                        VERIFIER(depot->toPlainText().trimmed() == image);
                        if (depot->toPlainText().trimmed() != image) fprintf(stderr, "dépôt : « %s »\n", qPrintable(depot->toPlainText()));
                    }
                    // quitter la zone, comme le fait le clic d'une souris : elle envoie sa valeur, puis le bouton répond
                    if (QPushButton *b = bouton("Ajouter ces fichiers")) b->setFocus();
                    attendre([] { return false; }, 300);
                    VERIFIER(cliquer("Ajouter ces fichiers"));
                    VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(3).isNull(); }));
                }
            }
        }
        VERIFIER(cliquer("Film"));
        VERIFIER(attendre([&] { return bouton("Lancer le rendu") != nullptr; }));
        bool petit = false;   // 480 lignes : le rendu d'essai reste court
        for (QRadioButton *r : dessus()->findChildren<QRadioButton *>())
            if (r->isVisible() && r->text() == "480p") { r->click(); petit = true; }
        for (QComboBox *c : dessus()->findChildren<QComboBox *>())
            if (c->isVisible() && c->findText("480p") >= 0) { c->setCurrentIndex(c->findText("480p")); petit = true; }
        VERIFIER(petit);
        VERIFIER(cliquer("Lancer le rendu"));
        const QString film = dossier.filePath("Films/Essai.mp4"), second = dossier.filePath("Films/Essai (2).mp4");
        const bool rendu = attendre([&] { return QFileInfo(film).isFile() && QFileInfo(film).size() > 1000; }, 120000);
        VERIFIER(rendu);
        if (!rendu) {   // ce que l'écran dit, et ce que le dossier contient : l'échec se lit dans le journal
            for (QLabel *l : dessus()->findChildren<QLabel *>())
                if (l->isVisible()) std::printf("  écran : %s\n", l->text().left(400).toUtf8().constData());
            for (const QString &x : QDir(dossier.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot)) std::printf("  dossier : %s\n", x.toUtf8().constData());
            return;
        }
        VERIFIER(attendre([&] { return !QFileInfo::exists(dossier.filePath("feuille-de-rendu.clap")); }));
        VERIFIER(cliquer("Lancer le rendu"));   // un second rendu : le film n'est pas écrasé
        VERIFIER(attendre([&] { return QFileInfo(second).isFile() && QFileInfo(second).size() > 1000; }, 120000));
        qunsetenv("GRYM_FILM_FERMER");
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 300) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    // Le chemin court (4 décembre 2026, « faut rendre ça plus facile ») : à l'accueil, un fichier dans le dépôt, « Monter ces
    // fichiers » ; le montage se crée, nommé « Montage », le fichier est posé, le banc s'ouvre
    if (QFileInfo(QCoreApplication::applicationDirPath() + "/grym-film").isFile()
        || QFileInfo(QCoreApplication::applicationDirPath() + "/grym-film.exe").isFile()) {
        QTemporaryDir dossier;
        for (const QString &f : QDir(QString(GRYM_SOURCE) + "/projets/HyperClap").entryList({"*.grym", "*.png"}))
            VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/projets/HyperClap/" + f, dossier.filePath(f)));
        QImage rouge(320, 180, QImage::Format_RGB32);
        rouge.fill(QColor(220, 20, 20));
        const QString image = QDir::toNativeSeparators(dossier.filePath("rouge.png"));
        VERIFIER(rouge.save(image));
        Execution e(dossier.filePath("HyperClap.grym"));
        e.resize(1200, 900);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond, int ms = 20000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &texte) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == texte && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        VERIFIER(attendre([&] { return bouton("Monter ces fichiers") != nullptr; }));
        QPlainTextEdit *depot = nullptr;
        for (QPlainTextEdit *p2 : e.findChildren<QPlainTextEdit *>()) if (p2->isVisible() && !p2->isReadOnly()) depot = p2;
        VERIFIER(depot != nullptr);
        if (depot && bouton("Monter ces fichiers")) {
            {   // le fichier glissé depuis le bureau, comme dans la médiathèque
                QMimeData m;
                m.setUrls({ QUrl::fromLocalFile(dossier.filePath("rouge.png")) });
                const QPoint ou = depot->viewport()->rect().center();
                QDragEnterEvent entre(ou, Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(depot->viewport(), &entre);
                QDropEvent lache(QPointF(ou), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(depot->viewport(), &lache);
                VERIFIER(depot->toPlainText().trimmed() == image);
            }
            // quitter la zone, comme le fait le clic d'une souris : elle envoie sa valeur, puis le bouton répond
            bouton("Monter ces fichiers")->setFocus();
            attendre([] { return false; }, 300);
            VERIFIER(attendre([&] { return bouton("Monter ces fichiers") != nullptr; }));
            if (QPushButton *b = bouton("Monter ces fichiers")) b->click();
            LigneDeTemps *lt = nullptr;
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(0).isNull(); }));
            if (!lt || lt->place(0).isNull())
            if (lt) VERIFIER(lt->pistes() == 5 && lt->place(1).isNull());
            // Le banc tient dans la largeur de la fenêtre (5 décembre 2026, « les boutons sont placés étrangement ») : dans
            // un bloc « côte à côte », une rangée de boutons trop longue passe à la ligne, et l'écran ne défile pas de côté
            attendre([] { return false; }, 300);
            int cote = -1;
            for (QScrollArea *d : e.findChildren<QScrollArea *>())
                if (d->objectName() == "defilement-ecran" && d->isVisible()) cote = d->horizontalScrollBar()->maximum();
            if (cote != 0) fprintf(stderr, "le banc dépasse la fenêtre de %d pixels\n", cote);
            VERIFIER(cote == 0);
            // La voix off (grammaire 3.115, atelier 1.109) : « l'aperçu …, qui enregistre la voix dans la prise de voix ».
            // Le micro paraît dans la barre de lecture ; la prise, à sa fin, change la zone (son), et le banc l'écrit dans
            // « ~/HyperClap/Voix », la mesure et la pose sur A2 Voix. Le dossier de l'utilisateur est celui de l'essai.
            const QByteArray maison = qgetenv("HOME"), profil = qgetenv("USERPROFILE");
            qputenv("HOME", dossier.path().toUtf8());
            qputenv("USERPROFILE", dossier.path().toUtf8());
            Apercu *apv = e.findChild<Apercu *>();
            QPushButton *mic = nullptr;
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->objectName() == "apercu-voix") mic = b;
            VERIFIER(apv && mic && mic->isVisible());
            if (apv && mic && QMediaDevices::defaultAudioInput().isNull()) {   // sans micro : rien ne part, et l'écran le dit
                mic->click();
                attendre([] { return false; }, 200);
                VERIFIER(!apv->est_muet() && !apv->en_lecture());
            }
            EnregistreurSon *prise = e.findChild<EnregistreurSon *>();
            VERIFIER(prise && prise->enregistre);
            if (prise && prise->enregistre && lt) {
                QByteArray wav("RIFF\x64\x1f\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x40\x1f\0\0\x40\x1f\0\0\x01\0\x08\0data\x40\x1f\0\0", 44);
                wav += QByteArray(8000, '\x80');   // une seconde de silence
                prise->enregistre(wav, "enregistrement.wav");   // ce que rend la fin d'une prise
                VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(1).isNull(); }, 30000));
                VERIFIER(!QDir(dossier.filePath("HyperClap/Voix")).entryList({"voix-off-*.WAV"}).isEmpty());
            }
            maison.isNull() ? qunsetenv("HOME") : qputenv("HOME", maison);
            profil.isNull() ? qunsetenv("USERPROFILE") : qputenv("USERPROFILE", profil);
        }
        if (QPushButton *f = bouton("Fermer")) f->click();
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 300) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
#endif
}

// Le dessin des plans (grammaire 3.136, atelier 1.131, 6 décembre 2026) : « , les plans dessinés d'après le chemin du média,
// l'entrée et la vitesse ». La ligne de temps seule, sans programme : cinq objets, une image, une vidéo qui a du son
// (tests/videos/a25.mp4), un son (un la à 0,5, écrit ici), un objet sans fichier (un carton), un fichier absent. grym-film
// calcule les vignettes et les crêtes en arrière-plan ; la ligne de temps dessine ce qui est prêt.
// Les vumètres de l'aperçu (atelier 1.151, 7 décembre 2026) : pendant la lecture, la crête du son de chaque voie, en
// décibels, mesurée par l'élément « level » de GStreamer dans la sortie du son de l'aperçu ; à l'arrêt, ils s'éteignent.
static void essai_des_vumetres() {
    QTemporaryDir dossier;
    {   // trois secondes d'un la (440 Hz) à 0,5 (− 6 dBFS), en 16 bits, mono, 48 000 Hz
        QByteArray pcm;
        for (int i = 0; i < 3 * 48000; i++) {
            const qint16 v = (qint16)std::lround(0.5 * 32767 * std::sin(2 * M_PI * 440 * i / 48000.0));
            pcm.append((char)(v & 0xFF)).append((char)((v >> 8) & 0xFF));
        }
        auto mot = [](QByteArray &b, quint32 v, int n) { for (int k = 0; k < n; k++) b.append((char)((v >> (8 * k)) & 0xFF)); };
        QByteArray w("RIFF");
        mot(w, 36 + (quint32)pcm.size(), 4);
        w.append("WAVEfmt ");
        mot(w, 16, 4); mot(w, 1, 2); mot(w, 1, 2); mot(w, 48000, 4); mot(w, 96000, 4); mot(w, 2, 2); mot(w, 16, 2);
        w.append("data");
        mot(w, (quint32)pcm.size(), 4);
        w.append(pcm);
        QFile f(dossier.filePath("la.wav"));
        VERIFIER(f.open(QIODevice::WriteOnly) && f.write(w) == w.size());
    }
    const QString chemin = dossier.filePath("la.wav");
    const QString clap = QString("{\"app\":\"le-clap\",\"version\":2,\"projet\":{\"nom\":\"essai\",\"format\":\"16:9\",\"cadence\":\"30\","
                                 "\"medias\":[{\"id\":\"m1\",\"nom\":\"la.wav\",\"genre\":\"son\",\"chemin\":\"%1\"}],"
                                 "\"pistes\":[{\"id\":\"v\",\"genre\":\"principale\",\"plans\":[]},"
                                 "{\"id\":\"m\",\"genre\":\"sons\",\"plans\":[{\"id\":\"s1\",\"media\":\"m1\",\"debut\":0,\"entree\":0,\"sortie\":90}]}]}}").arg(chemin);
    auto attendre = [](const std::function<bool()> &cond, int ms) {
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < ms && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        return cond();
    };
    // le puits muet des essais, à l'heure pour cet aperçu seulement : libre, le son irait au bout d'un trait et la
    // lecture s'arrêterait avant le premier relevé (8 décembre 2026, sur un Mac)
    qputenv("GRYMOIR_SON_A_L_HEURE", "1");
    Apercu ap;
    ap.resize(480, 320);
    ap.show();
    ap.donner_film(clap);   // le tuyau de l'aperçu, et son puits, se montent ici
    qunsetenv("GRYMOIR_SON_A_L_HEURE");
    if (!ap.moteur()) return;   // construit sans GES : pas de son, pas de vumètres
    VERIFIER(attendre([&] { return ap.du_film() && ap.fin() == 90; }, 20000));
    VERIFIER(ap.niveaux().isEmpty());   // à l'arrêt, rien
    ap.lire();
    const bool vus = attendre([&] { const QVector<double> n = ap.niveaux(); return n.size() == 2 && n[0] > -12 && n[1] > -12; }, 20000);
    VERIFIER(vus);
    if (vus) {   // un la à − 6 dBFS : la crête à − 6 dB, à 1 dB près
        const QVector<double> n = ap.niveaux();
        VERIFIER(n[0] < -5 && n[0] > -7);
        if (!(n[0] < -5 && n[0] > -7)) fprintf(stderr, "vumètres : %g %g\n", n[0], n[1]);
    }
    ap.arreter();
    VERIFIER(attendre([&] { return ap.niveaux().isEmpty(); }, 5000));   // l'arrêt les éteint
}

static void essai_du_dessin() {
    QTemporaryDir dossier;
    QImage rouge(320, 180, QImage::Format_RGB32);
    rouge.fill(QColor(220, 20, 20));
    VERIFIER(rouge.save(dossier.filePath("rouge.png")));
    VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/tests/videos/a25.mp4", dossier.filePath("a25.mp4")));
    {   // une seconde d'un la (440 Hz) à 0,5, en 16 bits, mono, 8000 Hz
        QByteArray pcm;
        for (int i = 0; i < 8000; i++) {
            const qint16 v = (qint16)std::lround(0.5 * 32767 * std::sin(2 * M_PI * 440 * i / 8000.0));
            pcm.append((char)(v & 0xFF)).append((char)((v >> 8) & 0xFF));
        }
        auto mot = [](QByteArray &b, quint32 v, int n) { for (int k = 0; k < n; k++) b.append((char)((v >> (8 * k)) & 0xFF)); };
        QByteArray w("RIFF");
        mot(w, 36 + (quint32)pcm.size(), 4);
        w.append("WAVEfmt ");
        mot(w, 16, 4); mot(w, 1, 2); mot(w, 1, 2); mot(w, 8000, 4); mot(w, 16000, 4); mot(w, 2, 2); mot(w, 16, 2);
        w.append("data");
        mot(w, (quint32)pcm.size(), 4);
        w.append(pcm);
        QFile f(dossier.filePath("la.wav"));
        VERIFIER(f.open(QIODevice::WriteOnly) && f.write(w) == w.size());
    }
    // les colonnes : la piste, le début, la durée, le nom, puis les trois du dessin : le chemin, l'entrée, la vitesse
    const QStringList cellules = {
        "1", "0", "50", "rouge", "rouge.png", "0", "1",
        "2", "0", "50", "a25", "a25.mp4", "0", "1",
        "3", "0", "25", "la", "la.wav", "0", "1",
        "4", "0", "50", "carton", "", "0", "1",
        "5", "0", "50", "absent", "absent.mp4", "0", "1" };
    auto attendre = [](const std::function<bool()> &cond) {
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 60000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        return cond();
    };
    LigneDeTemps lt;
    lt.resize(900, 330);
    lt.donner_cadence(25, 1);
    lt.donner_dessin(true);
    lt.donner_dossier(dossier.path());
    lt.donner_lignes(cellules, 5, 7);
    lt.show();
    // le nom reste un texte du plan ; les trois colonnes du dessin n'en sont pas
    VERIFIER(lt.textes_de(0) == QStringList{ "rouge" });
    VERIFIER(attendre([&] { return lt.dessin(0) == "image" && lt.dessin(1) == QString::fromUtf8("vidéo+son") && lt.dessin(2) == "son"
                                  && lt.dessin(4) == "illisible"; }));
    if (lt.dessin(1) != QString::fromUtf8("vidéo+son") || lt.dessin(2) != "son")
        fprintf(stderr, "dessin : %s, %s, %s, %s, %s\n", qPrintable(lt.dessin(0)), qPrintable(lt.dessin(1)), qPrintable(lt.dessin(2)),
                qPrintable(lt.dessin(3)), qPrintable(lt.dessin(4)));
    VERIFIER(lt.dessin(3).isEmpty());   // sans fichier, rien à dessiner : la couleur de la piste
    const QImage vue = lt.grab().toImage();
    {   // l'image : sous la bande du nom (18 points), le plan est rouge
        const QRect r = lt.place(0);
        const QColor c = vue.pixelColor(r.center().x(), r.bottom() - 5);
        VERIFIER(c.red() > 150 && c.green() < 90 && c.blue() < 90);
        if (!(c.red() > 150 && c.green() < 90)) fprintf(stderr, "image : %d %d %d\n", c.red(), c.green(), c.blue());
    }
    {   // le son : la forme d'onde d'un la à 0,5 est une bande claire au milieu du plan, son haut et son bas restent sombres
        const QRect r = lt.place(2);
        const int milieu = r.top() + 16 + (r.height() - 18) / 2;
        const QColor c = vue.pixelColor(r.center().x(), milieu);
        VERIFIER(c.lightness() > 170);
        if (c.lightness() <= 170) fprintf(stderr, "onde : %d %d %d\n", c.red(), c.green(), c.blue());
        const QColor bord = vue.pixelColor(r.center().x(), r.bottom() - 1);
        VERIFIER(bord.lightness() < c.lightness() - 40);
    }
    {   // la vidéo : sa bande d'onde, en bas, est assombrie (le silence de a25 n'y trace qu'un trait)
        const QRect r = lt.place(1);
        const QColor bas = vue.pixelColor(r.center().x(), r.bottom() - 4), haut = vue.pixelColor(r.center().x(), r.top() + r.height() / 2);
        VERIFIER(bas.lightness() < 90);
        VERIFIER(haut != bas);
    }
    // sans la clause, les mêmes lignes : sept colonnes, dont quatre textes ; rien ne se dessine, le plan garde sa couleur
    LigneDeTemps nu;
    nu.resize(900, 330);
    nu.donner_cadence(25, 1);
    nu.donner_dossier(dossier.path());
    nu.donner_lignes(cellules, 5, 7);
    nu.show();
    VERIFIER(nu.dessin(0).isEmpty() && nu.textes_de(0).size() == 4);
    {
        const QImage v2 = nu.grab().toImage();
        const QRect r = nu.place(0);
        const QColor c = v2.pixelColor(r.center().x(), r.bottom() - 5);
        VERIFIER(!(c.red() > 150 && c.green() < 90 && c.blue() < 90));
    }
    // sans cadence, l'entrée ne se lit pas en secondes : rien ne se dessine
    LigneDeTemps sans;
    sans.donner_dessin(true);
    sans.donner_dossier(dossier.path());
    sans.donner_lignes(cellules, 5, 7);
    VERIFIER(sans.dessin(0).isEmpty());
}

// Les poignées de fondu (grammaire 3.124, atelier 1.118, 6 décembre 2026) : « , les fondus par … et …, ou par … et … ».
// Chaque objet assez large porte deux poignées ; la première paire de champs vaut pour l'objet qui y a une valeur,
// sinon la seconde ; tirer une poignée envoie « Quand on fond un plan », bornée par l'autre fondu, aimantée par zéro
// et par la tête de lecture ; un double clic remet à zéro. Les colonnes des fondus ne s'écrivent pas sur l'objet.
static void essai_des_fondus() {
    QTemporaryDir dossier;
    const QString prog = dossier.filePath("fondus.grym");
    {
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un plan, conservé, a : un nom (texte), une piste (nombre entier), un début (nombre entier), une durée (nombre entier), "
                "une ouverture (nombre entier), facultative, une fermeture (nombre entier), facultative, "
                "un fondu entrant (nombre entier), facultatif, un fondu sortant (nombre entier), facultatif.\n"
                "Le p vaut un nouveau plan :\n    Le nom vaut « A ».\n    La piste vaut 1.\n    Le début vaut 10.\n    La durée vaut 100.\n"
                "    L'ouverture vaut 20.\nConserver le p.\n"
                "Le s vaut un nouveau plan :\n    Le nom vaut « B ».\n    La piste vaut 2.\n    Le début vaut 0.\n    La durée vaut 100.\n"
                "    Le fondu sortant vaut 30.\nConserver le s.\n"
                "Le c vaut un nouveau plan :\n    Le nom vaut « C ».\n    La piste vaut 2.\n    Le début vaut 200.\n    La durée vaut 10.\n"
                "Conserver le c.\n"
                "L'écran du montage montre :\n"
                "    la liste des plans conservés, par début, avec la piste, le début, la durée et le nom, en ligne de temps, "
                "les fondus par l'ouverture et la fermeture, ou par le fondu entrant et le fondu sortant,\n"
                "    un bouton « Fermer ».\n"
                "Quand on fond un plan dans l'écran du montage :\n"
                "    Si le fondu de sortie d'arrivée de l'écran > 90, refuser « Trop long. ».\n"
                "    Si le nom du plan = « A » :\n"
                "        L'ouverture du plan devient le fondu d'entrée d'arrivée de l'écran.\n"
                "        La fermeture du plan devient le fondu de sortie d'arrivée de l'écran.\n"
                "    Sinon :\n"
                "        Le fondu entrant du plan devient le fondu d'entrée d'arrivée de l'écran.\n"
                "        Le fondu sortant du plan devient le fondu de sortie d'arrivée de l'écran.\n"
                "    Signaler « fondu : » puis le fondu d'entrée d'arrivée de l'écran puis le fondu de sortie d'arrivée de l'écran.\n"
                "Quand on choisit un plan dans l'écran du montage :\n    Signaler « choisi : » puis le nom du plan.\n"
                "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\n"
                "Ouvrir l'écran du montage.\n");
    }
    Execution e(prog);
    e.resize(1100, 700);
    e.show();
    e.demarrer();
    auto attendre = [&](const std::function<bool()> &cond) {
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        return cond();
    };
    auto signal = [&e]() -> QString {
        for (QLabel *l : e.findChildren<QLabel *>())
            if (l->property("message").toString() == "signal" && l->isVisible()) return l->text();
        return QString();
    };
    LigneDeTemps *lt = nullptr;
    auto souris = [&](QEvent::Type sorte, QPoint ou) {
        QMouseEvent ev(sorte, QPointF(ou), lt->mapToGlobal(QPointF(ou)), sorte == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                       sorte == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(lt, &ev);
    };
    // la machine a répondu au geste d'avant : la ligne de temps reçoit de nouveau la souris
    auto prete = [&] { return attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled(); }); };
    // le double clic : un clic, qui choisit, puis l'événement de double clic de Qt une fois le choix traité
    auto double_clic = [&](bool sortie, int rang) {
        if (!prete()) return;
        const QPoint ou = lt->poignee(rang, sortie).center();
        souris(QEvent::MouseButtonPress, ou);
        souris(QEvent::MouseButtonRelease, ou);
        if (!prete()) return;
        souris(QEvent::MouseButtonDblClick, ou);
        souris(QEvent::MouseButtonRelease, ou);
    };
    auto tirer = [&](QPoint de, int dx) {
        souris(QEvent::MouseButtonPress, de);
        souris(QEvent::MouseMove, de + QPoint(dx / 2, 0));
        souris(QEvent::MouseMove, de + QPoint(dx, 0));
        souris(QEvent::MouseButtonRelease, de + QPoint(dx, 0));
    };
    // les rangs suivent le tri par début : B (0), A (10), C (200)
    const int B = 0, A = 1, C = 2;
    VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(C).isNull(); }));
    if (lt) {
        const double ppi = lt->pixels_par_image();
        VERIFIER(lt->textes_de(A) == QStringList{"A"} && lt->textes_de(B) == QStringList{"B"});   // ni « 20 » ni « 30 » sur l'objet
        VERIFIER(lt->fondu(A, false) == 20 && lt->fondu(A, true) == 0);    // la première paire
        VERIFIER(lt->fondu(B, false) == 0 && lt->fondu(B, true) == 30);    // rien dans la première : la seconde
        VERIFIER(lt->fondu(C, false) == 0 && lt->fondu(C, true) == 0);
        const QRect a = lt->place(A), b = lt->place(B);
        VERIFIER(lt->poignee(A, false) == QRect(a.left() + (int)(20 * ppi) - 7, a.top() + 2, 13, 13));
        VERIFIER(lt->poignee(A, true) == QRect(a.left() + a.width() - 13, a.top() + 2, 13, 13));
        VERIFIER(lt->poignee(B, true) == QRect(b.left() + b.width() - 13 - ((int)(30 * ppi) - 7), b.top() + 2, 13, 13));
        VERIFIER(lt->place(C).width() < 34 && lt->poignee(C, false).isNull() && lt->poignee(C, true).isNull());   // trop étroit
        // un clic sur une poignée, sans bouger : l'objet est choisi, rien n'est envoyé
        const QPoint sur = lt->poignee(A, false).center();
        souris(QEvent::MouseButtonPress, sur);
        souris(QEvent::MouseButtonRelease, sur);
        VERIFIER(lt->choisi() == A);
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("choisi : A"); }));
        VERIFIER(prete());
        // un second clic sur la poignée de l'objet déjà choisi n'envoie rien : la fenêtre reste à l'écoute, et le second
        // clic d'un double clic arrivera
        if (lt) {
            souris(QEvent::MouseButtonPress, sur);
            souris(QEvent::MouseButtonRelease, sur);
            VERIFIER(lt->isEnabled() && lt->choisi() == A);
        }
        // la poignée de sortie de A tirée de 15 images vers la gauche
        if (lt) tirer(lt->poignee(A, true).center(), -(int)(15 * ppi));
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 20 15"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(A, true) == 15; }));
        // celle d'entrée tirée bien au-delà : bornée par ce que la sortie laisse de la durée (100 − 15)
        if (prete()) tirer(lt->poignee(A, false).center(), (int)(300 * ppi));
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 85 15"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(A, false) == 85; }));
        // ramenée à 2 images de zéro (moins de 6 points) : l'aimant la met à 0
        if (prete()) tirer(lt->poignee(A, false).center(), -(int)(83 * ppi));
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 0 15"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(A, false) == 0; }));
        // le double clic sur la poignée de sortie : 0, l'entrée inchangée
        double_clic(true, A);
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 0 0"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(A, true) == 0; }));
        // la tête de lecture aimante : à l'image 40, l'entrée de B tirée de 37 images (à moins de 8 points) prend 40
        if (prete()) {
            lt->placer_tete(40);
            tirer(lt->poignee(B, false).center(), (int)(37 * ppi));
        }
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 40 30"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(B, false) == 40; }));
        // le programme décide : un refus laisse le fondu tel qu'il était (la sortie de B tirée jusqu'à 60, puis au-delà
        // de 90 n'est pas possible : 100 − 40 la borne à 60 ; l'entrée remise à 0 d'abord)
        if (prete()) lt->placer_tete(-1);
        double_clic(false, B);
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("fondu : 0 30"); }));
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->fondu(B, false) == 0; }));
        if (prete()) tirer(lt->poignee(B, true).center(), -(int)(65 * ppi));   // 30 + 65 = 95 > 90 : « Trop long. »
        auto erreur = [&e]() -> QString {
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->property("message").toString() == "erreur" && l->isVisible()) return l->text();
            return QString();
        };
        VERIFIER(attendre([&] { return erreur().contains(QString::fromUtf8("Trop long.")); }));
        if (prete()) VERIFIER(lt->fondu(B, true) == 30 && lt->fondu(B, false) == 0);
        // l'aperçu de l'onglet Écrans : la ligne de temps à fondus, sans données, se dessine aussi
        OngletEcrans o;
        o.montrer(dossier.path());
        o.choisir_ecran("du montage");
        VERIFIER(o.findChild<LigneDeTemps *>() != nullptr);
    }
    for (QPushButton *x : e.findChildren<QPushButton *>())
        if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
    QElapsedTimer z;
    z.start();
    while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
}

// « Traduire… » (conception 7, § 9.4 ; atelier 1.128) : le clic droit sur un élément de l'aperçu ouvre le volet, qui écrit
// traductions.csv et, la première fois, la phrase qui le fait lire, juste après « L'application parle … ».
static void essai_de_la_traduction() {
    auto ecrire = [](const QString &chemin, const QByteArray &octets) {
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(octets);
    };
    auto lire = [](const QString &chemin) {
        QFile f(chemin);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(absent)");
    };
    auto traduire = [](QMenu *m) -> QAction * {
        for (QAction *x : m->actions())
            if (x->text() == QString::fromUtf8("Traduire…")) return x;
        return nullptr;
    };
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        ecrire(prog, "L'application parle français et allemand.\nL'écran x montre :\n    un bouton « Enregistrer ».\n"
                     "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        auto ouvrir = [&]() -> VoletTraduction * {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // le volet d'avant s'est fermé
            QMenu *m = o.menu_des_champs(QPoint(0, 0), 0);
            QAction *t = traduire(m);
            VERIFIER(t && t->isEnabled());
            if (t) t->trigger();
            delete m;
            return o.findChild<VoletTraduction *>();
        };
        VoletTraduction *v = ouvrir();
        VERIFIER(v != nullptr);
        if (v) {
            VERIFIER(v->francais_vu()->text() == "Enregistrer" && v->francais_vu()->isReadOnly());
            VERIFIER(v->nb_saisies() == 1 && v->saisie(LANGUE_ALLEMAND) && v->saisie(LANGUE_ALLEMAND)->text().isEmpty());
            VERIFIER(v->titre_de(LANGUE_ALLEMAND) == "Allemand");
            if (v->saisie(LANGUE_ALLEMAND)) v->saisie(LANGUE_ALLEMAND)->setText("Speichern");
            v->bouton_enregistrer()->click();
        }
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        VERIFIER(resultat.isEmpty());
        VERIFIER(lire(csv) == QByteArray("Français;Allemand;Où\nEnregistrer;Speichern;a.grym:3\n"));
        VERIFIER(QString::fromUtf8(lire(prog)).startsWith(QString::fromUtf8(
            "L'application parle français et allemand.\nLes traductions se lisent dans « traductions.csv ».\nL'écran x montre :")));
        VERIFIER(g.avant.contains(QFileInfo(prog).absoluteFilePath()) && g.crees == QStringList{QFileInfo(csv).absoluteFilePath()});
        VERIFIER(refus_de_compilation(prog).isEmpty());
        {   // « Annuler le dernier geste » : le tableau né du geste s'efface, le programme revient
            const QByteArray avant_prog = g.avant.value(QFileInfo(prog).absoluteFilePath());
            VERIFIER(annuler_geste(g).isEmpty());
            VERIFIER(!QFile::exists(csv) && lire(prog) == avant_prog && !avant_prog.contains("traductions"));
        }
        // Second passage : un tableau tenu ailleurs (une colonne Italien, des lignes étrangères) ; seule la cellule visée change
        const QByteArray tenu = "Français;Allemand;Italien;Où\n\"Oui; non\";Ja;Sì;b.grym:1\nEnregistrer;Speichern;Salva;a.grym:3\n"
                                "Adieu;;Addio;\n";
        ecrire(csv, tenu);
        o.montrer(dossier.path());
        QApplication::processEvents();
        resultat = "pas de geste";
        v = ouvrir();
        VERIFIER(v != nullptr);
        if (v) {
            VERIFIER(v->saisie(LANGUE_ALLEMAND) && v->saisie(LANGUE_ALLEMAND)->text() == "Speichern");   // pré-rempli
            if (v->saisie(LANGUE_ALLEMAND)) v->saisie(LANGUE_ALLEMAND)->setText("a\tb");   // un caractère de commande : refusé
            v->bouton_enregistrer()->click();
            VERIFIER(resultat == "pas de geste" && v->isVisible()
                     && v->erreur() == QString::fromUtf8("Un caractère de commande (U+0009) ne se met pas dans un texte affiché."));
            if (v->saisie(LANGUE_ALLEMAND)) v->saisie(LANGUE_ALLEMAND)->setText("Sichern");
            v->bouton_enregistrer()->click();
        }
        VERIFIER(resultat.isEmpty());
        QByteArray attendu = tenu;
        attendu.replace("Enregistrer;Speichern;", "Enregistrer;Sichern;");
        VERIFIER(lire(csv) == attendu);
        VERIFIER(QString::fromUtf8(lire(prog)).count(QString::fromUtf8("Les traductions se lisent dans")) == 1);
        // le titre de l'écran se traduit aussi
        QMenu *mt = o.menu_du_titre();
        VERIFIER(traduire(mt) && traduire(mt)->isEnabled());
        delete mt;
    }
    // Un tableau déjà là, qui contredit le programme : la phrase qui le ferait lire casserait la compilation (« Bonjour »
    // traduite deux fois). Rien ne s'écrit, le volet dit pourquoi et reste ouvert. La ligne que le programme tient est en
    // lecture seule.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        const QByteArray source = "L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Hallo ».\n"
                                  "L'écran x montre :\n    le texte « Bonjour »,\n    un bouton « Enregistrer ».\n"
                                  "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n";
        const QByteArray tableau = "Français;Allemand;Où\nBonjour;Hallo;a.grym:4\n";   // « grym textes a.grym > nouveau.csv », puis renommé
        ecrire(prog, source);
        ecrire(csv, tableau);
        VERIFIER(refus_de_compilation(prog).isEmpty());
        OngletEcrans o;
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        auto ouvrir = [&](int k) -> VoletTraduction * {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QMenu *m = o.menu_des_champs(QPoint(0, 0), k);
            QAction *t = traduire(m);
            VERIFIER(t && t->isEnabled());
            if (t) t->trigger();
            delete m;
            return o.findChild<VoletTraduction *>();
        };
        VoletTraduction *v = ouvrir(0);   // « Bonjour » : le programme le traduit déjà
        VERIFIER(v && v->saisie(LANGUE_ALLEMAND) && v->saisie(LANGUE_ALLEMAND)->isReadOnly()
                 && v->saisie(LANGUE_ALLEMAND)->text() == "Hallo" && v->saisie(LANGUE_ALLEMAND)->toolTip().contains("ligne 2"));
        if (v) v->reject();
        v = ouvrir(1);
        VERIFIER(v != nullptr);
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("Speichern");
            v->bouton_enregistrer()->click();
            if (!v->erreur().contains(QString::fromUtf8("traduite deux fois"))) std::printf("refus : %s\n", qPrintable(v->erreur()));
            VERIFIER(v->isVisible() && v->erreur().startsWith(QString::fromUtf8("Rien n'est enregistré : le programme ne se compilerait plus"))
                     && v->erreur().contains(QString::fromUtf8("« Bonjour » est traduite deux fois en allemand")));
            v->reject();
        }
        VERIFIER(!resultat.isEmpty() && resultat != "pas de geste");
        VERIFIER(lire(prog) == source && lire(csv) == tableau);   // les deux fichiers, octet pour octet
    }
    // Un tableau enregistré par Excel : marque d'ordre, CRLF, une cellule entre guillemets avec « ; ». Tout le reste survit,
    // et le programme se compile.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        ecrire(prog, "L'application parle français et allemand.\nL'écran x montre :\n    un bouton « Enregistrer ».\n"
                     "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        ecrire(csv, "\xEF\xBB\xBF" "Français;Allemand;Remarques;Où\r\n\"Oui; non\";\"Ja; nein\";\"dit \"\"oui\"\"\";a.grym:9\r\n"
                    "Enregistrer;;;a.grym:3\r\n");
        OngletEcrans o;
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QMenu *m = o.menu_des_champs(QPoint(0, 0), 0);
        if (QAction *t = traduire(m)) t->trigger();
        delete m;
        VoletTraduction *v = o.findChild<VoletTraduction *>();
        VERIFIER(v && v->saisie(LANGUE_ALLEMAND));
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("Speichern");
            v->bouton_enregistrer()->click();
        }
        VERIFIER(resultat.isEmpty());
        VERIFIER(lire(csv) == QByteArray("Français;Allemand;Remarques;Où\n\"Oui; non\";\"Ja; nein\";\"dit \"\"oui\"\"\";a.grym:9\n"
                                         "Enregistrer;Speichern;;a.grym:3\n"));
        VERIFIER(refus_de_compilation(prog).isEmpty());
        VERIFIER(g.avant.contains(QFileInfo(csv).absoluteFilePath()) && g.crees.isEmpty());   // il existait : l'annuler le rend
    }
    // Deux fichiers : le programme utilise un fichier de déclarations, qui se trie avant lui. L'écran est dans le programme
    // (un fichier utilisé ne porte que des déclarations, § 21) : « Traduire… » est actif, et le Où nomme le programme.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("z.grym"), csv = dossier.filePath("traductions.csv");
        ecrire(dossier.filePath("donnees.grym"), "Une note, conservée, a :\n    un titre (texte).\n");
        ecrire(prog, "Utiliser « donnees ».\nL'application parle français et allemand.\nL'écran x montre :\n"
                     "    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        VERIFIER(o.ecrans().size() == 1 && QFileInfo(o.ecrans().value(0).programme).fileName() == "z.grym");
        QMenu *m = o.menu_des_champs(QPoint(0, 0), 0);
        QAction *t = traduire(m);
        VERIFIER(t && t->isEnabled());
        if (t) t->trigger();
        delete m;
        VoletTraduction *v = o.findChild<VoletTraduction *>();
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("Speichern");
            v->bouton_enregistrer()->click();
        }
        VERIFIER(resultat.isEmpty());
        VERIFIER(lire(csv) == QByteArray("Français;Allemand;Où\nEnregistrer;Speichern;z.grym:4\n"));
        VERIFIER(QString::fromUtf8(lire(prog)).contains(QString::fromUtf8(
            "L'application parle français et allemand.\nLes traductions se lisent dans « traductions.csv ».\nL'écran x")));
    }
    // Atelier 1.133 (grammaire 3.138) : une zone sans texte écrit se traduit par son libellé déduit, tel qu'il s'affiche
    // (« Numéro RCC », sigle compris) ; le Où est celui de « grym textes ».
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        ecrire(prog, "L'application parle français et allemand.\nL'écran x montre :\n    un numéro RCC (texte), facultatif,\n"
                     "    un bouton « Fermer ».\nQuand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QMenu *m = o.menu_des_champs(QPoint(0, 0), 0);
        QAction *t = traduire(m);
        VERIFIER(t && t->isEnabled());
        if (t) t->trigger();
        delete m;
        VoletTraduction *v = o.findChild<VoletTraduction *>();
        VERIFIER(v && v->francais_vu()->text() == QString::fromUtf8("Numéro RCC"));
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("ZSR-Nummer");
            v->bouton_enregistrer()->click();
        }
        VERIFIER(resultat.isEmpty());
        VERIFIER(lire(csv) == QString::fromUtf8("Français;Allemand;Où\nNuméro RCC;ZSR-Nummer;libellé du champ « numéro RCC »\n").toUtf8());
        VERIFIER(refus_de_compilation(prog).isEmpty());
    }
    // Atelier 1.133 : dans l'éditeur de données, le clic droit sur un champ traduit son libellé, et chacune de ses valeurs
    // permises ; le même volet, le même tableau, le même geste (annulable).
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        ecrire(prog, "L'application parle français et allemand.\n"
                     "Un patient, conservé, a : un nom (texte), unique, un genre (« femme » ou « homme »).\n");
        VueSchema vue;
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&vue, &VueSchema::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        vue.programme_traduit(prog);
        vue.montrer(lire_schema(dossier.path()), {});
        auto action = [](QMenu *m, const QString &texte) -> QAction * {
            for (QAction *x : m->actions())
                if (x->text() == texte) return x;
            return nullptr;
        };
        QMenu *m = vue.menu_du_champ("patient", "genre");
        QAction *libelle = action(m, QString::fromUtf8("Traduire « Genre »…"));
        QAction *femme = action(m, QString::fromUtf8("Traduire « femme »…"));
        VERIFIER(libelle && libelle->isEnabled() && femme && femme->isEnabled());
        VERIFIER(action(m, QString::fromUtf8("Traduire « homme »…")) != nullptr);
        if (femme) femme->trigger();
        delete m;
        VoletTraduction *v = vue.findChild<VoletTraduction *>();
        VERIFIER(v && v->francais_vu()->text() == "femme");
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("Frau");
            v->bouton_enregistrer()->click();
        }
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        VERIFIER(resultat.isEmpty());
        VERIFIER(lire(csv) == QString::fromUtf8("Français;Allemand;Où\nfemme;Frau;valeur permise de « genre »\n").toUtf8());
        VERIFIER(refus_de_compilation(prog).isEmpty());
        VERIFIER(g.crees == QStringList{QFileInfo(csv).absoluteFilePath()});
        // le libellé du champ : « Nom »
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        m = vue.menu_du_champ("patient", "nom");
        QAction *nom = action(m, QString::fromUtf8("Traduire « Nom »…"));
        VERIFIER(nom && nom->isEnabled() && m->actions().size() >= 1);
        delete m;
        // sans programme principal, ou sans « L'application parle … » : grisé, avec l'infobulle
        vue.programme_traduit(QString());
        m = vue.menu_du_champ("patient", "genre");
        libelle = action(m, QString::fromUtf8("Traduire « Genre »…"));
        VERIFIER(libelle && !libelle->isEnabled() && !libelle->toolTip().isEmpty());
        delete m;
    }
    // Atelier 1.133 : la ligne d'un champ dans une boîte du schéma (titre, ligne « adopte », sous le dernier champ)
    VERIFIER(champ_a_la_hauteur(5, 20, 18, false, 3) == -1);        // le titre
    VERIFIER(champ_a_la_hauteur(23.9, 20, 18, false, 3) == -1);     // juste au-dessus de la première ligne
    VERIFIER(champ_a_la_hauteur(24, 20, 18, false, 3) == 0);        // le premier champ
    VERIFIER(champ_a_la_hauteur(24 + 18 + 1, 20, 18, false, 3) == 1);
    VERIFIER(champ_a_la_hauteur(24 + 3 * 18 - 1, 20, 18, false, 3) == 2);   // le dernier, à son bas
    VERIFIER(champ_a_la_hauteur(24 + 3 * 18, 20, 18, false, 3) == -1);      // sous le dernier champ
    VERIFIER(champ_a_la_hauteur(30, 20, 18, true, 3) == -1);        // la ligne « adopte : … »
    VERIFIER(champ_a_la_hauteur(24 + 18, 20, 18, true, 3) == 0);    // décalée d'une ligne
    VERIFIER(champ_a_la_hauteur(24 + 4 * 18 - 1, 20, 18, true, 3) == 2);
    VERIFIER(champ_a_la_hauteur(24 + 4 * 18, 20, 18, true, 3) == -1);
    VERIFIER(champ_a_la_hauteur(24, 20, 18, false, 0) == -1);       // une boîte sans champ
    // Atelier 1.133, par la fenêtre : « Traduire… » de l'onglet Données est grisé tant que le programme principal n'est pas
    // choisi, actif dès qu'il l'est (sans autre relecture) ; le geste s'annule par « Annuler le dernier geste » : le tableau
    // qu'il a fait naître s'efface et le programme revient, octet pour octet.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("a.grym"), csv = dossier.filePath("traductions.csv");
        const QByteArray source = "L'application parle français et allemand.\n"
                                  "Un patient, conservé, a : un nom (texte), unique, un genre (« femme » ou « homme »).\n"
                                  "Afficher « Bonjour ».\n";
        ecrire(prog, source);
        Fenetre f;
        f.ouvrir(dossier.path());
        f.montrer_les_donnees();
        QApplication::processEvents();
        auto femme = [](QMenu *m) -> QAction * {
            for (QAction *x : m->actions())
                if (x->text() == QString::fromUtf8("Traduire « femme »…")) return x;
            return nullptr;
        };
        QMenu *m = f.vue_schema()->menu_du_champ("patient", "genre");
        VERIFIER(femme(m) && !femme(m)->isEnabled());   // pas encore de programme principal
        delete m;
        f.choisir_le_principal();   // un seul programme : choisi sans question
        m = f.vue_schema()->menu_du_champ("patient", "genre");
        QAction *a = femme(m);
        VERIFIER(a && a->isEnabled());
        if (a) a->trigger();
        delete m;
        VoletTraduction *v = f.vue_schema()->findChild<VoletTraduction *>();
        VERIFIER(v && v->saisie(LANGUE_ALLEMAND));
        if (v && v->saisie(LANGUE_ALLEMAND)) {
            v->saisie(LANGUE_ALLEMAND)->setText("Frau");
            v->bouton_enregistrer()->click();
        }
        QApplication::processEvents();
        VERIFIER(lire(csv) == QString::fromUtf8("Français;Allemand;Où\nfemme;Frau;valeur permise de « genre »\n").toUtf8());
        VERIFIER(lire(prog) != source);   // la phrase qui fait lire le tableau
        f.annuler_le_dernier_geste();
        VERIFIER(!QFile::exists(csv) && lire(prog) == source);
    }
    {   // sans « L'application parle … » : grisé, et l'infobulle dit quoi écrire (point 5)
        QTemporaryDir dossier;
        ecrire(dossier.filePath("a.grym"), "L'écran x montre :\n    un bouton « Enregistrer ».\n"
                                           "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        o.montrer(dossier.path());
        const QString infobulle = QString::fromUtf8("Déclare d'abord les langues : « L'application parle français et … »");
        QMenu *m = o.menu_des_champs(QPoint(0, 0), 0);
        QAction *t = traduire(m);
        VERIFIER(t && !t->isEnabled() && t->toolTip() == infobulle && m->toolTipsVisible());
        delete m;
        m = o.menu_du_titre();
        t = traduire(m);
        VERIFIER(t && !t->isEnabled() && t->toolTip() == infobulle);
        delete m;
    }
}

// Atelier 1.143 (grammaire 3.158, conception 7, § 4.5) : le PDF d'un document suit l'attribut « lang » de sa page, jamais la
// langue de session : le pied de page et les intitulés de la section paiement d'une QR-facture (SIX, IG QR-bill 2.4 du
// 24.02.2026, annexe C, tableau 23 ; en italien, la consigne à côté des ciseaux). Les PDF sont toujours fabriqués et
// vérifiés (« %PDF- », pas d'erreur) ; leur texte se lit par pdftotext (poppler) quand il est là, sinon seule cette lecture
// se dit sautée. En français, le texte extrait a les mêmes mots que celui d'avant la 1.143 (tests/qr-facture/fr.txt, tiré
// du rendu d'avant, par poppler 24.02), chacun autant de fois : l'ordre d'extraction, propre à chaque version de poppler,
// n'entre pas dans la comparaison (atelier 1.153).
static QString page_qr(const QString &lang, bool complete) {
    QStringList l = {"SPC", "0200", "1", "CH4431999123000889012", "S", "Robert Schneider AG", "Rue du Lac", "1268", "2501",
                     "Biel", "CH", "", "", "", "", "", "", ""};
    if (complete)
        l << "1949.75" << "CHF" << "S" << "Pia-Maria Rutschmann" << "Grosse Marktgasse" << "28" << "9400" << "Rorschach" << "CH"
          << "QRR" << "210000000003139471430009017" << "Ordre du 15.10.2020" << "EPD";
    else l << "" << "CHF" << "" << "" << "" << "" << "" << "" << "" << "NON" << "" << "" << "EPD";
    QString html = "<!DOCTYPE html>\n<html";
    if (!lang.isEmpty()) html += " lang=\"" + lang + "\"";
    html += "><head><meta charset=\"utf-8\"><title>Facture</title></head><body>\n<p>Facture 7</p>\n";
    html += "<p class=\"grym-paiement\" title=\"" + QString::fromLatin1(l.join('\n').toUtf8().toBase64()) + "\"></p>\n";
    return html + "</body></html>\n";
}

static QString texte_du_pdf(const QByteArray &pdf) {   // vide sans pdftotext
    const QString outil = QStandardPaths::findExecutable("pdftotext");
    if (outil.isEmpty()) return QString();
    QProcess p;
    p.start(outil, {"-enc", "UTF-8", "-", "-"});
    if (!p.waitForStarted(10000)) return QString();
    p.write(pdf);
    p.closeWriteChannel();
    p.waitForFinished(30000);
    return QString::fromUtf8(p.readAllStandardOutput());
}

// Les mots d'un texte extrait, triés : deux versions de poppler rangent les blocs d'une page dans un autre ordre, et
// coupent les lignes ailleurs ; les mots, eux, restent (atelier 1.153).
static QString mots_tries(const QString &t) {
    QStringList m = t.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    m.sort();
    return m.join(u'\n');
}

static void essai_de_la_qr_facture() {
    auto pdf_de = [](const QString &html) {
        QString erreur;
        const QByteArray o = pdf_depuis_html(html, &erreur);
        VERIFIER(o.startsWith("%PDF-") && erreur.isEmpty());
        return texte_du_pdf(o);
    };
    if (QStandardPaths::findExecutable("pdftotext").isEmpty()) {   // les PDF quand même : un rendu qui plante se voit
        for (const char *lang : {"fr", "", "xx", "de", "it", "en"})
            for (const bool complete : {true, false}) pdf_de(page_qr(QString::fromLatin1(lang), complete));
        std::printf("qr-facture : lecture du texte des PDF sautée (pdftotext absent)\n");
        return;
    }
    const QString fr = pdf_de(page_qr("fr", true)) + pdf_de(page_qr("fr", false));
    {   // le français : le texte d'avant, octet pour octet ; sans « lang », le français aussi
        QFile f(QStringLiteral(GRYM_SOURCE "/tests/qr-facture/fr.txt"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString avant = mots_tries(QString::fromUtf8(f.readAll()));
        VERIFIER(!avant.isEmpty() && mots_tries(fr) == avant);
        if (mots_tries(fr) != avant) std::printf("--- obtenu ---\n%s--- fin ---\n", qPrintable(fr));
        VERIFIER(mots_tries(pdf_de(page_qr("", true)) + pdf_de(page_qr("", false))) == avant);
        VERIFIER(mots_tries(pdf_de(page_qr("xx", true)) + pdf_de(page_qr("xx", false))) == avant);
    }
    const QString de = pdf_de(page_qr("de", true)) + pdf_de(page_qr("de", false));
    for (const char *t : {"Empfangsschein", "Zahlteil", "Konto / Zahlbar an", "Referenz", "Zusätzliche Informationen",
                          "Zahlbar durch", "Zahlbar durch (Name/Adresse)", "Währung", "Betrag", "Annahmestelle",
                          "Vor der Einzahlung abzutrennen", "Seite 1 / 1"}) {
        VERIFIER(de.contains(QString::fromUtf8(t)));
        if (!de.contains(QString::fromUtf8(t))) std::printf("allemand : « %s » manque dans\n%s\n", t, qPrintable(de));
    }
    for (const char *t : {"Récépissé", "Montant", "Monnaie", "Payable", "détacher", "page 1"})
        VERIFIER(!de.contains(QString::fromUtf8(t)));
    const QString it = pdf_de(page_qr("it", true)) + pdf_de(page_qr("it", false));
    for (const char *t : {"Ricevuta", "Sezione pagamento", "Conto / Pagabile a", "Riferimento", "Informazioni supplementari",
                          "Pagabile da", "Pagabile da (nome/indirizzo)", "Valuta", "Importo", "Punto di accettazione",
                          "Da staccare prima del versamento", "pagina 1 / 1"}) {
        VERIFIER(it.contains(QString::fromUtf8(t)));
        if (!it.contains(QString::fromUtf8(t))) std::printf("italien : « %s » manque dans\n%s\n", t, qPrintable(it));
    }
    for (const char *t : {"détacher", "abzutrennen", "Separate", "Montant", "Monnaie"})
        VERIFIER(!it.contains(QString::fromUtf8(t)));
    const QString en = pdf_de(page_qr("en", true)) + pdf_de(page_qr("en", false));
    for (const char *t : {"Receipt", "Payment part", "Account / Payable to", "Reference", "Additional information",
                          "Payable by", "Payable by (name/address)", "Currency", "Amount", "Acceptance point",
                          "Separate before paying in", "page 1 / 1"}) {
        VERIFIER(en.contains(QString::fromUtf8(t)));
        if (!en.contains(QString::fromUtf8(t))) std::printf("anglais : « %s » manque dans\n%s\n", t, qPrintable(en));
    }
}

// Atelier 1.138 (grammaire 3.143, conception 7, § 9.2 et § 9.4) : « un choix de langue » dans la fenêtre d'exécution, un
// menu des langues, chacune dans sa langue ; le choisir redessine sur-le-champ l'écran ouvert et celui du dessous, la saisie
// et la ligne choisie gardées ; relancé, le programme s'ouvre dans la langue choisie. L'aperçu de l'onglet Écrans a son
// propre choix de langue, qui n'écrit rien ; « Choix de langue » se pose depuis la palette.
static void essai_du_choix_de_langue() {
    auto attendre = [](const std::function<bool()> &cond, int ms = 15000) {
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < ms && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        return cond();
    };
    auto ecrire = [](const QString &chemin, const QByteArray &octets) {
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(octets);
    };
    const QByteArray source =
        "L'application parle français et allemand.\n"
        "En allemand, « Enregistrer » se dit « Speichern ».\nEn allemand, « Saisie » se dit « Eingabe ».\n"
        "En allemand, « Autre écran » se dit « Anderer Bildschirm ».\nEn allemand, « 4 lettres » se dit « 4 Buchstaben ».\n"
        "En allemand, « Numéro » se dit « Nummer ».\nEn allemand, « payée » se dit « bezahlt ».\n"
        "En allemand, « ouverte » se dit « offen ».\nEn allemand, « francs » se dit « Franken ».\n"
        "Une facture, conservée, a :\n    un numéro (texte), unique,\n    un état (« ouverte » ou « payée »).\n"
        "Si le nombre de factures conservées est nul :\n"
        "    La f vaut une nouvelle facture :\n        Le numéro vaut « F1 ».\n        L'état vaut « payée ».\n    Conserver la f.\n"
        "    La g vaut une nouvelle facture :\n        Le numéro vaut « F2 ».\n        L'état vaut « ouverte ».\n    Conserver la g.\n"
        "L'écran x, « Saisie », montre :\n    un choix de langue,\n    un nom (texte), facultatif, avec l'indication « 4 lettres »,\n"
        "    la liste des factures conservées, avec le numéro et l'état,\n"
        "    un état (« ouverte » ou « payée »), « payée » au départ,\n"
        "    une remise (nombre), facultative, avec l'unité « francs »,\n"
        "    un bouton « Enregistrer »,\n    un bouton « Autre »,\n    un bouton « Fermer ».\n"
        "L'écran y, « Autre écran », montre :\n    un bouton « Fermer »,\n    un choix de langue.\n"
        "Quand on clique sur « Enregistrer » dans l'écran x :\n    Afficher « nom : » suivi du nom de l'écran.\n"
        "Quand on clique sur « Autre » dans l'écran x :\n    Ouvrir l'écran y.\n"
        "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n"
        "Quand on clique sur « Fermer » dans l'écran y :\n    Fermer l'écran.\n"
        "Ouvrir l'écran x.\n";
    QTemporaryDir dossier;
    const QString prog = dossier.filePath("langue.grym");
    ecrire(prog, source);
    VERIFIER(refus_de_compilation(prog).isEmpty());
    auto bouton = [](QWidget &w, const QString &t) -> QPushButton * {
        for (QPushButton *b : w.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
        return nullptr;
    };
    auto choix = [](QWidget &w) -> QComboBox * {
        for (QComboBox *c : w.findChildren<QComboBox *>()) if (c->objectName() == "choix-langue" && c->isVisible()) return c;
        return nullptr;
    };
    auto titre = [](QWidget &w) -> QString {
        for (QLabel *l : w.findChildren<QLabel *>("titre-ecran")) if (l->isVisible()) return l->text();
        return QString();
    };
    auto visible = [](QWidget &w, const QString &t) {
        for (QLabel *l : w.findChildren<QLabel *>()) if (l->isVisible() && l->text() == t) return true;
        return false;
    };
    auto nom = [](QWidget &w) -> QLineEdit * {   // la zone « nom » : la seule zone de texte visible sans unité
        for (QLineEdit *l : w.findChildren<QLineEdit *>())
            if (l->isVisible() && !qobject_cast<QComboBox *>(l->parent()) && l->parentWidget()
                && !l->parentWidget()->findChild<QLabel *>("unite"))
                return l;
        return nullptr;
    };
    auto table = [](QWidget &w) -> QTableWidget * {
        for (QTableWidget *t : w.findChildren<QTableWidget *>()) if (t->isVisible() && t->rowCount() == 2) return t;
        return nullptr;
    };
    auto pret = [](Execution &e) {   // l'écran attend un événement : son contenu est actif
        for (QScrollArea *s : e.findChildren<QScrollArea *>("defilement-ecran")) if (s->isVisible() && s->isEnabled()) return true;
        return false;
    };
    auto choisir = [](QComboBox *c, const QString &t) {
        const int i = c ? c->findText(t) : -1;
        if (i < 0) return;
        c->setCurrentIndex(i);
        emit c->activated(i);
    };
    {
        Execution e(prog);
        e.resize(1000, 800);
        e.show();
        e.demarrer();
        VERIFIER(attendre([&] { return choix(e) && bouton(e, "Enregistrer") && table(e) && pret(e); }));
        QComboBox *c = choix(e);
        VERIFIER(c && c->count() == 2 && c->itemText(0) == QString::fromUtf8("Français") && c->itemText(1) == "Deutsch"
                 && c->currentIndex() == 0);
        VERIFIER(titre(e) == "Saisie" && visible(e, "4 lettres") && visible(e, "francs"));
        // une saisie pas encore envoyée, la seconde ligne de la liste choisie, puis « Deutsch »
        QLineEdit *z = nom(e);
        VERIFIER(z != nullptr);
        if (z) { z->setText("Ana"); z->setModified(true); z->setFocus(); }
        QTableWidget *t = table(e);
        if (t)
            for (int r = 0; r < t->rowCount(); r++)
                if (t->item(r, 0) && t->item(r, 0)->data(Qt::UserRole).toInt() == 1) t->setCurrentCell(r, 0);
        choisir(c, "Deutsch");
        VERIFIER(attendre([&] { return bouton(e, "Speichern") && pret(e); }));
        VERIFIER(!bouton(e, "Enregistrer") && titre(e) == "Eingabe" && e.windowTitle() == "Eingabe");
        {   // 3.143 : « Envoyer », « Annuler », « Arrêter » de la fenêtre suivent la langue de session (langue_dite)
            bool senden = false, abbrechen = false, anhalten = false, envoyer_fr = false;
            for (QPushButton *b : e.findChildren<QPushButton *>()) {
                senden = senden || b->text() == "Senden";
                abbrechen = abbrechen || b->text() == "Abbrechen";
                anhalten = anhalten || b->text() == "Anhalten";
                envoyer_fr = envoyer_fr || b->text() == "Envoyer";
            }
            VERIFIER(senden && abbrechen && anhalten && !envoyer_fr);
        }
        VERIFIER(visible(e, "4 Buchstaben") && !visible(e, "4 lettres") && visible(e, "Franken") && !visible(e, "francs"));
        VERIFIER(choix(e) && choix(e)->currentText() == "Deutsch");
        VERIFIER(nom(e) && nom(e)->text() == "Ana");   // point 1 : la saisie reste
        t = table(e);
        VERIFIER(t && t->horizontalHeaderItem(0) && t->horizontalHeaderItem(0)->text() == "Nummer");
        VERIFIER(attendre([&] {   // les cellules arrivent après, dans la nouvelle langue ; la seconde ligne reste choisie
            QTableWidget *x = table(e);
            return x && x->currentRow() >= 0 && x->item(x->currentRow(), 0)
                   && x->item(x->currentRow(), 0)->data(Qt::UserRole).toInt() == 1 && x->item(x->currentRow(), 1)
                   && x->item(x->currentRow(), 1)->text() == "offen";
        }));
        {   // les valeurs permises de la zone (des boutons radio), dans la nouvelle langue, la valeur choisie gardée
            QRadioButton *bezahlt = nullptr;
            for (QRadioButton *r : e.findChildren<QRadioButton *>()) if (r->isVisible() && r->text() == "bezahlt") bezahlt = r;
            VERIFIER(bezahlt && bezahlt->isChecked());
        }
        // le bouton cliqué par son nom traduit fait le geste du programme ; la saisie y est arrivée
        if (QPushButton *b = bouton(e, "Speichern")) b->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("nom :Ana"); }));
        // point 2 : un écran par-dessus, en allemand ; y choisir « Français » redessine aussi celui du dessous
        VERIFIER(attendre([&] { return pret(e); }));
        if (QPushButton *b = bouton(e, "Autre")) b->click();
        VERIFIER(attendre([&] { return titre(e) == "Anderer Bildschirm" && pret(e); }));
        choisir(choix(e), QString::fromUtf8("Français"));
        VERIFIER(attendre([&] { return titre(e) == QString::fromUtf8("Autre écran") && pret(e); }));
        if (QPushButton *b = bouton(e, "Fermer")) b->click();
        VERIFIER(attendre([&] { return titre(e) == "Saisie" && pret(e); }));
        VERIFIER(bouton(e, "Enregistrer") && visible(e, "4 lettres") && nom(e) && nom(e)->text() == "Ana");
        VERIFIER(choix(e) && choix(e)->currentText() == QString::fromUtf8("Français"));
        // point 5 : la langue en cours, choisie : rien ne change
        choisir(choix(e), QString::fromUtf8("Français"));
        VERIFIER(attendre([&] { return pret(e); }) && bouton(e, "Enregistrer"));
        {   // un choix arrivé pendant le travail, quand l'écran change avant qu'il parte : il est jeté, et le menu de l'écran
            // recouvert redit la langue en cours (il montrait « Deutsch » alors que la session reste en français)
            QComboBox *cx = choix(e);
            VERIFIER(cx != nullptr);
            if (cx) {
                if (QPushButton *b = bouton(e, "Autre")) b->click();   // la machine travaille : le choix suivant est gardé
                choisir(cx, "Deutsch");
                VERIFIER(attendre([&] { return titre(e) == QString::fromUtf8("Autre écran") && pret(e); }));
                VERIFIER(cx->currentText() == QString::fromUtf8("Français"));
                VERIFIER(choix(e) && choix(e)->currentText() == QString::fromUtf8("Français"));
                if (QPushButton *b = bouton(e, "Fermer")) b->click();
                VERIFIER(attendre([&] { return titre(e) == "Saisie" && pret(e); }));
                VERIFIER(choix(e) && choix(e)->currentText() == QString::fromUtf8("Français") && bouton(e, "Enregistrer"));
            }
        }
        // l'allemand, puis l'application se ferme : la langue est rangée dans sa base
        choisir(choix(e), "Deutsch");
        VERIFIER(attendre([&] { return bouton(e, "Speichern") && pret(e); }));
        if (QPushButton *b = bouton(e, QString::fromUtf8("Schliessen"))) b->click();
        attendre([] { return false; }, 500);
    }
    {   // relancé : en allemand d'emblée
        Execution e(prog);
        e.resize(1000, 800);
        e.show();
        e.demarrer();
        VERIFIER(attendre([&] { return bouton(e, "Speichern") && pret(e); }));
        VERIFIER(titre(e) == "Eingabe" && choix(e) && choix(e)->currentText() == "Deutsch");
        if (QPushButton *b = bouton(e, QString::fromUtf8("Schliessen"))) b->click();
        attendre([] { return false; }, 500);
    }
    // L'aperçu de l'onglet Écrans (§ 9.4) : son propre choix de langue ; en allemand, le bouton traduit, et rien d'écrit
    {
        auto instantane = [&] {
            QMap<QString, QByteArray> r;
            QDirIterator it(dossier.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString f = it.next();
                QFile x(f);
                r.insert(f, x.open(QIODevice::ReadOnly) ? x.readAll() : QByteArray("?"));
            }
            return r;
        };
        OngletEcrans o;
        o.resize(1000, 700);
        o.show();
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &) { resultat = "geste"; });
        o.montrer(dossier.path());
        o.choisir_ecran("x");
        QApplication::processEvents();
        const QMap<QString, QByteArray> avant = instantane();
        QComboBox *langue = o.findChild<QComboBox *>("langue-apercu");
        VERIFIER(langue && langue->isVisible() && langue->count() == 2 && langue->currentIndex() == 0);
        int k_enregistrer = -1, k_choix = -1;
        const auto &els = o.ecrans().value(0).elements;
        for (int k = 0; k < els.size(); k++) {
            if (els[k].sorte == ELEMENT_BOUTON && els[k].texte == "Enregistrer") k_enregistrer = k;
            if (els[k].sorte == ELEMENT_LANGUE) k_choix = k;
        }
        VERIFIER(k_enregistrer >= 0 && k_choix >= 0);
        auto texte_bouton = [&]() {
            auto *b = qobject_cast<QPushButton *>(o.controle(k_enregistrer));
            return b ? b->text() : QString();
        };
        VERIFIER(texte_bouton() == "Enregistrer");
        {   // le choix de langue posé sur l'écran : ses langues, chacune dans sa langue
            auto *cc = qobject_cast<QComboBox *>(o.controle(k_choix));
            VERIFIER(cc && cc->count() == 2 && cc->itemText(1) == "Deutsch");
        }
        if (langue) choisir(langue, "Allemand");
        QApplication::processEvents();
        VERIFIER(texte_bouton() == "Speichern");
        VERIFIER(titre(o) == "Eingabe" && visible(o, "4 Buchstaben") && visible(o, "Franken"));
        if (auto *cc = qobject_cast<QComboBox *>(o.controle(k_choix))) VERIFIER(cc->currentText() == "Deutsch");
        VERIFIER(o.ecrans().value(0).elements.value(k_enregistrer).texte == "Enregistrer");   // le programme, lui, ne change pas
        o.montrer(dossier.path());   // relu (un geste, un autre onglet) : la langue de l'aperçu reste
        VERIFIER(texte_bouton() == "Speichern");
        VERIFIER(resultat == "pas de geste");
        VERIFIER(instantane() == avant);   // rien sur le disque : ni le programme, ni le tableau, ni la base
        if (langue) choisir(langue, QString::fromUtf8("Français"));
        QApplication::processEvents();
        VERIFIER(texte_bouton() == "Enregistrer");
    }
    {   // un programme qui ne se compile plus (ici : le fichier a disparu) : l'aperçu retombe en français, et le menu, le choix
        // de langue dessiné et le chrome le disent aussi, au lieu de rester sur « Allemand »
        QTemporaryDir d2;
        const QString p2 = d2.filePath("a.grym");
        ecrire(p2, "L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue,\n    un bouton « Enregistrer ».\n"
                   "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        o.resize(1000, 700);
        o.show();
        o.montrer(d2.path());
        o.choisir_ecran("x");
        QApplication::processEvents();
        QComboBox *langue = o.findChild<QComboBox *>("langue-apercu");
        VERIFIER(langue && langue->isVisible());
        QFile::remove(p2);
        if (langue) choisir(langue, "Allemand");
        QApplication::processEvents();
        VERIFIER(langue && langue->currentText() == QString::fromUtf8("Français"));
        VERIFIER(langue_du_chrome() == LANGUE_FRANCAIS);
        bool menu_francais = false;
        for (QComboBox *c : o.findChildren<QComboBox *>("choix-langue")) menu_francais = menu_francais || c->currentText() == QString::fromUtf8("Français");
        VERIFIER(menu_francais);
    }
    {   // le catalogue de l'aperçu ne se garde pas au-delà de ses sources : un fichier utilisé, ou le tableau des traductions,
        // modifié seul (par un tableur, par le volet) change l'aperçu allemand au dessin suivant
        auto apercu_allemand = [&](const QString &dossier_essai, const QByteArray &autre_fichier, const QString &nom_autre,
                                   const QByteArray &principal, const QByteArray &autre2, const QString &nom_autre2) {
            ecrire(dossier_essai + "/a.grym", principal);
            ecrire(dossier_essai + "/" + nom_autre, autre_fichier);
            OngletEcrans o;
            o.resize(1000, 700);
            o.show();
            o.montrer(dossier_essai);
            o.choisir_ecran("x");
            QApplication::processEvents();
            QComboBox *langue = o.findChild<QComboBox *>("langue-apercu");
            int k = -1;
            const auto &els = o.ecrans().value(0).elements;
            for (int q = 0; q < els.size(); q++) if (els[q].sorte == ELEMENT_BOUTON && els[q].texte == "Enregistrer") k = q;
            auto texte = [&]() {
                auto *b = qobject_cast<QPushButton *>(o.controle(k));
                return b ? b->text() : QString();
            };
            VERIFIER(langue && k >= 0);
            if (!langue || k < 0) { std::printf("DBG %s langue=%d k=%d n=%d\n", qPrintable(nom_autre), langue != nullptr, k, (int)o.ecrans().size()); return; }
            choisir(langue, "Allemand");
            QApplication::processEvents();
            VERIFIER(texte() == "Speichern");
            ecrire(dossier_essai + "/" + nom_autre2, autre2);   // seul l'autre fichier change
            choisir(langue, QString::fromUtf8("Français"));
            choisir(langue, "Allemand");
            QApplication::processEvents();
            VERIFIER(texte() == "Sichern");
        };
        QTemporaryDir d3;   // un fichier utilisé : un fichier de déclarations ne porte pas de traductions, mais s'il ne se compile plus,
                            // l'aperçu allemand ne peut plus venir du catalogue gardé
        {
            ecrire(d3.path() + "/t.grym", QString::fromUtf8("Une facture, conservée, a :\n    un numéro (texte).\n").toUtf8());
            ecrire(d3.path() + "/a.grym", QString::fromUtf8("Utiliser « t ».\nL'application parle français et allemand.\n"
                                                           "En allemand, « Enregistrer » se dit « Speichern ».\n"
                                                           "L'écran x montre :\n    un bouton « Enregistrer ».\n"
                                                           "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n").toUtf8());
            VERIFIER(refus_de_compilation(d3.path() + "/a.grym").isEmpty());
            OngletEcrans o;
            o.resize(1000, 700);
            o.show();
            o.montrer(d3.path());
            o.choisir_ecran("x");
            QApplication::processEvents();
            QComboBox *langue = o.findChild<QComboBox *>("langue-apercu");
            VERIFIER(langue != nullptr);
            if (langue) {
                choisir(langue, "Allemand");
                QApplication::processEvents();
                VERIFIER(langue->currentText() == "Allemand");
                ecrire(d3.path() + "/t.grym", QString::fromUtf8("Une facture, conservée, a :\n    un numéro (texte)\n    n'importe quoi.\n").toUtf8());   // seul t.grym change
                choisir(langue, QString::fromUtf8("Français"));
                choisir(langue, "Allemand");
                QApplication::processEvents();
                VERIFIER(langue->currentText() == QString::fromUtf8("Français"));   // la compilation a échoué : l'aperçu est revenu en français
            }
        }
        QTemporaryDir d4;
        apercu_allemand(d4.path(), QString::fromUtf8("Français;Allemand;Où\nEnregistrer;Speichern;\n").toUtf8(), "traductions.csv",
                        QString::fromUtf8("L'application parle français et allemand.\nLes traductions se lisent dans « traductions.csv ».\n"
                                          "L'écran x montre :\n    un bouton « Enregistrer ».\n"
                                          "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n").toUtf8(),
                        QString::fromUtf8("Français;Allemand;Où\nEnregistrer;Sichern;\n").toUtf8(), "traductions.csv");
    }
    {   // sans « L'application parle … » : pas de choix de langue sur l'aperçu
        QTemporaryDir d2;
        ecrire(d2.filePath("a.grym"), "L'écran x montre :\n    un bouton « Enregistrer ».\n"
                                      "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n");
        OngletEcrans o;
        o.show();
        o.montrer(d2.path());
        QComboBox *langue = o.findChild<QComboBox *>("langue-apercu");
        VERIFIER(!langue || !langue->isVisible());
    }
    // « Choix de langue » dans la palette : il écrit « un choix de langue » ; sans langues déclarées, le refus de la grammaire
    {
        QTemporaryDir d2;
        const QString p2 = d2.filePath("a.grym");
        const QByteArray avant = "L'application parle français et allemand.\nL'écran x montre :\n    un bouton « Enregistrer ».\n"
                                 "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\n";
        ecrire(p2, avant);
        OngletEcrans o;
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(d2.path());
        QPushButton *poser = nullptr;
        for (QPushButton *b : o.findChildren<QPushButton *>()) if (b->text() == "Choix de langue") poser = b;
        VERIFIER(poser != nullptr);
        if (poser) poser->click();
        VERIFIER(resultat.isEmpty());
        QFile f(p2);
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString ecrit = QString::fromUtf8(f.readAll());
        f.close();
        VERIFIER(ecrit.contains(QString::fromUtf8("    un bouton « Enregistrer »,\n    un choix de langue.\n")));
        if (!ecrit.contains(QString::fromUtf8("un choix de langue"))) std::printf("écrit :\n%s\n", qPrintable(ecrit));
        VERIFIER(!ecrit.contains(QString::fromUtf8("Quand on clique sur « un choix")));
        VERIFIER(refus_de_compilation(p2).isEmpty());
        VERIFIER(annuler_geste(g).isEmpty());
        QFile f2(p2);
        VERIFIER(f2.open(QIODevice::ReadOnly) && f2.readAll() == avant);
        QByteArray sans = avant;
        sans.replace("L'application parle français et allemand.\n", "");
        ecrire(p2, sans);
        o.montrer(d2.path());
        resultat = "pas de geste";
        if (poser) poser->click();
        VERIFIER(resultat.contains(QString::fromUtf8("« un choix de langue » demande « L'application parle … » en tête du programme.")));
        if (!resultat.contains("demande")) std::printf("résultat : %s\n", qPrintable(resultat));
        QFile f3(p2);
        VERIFIER(f3.open(QIODevice::ReadOnly) && f3.readAll() == sans);
    }
}

int main(int argc, char **argv) {
    // rien ne doit attendre un humain : ni la demande du micro à macOS, ni la visionneuse d'un document
    QElapsedTimer duree_des_essais;   // dite à la fin : ctest coupe l'essai à 20 minutes (CMakeLists.txt)
    duree_des_essais.start();
    guetter();
    qputenv("GRYMOIR_ESSAIS", "1");
    qputenv("GRYMOIR_SANS_APERCU", "1");
    qputenv("GRYM_MOT_DE_PASSE_BASE", "essai-essai");   // Praxis a sa base chiffrée (21 octobre 2026)
    QApplication app(argc, argv);
    // QSettings exige une organisation et un nom d'application ; sans eux, sous Windows, il ne lit ni n'écrit rien,
    // et les essais des réglages d'écoute échouaient là seulement (8 novembre 2026, 3.0.1)
    QApplication::setOrganizationName(QString::fromUtf8("GrymoiR essais"));
    QApplication::setApplicationName("test_atelier");
    if (qgetenv("GRYM_ESSAI_SEUL") == "boutons") {   // GRYM_ESSAI_SEUL=boutons : le mode « Arranger »
        essai_des_boutons_mobiles();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "vumetres") {   // GRYM_ESSAI_SEUL=vumetres : les vumètres de l'aperçu
        essai_des_vumetres();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "dessin") {   // GRYM_ESSAI_SEUL=dessin : les plans dessinés de la ligne de temps
        essai_du_dessin();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "fondus") {   // GRYM_ESSAI_SEUL=fondus : les poignées de fondu de la ligne de temps
        essai_des_fondus();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "traduction") {   // GRYM_ESSAI_SEUL=traduction : « Traduire… » (1.128)
        essai_de_la_traduction();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "langue") {   // GRYM_ESSAI_SEUL=langue : le choix de langue (1.138)
        essai_du_choix_de_langue();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "qr") {   // GRYM_ESSAI_SEUL=qr : le PDF d'une QR-facture dans sa langue (1.143)
        essai_de_la_qr_facture();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }
    if (qgetenv("GRYM_ESSAI_SEUL") == "film") {   // un seul essai, pour le mettre au point : GRYM_ESSAI_SEUL=film
        essai_du_film();
        std::printf("%d/%d tests réussis\n", total - echecs, total);
        return echecs ? 1 : 0;
    }

    // Coloration : chaque mot selon le lexeur ; les noms restent sans couleur
    VERIFIER(dessin("Le total vaut 12,50.") == "mm.......mmmm.nnnnno");
    VERIFIER(dessin("Si x > 3, afficher « a ».") == "cc...o.no.mmmmmmmm.ttttto");
    VERIFIER(dessin("Remarque : bonjour") == "rrrrrrrrrrrrrrrrrr");
    // Un bouton principal (2.14) : le rôle que la feuille du thème peint à la couleur d'accent
    {
        QVector<ElementVue> el(2);
        el[0].sorte = ELEMENT_BOUTON;
        el[0].texte = "Enregistrer";
        el[0].principal = true;
        el[1].sorte = ELEMENT_BOUTON;
        el[1].texte = "Fermer";
        VueEcran v = dessiner_ecran("Séance", el);
        VERIFIER(v.boutons.size() == 2 && v.boutons[0]->property("role").toString() == "principal"
                 && !v.boutons[1]->property("role").isValid());
        delete v.vue;
    }
    // Atelier 1.138 (3.143) : le choix de langue se dessine (seul, ou dans un menu) ; retraduire_ecran change les textes d'un
    // écran dessiné sans le refaire : la saisie, l'onglet, le choix gardés
    {
        auto el_ = [](int sorte, const QString &texte) { ElementVue x; x.sorte = sorte; x.texte = texte; return x; };
        QVector<ElementVue> el = {el_(ELEMENT_MENU, "Fichier"), el_(ELEMENT_BOUTON, "Ouvrir"), el_(ELEMENT_LANGUE, "fr"),
                                  el_(ELEMENT_FIN_DE_BLOC, ""), el_(ELEMENT_ONGLETS, ""), el_(ELEMENT_ONGLET, "Identité"),
                                  el_(ELEMENT_GROUPE, "Adresse"), el_(ELEMENT_ZONE, "Ville"), el_(ELEMENT_ZONE, "Statut"),
                                  el_(ELEMENT_FIN_DE_BLOC, ""), el_(ELEMENT_FIN_DE_BLOC, ""), el_(ELEMENT_FIN_DE_BLOC, ""),
                                  el_(ELEMENT_LANGUE, "fr"), el_(ELEMENT_BOUTON, "Enregistrer")};
        el[2].choix = el[12].choix = QStringList{"fr", "de"};
        el[7].type = "texte";
        el[7].indication = "En toutes lettres";
        el[8].type = "texte";
        el[8].choix = QStringList{"actif", "suspendu", "retiré", "parti", "mort"};   // cinq : un menu
        VueEcran v = dessiner_ecran("Membre", el);
        auto *seul = qobject_cast<QComboBox *>(v.controles[12]);
        VERIFIER(seul && seul->objectName() == "choix-langue" && seul->count() == 2 && seul->itemText(0) == QString::fromUtf8("Français")
                 && seul->itemData(1).toString() == "de" && seul->currentIndex() == 0 && seul->accessibleName() == "Langue");
        auto *cache = qobject_cast<QComboBox *>(v.controles[2]);
        auto *sous = cache ? qobject_cast<QMenu *>(cache->property("menu-langue").value<QObject *>()) : nullptr;
        VERIFIER(sous && sous->title() == "Langue" && sous->actions().size() == 2 && sous->actions()[0]->isChecked()
                 && sous->actions()[1]->text() == "Deutsch");
        int active = -1;
        if (cache) QObject::connect(cache, &QComboBox::activated, [&](int i) { active = i; });
        if (sous) sous->actions()[1]->trigger();   // l'action du menu choisit dans le menu des langues caché
        VERIFIER(active == 1);
        auto *ville = qobject_cast<QLineEdit *>(v.zones[7]);
        if (ville) ville->setText("Bulle");
        auto *statut = qobject_cast<QComboBox *>(v.zones[8]);
        if (statut) statut->setCurrentIndex(2);
        QVector<ElementVue> de = el;
        de[0].texte = "Datei";
        de[1].texte = "Öffnen";
        de[1].source = "Ouvrir";
        de[2].texte = de[12].texte = "de";
        de[5].texte = "Identität";
        de[6].texte = "Anschrift";
        de[7].texte = "Ort";
        de[7].indication = "Ausgeschrieben";
        de[8].texte = "Status";
        de[8].choix = QStringList{"aktiv", "ausgesetzt", "ausgetreten", "gegangen", "tot"};
        de[13].texte = "Speichern";
        retraduire_ecran(v.vue, v.controles, v.tables, v.zones, "Mitglied", de);
        VERIFIER(v.titre->text() == "Mitglied");
        auto *barre = v.vue->findChild<QMenuBar *>();
        VERIFIER(barre && barre->actions().value(0) && barre->actions()[0]->text() == "Datei");
        auto *ouvrir = qobject_cast<QPushButton *>(v.controles[1]);
        auto *action = ouvrir ? qobject_cast<QAction *>(ouvrir->property("action").value<QObject *>()) : nullptr;
        VERIFIER(ouvrir && ouvrir->text() == QString::fromUtf8("Öffnen") && action && action->text() == QString::fromUtf8("Öffnen")
                 && ouvrir->property("source").toString() == "Ouvrir");
        VERIFIER(sous && sous->title() == "Sprache" && sous->actions()[1]->isChecked());
        VERIFIER(seul && seul->currentIndex() == 1 && seul->property("langue").toString() == "de" && seul->accessibleName() == "Sprache");
        auto *onglets = qobject_cast<QTabWidget *>(v.controles[4]);
        VERIFIER(onglets && onglets->tabText(0) == QString::fromUtf8("Identität"));
        auto *groupe = qobject_cast<QGroupBox *>(v.controles[6]);
        VERIFIER(groupe && groupe->title() == "Anschrift");
        bool libelle = false, indication = false;
        for (QLabel *l : v.controles[7]->findChildren<QLabel *>()) {
            libelle |= l->text() == "Ort *";   // l'astérisque d'une zone à remplir reste
            indication |= l->objectName() == "indication" && l->text() == "Ausgeschrieben";
        }
        VERIFIER(libelle && indication && ville && ville->text() == "Bulle");
        VERIFIER(statut && statut->currentIndex() == 2 && statut->currentText() == "ausgesetzt");
        VERIFIER(qobject_cast<QPushButton *>(v.controles[13]) && qobject_cast<QPushButton *>(v.controles[13])->text() == "Speichern");
        delete v.vue;
    }
    // 3.64 : le registre des sigles (§ 2.4) est à chaque fil. L'éditeur (fil de l'interface) et une exécution (son fil)
    // analysent chacun leur programme : avant, ils partageaient une table globale sans verrou, que l'un agrandissait
    // pendant que l'autre y écrivait (plantage de test_atelier, 30 novembre 2026), et dont l'un effaçait les sigles de
    // l'autre en commençant son analyse.
    {
        sigles_oublier();
        sigle_retenir("gln");
        auto lire = [](const char *nom) {
            char *t = texte_avec_sigles(nom);
            const QString r = QString::fromUtf8(t);
            free(t);
            return r;
        };
        VERIFIER(lire("numéro gln") == QString::fromUtf8("numéro GLN"));
        QString vu_dans_le_fil, tva_dans_le_fil;
        std::thread fil([&] {
            vu_dans_le_fil = lire("numéro gln");   // un fil neuf n'a vu aucun programme : aucun sigle
            sigle_retenir("tva");
            tva_dans_le_fil = lire("taux tva");
            sigles_oublier();                      // une analyse qui commence dans ce fil
        });
        fil.join();
        VERIFIER(vu_dans_le_fil == QString::fromUtf8("numéro gln"));
        VERIFIER(tva_dans_le_fil == QString::fromUtf8("taux TVA"));
        VERIFIER(lire("numéro gln") == QString::fromUtf8("numéro GLN"));   // l'oubli du fil n'a pas touché celui-ci
        VERIFIER(lire("taux tva") == QString::fromUtf8("taux tva"));
        // deux fils qui notent sans relâche, chacun ses mots : avant, la table partagée se corrompait
        std::atomic<int> justes{0};
        auto marteler = [&](char lettre) {
            bool bon = true;
            for (int tour = 0; tour < 40; tour++) {
                sigles_oublier();
                for (int k = 0; k < 600; k++) {
                    const std::string mot = std::string(1, lettre) + std::to_string(k);
                    if (k % 2) sigle_retenir(mot.c_str());
                    else sigle_dementir(mot.c_str());
                }
                const std::string nom = std::string(1, lettre) + "7 " + std::string(1, lettre) + "8";
                char *t = texte_avec_sigles(nom.c_str());
                bon = bon && std::string(t) == std::string(1, static_cast<char>(lettre - 32)) + "7 " + std::string(1, lettre) + "8";
                free(t);
            }
            sigles_oublier();
            if (bon) justes++;
        };
        std::thread a(marteler, 'a'), b(marteler, 'b');
        a.join();
        b.join();
        VERIFIER(justes == 2);
        sigles_oublier();
    }

    // 3.64 (grammaire § 23.9) : un échec d'échéance que la base n'a pas encore montré s'ouvre dans une fenêtre qui n'arrête
    // rien, à l'ouverture du programme, une fois ; au lancement suivant, plus rien
    {
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("e.grym");
        const QByteArray source = QString::fromUtf8("Un rappel, conservé, a : un texte (texte).\nToutes les 15 minutes :\n    Afficher 1 ÷ 0.\n"
                                                    "L'écran d'accueil, « Accueil », montre :\n    le texte « Bonjour ».\n"
                                                    "Ouvrir l'écran d'accueil.\n").toUtf8();
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(source);
        }
        {   // l'échéance échoue sans personne, comme sous le veilleur
            Portee *portee = portee_creer();
            Programme p = {};
            Diagnostic d = {};
            VERIFIER(analyser(source.constData(), (size_t)source.size(), portee, 0, &p, &d));
            compilateur_mode_echeance("toutes les 15 minutes");
            Module *module = compiler(&p, &d);
            compilateur_mode_echeance(nullptr);
            VERIFIER(module != nullptr);
            Machine *m = machine_creer();
            machine_base(m, dossier.filePath("e.grymd").toUtf8().constData());
            Chaine sortie = {};
            VERIFIER(machine_executer_echeance(m, module, "toutes les 15 minutes", "2027-03-15T07:15", &sortie, &d) == -1);
            free(sortie.d);
            diagnostic_liberer(&d);
            machine_detruire(m);
            module_detruire(module);
            programme_liberer(&p);
            portee_detruire(portee);
        }
        for (int lancement = 0; lancement < 2; lancement++) {
            Execution e(chemin);
            e.show();
            e.demarrer();
            auto accueil = [&] {
                for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == "Bonjour") return true;
                return false;
            };
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 20000 && !accueil()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(accueil());
            for (int k = 0; k < 10; k++) QApplication::processEvents(QEventLoop::AllEvents, 20);
            const QList<QMessageBox *> boites = e.findChildren<QMessageBox *>("echec_echeance");
            if (lancement == 0) {
                VERIFIER(boites.size() == 1);
                VERIFIER(!boites.isEmpty() && !boites[0]->isModal()
                         && boites[0]->text() == QString::fromUtf8("L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:15 a échoué : "
                                                                   "Division par zéro (ligne 3). Rien n'a été écrit."));
                for (QMessageBox *b : boites) b->close();
            } else VERIFIER(boites.isEmpty());   // montré une fois : la base s'en souvient
        }
    }
    // Un bouton à côté du titre (2.17) : sur la ligne du titre, pas dans la rangée du bas
    {
        QVector<ElementVue> el(2);
        el[0].sorte = ELEMENT_BOUTON;
        el[0].texte = "Nouvelle séance";
        el[0].a_cote_du_titre = true;
        el[1].sorte = ELEMENT_BOUTON;
        el[1].texte = "Fermer";
        VueEcran v = dessiner_ecran("Bonjour", el);
        auto *pile = qobject_cast<QVBoxLayout *>(v.vue->layout());
        QHBoxLayout *ligne = nullptr;
        for (int k = 0; pile && k < pile->count(); k++)
            if (auto *h = qobject_cast<QHBoxLayout *>(pile->itemAt(k)->layout()); h && h->indexOf(v.titre) >= 0) ligne = h;
        VERIFIER(ligne && ligne->indexOf(v.boutons[0]) >= 0 && ligne->indexOf(v.boutons[1]) < 0);
        delete v.vue;
    }
    // Un groupe en couleur inversée (2.18) : le rôle que la feuille peint à l'encre de l'accent
    {
        QVector<ElementVue> el(3);
        el[0].sorte = ELEMENT_GROUPE;
        el[0].texte = "Prix proposé";
        el[0].inverse = true;
        el[1].sorte = ELEMENT_TEXTE;
        el[1].texte = "70";
        el[2].sorte = ELEMENT_FIN_DE_BLOC;
        VueEcran v = dessiner_ecran("Séance", el);
        auto *g = qobject_cast<QGroupBox *>(v.controles.value(0));
        VERIFIER(g && g->property("role").toString() == "inverse");
        delete v.vue;
    }
    // Un texte en petites capitales (2.20)
    {
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_TEXTE;
        el[0].texte = "Aujourd'hui";
        el[0].capitales = true;
        VueEcran v = dessiner_ecran("Accueil", el);
        auto *l = qobject_cast<QLabel *>(v.controles.value(0));
        VERIFIER(l && l->property("niveau").toString() == "capitales" && l->font().capitalization() == QFont::AllUppercase);
        delete v.vue;
    }
    // Des tuiles (2.15) : une grille de quatre colonnes, chaque tuile son titre, sa description, son image
    {
        QVector<ElementVue> el(3);
        for (int k = 0; k < 2; k++) {
            el[k].sorte = ELEMENT_BOUTON;
            el[k].tuile = true;
            el[k].texte = k ? "Soins" : "Clients";
        }
        el[0].indication = "Fiches et historiques";
        QFile coeur(QString(GRYM_SOURCE) + "/vendor/lucide/check.svg");
        VERIFIER(coeur.open(QIODevice::ReadOnly));
        el[0].octets = coeur.readAll();
        el[2].sorte = ELEMENT_BOUTON;
        el[2].texte = "Fermer";
        VueEcran v = dessiner_ecran("Accueil", el);
        VERIFIER(v.boutons.size() == 3 && v.boutons[0]->property("role").toString() == "tuile");
        auto *g = v.boutons[0]->parentWidget() ? qobject_cast<QGridLayout *>(v.boutons[0]->parentWidget()->layout()) : nullptr;
        VERIFIER(g && g->indexOf(v.boutons[1]) >= 0 && g->columnCount() == 4);
        QStringList textes;
        for (QLabel *l : v.boutons[0]->findChildren<QLabel *>()) if (!l->text().isEmpty()) textes << l->text();
        VERIFIER(textes.contains("Clients") && textes.contains("Fiches et historiques"));
        bool image = false;
        for (QLabel *l : v.boutons[0]->findChildren<QLabel *>()) image |= !l->pixmap().isNull();
        VERIFIER(image);
        VERIFIER(g && g->indexOf(v.boutons[2]) < 0);   // un bouton ordinaire ne rejoint pas la grille
        delete v.vue;
    }
    // Les projets du dépôt : trouvés depuis le dossier de construction, rien autour d'une application installée
    {
        bool trouve = false;
        const QStringList p = projets_du_depot(QString(GRYM_SOURCE) + "/construction", &trouve);
        VERIFIER(trouve && p.size() >= 6);
        bool cabinet = false, neutre = false, charge = false;   // un groupe : projets/Praxis/Nicolas, …/Praxis, …/Test de charge
        for (const QString &x : p) {
            cabinet |= x.endsWith("/projets/Praxis/Nicolas");
            neutre |= x.endsWith("/projets/Praxis/Praxis");
            charge |= x.endsWith("/projets/Praxis/Test de charge");
        }
        VERIFIER(cabinet && neutre && charge);
    }
    {   // un groupe où l'atelier a laissé un projet.grymatelier, sans programme : ses projets restent trouvés (24 octobre 2026)
        QTemporaryDir d;
        QDir().mkpath(d.filePath("src/atelier"));
        for (const char *x : {"projets/A", "projets/G/B", "projets/G/C"}) QDir().mkpath(d.filePath(x));
        for (const char *x : {"projets/A/projet.grymatelier", "projets/A/a.grym", "projets/G/projet.grymatelier",
                              "projets/G/B/projet.grymatelier", "projets/G/B/b.grym", "projets/G/C/projet.grymatelier",
                              "projets/G/C/c.grym"}) {
            QFile f(d.filePath(x));
            VERIFIER(f.open(QIODevice::WriteOnly));
        }
        bool trouve = false;
        const QStringList p = projets_du_depot(d.path(), &trouve);
        VERIFIER(trouve && p.size() == 3);
        VERIFIER(p.size() == 3 && p[0].endsWith("/projets/A") && p[1].endsWith("/projets/G/B") && p[2].endsWith("/projets/G/C"));
        // un groupe s'ouvre en choisissant sa version ; un projet n'est pas un groupe (24 octobre 2026)
        const QStringList g = projets_du_groupe(d.filePath("projets/G"));
        VERIFIER(g.size() == 2 && g[0].endsWith("/projets/G/B") && g[1].endsWith("/projets/G/C"));
        VERIFIER(projets_du_groupe(d.filePath("projets/A")).isEmpty());
        QTemporaryDir ailleurs;
        VERIFIER(projets_du_depot(ailleurs.path(), &trouve).isEmpty() && !trouve);
    }
    // Le tri d'une cellule de liste (§ 22.1) : par la valeur, comme on la lit
    {
        auto avant = [](const char *a, const char *b) {
            return CelluleTriable(QString::fromUtf8(a)) < CelluleTriable(QString::fromUtf8(b));
        };
        VERIFIER(avant("70", "130") && !avant("130", "70"));
        VERIFIER(avant("999,95", "1'234,50") && avant("−3", "2"));
        VERIFIER(avant("15.09.2025", "01.03.2026") && avant("9:30", "14:05"));
        VERIFIER(avant("", "70") && avant("Anne", "Bruno") && avant("élodie", "Fabien"));
    }
    // 3.143 : le chrome suit la langue de session : « Keine Angabe », « Pflichtfeld », le calendrier de_CH, le tri allemand ; à la
    // bascule (retraduire_ecran), les info-bulles changent sans que l'écran soit refait
    {
        auto el_ = [](int sorte, const QString &texte) { ElementVue x; x.sorte = sorte; x.texte = texte; return x; };
        QVector<ElementVue> el = {el_(ELEMENT_ZONE, "Statut"), el_(ELEMENT_ZONE, "Naissance"), el_(ELEMENT_ZONE, "Dossier")};
        el[0].type = "texte";
        el[0].choix = QStringList{"actif", "retraité"};
        el[0].facultatif = true;   // des boutons radio, « — » pour l'absence
        el[1].type = "date";
        el[2].type = "texte";
        el[2].dossier = true;   // obligatoire (ni facultatif ni lecture seule), avec l'icône du dossier
        definir_langue_chrome("fr");
        VERIFIER(texte_chrome(CH_AUCUNE_VALEUR) == "Aucune valeur" && locale_du_chrome().name() == "fr_CH");
        VueEcran v = dessiner_ecran("Membre", el);
        auto aucune = [&]() -> QString {
            for (QAbstractButton *b : v.zones[0]->findChildren<QAbstractButton *>())
                if (b->property("valeur").toString().isEmpty()) return b->toolTip();
            return QString("?");
        };
        auto calendrier = [&]() -> QString {
            const auto l = v.zones[1]->findChildren<QAction *>("calendrier");
            return l.isEmpty() ? QString("?") : l[0]->toolTip();
        };
        auto dossier = [&]() -> QString {
            const auto l = v.zones[2]->findChildren<QAction *>("choix-dossier");
            return l.isEmpty() ? QString("?") : l[0]->toolTip();
        };
        auto obligatoire = [&]() -> QString {
            for (QLabel *l : v.vue->findChildren<QLabel *>())
                if (l->property("niveau").toString() == "etiquette" && l->text().startsWith("Dossier")) return l->toolTip();
            return QString("?");
        };
        VERIFIER(aucune() == "Aucune valeur" && calendrier() == "Choisir dans le calendrier");
        VERIFIER(dossier() == "Choisir un dossier" && obligatoire() == "Obligatoire");
        definir_langue_chrome("de");   // ce que la machine dit à « Passer l'application en allemand »
        VERIFIER(langue_du_chrome() == LANGUE_ALLEMAND && texte_chrome(CH_AUCUNE_VALEUR) == "Keine Angabe");
        VERIFIER(texte_chrome(CH_OBLIGATOIRE) == "Pflichtfeld" && locale_du_chrome().name() == "de_CH");
        retraduire_ecran(v.vue, v.controles, v.tables, v.zones, "Mitglied", el);
        VERIFIER(aucune() == "Keine Angabe" && calendrier() == "Im Kalender wählen");
        VERIFIER(dossier() == QString::fromUtf8("Ordner wählen") && obligatoire() == "Pflichtfeld");
        VERIFIER(texte_chrome(CH_ARRETER) == "Anhalten" && texte_chrome(CH_EN_COURS) == QString::fromUtf8("Läuft…"));   // la fenêtre d'exécution
        auto avant = [](const char *a, const char *b) {
            return CelluleTriable(QString::fromUtf8(a)) < CelluleTriable(QString::fromUtf8(b));
        };
        VERIFIER(avant("Äpfel", "Birne") && !avant("Birne", "Äpfel") && avant("Anne", "Bruno"));   // « ä » avec « a »
        delete v.vue;
        VueEcran w = dessiner_ecran("Mitglied", el);   // un écran ouvert en allemand : dès le dessin
        VERIFIER(w.zones[1] && !w.zones[1]->findChildren<QAction *>("calendrier").isEmpty()
                 && w.zones[1]->findChildren<QAction *>("calendrier")[0]->toolTip() == "Im Kalender wählen");
        delete w.vue;
        definir_langue_chrome("it");
        VERIFIER(locale_du_chrome().name() == "it_CH" && texte_chrome(CH_OUVRIR) == "Apri ");
        definir_langue_chrome("en");
        VERIFIER(locale_du_chrome().name() == "en_GB" && texte_chrome(CH_ECRIRE_A) == "Write to ");
        definir_langue_chrome("fr");   // sans « L'application parle … » : le français, comme avant
        VERIFIER(texte_chrome(CH_ECRIRE_A) == QString::fromUtf8("Écrire à "));
    }
    // « suivi » après « de » : un mot de nom, sans couleur ; « suivi de », l'opérateur (§ 4.4)
    VERIFIER(dessin("Le x vaut le tarif de suivi du s suivi de « a ».") == "mm...mmmm.mm.......mm.......mm...mmmmm.mm.ttttto");
    VERIFIER(dessin("La date vaut 21.09.2026.") == "mm......mmmm.ddddddddddo");
    VERIFIER(dessin("Le [frais et port] vaut 1.") == "mm.NNNNNNNNNNNNNNN.mmmm.no");
    // points de code hors du plan de base : l'emoji compte pour deux unités UTF-16
    VERIFIER(dessin("Afficher « 😀 » puis 1.") == "mmmmmmmm.tttttt.mmmm.no");
    // une erreur du lexeur marque la fin de la ligne
    VERIFIER(dessin("Le x vaut 3.5.").endsWith("aaaa"));
    // forme compacte : mots-clés à souligné, noms à soulignés sans couleur
    VERIFIER(dessin("_si prix_unitaire > 3 _alors", true) == "ccc...............o.n.cccccc");

    // Thème : cinq accents, rose et orange écartés ; chaque contraste déclaré se recalcule et tient son seuil
    {
        Theme &t = Theme::courant();
        VERIFIER(t.accents() == QStringList({"bleue", "verte", "turquoise", "violette", "grise"}));
        const QString ecarts = t.verifier_contrastes();
        if (!ecarts.isEmpty()) std::printf("%s", qPrintable(ecarts));
        VERIFIER(ecarts.isEmpty());
        VERIFIER(qAbs(Theme::contraste(QColor("#ffffff"), QColor("#000000")) - 21.0) < 1e-9);
        // une feuille complète pour chaque mode et chaque accent, sans jeton restant
        for (Theme::Mode m : {Theme::Clair, Theme::Sombre})
            for (const QString &a : t.accents()) {
                const QString f = t.feuille(m, a);
                VERIFIER(!f.isEmpty() && !f.contains('@') && f.contains("QPushButton"));
            }
        VERIFIER(t.feuille(Theme::Clair, "bleue").contains("#1F5AC7"));
        VERIFIER(t.feuille(Theme::Sombre, "verte").contains("#66C991"));
        // appliquer change la palette, la coloration suit ; un accent inconnu laisse l'accent en place
        t.installer(app);
        t.appliquer(Theme::Sombre, "violette");
        VERIFIER(QApplication::palette().color(QPalette::Window) == QColor("#1B1613"));
        VERIFIER(t.couleur("accent") == QColor("#B9A5FF"));
        t.appliquer(Theme::Sombre, "orange");
        VERIFIER(t.accent() == "violette");
        VERIFIER(t.couleur("n'existe pas") == QColor(Qt::magenta));
        QTextDocument doc("Le x vaut 21.09.2026.");
        Coloration c(&doc, false);
        c.rehighlight();
        auto couleur_a = [&doc](int pos) {
            for (const auto &r : doc.firstBlock().layout()->formats())
                if (pos >= r.start && pos < r.start + r.length) return r.format.foreground().color();
            return QColor();
        };
        VERIFIER(couleur_a(12) == t.couleur("syntaxe-date"));
        t.appliquer(Theme::Clair, "bleue");
        VERIFIER(couleur_a(12) == QColor("#8F4400"));
        VERIFIER(QApplication::font().family() == "Atkinson Hyperlegible Next");
    }

    // Dessin d'un écran (T2) : marges, écarts et hauteurs viennent des jetons ; libellé au-dessus de sa zone ;
    // le message d'erreur sous le titre
    {
        Theme &t = Theme::courant();
        VERIFIER(t.mesure("marge-ecran") == 24 && t.mesure("cote-a-cote") == 16 && t.mesure("hauteur-ligne") == 32);
        VERIFIER(t.mesure("rayon-controle") == 8 && t.mesure("trait-focus") == 2);
        QVector<ElementVue> el(6);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Pays";
        el[0].type = "texte";
        el[1].sorte = ELEMENT_COTE_A_COTE;
        el[2].sorte = ELEMENT_LISTE;
        el[2].colonnes = QStringList({"Nom", "Naissance"});
        el[3].sorte = ELEMENT_TEXTE;
        el[3].texte = "À droite";
        el[4].sorte = ELEMENT_FIN_DE_BLOC;
        el[5].sorte = ELEMENT_BOUTON;
        el[5].texte = "Fermer";
        VueEcran v = dessiner_ecran("Catalogue", el);
        auto *pile = qobject_cast<QVBoxLayout *>(v.vue->layout());
        VERIFIER(pile && pile->contentsMargins() == QMargins(24, 24, 24, 24) && pile->spacing() == 8);
        VERIFIER(pile->itemAt(0)->widget() == v.titre && pile->itemAt(1)->widget() == v.erreur);
        VERIFIER(v.titre->property("niveau").toString() == "ecran" && v.titre->textFormat() == Qt::PlainText);
        VERIFIER(v.erreur->property("message").toString() == "erreur" && v.erreur->isHidden());
        // la zone : un conteneur, libellé au-dessus, le contrôle dessous
        auto *rang = qobject_cast<QVBoxLayout *>(v.controles[0]->layout());
        VERIFIER(rang && rang->count() == 2);
        auto *libelle = qobject_cast<QLabel *>(rang->itemAt(0)->widget());
        VERIFIER(libelle && libelle->text() == "Pays *" && libelle->property("niveau").toString() == "etiquette");
        VERIFIER(rang->itemAt(1)->widget() == v.zones[0] && libelle->buddy() == v.zones[0]);
        // le bloc côte à côte, ses écarts ; la liste, sa hauteur de ligne et ses titres à gauche
        QHBoxLayout *cote = nullptr;
        for (int k = 0; k < pile->count(); k++)
            if (auto *h = qobject_cast<QHBoxLayout *>(pile->itemAt(k)->layout()); h && h->indexOf(v.tables[2]) >= 0) cote = h;
        VERIFIER(cote && cote->spacing() == 16);
        VERIFIER(v.tables[2]->verticalHeader()->defaultSectionSize() == 32 && !v.tables[2]->showGrid());
        VERIFIER(v.tables[2]->horizontalHeader()->defaultAlignment() == (Qt::AlignLeft | Qt::AlignVCenter));
        VERIFIER(v.boutons.size() == 1 && v.boutons[0]->text() == "Fermer");
        // une case à cocher porte son libellé, sans étiquette au-dessus
        QVector<ElementVue> el2(1);
        el2[0].sorte = ELEMENT_ZONE;
        el2[0].texte = "Actif";
        el2[0].type = "vrai ou faux";
        VueEcran v2 = dessiner_ecran("Réglages", el2);
        VERIFIER(v2.controles[0]->layout()->count() == 1 && qobject_cast<QCheckBox *>(v2.zones[0])->text() == "Actif");
        // un logo : à gauche du titre, à la hauteur demandée, ses proportions gardées
        QPixmap logo(10, 20);
        logo.fill(Qt::red);
        VueEcran v3 = dessiner_ecran("Accueil", el2, logo, 64);
        VERIFIER(v3.logo && qRound(v3.logo->pixmap().height() / v3.logo->pixmap().devicePixelRatio()) == 64);
        VERIFIER(qRound(v3.logo->pixmap().width() / v3.logo->pixmap().devicePixelRatio()) == 32);
        auto *entete = qobject_cast<QHBoxLayout *>(v3.vue->layout()->itemAt(0)->layout());
        VERIFIER(entete && entete->itemAt(0)->widget() == v3.logo && entete->itemAt(1)->widget() == v3.titre);
        VERIFIER(v3.vue->layout()->itemAt(1)->widget() == v3.erreur);
        VERIFIER(!v.logo);
        delete v.vue;
        delete v2.vue;
        delete v3.vue;
    }
    // 3.133 : une traduction (ou un texte du développeur) qui ressemble à du HTML s'affiche telle qu'écrite : texte fixe,
    // libellé, indication et unité d'une zone, titre et description d'une tuile, message d'erreur, tous en texte brut
    {
        const QString riche = QString::fromUtf8("<b>x</b>");
        QVector<ElementVue> el(3);
        el[0].sorte = ELEMENT_TEXTE;
        el[0].texte = riche;
        el[1].sorte = ELEMENT_ZONE;
        el[1].texte = riche;
        el[1].type = "texte";
        el[1].indication = riche;
        el[1].unite = riche;
        el[1].facultatif = true;   // sans astérisque : le libellé est le texte même
        el[2].sorte = ELEMENT_BOUTON;
        el[2].tuile = true;
        el[2].texte = riche;
        el[2].indication = riche;
        VueEcran v = dessiner_ecran(riche, el);
        int vues = 0, brutes = 0;
        for (QLabel *l : v.vue->findChildren<QLabel *>()) {
            if (l->text() != riche) continue;
            vues++;
            brutes += l->textFormat() == Qt::PlainText;
        }
        VERIFIER(vues == 7 && brutes == vues);   // titre, texte fixe, libellé, indication, unité, titre et description de la tuile
        if (vues != 7 || brutes != vues) fprintf(stderr, "texte brut : %d étiquettes, %d en texte brut\n", vues, brutes);
        VERIFIER(v.erreur->textFormat() == Qt::PlainText);
        delete v.vue;
    }

    // Aide en contexte : le mot au curseur désigne sa section ; chaque section de la table existe dans la grammaire
    {
        VERIFIER(section_au_curseur("Selon le mois :", 2) == "10.5");
        VERIFIER(section_au_curseur("    _selon mois", 7) == "10.5");                   // forme compacte
        VERIFIER(section_au_curseur("Pour chaque mois de 1 à 12 :", 1) == "10.3");      // « Pour » suivi de « chaque »
        VERIFIER(section_au_curseur("Pour relancer un client :", 1) == "9.2");          // une action
        VERIFIER(section_au_curseur("Chaque stock conservé vérifie :", 2) == "16.14");  // une règle
        VERIFIER(section_au_curseur("Tant que x > 0 :", 6) == "10.1");                  // « que » après « tant »
        VERIFIER(section_au_curseur("_tant_que x > 0", 3) == "10.1");
        VERIFIER(section_au_curseur("Les écrans ont la couleur verte.", 1) == "22.5");
        VERIFIER(section_au_curseur("Les nombres s'affichent à la suisse.", 1) == "4.1");
        VERIFIER(section_au_curseur("Ouvrir l'écran d'accueil.", 10) == "22.3");
        VERIFIER(section_au_curseur("Afficher aujourd'hui.", 11) == "14.3");
        VERIFIER(section_au_curseur("Afficher d + 3 mois.", 16) == "14.2");
        VERIFIER(section_au_curseur("Le total vaut 3.", 10) == "2.1");
        VERIFIER(section_au_curseur("Le total vaut 3.", 4).isEmpty());                  // un nom du programme
        VERIFIER(section_au_curseur("", 0).isEmpty());
        Aide aide;
        for (const QString &s : sections_de_l_aide_en_contexte()) {
            if (!aide.aller_au_titre(s)) std::printf("section introuvable : %s\n", qPrintable(s));
            VERIFIER(aide.aller_au_titre(s));
        }
        VERIFIER(aide.aller_au_titre("10.5") && aide.texte()->textCursor().block().text().startsWith("10.5 Selon"));
    }

    // Nouveau fichier : « .grym » ajouté, jamais d'écrasement, pas de dossier dans le nom ; le guide embarqué
    {
        QTemporaryDir d;
        QString erreur;
        const QString c = creer_fichier(d.path(), "association", &erreur);
        VERIFIER(c == QDir(d.path()).filePath("association.grym") && QFileInfo(c).isFile() && QFileInfo(c).size() == 0);
        VERIFIER(creer_fichier(d.path(), "association.grym", &erreur).isEmpty() && erreur.contains("jamais écrasé"));
        VERIFIER(creer_fichier(d.path(), "outils.grymc", &erreur) == QDir(d.path()).filePath("outils.grymc"));
        VERIFIER(creer_fichier(d.path(), "a/b", &erreur).isEmpty() && creer_fichier(d.path(), "  ", &erreur).isEmpty());
        Aide guide(nullptr, ":/documentation/guide.md", "Premiers pas avec GrymoiR");
        VERIFIER(guide.windowTitle() == "Premiers pas avec GrymoiR");
        VERIFIER(guide.aller_au_titre("1. Premiers pas") && guide.aller_au_titre("3. Répéter"));
        VERIFIER(guide.table()->topLevelItemCount() >= 3);
    }

    // Un rapport en PDF (§ 15.6) : la mise en page seule, sur plusieurs pages ; puis un export réel, dans une exécution
    {
        QString html = "<html><body><h1>Essai</h1><table><thead><tr><th>Nom</th><th>Montant</th></tr></thead><tbody>";
        for (int i = 0; i < 150; i++) html += QString("<tr><td>Membre %1</td><td align=\"right\">%2</td></tr>").arg(i).arg(i * 10);
        html += "</tbody></table></body></html>";
        QString erreur;
        const QByteArray pdf = pdf_depuis_html(html, &erreur);
        VERIFIER(pdf.startsWith("%PDF-") && erreur.isEmpty());
        VERIFIER(pdf.count("/Type /Page\n") + pdf.count("/Type /Page ") + pdf.count("/Type /Page\r") >= 2 || pdf.count("/Page") >= 3);
    }
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un membre, conservé, a :\n    un nom (texte),\n    une cotisation (nombre).\n"
                    "Le a vaut un nouveau membre :\n    Le nom vaut « Anne ».\n    La cotisation vaut 50.\nConserver a.\n"
                    "Exporter les membres conservés, avec le nom et la cotisation, avec le titre « Cotisations », "
                    "avec le total de la cotisation, dans « rapport.pdf ».\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        const QString rapport = dossier.filePath("rapport.pdf");
        // le fichier existe dès que son écriture commence : on attend un PDF complet, de « %PDF- » à « %%EOF »
        auto complet = [&] {
            QFile f(rapport);
            if (!f.open(QIODevice::ReadOnly)) return false;
            const QByteArray o = f.readAll();
            return o.startsWith("%PDF-") && o.trimmed().endsWith("%%EOF");
        };
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 60000 && !complet()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(complet());
    }

    // 3.73 : « Copier t dans le presse-papiers. » dans une exécution : le texte arrive dans le presse-papiers, par le fil
    // de l'interface
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("c.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Le mot vaut « Calepin ».\nCopier \"Ça marche : \" suivi du mot dans le presse-papiers.\n");
        }
        QGuiApplication::clipboard()->setText("avant");
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        const QString attendu = QString::fromUtf8("Ça marche : Calepin");
        while (z.elapsed() < 20000 && QGuiApplication::clipboard()->text() != attendu) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(QGuiApplication::clipboard()->text() == attendu);
    }

    // Une zone de son (§ 15.7), telle que la palette la crée : « un mémo (son) », et son aperçu choisit un fichier
    {
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    le texte « t ».\n");
        }
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_ZONE;
        n.type = "son";
        n.texte = QString::fromUtf8("mémo");
        VERIFIER(ecran_ajouter(dossier.path(), "x", n, &g, -1, QPoint()).isEmpty());
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains(QString::fromUtf8("un mémo (son)")));
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = QString::fromUtf8("Mémo");
        el[0].type = "son";
        VueEcran v = dessiner_ecran("Saisie", el);
        bool choisir = false;
        for (QPushButton *b2 : v.vue->findChildren<QPushButton *>()) choisir |= b2->property("fichier").toBool();
        VERIFIER(choisir);   // comme une zone de fichier : un bouton « Choisir un fichier… »
        delete v.vue;
    }

    // Où rendre le micro (atelier 1.36) : chaque système a son chemin ; les Réglages Système ne valent que pour le Mac
    {
#if defined(Q_OS_MACOS)
        VERIFIER(ou_autoriser_micro().startsWith(QString::fromUtf8("Réglages Système")) && !page_reglages_micro().isEmpty());
#elif defined(Q_OS_WIN)
        VERIFIER(ou_autoriser_micro().startsWith(QString::fromUtf8("Paramètres")) && page_reglages_micro().scheme() == "ms-settings");
#else
        VERIFIER(!ou_autoriser_micro().contains(QString::fromUtf8("Réglages Système")) && page_reglages_micro().isEmpty());
#endif
        VERIFIER(!ou_choisir_entree().isEmpty());
    }

    // Un son rangé dans la base, montré dans une zone (son) : ses octets arrivent, « ▶ Écouter » le joue (atelier 1.32).
    // Avant, la zone ne recevait que sa description (« un fichier de 44 octets ») : un feuillet rouvert de Calepin ne
    // s'écoutait plus.
    {
        QTemporaryDir dossier;
        {
            QByteArray w("RIFF");   // un WAV de 0,1 s de silence, 16 kHz mono 16 bits
            const QByteArray d(3200, '\0');
            auto u32 = [](quint32 x) { return QByteArray(reinterpret_cast<const char *>(&x), 4); };
            auto u16 = [](quint16 x) { return QByteArray(reinterpret_cast<const char *>(&x), 2); };
            w += u32(36 + d.size()) + "WAVEfmt " + u32(16) + u16(1) + u16(1) + u32(16000) + u32(32000) + u16(2) + u16(16) + "data" + u32(d.size()) + d;
            QFile f(dossier.filePath("s.wav"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(w);
        }
        const QString prog = dossier.filePath("p.grym");
        // le premier lancement range le son ; le second rouvre la base : ses octets se lisent alors à la demande
        for (int lancement = 0; lancement < 2; lancement++) {
            {
                QFile f(prog);
                VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
                f.write("Une pièce, conservée, a :\n    un nom (texte),\n    un enregistrement (son), facultatif.\n"
                        "L'écran de la pièce, « Pièce », pour une pièce, montre :\n    un nom (texte),\n    un enregistrement (son), facultatif.\n");
                f.write(lancement == 0 ? "Le p vaut une nouvelle pièce :\n    Le nom vaut « essai ».\n    L'enregistrement vaut le fichier « s.wav ».\n"
                                         "Conserver le p.\nOuvrir l'écran de la pièce pour le p.\n"
                                       : "La q vaut la pièce conservée dont le nom est « essai ».\nOuvrir l'écran de la pièce pour la q.\n");
            }
            Execution e(prog);
            e.show();
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto entendu = [&] {
                for (LecteurSon *l : e.findChildren<LecteurSon *>())
                    if (l->a_un_son()) return true;
                return false;
            };
            while (z.elapsed() < 20000 && !entendu()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(entendu());
            // et rien ne le retire ensuite (le « ne redonner que s'il change » se vérifie dans test_machine)
            QApplication::processEvents(QEventLoop::AllEvents, 200);
            VERIFIER(entendu());
        }
    }

    // La transcription (§ 15.8) : le WAV lu sans greffon, le nettoyage, Whisper sur le modèle d'essai miniature, puis
    // une vraie exécution où « une note (texte), transcrite du mémo » se remplit
    {
        auto wav = [](int frequence, int canaux, int bits, double secondes) {
            QByteArray o;
            const int n = (int)(frequence * secondes), octets = bits / 8;
            auto u32 = [&](quint32 v) { for (int i = 0; i < 4; i++) o.append(char((v >> (8 * i)) & 0xFF)); };
            auto u16 = [&](quint16 v) { o.append(char(v & 0xFF)); o.append(char(v >> 8)); };
            o.append("RIFF"); u32(36 + n * canaux * octets); o.append("WAVEfmt "); u32(16); u16(1); u16((quint16)canaux);
            u32((quint32)frequence); u32((quint32)(frequence * canaux * octets)); u16((quint16)(canaux * octets)); u16((quint16)bits);
            o.append("data"); u32((quint32)(n * canaux * octets));
            for (int i = 0; i < n; i++)
                for (int c = 0; c < canaux; c++) {
                    const double x = 0.3 * std::sin(2 * 3.14159265358979 * 440 * i / frequence);
                    if (bits == 16) u16((quint16)(qint16)(x * 32767));
                    else o.append(char((int)(128 + x * 127)));
                }
            return o;
        };
        std::vector<float> pcm;
        VERIFIER(wav_en_16k(wav(44100, 2, 16, 1.0), &pcm) && pcm.size() >= 15990 && pcm.size() <= 16010);
        float crete = 0;
        for (float x : pcm) crete = std::max(crete, std::fabs(x));
        VERIFIER(crete > 0.25f && crete < 0.35f);   // l'amplitude survit à la conversion
        VERIFIER(wav_en_16k(wav(8000, 1, 8, 0.5), &pcm) && pcm.size() >= 7990 && pcm.size() <= 8010);
        VERIFIER(!wav_en_16k(QByteArray("ID3 pas un wav du tout, bien sûr"), &pcm));
        VERIFIER(nettoyer_transcription("Bonjour.\n[Propos inaudibles] [Propos inaudibles]\n[Sous-titres réalisés para la communauté d'Amara.org]\nFin.")
                 == "Bonjour.\nFin.");
        QString erreur;
        transcrire_son(wav(16000, 1, 16, 2.0), MODELE_ESSAI, &erreur);
        VERIFIER(erreur.isEmpty());   // le modèle d'essai se charge et tourne
        VERIFIER(modele_charge());
        liberer_transcription();       // ce que fait la fermeture de l'application : sur Mac, Metal l'exige
        VERIFIER(!modele_charge());
        QString sans;
        VERIFIER(transcrire_son(wav(16000, 1, 16, 1.0), QString(), &sans).isEmpty() && sans.contains("introuvable"));
        // les segments (3.39) : le son coupé aux pauses (0,4 s), le silence écarté, un morceau trop court recollé, un
        // morceau trop long coupé ; puis la passe complète avec le modèle d'essai, qui rend un tableau JSON
        {
            unsigned graine = 12345;
            auto bruit = [&] { graine = graine * 1103515245u + 12345u; return ((float)((graine >> 16) & 0x7fff) / 32768.0f - 0.5f) * 0.002f; };
            auto ajouter = [&](std::vector<float> *p, double s, bool voix) {
                const size_t n = (size_t)(s * 16000);
                for (size_t i = 0; i < n; i++)
                    p->push_back(voix ? 0.3f * (float)std::sin(2 * M_PI * 220 * (double)(p->size()) / 16000) + bruit() : bruit());
            };
            std::vector<float> p;
            ajouter(&p, 0.5, false); ajouter(&p, 2.0, true);    // une première parole
            ajouter(&p, 1.0, false);                             // une pause : coupée
            ajouter(&p, 3.0, true); ajouter(&p, 0.2, false); ajouter(&p, 0.5, true);   // une pause trop brève : gardée
            ajouter(&p, 1.5, false);
            ajouter(&p, 0.3, true);                              // trop court : recollé à son voisin le plus proche
            ajouter(&p, 2.0, false);                             // la fin, du silence : écartée
            const auto m = morceaux_aux_pauses(p);
            auto sec = [](size_t e) { return (double)e / 16000; };
            VERIFIER(m.size() == 2);
            VERIFIER(m.size() == 2 && sec(m[0].first) < 0.5 && sec(m[0].second) > 2.5 && sec(m[0].second) < 3.0);
            VERIFIER(m.size() == 2 && sec(m[1].first) > 3.0 && sec(m[1].first) < 3.6 && sec(m[1].second) > 8.8 && sec(m[1].second) < 9.5);   // 3,7 s, la parole brève recollée
            std::vector<float> long_;
            ajouter(&long_, 1.0, false); ajouter(&long_, 70.0, true); ajouter(&long_, 1.0, false);
            const auto ml = morceaux_aux_pauses(long_);
            VERIFIER(ml.size() >= 3 && ml.size() <= 5 && sec(ml[0].first) > 0.6 && sec(ml.back().second) < 71.4);   // le silence des bords ôté
            bool borne = true;
            for (const auto &x : ml) borne = borne && sec(x.second - x.first) <= 28.01;
            VERIFIER(borne);
            VERIFIER(morceaux_aux_pauses(std::vector<float>()).empty());
            QString e2;
            const QString js = transcrire_segments_son(wav(16000, 1, 16, 2.0), MODELE_ESSAI, &e2, QString(QChar(0x1d)));
            VERIFIER(e2.isEmpty() && QJsonDocument::fromJson(js.toUtf8()).isArray());
            // « en toute langue parmi « fr, tr » » (3.42) : chaque segment dans l'une des langues attendues
            {
                QString e4;
                const QString am = QString(QChar(0x1d)) + "fr, tr" + QChar(0x1e) + "Bulle";
                QByteArray son = wav(16000, 1, 16, 2.0);
                const QByteArray essai = qgetenv("DROGMAN_SEGMENTS_ESSAI");   // un vrai son, à la main
                if (!essai.isEmpty()) { QFile f(QString::fromUtf8(essai)); if (f.open(QIODevice::ReadOnly)) son = f.readAll(); }
                const QJsonDocument jd = QJsonDocument::fromJson(transcrire_segments_son(son, MODELE_ESSAI, &e4, am).toUtf8());
                bool dedans = jd.isArray();
                for (const QJsonValue &v : jd.array()) {
                    const QString l = v.toObject().value("langue").toString();
                    dedans = dedans && (l == "fr" || l == "tr");
                }
                VERIFIER(e4.isEmpty() && dedans);
                if (!essai.isEmpty()) fprintf(stderr, "segments (fr, tr) : %d\n", (int)jd.array().size());
                if (!essai.isEmpty()) {
                    QString e5;
                    const QJsonDocument libre = QJsonDocument::fromJson(transcrire_segments_son(son, MODELE_ESSAI, &e5, QString(QChar(0x1d))).toUtf8());
                    QStringList ls;
                    for (const QJsonValue &v : libre.array()) ls << v.toObject().value("langue").toString();
                    fprintf(stderr, "langues sans restriction : %s\n", qPrintable(ls.join(" ")));
                }
            }
            QString e3;
            VERIFIER(transcrire_segments_son(wav(16000, 1, 16, 1.0), QString(), &e3).isEmpty() && e3.contains("introuvable"));
            // l'avancement (18 novembre 2026) : appelé avant chaque morceau, puis une fois à la fin, « tout sur tout »
            {
                QByteArray parle = wav(16000, 1, 16, 4.0);
                for (qsizetype i = 44; i + 1 < parle.size(); i += 2) {   // un bourdon, pour qu'il y ait au moins un morceau
                    const qint16 v = (qint16)(8000 * std::sin((double)(i - 44) / 2 * 2 * 3.14159265 * 220 / 16000));
                    parle[i] = (char)(v & 0xff);
                    parle[i + 1] = (char)((v >> 8) & 0xff);
                }
                QString e6;
                std::vector<std::pair<int, int>> appels;
                transcrire_segments_son(parle, MODELE_ESSAI, &e6, QString(QChar(0x1d)),
                                        [&appels](int f, int t) { appels.push_back({f, t}); });
                VERIFIER(e6.isEmpty() && appels.size() >= 2 && appels.front().first == 0 && appels.back().first == appels.back().second
                         && appels.back().second == (int)appels.size() - 1);
            }
            VERIFIER(texte_avancement(0, 85, 0) == QString::fromUtf8("Transcription : morceau 1 sur 85"));
            VERIFIER(texte_avancement(10, 85, 100000) == QString::fromUtf8("Transcription : morceau 11 sur 85 ; encore environ 13 min"));
            VERIFIER(texte_avancement(84, 85, 840000) == QString::fromUtf8("Transcription : morceau 85 sur 85 ; encore moins d'une minute"));
            VERIFIER(texte_avancement(85, 85, 850000) == QString::fromUtf8("Transcription : morceau 85 sur 85"));
            liberer_transcription();
        }
        // « x en MP3 » (3.43) : dix secondes de WAV deviennent un MP3 bien plus léger, que le décodeur relit à la même durée
        {
            const QByteArray w = wav(44100, 2, 16, 10.0);
            QString e;
            const QByteArray mp3 = compresser_en_mp3(w, &e);
            VERIFIER(e.isEmpty() && mp3.size() > 70000 && mp3.size() < 90000);   // 64 kbit/s : 80 ko pour 10 s
            VERIFIER(mp3.size() >= 2 && (uchar)mp3[0] == 0xFF && ((uchar)mp3[1] & 0xE0) == 0xE0);   // une trame MPEG
            VERIFIER(octets_de_son(mp3));
            // les trames, une à une : MPEG-2 couche III, 16 kHz, 64 kbit/s, mono ; 576 échantillons et 288 octets par
            // trame (72 × 64000 ÷ 16000, plus l'octet de bourrage s'il est annoncé) ; dix secondes : 278 trames à deux près
            int trames = 0;
            bool justes = true;
            qsizetype pos = 0;
            while (pos + 4 <= mp3.size()) {
                const uchar h1 = (uchar)mp3[pos + 1], h2 = (uchar)mp3[pos + 2], h3 = (uchar)mp3[pos + 3];
                if ((uchar)mp3[pos] != 0xFF || (h1 & 0xFE) != 0xF2) { justes = false; break; }   // MPEG-2, couche III
                if ((h2 >> 4) != 8 || ((h2 >> 2) & 3) != 2 || (h3 >> 6) != 3) { justes = false; break; }   // 64 kbit/s, 16 kHz, mono
                pos += 288 + ((h2 >> 1) & 1);
                trames++;
            }
            VERIFIER(justes && pos == mp3.size() && trames >= 276 && trames <= 281);
            if (!(justes && pos == mp3.size())) fprintf(stderr, "mp3 : %d trames, arrêt à %lld sur %lld\n", trames, (long long)pos, (long long)mp3.size());
            const QByteArray garde = qgetenv("DROGMAN_MP3_ESSAI");   // à la main : le MP3 écrit, pour l'écouter
            if (!garde.isEmpty()) { QFile f(QString::fromUtf8(garde)); if (f.open(QIODevice::WriteOnly)) f.write(mp3); }
            QString e3;
            VERIFIER(compresser_en_mp3(QByteArray("pas un son"), &e3).isEmpty() && !e3.isEmpty());
        }
        // le son d'une vidéo (3.71) : la piste AAC de tests/videos/a25.mp4 (deux secondes de silence, 8 kHz, l'en-tête à la
        // fin) devient un flux ADTS, morceau par morceau, sans les images ; le décodeur la lit (sous Qt 6.4.2 et GStreamer, le
        // MP4 entier le faisait tomber) ; une vidéo sans son, tronquée ou qui n'en est pas une donne un message
        {
            const QString dossier = QString(GRYM_SOURCE) + "/tests/videos/";
            QFile a(dossier + "a25.mp4");
            VERIFIER(a.open(QIODevice::ReadOnly));
            const QByteArray video = a.readAll();
            a.seek(0);
            VERIFIER(conteneur_iso(video.left(16)) && porte_des_images(&a));
            QString e;
            const QByteArray adts = piste_son(&a, &e);
            VERIFIER(e.isEmpty() && adts.size() > 7 && (uchar)adts[0] == 0xFF && (uchar)adts[1] == 0xF1);
            VERIFIER(extension_de_son(adts) == "aac" && octets_de_son(adts));
            // les en-têtes s'enchaînent jusqu'au bout : chacun dit la longueur de sa trame ; AAC LC, 8 kHz (indice 11), mono
            qsizetype pos = 0;
            int trames = 0;
            bool justes = true;
            while (pos + 7 <= adts.size()) {
                const uchar *h = reinterpret_cast<const uchar *>(adts.constData()) + pos;
                if (h[0] != 0xFF || h[1] != 0xF1 || (h[2] >> 6) != 1 || ((h[2] >> 2) & 15) != 11 || (((h[2] & 1) << 2) | (h[3] >> 6)) != 1) { justes = false; break; }
                pos += ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
                trames++;
            }
            VERIFIER(justes && pos == adts.size() && trames >= 15 && trames <= 18);   // 2 s à 8 kHz, 1024 échantillons : 16 trames
            if (!(justes && pos == adts.size())) fprintf(stderr, "adts : %d trames, arrêt à %lld sur %lld\n", trames, (long long)pos, (long long)adts.size());
            std::vector<float> pcm;
            QString e2;
            VERIFIER(decoder_en_16k(video, &pcm, &e2));   // le MP4 entier : la piste son seule part au décodeur
            VERIFIER(pcm.size() > 16000 * 1.8 && pcm.size() < 16000 * 2.2);
            if (!(pcm.size() > 16000 * 1.8 && pcm.size() < 16000 * 2.2)) fprintf(stderr, "a25 : %zu échantillons (%s)\n", pcm.size(), qPrintable(e2));
            QString e3;
            const QByteArray mp3 = son_d_une_video(dossier + "a25.mp4", &e3);
            VERIFIER(e3.isEmpty() && octets_de_son(mp3) && (uchar)mp3[0] == 0xFF);
            QByteArray octets;
            QString nom, e4;
            VERIFIER(lire_son_choisi(dossier + "a25.mp4", &octets, &nom, &e4) && nom == "a25.mp3" && octets == mp3);
            // un son seul dans un conteneur MP4 reste tel quel, sous son nom
            VERIFIER(lire_son_choisi(dossier + "g-son-seul.m4a", &octets, &nom, &e4) && nom == "g-son-seul.m4a" && octets.size() == QFileInfo(dossier + "g-son-seul.m4a").size());
            // sans son : le message, rien de plus
            QString e5;
            VERIFIER(son_d_une_video(dossier + "f-debut.mp4", &e5).isEmpty() && e5.contains("n'a pas de son"));
            QString e6;
            VERIFIER(!lire_son_choisi(dossier + "b2997.mov", &octets, &nom, &e6) && e6.contains("b2997.mov") && e6.contains("pas de son"));
            // tronquée (l'en-tête « moov », à la fin, manque) : un message, pas une chute
            QBuffer tronque;
            tronque.setData(video.left(video.size() / 2));
            tronque.open(QIODevice::ReadOnly);
            QString e7;
            VERIFIER(piste_son(&tronque, &e7).isEmpty() && e7.contains("ne se lit pas"));
            std::vector<float> pcm2;
            QString e8;
            VERIFIER(!decoder_en_16k(video.left(video.size() / 2), &pcm2, &e8) && !e8.isEmpty());
            // un fichier qui n'est pas une vidéo, nommé « .mp4 »
            QTemporaryFile faux(QDir::tempPath() + "/grymoir-XXXXXX.mp4");
            VERIFIER(faux.open() && faux.write("pas une video du tout") > 0);
            faux.flush();
            QString e9;
            VERIFIER(son_d_une_video(faux.fileName(), &e9).isEmpty() && e9.contains("n'est pas une vidéo"));
            VERIFIER(extension_video("x/réunion.MOV") && extension_video("a.m4v") && !extension_video("a.m4a"));
            // l'avancement (atelier 1.30) : la durée de la piste, des parts qui croissent jusqu'à l'encodage, « Annulé. » qui arrête
            a.seek(0);
            double duree = 0;
            QString e10;
            VERIFIER(!piste_son(&a, &e10, &duree).isEmpty() && duree > 1.9 && duree < 2.2);
            double avant = -1;
            bool croissantes = true, encodage = false;
            QString e11;
            VERIFIER(!son_d_une_video(dossier + "a25.mp4", &e11, [&](const QString &etape, double part) {
                if (part < avant || part > 1.0) croissantes = false;
                avant = part;
                if (etape.startsWith("Encodage")) encodage = true;
                return true;
            }).isEmpty());
            VERIFIER(croissantes && encodage && avant >= 0.85);
            QString e12;
            VERIFIER(son_d_une_video(dossier + "a25.mp4", &e12, [](const QString &, double) { return false; }).isEmpty() && e12 == "Annulé.");
            std::vector<float> pcm3;
            QString e13;
            VERIFIER(!decoder_en_16k(video, &pcm3, &e13, [](double) { return false; }) && e13 == "Annulé.");
        }
        // les voix (3.40) : sans modèles, l'échec le dit ; avec ceux que CMake a téléchargés, un son muet donne un tableau
        // JSON (vide) ; DROGMAN_VOIX_ESSAI : un vrai son, dont les voix s'écrivent (essai à la main)
        {
            const QByteArray garde = qgetenv("GRYMOIR_VOIX");
            qputenv("GRYMOIR_VOIX", "/nulle/part");
            QString e;
            VERIFIER(separer_voix_son(wav(16000, 1, 16, 1.0), 0, &e).isEmpty() && e.contains("introuvables"));
            if (garde.isEmpty()) qunsetenv("GRYMOIR_VOIX"); else qputenv("GRYMOIR_VOIX", garde);
            if (!dossier_des_voix().isEmpty()) {
                QString e2;
                const QString js = separer_voix_son(wav(16000, 1, 16, 3.0), 2, &e2);
                VERIFIER(e2.isEmpty() && QJsonDocument::fromJson(js.toUtf8()).isArray());
                if (!e2.isEmpty()) fprintf(stderr, "voix : %s\n", qPrintable(e2));
                const QByteArray essai = qgetenv("DROGMAN_VOIX_ESSAI");
                if (!essai.isEmpty()) {
                    QFile f(QString::fromUtf8(essai));
                    if (f.open(QIODevice::ReadOnly)) {
                        const QByteArray o = f.readAll();
                        QString e3;
                        fprintf(stderr, "voix (auto) : %s %s\n", qPrintable(separer_voix_son(o, 0, &e3)), qPrintable(e3));
                        fprintf(stderr, "voix (2) : %s %s\n", qPrintable(separer_voix_son(o, 2, &e3)), qPrintable(e3));
                    }
                }
            } else fprintf(stderr, "voix : modèles absents, essai réduit\n");
        }
        // la relecture : des marques invisibles, des nombres et des doutes surlignés, un doute qui part à la correction
        {
            const QFontMetrics fm(QApplication::font());
            VERIFIER(fm.horizontalAdvance(QString("ab")) == fm.horizontalAdvance(QString("a") + QChar(DEBUT_DOUTE) + QChar(FIN_DOUTE)
                                                                             + QChar(MARQUE_TRANSCRIT) + QString("b")));
            QPlainTextEdit z;
            installer_relecture(&z);
            const QString texte = QString(QChar(MARQUE_TRANSCRIT)) + "Pour 2 309 francs, nous vous " + QChar(DEBUT_DOUTE)
                                  + "avirons" + QChar(FIN_DOUTE) + " un verre.";
            z.setPlainText(texte);
            z.resize(600, 200);
            z.show();
            QApplication::processEvents();
            auto formats = [&] { return z.document()->firstBlock().layout()->formats(); };
            auto couvert = [&](const QString &mot, bool souligne) {
                const int i = (int)z.toPlainText().indexOf(mot);
                for (const auto &r : formats())
                    if (r.start <= i && r.start + r.length > i && r.format.background().style() != Qt::NoBrush
                        && (!souligne || r.format.underlineStyle() == QTextCharFormat::WaveUnderline))
                        return true;
                return false;
            };
            VERIFIER(couvert("2 309", false));   // le nombre, surligné
            VERIFIER(couvert("avirons", true));  // le mot douteux, souligné
            VERIFIER(!couvert("verre", false));  // le reste, intact
            QTextCursor c(z.document());          // on corrige le mot douteux : son doute s'en va
            c.setPosition((int)z.toPlainText().indexOf("avirons") + 3);
            c.insertText("X");
            QApplication::processEvents();
            VERIFIER(!z.toPlainText().contains(QChar(DEBUT_DOUTE)) && !z.toPlainText().contains(QChar(FIN_DOUTE)));
            VERIFIER(z.toPlainText().contains("aviXrons") && couvert("2 309", false));
            QPlainTextEdit ordinaire;              // un texte qui ne vient pas d'une transcription : rien n'est surligné
            installer_relecture(&ordinaire);
            ordinaire.setPlainText("Pour 2 309 francs.");
            ordinaire.show();
            QApplication::processEvents();
            bool colore = false;
            for (const auto &r : ordinaire.document()->firstBlock().layout()->formats()) colore |= r.format.background().style() != Qt::NoBrush;
            VERIFIER(!colore);
        }
        // une vraie exécution
        qputenv("GRYMOIR_MODELE_TRANSCRIPTION", MODELE_ESSAI);
        QTemporaryDir dossier;
        {
            QFile f(dossier.filePath("memo.wav"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(wav(16000, 1, 16, 2.0));
        }
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une visite, conservée, a :\n    un mémo (son),\n    une note (texte), facultative, transcrite du mémo.\n"
                    "Le v vaut une nouvelle visite :\n    Le mémo vaut le fichier « memo.wav ».\n"
                    "Si la note de v est présente, afficher « transcrit ».\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto sortie = [&] {
            QString t;
            for (QPlainTextEdit *x : e.findChildren<QPlainTextEdit *>()) t += x->toPlainText();
            for (QTextEdit *x : e.findChildren<QTextEdit *>()) t += x->toPlainText();
            return t;
        };
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 60000 && !sortie().contains("transcrit")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(sortie().contains("transcrit"));
        // dans un écran : cliquer charge un son, la zone de transcription se remplit (§ 15.8)
        {
            const QString prog2 = dossier.filePath("e.grym");
            QFile f(prog2);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un mémo (son), facultatif,\n"
                    "    une transcription (texte), sur plusieurs lignes, facultative, transcrite du mémo,\n"
                    "    un bouton « Charger ».\n"
                    "Quand on clique sur « Charger » dans l'écran x :\n    Le mémo de l'écran devient le fichier « memo.wav ».\n"
                    "    Si la transcription de l'écran est présente, afficher « zone transcrite ».\n    Fermer l'écran.\n"
                    "Ouvrir l'écran x.\n");
            f.close();
            Execution e2(prog2);
            e2.show();
            e2.demarrer();
            auto bouton = [&]() -> QPushButton * {
                for (QPushButton *b : e2.findChildren<QPushButton *>()) if (b->text() == "Charger" && b->isVisible()) return b;
                return nullptr;
            };
            QElapsedTimer z2;
            z2.start();
            while (z2.elapsed() < 15000 && !bouton()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(bouton() != nullptr);
            if (bouton()) bouton()->click();
            auto sortie2 = [&] {
                QString t;
                for (QPlainTextEdit *x : e2.findChildren<QPlainTextEdit *>()) t += x->toPlainText();
                for (QTextEdit *x : e2.findChildren<QTextEdit *>()) t += x->toPlainText();
                return t;
            };
            // trois minutes, et le temps affiché (27 octobre 2026) : sur un Mac M2 (macOS 26.6), sans écran (offscreen), cet
            // essai dépassait la minute ; il dira désormais s'il est lent ou bloqué
            while (z2.elapsed() < 180000 && !sortie2().contains("zone transcrite")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            std::printf("transcription dans un écran : %.1f s\n", z2.elapsed() / 1000.0);
            VERIFIER(sortie2().contains("zone transcrite"));
        }
        // en arrière-plan (24 octobre 2026) : un son enregistré dans l'écran ; la page reste libre pendant que Whisper
        // travaille, la zone dit qu'elle attend ; « Enregistrer » cliqué tout de suite attend le texte, puis part avec lui
        {
            const QString prog3 = dossier.filePath("f.grym");
            QFile f(prog3);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un mémo (son), facultatif,\n"
                    "    une transcription (texte), sur plusieurs lignes, facultative, transcrite du mémo,\n"
                    "    un bouton « Enregistrer ».\n"
                    "Quand on clique sur « Enregistrer » dans l'écran x :\n"
                    "    Si la transcription de l'écran est présente, afficher « reçue : » suivi de la transcription de l'écran.\n"
                    "    Fermer l'écran.\n"
                    "Ouvrir l'écran x.\n");
            f.close();
            Execution e3(prog3);
            e3.show();
            e3.demarrer();
            QElapsedTimer z3;
            z3.start();
            EnregistreurSon *micro = nullptr;
            while (z3.elapsed() < 15000 && !micro) {
                QApplication::processEvents(QEventLoop::AllEvents, 20);
                micro = e3.findChild<EnregistreurSon *>();
            }
            VERIFIER(micro && micro->enregistre);
            if (micro && micro->enregistre) micro->enregistre(wav(16000, 1, 16, 1.0), "m.wav");
            QPlainTextEdit *t3 = nullptr;
            for (QPlainTextEdit *x : e3.findChildren<QPlainTextEdit *>()) if (x->isVisible()) t3 = x;
            bool en_cours_vu = false;
            while (z3.elapsed() < 20000 && !en_cours_vu) {   // la zone annonce la transcription, l'écran attend déjà
                QApplication::processEvents(QEventLoop::AllEvents, 20);
                en_cours_vu = t3 && t3->toPlainText().startsWith(QString::fromUtf8("⏳"));
                if (t3 && t3->toPlainText().startsWith(QString::fromUtf8("⚠"))) break;   // une transcription éclair
            }
            QPushButton *enr = nullptr;
            for (QPushButton *b : e3.findChildren<QPushButton *>()) if (b->text() == "Enregistrer" && b->isVisible()) enr = b;
            VERIFIER(enr != nullptr);
            while (z3.elapsed() < 20000 && enr && !enr->isEnabled()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            if (enr) enr->click();   // tout de suite : le clic attend le texte
            auto sortie3 = [&] {
                QString t;
                for (QTextEdit *x : e3.findChildren<QTextEdit *>()) t += x->toPlainText();
                for (QPlainTextEdit *x : e3.findChildren<QPlainTextEdit *>()) t += x->toPlainText();
                return t;
            };
            while (z3.elapsed() < 120000 && !sortie3().contains(QString::fromUtf8("reçue :"))) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(sortie3().contains(QString::fromUtf8("reçue :")) && !sortie3().contains(QString::fromUtf8("reçue : ⏳")));
        }
        // la zone de transcription, telle que la palette la pose sous un son
        {
            QTemporaryDir d3;
            QFile f(d3.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un mémo (son).\n");
            f.close();
            Geste g;
            ElementNouveau t;
            t.sorte = ELEMENT_ZONE;
            t.type = "texte";
            t.feminin = true;
            t.facultatif = true;
            t.plusieurs_lignes = true;
            t.transcrit_de = QString::fromUtf8("mémo");
            t.texte = "transcription";
            VERIFIER(ecran_ajouter(d3.path(), "x", t, &g, -1, QPoint()).isEmpty());
            QFile l(d3.filePath("p.grym"));
            VERIFIER(l.open(QIODevice::ReadOnly));
            const QString lu = QString::fromUtf8(l.readAll());
            VERIFIER(QString::fromUtf8(lu.toUtf8()).contains(QString::fromUtf8("une transcription (texte), facultative, sur plusieurs lignes, transcrite du mémo")));
        }
        qunsetenv("GRYMOIR_MODELE_TRANSCRIPTION");
    }

    // Les étiquettes (§ 16.15), dans l'exécution : la cellule d'une valeur colorée prend ses couleurs, sans le marqueur
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une cotisation, conservée, a :\n    un membre (texte),\n    un état (« payée » en vert, « en retard » en rouge ou « annulée »).\n"
                          "Le a vaut une nouvelle cotisation :\n    Le membre vaut « Anne ».\n    L'état vaut « payée ».\nConserver a.\n"
                          "Le b vaut une nouvelle cotisation :\n    Le membre vaut « Bruno ».\n    L'état vaut « en retard ».\nConserver b.\n"
                          "Le c vaut une nouvelle cotisation :\n    Le membre vaut « Cléa ».\n    L'état vaut « annulée ».\nConserver c.\n"
                          "L'écran x montre :\n    la liste des cotisations conservées, avec le membre et l'état,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto table = [&]() -> QTableWidget * {
            for (QTableWidget *x : e.findChildren<QTableWidget *>()) if (x->isVisible() && x->rowCount() == 3) return x;
            return nullptr;
        };
        VERIFIER(attendre([&] { return table() != nullptr; }));
        if (QTableWidget *t = table()) {
            QTableWidgetItem *payee = nullptr, *annulee = nullptr;
            for (int r = 0; r < 3; r++) {
                if (t->item(r, 1) && t->item(r, 1)->text() == QString::fromUtf8("payée")) payee = t->item(r, 1);
                if (t->item(r, 1) && t->item(r, 1)->text() == QString::fromUtf8("annulée")) annulee = t->item(r, 1);
            }
            VERIFIER(payee && payee->background().color() == QColor("#d7f0dd") && payee->foreground().color() == QColor("#1e5b2e"));
            VERIFIER(annulee && annulee->background().style() == Qt::NoBrush);   // sans couleur : une cellule ordinaire
        }
        for (QPushButton *b : e.findChildren<QPushButton *>())   // l'application se ferme : la machine finit d'elle-même
            if (b->text() == "Fermer" && b->isVisible() && b->isEnabled()) { b->click(); break; }
        QElapsedTimer z;   // le temps que la machine finisse ; l'écran, lui, reste affiché
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // 3.67, § 22.30 : « L'écran … permet d'annuler. » dans la fenêtre d'exécution : Ctrl+Z défait le dernier geste, la
    // touche de « Refaire » le refait ; les deux raccourcis dorment tant qu'il n'y a rien
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un plan, conservé, a : un nom (texte), unique.\n"
                    "L'écran du montage montre :\n    la liste des plans conservés, par nom,\n    un bouton « Ajouter ».\n"
                    "L'écran du montage permet d'annuler.\n"
                    "Quand on clique sur « Ajouter » dans l'écran du montage :\n    Le p vaut un nouveau plan :\n"
                    "        Le nom vaut « Ouverture ».\n    Conserver le p.\n"
                    "Ouvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto lignes = [&]() -> int {
            for (QTableWidget *x : e.findChildren<QTableWidget *>()) if (x->isVisible()) return x->rowCount();
            return -1;
        };
        auto *annuler = e.findChild<QShortcut *>("annuler-geste");
        auto *refaire = e.findChild<QShortcut *>("refaire-geste");
        VERIFIER(annuler && refaire);
        VERIFIER(attendre([&] { return lignes() == 0; }));
        if (annuler && refaire) {
            VERIFIER(!annuler->isEnabled() && !refaire->isEnabled());
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == "Ajouter" && b->isVisible() && b->isEnabled()) { b->click(); break; }
            VERIFIER(attendre([&] { return lignes() == 1 && annuler->isEnabled(); }));
            VERIFIER(!refaire->isEnabled());
            emit annuler->activated();
            VERIFIER(attendre([&] { return lignes() == 0 && refaire->isEnabled(); }));
            VERIFIER(!annuler->isEnabled());
            emit refaire->activated();
            VERIFIER(attendre([&] { return lignes() == 1 && annuler->isEnabled(); }));
        }
        e.close();   // sans bouton « Fermer » ni question : la fenêtre arrête la machine en se fermant
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Le thème libre (§ 22.5, 2.13) dans la fenêtre d'exécution : les jetons dérivés, le clair imposé par le fond, la
    // police installée, le logo SVG en icône ; puis le thème de GrymoiR rétabli pour la suite des essais
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(QString("Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police « %1 » et le logo « %2 ».\n"
                            "L'écran x montre :\n    un bouton « Fermer ».\n"
                            "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n")
                        .arg(QString(GRYM_SOURCE) + "/vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf",
                             QString(GRYM_SOURCE) + "/vendor/lucide/check.svg").toUtf8());
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && Theme::courant().accent() != "libre") QApplication::processEvents(QEventLoop::AllEvents, 20);
        Theme &th = Theme::courant();
        VERIFIER(th.accent() == "libre" && th.mode() == Theme::Clair);
        VERIFIER(th.hex("fond") == "#e8e2d6" && th.hex("accent") == "#46433b" && th.hex("accent-doux") == "#cec9bd");
        VERIFIER(th.hex("sur-accent") == "#ffffff");
        VERIFIER(th.police_interface().family().contains("Atkinson"));
        VERIFIER(!e.windowIcon().isNull());
        for (QPushButton *b : e.findChildren<QPushButton *>())
            if (b->text() == "Fermer" && b->isVisible() && b->isEnabled()) { b->click(); break; }
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
        th.personnaliser({}, {}, false, {});
        th.appliquer(Theme::Clair, "bleue");
        VERIFIER(th.accent() == "bleue" && th.hex("fond") == "#f5efe6");
    }

    // Chercher et remplacer (1er novembre 2026) : le mot entier tient compte des accents ; « Tout remplacer » se défait d'un
    // seul Cmd+Z ; la recherche dans le projet lit le texte ouvert et modifié plutôt que le disque
    {
        const QRegularExpression m = motif_recherche(QString::fromUtf8("séance"), true, false);
        VERIFIER(QString::fromUtf8("la séance, Séance").count(m) == 2);
        VERIFIER(QString::fromUtf8("les séances").count(m) == 0);
        VERIFIER(QString::fromUtf8("ma_séance").count(m) == 0);
        VERIFIER(QString::fromUtf8("les séances").count(motif_recherche(QString::fromUtf8("séance"), false, false)) == 1);
        VERIFIER(QString::fromUtf8("Séance").count(motif_recherche(QString::fromUtf8("séance"), false, true)) == 0);
        VERIFIER(QString("a.b axb").count(motif_recherche("a.b", false, true)) == 1);   // le point n'est pas un joker

        Editeur ed;
        ed.charger(QString::fromUtf8("Le prix vaut 3.\nAfficher le prix.\nLe prixfixe vaut 4.\n"), false);
        BarreRecherche barre(&ed);
        barre.montrer(true);
        barre.mot_entier()->setChecked(true);
        barre.cherche()->setText("prix");
        VERIFIER(barre.compte()->text() == QString::fromUtf8("2 trouvées"));
        VERIFIER(ed.textCursor().selectedText() == "prix" && ed.textCursor().blockNumber() == 0);
        VERIFIER(barre.suivant() && ed.textCursor().blockNumber() == 1);
        VERIFIER(barre.suivant() && ed.textCursor().blockNumber() == 0);   // au bout, on repart du début
        VERIFIER(barre.suivant(true) && ed.textCursor().blockNumber() == 1);
        barre.remplace()->setText("tarif");
        VERIFIER(barre.remplacer_tout() == 2);
        VERIFIER(ed.toPlainText() == QString::fromUtf8("Le tarif vaut 3.\nAfficher le tarif.\nLe prixfixe vaut 4.\n"));
        ed.undo();
        VERIFIER(ed.toPlainText() == QString::fromUtf8("Le prix vaut 3.\nAfficher le prix.\nLe prixfixe vaut 4.\n"));
        barre.remplace()->setText("\\1");
        barre.remplacer_tout();
        VERIFIER(ed.toPlainText().startsWith(QString::fromUtf8("Le \\1 vaut")));   // remplacé tel quel

        QTemporaryDir d;
        auto ecrire = [&](const QString &nom, const QByteArray &t) {
            QDir().mkpath(QFileInfo(d.filePath(nom)).absolutePath());
            QFile f(d.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(t);
        };
        ecrire("a.grym", "Le patient vaut 1.\nAfficher le patient.\n");
        ecrire("sous/b.grym", "Afficher « patient ».\n");
        ecrire("Sauvegardes/c.grym", "Afficher « patient ».\n");
        ecrire("notes.txt", "patient\n");
        const QStringList fichiers = fichiers_du_projet(d.path());
        VERIFIER(fichiers.size() == 2);   // ni les sauvegardes, ni ce qui n'est pas du GrymoiR
        const QRegularExpression p = motif_recherche("patient", true, false);
        QVector<Occurrence> occ = chercher_dans_projet(d.path(), p);
        VERIFIER(occ.size() == 3 && occ[0].ligne == 1 && occ[0].colonne == 4 && occ[1].ligne == 2 && occ[2].fichier.endsWith("b.grym"));
        occ = chercher_dans_projet(d.path(), p, {{QFileInfo(d.filePath("a.grym")).absoluteFilePath(), QString("Rien.\n")}});
        VERIFIER(occ.size() == 1);

        RechercheProjet rp(d.path(), nullptr);
        rp.cherche()->setText("patient");
        rp.chercher_maintenant();
        VERIFIER(rp.resultats()->topLevelItemCount() == 3 && rp.resultats()->topLevelItem(2)->text(0) == "sous/b.grym");
        QString vers;
        int ligne = 0;
        QObject::connect(&rp, &RechercheProjet::aller, [&](const QString &f, int l, int) { vers = f; ligne = l; });
        emit rp.resultats()->itemActivated(rp.resultats()->topLevelItem(1), 0);
        VERIFIER(vers.endsWith("a.grym") && ligne == 2);

        // la mise en forme : la forme canonique, remarques gardées ; refusée sur un texte qui ne s'analyse pas
        QString erreur;
        VERIFIER(forme_canonique(QString::fromUtf8("Remarque : x.\nle  prix vaut   3.\nafficher le prix.\n"), false, QString(), &erreur)
                 == QString::fromUtf8("Remarque : x.\nLe prix vaut 3.\nAfficher le prix.\n"));
        VERIFIER(forme_canonique(QString::fromUtf8("Le prix vaut.\n"), false, QString(), &erreur).isNull() && erreur.startsWith("ligne 1"));
        // plusieurs erreurs (1er novembre 2026) : la première, puis celles des déclarations suivantes
        const Diagnostic_atelier plusieurs = analyser_source(QString::fromUtf8("Le a vaut 1 +.\nLe b vaut 2.\nAfficher (3.\n"), false);
        VERIFIER(plusieurs.ligne == 1 && plusieurs.suivantes.size() == 1 && plusieurs.suivantes[0].ligne == 3);
        VERIFIER(analyser_source(QString::fromUtf8("Le a vaut 1.\n"), false).suivantes.isEmpty());
        // les avertissements (grammaire 3.20) : le programme est juste, le texte collé perd son espace
        const Diagnostic_atelier av = analyser_source(QString::fromUtf8("Afficher \"IBAN\" suivi de « : Configuration. ».\n"), false);
        VERIFIER(av.message.isEmpty() && av.avertissements.size() == 1 && av.avertissements[0].ligne == 1
                 && av.avertissements[0].colonne == 26 && av.avertissements[0].message.contains(QString::fromUtf8("perd l'espace")));
        VERIFIER(analyser_source(QString::fromUtf8("Afficher \"mois\" puis « : 28 jours ».\n"), false).avertissements.isEmpty());

        // renommer partout (1er novembre 2026) : hors des textes et des remarques ; le pluriel ; la majuscule ; « anciennement »
        int n = 0;
        const QString avant = QString::fromUtf8("Remarque : un patient.\nUn patient, conservé, a :\n    un nom (texte), unique,\n"
                                                "    une photo (image), facultative.\nL'écran x montre :\n"
                                                "    la liste des patients conservés,\n    le texte « Patient ».\n");
        VERIFIER(renommer_dans_code(avant, "patient", "client", &n)
                 == QString::fromUtf8("Remarque : un patient.\nUn client, conservé, anciennement « patient », a :\n    un nom (texte), unique,\n"
                                      "    une photo (image), facultative.\nL'écran x montre :\n"
                                      "    la liste des clients conservés,\n    le texte « Patient ».\n"));
        VERIFIER(n == 2);
        VERIFIER(renommer_dans_code(avant, "photo", "image", &n).contains(QString::fromUtf8("    une image (image), facultative, anciennement « photo ».")));
        // sur Praxis-N : du même genre, le projet s'analyse encore ; d'un autre genre, la copie le refuse
        const QString praxis = QString(GRYM_SOURCE) + "/projets/Praxis/Nicolas";
        VERIFIER(premiere_erreur_du_projet(praxis).isEmpty());
        auto essayer = [&](const QString &a, const QString &b) {
            QMap<QString, QString> m;
            for (const QString &f : fichiers_du_projet(praxis)) {
                QFile d(f);
                if (!d.open(QIODevice::ReadOnly)) continue;
                int k = 0;
                const QString t = renommer_dans_code(QString::fromUtf8(d.readAll()), a, b, &k);
                if (k) m.insert(f, t);
            }
            return verifier_dans_une_copie(praxis, m);
        };
        VERIFIER(essayer(QString::fromUtf8("anamnèse"), QString::fromUtf8("histoire")).isEmpty());
        VERIFIER(essayer("rubrique", "famille").isEmpty());
        VERIFIER(!essayer("patient", "personne").isEmpty());   // féminin : « le personne » ne s'analyse pas
    }

    // L'agenda (2.74) : la grille montre les jours travaillés ; un clic choisit ; glisser dépose au quart d'heure, et la
    // machine reçoit la date et l'heure d'arrivée
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("agenda.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier), un nom (texte).\n"
                    "La s vaut une nouvelle séance :\n    La date vaut 02.11.2026.\n    L'heure vaut 09:00.\n    La durée vaut 60.\n"
                    "    Le nom vaut « Anne ».\nConserver la s.\n"
                    "La grille de l'agenda vaut « 02.11.2026|08.11.2026|1 08:00-12:00 13:30-18:00|2 08:00-12:00|3 08:00-12:00 ».\n"
                    "L'écran de l'agenda montre :\n"
                    "    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, "
                    "en agenda selon la grille de l'agenda,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on déplace une séance dans l'écran de l'agenda :\n"
                    "    La date de la séance devient la date d'arrivée de l'écran.\n"
                    "    L'heure de la séance devient l'heure d'arrivée de l'écran.\n"
                    "    Signaler « déplacée : » puis la date de la séance puis l'heure de la séance.\n"
                    "Quand on choisit une séance dans l'écran de l'agenda :\n    Signaler « choisie : » puis le nom de la séance.\n"
                    "Quand on choisit un créneau dans l'écran de l'agenda :\n"
                    "    Signaler « créneau : » puis la date d'arrivée de l'écran puis l'heure d'arrivée de l'écran.\n"
                    "Quand on clique sur « Fermer » dans l'écran de l'agenda :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran de l'agenda.\n");
        }
        Execution e(prog);
        e.resize(1100, 900);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto signal = [&e]() -> QString {
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->property("message").toString() == "signal" && l->isVisible()) return l->text();
            return QString();
        };
        Agenda *ag = nullptr;
        // la séance et la grille arrivent l'une après l'autre : avant la grille, l'agenda montre aujourd'hui seul ; le
        // 2 novembre 2026, ce jour-là était celui de la séance, et l'essai regardait avant la grille (2 novembre 2026)
        VERIFIER(attendre([&] { ag = e.findChild<Agenda *>(); return ag && !ag->place(0).isNull() && ag->jours().size() > 1; }));
        if (ag) {
            // lundi à mercredi : les jours sans plage (jeudi à dimanche) ne sont pas montrés
            VERIFIER(ag->jours().size() == 3 && ag->jours().first() == QDate(2026, 11, 2) && ag->jours().last() == QDate(2026, 11, 4));
            const QRect r = ag->place(0);
            VERIFIER(r.isValid() && r.top() > 0);
            QMouseEvent p1(QEvent::MouseButtonPress, QPointF(r.center()), ag->mapToGlobal(QPointF(r.center())), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(ag, &p1);
            QMouseEvent p2(QEvent::MouseButtonRelease, QPointF(r.center()), ag->mapToGlobal(QPointF(r.center())), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(ag, &p2);
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("choisie : Anne"); }));
            // glisser le haut du bloc vers mercredi 14:15 (le bloc est saisi en son milieu : on décale d'autant)
            ag = e.findChild<Agenda *>();
            const QRect r2 = ag ? ag->place(0) : QRect();
            const QPoint prise = r2.center();
            const QPoint cible = ag ? ag->point_de(QDate(2026, 11, 4), QTime(14, 15)) + (prise - r2.topLeft()) - QPoint(0, 0) : QPoint();
            if (ag) {
                QMouseEvent a(QEvent::MouseButtonPress, QPointF(prise), ag->mapToGlobal(QPointF(prise)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &a);
                const QPoint milieu = (prise + cible) / 2;
                QMouseEvent b(QEvent::MouseMove, QPointF(milieu), ag->mapToGlobal(QPointF(milieu)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &b);
                QMouseEvent c(QEvent::MouseMove, QPointF(cible), ag->mapToGlobal(QPointF(cible)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &c);
                QMouseEvent d(QEvent::MouseButtonRelease, QPointF(cible), ag->mapToGlobal(QPointF(cible)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &d);
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("déplacée : 04.11.2026 14:15"); }));
            // un clic dans le vide (2.75) : lundi 10:40 donne le quart d'heure d'avant, 10:30
            ag = e.findChild<Agenda *>();
            if (ag) {
                const QPoint vide = ag->point_de(QDate(2026, 11, 2), QTime(10, 40));
                QMouseEvent a(QEvent::MouseButtonPress, QPointF(vide), ag->mapToGlobal(QPointF(vide)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &a);
                QMouseEvent b(QEvent::MouseButtonRelease, QPointF(vide), ag->mapToGlobal(QPointF(vide)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(ag, &b);
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("créneau : 02.11.2026 10:30"); }));
            // l'aperçu de l'onglet Écrans (1er novembre 2026) : l'agenda, sans données, montre une semaine de travail
            OngletEcrans o;
            o.montrer(dossier.path());
            o.choisir_ecran("de l'agenda");
            Agenda *apercu = o.findChild<Agenda *>();
            VERIFIER(apercu && apercu->jours().size() == 5 && apercu->jours().first().dayOfWeek() == 1);
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // La ligne de temps dessinée (3.69, chantier 9, H6, 2 décembre 2026) : une bande par piste ; un clic choisit ;
    // glisser un objet le dépose sur une autre piste, à un autre début ; tirer son bord droit l'allonge. La machine reçoit
    // la piste, le début et la durée d'arrivée, et le programme décide.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("montage.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un plan, conservé, a : un nom (texte), une piste (nombre entier), un début (nombre entier), une durée (nombre entier), "
                    "un relevé des clés (texte), facultatif.\n"
                    "Le p vaut un nouveau plan :\n    Le nom vaut « A ».\n    La piste vaut 1.\n    Le début vaut 10.\n    La durée vaut 50.\n"
                    "    Le relevé des clés vaut « 0;20 ».\n"
                    "Conserver le p.\n"
                    "L'écran du montage montre :\n"
                    "    la liste des plans conservés, par début, avec la piste, le début, la durée et le nom, en ligne de temps, "
                    "les images clés par le relevé des clés,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on choisit un plan dans l'écran du montage :\n    Signaler « choisi : » puis le nom du plan.\n"
                    "Quand on déplace un plan dans l'écran du montage :\n"
                    "    La piste du plan devient la piste d'arrivée de l'écran.\n"
                    "    Le début du plan devient le début d'arrivée de l'écran.\n"
                    "    Signaler « déplacé : » puis la piste du plan puis le début du plan.\n"
                    "Quand on retaille un plan dans l'écran du montage :\n"
                    "    Le début du plan devient le début d'arrivée de l'écran.\n"
                    "    La durée du plan devient la durée d'arrivée de l'écran.\n"
                    "    Signaler « retaillé : » puis le début du plan puis la durée du plan puis (« [ » suivi de la touche d'arrivée de l'écran suivi de « ] »).\n"
                    "Quand on déplace une image clé d'un plan dans l'écran du montage :\n"
                    "    Le relevé des clés du plan devient « 0; » suivi de l'image clé d'arrivée de l'écran.\n"
                    "    Signaler « clé : » puis l'image clé de départ de l'écran puis l'image clé d'arrivée de l'écran.\n"
                    "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.resize(1100, 700);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto signal = [&e]() -> QString {
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->property("message").toString() == "signal" && l->isVisible()) return l->text();
            return QString();
        };
        auto glisser = [](LigneDeTemps *lt, QPoint de, QPoint a, Qt::KeyboardModifiers m = Qt::NoModifier) {
            QMouseEvent p(QEvent::MouseButtonPress, QPointF(de), lt->mapToGlobal(QPointF(de)), Qt::LeftButton, Qt::LeftButton, m);
            QApplication::sendEvent(lt, &p);
            const QPoint milieu = (de + a) / 2;
            QMouseEvent m1(QEvent::MouseMove, QPointF(milieu), lt->mapToGlobal(QPointF(milieu)), Qt::NoButton, Qt::LeftButton, m);
            QApplication::sendEvent(lt, &m1);
            QMouseEvent m2(QEvent::MouseMove, QPointF(a), lt->mapToGlobal(QPointF(a)), Qt::NoButton, Qt::LeftButton, m);
            QApplication::sendEvent(lt, &m2);
            QMouseEvent r(QEvent::MouseButtonRelease, QPointF(a), lt->mapToGlobal(QPointF(a)), Qt::LeftButton, Qt::NoButton, m);
            QApplication::sendEvent(lt, &r);
        };
        LigneDeTemps *lt = nullptr;
        VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && !lt->place(0).isNull(); }));
        if (lt) {
            const QRect r = lt->place(0);
            // le plan sur la première piste, de l'image 10 à l'image 60
            VERIFIER(r.left() == lt->point_de(1, 10).x() && r.width() == (int)(50 * lt->pixels_par_image()));
            VERIFIER(lt->pistes() == 1);
            VERIFIER(lt->poignee(0, false).isNull() && lt->poignee(0, true).isNull() && lt->fondu(0, false) == 0);   // 3.124 : sans la clause, rien
            // 3.151 : deux images clés, 0 et 20 : des losanges au bas du plan, sur les images 10 et 30 du montage
            VERIFIER(lt->cles_de(0) == QList<int>({0, 20}));
            VERIFIER(lt->losange(0, 1).center().x() == lt->point_de(1, 30).x() && lt->losange(0, 1).bottom() < r.bottom());
            VERIFIER(lt->textes_de(0) == QStringList{"A"});   // le relevé n'est pas un texte du plan
            glisser(lt, r.center(), r.center());   // un clic sans geste : choisir
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("choisi : A"); }));
            // glisser son milieu vers la piste 2, à l'image 100 (saisi en son milieu : on décale d'autant)
            lt = e.findChild<LigneDeTemps *>();
            const QRect r2 = lt ? lt->place(0) : QRect();
            if (lt) glisser(lt, r2.center(), QPoint(lt->point_de(2, 100).x() + (r2.center().x() - r2.left()), lt->point_de(2, 100).y()));
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("déplacé : 2 100"); }));
            // tirer le bord droit de 20 images : la durée passe de 50 à 70, le début reste
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->pistes() == 2; }));
            if (lt) {
                const QRect r3 = lt->place(0);
                const QPoint bord(r3.right() - 1, r3.center().y());
                glisser(lt, bord, bord + QPoint((int)(20 * lt->pixels_par_image()), 0));
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("retaillé : 100 70 []"); }));   // sans touche : « »
            // 3.146 : la touche tenue pendant le geste, lue au lâcher ; plusieurs, dans l'ordre Ctrl, Maj, Alt
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled() && lt->place(0).width() > 0; }));
            if (lt) {
                const QRect r4 = lt->place(0);
                const QPoint bord(r4.right() - 1, r4.center().y());
                glisser(lt, bord, bord + QPoint((int)(10 * lt->pixels_par_image()), 0), Qt::AltModifier);
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("retaillé : 100 80 [Alt]"); }));
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled() && lt->place(0).width() > 0; }));
            if (lt) {
                const QRect r5 = lt->place(0);
                const QPoint bord(r5.right() - 1, r5.center().y());
                glisser(lt, bord, bord - QPoint((int)(10 * lt->pixels_par_image()), 0), Qt::AltModifier | Qt::ShiftModifier | Qt::ControlModifier);
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("retaillé : 100 70 [Ctrl+Maj+Alt]"); }));
            // 3.151 : tirer le losange de la clé 20 de 15 images vers la droite ; le programme reçoit 20 et 35, et la ligne de
            // temps relit le relevé qu'il écrit
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->isEnabled() && !lt->losange(0, 1).isNull(); }));
            if (lt) {
                const QPoint c = lt->losange(0, 1).center();
                VERIFIER(c.x() == lt->point_de(2, 120).x());   // début 100 + 20
                glisser(lt, c, c + QPoint((int)std::lround(15 * lt->pixels_par_image()), 0));
            }
            VERIFIER(attendre([&] { return signal() == QString::fromUtf8("clé : 20 35"); }));
            VERIFIER(attendre([&] { lt = e.findChild<LigneDeTemps *>(); return lt && lt->cles_de(0) == QList<int>({0, 35}); }));
            VERIFIER(lt && lt->place(0).left() == lt->point_de(2, 100).x() && lt->place(0).width() == (int)(70 * lt->pixels_par_image()));   // le plan n'a pas bougé
            // l'aperçu de l'onglet Écrans : la ligne de temps, sans données, se dessine aussi
            OngletEcrans o;
            o.montrer(dossier.path());
            o.choisir_ecran("du montage");
            VERIFIER(o.findChild<LigneDeTemps *>() != nullptr);
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    essai_des_fondus();   // les poignées de fondu de la ligne de temps (3.124, atelier 1.118)
    essai_du_dessin();    // les plans dessinés de la ligne de temps (3.136, atelier 1.131)
    essai_des_vumetres();   // les vumètres de l'aperçu (atelier 1.151)

    // Les pistes nommées (3.91) : la dernière colonne écrit le nom en tête de sa piste, et pas sur le plan ; une piste sans
    // objet garde son numéro ; la colonne des pistes s'élargit pour les noms
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("pistes.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une piste, conservée, a : un rang (nombre entier), un nom (texte).\n"
                    "Un plan, conservé, a : une piste (piste), un début (nombre entier), une durée (nombre entier), un nom (texte).\n"
                    "La v vaut une nouvelle piste :\n    Le rang vaut 2.\n    Le nom vaut « V1 Vidéo ».\nConserver la v.\n"
                    "Le p vaut un nouveau plan :\n    La piste vaut la v.\n    Le début vaut 0.\n    La durée vaut 30.\n"
                    "    Le nom vaut « rush ».\nConserver le p.\n"
                    "L'écran du montage montre :\n"
                    "    la liste des plans conservés, par début, avec le rang de la piste, le début, la durée et le nom, en ligne de "
                    "temps, les pistes nommées par le nom de la piste,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\nOuvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.resize(1100, 700);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        LigneDeTemps *lt = nullptr;
        while (z.elapsed() < 15000 && !(lt && !lt->place(0).isNull())) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            lt = e.findChild<LigneDeTemps *>();
        }
        VERIFIER(lt && !lt->place(0).isNull());
        if (lt) {
            VERIFIER(lt->pistes() == 2);
            VERIFIER(lt->nom_de_piste(2) == QString::fromUtf8("V1 Vidéo"));
            VERIFIER(lt->nom_de_piste(1) == "1");   // aucune ligne sur la piste 1 : son numéro
            VERIFIER(lt->textes_de(0) == QStringList{"rush"});   // le nom de la piste n'est pas écrit sur le plan
            VERIFIER(lt->point_de(1, 0).x() > 44);   // la colonne des pistes a pris la largeur du nom
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Les couleurs selon un champ (3.97) : chaque plan prend la couleur de sa valeur, aux teintes de Le Clap ; un plan
    // sans valeur garde la couleur de sa piste ; ni le nom de la piste ni la nature ne s'écrivent sur le plan
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("couleurs.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une piste, conservée, a : un rang (nombre entier), un nom (texte).\n"
                    "Un plan, conservé, a : une piste (piste), un début (nombre entier), une durée (nombre entier), un nom (texte), "
                    "une nature (« vidéo » en bleu, « image » en turquoise ou « carton » en violet), facultative.\n"
                    "La v vaut une nouvelle piste :\n    Le rang vaut 1.\n    Le nom vaut « V1 Vidéo ».\nConserver la v.\n"
                    "Le p vaut un nouveau plan :\n    La piste vaut la v.\n    Le début vaut 0.\n    La durée vaut 30.\n"
                    "    Le nom vaut « photo ».\n    La nature vaut « image ».\nConserver le p.\n"
                    "Le q vaut un nouveau plan :\n    La piste vaut la v.\n    Le début vaut 30.\n    La durée vaut 30.\n"
                    "    Le nom vaut « rush ».\nConserver le q.\n"
                    "L'écran du montage montre :\n"
                    "    la liste des plans conservés, par début, avec le rang de la piste, le début, la durée et le nom, en ligne de "
                    "temps, les pistes nommées par le nom de la piste, les couleurs selon la nature,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\nOuvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.resize(1100, 700);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        LigneDeTemps *lt = nullptr;
        while (z.elapsed() < 15000 && !(lt && !lt->place(1).isNull())) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            lt = e.findChild<LigneDeTemps *>();
        }
        VERIFIER(lt && !lt->place(1).isNull());
        if (lt) {
            VERIFIER(lt->couleur_de(0) == QColor("#3AB3A2"));   // une image : le turquoise de Le Clap
            VERIFIER(lt->couleur_de(1) == lt->couleur_de_piste(1));   // sans nature : la couleur de sa piste
            VERIFIER(lt->nom_de_piste(1) == QString::fromUtf8("V1 Vidéo"));
            VERIFIER(lt->textes_de(0) == QStringList{"photo"});
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // L'aperçu du film (3.100, 4 décembre 2026) : « l'aperçu du film, d'après …, à la tête ». Le montage entier, le texte
    // d'un « .clap », passe par le moteur du film : une image rouge, sa saturation à −1, se montre grise. L'aperçu des
    // lignes ne lit pas la retouche : seul le film la rend.
    {
        QTemporaryDir dossier;
        QImage rouge(64, 36, QImage::Format_RGB32);
        rouge.fill(QColor(220, 20, 20));
        VERIFIER(rouge.save(dossier.filePath("rouge.png")));
        const QString prog = dossier.filePath("film.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            const QByteArray d = dossier.path().toUtf8();
            f.write("Un plan, conservé, a : un nom (texte), une piste (nombre entier), un début (nombre entier), une durée (nombre entier).\n"
                    "Le r vaut un nouveau plan :\n    Le nom vaut « R ».\n    La piste vaut 1.\n    Le début vaut 0.\n    La durée vaut 60.\nConserver le r.\n"
                    "Le montage écrit vaut « {\"app\":\"le-clap\",\"version\":2,\"projet\":{\"nom\":\"essai\",\"format\":\"16:9\",\"cadence\":\"30\","
                    "\"medias\":[{\"id\":\"m1\",\"nom\":\"rouge.png\",\"genre\":\"image\",\"chemin\":\"" + d + "/rouge.png\"}],"
                    "\"pistes\":[{\"id\":\"v\",\"genre\":\"principale\",\"muet\":false,\"volume\":1,\"plans\":[{\"id\":\"c1\",\"type\":\"media\","
                    "\"media\":\"m1\",\"duree\":60,\"cadre\":\"ajuster\",\"retouche\":{\"filtre\":\"aucun\",\"lum\":0,\"con\":0,\"sat\":-1,"
                    "\"temp\":0,\"flou\":0,\"mosaique\":0,\"vignette\":0}}]}]}} ».\n"
                    "L'écran du montage montre :\n"
                    "    l'aperçu du film, d'après le montage écrit, à la tête,\n"
                    "    la liste des plans conservés, par début, avec la piste, le début, la durée et le nom, en ligne de temps,\n"
                    "    une tête (nombre entier), 10 au départ,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.resize(1100, 800);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 20000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        Apercu *ap = nullptr;
        VERIFIER(attendre([&] { ap = e.findChild<Apercu *>(); return ap != nullptr; }));
        if (ap && ap->moteur()) {
            const auto teinte = [&] { const QImage i = ap->image(); return i.isNull() ? QColor() : i.pixelColor(i.width() / 2, i.height() / 2); };
            VERIFIER(attendre([&] { return ap->du_film() && teinte().isValid() && teinte().red() > 40; }));
            const QColor c = teinte();
            VERIFIER(qAbs(c.red() - c.green()) < 14 && qAbs(c.red() - c.blue()) < 14);   // grise : la saturation à −1 est rendue
            VERIFIER(ap->plans_rendus() == 1 && ap->fichiers_introuvables() == 0);
            VERIFIER(ap->fin() == 60);
            VERIFIER(ap->position() == 10);
        } else if (ap) VERIFIER(!ap->moteur());
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // L'aperçu (3.76, chantier 9, H5, 3 décembre 2026) : l'image du montage à la tête de lecture. Deux images fixes sur la
    // piste 1, rouge de 0 à 60, bleue de 60 à 120 ; la zone de la tête mène l'aperçu, dès sa valeur de départ. Sans GES, il le dit.
    {
        QTemporaryDir dossier;
        QImage rouge(64, 36, QImage::Format_RGB32), bleu(64, 36, QImage::Format_RGB32);
        rouge.fill(QColor(220, 20, 20));
        bleu.fill(QColor(20, 20, 220));
        VERIFIER(rouge.save(dossier.filePath("rouge.png")) && bleu.save(dossier.filePath("bleu.png")));
        const QString prog = dossier.filePath("apercu.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            const QByteArray d = dossier.path().toUtf8();
            f.write("Un plan, conservé, a : un nom (texte), une piste (nombre entier), un début (nombre entier), une durée (nombre entier), "
                    "un chemin (texte), une entrée (nombre entier).\n"
                    "Le r vaut un nouveau plan :\n    Le nom vaut « R ».\n    La piste vaut 1.\n    Le début vaut 0.\n    La durée vaut 60.\n"
                    "    Le chemin vaut « " + d + "/rouge.png ».\n    L'entrée vaut 0.\nConserver le r.\n"
                    "Le b vaut un nouveau plan :\n    Le nom vaut « B ».\n    La piste vaut 1.\n    Le début vaut 60.\n    La durée vaut 60.\n"
                    "    Le chemin vaut « " + d + "/bleu.png ».\n    L'entrée vaut 0.\nConserver le b.\n"
                    "L'écran du montage montre :\n"
                    "    la liste des plans conservés, par début, avec la piste, le début, la durée et le nom, en ligne de temps,\n"
                    "    l'aperçu de la ligne de temps, avec le chemin et l'entrée, à la tête,\n"
                    "    une tête (nombre entier), 90 au départ,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran du montage.\n");
        }
        Execution e(prog);
        e.resize(1100, 800);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        Apercu *ap = nullptr;
        VERIFIER(attendre([&] { ap = e.findChild<Apercu *>(); return ap != nullptr; }));
        if (ap && ap->moteur()) {
            const auto teinte = [&] { const QImage i = ap->image(); return i.isNull() ? QColor() : i.pixelColor(i.width() / 2, i.height() / 2); };
            // la valeur de départ de la zone mène la tête : à l'image 90, le bleu
            VERIFIER(attendre([&] { return teinte().blue() > 150 && teinte().red() < 100; }));
            VERIFIER(ap->position() == 90);
            VERIFIER(ap->plans_rendus() == 2 && ap->fichiers_introuvables() == 0);
            QLineEdit *tete = nullptr;
            for (QLineEdit *l : e.findChildren<QLineEdit *>())
                if (l->text() == "90") tete = l;
            VERIFIER(tete != nullptr);
            if (tete) tete->setText("10");   // la zone tapée mène la tête : à l'image 10, le rouge
            VERIFIER(attendre([&] { return teinte().red() > 150 && teinte().blue() < 100; }));
            VERIFIER(ap->position() == 10);
            // atelier 1.40 : le banc de montage, à la façon de Le Clap. La ligne de temps dessine la tête ; sa règle
            // la mène ; le temps s'écrit en minutes, secondes, images ; les flèches, Début, Fin et l'espace commandent
            auto *lt = e.findChild<LigneDeTemps *>();
            VERIFIER(lt != nullptr);
            if (lt && tete) {
                VERIFIER(attendre([&] { return lt->tete() == 10; }));
                VERIFIER(ap->temps_ecrit() == QString::fromUtf8("0:00.10  /  0:04.00"));   // 120 images, à 30 par seconde
                const QPoint ou(lt->x_de_image(40), 6);   // dans la règle, à l'image 40
                QMouseEvent presse(QEvent::MouseButtonPress, QPointF(ou), QPointF(lt->mapToGlobal(ou)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(lt, &presse);
                QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(ou), QPointF(lt->mapToGlobal(ou)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(lt, &lache);
                VERIFIER(attendre([&] { return tete->text() == "40" && ap->position() == 40 && lt->tete() == 40; }));
                lt->setFocus();   // hors d'une zone de saisie : les touches sont celles du banc
                auto touche = [&](int cle, Qt::KeyboardModifiers m = Qt::NoModifier) {
                    QKeyEvent k(QEvent::KeyPress, cle, m);
                    QApplication::sendEvent(lt, &k);
                };
                touche(Qt::Key_Right);
                VERIFIER(attendre([&] { return ap->position() == 41 && tete->text() == "41" && lt->tete() == 41; }));
                touche(Qt::Key_Left, Qt::ShiftModifier);   // une seconde en arrière
                VERIFIER(attendre([&] { return ap->position() == 11 && tete->text() == "11"; }));
                touche(Qt::Key_End);
                VERIFIER(attendre([&] { return ap->position() == 120 && tete->text() == "120"; }));
                touche(Qt::Key_Home);
                VERIFIER(attendre([&] { return ap->position() == 0 && tete->text() == "0"; }));
                touche(Qt::Key_Space);
                VERIFIER(ap->en_lecture());
                touche(Qt::Key_Space);
                VERIFIER(!ap->en_lecture());
                const double avant = lt->pixels_par_image();
                touche(Qt::Key_Plus);
                VERIFIER(lt->pixels_par_image() > avant);
                touche(Qt::Key_Minus);
                // les couleurs de Le Clap, thème sombre : la piste noire, le plan de la piste 1 orange
                const QImage vue = lt->grab().toImage();
                const QRect plan = lt->place(0);
                VERIFIER(vue.pixelColor(plan.right() - 20, plan.bottom() - 5) == Banc::plan(1));
                VERIFIER(vue.pixelColor(lt->x_de_image(300), plan.center().y() + 46) == Banc::piste());
            }
        } else if (ap) {
            VERIFIER(!ap->moteur());   // construit sans GES : l'aperçu le dit
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    essai_du_film();
    essai_des_boutons_mobiles();
    essai_de_la_traduction();
    essai_du_choix_de_langue();
    essai_de_la_qr_facture();

    // Un ensemble envoyé (2.79) : une liste JSON, comme DeepL la veut (« "text": ["…"] ») ; son 456 (quota épuisé) se rattrape
    {
        QTcpServer service;
        VERIFIER(service.listen(QHostAddress::LocalHost));
        QByteArray recu;
        QObject::connect(&service, &QTcpServer::newConnection, &service, [&] {
            QTcpSocket *so = service.nextPendingConnection();
            QObject::connect(so, &QTcpSocket::readyRead, so, [&, so] {
                recu += so->readAll();
                const int fin_tete = recu.indexOf("\r\n\r\n");
                if (fin_tete < 0) return;
                const int lg = recu.mid(0, fin_tete).toLower().indexOf("content-length:");
                const int attendu = lg < 0 ? 0 : recu.mid(lg + 15, recu.indexOf("\r\n", lg) - lg - 15).trimmed().toInt();
                if (recu.size() - fin_tete - 4 < attendu) return;
                const bool bon = recu.contains("\"text\":[\"Hello\"]") && recu.contains("DeepL-Auth-Key k-essai");
                const QByteArray corps = bon ? "{\"message\":\"Quota exceeded\"}" : "{\"translations\":[{\"text\":\"mauvais corps\"}]}";
                so->write(QByteArray(bon ? "HTTP/1.1 456 Quota Exceeded" : "HTTP/1.1 200 OK") + "\r\nContent-Type: application/json\r\nContent-Length: "
                          + QByteArray::number(corps.size()) + "\r\nConnection: close\r\n\r\n" + corps);
                so->disconnectFromHost();
            });
        });
        QTemporaryDir d;
        QFile f(d.filePath("t.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(QString::fromUtf8(
            "Les textes valent un ensemble vide.\n"
            "Les textes gagnent « Hello ».\n"
            "Essayer :\n"
            "    La r vaut l'envoi à « http://127.0.0.1:%1/v2/translate » avec :\n"
            "        l'en-tête « Authorization » : « DeepL-Auth-Key k-essai »,\n"
            "    et de :\n"
            "        « text » : les textes,\n"
            "        « target_lang » : « FR ».\n"
            "    Afficher « traduit » puis le champ « translations.0.text » de la r.\n"
            "En cas d'échec :\n"
            "    Afficher « repli » puis le motif de l'échec.\n"
            "Afficher « fin ».\n").arg(service.serverPort()).toUtf8());
        f.close();
        Execution e(d.filePath("t.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 20000 && !fil().contains("fin")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(fil().contains(QString::fromUtf8("repli Le service a répondu 456")));
        VERIFIER(!fil().contains("mauvais corps"));
    }

    // Écoutille, la traduction (1er novembre 2026) : DeepL d'abord (api-free, la clé dans l'en-tête, le texte en liste) ; s'il
    // répond 456 (quota épuisé), Google (la clé dans l'adresse) ; sans clé, rien
    {
        QTcpServer service;
        VERIFIER(service.listen(QHostAddress::LocalHost));
        QByteArray tout;
        QObject::connect(&service, &QTcpServer::newConnection, &service, [&] {
            QTcpSocket *so = service.nextPendingConnection();
            auto *recu = new QByteArray;
            QObject::connect(so, &QTcpSocket::readyRead, so, [&, so, recu] {
                *recu += so->readAll();
                const int fin_tete = recu->indexOf("\r\n\r\n");
                if (fin_tete < 0) return;
                const int lg = recu->left(fin_tete).toLower().indexOf("content-length:");
                const int attendu = lg < 0 ? 0 : recu->mid(lg + 15, recu->indexOf("\r\n", lg) - lg - 15).trimmed().toInt();
                if (recu->size() - fin_tete - 4 < attendu) return;
                tout += *recu + "\n----\n";
                QByteArray statut = "200 OK", corps;
                if (recu->startsWith("POST /api-free.deepl.com/v2/translate")) {
                    if (recu->contains("\"text\":[\"Hello\"]")) { statut = "456 Quota Exceeded"; corps = "{\"message\":\"Quota exceeded\"}"; }
                    else corps = "{\"translations\":[{\"detected_source_language\":\"EN\",\"text\":\"Salut\"}]}";
                } else if (recu->startsWith("POST /translation.googleapis.com/language/translate/v2?key=g-essai"))
                    corps = "{\"data\":{\"translations\":[{\"translatedText\":\"Bonjour\"}]}}";
                else { statut = "404 Not Found"; corps = "{}"; }
                so->write("HTTP/1.1 " + statut + "\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(corps.size())
                          + "\r\nConnection: close\r\n\r\n" + corps);
                so->disconnectFromHost();
                delete recu;
            });
        });
        qputenv("GRYM_ESSAI_REDIRECTION", "https://=http://127.0.0.1:" + QByteArray::number(service.serverPort()) + "/");
        QTemporaryDir d;
        QFile src(QString(GRYM_SOURCE) + QString::fromUtf8("/projets/Écoutille/Écoutille.grym"));
        VERIFIER(src.open(QIODevice::ReadOnly));
        QString programme = QString::fromUtf8(src.readAll());
        const int ouvrir = programme.lastIndexOf(QString::fromUtf8("Ouvrir l'écran de veille."));
        VERIFIER(ouvrir > 0);
        programme = programme.left(ouvrir) + QString::fromUtf8(
            "Le rg vaut le réglage conservé.\n"
            "Traduire « Hello », qui donne la t0.\n"
            "Si la t0 est absente, afficher « essai sans clé ».\n"
            "La clé principale du rg devient « d-essai ».\n"
            "La clé de relève du rg devient « g-essai ».\n"
            "Traduire « Hello », qui donne la t1.\n"
            "Afficher « essai relève » puis la t1.\n"
            "Traduire « Hi », qui donne la t2.\n"
            "Afficher « essai principale » puis la t2.\n"
            "Afficher « fin des essais ».\n");
        QFile f(d.filePath(QString::fromUtf8("Écoutille.grym")));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(programme.toUtf8());
        f.close();
        Execution e(d.filePath(QString::fromUtf8("Écoutille.grym")));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 40000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!fil().contains("fin des essais")) std::printf("%s\n", qPrintable(fil().right(600)));
        VERIFIER(fil().contains(QString::fromUtf8("essai sans clé")));
        VERIFIER(fil().contains(QString::fromUtf8("essai relève Bonjour")));      // DeepL : 456 ; Google a traduit
        VERIFIER(fil().contains(QString::fromUtf8("essai principale Salut")));    // DeepL a traduit
        VERIFIER(tout.contains("Authorization: DeepL-Auth-Key d-essai") && !tout.contains("g-essai\",") && tout.contains("\"target_lang\":\"FR\""));
        qunsetenv("GRYM_ESSAI_REDIRECTION");
    }

    // « Signaler » (2.71) : après un geste réussi, le message au pied de la fenêtre ; un geste refusé l'efface
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un bouton « Payer »,\n    un bouton « Rater »,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Payer » dans l'écran x :\n    Signaler « Payé : » puis 20.\n"
                    "Quand on clique sur « Rater » dans l'écran x :\n    Signaler « jamais ».\n    Refuser « Non. ».\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto signal = [&e]() -> QLabel * {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->property("message").toString() == "signal") return l;
            return nullptr;
        };
        auto attendre = [](const std::function<bool()> &fini) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        attendre([&] { return bouton("Payer") != nullptr; });
        VERIFIER(signal() && signal()->isHidden());
        if (QPushButton *b = bouton("Payer")) b->click();
        attendre([&] { return signal() && signal()->isVisible(); });
        VERIFIER(signal() && signal()->isVisible() && signal()->text() == QString::fromUtf8("Payé : 20"));
        VERIFIER(signal() && signal()->geometry().bottom() < e.height() && signal()->geometry().left() > 0);
        attendre([&] { return bouton("Rater") != nullptr; });
        if (QPushButton *b = bouton("Rater")) b->click();
        attendre([&] { return signal() && signal()->isHidden(); });
        VERIFIER(signal() && signal()->isHidden());   // le refus a effacé le signal, « jamais » n'est pas venu
        attendre([&] { return bouton("Fermer") != nullptr; });
        if (QPushButton *b = bouton("Fermer")) b->click();
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Un bouton à confirmer (2.65) : le clic ouvre la question, Annuler la ferme sans rien faire, le bouton de la fenêtre
    // fait le clic ; avec un mot à taper, ce bouton ne s'active qu'avec le mot, majuscules et espaces tolérés
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un nom (texte), facultatif,\n"
                    "    un bouton « Supprimer », à confirmer par « Supprimer ce patient ? »,\n"
                    "    un bouton « Effacer », à confirmer par « Effacer pour toujours ? » en tapant « effacer ».\n"
                    "Quand on clique sur « Supprimer » dans l'écran x :\n    Le nom de l'écran devient « S ».\n"
                    "Quand on clique sur « Effacer » dans l'écran x :\n    Le nom de l'écran devient « E ».\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto dialogue = [&e]() -> QDialog * {
            for (QDialog *d : e.findChildren<QDialog *>("confirmation")) if (d->isVisible()) return d;
            return nullptr;
        };
        auto nom = [&e]() -> QString {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->objectName() != "mot-confirmation" && l->isVisible()) return l->text();
            return QString("?");
        };
        auto attendre = [](const std::function<bool()> &fini) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        attendre([&] { return bouton("Supprimer") != nullptr; });
        QPushButton *sup = bouton("Supprimer");
        VERIFIER(sup != nullptr);
        if (sup) {
            sup->click();
            attendre([&] { return dialogue() != nullptr; });
            QDialog *d = dialogue();
            VERIFIER(d && d->findChild<QLabel *>() && d->findChild<QLabel *>()->text() == QString::fromUtf8("Supprimer ce patient ?"));
            if (d) {
                for (QPushButton *b : d->findChildren<QPushButton *>()) if (b->text() == "Annuler") { VERIFIER(b->isDefault()); b->click(); break; }
            }
            attendre([&] { return dialogue() == nullptr; });
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 300) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(nom() == "");   // annulé : rien ne s'est passé
            bouton("Supprimer")->click();
            attendre([&] { return dialogue() != nullptr; });
            if (QDialog *d2 = dialogue()) { if (auto *o = d2->findChild<QPushButton *>("confirmer")) o->click(); }
            attendre([&] { return nom() == "S"; });
            VERIFIER(nom() == "S");
        }
        attendre([&] { return bouton("Effacer") != nullptr; });
        if (QPushButton *eff = bouton("Effacer")) {
            eff->click();
            attendre([&] { return dialogue() != nullptr; });
            QDialog *d = dialogue();
            QPushButton *oui = d ? d->findChild<QPushButton *>("confirmer") : nullptr;
            QLineEdit *mot = d ? d->findChild<QLineEdit *>("mot-confirmation") : nullptr;
            VERIFIER(oui && mot && !oui->isEnabled());
            if (oui && mot) {
                mot->setText("efface");
                VERIFIER(!oui->isEnabled());
                mot->setText(" Effacer ");
                VERIFIER(oui->isEnabled());
                oui->click();
            }
            attendre([&] { return nom() == "E"; });
            VERIFIER(nom() == "E");
        } else VERIFIER(false);
    }

    // « … si l'écran est modifié » (2.67) : sans saisie, le clic part sans question ; une zone tapée la pose ; après
    // « Enregistrer », qui écrit dans la base, plus de question ; Échap vaut un clic sur « Fermer », question comprise
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un patient, conservé, a :\n    un nom (texte).\n"
                    "L'écran x montre :\n    un nom (texte), facultatif,\n    un bouton « Enregistrer »,\n"
                    "    un bouton « Fermer », à confirmer par « Fermer sans enregistrer ? » si l'écran est modifié.\n"
                    "Quand on clique sur « Enregistrer » dans l'écran x :\n    Le p vaut un nouveau patient :\n"
                    "        Le nom vaut le nom de l'écran.\n    Conserver le p.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Le nom de l'écran devient « F ».\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto dialogue = [&e]() -> QDialog * {
            for (QDialog *d : e.findChildren<QDialog *>("confirmation")) if (d->isVisible()) return d;
            return nullptr;
        };
        auto zone = [&e]() -> QLineEdit * {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) return l;
            return nullptr;
        };
        auto attendre = [](const std::function<bool()> &fini) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        auto repos = [] {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 300) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        auto annuler = [&] {
            if (QDialog *d = dialogue())
                for (QPushButton *b : d->findChildren<QPushButton *>()) if (b->text() == "Annuler") { b->click(); break; }
            attendre([&] { return dialogue() == nullptr; });
        };
        attendre([&] { return bouton("Fermer") != nullptr && zone() != nullptr; });
        VERIFIER(bouton("Fermer") && zone());
        if (bouton("Fermer") && zone()) {
            bouton("Fermer")->click();   // rien de saisi : pas de question
            attendre([&] { return zone() && zone()->text() == "F"; });
            VERIFIER(dialogue() == nullptr && zone()->text() == "F");
            zone()->setText("Anne");
            zone()->setModified(true);
            bouton("Fermer")->click();   // une saisie pas encore envoyée : la question
            attendre([&] { return dialogue() != nullptr; });
            VERIFIER(dialogue() != nullptr);
            annuler();
            bouton("Enregistrer")->click();   // la saisie part, puis s'écrit dans la base
            attendre([&] { return bouton("Enregistrer") && bouton("Enregistrer")->isEnabled() && !zone()->isModified(); });
            repos();
            bouton("Fermer")->click();   // enregistrée : plus de question
            attendre([&] { return zone()->text() == "F"; });
            VERIFIER(dialogue() == nullptr && zone()->text() == "F");
            zone()->setText("Bea");
            zone()->setModified(true);
            QShortcut *echap = nullptr;   // Échap : le bouton « Fermer », sa question comprise
            for (QShortcut *x : e.findChildren<QShortcut *>()) if (x->key() == QKeySequence(Qt::Key_Escape)) echap = x;
            VERIFIER(echap != nullptr);
            if (echap) emit echap->activated();
            attendre([&] { return dialogue() != nullptr; });
            VERIFIER(dialogue() != nullptr);
            annuler();
            // la croix de la fenêtre (31 octobre 2026) : la même question ; « Annuler » laisse l'écran et sa saisie
            e.close();
            attendre([&] { return dialogue() != nullptr; });
            VERIFIER(dialogue() != nullptr && e.isVisible());
            annuler();
            repos();
            VERIFIER(e.isVisible() && zone() && zone()->text() == "Bea");
            e.close();   // confirmée : l'écran se ferme sans passer par « Fermer », puis la fenêtre
            attendre([&] { return dialogue() != nullptr; });
            if (QDialog *d = dialogue()) { if (auto *o = d->findChild<QPushButton *>("confirmer")) o->click(); }
            attendre([&] { return !e.isVisible(); });
            VERIFIER(!e.isVisible());
        }
    }

    // grammaire 3.133 : l'écran en allemand ; le bouton « Fermer » s'affiche « Schliessen », garde son nom français dans
    // la propriété « source », et Échap le trouve par ce nom-là
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'application parle français et allemand.\nEn allemand, « Fermer » se dit « Schliessen ».\n"
                    "L'écran x montre :\n    un nom (texte), facultatif,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Le nom de l'écran devient « F ».\n"
                    "Passer l'application en allemand.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto zone = [&e]() -> QLineEdit * {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) return l;
            return nullptr;
        };
        auto attendre = [](const std::function<bool()> &fini) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        attendre([&] { return bouton("Schliessen") != nullptr && zone() != nullptr; });
        VERIFIER(bouton("Schliessen") && zone() && !bouton("Fermer"));
        if (bouton("Schliessen") && zone()) {
            VERIFIER(bouton("Schliessen")->property("source").toString() == QString::fromUtf8("Fermer"));
            QShortcut *echap = nullptr;
            for (QShortcut *x : e.findChildren<QShortcut *>()) if (x->key() == QKeySequence(Qt::Key_Escape)) echap = x;
            VERIFIER(echap != nullptr);
            if (echap) emit echap->activated();
            attendre([&] { return zone() && zone()->text() == "F"; });
            VERIFIER(zone() && zone()->text() == "F");
        }
    }

    // « , au clavier « N » » (2.68) : le raccourci clique le bouton, la saisie en cours envoyée d'abord ; un bouton
    // masqué ne répond pas au sien ; l'infobulle montre la combinaison
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un nom (texte), facultatif,\n    un bouton « Nouveau », au clavier « N »,\n"
                    "    un bouton « Caché », au clavier « K », visible si faux,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Nouveau » dans l'écran x :\n    Le nom de l'écran devient le nom de l'écran suivi de « + ».\n"
                    "Quand on clique sur « Caché » dans l'écran x :\n    Le nom de l'écran devient « K ».\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto zone = [&e]() -> QLineEdit * {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) return l;
            return nullptr;
        };
        auto raccourci = [&e](const char *touches) -> QShortcut * {
            for (QShortcut *x : e.findChildren<QShortcut *>()) if (x->key() == QKeySequence(QString::fromUtf8(touches))) return x;
            return nullptr;
        };
        auto attendre = [](const std::function<bool()> &fini) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        attendre([&] { return zone() != nullptr && raccourci("Ctrl+N") != nullptr; });
        VERIFIER(zone() && raccourci("Ctrl+N") && raccourci("Ctrl+K"));
        if (zone() && raccourci("Ctrl+N") && raccourci("Ctrl+K")) {
            QPushButton *nouveau = nullptr;
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == "Nouveau") nouveau = b;
            VERIFIER(nouveau && !nouveau->toolTip().isEmpty());
            zone()->setFocus();
            zone()->setText("Anne");
            zone()->setModified(true);   // une saisie pas encore envoyée : le raccourci l'envoie avant le clic
            emit raccourci("Ctrl+N")->activated();
            attendre([&] { return zone()->text() == "Anne+"; });
            VERIFIER(zone()->text() == "Anne+");
            emit raccourci("Ctrl+K")->activated();   // « Caché » n'est pas visible : rien
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(zone()->text() == "Anne+");
        } else VERIFIER(false);
    }

    // Les touches seules (3.94) : « Suppr » (et le retour arrière, la touche « delete » d'un Mac), « , », « ; » et « . »
    // cliquent leur bouton sans Ctrl, tant qu'on n'écrit pas dans une zone ; dans une zone, la touche s'y écrit ; avec
    // Ctrl, rien. L'infobulle nomme la touche.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("touches.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un compte (nombre entier), 0 au départ,\n    une note (texte), facultative,\n"
                    "    un bouton « Enlever », au clavier « Suppr »,\n    un bouton « Avant », au clavier « , »,\n"
                    "    un bouton « Après », au clavier « ; »,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Enlever » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 1.\n"
                    "Quand on clique sur « Avant » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 10.\n"
                    "Quand on clique sur « Après » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 100.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.activateWindow();
        e.demarrer();
        auto zones = [&e]() {
            QVector<QLineEdit *> v;
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) v << l;
            return v;
        };
        auto compte = [&]() { return zones().size() >= 1 ? zones()[0]->text() : QString(); };
        auto bouton = [&e](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto patienter = [](const std::function<bool()> &fini, int ms = 15000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        // une touche pressée hors d'une zone, quand l'écran répond (ses boutons actifs)
        auto presser = [&](int touche, const QString &texte, Qt::KeyboardModifiers m = Qt::NoModifier) {
            patienter([&] { return bouton("Fermer") && bouton("Fermer")->isEnabled(); });
            QPushButton *ailleurs = bouton("Fermer");
            if (!ailleurs) return;
            ailleurs->setFocus();
            QKeyEvent appui(QEvent::KeyPress, touche, m, texte), relache(QEvent::KeyRelease, touche, m, texte);
            QApplication::sendEvent(ailleurs, &appui);
            QApplication::sendEvent(ailleurs, &relache);
        };
        patienter([&] { return zones().size() == 2 && bouton("Fermer") && compte() == "0"; });
        VERIFIER(zones().size() == 2 && bouton("Enlever") && compte() == "0");
        if (zones().size() == 2 && bouton("Enlever")) {
            VERIFIER(bouton("Enlever")->toolTip() == "Suppr");
            VERIFIER(bouton("Avant")->toolTip() == ",");
            presser(Qt::Key_Delete, QString());
            patienter([&] { return compte() == "1"; });
            VERIFIER(compte() == "1");
            presser(Qt::Key_Backspace, QString(QChar(8)));
            patienter([&] { return compte() == "2"; });
            VERIFIER(compte() == "2");
            presser(Qt::Key_Comma, ",");
            patienter([&] { return compte() == "12"; });
            VERIFIER(compte() == "12");
            presser(Qt::Key_Semicolon, ";", Qt::ShiftModifier);   // le point-virgule, Maj+virgule au clavier suisse
            patienter([&] { return compte() == "112"; });
            VERIFIER(compte() == "112");
            presser(Qt::Key_Comma, ",", Qt::ControlModifier);   // avec Ctrl : rien
            patienter([] { return false; }, 400);
            VERIFIER(compte() == "112");
            QLineEdit *note = zones()[1];   // dans une zone, la virgule s'écrit, le bouton ne part pas
            note->setFocus();
            QKeyEvent appui(QEvent::KeyPress, Qt::Key_Comma, Qt::NoModifier, ","), relache(QEvent::KeyRelease, Qt::Key_Comma, Qt::NoModifier, ",");
            QApplication::sendEvent(note, &appui);
            QApplication::sendEvent(note, &relache);
            patienter([] { return false; }, 400);
            VERIFIER(note->text() == ",");
            VERIFIER(compte() == "112");
        } else VERIFIER(false);
        if (QPushButton *f = bouton("Fermer")) f->click();
        patienter([] { return false; }, 300);
    }

    // Les lettres seules (3.103) : « , à la touche « S » » clique son bouton sans Ctrl, en minuscule comme en majuscule,
    // tant qu'on n'écrit pas dans une zone ; Ctrl+S ne part pas ; « au clavier « K » » du même bouton reste Ctrl+K ;
    // l'infobulle dit les deux.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("lettres.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un compte (nombre entier), 0 au départ,\n    une note (texte), facultative,\n"
                    "    un bouton « Couper », au clavier « K », à la touche « S »,\n    un bouton « Titre », à la touche « T »,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Couper » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 1.\n"
                    "Quand on clique sur « Titre » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 10.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.activateWindow();
        e.demarrer();
        auto zones = [&e]() {
            QVector<QLineEdit *> v;
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) v << l;
            return v;
        };
        auto compte = [&]() { return zones().size() >= 1 ? zones()[0]->text() : QString(); };
        auto bouton = [&e](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto patienter = [](const std::function<bool()> &fini, int ms = 15000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        auto presser = [&](int touche, const QString &texte, Qt::KeyboardModifiers m = Qt::NoModifier) {
            patienter([&] { return bouton("Fermer") && bouton("Fermer")->isEnabled(); });
            QPushButton *ailleurs = bouton("Fermer");
            if (!ailleurs) return;
            ailleurs->setFocus();
            QKeyEvent appui(QEvent::KeyPress, touche, m, texte), relache(QEvent::KeyRelease, touche, m, texte);
            QApplication::sendEvent(ailleurs, &appui);
            QApplication::sendEvent(ailleurs, &relache);
        };
        patienter([&] { return zones().size() == 2 && bouton("Fermer") && compte() == "0"; });
        VERIFIER(zones().size() == 2 && bouton("Couper") && bouton("Titre") && compte() == "0");
        if (zones().size() == 2 && bouton("Couper") && bouton("Titre")) {
            VERIFIER(bouton("Titre")->toolTip() == "T");
            VERIFIER(bouton("Couper")->toolTip().endsWith(", S") && bouton("Couper")->toolTip().contains("K"));
            presser(Qt::Key_S, "s");
            patienter([&] { return compte() == "1"; });
            VERIFIER(compte() == "1");
            presser(Qt::Key_S, "S", Qt::ShiftModifier);   // en majuscule aussi
            patienter([&] { return compte() == "2"; });
            VERIFIER(compte() == "2");
            presser(Qt::Key_T, "t");
            patienter([&] { return compte() == "12"; });
            VERIFIER(compte() == "12");
            presser(Qt::Key_S, "s", Qt::ControlModifier);   // Ctrl+S : ce n'est pas la touche seule
            patienter([] { return false; }, 400);
            VERIFIER(compte() == "12");
            QLineEdit *note = zones()[1];   // dans une zone, la lettre s'écrit
            note->setFocus();
            QKeyEvent appui(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier, "s"), relache(QEvent::KeyRelease, Qt::Key_S, Qt::NoModifier, "s");
            QApplication::sendEvent(note, &appui);
            QApplication::sendEvent(note, &relache);
            patienter([] { return false; }, 400);
            VERIFIER(note->text() == "s");
            VERIFIER(compte() == "12");
        } else VERIFIER(false);
        if (QPushButton *f = bouton("Fermer")) f->click();
        patienter([] { return false; }, 300);
    }

    // Un geste qui dure (atelier 1.94, « il faut une barre de progression ») : passé une demi-seconde, l'écran montre que
    // le travail est en cours, au pied de la fenêtre ; il l'ôte dès que l'écran attend de nouveau. Un geste bref ne
    // montre rien.
#ifndef Q_OS_WIN
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("lent.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un compte (nombre entier), 0 au départ,\n    un bouton « Lent »,\n    un bouton « Bref »,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Lent » dans l'écran x :\n    Les arguments valent la liste « 2 ».\n"
                    "    Le rien vaut la sortie de la commande « sleep » avec les arguments.\n    Le compte de l'écran devient le compte de l'écran + 1.\n"
                    "Quand on clique sur « Bref » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 10.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto patienter = [](const std::function<bool()> &fini, int ms = 15000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return fini();
        };
        auto bouton = [&e](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        auto compte = [&e]() {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) return l->text();
            return QString();
        };
        auto occupe = [&e]() { QWidget *w = e.findChild<QWidget *>("occupe"); return w && w->isVisible(); };
        VERIFIER(patienter([&] { return bouton("Lent") && bouton("Bref"); }));
        VERIFIER(e.findChild<QWidget *>("occupe") != nullptr && !occupe());
        if (bouton("Bref")) {
            bouton("Bref")->click();
            bool vu = false;
            VERIFIER(patienter([&] { vu = vu || occupe(); return compte() == "10"; }));
            VERIFIER(!vu);   // un geste bref : rien ne clignote
        }
        VERIFIER(patienter([&] { return bouton("Lent") != nullptr; }));
        if (bouton("Lent")) {
            bouton("Lent")->click();
            VERIFIER(patienter([&] { return occupe(); }, 1900));   // avant la fin de la commande, qui dure 2 secondes
            VERIFIER(patienter([&] { return compte() == "11"; }));
            VERIFIER(patienter([&] { return !occupe(); }, 2000));
        }
        if (QPushButton *f = bouton("Fermer")) f->click();
        patienter([] { return false; }, 300);
    }
#endif

    // Un bouton qui choisit des fichiers (3.112) : le clic ouvre le sélecteur du système (ici GRYM_FICHIERS_CHOISIS, pour
    // ne pas ouvrir de fenêtre) ; les chemins s'ajoutent à la zone, un par ligne, la zone part, puis l'événement du bouton
    // se joue. Rien de choisi : rien ne se passe.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("choisit.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un dépôt de fichiers (texte), facultatif, sur plusieurs lignes,\n"
                    "    un compte (nombre entier), 0 au départ,\n    un reçu (texte), facultatif,\n"
                    "    un bouton « Importer », qui choisit des fichiers pour le dépôt de fichiers,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Importer » dans l'écran x :\n    Le compte de l'écran devient le compte de l'écran + 1.\n"
                    "    Pour chaque ligne parmi les lignes du dépôt de fichiers de l'écran :\n        Si ligne ≠ « », le reçu de l'écran devient ligne.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto patienter = [](const std::function<bool()> &fini, int ms = 15000) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !fini()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return fini();
        };
        auto bouton = [&e](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        auto lignes = [&e]() {
            QVector<QLineEdit *> v;
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->window() == &e && l->isVisible()) v << l;
            return v;
        };
        auto depot = [&e]() -> QPlainTextEdit * {
            for (QPlainTextEdit *p : e.findChildren<QPlainTextEdit *>()) if (p->isVisible() && p->property("role").toString() == "zone") return p;
            return nullptr;
        };
        VERIFIER(patienter([&] { return bouton("Importer") && depot() && lignes().size() == 2; }));
        if (bouton("Importer") && depot() && lignes().size() == 2) {
            qputenv("GRYM_FICHIERS_CHOISIS", "/rushes/un.mp4\n/rushes/deux plans.mov");
            bouton("Importer")->click();
            VERIFIER(patienter([&] { return lignes().size() == 2 && lignes()[0]->text() == "1"; }));
            VERIFIER(depot() && depot()->toPlainText().trimmed() == QDir::toNativeSeparators("/rushes/un.mp4") + "\n" + QDir::toNativeSeparators("/rushes/deux plans.mov"));
            VERIFIER(lignes().size() == 2 && lignes()[1]->text() == QDir::toNativeSeparators("/rushes/deux plans.mov"));   // la zone est partie avant le clic
            qputenv("GRYM_FICHIERS_CHOISIS", "");   // la fenêtre refermée sans rien choisir
            VERIFIER(patienter([&] { return bouton("Importer") != nullptr; }));
            if (bouton("Importer")) bouton("Importer")->click();
            patienter([] { return false; }, 500);
            VERIFIER(lignes().size() == 2 && lignes()[0]->text() == "1");
        }
        qunsetenv("GRYM_FICHIERS_CHOISIS");
        if (QPushButton *f = bouton("Fermer")) f->click();
        patienter([] { return false; }, 300);
    }

    // Un écran occupe toute la fenêtre : le fil et la zone des questions se cachent, Ctrl+J les montre (docs/atelier.md,
    // § 8) ; le contenu reste en haut, dans sa largeur de lecture, sans flotter au milieu
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.resize(1600, 900);
        e.show();
        e.demarrer();
        QPushButton *fermer = nullptr;
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !fermer) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == "Fermer" && b->isVisible() && b->isEnabled()) fermer = b;
        }
        VERIFIER(fermer != nullptr);
        QTextBrowser *fil = e.findChild<QTextBrowser *>();
        VERIFIER(fil && !fil->isVisible());
        auto ctrl_j = [&e] {
            for (QAction *a : e.actions()) if (a->shortcut() == QKeySequence("Ctrl+J")) a->trigger();
        };
        ctrl_j();
        QApplication::processEvents();
        VERIFIER(fil && fil->isVisible());
        ctrl_j();
        QApplication::processEvents();
        VERIFIER(fil && !fil->isVisible());
        if (fermer) {
            const QPoint haut = fermer->mapTo(&e, QPoint(0, 0));
            VERIFIER(haut.y() < 200);              // en haut, pas au milieu des 900 pixels
            VERIFIER(haut.x() + fermer->width() < 1600 - (1600 - 1120) / 2 + 2);   // dans la largeur de lecture, centrée
            fermer->click();
        }
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(fil && fil->isVisible());     // le programme fini : le fil revient, avec son dernier mot
    }

    // Une application fabriquée (10 novembre 2026) : avant son premier écran (le mot de passe de la base, les migrations),
    // ni le fil ni les boutons de l'atelier ; la première ligne affichée les montre, pour un programme sans écran
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Afficher « bonjour ».\n");
        }
        Execution e(prog);
        e.ajuster_au_premier_ecran();
        e.show();
        e.demarrer();
        QTextBrowser *fil = e.findChild<QTextBrowser *>();
        VERIFIER(fil && !fil->isVisible());
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && fil && !fil->toPlainText().contains("bonjour")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents();
        VERIFIER(fil && fil->toPlainText().contains("bonjour") && fil->isVisible());
    }

    // L'éditeur (24 octobre 2026) : le bloc du curseur, la déclaration de premier niveau avec ses remarques de tête
    {
        Editeur ed;
        ed.resize(900, 500);
        ed.charger(QString::fromUtf8("Remarque : une entité.\nUn membre, conservé, a :\n    un nom (texte),\n    un âge (nombre).\n\n"
                                     "Remarque : l'accueil.\nL'écran x montre :\n    un bouton « Fermer ».\n\n"
                                     "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n"), false);
        QTextCursor c(ed.document()->findBlockByNumber(3));   // « un âge » : le bloc de l'entité, remarque comprise
        ed.setTextCursor(c);
        VERIFIER(ed.bloc_du_curseur() == qMakePair(0, 3));
        ed.setTextCursor(QTextCursor(ed.document()->findBlockByNumber(5)));   // la remarque de l'écran : l'écran avec elle
        VERIFIER(ed.bloc_du_curseur() == qMakePair(5, 7));
        ed.setTextCursor(QTextCursor(ed.document()->findBlockByNumber(10)));   // le corps de l'événement
        VERIFIER(ed.bloc_du_curseur() == qMakePair(9, 10));
        ed.setTextCursor(QTextCursor(ed.document()->findBlockByNumber(4)));   // une ligne vide : rien
        VERIFIER(ed.bloc_du_curseur().first == -1);
        ed.setTextCursor(QTextCursor(ed.document()->findBlockByNumber(2)));
        // le plan : les déclarations à corps, avec leur ligne ; le filtre sans accents ; un clic y mène
        const auto p = ed.plan();
        VERIFIER(p.size() == 3 && p[0].first == QString::fromUtf8("Un membre, conservé, a") && p[0].second == 2
                 && p[1].second == 7 && p[2].second == 10);
        PlanDuCode plan(&ed);
        // par écran : « Écran x » réunit sa déclaration et son événement ; l'entité va « Hors des écrans »
        VERIFIER(ecran_de_ligne(QString::fromUtf8("L'écran du patient, « Patient », montre :")) == QString::fromUtf8("du patient"));
        VERIFIER(ecran_de_ligne(QString::fromUtf8("Quand on clique sur « OK » dans l'écran du patient :")) == QString::fromUtf8("du patient"));
        VERIFIER(ecran_de_ligne(QString::fromUtf8("Quand on ouvre l'écran d'accueil :")) == QString::fromUtf8("d'accueil"));
        VERIFIER(ecran_de_ligne(QString::fromUtf8("Pour facturer une séance :")).isEmpty());
        VERIFIER(plan.arbre()->topLevelItemCount() == 2 && plan.arbre()->topLevelItem(0)->text(0) == QString::fromUtf8("Écran x")
                 && plan.arbre()->topLevelItem(0)->childCount() == 2 && plan.arbre()->topLevelItem(1)->childCount() == 1);
        plan.filtre()->setText(QString::fromUtf8("MEMBRE"));
        VERIFIER(plan.arbre()->topLevelItemCount() == 1);
        plan.filtre()->clear();
        emit plan.arbre()->itemClicked(plan.arbre()->topLevelItem(0)->child(1), 0);
        VERIFIER(ed.textCursor().blockNumber() == 9);
        // cet écran seulement : l'entité disparaît, l'écran et son événement restent
        plan.arbre()->setCurrentItem(plan.arbre()->topLevelItem(0));
        plan.seul()->setChecked(true);
        VERIFIER(!ed.document()->findBlockByNumber(1).isVisible() && ed.document()->findBlockByNumber(6).isVisible()
                 && ed.document()->findBlockByNumber(9).isVisible() && !ed.document()->findBlockByNumber(11).isVisible());
        plan.seul()->setChecked(false);
        VERIFIER(ed.document()->findBlockByNumber(1).isVisible());
        plan.ordre()->setCurrentIndex(1);   // l'ordre du fichier
        VERIFIER(plan.arbre()->topLevelItemCount() == 3);
        if (qEnvironmentVariableIsSet("GRYM_CAPTURE")) {   // Praxis, par écran : une image pour la documentation
            QFile px(QString(GRYM_SOURCE) + "/projets/Praxis/Nicolas/Praxis.grym");
            if (px.open(QIODevice::ReadOnly)) {
                Editeur e2;
                e2.charger(QString::fromUtf8(px.readAll()), false);
                PlanDuCode p2(&e2);
                p2.resize(320, 640);
                for (int k = 0; k < p2.arbre()->topLevelItemCount(); k++)
                    if (p2.arbre()->topLevelItem(k)->text(0) == QString::fromUtf8("Écran du patient")) p2.arbre()->topLevelItem(k)->setExpanded(true);
                p2.show();
                QApplication::processEvents();
                p2.grab().save(qEnvironmentVariable("GRYM_CAPTURE") + "-plan-praxis.png");
            }
        }
        // le repli : l'entité se replie sur sa première ligne ; le curseur qui y entre la déplie
        const QTextBlock entete = ed.document()->findBlockByNumber(1);
        VERIFIER(ed.repliable(entete) && !ed.repliable(ed.document()->findBlockByNumber(2)));
        ed.basculer_repli(entete);
        VERIFIER(ed.replie(entete) && !ed.document()->findBlockByNumber(2).isVisible() && !ed.document()->findBlockByNumber(3).isVisible()
                 && ed.document()->findBlockByNumber(4).isVisible());
        ed.basculer_repli(ed.document()->findBlockByNumber(6));   // l'écran aussi, pour la capture
        ed.show();
        plan.resize(260, 500);
        QApplication::processEvents();
        if (qEnvironmentVariableIsSet("GRYM_CAPTURE")) {
            ed.grab().save(qEnvironmentVariable("GRYM_CAPTURE"));
            plan.grab().save(qEnvironmentVariable("GRYM_CAPTURE") + "-plan.png");
        }
        ed.setTextCursor(QTextCursor(ed.document()->findBlockByNumber(3)));
        VERIFIER(!ed.replie(entete) && ed.document()->findBlockByNumber(3).isVisible());
    }

    // L'écran principal plus grand (24 octobre 2026) : un écran qui le recouvre rend la fenêtre plus petite, l'accueil la reprend
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran a montre :\n    un nom (texte),\n    un téléphone (téléphone), facultatif,\n    une naissance (date), facultative,\n"
                    "    un prix (nombre), facultatif,\n    une note (texte), facultative, sur plusieurs lignes,\n"
                    "    un bouton « Ouvrir b »,\n    un bouton « Fermer ».\n"
                    "L'écran b montre :\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Ouvrir b » dans l'écran a :\n    Ouvrir l'écran b.\n"
                    "Quand on clique sur « Fermer » dans l'écran b :\n    Fermer l'écran.\n"
                    "Quand on clique sur « Fermer » dans l'écran a :\n    Fermer l'écran.\nOuvrir l'écran a.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto clic = [&](const char *texte) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 10000) {
                QApplication::processEvents(QEventLoop::AllEvents, 20);
                for (QPushButton *b : e.findChildren<QPushButton *>())
                    if (b->text() == QString::fromUtf8(texte) && b->isVisible() && b->isEnabled()) { b->click(); return true; }
            }
            return false;
        };
        auto attendre = [&](int ms) { QElapsedTimer z; z.start(); while (z.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20); };
        attendre(400);
        if (qEnvironmentVariableIsSet("GRYM_CAPTURE")) e.grab().save(qEnvironmentVariable("GRYM_CAPTURE") + "-formulaire.png");
        // une zone sans largeur écrite ne prend plus toute la colonne (24 octobre 2026)
        for (QLineEdit *l : e.findChildren<QLineEdit *>()) VERIFIER(l->maximumWidth() < 2000 || l->window() != &e);
        VERIFIER(clic("Ouvrir b"));
        attendre(300);
        const int sous = e.geometry().width();
        attendre(100);
        VERIFIER(clic("Fermer"));
        attendre(300);
        const int principal = e.geometry().width();
        VERIFIER(principal > sous);
        clic("Fermer");
        attendre(300);
    }

    // La dictée par segments (12 novembre 2026) : les coupes aux pauses, la durée minimale, la coupe forcée, la fin trop
    // courte recollée, l'aperçu du segment ouvert, le texte final, la promesse tenue par transcrire_son
    {
        auto voix = [](double secondes, float amplitude = 0.3f) {   // 440 Hz, à 16 kHz
            std::vector<float> v((size_t)(16000 * secondes));
            for (size_t i = 0; i < v.size(); i++) v[i] = amplitude * (float)std::sin(2 * 3.14159265 * 440 * (double)i / 16000.0);
            return v;
        };
        auto souffle = [](double secondes) {   // un bruit de fond faible (−60 dB), jamais nul
            std::vector<float> v((size_t)(16000 * secondes));
            unsigned graine = 12345;
            for (float &x : v) { graine = graine * 1103515245u + 12345u; x = ((float)((graine >> 16) & 0x7FFF) / 16384.0f - 1.0f) * 0.0017f; }
            return v;
        };
        auto donner = [](Dictee &d, const std::vector<float> &v) {   // par dixièmes de seconde, comme le micro
            for (size_t i = 0; i < v.size(); i += 1600)
                d.ajouter(std::vector<float>(v.begin() + (long)i, v.begin() + (long)std::min(v.size(), i + 1600)));
        };
        auto sans_trou = [](const Dictee &d) {   // les segments se suivent du premier échantillon au dernier
            size_t ou = 0;
            for (const auto &b : d.bornes()) { if (b.first != ou || b.second <= b.first) return false; ou = b.second; }
            return ou == d.echantillons();
        };
        {   // une pause après la voix : le segment se ferme au milieu de la pause
            Dictee d;
            donner(d, souffle(1));
            donner(d, voix(3));
            VERIFIER(d.bornes().empty());           // on parle encore
            donner(d, souffle(0.5));
            VERIFIER(d.bornes().empty());           // une demi-seconde : pas encore une pause
            donner(d, souffle(0.5));
            VERIFIER(d.bornes().size() == 1);
            const size_t coupe = d.bornes()[0].second;
            VERIFIER(d.bornes()[0].first == 0 && coupe > 16000 * 4.2 && coupe < 16000 * 4.5);   // 4 s de son, puis 0,35 s de pause
            donner(d, souffle(5));
            VERIFIER(d.bornes().size() == 1);       // du silence seul ne fait pas un segment
            donner(d, voix(3));
            donner(d, souffle(1));
            VERIFIER(d.bornes().size() == 2 && d.bornes()[1].first == coupe);
            int rang = -1, version = -1;
            std::vector<float> m;
            VERIFIER(d.en_retard() && d.segment_a_faire(&rang, &version, &m) && rang == 0 && m.size() == coupe);
            d.recevoir_segment(0, version, QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("Bonjour ") + QChar(DEBUT_DOUTE)
                                               + "Nicolas" + QChar(FIN_DOUTE) + ".");
            VERIFIER(d.segment_a_faire(&rang, &version, &m) && rang == 1);
            // l'aperçu : le segment ouvert seulement, une seconde et demie au moins
            size_t debut = 0, fin = 0;
            VERIFIER(!d.passe(&m, &debut, &fin));
            donner(d, voix(2));
            VERIFIER(d.passe(&m, &debut, &fin) && debut == d.bornes()[1].second && fin == d.echantillons() && m.size() == fin - debut);
            d.recevoir(QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("la suite"), debut);
            VERIFIER(d.texte() == QString::fromUtf8("Bonjour Nicolas. la suite"));   // sans marques de relecture, ici
            d.recevoir_segment(1, version, QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("La séance de ce matin."));
            VERIFIER(!d.en_retard() && !d.finie());
            d.finir();                              // deux secondes de voix : un dernier segment, à lui seul
            VERIFIER(d.bornes().size() == 3 && sans_trou(d) && !d.finie());
            VERIFIER(d.segment_a_faire(&rang, &version, &m) && rang == 2);
            d.recevoir_segment(2, version, QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("S'est bien passée."));
            VERIFIER(d.finie());
            QString t;
            VERIFIER(d.attendre(&t));
            VERIFIER(t == QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("Bonjour ") + QChar(DEBUT_DOUTE) + "Nicolas" + QChar(FIN_DOUTE)
                              + QString::fromUtf8(".\nLa séance de ce matin.\nS'est bien passée."));   // une marque en tête, les doutes gardés
            d.ajouter(voix(1));                     // après l'arrêt, plus rien n'entre
            VERIFIER(d.echantillons() == (size_t)(16000 * 16));
        }
        {   // un mot puis une pause, tout au début : pas de segment de moins de deux secondes
            Dictee d;
            donner(d, souffle(0.4));
            donner(d, voix(0.6));
            donner(d, souffle(1.2));
            VERIFIER(d.bornes().empty());
            donner(d, souffle(0.4));
            VERIFIER(d.bornes().size() == 1 && d.bornes()[0].second == 32000);   // à deux secondes juste, en pleine pause
        }
        {   // une minute sans respirer : coupée de force, vingt-cinq secondes au plus, au creux le plus calme
            Dictee d;
            donner(d, souffle(1));
            std::vector<float> flot = voix(60);
            for (size_t i = 16000 * 20; i < 16000 * 20 + 4800; i++) flot[i] *= 0.2f;   // un creux de 0,3 s vers la 21e seconde
            donner(d, flot);
            VERIFIER(d.bornes().size() == 2);
            for (const auto &b : d.bornes()) VERIFIER(b.second - b.first <= 16000 * 25 && b.second - b.first >= 16000 * 15);
            VERIFIER(d.bornes()[0].second > 16000 * 21 && d.bornes()[0].second < 16000 * 21.4);   // dans le creux
            d.finir();
            VERIFIER(sans_trou(d));
        }
        {   // un micro qui ne donne que des zéros : rien n'est écarté, la coupe forcée seule
            Dictee d;
            donner(d, std::vector<float>(16000 * 40, 0.f));
            d.finir();
            VERIFIER(d.bornes().size() == 2 && sans_trou(d));
        }
        {   // une fin trop courte rejoint le segment d'avant, qui est refait : son premier texte ne compte plus
            Dictee d;
            donner(d, souffle(1));
            donner(d, voix(3));
            donner(d, souffle(1));
            int rang = -1, version = -1, apres = -1;
            std::vector<float> m;
            VERIFIER(d.bornes().size() == 1 && d.segment_a_faire(&rang, &version, &m));
            donner(d, voix(0.5));
            d.finir();
            VERIFIER(d.bornes().size() == 1 && d.bornes()[0].second == d.echantillons() && sans_trou(d));
            d.recevoir_segment(0, version, QString::fromUtf8("l'ancien texte"));   // parti avant l'arrêt, arrivé après
            VERIFIER(!d.finie() && d.segment_a_faire(&rang, &apres, &m) && apres != version && m.size() == d.echantillons());
            d.recevoir_segment(0, apres, QString::fromUtf8("le texte entier"));
            VERIFIER(d.finie() && d.texte_final() == QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("le texte entier"));
        }
        {   // une voix sans contraste avec le fond (un souffle fort) : aucune pause reconnue, donc aucune coupe hasardeuse
            Dictee d;
            donner(d, voix(10, 0.05f));
            donner(d, voix(1, 0.02f));
            donner(d, voix(5, 0.05f));
            VERIFIER(d.bornes().empty());
        }
        {   // la promesse : transcrire_son rend le texte de la dictée sans refaire la passe ; une amorce, un abandon ou un
            // texte vide ramènent à la passe complète (ici le modèle d'essai, qui ne rend rien d'utile)
            auto wav16 = [&](double secondes, float amplitude) {
                const std::vector<float> v = voix(secondes, amplitude);
                QByteArray o;
                auto u32 = [&](quint32 x) { for (int k = 0; k < 4; k++) o.append(char((x >> (8 * k)) & 0xFF)); };
                auto u16 = [&](quint16 x) { o.append(char(x & 0xFF)); o.append(char(x >> 8)); };
                o.append("RIFF"); u32((quint32)(36 + v.size() * 2)); o.append("WAVEfmt "); u32(16); u16(1); u16(1);
                u32(16000); u32(32000); u16(2); u16(16); o.append("data"); u32((quint32)(v.size() * 2));
                for (float x : v) u16((quint16)(qint16)(x * 32767));
                return o;
            };
            const QString promis = QString(QChar(MARQUE_TRANSCRIT)) + QString::fromUtf8("Le texte promis.");
            const QByteArray octets = wav16(2, 0.3f);
            auto dictee = std::make_shared<Dictee>();
            donner(*dictee, voix(3));
            dictee->finir();
            promettre_transcription(octets, dictee);
            QString recu, erreur;
            std::thread attente([&] { recu = transcrire_son(octets, MODELE_ESSAI, &erreur); });   // attend le dernier segment
            QThread::msleep(100);
            int rang = -1, version = -1;
            std::vector<float> m;
            VERIFIER(dictee->segment_a_faire(&rang, &version, &m));
            dictee->recevoir_segment(rang, version, promis);
            attente.join();
            VERIFIER(erreur.isEmpty() && recu == promis);
            VERIFIER(transcrire_son(octets, MODELE_ESSAI, &erreur) == promis);   // une seconde demande (le champ de l'entité) : pareil
            VERIFIER(transcrire_son(octets, MODELE_ESSAI, &erreur, QString::fromUtf8("HB9XYZ")) != promis && erreur.isEmpty());   // la passe
            VERIFIER(transcrire_son(wav16(2, 0.2f), MODELE_ESSAI, &erreur) != promis);   // un autre son : rien de promis
            const QByteArray autres = wav16(2, 0.25f);
            auto perdue = std::make_shared<Dictee>();
            donner(*perdue, voix(3));
            promettre_transcription(autres, perdue);
            perdue->abandonner();
            QString t;
            VERIFIER(!perdue->attendre(&t));
            VERIFIER(transcrire_son(autres, MODELE_ESSAI, &erreur) != promis && erreur.isEmpty());   // n'attend pas : la passe complète
            const QByteArray vides = wav16(2, 0.15f);
            auto muette = std::make_shared<Dictee>();
            donner(*muette, voix(3));
            muette->finir();
            VERIFIER(muette->segment_a_faire(&rang, &version, &m));
            muette->recevoir_segment(rang, version, QString());
            promettre_transcription(vides, muette);
            VERIFIER(muette->attendre(&t) && t.isEmpty());
            VERIFIER(transcrire_son(vides, MODELE_ESSAI, &erreur) != promis && erreur.isEmpty());
            for (int k = 0; k < 8; k++) promettre_transcription(wav16(1, 0.01f * (float)(k + 1)), muette);   // huit promesses de plus
            VERIFIER(transcrire_son(octets, MODELE_ESSAI, &erreur) != promis);   // la plus ancienne est oubliée
            liberer_transcription();
        }
        {   // le fil des segments, avec le modèle d'essai : il transcrit chaque segment et finit avec la dictée
            auto dictee = std::make_shared<Dictee>();
            std::thread fil([dictee] { dictee->travailler(MODELE_ESSAI); });
            donner(*dictee, souffle(1));
            donner(*dictee, voix(3));
            donner(*dictee, souffle(1));
            donner(*dictee, voix(3));
            dictee->finir();
            QString t;
            VERIFIER(dictee->attendre(&t));
            fil.join();
            VERIFIER(dictee->finie() && dictee->bornes().size() == 2 && dictee->echantillons() == (size_t)(16000 * 8));
            auto echec = std::make_shared<Dictee>();   // un modèle qui ne se charge pas : la dictée échoue, qui attend repart
            std::thread fil2([echec] { echec->travailler("/nulle/part/modele.bin"); });
            donner(*echec, voix(3));
            echec->finir();
            VERIFIER(!echec->attendre(&t));
            fil2.join();
            liberer_transcription();
        }
        std::vector<float> stereo{0.5f, -0.5f, 1.f, 1.f};   // stéréo : une moyenne
        std::vector<float> r;
        pcm_en_16k(stereo, 16000, 2, &r);
        VERIFIER(r.size() == 2 && r[0] == 0.f && r[1] == 1.f);
        EnregistreurSon e;   // sans micro ni modèle : nourri à la main, il ne plante pas
        e.nourrir_direct(std::vector<float>(16000 * 2, 0.f));
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 3000) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(e.dictee() && e.dictee()->echantillons() == 32000);
    }

    // L'écoute (2.69) : le découpage en passages, le WAV, et le bandeau nourri à la main
    {
        auto ton = [](size_t n, float amplitude) {   // 440 Hz, à 16 kHz
            std::vector<float> v(n);
            for (size_t i = 0; i < n; i++) v[i] = amplitude * (float)std::sin(2 * 3.14159265 * 440 * (double)i / 16000.0);
            return v;
        };
        Decoupeur d;
        d.silence_ms = 1000;
        d.seuil = 0.02f;
        std::vector<std::vector<float>> finis;
        const std::vector<float> silence(16000, 0.f), parole = ton(16000, 0.3f), craquement = ton(1600, 0.3f);
        d.nourrir(silence.data(), silence.size(), &finis);
        VERIFIER(finis.empty() && !d.en_passage);
        d.nourrir(parole.data(), parole.size(), &finis);   // une seconde de parole : un passage commence
        VERIFIER(d.en_passage && finis.empty());
        d.nourrir(silence.data(), silence.size(), &finis);   // une seconde de silence : il finit
        VERIFIER(finis.size() == 1 && !d.en_passage);
        // 300 ms avant, la parole, 300 ms après (à une fenêtre de 20 ms près)
        VERIFIER(!finis.empty() && finis[0].size() >= 16000 + 4800 + 4800 - 320 && finis[0].size() <= 16000 + 4800 + 4800 + 320);
        finis.clear();
        d.nourrir(craquement.data(), craquement.size(), &finis);   // 100 ms : un craquement, oublié
        d.nourrir(silence.data(), silence.size(), &finis);
        VERIFIER(finis.empty());
        d.nourrir(parole.data(), parole.size(), &finis);   // l'arrêt rend le passage en cours
        d.finir(&finis);
        VERIFIER(finis.size() == 1);
        const QByteArray w = wav_16k(std::vector<float>(160, 0.5f));
        VERIFIER(w.size() == 44 + 320 && w.startsWith("RIFF") && w.mid(8, 4) == "WAVE" && octets_de_son(w));
        std::vector<float> relu;
        VERIFIER(wav_en_16k(w, &relu) && relu.size() == 160 && std::fabs(relu[0] - 0.5f) < 0.001f);
        Ecoute e(QString::fromUtf8("Essai Écoutille"), 1000, nullptr, false);   // sans entrée son ici : nourri à la main
        e.veille()->setChecked(true);   // hors veille, le bandeau ignore le son
        int captes = 0;
        QString nom;
        e.capte = [&](const QByteArray &wav, const QString &n) { captes += octets_de_son(wav) ? 1 : 0; nom = n; };
        e.nourrir(silence);
        e.nourrir(parole);
        e.nourrir(silence);
        VERIFIER(captes == 1 && nom.startsWith(QString::fromUtf8("Essai Écoutille-")) && nom.endsWith(".wav"));
    }

    // La dernière minute (5 novembre 2026) : 70 secondes reçues, la minute gardée en est la fin, dans l'ordre ; « Garder »
    // en fait un passage nommé « …-minute.wav » ; un bandeau neuf n'a rien à garder. Un fichier WAV comme entrée : lu par
    // pas de 20 ms, sa parole devient un passage, et le passage en cours se ferme à la fin du fichier.
    {
        Ecoute e(QString::fromUtf8("Essai minute"), 1000, nullptr, false);
        e.veille()->setChecked(true);
        int captes = 0;
        QString nom;
        QByteArray garde;
        e.capte = [&](const QByteArray &wav, const QString &n) { captes++; nom = n; garde = wav; };
        e.garder_minute();
        VERIFIER(captes == 0);   // rien reçu
        e.squelch()->setValue(50);   // seulement les sons forts : rien ne devient passage pendant le remplissage
        for (int s = 0; s < 70; s++) e.nourrir(std::vector<float>(16000, 0.001f * (float)(s + 1)));
        const std::vector<float> m = e.derniere_minute();
        VERIFIER(m.size() == Ecoute::MINUTE);
        VERIFIER(std::fabs(m.front() - 0.011f) < 1e-6f && std::fabs(m.back() - 0.070f) < 1e-6f);   // les secondes 11 à 70
        e.garder_minute();
        std::vector<float> relu;
        VERIFIER(captes == 1 && nom.endsWith("-minute.wav") && wav_en_16k(garde, &relu) && relu.size() == Ecoute::MINUTE);
        QSettings().remove(QString::fromUtf8("écoute/Essai minute"));

        Ecoute f(QString::fromUtf8("Essai fichier"), 500, nullptr, false);
        f.veille()->setChecked(true);
        int passages = 0;
        f.capte = [&](const QByteArray &wav, const QString &) { passages += octets_de_son(wav) ? 1 : 0; };
        std::vector<float> son(16000, 0.0f);
        son.insert(son.end(), 16000, 0.3f);   // une seconde de son fort, sans silence après : la fin du fichier ferme le passage
        const QString chemin = QDir::temp().filePath("essai-ecoutille-fichier.wav");
        {
            QFile w(chemin);
            VERIFIER(w.open(QIODevice::WriteOnly) && w.write(wav_16k(son)) > 0);
        }
        QString pourquoi;
        VERIFIER(f.ouvrir_fichier(chemin, &pourquoi) && f.en_fichier());
        int pas = 0;
        while (f.avancer_fichier()) pas++;
        VERIFIER(pas == 99 && !f.en_fichier() && passages == 1);   // 100 pas de 20 ms, le dernier rend faux
        QFile::remove(chemin);
        VERIFIER(!f.ouvrir_fichier(chemin, &pourquoi) && pourquoi.contains("WAV"));
        QSettings().remove(QString::fromUtf8("écoute/Essai fichier"));
    }

    // L'affinage du son (2 novembre 2026) : le squelch de −50 à +50, 0 au milieu, un cran pour ½ dB (de −60 à −10 dB) ;
    // le gain en dB ; le filtre radio laisse passer 1 kHz et ôte 50 Hz et 6 kHz ; un réglage en dB d'avant garde son sens.
    {
        VERIFIER(squelch_en_db(0) == -35.0 && squelch_en_db(-50) == -60.0 && squelch_en_db(50) == -10.0);
        VERIFIER(position_du_squelch(-20.0) == 30 && position_du_squelch(-34.0) == 2 && position_du_squelch(-90.0) == -50);
        auto sinus = [](double f, size_t n) {
            std::vector<float> v(n);
            for (size_t i = 0; i < n; i++) v[i] = 0.5f * (float)std::sin(2 * 3.14159265358979 * f * (double)i / 16000.0);
            return v;
        };
        auto efficace = [](const std::vector<float> &v) {   // la seconde moitié : le filtre a fini de s'installer
            double s2 = 0;
            for (size_t i = v.size() / 2; i < v.size(); i++) s2 += (double)v[i] * v[i];
            return std::sqrt(s2 / (double)(v.size() - v.size() / 2));
        };
        const double ref = efficace(sinus(1000, 16000));
        Affinage a;
        a.filtre = true;
        std::vector<float> v = sinus(1000, 16000);
        a.appliquer(&v);
        VERIFIER(efficace(v) > 0.8 * ref);   // la voix passe
        a.vider();
        v = sinus(50, 16000);
        a.appliquer(&v);
        VERIFIER(efficace(v) < 0.13 * ref);   // le secteur, atténué (2e ordre à 150 Hz : environ 19 dB à 50 Hz)
        a.vider();
        v = sinus(190, 16000);
        a.appliquer(&v);
        VERIFIER(efficace(v) > 0.75 * ref);   // la fondamentale d'une voix d'homme passe (environ −1 dB)
        a.vider();
        v = sinus(6000, 16000);
        a.appliquer(&v);
        VERIFIER(efficace(v) < 0.3 * ref);   // le souffle aigu, atténué
        Affinage g;
        g.gain_db = 6;
        v = sinus(1000, 1600);
        g.appliquer(&v);
        VERIFIER(std::fabs(efficace(v) / ref - 1.995) < 0.05);   // +6 dB : presque deux fois plus fort
        g.gain_db = 30;
        v = sinus(1000, 1600);
        g.appliquer(&v);
        float m = 0;
        for (float x : v) m = std::max(m, std::fabs(x));
        VERIFIER(m <= 1.0f);   // borné : la saturation se voit au bandeau, sans débordement
        Ecoute e(QString::fromUtf8("Essai réglages"), 1000, nullptr, false);
        VERIFIER(e.squelch()->minimum() == -50 && e.squelch()->maximum() == 50);
        VERIFIER(e.gain()->minimum() == -30 && e.gain()->maximum() == 30);
        e.squelch()->setValue(-10);
        VERIFIER(QSettings().value(QString::fromUtf8("écoute/Essai réglages/seuil")).toDouble() == -40.0);
        e.gain()->setValue(12);
        e.filtre()->setChecked(true);
        Ecoute relu(QString::fromUtf8("Essai réglages"), 1000, nullptr, false);   // retenus d'un lancement à l'autre
        VERIFIER(relu.squelch()->value() == -10 && relu.gain()->value() == 12 && relu.filtre()->isChecked());
        QSettings().remove(QString::fromUtf8("écoute/Essai réglages"));
    }

    // « Calibrer » (2 novembre 2026) : un bruit de fond à −40 dB environ, et le squelch se place 6 dB au-dessus, vers −34 dB
    // (position +2) ; pendant le calibrage, rien ne devient un passage ; sans son reçu, un message, le squelch inchangé.
    {
        Ecoute e(QString::fromUtf8("Essai calibrage"), 1000, nullptr, false);
        e.veille()->setChecked(true);
        int captes = 0;
        e.capte = [&](const QByteArray &, const QString &) { captes++; };
        e.squelch()->setValue(-40);
        VERIFIER(!e.finir_calibrage() && e.squelch()->value() == -40);   // rien entendu
        e.calibrer(60000);
        VERIFIER(e.en_calibrage());
        std::vector<float> bruit(16000);
        for (size_t i = 0; i < bruit.size(); i++) bruit[i] = 0.01f * ((i * 7919) % 2 ? 1.0f : -1.0f);   // RMS 0,01 : −40 dB
        e.nourrir(bruit);
        std::vector<float> fort(1600, 0.5f);   // 100 ms, 5 fenêtres sur 105
        e.nourrir(fort);   // un claquement pendant le calibrage : le 90e centile l'écarte, et rien n'est capté
        e.nourrir(bruit);
        VERIFIER(e.finir_calibrage() && !e.en_calibrage());
        VERIFIER(std::abs(e.squelch()->value() - 2) <= 1);
        VERIFIER(captes == 0);
        QSettings().remove(QString::fromUtf8("écoute/Essai calibrage"));
    }

    // « Calibrer » (2 novembre 2026) : 5 secondes de bruit, le squelch posé 6 dB au-dessus ; pendant ce temps, aucun passage
    {
        Ecoute e(QString::fromUtf8("Essai calibrage"), 1000, nullptr, false);
        e.veille()->setChecked(true);
        int captes = 0;
        e.capte = [&](const QByteArray &, const QString &) { captes++; };
        e.calibrer(60000);
        VERIFIER(e.en_calibrage());
        VERIFIER(!e.finir_calibrage());   // rien reçu : refusé, le squelch ne bouge pas
        const int avant = e.squelch()->value();
        VERIFIER(avant == e.squelch()->value());
        std::vector<float> bruit(16000);
        for (size_t i = 0; i < bruit.size(); i++) bruit[i] = 0.01f * (float)std::sin(2 * 3.14159265358979 * 1000.0 * (double)i / 16000.0);
        e.calibrer(60000);
        e.nourrir(bruit);
        e.nourrir(bruit);
        VERIFIER(captes == 0);
        VERIFIER(e.finir_calibrage() && !e.en_calibrage());
        // un sinus d'amplitude 0,01 : niveau efficace 0,00707, −43 dB ; +6 dB : −37 dB, soit la position −4
        VERIFIER(e.squelch()->value() == -4);
        QSettings().remove(QString::fromUtf8("écoute/Essai calibrage"));
    }

    // L'écoute dans la fenêtre d'exécution (2.69) : un passage capté arrive dans la liste. Le 1er novembre 2026, chaque
    // passage était jeté, rattaché au dessin de l'écran au lieu de la zone de défilement qui l'enveloppe.
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("veille.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un passage, conservé, a :\n    un poste (texte),\n    un enregistrement (son).\n"
                    "L'écran de veille montre :\n    une écoute « Essai veille »,\n    une écoute « Muette »,\n"
                    "    la liste des passages conservés, avec le poste,\n    un bouton « Fermer ».\n"
                    "Quand une écoute capte un son dans l'écran de veille :\n"
                    "    Le p vaut un nouveau passage.\n    Le poste du p devient l'écoute.\n"
                    "    L'enregistrement du p devient le son capté.\n    Conserver le p.\n"
                    "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran de veille.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bandeau = [&](const QString &nom) -> Ecoute * {
            for (Ecoute *x : e.findChildren<Ecoute *>())
                for (QLabel *l : x->findChildren<QLabel *>()) if (l->text().contains(nom)) return x;
            return nullptr;
        };
        VERIFIER(attendre([&] { return bandeau("Essai veille") && bandeau("Muette"); }));
        Ecoute *a = bandeau("Essai veille"), *b = bandeau("Muette");
        if (a && b) {
            a->veille()->setChecked(true);
            b->veille()->setChecked(false);   // hors veille : rien ne part
            std::vector<float> silence(16000, 0.f), parole(16000);
            for (size_t i = 0; i < parole.size(); i++) parole[i] = 0.3f * (float)std::sin(2 * 3.14159265 * 440 * (double)i / 16000.0);
            for (Ecoute *x : {a, b}) { x->nourrir(silence); x->nourrir(parole); x->nourrir(silence); x->nourrir(silence); }
            auto ligne = [&]() -> QString {
                for (QTableWidget *t : e.findChildren<QTableWidget *>())
                    if (t->isVisible() && t->rowCount() >= 1 && t->item(0, 0)) return t->item(0, 0)->text() + "/" + QString::number(t->rowCount());
                return QString();
            };
            VERIFIER(attendre([&] { return !ligne().isEmpty(); }));
            QElapsedTimer z;   // la muette aurait eu le temps d'arriver
            z.start();
            while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(ligne() == QString::fromUtf8("Essai veille/1"));
        }
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Les écoutes des postes conservés (2.70) : un bandeau par poste en veille ; en ajouter un le fait apparaître sans
    // toucher aux autres ; un passage capté se relie à son poste
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("postes.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un poste, conservé, a :\n    un nom (texte), unique,\n    une veille (vrai ou faux).\n"
                    "Un passage, conservé, a :\n    un poste (poste),\n    un enregistrement (son).\n"
                    "Le a vaut un nouveau poste :\n    Le nom vaut « Alpha ».\n    La veille vaut vrai.\nConserver a.\n"
                    "Le b vaut un nouveau poste :\n    Le nom vaut « Bravo ».\n    La veille vaut faux.\nConserver b.\n"
                    "L'écran de veille montre :\n    les écoutes des postes conservés dont la veille est vraie, par nom,\n"
                    "    la liste des passages conservés, avec le nom du poste,\n"
                    "    un bouton « Bravo aussi »,\n    un bouton « Renommer »,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Renommer » dans l'écran de veille :\n"
                    "    Pour chaque poste conservé dont le nom est « Alpha » :\n        Le nom du poste devient « Alfa ».\n"
                    "Quand un poste capte un son dans l'écran de veille :\n"
                    "    Le p vaut un nouveau passage.\n    Le poste du p devient le poste.\n"
                    "    L'enregistrement du p devient le son capté.\n    Conserver le p.\n"
                    "Quand on clique sur « Bravo aussi » dans l'écran de veille :\n"
                    "    Pour chaque poste conservé dont le nom est « Bravo » :\n        La veille du poste devient vrai.\n"
                    "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
                    "Ouvrir l'écran de veille.\n");
        }
        QSettings().remove(QString::fromUtf8("écoute/Alfa"));
        QSettings().setValue(QString::fromUtf8("écoute/Alpha/seuil"), -20);   // le branchement d'Alpha, sur cet ordinateur
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bandeaux = [&]() {
            QStringList n;
            for (Ecoute *x : e.findChildren<Ecoute *>()) if (x->isVisible()) n << x->nom_ecoute();
            n.sort();
            return n.join(",");
        };
        auto bandeau = [&](const QString &nom) -> Ecoute * {
            for (Ecoute *x : e.findChildren<Ecoute *>()) if (x->nom_ecoute() == nom && x->isVisible()) return x;
            return nullptr;
        };
        VERIFIER(attendre([&] { return bandeaux() == "Alpha"; }));
        Ecoute *alpha = bandeau("Alpha");
        VERIFIER(alpha && alpha->veille()->isChecked() && !alpha->veille()->isVisible());   // la veille vient du programme
        VERIFIER(attendre([&] {   // l'écran attend de nouveau : le bouton est actif
            for (QPushButton *x : e.findChildren<QPushButton *>()) if (x->text() == "Bravo aussi" && x->isVisible() && x->isEnabled()) return true;
            return false;
        }));
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Bravo aussi" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        VERIFIER(attendre([&] { return bandeaux() == "Alpha,Bravo"; }));
        VERIFIER(bandeau("Alpha") == alpha);   // Alpha n'a pas été recréé : son passage en cours n'est pas coupé
        if (Ecoute *b = bandeau("Bravo")) {
            std::vector<float> silence(16000, 0.f), parole(16000);
            for (size_t i = 0; i < parole.size(); i++) parole[i] = 0.3f * (float)std::sin(2 * 3.14159265 * 440 * (double)i / 16000.0);
            b->nourrir(silence); b->nourrir(parole); b->nourrir(silence); b->nourrir(silence);
            auto ligne = [&]() -> QString {
                for (QTableWidget *t : e.findChildren<QTableWidget *>())
                    if (t->isVisible() && t->rowCount() >= 1 && t->item(0, 0)) return t->item(0, 0)->text();
                return QString();
            };
            VERIFIER(attendre([&] { return ligne() == "Bravo"; }));   // relié au bon poste
        } else VERIFIER(false);
        // renommé (1er novembre 2026) : le bandeau suit, et son branchement avec lui
        VERIFIER(attendre([&] {   // l'écran attend de nouveau : le bouton est actif
            for (QPushButton *x : e.findChildren<QPushButton *>()) if (x->text() == "Renommer" && x->isVisible() && x->isEnabled()) return true;
            return false;
        }));
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Renommer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        VERIFIER(attendre([&] { return bandeaux() == "Alfa,Bravo"; }));
        VERIFIER(QSettings().value(QString::fromUtf8("écoute/Alfa/seuil")).toInt() == -20);
        VERIFIER(!QSettings().contains(QString::fromUtf8("écoute/Alpha/seuil")));
        QSettings().remove(QString::fromUtf8("écoute/Alfa"));
        for (QPushButton *x : e.findChildren<QPushButton *>())
            if (x->text() == "Fermer" && x->isVisible() && x->isEnabled()) { x->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Écoutille (1er novembre 2026) : ajouter un poste depuis l'application ; le signal le dit ; « Fermer » sur la veille
    // demande avant d'arrêter
    {
        QTemporaryDir dossier;
        QFile::copy(QString(GRYM_SOURCE) + QString::fromUtf8("/projets/Écoutille/Écoutille.grym"),
                    dossier.filePath(QString::fromUtf8("Écoutille.grym")));
        Execution e(dossier.filePath(QString::fromUtf8("Écoutille.grym")));
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 30000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto signal = [&e]() -> QString {
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->property("message").toString() == "signal" && l->isVisible()) return l->text();
            return QString();
        };
        VERIFIER(attendre([&] { return bouton("Postes") != nullptr; }));
        if (QPushButton *b = bouton("Postes")) b->click();
        VERIFIER(attendre([&] { return bouton("Modèles") != nullptr; }));
        QLineEdit *nom = nullptr;   // la zone « Nom » : la seule zone de texte qui n'est pas celle d'un menu à recherche
        for (QLineEdit *l : e.findChildren<QLineEdit *>())
            if (l->isVisible() && l->window() == &e && !qobject_cast<QComboBox *>(l->parentWidget())) nom = l;
        VERIFIER(nom != nullptr);
        if (nom) {
            nom->setFocus();
            nom->setText("Stryker");
            nom->setModified(true);   // comme une frappe : la zone part quand on la quitte
            emit nom->editingFinished();
        }
        VERIFIER(attendre([&] { return bouton("Ajouter") != nullptr; }));
        if (QPushButton *b = bouton("Ajouter")) b->click();
        VERIFIER(attendre([&] { return signal() == QString::fromUtf8("Poste Stryker ajouté, en veille."); }));
        bool ligne = false;
        for (QTableWidget *t : e.findChildren<QTableWidget *>())
            if (t->isVisible() && !t->findItems("Stryker", Qt::MatchExactly).isEmpty()) ligne = true;
        VERIFIER(ligne);   // dans la liste des postes
        if (QPushButton *b = bouton("Fermer")) b->click();
        VERIFIER(attendre([&] { return bouton("Réglages") != nullptr; }));
        // le morse (2.78) : le Stryker reçoit du morse ; l'écoute découpe le passage, Écoutille le lit, la carte le montre
        Ecoute *stryker = nullptr;
        VERIFIER(attendre([&] {
            for (Ecoute *x : e.findChildren<Ecoute *>()) if (x->nom_ecoute() == "Stryker") stryker = x;
            return stryker != nullptr;
        }));
        if (stryker) {
            size_t n = 0;
            unsigned char *w = morse_fabriquer("CQ DE HB9ABC", 20, 700, 0.05, &n);
            std::vector<float> morse((n - 44) / 2), silence(16000 * 4, 0.f);
            for (size_t i = 0; i < morse.size(); i++) morse[i] = (float)(int16_t)(w[44 + 2 * i] | w[45 + 2 * i] << 8) / 32768.f;
            free(w);
            stryker->nourrir(morse);
            stryker->nourrir(silence);
        }
        auto carte_morse = [&]() {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->isVisible() && l->text().contains("CQ DE HB9ABC")) return true;
            return false;
        };
        VERIFIER(attendre(carte_morse));
        bool rouge = false;   // « , destructif » (2.72) : le bouton de la page des postes, revu ici sur la veille : aucun
        for (QPushButton *b : e.findChildren<QPushButton *>())
            if (b->isVisible() && b->property("role").toString() == "danger") rouge = true;
        VERIFIER(!rouge);
        VERIFIER(attendre([&] { return bouton("Fermer") != nullptr; }));   // le passage rangé, l'écran attend de nouveau
        if (QPushButton *b = bouton("Fermer")) b->click();
        auto dialogue = [&e]() -> QDialog * {
            for (QDialog *d : e.findChildren<QDialog *>("confirmation")) if (d->isVisible()) return d;
            return nullptr;
        };
        VERIFIER(attendre([&] { return dialogue() != nullptr; }));
        if (QDialog *d = dialogue()) {
            QLabel *q = d->findChild<QLabel *>();
            VERIFIER(q && q->text().startsWith(QString::fromUtf8("Arrêter la veille ?")));
            for (QPushButton *b : d->findChildren<QPushButton *>()) if (b->text() == "Annuler") { b->click(); break; }
        }
        VERIFIER(attendre([&] { return bouton("Réglages") != nullptr && dialogue() == nullptr; }));   // toujours en veille
    }

    // Un menu lié (3 novembre 2026) : choisi tout de suite, avant que la machine attende, son changement est gardé et part ;
    // la liste se filtre (il se perdait en silence)
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        QFile f(prog);
        f.open(QIODevice::WriteOnly);
        f.write("Un poste, conservé, a :\n    un nom (texte), unique,\n    un affichage (vrai ou faux), vrai au départ.\n"
                "Un passage, conservé, a :\n    un poste (poste),\n    un texte (texte).\n"
                "Si le nombre de postes conservés = 0 :\n"
                "    Le a vaut un nouveau poste :\n        Le nom vaut « Alpha ».\n        L'affichage vaut vrai.\n    Conserver a.\n"
                "    Le b vaut un nouveau poste :\n        Le nom vaut « Bravo ».\n        L'affichage vaut vrai.\n    Conserver b.\n"
                "    Le p vaut un nouveau passage :\n        Le poste vaut a.\n        Le texte vaut « de-alpha ».\n    Conserver p.\n"
                "    Le q vaut un nouveau passage :\n        Le poste vaut b.\n        Le texte vaut « de-bravo ».\n    Conserver q.\n"
                "L'écran de veille montre :\n    un seul poste (poste), facultatif,\n    une note (texte), facultative,\n"
                "    la liste des passages conservés dont l'affichage du poste est vrai, avec le texte et le nom du poste,\n    un bouton « Fermer ».\n"
                "Quand on change le seul poste dans l'écran de veille :\n    La note de l'écran devient « vu ».\n    Pour chaque poste conservé :\n"
                "        L'affichage du poste devient vrai.\n"
                "        Si le seul poste de l'écran est présent et le poste ≠ le seul poste de l'écran, l'affichage du poste devient faux.\n"
                "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
                "Ouvrir l'écran de veille.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto ligne = [&](const char *t) {
            for (QTableWidget *w : e.findChildren<QTableWidget *>())
                if (w->isVisible() && !w->findItems(QString::fromUtf8(t), Qt::MatchExactly).isEmpty()) return true;
            return false;
        };
        VERIFIER(attendre([&] { return ligne("de-alpha") && ligne("de-bravo"); }));
        QComboBox *seul = nullptr;
        for (QComboBox *m : e.findChildren<QComboBox *>()) if (m->findText("Alpha") >= 0) seul = m;
        VERIFIER(seul != nullptr);
        if (seul) { seul->setCurrentIndex(seul->findText("Alpha")); emit seul->activated(seul->currentIndex()); }
        bool vu = attendre([&] { for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->text() == "vu") return true; return false; });
        VERIFIER(vu);
        VERIFIER(attendre([&] { return ligne("de-alpha") && !ligne("de-bravo"); }));
    }

    // Écoutille, « Seul poste » (3 novembre 2026) : deux postes captent du morse ; choisir un poste dans le menu ne garde
    // que ses cartes ; le vider les rend toutes
    {
        QTemporaryDir dossier;
        QFile::copy(QString(GRYM_SOURCE) + QString::fromUtf8("/projets/Écoutille/Écoutille.grym"),
                    dossier.filePath(QString::fromUtf8("Écoutille.grym")));
        Execution e(dossier.filePath(QString::fromUtf8("Écoutille.grym")));
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 30000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&e](const char *l) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->text() == QString::fromUtf8(l) && b->isVisible() && b->isEnabled() && b->window() == &e) return b;
            return nullptr;
        };
        auto ajouter = [&](const char *n) {
            if (QPushButton *b = bouton("Postes")) b->click();
            attendre([&] { return bouton("Modèles") != nullptr; });
            QLineEdit *nom = nullptr;
            for (QLineEdit *l : e.findChildren<QLineEdit *>())
                if (l->isVisible() && l->window() == &e && !qobject_cast<QComboBox *>(l->parentWidget())) nom = l;
            if (nom) {
                nom->setFocus();
                nom->setText(QString::fromUtf8(n));
                nom->setModified(true);
                emit nom->editingFinished();
            }
            attendre([&] { return bouton("Ajouter") != nullptr; });
            if (QPushButton *b = bouton("Ajouter")) b->click();
            attendre([&] { QApplication::processEvents(); return true; });
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
            if (QPushButton *b = bouton("Fermer")) b->click();
            attendre([&] { return bouton("Réglages") != nullptr; });
        };
        VERIFIER(attendre([&] { return bouton("Postes") != nullptr; }));
        ajouter("Alpha");
        ajouter("Bravo");
        auto nourrir = [&](const char *poste, const char *texte) {
            Ecoute *x = nullptr;
            attendre([&] {
                for (Ecoute *y : e.findChildren<Ecoute *>()) if (y->nom_ecoute() == QString::fromUtf8(poste)) x = y;
                return x != nullptr;
            });
            if (!x) return;
            size_t n = 0;
            unsigned char *w = morse_fabriquer(texte, 20, 700, 0.05, &n);
            std::vector<float> morse((n - 44) / 2), silence(16000 * 4, 0.f);
            for (size_t i = 0; i < morse.size(); i++) morse[i] = (float)(int16_t)(w[44 + 2 * i] | w[45 + 2 * i] << 8) / 32768.f;
            free(w);
            x->nourrir(morse);
            x->nourrir(silence);
        };
        auto carte = [&](const char *t) {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->isVisible() && l->text().contains(QString::fromUtf8(t))) return true;
            return false;
        };
        nourrir("Alpha", "CQ DE HB9AA");
        VERIFIER(attendre([&] { return carte("CQ DE HB9AA"); }));
        nourrir("Bravo", "CQ DE HB9BB");
        VERIFIER(attendre([&] { return carte("CQ DE HB9BB"); }));
        QComboBox *seul = nullptr;   // le menu « Seul poste » : celui qui propose Alpha et Bravo
        for (QComboBox *m : e.findChildren<QComboBox *>())
            if (m->isVisible() && m->findText("Alpha") >= 0 && m->findText("Bravo") >= 0) seul = m;
        VERIFIER(seul != nullptr);
        if (seul) {
            seul->setCurrentIndex(seul->findText("Alpha"));
            emit seul->activated(seul->currentIndex());
        }
        VERIFIER(attendre([&] { return carte("CQ DE HB9AA") && !carte("CQ DE HB9BB"); }));
        if (seul) {
            seul->setCurrentIndex(0);
            emit seul->activated(0);
        }
        VERIFIER(attendre([&] { return carte("CQ DE HB9AA") && carte("CQ DE HB9BB"); }));
    }

    // Le son (24 octobre 2026) : l'extension du fichier que lit le décodeur, d'après les octets ; le choix du micro
    {
        VERIFIER(extension_de_son(QByteArray("\0\0\0\x20" "ftypM4A ", 12)) == "m4a");
        VERIFIER(extension_de_son(QByteArray("RIFF\x24\0\0\0WAVEfmt ", 16)) == "wav");
        VERIFIER(extension_de_son(QByteArray("OggS\0\x02", 6)) == "ogg");
        VERIFIER(extension_de_son(QByteArray("fLaC\0\0", 6)) == "flac");
        VERIFIER(extension_de_son(QByteArray("ID3\x04", 4)) == "mp3");
        VERIFIER(extension_de_son(QByteArray("xyz", 3)) == "son");
        EnregistreurSon e;
        VERIFIER(e.micros() && e.micros()->count() >= 1 && e.micros()->itemText(0) == QString::fromUtf8("Micro du système"));
        // le bouton « Micro ▾ » (27 octobre 2026) : un menu des mêmes micros, le choisi coché ; la liste reste cachée
        VERIFIER(e.choix_du_micro() && e.choix_du_micro()->menu()
                 && e.choix_du_micro()->menu()->actions().size() == e.micros()->count());
        VERIFIER(e.choix_du_micro()->menu()->actions().value(0) && e.choix_du_micro()->menu()->actions().value(0)->isChecked());
        VERIFIER(!e.micros()->isVisibleTo(&e));
    }

    // La signature (2.16) : un bandeau en tête de l'écran, l'image et un filet ; plus de logo près du titre
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(QString("Les écrans ont le logo « %1 » et la signature « %2 ».\nL'écran x montre :\n    un bouton « Fermer ».\n"
                            "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n")
                        .arg(QString(GRYM_SOURCE) + "/exemples/pixel.png", QString(GRYM_SOURCE) + "/vendor/lucide/check.svg").toUtf8());
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        QWidget *bandeau = nullptr;
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !bandeau) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            bandeau = e.findChild<QWidget *>("bandeau");
        }
        VERIFIER(bandeau != nullptr);
        bool image = false;
        int haut = 0;
        if (bandeau)
            for (QLabel *l : bandeau->findChildren<QLabel *>())
                if (!l->pixmap().isNull()) { image = true; haut = qRound(l->pixmap().deviceIndependentSize().height()); }
        VERIFIER(image);
        VERIFIER(haut == 125);   // une signature carrée monte à 125 pixels ; en longueur, elle reste à 26 (2.52)
        // l'écran principal a 5 mm de marge de plus tout autour (24 octobre 2026)
        QWidget *cadre_principal = nullptr;
        for (QWidget *w : e.findChildren<QWidget *>()) if (w->property("marge_principale").isValid()) cadre_principal = w;
        VERIFIER(cadre_principal && cadre_principal->property("marge_principale").toInt() > 0);
        for (QPushButton *b : e.findChildren<QPushButton *>())
            if (b->text() == "Fermer" && b->isVisible() && b->isEnabled()) { b->click(); break; }
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Une liste en cartes (2.19) : une carte par ligne, la première colonne en grand ; un clic choisit la ligne
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une séance, conservée, a :\n    une heure (heure),\n    un nom (texte).\n"
                    "La s vaut une nouvelle séance :\n    L'heure vaut 9:00.\n    Le nom vaut « Anne ».\nConserver la s.\n"
                    "L'écran x montre :\n    la liste des séances conservées, par heure, avec l'heure et le nom, en cartes.\n"
                    "Quand on choisit une séance dans l'écran x :\n    Afficher le nom de la séance choisie de l'écran.\n    Fermer l'écran.\n"
                    "Ouvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        QPushButton *carte = nullptr;
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !carte) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            for (QPushButton *b : e.findChildren<QPushButton *>())
                if (b->property("role").toString() == "carte" && b->isVisible() && b->isEnabled()) carte = b;
        }
        VERIFIER(carte != nullptr);
        QStringList textes;
        if (carte) for (QLabel *l : carte->findChildren<QLabel *>()) textes << l->text();
        VERIFIER(textes.contains("09:00") && textes.contains("Anne"));
        if (carte) carte->click();
        z.restart();
        QTextBrowser *fil = e.findChild<QTextBrowser *>();
        while (z.elapsed() < 10000 && !(fil && fil->toPlainText().contains("Anne"))) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(fil && fil->toPlainText().contains("Anne"));
    }

    // Un objet créé pendant que l'écran est ouvert devient la valeur d'une zone : la liste déroulante l'ajoute et le montre
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un patient, conservé, a :\n    un nom (texte), unique.\n"
                    "Pour inscrire un nom :\n    Le p vaut un nouveau patient :\n        Le nom vaut nom.\n    Conserver le p.\n"
                    "Inscrire « Anne ».\nInscrire « Bea ».\nInscrire « Carl ».\nInscrire « Dora ».\nInscrire « Emil ».\nInscrire « Fred ».\n"
                    "L'écran x montre :\n    un patient (patient), facultatif,\n    un bouton « Nouveau »,\n    un bouton « Fermer ».\n"
                    "Quand on clique sur « Nouveau » dans l'écran x :\n    Le n vaut un nouveau patient :\n        Le nom vaut « Zoé ».\n"
                    "    Conserver le n.\n    Le patient de l'écran devient le n.\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !bouton("Nouveau")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (QPushButton *b = bouton("Nouveau")) b->click();
        QComboBox *zone = nullptr;
        z.restart();
        while (z.elapsed() < 10000 && !(zone && zone->currentText() == QString::fromUtf8("Zoé"))) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            zone = e.findChild<QComboBox *>();
        }
        VERIFIER(zone && zone->currentText() == QString::fromUtf8("Zoé"));
        z.restart();
        while (z.elapsed() < 5000 && !bouton("Fermer")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (QPushButton *b = bouton("Fermer")) b->click();
        z.restart();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // La fiche (§ 22.3) : le tableau des séances et sa ligne de total, en gras, jamais sélectionnable, la dernière même
    // après un tri choisi d'un clic sur un titre ; un double-clic dessus ne mène nulle part
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un client, conservé, a :\n    un nom (texte), unique.\n"
                    "Une séance, conservée, a :\n    un client (client),\n    un prix (nombre).\n"
                    "Le c vaut un nouveau client :\n    Le nom vaut « Anne ».\nConserver c.\n"
                    "Le a vaut une nouvelle séance :\n    Le client vaut c.\n    Le prix vaut 130.\nConserver a.\n"
                    "Le b vaut une nouvelle séance :\n    Le client vaut c.\n    Le prix vaut 70.\nConserver b.\n"
                    "Ouvrir la fiche de c.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto table = [&]() -> QTableWidget * {
            for (QTableWidget *x : e.findChildren<QTableWidget *>()) if (x->isVisible() && x->rowCount() == 3) return x;
            return nullptr;
        };
        VERIFIER(attendre([&] { return table() != nullptr; }));
        if (QTableWidget *t = table()) {
            auto derniere = [&] { return t->item(2, 0) ? t->item(2, 0)->text() : QString(); };
            VERIFIER(derniere() == "200" && t->item(2, 0)->font().bold());
            VERIFIER(!(t->item(2, 0)->flags() & Qt::ItemIsSelectable));
            for (int fois = 0; fois < 2; fois++) {   // croissant, puis décroissant : 70, 130, 200 puis 130, 70, 200
                emit t->horizontalHeader()->sectionClicked(0);
                QApplication::processEvents();
                VERIFIER(derniere() == "200");
                VERIFIER(t->item(fois ? 1 : 0, 0) && t->item(fois ? 1 : 0, 0)->text() == "70");
            }
            emit t->cellActivated(2, 0);   // la ligne de total : aucune fiche ne s'ouvre par-dessus
            QApplication::processEvents(QEventLoop::AllEvents, 300);
            VERIFIER(table() == t && t->isVisible());
        }
        for (QPushButton *b : e.findChildren<QPushButton *>())   // la fiche se ferme : la machine finit d'elle-même
            if (b->text() == "Fermer" && b->isVisible() && b->isEnabled()) { b->click(); break; }
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 500) QApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // L'essai de migration d'un programme à écrans (A2-c) : il n'exécute rien, les écrans ne l'empêchent pas
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un membre, conservé, a :\n    un nom (texte).\nL'écran x montre :\n    un bouton « OK ».\n"
                "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        f.close();
        bool refusee = true;
        const QString r = apercu_migration(prog, &refusee);
        VERIFIER(!refusee);
        if (refusee) std::printf("refus : %s\n", qPrintable(r));
    }

    // L'identité d'une application (docs/atelier.md, § 8) : gardée dans le projet, ses valeurs par défaut, son
    // identifiant ; l'icône Windows ; application.txt la porte
    {
        QTemporaryDir dossier;
        const QString projet = dossier.filePath(QString::fromUtf8("Élodie & Cie"));
        VERIFIER(QDir().mkpath(projet));
        {
            QFile f(projet + "/a.grym");
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Afficher 1.\n");
        }
        Identite id = identite_du_projet(projet);   // rien de dit : le dossier, 1.0, sans éditeur
        VERIFIER(id.nom == QString::fromUtf8("Élodie & Cie") && id.version == "1.0" && id.editeur.isEmpty() && id.ident == "elodie-cie");
        FichierProjet fp;
        fp.lire(projet);
        fp.programme_principal = "a.grym";
        fp.nom_application = QString::fromUtf8("Cotisations Élodie");
        fp.version = "2.3.1";
        fp.editeur = QString::fromUtf8("Alain Thiémard");
        VERIFIER(fp.ecrire());
        FichierProjet relu;
        relu.lire(projet);
        VERIFIER(relu.nom_application == QString::fromUtf8("Cotisations Élodie") && relu.version == "2.3.1"
                 && relu.editeur == QString::fromUtf8("Alain Thiémard") && relu.programme_principal == "a.grym");
        id = identite_du_projet(projet);
        VERIFIER(id.nom == QString::fromUtf8("Cotisations Élodie") && id.ident == "cotisations-elodie");
        VERIFIER(identite_refusee("A", "1.0").isEmpty() && identite_refusee("A", "2.3.1").isEmpty());
        VERIFIER(!identite_refusee("", "1.0").isEmpty() && !identite_refusee("A", "v1").isEmpty()
                 && !identite_refusee("A/B", "1.0").isEmpty() && !identite_refusee("A", "1.0.0.0.0").isEmpty());
        // l'icône Windows : un en-tête ICO, puis une image PNG de 256 pixels
        const QString ico = dossier.filePath("i.ico");
        VERIFIER(ecrire_ico(icone_du_projet(projet), ico));
        QFile fi(ico);
        VERIFIER(fi.open(QIODevice::ReadOnly));
        const QByteArray b = fi.readAll();
        VERIFIER(b.size() > 22 && b[0] == 0 && b[1] == 0 && b[2] == 1 && b[3] == 0 && b[4] == 1);
        QImage png;
        VERIFIER(png.loadFromData(b.mid(22), "PNG") && png.width() == 256);
        // application.txt : le nom, le programme, la version, l'éditeur
        QString erreur;
        const QString vers = dossier.filePath("Programme");
        VERIFIER(preparer_programme(projet, "a.grym", id.nom, vers, &erreur));
        QFile at(vers + "/application.txt");
        VERIFIER(at.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(at.readAll());
        VERIFIER(t.contains(QString::fromUtf8("nom : Cotisations Élodie")) && t.contains("version : 2.3.1")
                 && t.contains(QString::fromUtf8("éditeur : Alain Thiémard")));
        VERIFIER(!QFileInfo::exists(vers + "/projet.grymatelier"));   // la disposition de l'atelier reste dans le projet
    }

    // Le résumé des erreurs (§ 22.6), dans l'exécution : deux zones obligatoires vides, chacune son message sous son libellé
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un nom (texte),\n    une ville (texte),\n    un bouton « OK ».\n"
                    "Quand on clique sur « OK » dans l'écran x :\n    Afficher le nom de l'écran puis la ville de l'écran.\n"
                    "    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto ok = [&]() -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == "OK" && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        VERIFIER(attendre([&] { return ok() != nullptr; }));
        if (ok()) ok()->click();
        auto fautes = [&]() {
            QStringList t;
            for (QLabel *l : e.findChildren<QLabel *>("erreur-zone")) t << l->text();
            return t;
        };
        VERIFIER(attendre([&] { return fautes().size() == 2; }));
        VERIFIER(fautes().contains(QString::fromUtf8("Remplis « Nom » : cette zone est obligatoire."))
                 && fautes().contains(QString::fromUtf8("Remplis « Ville » : cette zone est obligatoire.")));

    }

    // Le guide, chapitre 11 : l'application de l'association, avec ses écrans, pilotée comme le ferait le lecteur
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("association.grym");
        VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/docs/guide/chapitre-11.grym", prog));
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto pret = [&](const QString &t) { return attendre([&] { return bouton(t) && bouton(t)->isEnabled(); }); };
        auto table = [&]() -> QTableWidget * {
            for (QTableWidget *x : e.findChildren<QTableWidget *>()) if (x->isVisible()) return x;
            return nullptr;
        };
        auto sortie = [&]() { return e.findChild<QTextBrowser *>()->toPlainText(); };
        VERIFIER(pret("Membres"));
        // les membres, avec la catégorie lue à travers le lien
        bouton("Membres")->click();
        VERIFIER(pret("Nouveau membre") && attendre([&] { return table() && table()->rowCount() == 3; }));
        VERIFIER(table()->item(0, 2)->text() == "Bapst" && table()->item(0, 3)->text() == "Actif");
        bouton("Fermer")->click();
        // la cotisation impayée d'Élodie, encaissée d'un clic ; la liste se vide
        VERIFIER(pret("Cotisations impayées"));
        bouton("Cotisations impayées")->click();
        VERIFIER(pret("Encaisser en caisse") && attendre([&] { return table() && table()->rowCount() == 1; }));
        VERIFIER(table()->item(0, 2)->text() == "Dupasquier" && table()->item(0, 0)->text() == "28.02.2026");
        bouton("Encaisser en caisse")->click();   // sans ligne choisie : refusé, l'écran le dit
        VERIFIER(attendre([&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->isVisible() && l->text().contains("Choisis d'abord")) return true;
            return false;
        }));
        table()->selectRow(0);
        bouton("Encaisser en caisse")->click();
        VERIFIER(attendre([&] { return table()->rowCount() == 0 && bouton("Fermer") && bouton("Fermer")->isEnabled(); }));
        bouton("Fermer")->click();
        // la balance et les comptes annuels, imprimés dans le panneau ; toujours équilibrés
        VERIFIER(pret("Balance"));
        bouton("Balance")->click();
        VERIFIER(attendre([&] { return sortie().contains("La balance est équilibrée."); }));
        VERIFIER(sortie().contains("Totaux                              3'612,00   3'612,00"));
        bouton("Comptes annuels")->click();
        VERIFIER(attendre([&] { return sortie().contains("Le bilan est équilibré."); }));
        VERIFIER(sortie().contains("Perte                                 412,00"));
        // noter le loyer de juillet par l'écran de saisie : zones de texte, date, nombre, et deux menus de comptes
        bouton("Noter une écriture")->click();
        VERIFIER(pret("Noter"));
        QList<QWidget *> zones;   // dans l'ordre de l'écran : pièce, date, libellé, débité, crédité, montant
        for (QWidget *w : e.findChildren<QWidget *>())
            if (w->isVisible() && (qobject_cast<QLineEdit *>(w) || qobject_cast<QComboBox *>(w))) zones << w;
        std::sort(zones.begin(), zones.end(), [](QWidget *a, QWidget *b) {
            return a->mapToGlobal(QPoint(0, 0)).y() < b->mapToGlobal(QPoint(0, 0)).y();
        });
        VERIFIER(zones.size() == 6);
        const QStringList valeurs = {"P-006", "15.07.2026", "Loyer de juillet", "Loyer du local", "Banque", "300,00"};
        for (int k = 0; k < zones.size() && k < valeurs.size(); k++) {
            if (auto *l = qobject_cast<QLineEdit *>(zones[k])) {
                l->setText(valeurs[k]);
                l->setModified(true);
                emit l->editingFinished();
            } else if (auto *m = qobject_cast<QComboBox *>(zones[k])) {
                VERIFIER(m->findText(valeurs[k]) > 0);   // le menu des comptes, par leur intitulé (champ texte unique, § 19)
                m->setCurrentIndex(m->findText(valeurs[k]));
                emit m->activated(m->currentIndex());
            }
            VERIFIER(pret("Noter"));
        }
        bouton("Noter")->click();
        if (!pret("Balance")) { e.close(); VERIFIER(false); return 1; }
        bouton("Balance")->click();
        VERIFIER(attendre([&] { return sortie().contains("Totaux                              3'912,00   3'912,00"); }));
        bouton("Fermer")->click();
        VERIFIER(attendre([&] { return !bouton("Membres"); }));
        e.close();
    }

    // Le guide, chapitre 12 : l'application en trois fichiers, verte, avec son logo
    {
        QTemporaryDir dossier;
        for (const char *f : {"association.grym", "données.grym", "opérations.grym", "tilleul.png"})
            VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/docs/guide/chapitre-12/" + QString::fromUtf8(f),
                                 dossier.filePath(QString::fromUtf8(f))));
        Execution e(dossier.filePath("association.grym"));
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        VERIFIER(attendre([&] { return bouton("Balance") && bouton("Balance")->isEnabled(); }));
        VERIFIER(Theme::courant().accent() == "verte" && !e.windowIcon().isNull());
        int logo = 0;
        for (QLabel *l : e.findChildren<QLabel *>())
            if (l->isVisible() && !l->pixmap().isNull()) logo = qRound(l->pixmap().height() / l->pixmap().devicePixelRatio());
        VERIFIER(logo == 64);
        bouton("Balance")->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("La balance est équilibrée."); }));
        VERIFIER(e.findChild<QTextBrowser *>()->toPlainText().contains("Totaux                              3'572,00   3'572,00"));
        bouton("Fermer")->click();
        attendre([&] { return !bouton("Balance"); });
        e.close();
        Theme::courant().appliquer(Theme::Clair, "bleue");
    }

    // Contrainte d'entité (grammaire, § 16.14) dans un événement : seul l'événement est annulé, l'écran le dit
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("stock.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un stock, conservé, a :\n    un nom (texte), unique,\n    une quantité (nombre).\n"
                "Chaque stock conservé vérifie :\n    la quantité du stock ≥ 0,\n    sinon « Stock négatif : » puis le nom du stock.\n"
                "Si le nombre de stocks conservés est nul :\n    Le s vaut un nouveau stock :\n        Le nom vaut « vis ».\n"
                "        La quantité vaut 1.\n    Conserver le s.\n"
                "L'écran de gestion montre :\n    la liste des stocks conservés,\n    un bouton « Retirer deux »,\n"
                "    un bouton « Ajouter »,\n    un bouton « Fermer ».\n"
                "Quand on clique sur « Retirer deux » dans l'écran de gestion :\n"
                "    Le s vaut le stock conservé dont le nom est « vis ».\n    La quantité du s devient la quantité du s − 2.\n"
                "Quand on clique sur « Ajouter » dans l'écran de gestion :\n"
                "    Le s vaut le stock conservé dont le nom est « vis ».\n    La quantité du s devient la quantité du s + 5.\n"
                "Quand on clique sur « Fermer » dans l'écran de gestion :\n    Fermer l'écran.\n"
                "Ouvrir l'écran de gestion.\n"
                "Afficher « Final : » puis la quantité du stock conservé dont le nom est « vis ».\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto pret = [&](const QString &t) { return attendre([&] { return bouton(t) && bouton(t)->isEnabled(); }); };
        auto message = [&]() {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->isVisible() && l->text().contains("Stock négatif")) return l->text();
            return QString();
        };
        VERIFIER(pret("Retirer deux"));
        bouton("Retirer deux")->click();   // 1 − 2 : la règle refuse, l'événement est annulé, l'écran reste
        VERIFIER(attendre([&] { return message().contains("Stock négatif : vis"); }) && pret("Ajouter"));
        bouton("Ajouter")->click();        // 1 + 5 = 6 : passe
        VERIFIER(pret("Retirer deux"));
        bouton("Retirer deux")->click();   // 6 − 2 = 4 : passe
        VERIFIER(pret("Fermer"));
        bouton("Fermer")->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("Final : 4"); }));
        e.close();
    }

    // Premier lancement d'une installation : l'exemple recopié, jamais écrasé
    {
        QTemporaryDir d;
        const QString source = d.filePath("Exemples/Amis du Tilleul");
        QDir().mkpath(source);
        QFile a(source + "/association.grym");
        VERIFIER(a.open(QIODevice::WriteOnly));
        a.write("Afficher 1.\n");
        a.close();
        QString erreur;
        const QString copie = installer_exemple(source, d.filePath("Documents/GrymoiR"), &erreur);
        VERIFIER(copie == d.filePath("Documents/GrymoiR/Amis du Tilleul") && QFile::exists(copie + "/association.grym"));
        QFile b(copie + "/association.grymd");   // les données du lecteur
        VERIFIER(b.open(QIODevice::WriteOnly));
        b.write("x");
        b.close();
        VERIFIER(installer_exemple(source, d.filePath("Documents/GrymoiR"), &erreur) == copie);
        VERIFIER(QFile::exists(copie + "/association.grymd"));   // rien d'écrasé
        VERIFIER(installer_exemple(d.filePath("rien"), d.filePath("Documents"), &erreur).isEmpty() && erreur.contains("introuvable"));
    }

    // Fabriquer une application : le programme recopié sans les données ni les fichiers de l'atelier
    {
        QTemporaryDir d;
        const QString p = d.filePath("Amis du Tilleul");
        QDir().mkpath(p + "/images");
        for (const char *n : {"association.grym", "données.grym", "association.grymd", "association.grymb",
                              "projet.grymatelier", ".cache", "images/logo.png"}) {
            QFile f(p + "/" + QString::fromUtf8(n));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        QString erreur;
        const QString vers = d.filePath("app/Programme");
        VERIFIER(preparer_programme(p, "association.grym", "Amis du Tilleul", vers, &erreur));
        VERIFIER(QFile::exists(vers + "/association.grym") && QFile::exists(vers + "/données.grym")
                 && QFile::exists(vers + "/images/logo.png"));
        VERIFIER(!QFile::exists(vers + "/association.grymd") && !QFile::exists(vers + "/association.grymb")
                 && !QFile::exists(vers + "/projet.grymatelier") && !QFile::exists(vers + "/.cache"));
        // Shine (LGPL 2) : l'avis et la licence voyagent à côté du programme (18 novembre 2026)
        {
            QFile avis(d.filePath("app/Licences/LISEZ-MOI.txt"));
            VERIFIER(avis.open(QIODevice::ReadOnly) && avis.readAll().contains("Shine"));
            QFile lgpl(d.filePath("app/Licences/Shine-LGPL-2.txt"));
            VERIFIER(lgpl.open(QIODevice::ReadOnly) && lgpl.readAll().contains("GNU LIBRARY GENERAL PUBLIC LICENSE"));
        }
        QFile a(vers + "/application.txt");
        VERIFIER(a.open(QIODevice::ReadOnly));
        const QString texte = QString::fromUtf8(a.readAll());
        VERIFIER(texte.contains("nom : Amis du Tilleul\n") && texte.contains("programme : association.grym\n"));
        VERIFIER(!preparer_programme(p, "absent.grym", "X", d.filePath("autre"), &erreur) && erreur.contains("introuvable"));
    }

    // Icônes : celle de l'atelier est embarquée ; une application prend la première image PNG de son projet,
    // sinon celle de GrymoiR ; le .icns a ses dix tailles, chacune une image PNG, dans la grille de macOS
    {
        VERIFIER(QImage(":/application/icone/grymoir-atelier.png").size() == QSize(256, 256));
        QTemporaryDir d;
        VERIFIER(icone_du_projet(d.path()).size() == QSize(256, 256));                  // icône par défaut
        QImage logo(100, 50, QImage::Format_ARGB32);                                     // un logo plus large que haut
        logo.fill(QColor("#1B7340"));
        VERIFIER(logo.save(d.filePath("b-logo.png")));
        QFile faux(d.filePath("a-faux.png"));                                            // illisible : ignoré
        VERIFIER(faux.open(QIODevice::WriteOnly));
        faux.write("pas une image");
        faux.close();
        const QImage choisie = icone_du_projet(d.path());
        VERIFIER(choisie.size() == QSize(100, 50));
        const QString icns = d.filePath("x.icns");
        VERIFIER(ecrire_icns(choisie, icns));
        QFile f(icns);
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QByteArray o = f.readAll();
        auto u32 = [&](int i) {
            return (quint32(quint8(o[i])) << 24) | (quint32(quint8(o[i + 1])) << 16) | (quint32(quint8(o[i + 2])) << 8)
                   | quint32(quint8(o[i + 3]));
        };
        VERIFIER(o.left(4) == "icns" && u32(4) == quint32(o.size()));
        QStringList vus;
        int i = 8;
        bool tailles = true;
        while (i + 8 <= o.size()) {
            const quint32 n = u32(i + 4);
            const QImage e = QImage::fromData(o.mid(i + 8, int(n) - 8), "PNG");
            const QString type = QString::fromLatin1(o.mid(i, 4));
            const int attendu = QMap<QString, int>{{"icp4", 16}, {"icp5", 32}, {"ic11", 32}, {"ic12", 64},
                {"ic07", 128}, {"ic13", 256}, {"ic08", 256}, {"ic14", 512}, {"ic09", 512}, {"ic10", 1024}}.value(type);
            if (e.width() != attendu || e.height() != attendu) tailles = false;
            if (type == "ic10") {
                // 824 pixels de large, centré : marges transparentes, couleur du logo au centre
                VERIFIER(qAlpha(e.pixel(99, 512)) == 0 && qAlpha(e.pixel(925, 512)) == 0);
                VERIFIER(qAlpha(e.pixel(512, 300)) == 0 && e.pixelColor(512, 512) == QColor("#1B7340"));
            }
            vus << type;
            i += int(n);
        }
        VERIFIER(i == o.size() && tailles);
        VERIFIER(vus.join(' ') == "icp4 icp5 ic11 ic12 ic07 ic13 ic08 ic14 ic09 ic10");
        VERIFIER(!ecrire_icns(QImage(), d.filePath("vide.icns")));
    }

    // Analyse : la première erreur, avec sa position ; rien quand tout va bien
    Diagnostic_atelier d = analyser_source("Le total vaut 1.\nLe totl devient 2.\n", false);
    VERIFIER(d.ligne == 2);
    VERIFIER(d.message.contains("totl"));
    VERIFIER(analyser_source("Le total vaut 1.\nAfficher total.\n", false).message.isEmpty());
    VERIFIER(analyser_source("_le total << 1\n_afficher total\n", true).message.isEmpty());

    // L'éditeur analyse au chargement et garde la position de l'erreur
    Editeur e;
    e.charger("La quantité vaut 3.\nSi la quantité est positif, afficher 1.\n", false);
    VERIFIER(e.diagnostic().ligne == 2);
    VERIFIER(e.diagnostic().message.contains("positive"));
    VERIFIER(!e.document()->isModified());
    e.charger("La quantité vaut 3.\n", false);
    VERIFIER(e.diagnostic().message.isEmpty());

    // Aide à la saisie : les suites du cœur au curseur, le début de mot remplacé, à la frappe comme sur demande
    {
        Editeur a;
        a.resize(600, 300);
        a.show();
        auto au_bout = [&a](const QString &texte) {
            a.charger(texte, false);
            QTextCursor c = a.textCursor();
            c.movePosition(QTextCursor::End);
            a.setTextCursor(c);
        };
        auto taper = [&a](const QString &texte) {
            for (const QChar ch : texte) {
                QKeyEvent e(QEvent::KeyPress, ch == ' ' ? Qt::Key_Space : ch == '"' ? Qt::Key_QuoteDbl : Qt::Key_A,
                            Qt::NoModifier, QString(ch));
                QApplication::sendEvent(&a, &e);
                QCoreApplication::processEvents();
            }
        };
        au_bout("Le prix unitaire vaut 3.\nAfficher pr");
        VERIFIER(a.debut_de_mot() == "pr");
        VERIFIER(a.suites_au_curseur() == QStringList({"prix unitaire"}));
        a.completer("prix unitaire");
        VERIFIER(a.toPlainText().endsWith("Afficher prix unitaire"));
        // un mot qui en prolonge un autre : rien à remplacer
        au_bout("Le prix unitaire vaut 3.\nAfficher prix ");
        VERIFIER(a.debut_de_mot().isEmpty() && a.suites_au_curseur().contains("unitaire"));
        a.completer("unitaire");
        VERIFIER(a.toPlainText().endsWith("Afficher prix unitaire"));
        // après une élision, et dans un nom entre crochets
        au_bout("L'addition vaut 3.\nL'a");
        VERIFIER(a.debut_de_mot() == "a" && a.suites_au_curseur().contains("addition"));
        au_bout("Le [frais et port] vaut 3.\nAfficher [fr");
        VERIFIER(a.debut_de_mot() == "[fr");
        a.completer("[frais et port]");
        VERIFIER(a.toPlainText().endsWith("Afficher [frais et port]"));
        // la casse ne compte pas ; les catégories et les gabarits ne sont pas proposés
        au_bout("Le x vaut 3.\naff");
        VERIFIER(a.suites_au_curseur() == QStringList({"Afficher"}));
        au_bout("Le x vaut 3.\nAfficher ");
        VERIFIER(a.suites_au_curseur() == QStringList({"x", "(", "−", "vrai", "faux"}));   // sans « (nombre) » ni « « … » »
        // à la frappe : la liste s'ouvre dès deux lettres ; Entrée écrit la première suite
        au_bout("Le x vaut 3.\nSi x est ");
        taper("su");
        VERIFIER(a.completion()->popup()->isVisible());
        QKeyEvent entree(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(&a, &entree);
        VERIFIER(!a.completion()->popup()->isVisible());
        VERIFIER(a.toPlainText().endsWith("Si x est supérieur à"));
        // Échap ferme la liste sans rien écrire ; une seule lettre ne l'ouvre pas
        au_bout("Le x vaut 3.\n");
        taper("A");
        VERIFIER(!a.completion()->popup()->isVisible());
        taper("f");
        VERIFIER(a.completion()->popup()->isVisible());
        QKeyEvent echap(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&a, &echap);
        VERIFIER(!a.completion()->popup()->isVisible() && a.toPlainText().endsWith("\nAf"));
        // sur demande, même sans début de mot
        au_bout("Le x vaut 3.\n");
        a.proposer(true);
        VERIFIER(a.completion()->popup()->isVisible());
        VERIFIER(a.completion()->popup()->model()->rowCount() > 5);
        a.completion()->popup()->hide();
        // par la méthode de saisie du système (le chemin de macOS), sans événement de touche
        au_bout("Le x vaut 3.\nSi x est ");
        QInputMethodEvent saisie;
        saisie.setCommitString("s");
        QApplication::sendEvent(&a, &saisie);
        QCoreApplication::processEvents();
        QInputMethodEvent saisie2;
        saisie2.setCommitString("u");
        QApplication::sendEvent(&a, &saisie2);
        QCoreApplication::processEvents();
        VERIFIER(a.completion()->popup()->isVisible());
        a.completion()->popup()->hide();
        // guillemets : « " » ouvre « «  » », curseur au milieu ; devant « » », il le franchit
        au_bout("Afficher ");
        taper("\"");
        VERIFIER(a.toPlainText() == "Afficher «  »" && a.textCursor().position() == 11);
        taper("Bonjour");
        a.completion()->popup()->hide();
        taper("\"");
        VERIFIER(a.toPlainText() == "Afficher « Bonjour »" && a.textCursor().position() == a.toPlainText().size());
        // dans un texte déjà ouvert, ou pour fermer un texte entre « " », il reste « " »
        au_bout("Afficher « a");
        taper("\"");
        VERIFIER(a.toPlainText() == "Afficher « a\"");
        au_bout("Afficher \"a");
        taper("\"");
        VERIFIER(a.toPlainText() == "Afficher \"a\"");
        // Ctrl+Z rend le « " » tapé
        au_bout("Afficher ");
        taper("\"");
        a.undo();
        VERIFIER(a.toPlainText() == "Afficher \"");
        // le même « " », arrivé par la méthode de saisie du système
        au_bout("Afficher ");
        QInputMethodEvent saisie3;
        saisie3.setCommitString("\"");
        QApplication::sendEvent(&a, &saisie3);
        QCoreApplication::processEvents();
        VERIFIER(a.toPlainText() == "Afficher «  »" && a.textCursor().position() == 11);
        // un « " » collé avec d'autres caractères n'est pas touché
        au_bout("Afficher ");
        a.insertPlainText("\"a\"");
        QCoreApplication::processEvents();
        VERIFIER(a.toPlainText() == "Afficher \"a\"");
        // dans un texte, rien ; en forme compacte, rien (le calcul ne la couvre pas encore)
        au_bout("Le x vaut 3.\nAfficher « bon");
        VERIFIER(a.suites_au_curseur().isEmpty());
        a.charger("_le x << 3\n_af", true);
        VERIFIER(a.suites_au_curseur().isEmpty());
    }

    // Exécution : questions, refus puis nouvelle réponse, affichage
    QString etat;
    QString fil = executer("Le nom vaut la réponse à « Nom ? ».\n"
                           "Le n vaut la réponse en nombre entier à « Combien ? ».\n"
                           "Afficher « Bonjour » puis nom puis n × 2.\n",
                           [](int k, QWidget &w) {
                               auto l = lignes(w);
                               if (l.size() != 1) return true;
                               l[0]->setText(k == 0 ? "Ana" : k == 1 ? "abc" : "3");
                               return true;
                           }, &etat);
    VERIFIER(fil.contains("Bonjour Ana 6"));
    VERIFIER(etat == "Terminé.");

    // Le refus s'affiche sous le champ, et la question revient
    int poses = 0;
    bool refus_vu = false;
    executer("Le n vaut la réponse en nombre entier à « Combien ? ».\n", [&](int k, QWidget &w) {
        poses++;
        for (QLabel *l : w.findChildren<QLabel *>()) refus_vu |= l->text().contains("n'est pas un nombre");
        lignes(w)[0]->setText(k == 0 ? "abc" : "2");
        return true;
    });
    VERIFIER(poses == 2);
    VERIFIER(refus_vu);

    // Annuler une question : l'exécution s'arrête, rien n'est écrit
    fil = executer("Afficher 1.\nLe n vaut la réponse à « Nom ? ».\n", [](int, QWidget &) { return false; }, &etat);
    VERIFIER(fil.startsWith("1"));
    VERIFIER(etat == "Terminé sur une erreur.");

    // Arrêter une boucle sans fin : l'interruption, et l'annulation
    fil = executer("Le x vaut 0.\nTant que vrai :\n    Le x devient x + 1.\n", [](int, QWidget &) { return true; }, &etat, 300);
    VERIFIER(fil.contains("Interrompu (Ctrl+C)."));
    VERIFIER(etat == "Terminé sur une erreur.");

    // Un formulaire d'entité : le lien se choisit dans un menu, le vrai ou faux aussi ; la base est à côté
    fil = executer("Un compositeur, conservé, a : un nom (texte), unique.\n"
                   "Une pièce, conservée, a : un titre (texte), un compositeur (compositeur), une édition (vrai ou faux).\n"
                   "Pour préparer :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n    Conserver c.\n"
                   "Préparer.\nLa p vaut une nouvelle pièce saisie.\nConserver p.\n"
                   "Afficher titre de p puis nom du compositeur de p puis édition de p.\n",
                   [](int, QWidget &w) {
                       lignes(w)[0]->setText("Suite");
                       auto menus = w.findChildren<QComboBox *>();
                       for (QComboBox *m : menus) {
                           if (m->findText("Bach") >= 0) m->setCurrentIndex(m->findText("Bach"));
                           if (m->findText("oui") >= 0) m->setCurrentIndex(m->findText("oui"));
                       }
                       return true;
                   }, &etat);
    VERIFIER(fil.contains("Suite Bach vrai"));
    VERIFIER(etat == "Terminé.");

    // Fichiers utilisés (grammaire, § 21) : erreur posée sur « Utiliser », fichier de déclarations reconnu,
    // exécution d'un programme qui utilise un autre fichier
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        ecrire("donnees.grym", "Le carré d'un n vaut n × n.\n");
        ecrire("faux.grym", "Le carré d'un n vaut n × n.\nLe cube d'un n vaut n × x.\n");
        bool declarations = false;
        Diagnostic_atelier d = analyser_source("Remarque : x.\nUtiliser « faux ».\n", false, dossier.filePath("prog.grym"));
        VERIFIER(d.ligne == 2 && d.colonne == 1);
        VERIFIER(d.message.startsWith("« ") && d.message.contains("faux.grym », ligne 2 : « x » inconnu."));
        d = analyser_source("Utiliser « donnees ».\nLe double d'un n vaut n × 2.\n", false, dossier.filePath("lib.grym"), &declarations);
        VERIFIER(d.message.isEmpty() && declarations);
        d = analyser_source("Utiliser « donnees ».\nAfficher le carré de 3.\n", false, dossier.filePath("prog.grym"), &declarations);
        VERIFIER(d.message.isEmpty() && !declarations);
        ecrire("prog.grym", "Utiliser « donnees ».\nAfficher le carré de 9.\n");
        Execution e(dossier.filePath("prog.grym"));
        e.demarrer();
        QElapsedTimer montre;
        montre.start();
        QLabel *etat_prog = nullptr;
        for (QLabel *l : e.findChildren<QLabel *>())
            if (l->text() == "En cours…") etat_prog = l;
        while (montre.elapsed() < 10000 && !etat_prog->text().startsWith("Terminé"))
            QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(e.findChild<QTextBrowser *>()->toPlainText().contains("81"));
        e.close();
    }

    // L'aide : la grammaire embarquée, son sommaire, la recherche et les titres
    {
        Aide a;
        QStringList titres;
        for (int k = 0; k < a.table()->topLevelItemCount(); k++) titres << a.table()->topLevelItem(k)->text(0);
        VERIFIER(titres.contains("21. Fichiers utilisés (atelier, A2)") || titres.join("|").contains("21. Fichiers utilisés"));
        VERIFIER(titres.size() >= 21);
        VERIFIER(a.texte()->toPlainText().contains("Utiliser « données »."));
        VERIFIER(a.chercher("Utilisation circulaire"));
        VERIFIER(a.texte()->textCursor().selectedText().compare("Utilisation circulaire", Qt::CaseInsensitive) == 0);
        VERIFIER(!a.chercher("zxqwv introuvable"));
        VERIFIER(a.aller_au_titre("16.4"));
        VERIFIER(a.texte()->textCursor().block().text().startsWith("16.4"));
    }

    // projet.grymatelier : relu tel qu'écrit, trié ; une ligne mal formée s'ignore
    {
        QTemporaryDir dossier;
        FichierProjet p;
        p.dossier = dossier.path();
        p.programme_principal = "prog.grym";
        p.positions.insert("œuvre", QPointF(320, 120));
        p.positions.insert("compositeur", QPointF(40, 120));
        VERIFIER(p.ecrire());
        QFile f(FichierProjet::chemin(dossier.path()));
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(f.readAll());
        f.close();
        VERIFIER(t == "Remarque : disposition de l'atelier ; sans effet sur le programme.\n"
                      "programme principal : prog.grym\ncompositeur : 40, 120\nœuvre : 320, 120\n");
        VERIFIER(f.open(QIODevice::Append));
        f.write("n'importe quoi\n");
        f.close();
        FichierProjet q;
        q.lire(dossier.path());
        VERIFIER(q.programme_principal == "prog.grym" && q.positions.size() == 2);
        VERIFIER(q.positions.value("œuvre") == QPointF(320, 120));
        FichierProjet vide;
        vide.lire(dossier.filePath("absent"));
        VERIFIER(vide.positions.isEmpty() && vide.programme_principal.isEmpty());
    }

    // Le schéma : entités de tous les fichiers (une fois chacune), héritage, complément, liens, plusieurs
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        ecrire("donnees.grym", "Un genre, conservé, a : un nom (texte), unique.\n"
                               "Une personne, conservée, a : un nom (texte), unique, un maître (personne), facultatif.\n"
                               "Une œuvre, conservée, a : un titre (texte), un auteur (personne), des genres (genre).\n"
                               "Un compositeur, conservé, est une personne.\nUn compositeur a : un style (texte).\n"
                               "Un point a : un x.\n");
        ecrire("prog.grym", "Utiliser « donnees ».\nAfficher 1.\n");
        ecrire("faux.grym", "Le x vaut.\n");
        QStringList problemes;
        const QVector<EntiteSchema> e = lire_schema(dossier.path(), &problemes);
        QStringList noms;
        for (const auto &x : e) noms << x.nom;
        VERIFIER(noms == QStringList({"compositeur", "genre", "personne", "œuvre"}));   // pas « point » : une classe ordinaire
        VERIFIER(problemes == QStringList({"faux.grym"}));
        const EntiteSchema &c = e[0], &o = e[3], &p = e[2];
        VERIFIER(c.parent == "personne" && c.champs.size() == 1 && c.champs[0].nom == "style");
        VERIFIER(c.fichier.endsWith("donnees.grym") && c.ligne == 4);
        VERIFIER(o.champs.size() == 3 && o.champs[1].lien && o.champs[2].multiple && o.champs[2].lien && !o.champs[0].lien);
        VERIFIER(p.champs[1].facultatif && p.champs[1].lien && p.champs[0].unique);
        VueSchema vue;
        QMap<QString, QPointF> places;
        places.insert("genre", QPointF(500, 500));
        vue.montrer(e, places);
        VERIFIER(vue.nombre_de_boites() == 4);
        VERIFIER(vue.nombre_de_liens() == 4);   // auteur, genres, maître (vers soi), héritage
        const auto pos = vue.positions();
        VERIFIER(pos.value("genre") == QPointF(500, 500) && pos.size() == 4);
        // les entités nouvelles ne se chevauchent pas
        bool chevauche = false;
        const QStringList n = pos.keys();
        for (int i = 0; i < n.size(); i++)
            for (int j = i + 1; j < n.size(); j++)
                chevauche |= QRectF(pos[n[i]], QSizeF(180, 60)).intersects(QRectF(pos[n[j]], QSizeF(180, 60)));
        VERIFIER(!chevauche);
    }

    // Réécriture chirurgicale (A2-b) : seules les phrases concernées changent ; un geste qui casse est annulé
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        const QString donnees = "Remarque :   à   garder   tel quel.\n"
                                "Un genre, conservé, a : un nom (texte), unique.\n"
                                "Une œuvre, conservée, a :\n    un titre (texte),\n    des genres (genre).\n"
                                "Le double d'un n vaut n × 2.\n";
        ecrire("donnees.grym", donnees);
        ecrire("prog.grym", "Utiliser « donnees ».\nPour chaque œuvre conservée :\n    Afficher titre de l'œuvre.\n");
        Geste g;
        ChampVoulu prix;
        prix.nom = "prix";
        prix.type = "nombre";
        prix.facultatif = true;
        VERIFIER(ajouter_champ(dossier.path(), "œuvre", prix, &g).isEmpty());
        VERIFIER(lire("donnees.grym") == "Remarque :   à   garder   tel quel.\n"
                                         "Un genre, conservé, a : un nom (texte), unique.\n"
                                         "Une œuvre, conservée, a :\n    un titre (texte),\n    des genres (genre),\n"
                                         "    un prix (nombre), facultatif.\n"
                                         "Le double d'un n vaut n × 2.\n");
        VERIFIER(g.avant.size() == 1 && annuler_geste(g).isEmpty() && lire("donnees.grym") == donnees);
        // renommer un champ que le programme lit : refusé, le fichier revient
        ChampVoulu nom;
        nom.nom = "nom";
        nom.type = "texte";
        const QString refus = modifier_champ(dossier.path(), "œuvre", "titre", nom, &g);
        VERIFIER(refus.startsWith("Geste annulé : il casserait « prog.grym », ligne 3"));
        VERIFIER(lire("donnees.grym") == donnees);
        // changer un type, une unicité : la seule phrase de l'entité change
        ChampVoulu titre;
        titre.nom = "titre";
        titre.type = "texte";
        titre.unique = true;
        VERIFIER(modifier_champ(dossier.path(), "œuvre", "titre", titre, &g).isEmpty());
        VERIFIER(lire("donnees.grym").contains("    un titre (texte), unique,\n    des genres (genre).\n"));
        annuler_geste(g);
        // renommer une entité : la déclaration et les liens qui la désignent suivent
        VERIFIER(renommer_entite(dossier.path(), "genre", "style", &g).isEmpty());
        VERIFIER(lire("donnees.grym").contains("Un style, conservé, a :\n    un nom (texte), unique.\n"));
        VERIFIER(lire("donnees.grym").contains("    des genres (style).\n"));
        VERIFIER(lire("donnees.grym").startsWith("Remarque :   à   garder   tel quel.\n"));
        annuler_geste(g);
        // une entité nouvelle, après la dernière déclaration
        VERIFIER(ajouter_entite(dossier.path(), dossier.filePath("donnees.grym"), "partition", true, &g).isEmpty());
        VERIFIER(lire("donnees.grym").contains("    des genres (genre).\nUne partition, conservée, a :\n    un nom (texte), unique.\n"
                                               "Le double"));
        annuler_geste(g);
        // supprimer une entité qu'une autre désigne : refusé ; la dernière d'un champ aussi
        VERIFIER(supprimer_entite(dossier.path(), "genre", &g).startsWith("Geste annulé"));
        VERIFIER(lire("donnees.grym") == donnees);
        VERIFIER(supprimer_champ(dossier.path(), "genre", "nom", &g).contains("une entité garde au moins un champ"));
        // supprimer un champ que personne ne lit
        VERIFIER(supprimer_champ(dossier.path(), "œuvre", "genres", &g).isEmpty());
        VERIFIER(lire("donnees.grym").contains("Une œuvre, conservée, a :\n    un titre (texte).\nLe double"));
        annuler_geste(g);
        VERIFIER(lire("donnees.grym") == donnees);
        // un nom de champ mal formé
        prix.nom = "prix (TTC)";
        VERIFIER(ajouter_champ(dossier.path(), "œuvre", prix, &g).contains("ni ponctuation"));
    }

    // Liens (A2-b) : chaque sorte écrit sa tournure ; la cascade s'accorde ; la valeur de départ se relit
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("d.grym", "Une partition, conservée, a :\n    une cote (texte), unique.\n"
                         "Un pupitre, conservé, a :\n    un nom (texte), unique.\n");
        Geste g;
        ChampVoulu c;
        c.nom = "partition";
        c.type = "partition";
        c.feminin = true;
        c.cascade = true;
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", c, &g).isEmpty());
        VERIFIER(lire("d.grym").contains("    une partition (partition), et disparaît avec elle.\n"));   // « elle » : partition est féminine
        annuler_geste(g);
        c.cascade = false;
        c.unique = true;
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", c, &g).isEmpty());
        VERIFIER(lire("d.grym").contains("    une partition (partition), unique.\n"));
        annuler_geste(g);
        c.unique = false;
        c.plusieurs = true;
        c.nom = "partitions";
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", c, &g).isEmpty());
        VERIFIER(lire("d.grym").contains("    des partitions (partition).\n"));
        annuler_geste(g);
        // valeurs de départ : texte, nombre, date ; une valeur qui n'en est pas une est refusée avant d'écrire
        ChampVoulu pays;
        pays.nom = "pays";
        pays.type = "texte";
        pays.depart = "Suisse";
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", pays, &g).isEmpty());
        VERIFIER(lire("d.grym").contains("    un pays (texte), « Suisse » au départ.\n"));
        VERIFIER(lire_schema(dossier.path()).value(1).champs.value(1).depart == "Suisse");
        annuler_geste(g);
        ChampVoulu prix;
        prix.nom = "prix";
        prix.type = "nombre";
        prix.depart = "12,50";
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", prix, &g).isEmpty());
        VERIFIER(lire("d.grym").contains("    un prix (nombre), 12,50 au départ.\n"));
        VERIFIER(lire_schema(dossier.path()).value(1).champs.value(1).depart == "12,50");
        annuler_geste(g);
        prix.depart = "douze";
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", prix, &g).contains("n'est pas une valeur de départ"));
        ChampVoulu jour;
        jour.nom = "jour";
        jour.type = "date";
        jour.depart = "01.03.2026";
        VERIFIER(ajouter_champ(dossier.path(), "pupitre", jour, &g).isEmpty());
        VERIFIER(lire_schema(dossier.path()).value(1).champs.value(1).depart == "01.03.2026");
        annuler_geste(g);
        // les phrases des sortes, pour le dialogue
        ChampVoulu s;
        VERIFIER(sorte_de_lien("œuvre", true, "compositeur", false, s) == "chaque œuvre a un compositeur ; un compositeur a plusieurs œuvres");
        s.unique = true;
        VERIFIER(sorte_de_lien("pupitre", false, "partition", true, s) == "un pupitre pour une partition, et inversement");
        s.unique = false;
        s.plusieurs = true;
        VERIFIER(sorte_de_lien("œuvre", true, "genre", false, s) == "plusieurs œuvres pour plusieurs genres");
    }

    // Valeurs permises (§ 16.15) et heure (§ 14.7) dans l'éditeur de données : lues, écrites, jamais perdues
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &texte) {
            QFile f(dossier.filePath("d.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(texte.toUtf8());
        };
        auto lire = [&] {
            QFile f(dossier.filePath("d.grym"));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("Une tâche, conservée, a :\n    un titre (texte), unique,\n"
               "    un état (« à faire », « en cours » ou « fini »), « à faire » au départ,\n"
               "    un début (heure), facultatif.\n");
        const auto lu = lire_schema(dossier.path()).value(0);
        VERIFIER(lu.champs.value(1).valeurs == QStringList({"à faire", "en cours", "fini"}));
        VERIFIER(lu.champs.value(2).type == "heure" && lu.champs.value(2).valeurs.isEmpty());
        // le panneau montre les valeurs et l'heure, et les rend telles quelles : « Appliquer » ne retire rien
        PanneauEntite p;
        p.montrer(&lu, {"texte", "nombre", "date"});   // « heure » absent de la liste : le panneau l'ajoute
        VERIFIER(p.champ_de_la_ligne(1).valeurs == QStringList({"à faire", "en cours", "fini"}));
        VERIFIER(p.champ_de_la_ligne(2).type == "heure");
        Geste g;
        VERIFIER(modifier_champ(dossier.path(), "tâche", "état", p.champ_de_la_ligne(1), &g).isEmpty());
        VERIFIER(lire().contains("    un état (« à faire », « en cours » ou « fini »), « à faire » au départ,\n"));
        ChampVoulu etat = p.champ_de_la_ligne(1);
        etat.valeurs << "abandonné";
        VERIFIER(modifier_champ(dossier.path(), "tâche", "état", etat, &g).isEmpty());
        VERIFIER(lire().contains("un état (« à faire », « en cours », « fini » ou « abandonné »)"));
        ChampVoulu priorite;
        priorite.nom = "priorité";
        priorite.type = "texte";
        priorite.feminin = true;
        priorite.valeurs = {"basse", "haute"};
        priorite.depart = "basse";
        VERIFIER(ajouter_champ(dossier.path(), "tâche", priorite, &g).isEmpty());
        VERIFIER(lire().contains("    une priorité (« basse » ou « haute »), « basse » au départ.\n"));
        priorite.nom = "urgence";
        priorite.valeurs = {"basse"};
        VERIFIER(ajouter_champ(dossier.path(), "tâche", priorite, &g).startsWith("Au moins deux valeurs permises"));
        priorite.valeurs = {"basse", "basse"};
        VERIFIER(ajouter_champ(dossier.path(), "tâche", priorite, &g) == "« basse » est déjà dans la liste.");
        priorite.valeurs = {"basse", "haute"};
        priorite.depart = "moyenne";
        VERIFIER(ajouter_champ(dossier.path(), "tâche", priorite, &g).contains("la valeur de départ doit en être une"));
        priorite.depart.clear();
        priorite.type = "nombre";
        VERIFIER(ajouter_champ(dossier.path(), "tâche", priorite, &g).startsWith("Des valeurs permises ne vont qu'à"));
    }

    // Contenu de la base (§ 5 quinquies) : les objets, leurs valeurs écrites comme GrymoiR, liens, corbeille
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        Contenu c;
        VERIFIER(lire_contenu(base_du_programme(prog), "compositeur", {}, false, &c).startsWith("Pas encore de base « p.grymd »"));
        const QString source =
            "Un genre, conservé, a : un nom (texte), unique.\n"
            "Un compositeur, conservé, a :\n    un nom (texte), unique,\n    une naissance (date),\n"
            "    un cachet (nombre), facultatif,\n    un vivant (vrai ou faux),\n    un état (« actif » ou « retiré »),\n"
            "    des genres (genre),\n    un maître (compositeur), facultatif.\n"
            "Le g vaut un nouveau genre :\n    Le nom vaut « baroque ».\nConserver g.\n"
            "Le b vaut un nouveau compositeur :\n    Le nom vaut « Bach ».\n    La naissance vaut 31.03.1685.\n"
            "    Le cachet vaut -12,50.\n    Le vivant vaut faux.\n    L'état vaut « retiré ».\nConserver b.\n"
            "Les genres de b gagnent g.\n"
            "Le w vaut un nouveau compositeur :\n    Le nom vaut « Wagner ».\n    La naissance vaut 22.05.1813.\n"
            "    Le vivant vaut faux.\n    L'état vaut « actif ».\n    Le maître vaut b.\nConserver w.\n"
            "Supprimer w.\n";
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(source.toUtf8());
        f.close();
        const QByteArray src = source.toUtf8(), base = base_du_programme(prog).toUtf8();
        Portee *po = portee_creer();
        Programme pr = {};
        Diagnostic d = {};
        VERIFIER(analyser(src.constData(), (size_t)src.size(), po, 0, &pr, &d));
        if (d.message) std::fprintf(stderr, "%s\n", d.message);
        Module *mo = compiler(&pr, &d);
        Machine *m = machine_creer();
        machine_base(m, base.constData());
        Chaine so = {};
        machine_executer(m, mo, &so, &d);
        if (d.message) std::fprintf(stderr, "%s\n", d.message);
        free(so.d);
        machine_detruire(m);
        module_detruire(mo);
        programme_liberer(&pr);
        portee_detruire(po);
        const auto schema = lire_schema(dossier.path());
        VERIFIER(lire_contenu(base_du_programme(prog), "compositeur", schema, false, &c).isEmpty());
        VERIFIER(c.colonnes == QStringList({"N°", "Nom", "Naissance", "Cachet", "Vivant", "État", "Maître", "Genres (nombre)"}));
        VERIFIER(c.lignes.size() == 1 && c.dans_la_corbeille == 1);
        VERIFIER(c.lignes.value(0).mid(1) == QStringList({"Bach", "31.03.1685", QString::fromUtf8("−12,50"), "faux", "retiré", "", "1"}));
        VERIFIER(lire_contenu(base_du_programme(prog), "compositeur", schema, true, &c).isEmpty());
        VERIFIER(c.lignes.size() == 2 && c.lignes.value(1).value(1) == "Wagner" && c.lignes.value(1).value(6) == "Bach");
        VERIFIER(c.lignes.value(1).last() == "supprimé" && c.colonnes.last() == "Corbeille");
        VERIFIER(lire_contenu(base_du_programme(prog), "inconnue", schema, false, &c).contains("n'est pas une entité"));
    }

    // Contenu de la base, format 2 (docs/vm.md, § 8) : la taille d'un fichier se lit dans grym_fichier
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym"), doc = dossier.filePath("doc.txt");
        {
            QFile f(doc);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("douze octets");
        }
        const QString source = "Une partition, conservée, a : un titre (texte), unique, un scan (fichier).\n"
                               "La p vaut une nouvelle partition :\n    Le titre vaut « Toccata ».\n"
                               "    Le scan vaut le fichier « " + doc + " ».\nConserver p.\n";
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(source.toUtf8());
        f.close();
        const QByteArray src = source.toUtf8(), base = base_du_programme(prog).toUtf8();
        Portee *po = portee_creer();
        Programme pr = {};
        Diagnostic d = {};
        VERIFIER(analyser(src.constData(), (size_t)src.size(), po, 0, &pr, &d));
        Module *mo = compiler(&pr, &d);
        Machine *m = machine_creer();
        machine_base(m, base.constData());
        Chaine so = {};
        VERIFIER(machine_executer(m, mo, &so, &d));
        free(so.d);
        machine_detruire(m);
        module_detruire(mo);
        programme_liberer(&pr);
        portee_detruire(po);
        Contenu c;
        VERIFIER(lire_contenu(base_du_programme(prog), "partition", lire_schema(dossier.path()), false, &c).isEmpty());
        VERIFIER(c.lignes.size() == 1 && c.lignes.value(0).value(2) == "doc.txt (12 octets)");
    }

    // Importer un tableau, sauvegarder et restaurer la base (§ 5 sexies)
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QByteArray &octets) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(octets);
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        auto lancer = [&](const QString &nom) {   // le programme, dans la machine, avec sa base
            const QByteArray src = lire(nom).toUtf8(), base = base_du_programme(dossier.filePath(nom)).toUtf8();
            const QByteArray dir = dossier.path().toUtf8();
            Portee *po = portee_creer();
            Programme pr = {};
            Diagnostic d = {};
            QString r;
            const QString ici = QDir::currentPath();
            QDir::setCurrent(dossier.path());   // le tableau se lit depuis le dossier du programme
            if (analyser(src.constData(), (size_t)src.size(), po, 0, &pr, &d)) {
                Module *mo = compiler(&pr, &d);
                Machine *m = machine_creer();
                machine_base(m, base.constData());
                Chaine so = {};
                machine_executer(m, mo, &so, &d);
                r = QString::fromUtf8(so.d ? so.d : "");
                free(so.d);
                machine_detruire(m);
                module_detruire(mo);
            }
            if (d.message) r += QString("ERREUR %1").arg(QString::fromUtf8(d.message));
            QDir::setCurrent(ici);
            programme_liberer(&pr);
            portee_detruire(po);
            return r;
        };
        // les titres : séparateur deviné, marque d'ordre, guillemets
        QString e;
        ecrire("a.csv", "\xEF\xBB\xBFTitre;\"Ann\xC3\xA9""e; de \"\"cr\xC3\xA9""ation\"\"\";Genre\r\nx;1;y\r\n");
        VERIFIER(titres_csv(dossier.filePath("a.csv"), &e) == QStringList({"Titre", "Année; de \"création\"", "Genre"}));
        ecrire("b.csv", "Titre,Compositeur\tx\n");
        VERIFIER(titres_csv(dossier.filePath("b.csv"), &e) == QStringList({"Titre", "Compositeur\tx"}));
        ecrire("c.csv", "\n\n");
        VERIFIER(titres_csv(dossier.filePath("c.csv"), &e).isEmpty() && e.startsWith("Le tableau est vide"));
        VERIFIER(colonne_pour("année", {"Titre", "ANNEE"}) == "ANNEE" && colonne_pour("genre", {"Titre"}).isEmpty());

        ecrire("o.csv", "Titre;Compositeur;Année;Genre\nMesse;Bach;1724;sacré\nRequiem;;;profane\n");
        ecrire("p.grym", "Un compositeur, conservé, a :\n    un nom (texte), unique.\n"
                         "Une œuvre, conservée, a :\n    un titre (texte), unique,\n    un compositeur (compositeur), facultatif,\n"
                         "    une année (année), facultative,\n    un genre (« sacré » ou « profane »),\n    des interprètes (compositeur).\n"
                         "Si le nombre de compositeurs conservés = 0 :\n    Le c vaut un nouveau compositeur :\n"
                         "        Le nom vaut « Bach ».\n    Conserver c.\n"
                         "Afficher le nombre d'œuvres conservées.\n");
        const auto schema = lire_schema(dossier.path());
        QStringList noms;
        for (const auto &c : champs_importables("œuvre", schema)) noms << c.nom;
        VERIFIER(noms == QStringList({"titre", "compositeur", "année", "genre"}));   // « plusieurs » écarté
        QMap<QString, QString> col = {{"titre", "Titre"}, {"compositeur", "Compositeur"}, {"année", "Année"}};
        VERIFIER(code_importation("œuvre", schema, "o.csv", col, &e).isEmpty() && e == "« genre » est obligatoire : choisis sa colonne.");
        col["genre"] = "Genre";
        e.clear();
        const QString code = code_importation("œuvre", schema, "o.csv", col, &e);
        VERIFIER(e.isEmpty());
        VERIFIER(code == "Remarque : importé de « o.csv » par l'atelier, tant que la base n'a aucune œuvre.\n"
                         "Si le nombre d'œuvres conservées = 0 :\n"
                         "    Pour chaque rangée du tableau « o.csv » :\n"
                         "        L'importé vaut une nouvelle œuvre :\n"
                         "            Le titre vaut la colonne « Titre » de la rangée.\n"
                         "            Le genre vaut la colonne « Genre » de la rangée.\n"
                         "        Si la colonne « Compositeur » de la rangée est présente :\n"
                         "            Le compositeur de l'importé devient le compositeur conservé dont le nom est la colonne « Compositeur » de la rangée.\n"
                         "        Si la colonne « Année » de la rangée est présente :\n"
                         "            L'année de l'importé devient la colonne « Année » de la rangée en année.\n"
                         "        Conserver l'importé.\n");
        Geste g;
        VERIFIER(ajouter_importation(dossier.path(), dossier.filePath("p.grym"), code, &g).isEmpty());
        VERIFIER(lire("p.grym").endsWith("    Conserver c.\n" + code + "\nAfficher le nombre d'œuvres conservées.\n"));
        VERIFIER(lancer("p.grym") == "2\n");
        VERIFIER(lancer("p.grym") == "2\n");   // la garde : pas de doublons au second lancement
        Contenu ct;
        VERIFIER(lire_contenu(base_du_programme(dossier.filePath("p.grym")), "œuvre", schema, false, &ct).isEmpty());
        VERIFIER(ct.lignes.size() == 2 && ct.lignes[0].mid(1, 4) == QStringList({"Messe", "Bach", "1724", "sacré"}));
        VERIFIER(ct.lignes[1].mid(1, 4) == QStringList({"Requiem", "", "", "profane"}));
        annuler_geste(g);
        // avec un écran : avant le premier « Ouvrir » de premier niveau (un projet à part)
        QDir(dossier.path()).mkdir("ecran");
        ecrire("ecran/e.grym", "Une œuvre, conservée, a : un titre (texte), unique.\n"
                         "L'écran des œuvres montre :\n    la liste des œuvres conservées,\n    un bouton « Fermer ».\n"
                         "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
                         "Ouvrir l'écran des œuvres.\n");
        const QString c2 = code_importation("œuvre", lire_schema(dossier.filePath("ecran")), "o.csv", {{"titre", "Titre"}}, &e);
        VERIFIER(!c2.isEmpty() && ajouter_importation(dossier.filePath("ecran"), dossier.filePath("ecran/e.grym"), c2, &g).isEmpty());
        VERIFIER(ajouter_importation(dossier.filePath("ecran"), dossier.filePath("ecran/e.grym"), "", &g) == "Rien à importer.");
        VERIFIER(lire("ecran/e.grym").endsWith("    Fermer l'écran.\n" + c2 + "\nOuvrir l'écran des œuvres.\n"));

        // sauvegarder, changer la base, restaurer
        const QString base = base_du_programme(dossier.filePath("p.grym")), sauvegardes = dossier.filePath("Sauvegardes");
        QString copie, avant;
        VERIFIER(sauvegarder_base(base, sauvegardes, &copie).isEmpty() && QFileInfo::exists(copie));
        VERIFIER(QFileInfo(copie).fileName().startsWith("p 2") && copie.endsWith(".grymd"));
        QString copie2;
        VERIFIER(sauvegarder_base(base, sauvegardes, &copie2).isEmpty() && copie2 != copie);   // jamais d'écrasement
        ecrire("p.grym", lire("p.grym").replace("Afficher le nombre", "Le n vaut une nouvelle œuvre :\n    Le titre vaut « Messie ».\n"
                                                                      "    Le genre vaut « sacré ».\nConserver n.\nAfficher le nombre").toUtf8());
        VERIFIER(lancer("p.grym") == "3\n");
        VERIFIER(restaurer_base(copie, base, sauvegardes, &avant).isEmpty() && QFileInfo::exists(avant));
        VERIFIER(lire_contenu(base, "œuvre", schema, false, &ct).isEmpty() && ct.lignes.size() == 2);
        VERIFIER(restaurer_base(avant, base, sauvegardes, &copie2).isEmpty());   // et retour en arrière
        VERIFIER(lire_contenu(base, "œuvre", schema, false, &ct).isEmpty() && ct.lignes.size() == 3);
        VERIFIER(restaurer_base(dossier.filePath("o.csv"), base, sauvegardes, &avant) == "« o.csv » n'est pas une base GrymoiR.");
        VERIFIER(restaurer_base(base, base, sauvegardes, &avant).startsWith("C'est la base en service"));
        VERIFIER(sauvegarder_base(dossier.filePath("rien.grymd"), sauvegardes, &copie).startsWith("Pas encore de base"));
    }

    // A2-c : l'aperçu de la migration ; il ne crée ni ne change la base
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        auto ecrire = [&](const QString &t) {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(t.toUtf8());
        };
        const QString v1 = "Un compositeur, conservé, a : un nom (texte), unique.\n"
                           "Si le nombre de compositeurs conservés = 0 :\n    Le c vaut un nouveau compositeur :\n"
                           "        Le nom vaut « Bach ».\n    Conserver c.\n";
        ecrire(v1);
        bool refusee = false;
        VERIFIER(apercu_migration(prog, &refusee) == "La base n'existe pas encore : le premier lancement la créera, avec 1 table.");
        VERIFIER(!refusee && !QFileInfo::exists(dossier.filePath("p.grymd")));
        {   // un vrai lancement crée la base et y range Bach
            const QByteArray src = v1.toUtf8(), base = dossier.filePath("p.grymd").toUtf8();
            Portee *po = portee_creer();
            Programme pr = {};
            Diagnostic d = {};
            analyser(src.constData(), (size_t)src.size(), po, 0, &pr, &d);
            Module *mo = compiler(&pr, &d);
            Machine *m = machine_creer();
            machine_base(m, base.constData());
            Chaine so = {};
            machine_executer(m, mo, &so, &d);
            free(so.d);
            machine_detruire(m);
            module_detruire(mo);
            programme_liberer(&pr);
            portee_detruire(po);
        }
        VERIFIER(apercu_migration(prog, &refusee) == "La base est à jour : rien ne changera.");
        ecrire(QString(v1).replace("unique.", "unique, un pays (texte), « Suisse » au départ."));
        VERIFIER(apercu_migration(prog, &refusee) == "« compositeur » : champ « pays » ajouté ; 1 compositeur reçoit « Suisse ».");
        ecrire(QString(v1).replace("unique.", "unique, un âge (nombre)."));
        VERIFIER(apercu_migration(prog, &refusee).startsWith("« âge » est nouveau, et 1 compositeur est déjà conservé") && refusee);
        ecrire(v1);
        VERIFIER(apercu_migration(prog, &refusee) == "La base est à jour : rien ne changera." && !refusee);
    }

    // Écrans (§ 22) dans la fenêtre d'exécution : la liste, le double-clic, les boutons, la fermeture
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("e.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un compositeur, conservé, a : un nom (texte), unique, une naissance (date), facultative.\n"
                "Si le nombre de compositeurs conservés = 0 :\n"
                "    Le c vaut un nouveau compositeur :\n        Le nom vaut « Liszt ».\n    Conserver c.\n"
                "    Le d vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n        La naissance vaut 31.03.1685.\n"
                "    Conserver d.\n"
                "L'écran des compositeurs montre :\n    le texte « Choisis. »,\n"
                "    la liste des compositeurs conservés, par nom,\n    un bouton « Échouer »,\n    un bouton « Fermer ».\n"
                "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Afficher « choisi » puis nom du compositeur.\n"
                "Quand on clique sur « Échouer » dans l'écran des compositeurs :\n    Afficher 1 ÷ 0.\n"
                "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
                "Ouvrir l'écran des compositeurs.\nAfficher « après ».\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer montre;
        montre.start();
        auto attendre = [&](const std::function<bool()> &cond) {
            while (montre.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto table = [&]() { return e.findChild<QTableWidget *>(); };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t) return b;
            return nullptr;
        };
        VERIFIER(attendre([&] { return table() && table()->rowCount() == 2 && table()->isEnabled() && table()->window()->isEnabled()
                                       && bouton("Fermer") && bouton("Fermer")->isEnabled() && bouton("Fermer")->isVisible(); }));
        VERIFIER(e.windowTitle() == "Compositeurs");
        VERIFIER(table()->item(0, 0)->text() == "Bach" && table()->item(0, 1)->text() == "31.03.1685" && table()->item(1, 1)->text().isEmpty());
        emit table()->cellActivated(0, 0);   // double-clic sur Bach
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("choisi Bach") && bouton("Échouer")->isEnabled(); }));
        bouton("Échouer")->click();
        QLabel *erreur = nullptr;
        VERIFIER(attendre([&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == "Division par zéro." && l->isVisible()) erreur = l;
            return erreur && bouton("Fermer")->isEnabled();
        }));
        bouton("Fermer")->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("après") && !table(); }));
        e.close();
    }
    // 3.148 : en allemand, une erreur de programmation s'affiche enveloppée dans la fenêtre (l'écran, puis la fin) ;
    // un message de la machine traduit, non
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("de.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'application parle français et allemand.\nPasser l'application en allemand.\n"
                "L'écran x montre :\n    un bouton « Teilen »,\n    un bouton « Lesen »,\n    un bouton « Ende ».\n"
                "Quand on clique sur « Teilen » dans l'écran x :\n    Afficher 1 ÷ 0.\n"
                "Quand on clique sur « Lesen » dans l'écran x :\n    Afficher « abc » en nombre.\n"
                "Quand on clique sur « Ende » dans l'écran x :\n    Fermer l'écran.\n"
                "Ouvrir l'écran x.\nAfficher 1 ÷ 0.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer montre;
        montre.start();
        auto attendre = [&](const std::function<bool()> &cond) {
            while (montre.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t) return b;
            return nullptr;
        };
        auto etiquette = [&](const QString &t) {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == t && l->isVisible()) return true;
            return false;
        };
        VERIFIER(attendre([&] { return bouton("Teilen") && bouton("Teilen")->isEnabled(); }));
        bouton("Teilen")->click();
        VERIFIER(attendre([&] { return etiquette(QString::fromUtf8("Fehler im Programm (Meldung für den Entwickler): Division par zéro."))
                                       && bouton("Lesen")->isEnabled(); }));
        bouton("Lesen")->click();
        VERIFIER(attendre([&] { return etiquette(QString::fromUtf8("„abc“ ist keine Zahl.")) && bouton("Ende")->isEnabled(); }));
        bouton("Ende")->click();
        VERIFIER(attendre([&] {
            return e.findChild<QTextBrowser *>()->toPlainText().contains(
                QString::fromUtf8("Fehler im Programm (Meldung für den Entwickler): Division par zéro."));
        }));
        e.close();
    }

    // T3 : l'apparence (grammaire, § 22.5) à l'exécution : l'accent du programme, le logo grand sur l'écran du
    // dessous, petit sur celui qui s'ouvre par-dessus, et en icône de la fenêtre
    {
        QTemporaryDir dossier;
        QImage image(20, 40, QImage::Format_ARGB32);
        image.fill(Qt::darkGreen);
        image.save(dossier.filePath("logo.png"));
        const QString prog = dossier.filePath("ap.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Les écrans ont la couleur verte et le logo « logo.png ».\n"
                "L'écran d'accueil montre :\n    un bouton « Suite »,\n    un bouton « Fermer ».\n"
                "L'écran de suite montre :\n    un bouton « Retour ».\n"
                "Quand on clique sur « Suite » dans l'écran d'accueil :\n    Ouvrir l'écran de suite.\n"
                "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                "Quand on clique sur « Retour » dans l'écran de suite :\n    Fermer l'écran.\n"
                "Ouvrir l'écran d'accueil.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer montre;
        montre.start();
        auto attendre = [&](const std::function<bool()> &cond) {
            while (montre.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto hauteur_logo = [&]() {   // le logo visible, en pixels logiques
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->isVisible() && !l->pixmap().isNull()) return qRound(l->pixmap().height() / l->pixmap().devicePixelRatio());
            return 0;
        };
        VERIFIER(attendre([&] { return bouton("Suite") && bouton("Suite")->isEnabled(); }));
        VERIFIER(Theme::courant().accent() == "verte");
        VERIFIER(hauteur_logo() == 64 && !e.windowIcon().isNull());
        bouton("Suite")->click();
        VERIFIER(attendre([&] { return bouton("Retour") && bouton("Retour")->isEnabled(); }));
        VERIFIER(hauteur_logo() == 24);
        bouton("Retour")->click();
        VERIFIER(attendre([&] { return bouton("Fermer") && bouton("Fermer")->isEnabled(); }));
        bouton("Fermer")->click();
        attendre([&] { return !bouton("Fermer"); });
        e.close();
        Theme::courant().appliquer(Theme::Clair, "bleue");   // l'accent revient pour les essais suivants

        // l'aperçu lit la même apparence : couleur, logo, écran d'accueil
        const QVector<EcranLu> lus = lire_ecrans(dossier.path());
        VERIFIER(lus.size() == 2);
        for (const EcranLu &x : lus) {
            VERIFIER(x.couleur == 1 && x.logo == QFileInfo(dossier.filePath("logo.png")).absoluteFilePath());
            VERIFIER(x.accueil == (x.nom == "d'accueil"));
        }
        OngletEcrans o;
        o.montrer(dossier.path());
        o.choisir_ecran("d'accueil");
        QLabel *l = nullptr;
        for (QLabel *x : o.findChildren<QLabel *>()) if (!x->pixmap().isNull()) l = x;
        VERIFIER(l && qRound(l->pixmap().height() / l->pixmap().devicePixelRatio()) == 64);
        bool accent_de_l_apercu = false;   // l'aperçu seul prend la feuille verte ; l'atelier garde le bleu
        const QString verte = Theme::courant().feuille(Theme::courant().mode(), "verte");
        for (QWidget *w : o.findChildren<QWidget *>()) if (w->styleSheet() == verte) accent_de_l_apercu = true;
        VERIFIER(accent_de_l_apercu && Theme::courant().accent() == "bleue");
    }

    // « Les écrans sont sombres. » (3.85) dans l'onglet Écrans (atelier 1.46) : l'aperçu passe en sombre, l'atelier garde
    // son mode ; avec une couleur nommée, puis avec le jaune de Le Clap, qui ne se lit que sur le fond sombre (3.88)
    {
        Theme::courant().appliquer(Theme::Clair, "bleue");
        const char *const TETES[] = { "Les écrans ont la couleur violette.\nLes écrans sont sombres.\n",
                                      "Les écrans sont sombres.\nLes écrans ont la couleur « #E5B12E ».\n" };
        for (int q = 0; q < 2; q++) {
            QTemporaryDir dossier;
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(TETES[q]) + "L'écran a montre :\n    un bouton « OK ».\n"
                    "Quand on clique sur « OK » dans l'écran a :\n    Fermer l'écran.\nOuvrir l'écran a.\n");
            f.close();
            QStringList problemes;
            const QVector<EcranLu> lus = lire_ecrans(dossier.path(), &problemes);
            VERIFIER(problemes.isEmpty() && lus.size() == 1 && lus.value(0).sombre);
            OngletEcrans o;
            o.montrer(dossier.path());
            o.choisir_ecran("a");
            const QString fond_atelier = Theme::courant().hex("fond");   // le fond clair de l'atelier, qui ne change pas
            bool sombre = false, jaune = false;
            const QString violette = Theme::courant().feuille(Theme::Sombre, "violette");
            for (QWidget *w : o.findChildren<QWidget *>()) {
                if (q == 0 && w->styleSheet() == violette) sombre = true;
                if (q == 1 && w->styleSheet().contains("#1B1613", Qt::CaseInsensitive)
                    && w->styleSheet().contains("#E5B12E", Qt::CaseInsensitive)) sombre = jaune = true;
            }
            VERIFIER(sombre && (q == 0 || jaune));
            VERIFIER(Theme::courant().mode() == Theme::Clair && Theme::courant().hex("fond") == fond_atelier);
        }
    }

    // Les parties dans l'onglet Écrans (2.56) : la partie n'est pas un écran de la liste ; un écran qui en pose une se modifie
    // dans le code : un geste de l'aperçu y est refusé, avec un mot
    {
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("La partie « tête » montre :\n    le texte « Cabinet ».\n"
                "L'écran a montre :\n    la partie « tête »,\n    un bouton « OK ».\n"
                "L'écran b montre :\n    un bouton « OK ».\n"
                "Quand on clique sur « OK » dans l'écran a :\n    Fermer l'écran.\n"
                "Quand on clique sur « OK » dans l'écran b :\n    Fermer l'écran.\nOuvrir l'écran a.\n");
        f.close();
        const QVector<EcranLu> lus = lire_ecrans(dossier.path());
        VERIFIER(lus.size() == 2);
        for (const EcranLu &x : lus) VERIFIER(x.avec_partie == (x.nom == "a"));
        OngletEcrans o;
        o.montrer(dossier.path());
        int gestes = 0;
        QObject::connect(&o, &OngletEcrans::geste, &o, [&](const std::function<QString(Geste *)> &) { gestes++; });
        o.choisir_ecran("a");
        o.proposer([](Geste *) { return QString(); });
        VERIFIER(gestes == 0 && !o.dernier_refus.isEmpty());
        o.choisir_ecran("b");
        o.proposer([](Geste *) { return QString(); });
        VERIFIER(gestes == 1);
    }

    // A3-b dans la fenêtre : une zone, sa valeur de départ, sa validation, la liste qui suit, la ligne choisie
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("z.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un compositeur, conservé, a : un nom (texte), unique, un pays (texte).\n"
                "Pour remplir un nom et un pays :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut nom.\n"
                "        Le pays vaut pays.\n    Conserver c.\n"
                "Si le nombre de compositeurs conservés = 0 :\n    Remplir « Bach » et « Allemagne ».\n"
                "    Remplir « Chopin » et « Pologne ».\n    Remplir « Schumann » et « Allemagne ».\n"
                "L'écran de recherche montre :\n    un pays (texte), « Allemagne » au départ,\n"
                "    une case vivants (vrai ou faux), facultative,\n"
                "    la liste des compositeurs conservés dont le pays est le pays de l'écran, par nom,\n"
                "    un bouton « Supprimer »,\n    un bouton « Fermer ».\n"
                "Quand on clique sur « Supprimer » dans l'écran de recherche :\n"
                "    Si le compositeur choisi de l'écran est présent, supprimer le compositeur choisi de l'écran.\n"
                "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n"
                "Ouvrir l'écran de recherche.\nAfficher le nombre de compositeurs conservés.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto table = [&]() { return e.findChild<QTableWidget *>(); };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t) return b;
            return nullptr;
        };
        QLineEdit *pays = nullptr;
        VERIFIER(attendre([&] {
            for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->text() == "Allemagne") pays = l;
            return pays && table() && table()->rowCount() == 2 && bouton("Supprimer") && bouton("Supprimer")->isEnabled();
        }));
        VERIFIER(e.findChild<QCheckBox *>() != nullptr);   // la zone (vrai ou faux) : une case à cocher
        pays->setText("Pologne");   // taper, puis quitter la zone : un changement
        pays->setModified(true);
        emit pays->editingFinished();
        VERIFIER(attendre([&] { return table()->rowCount() == 1 && table()->item(0, 0)->text() == "Chopin"
                                       && bouton("Supprimer")->isEnabled(); }));
        table()->selectRow(0);
        bouton("Supprimer")->click();   // la ligne choisie part avec l'événement
        VERIFIER(attendre([&] { return table()->rowCount() == 0 && bouton("Fermer")->isEnabled(); }));
        bouton("Fermer")->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("2"); }));
        e.close();
    }

    // A3-c dans la fenêtre : la fiche d'une ligne, le lien vers une autre fiche par-dessus, puis le retour
    {
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("f.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un compositeur, conservé, a : un nom (texte), unique.\n"
                "Une œuvre, conservée, a : un titre (texte), unique, un compositeur (compositeur).\n"
                "Si le nombre d'œuvres conservées = 0 :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n"
                "    Conserver c.\n    Le o vaut une nouvelle œuvre :\n        Le titre vaut « Messe ».\n"
                "        Le compositeur vaut c.\n    Conserver o.\n"
                "L'écran des œuvres montre :\n    la liste des œuvres conservées, par titre,\n    un bouton « Fermer ».\n"
                "Quand on choisit une œuvre dans l'écran des œuvres :\n    Ouvrir la fiche de l'œuvre.\n"
                "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
                "Ouvrir l'écran des œuvres.\nAfficher « fin ».\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 10000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == t && b->isVisible()) return b;
            return nullptr;
        };
        auto table = [&]() -> QTableWidget * {
            for (QTableWidget *t : e.findChildren<QTableWidget *>()) if (t->isVisible()) return t;
            return nullptr;
        };
        VERIFIER(attendre([&] { return table() && table()->rowCount() == 1 && bouton("Fermer") && bouton("Fermer")->isEnabled(); }));
        emit table()->cellActivated(0, 0);
        VERIFIER(attendre([&] { return e.windowTitle() == "Messe" && bouton("Compositeur : Bach")
                                       && bouton("Compositeur : Bach")->isEnabled() && !table(); }));
        bouton("Compositeur : Bach")->click();   // la fiche du lien, par-dessus
        VERIFIER(attendre([&] { return e.windowTitle() == "Bach" && !bouton("Compositeur : Bach") && bouton("Fermer")
                                       && bouton("Fermer")->isEnabled(); }));
        bouton("Fermer")->click();   // retour à la fiche de la Messe
        VERIFIER(attendre([&] { return e.windowTitle() == "Messe" && bouton("Compositeur : Bach")
                                       && bouton("Compositeur : Bach")->isEnabled(); }));
        bouton("Fermer")->click();   // retour à la liste
        VERIFIER(attendre([&] { return e.windowTitle() == "Œuvres" && table() && bouton("Fermer") && bouton("Fermer")->isEnabled(); }));
        bouton("Fermer")->click();
        VERIFIER(attendre([&] { return e.findChild<QTextBrowser *>()->toPlainText().contains("fin"); }));
        e.close();
    }

    // A4-a : l'onglet « Écrans » : lecture, aperçu sans données, choix d'un élément, propriétés, événements
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        ecrire("donnees.grym", "Un compositeur, conservé, a : un nom (texte), unique, une photo (image), facultative.\n"
                               "Une œuvre, conservée, a : un titre (texte), unique, un compositeur (compositeur).\n");
        ecrire("prog.grym", "Utiliser « donnees ».\n"
                            "L'écran des œuvres, « Catalogue », montre :\n    un pays (texte), « Suisse » au départ,\n"
                            "    côte à côte :\n        la liste des compositeurs conservés, par nom,\n"
                            "        la liste des œuvres conservées, par titre décroissant, avec le titre et le nom du compositeur,\n"
                            "    un bouton « Fermer ».\n"
                            "Quand on choisit une œuvre dans l'écran des œuvres :\n    Ouvrir la fiche de l'œuvre.\n"
                            "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
                            "L'écran d'accueil montre :\n    le texte « Bonjour »,\n    un bouton « OK ».\n"
                            "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                            "Ouvrir l'écran d'accueil.\n");
        const QVector<EcranLu> e = lire_ecrans(dossier.path());
        VERIFIER(e.size() == 2 && e[0].nom == "des œuvres" && e[0].titre == "Catalogue" && e[1].titre == "Accueil");
        VERIFIER(e[0].ligne == 2 && e[0].fichier.endsWith("prog.grym"));
        const auto &el = e[0].elements;   // zone, côte à côte, liste, liste, fin, bouton
        VERIFIER(el.size() == 6 && el[0].sorte == ELEMENT_ZONE && el[1].sorte == ELEMENT_COTE_A_COTE && el[4].sorte == ELEMENT_FIN_DE_BLOC);
        VERIFIER(el[0].texte == "pays" && el[0].type == "texte" && el[0].depart == "Suisse");
        VERIFIER(el[2].colonnes == QStringList({"Nom"}));   // la photo (image) n'est pas une colonne par défaut
        VERIFIER(el[3].colonnes == QStringList({"Titre", "Nom du compositeur"}) && el[3].tri == "titre" && el[3].decroissant);
        VERIFIER(el[3].evenement_ligne == 8 && el[2].evenement_ligne == 0 && el[5].evenement_ligne == 10);
        VERIFIER(el[5].ecrit == "un bouton « Fermer »");
        OngletEcrans o;
        o.show();
        o.montrer(dossier.path());
        VERIFIER(o.proprietes().contains("Titre") && o.proprietes().contains("Catalogue"));   // l'écran lui-même
        auto *t = qobject_cast<QTableWidget *>(o.controle(3));
        VERIFIER(t && t->rowCount() == 2 && t->item(0, 0)->text() == "…");   // la structure, pas les données
        auto cliquer = [&](QWidget *w) {
            QMouseEvent p(QEvent::MouseButtonPress, QPointF(2, 2), w->mapToGlobal(QPointF(2, 2)), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &p);
        };
        auto *b = qobject_cast<QPushButton *>(o.controle(5));
        int clics = 0;
        QObject::connect(b, &QPushButton::clicked, [&] { clics++; });
        cliquer(b);   // choisir le bouton dans l'aperçu : il ne s'enfonce pas
        VERIFIER(clics == 0 && o.proprietes().contains("Libellé") && o.proprietes().contains("Fermer")
                 && o.proprietes().contains("prog.grym, ligne 10"));
        QString fichier_ouvert;
        int ligne_ouverte = 0;
        QObject::connect(&o, &OngletEcrans::ouvrir, [&](const QString &f, int l) { fichier_ouvert = f; ligne_ouverte = l; });
        for (QPushButton *x : o.findChildren<QPushButton *>()) if (x->text() == "Voir l'événement") x->click();
        VERIFIER(ligne_ouverte == 10 && fichier_ouvert.endsWith("prog.grym"));
        cliquer(t->viewport());
        VERIFIER(o.proprietes().contains("Nom du compositeur") && o.proprietes().contains("titre, décroissant"));
        cliquer(o.controle(0));
        VERIFIER(o.proprietes().contains("Zone de saisie") && o.proprietes().contains("Suisse"));
        o.choisir_ecran("d'accueil");
        VERIFIER(o.proprietes().contains("Accueil"));
    }

    // A4-b : écran généré pour une entité, écran d'accueil, écran vide, phrase finale
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        const QString debut = "Un compositeur, conservé, a : un nom (texte), unique.\n"
                              "Une œuvre, conservée, a : un titre (texte), unique, un compositeur (compositeur).\n"
                              "Afficher « début ».\n";
        ecrire("p.grym", debut);
        const QString p = dossier.filePath("p.grym");
        Geste g;
        VERIFIER(generer_ecran(dossier.path(), p, "œuvre", &g).isEmpty());
        const QString t = lire("p.grym");
        VERIFIER(t.contains("L'écran des œuvres montre :\n    la liste des œuvres conservées, par titre,\n"));
        VERIFIER(t.contains("Quand on choisit une œuvre dans l'écran des œuvres :\n    Ouvrir la fiche de l'œuvre.\n"));
        VERIFIER(t.contains("    Le nouveau vaut une nouvelle œuvre saisie.\n"));
        VERIFIER(t.contains("    Si l'œuvre choisie de l'écran est présente, supprimer l'œuvre choisie de l'écran.\n"));
        VERIFIER(t.contains("L'écran d'accueil montre :\n    un bouton « Œuvres »,\n    un bouton « Fermer ».\n"));
        VERIFIER(t.endsWith("Ouvrir l'écran des œuvres.\nAfficher « début ».\n"));   // avant la première phrase exécutable
        VERIFIER(analyser_source(t, false, p).message.isEmpty());
        // la deuxième : l'accueil reçoit son bouton, avant « Fermer »
        VERIFIER(generer_ecran(dossier.path(), p, "compositeur", &g).isEmpty());
        const QString t2 = lire("p.grym");
        VERIFIER(t2.contains("L'écran d'accueil montre :\n    un bouton « Œuvres »,\n    un bouton « Compositeurs »,\n"
                             "    un bouton « Fermer ».\n"));
        VERIFIER(t2.contains("Quand on choisit un compositeur dans l'écran des compositeurs :\n    Ouvrir la fiche du compositeur.\n"));
        VERIFIER(t2.contains("Quand on clique sur « Compositeurs » dans l'écran d'accueil :\n    Ouvrir l'écran des compositeurs.\n"));
        VERIFIER(analyser_source(t2, false, p).message.isEmpty());
        VERIFIER(generer_ecran(dossier.path(), p, "œuvre", &g).contains("existe déjà"));
        annuler_geste(g);   // défait la deuxième : l'accueil perd son bouton
        VERIFIER(lire("p.grym") == t);
        VERIFIER(nouvel_ecran(dossier.path(), p, "de recherche", &g).isEmpty());
        VERIFIER(lire("p.grym").contains("L'écran de recherche montre :\n    un bouton « Fermer ».\n"
                                         "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n"));
        VERIFIER(ajouter_phrase_finale(dossier.path(), p, "Ouvrir l'écran d'accueil.", &g).isEmpty());
        VERIFIER(lire("p.grym").endsWith("Afficher « début ».\nOuvrir l'écran d'accueil.\n"));
        VERIFIER(analyser_source(lire("p.grym"), false, p).message.isEmpty());
        // lu par l'onglet
        const QVector<EcranLu> e = lire_ecrans(dossier.path());
        VERIFIER(e.size() == 3 && e[0].titre == "Œuvres" && e[1].titre == "Accueil" && e[2].titre == "Recherche");
    }

    // A4-c : modifier un écran (titre, ajouter, supprimer, renommer, zone, liste) ; ses événements suivent
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QString &texte) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte.toUtf8());
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("p.grym", "Un compositeur, conservé, a : un nom (texte), unique, une date de naissance (date), facultative.\n"
                         "L'écran des compositeurs montre :\n    la liste des compositeurs conservés, par nom,\n"
                         "    un bouton « Fermer ».\n"
                         "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Ouvrir la fiche du compositeur.\n"
                         "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
                         "Ouvrir l'écran des compositeurs.\n");
        const QString d = dossier.path(), p = dossier.filePath("p.grym"), e = "des compositeurs";
        Geste g;
        VERIFIER(ecran_titre(d, e, "Nos compositeurs", &g).isEmpty());
        VERIFIER(lire("p.grym").contains("L'écran des compositeurs, « Nos compositeurs », montre :\n"));
        ElementNouveau b;
        b.sorte = ELEMENT_BOUTON;
        b.texte = "Imprimer";
        VERIFIER(ecran_ajouter(d, e, b, &g).isEmpty());
        VERIFIER(lire("p.grym").contains("    un bouton « Fermer »,\n    un bouton « Imprimer ».\n"));
        VERIFIER(lire("p.grym").contains("    Fermer l'écran.\nQuand on clique sur « Imprimer » dans l'écran des compositeurs :\n"
                                         "    Remarque : à écrire.\nOuvrir"));
        b.texte = "Exporter";   // renommer : l'événement suit
        VERIFIER(ecran_modifier(d, e, 2, b, &g).isEmpty());
        VERIFIER(lire("p.grym").contains("un bouton « Exporter »") && lire("p.grym").contains("Quand on clique sur « Exporter » dans"));
        VERIFIER(!lire("p.grym").contains("Imprimer"));
        ElementNouveau z;
        z.sorte = ELEMENT_ZONE;
        z.texte = "pays";
        z.type = "texte";
        z.depart = "Suisse";
        VERIFIER(ecran_ajouter(d, e, z, &g).isEmpty());
        VERIFIER(lire("p.grym").contains("    un pays (texte), « Suisse » au départ.\n"));
        ElementNouveau l;   // la liste : colonnes choisies, tri décroissant ; la condition éventuelle reste
        l.sorte = ELEMENT_LISTE;
        l.tri = "nom";
        l.decroissant = true;
        l.colonnes = QStringList({"nom", "date de naissance"});
        VERIFIER(ecran_modifier(d, e, 0, l, &g).isEmpty());
        VERIFIER(lire("p.grym").contains("la liste des compositeurs conservés, par nom décroissant, avec le nom et la date de naissance,\n"));
        const QString avant = lire("p.grym");
        VERIFIER(ecran_supprimer(d, e, 2, &g).isEmpty());   // le bouton « Exporter » et son événement
        VERIFIER(!lire("p.grym").contains("Exporter") && lire("p.grym").contains("un bouton « Fermer »,\n    un pays"));
        annuler_geste(g);
        VERIFIER(lire("p.grym") == avant);
        VERIFIER(ecran_supprimer(d, e, 0, &g).isEmpty());   // la liste, et son « Quand on choisit »
        VERIFIER(!lire("p.grym").contains("Quand on choisit"));
        VERIFIER(analyser_source(lire("p.grym"), false, p).message.isEmpty());
        z.depart = "douze";
        z.type = "nombre";
        VERIFIER(ecran_ajouter(d, e, z, &g).contains("n'est pas une valeur de départ"));
        b.texte = "Fermer";   // un doublon : la réanalyse refuse, rien n'est écrit
        const QString stable = lire("p.grym");
        VERIFIER(ecran_ajouter(d, e, b, &g).startsWith("Geste annulé"));
        VERIFIER(lire("p.grym") == stable);
    }

    // États des éléments d'écran (§ 22.6) : options et conditions écrites, relues, gardées quand on modifie autre chose
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &texte) {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(texte.toUtf8());
        };
        auto lire = [&] {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("L'écran de saisie montre :\n    une remarque (texte), facultative,\n    un bouton « OK ».\n"
               "Quand on clique sur « OK » dans l'écran de saisie :\n    Fermer l'écran.\n");
        const QString d = dossier.path(), e = "de saisie";
        Geste g;
        ElementNouveau z;
        z.sorte = ELEMENT_ZONE;
        z.texte = "remarque";
        z.type = "texte";
        z.feminin = true;
        z.facultatif = true;
        z.plusieurs_lignes = true;
        VERIFIER(ecran_modifier(d, e, 0, z, &g).isEmpty());
        VERIFIER(lire().contains("    une remarque (texte), facultative, sur plusieurs lignes,\n"));
        ElementNouveau b;
        b.sorte = ELEMENT_BOUTON;
        b.texte = "OK";
        b.actif_si = "la remarque de l'écran est présente";
        b.visible_si = "vrai";
        VERIFIER(ecran_modifier(d, e, 1, b, &g).isEmpty());
        VERIFIER(lire().contains("    un bouton « OK », actif si la remarque de l'écran est présente, visible si vrai.\n"));
        auto lus = lire_ecrans(d);
        VERIFIER(lus.size() == 1 && lus[0].elements[1].actif_si == "la remarque de l'écran est présente"
                 && lus[0].elements[1].visible_si == "vrai");
        VERIFIER(lus[0].elements[0].plusieurs_lignes && lus[0].elements[0].feminin && !lus[0].elements[0].lecture_seule);
        // modifier la zone ne touche pas aux conditions du bouton ; la zone garde son genre
        z.plusieurs_lignes = false;
        z.lecture_seule = true;
        z.visible_si = "la remarque de l'écran est absente";
        VERIFIER(ecran_modifier(d, e, 0, z, &g).isEmpty());
        VERIFIER(lire().contains("    une remarque (texte), facultative, en lecture seule, visible si la remarque de l'écran est absente,\n"
                                 "    un bouton « OK », actif si la remarque de l'écran est présente, visible si vrai.\n"));
        // refus : texte fixe actif, liste visible, condition mal écrite (la réanalyse annule tout)
        const QString stable = lire();
        ElementNouveau t;
        t.sorte = ELEMENT_TEXTE;
        t.texte = "Bonjour";
        t.actif_si = "vrai";
        VERIFIER(ecran_ajouter(d, e, t, &g) == "Seuls un bouton ou une zone sont actifs ou non.");
        b.actif_si = "3";   // un nombre n'est pas une condition
        VERIFIER(ecran_modifier(d, e, 1, b, &g).startsWith("Geste annulé"));
        VERIFIER(lire() == stable);
        z.lecture_seule = false;
        z.type = "nombre";
        z.plusieurs_lignes = true;
        VERIFIER(ecran_modifier(d, e, 0, z, &g) == "Seule une zone (texte) s'écrit sur plusieurs lignes.");
    }

    // Groupe titré, valeurs permises d'une zone, boutons radio (§ 22.7)
    {
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &texte) {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(texte.toUtf8());
        };
        auto lire = [&] {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("L'écran de saisie montre :\n    un état (« actif », « suspendu » ou « retiré »), « actif » au départ,\n"
               "    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran de saisie :\n    Fermer l'écran.\n");
        const QString d = dossier.path(), e = "de saisie";
        Geste g;
        auto lus = lire_ecrans(d);
        VERIFIER(lus.size() == 1 && lus[0].elements[0].valeurs == QStringList({"actif", "suspendu", "retiré"}));
        // « Appliquer » sur la zone garde ses valeurs ; le groupe l'entoure, son titre se change
        ElementNouveau z;
        z.sorte = ELEMENT_ZONE;
        z.texte = "état";
        z.type = "texte";
        z.depart = "actif";
        z.valeurs = lus[0].elements[0].valeurs;
        VERIFIER(ecran_modifier(d, e, 0, z, &g).isEmpty());
        VERIFIER(lire().contains("    un état (« actif », « suspendu » ou « retiré »), « actif » au départ,\n"));
        z.valeurs << "actif";
        VERIFIER(ecran_modifier(d, e, 0, z, &g) == "« actif » est déjà dans la liste.");
        z.valeurs = QStringList({"oui", "non"});
        VERIFIER(ecran_modifier(d, e, 0, z, &g).contains("la valeur de départ doit en être une"));
        VERIFIER(ecran_grouper(d, e, 0, "Statut", &g).isEmpty());
        VERIFIER(lire().startsWith("L'écran de saisie montre :\n    le groupe « Statut » :\n        un état (« actif », « suspendu » ou « retiré »), "
                                   "« actif » au départ,\n    un bouton « OK ».\n"));
        lus = lire_ecrans(d);
        VERIFIER(lus[0].elements[0].sorte == ELEMENT_GROUPE && lus[0].elements[0].texte == "Statut");
        ElementNouveau t;
        t.sorte = ELEMENT_GROUPE;
        t.texte = "Situation";
        VERIFIER(ecran_modifier(d, e, 0, t, &g).isEmpty() && lire().contains("    le groupe « Situation » :\n"));
        VERIFIER(ecran_grouper(d, e, 0, "Autre", &g) == "Choisis un élément, pas un bloc.");
        // le dessin : trois boutons radio, un « — » de plus pour une zone facultative ; cinq valeurs : un menu
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "État";
        el[0].type = "texte";
        el[0].choix = QStringList({"actif", "suspendu", "retiré"});
        VueEcran v = dessiner_ecran("Saisie", el);
        VERIFIER(v.zones[0] && v.zones[0]->findChildren<QRadioButton *>().size() == 3);
        delete v.vue;
        el[0].facultatif = true;
        v = dessiner_ecran("Saisie", el);
        VERIFIER(v.zones[0]->findChildren<QRadioButton *>().size() == 4);
        delete v.vue;
        el[0].choix << "a" << "b";
        v = dessiner_ecran("Saisie", el);
        VERIFIER(qobject_cast<QComboBox *>(v.zones[0]) != nullptr);
        delete v.vue;
        // « avec recherche » (2.40) : les propositions sans égard aux majuscules ni aux accents ; le choix remet le nom
        // tel qu'il est écrit, et le menu le prend comme un clic dans sa liste (son rang, le signal « activated »)
        el[0].type = "patient";   // une zone qui désigne un objet conservé
        el[0].facultatif = false;
        el[0].choix = QStringList({"Anne Rochat", "Hélène Rochat", "Louis Bapst"});
        el[0].recherche = true;
        v = dessiner_ecran("Saisie", el);
        auto *menu = qobject_cast<QComboBox *>(v.zones[0]);
        VERIFIER(menu && menu->isEditable() && menu->completer());
        if (menu && menu->completer()) {
            QCompleter *c = menu->completer();
            c->setCompletionPrefix("helene");
            VERIFIER(c->completionCount() == 1 && c->currentCompletion() == QString::fromUtf8("Hélène Rochat"));
            c->setCompletionPrefix("ROCHAT");
            VERIFIER(c->completionCount() == 2);
            c->setCompletionPrefix(QString::fromUtf8("Hél"));
            VERIFIER(c->completionCount() == 1);
            int active = -1;
            QObject::connect(menu, &QComboBox::activated, menu, [&](int i) { active = i; });
            emit c->activated(c->currentIndex());
            VERIFIER(menu->currentText() == QString::fromUtf8("Hélène Rochat") && active == 2);   // la ligne vide en tête
        }
        delete v.vue;
    }

    // L'image (§ 22.8) : ajoutée, relue, dessinée depuis le dossier du programme
    {
        QTemporaryDir dossier;
        VERIFIER(QFile::copy(QString(GRYM_SOURCE) + "/exemples/pixel.png", dossier.filePath("plan.png")));
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        const QString d = dossier.path(), e = "d'accueil";
        Geste g;
        ElementNouveau i;
        i.sorte = ELEMENT_IMAGE;
        i.texte = "plan.png";
        i.visible_si = "vrai";
        VERIFIER(ecran_ajouter(d, e, i, &g).isEmpty());
        QFile r(dossier.filePath("p.grym"));
        VERIFIER(r.open(QIODevice::ReadOnly));
        VERIFIER(QString::fromUtf8(r.readAll()).contains("    un bouton « OK »,\n    l'image « plan.png », visible si vrai.\n"));
        r.close();
        const auto lus = lire_ecrans(d);
        VERIFIER(lus.size() == 1 && lus[0].elements.size() == 2 && lus[0].elements[1].sorte == ELEMENT_IMAGE
                 && lus[0].elements[1].texte == "plan.png" && lus[0].elements[1].visible_si == "vrai");
        i.texte = "absente.png";   // la réanalyse refuse : rien n'est écrit
        VERIFIER(ecran_ajouter(d, e, i, &g).startsWith("Geste annulé"));
        i.texte = "plan.png";
        i.actif_si = "vrai";
        VERIFIER(ecran_ajouter(d, e, i, &g) == "Seuls un bouton ou une zone sont actifs ou non.");
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_IMAGE;
        el[0].texte = "plan.png";
        QFile png(dossier.filePath("plan.png"));
        VERIFIER(png.open(QIODevice::ReadOnly));
        el[0].octets = png.readAll();
        VueEcran v = dessiner_ecran("Accueil", el);
        auto *l = qobject_cast<QLabel *>(v.controles[0]);
        VERIFIER(l && !l->pixmap().isNull());
        delete v.vue;
        el[0].octets.clear();   // sans le fichier, l'aperçu montre son nom
        v = dessiner_ecran("Accueil", el);
        l = qobject_cast<QLabel *>(v.controles[0]);
        VERIFIER(l && l->text() == "plan.png");
        delete v.vue;
    }

    // Onglets (grammaire, § 22.10 ; docs/atelier.md, § 5 decies) : ajoutés, dessinés, renommés, placés, cliquables
    {
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        auto ecrire = [&](const char *t) {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(t);
        };
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        ecrire("L'écran x montre :\n    le texte « t ».\n");
        Geste g;
        QString r = ecran_ajouter_onglets(dossier.path(), "x", &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        // chaque onglet naît avec un bloc libre : ce qu'on y pose se place au pixel (§ 5 decies)
        VERIFIER(lire().contains("    les onglets :\n        l'onglet « Premier » :\n            en position libre :\n"
                                 "                le texte « Premier onglet », à 16 de la gauche et 16 du haut,\n"
                                 "        l'onglet « Second » :\n            en position libre :\n"
                                 "                le texte « Second onglet », à 16 de la gauche et 16 du haut."));
        ElementNouveau n;
        n.sorte = ELEMENT_ONGLET;
        n.texte = "Identité";
        VERIFIER(ecran_modifier(dossier.path(), "x", 2, n, &g).isEmpty() && lire().contains("l'onglet « Identité » :"));
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        auto *tw = qobject_cast<QTabWidget *>(o.controle(1));
        VERIFIER(tw && tw->count() == 2 && tw->tabText(0) == "Identité" && tw->currentIndex() == 0);
        if (tw) {   // un clic sur le second onglet de l'aperçu le montre
            QTabBar *barre = tw->tabBar();
            const QPoint p = barre->tabRect(1).center();
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(p), QPointF(barre->mapToGlobal(p)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(barre, &appui);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(p), QPointF(barre->mapToGlobal(p)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(barre, &lache);
            VERIFIER(tw->currentIndex() == 1);
            // « Ajouter » vise la page ouverte : l'élément va dans son bloc libre, sous le texte déjà posé
            const int dans = o.cible_ajout();
            VERIFIER(dans >= 0 && o.ecrans()[0].elements.value(dans).sorte == ELEMENT_ONGLET
                     && o.ecrans()[0].elements.value(dans).texte == "Second");
            ElementNouveau b;
            b.sorte = ELEMENT_TEXTE;
            b.texte = "Valider";
            r = ecran_ajouter(dossier.path(), "x", b, &g, dans);
            if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
            VERIFIER(lire().contains("                le texte « Second onglet », à 16 de la gauche et 16 du haut,\n"
                                     "                le texte « Valider », à 16 de la gauche et 64 du haut."));
            // l'aperçu redessiné garde la page ouverte, et le bouton y est
            o.montrer(dossier.path());
            QApplication::processEvents();
            auto *tw2 = qobject_cast<QTabWidget *>(o.controle(1));
            VERIFIER(tw2 && tw2->currentIndex() == 1);
            bool vu = false;
            if (tw2) for (QLabel *x : tw2->currentWidget()->findChildren<QLabel *>()) vu |= x->text() == "Valider";
            VERIFIER(vu);
        }
        // dans un écran libre : les onglets se placent, sous ce qui y est
        ecrire("L'écran x montre :\n    en position libre :\n        le texte « t », à 16 de la gauche et 16 du haut.\n");
        VERIFIER(ecran_ajouter_onglets(dossier.path(), "x", &g).isEmpty());
        VERIFIER(lire().contains("        les onglets, à 16 de la gauche et 64 du haut, large de 480, haut de 320 :\n"
                                 "            l'onglet « Premier » :\n"));
        VERIFIER(ecran_placer(dossier.path(), "x", 2, 200, 16, 320, 160, &g).isEmpty());
        VERIFIER(lire().contains("        les onglets, à 200 de la gauche et 16 du haut, large de 320, haut de 160 :\n"));
        o.montrer(dossier.path());
        QApplication::processEvents();
        QWidget *pl = nullptr;
        for (int k = 0; k < 12; k++) if (qobject_cast<QTabWidget *>(o.controle(k))) pl = o.controle(k);
        VERIFIER(pl && pl->geometry() == QRect(200, 16, 320, 160));
    }

    // Image calculée (grammaire, § 22.8 ; docs/atelier.md, § 5 nonies) : ajoutée, contractée, modifiée, montrée par sa source
    {
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un compositeur, conservé, a :\n    un nom (texte),\n    un portrait (image), facultatif,\n    une photo (image), facultative.\n"
                    "L'écran x montre :\n    la liste des compositeurs conservés,\n    le texte « t ».\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_IMAGE;
        n.source = "le portrait du compositeur choisi de l'écran";
        n.visible_si = "le compositeur choisi de l'écran est présent";
        QString r = ecran_ajouter(dossier.path(), "x", n, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("    l'image du portrait du compositeur choisi de l'écran, visible si le compositeur choisi de l'écran est présent."));
        n.source = "la photo du compositeur choisi de l'écran";
        n.visible_si.clear();
        VERIFIER(ecran_modifier(dossier.path(), "x", 2, n, &g).isEmpty());
        VERIFIER(lire().contains("    l'image de la photo du compositeur choisi de l'écran."));
        n.source = "du portrait";
        VERIFIER(ecran_modifier(dossier.path(), "x", 2, n, &g).startsWith("Écris la valeur sans « de »"));
        n.source = "le nom du compositeur choisi de l'écran";   // pas une image : l'analyse le dirait si le type se connaissait
        OngletEcrans o;
        o.show();
        o.montrer(dossier.path());
        VERIFIER(o.ecrans().size() == 1 && o.ecrans()[0].elements.size() == 3
                 && o.ecrans()[0].elements[2].source == "la photo du compositeur choisi de l'écran");
        auto *l = qobject_cast<QLabel *>(o.controle(2));
        VERIFIER(l && l->text() == QString::fromUtf8("Image : la photo du compositeur choisi de l'écran"));
        QLabel vide;
        montrer_image(&vide, QByteArray(), QString());   // absente : rien
        VERIFIER(vide.text().isEmpty() && vide.pixmap().isNull());
    }

    // Position libre (grammaire, § 22.9 ; docs/atelier.md, § 5 octies) : le dessin, les gestes, la souris et la grille
    {
        QVector<ElementVue> el(4);   // bloc libre : un bouton à sa place naturelle, un texte de largeur dite ; puis la fin
        el[0].sorte = ELEMENT_LIBRE;
        el[1].sorte = ELEMENT_BOUTON;
        el[1].texte = "OK";
        el[1].place = true;
        el[1].gauche = 96;
        el[1].haut = 16;
        el[2].sorte = ELEMENT_TEXTE;
        el[2].texte = "Nom";
        el[2].place = true;
        el[2].gauche = 8;
        el[2].haut = 64;
        el[2].largeur = 200;
        el[2].hauteur = 40;
        el[3].sorte = ELEMENT_FIN_DE_BLOC;
        VueEcran v = dessiner_ecran("Saisie", el);
        VERIFIER(v.controles[0] && v.controles[1] && v.controles[1]->parentWidget() == v.controles[0]);
        VERIFIER(v.controles[1]->pos() == QPoint(96, 16));
        VERIFIER(v.controles[2]->geometry() == QRect(8, 64, 200, 40));
        VERIFIER(v.controles[0]->minimumSizeHint().width() >= 208 && v.controles[0]->minimumSizeHint().height() >= 104);
        delete v.vue;
    }
    {
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        auto ecrire = [&](const char *t) {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(t);
        };
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        const char *depart = "L'écran d'accueil montre :\n    en position libre :\n"
                             "        un bouton « A », à 16 de la gauche et 16 du haut,\n"
                             "        un bouton « B », à 16 de la gauche et 64 du haut, large de 120,\n"
                             "    le texte « fin ».\n"
                             "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                             "Quand on clique sur « B » dans l'écran d'accueil :\n    Fermer l'écran.\n";
        ecrire(depart);
        Geste g;
        int apres = -1;
        // B monte au-dessus de A : l'ordre écrit suit la place ; sa largeur reste
        QString r = ecran_placer(dossier.path(), "d'accueil", 2, 200, 8, -1, -1, &g, &apres);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(r.isEmpty() && apres == 1);
        VERIFIER(lire().contains("    en position libre :\n        un bouton « B », à 200 de la gauche et 8 du haut, large de 120,\n"
                                 "        un bouton « A », à 16 de la gauche et 16 du haut,\n"));
        r = ecran_placer(dossier.path(), "d'accueil", 1, 200, 8, 0, 48, &g);   // largeur retirée, hauteur dite
        VERIFIER(r.isEmpty() && lire().contains("un bouton « B », à 200 de la gauche et 8 du haut, haut de 48,\n"));
        VERIFIER(!ecran_placer(dossier.path(), "d'accueil", 4, 0, 0, -1, -1, &g).isEmpty());   // le texte hors du bloc
        VERIFIER(ecran_placer(dossier.path(), "d'accueil", 1, 0, 0, 4, -1, &g) == "La taille va de 8 à 4000 pixels.");
        // modifier garde la place ; ajouter va dans le bloc, sous le plus bas ; grouper et déplacer refusés
        ElementNouveau n;
        n.sorte = ELEMENT_BOUTON;
        n.texte = "Bravo";
        VERIFIER(ecran_modifier(dossier.path(), "d'accueil", 1, n, &g).isEmpty());
        VERIFIER(lire().contains("un bouton « Bravo », à 200 de la gauche et 8 du haut, haut de 48,\n"));
        n.sorte = ELEMENT_TEXTE;
        n.texte = "Neuf";
        VERIFIER(ecran_ajouter(dossier.path(), "d'accueil", n, &g).isEmpty());
        VERIFIER(lire().contains("        le texte « Neuf », à 16 de la gauche et 64 du haut,\n    le texte « fin »."));
        VERIFIER(ecran_deplacer(dossier.path(), "d'accueil", 1, 5, DEPOT_APRES, &g).startsWith("Dans un bloc en position libre"));
        // grouper dans un bloc libre : le groupe prend la place de l'élément, qui s'y empile (1.81)
        r = ecran_grouper(dossier.path(), "d'accueil", 1, "G", &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("        le groupe « G », à 200 de la gauche et 8 du haut, haut de 48 :\n            un bouton « Bravo »,\n"
                                 "        un bouton « A »,"));
        // le groupe se place avec son contenu, et se trie comme une seule unité : sous A, il passe après A
        VERIFIER(ecran_placer(dossier.path(), "d'accueil", 1, 16, 40, 240, 0, &g, &apres).isEmpty() && apres == 2);
        VERIFIER(lire().contains("        un bouton « A », à 16 de la gauche et 16 du haut,\n"
                                 "        le groupe « G », à 16 de la gauche et 40 du haut, large de 240 :\n            un bouton « Bravo »,\n"));
        // retirer le groupe : son élément remonte dans le bloc libre, à la place du groupe
        VERIFIER(ecran_supprimer(dossier.path(), "d'accueil", 2, &g).isEmpty());
        VERIFIER(lire().contains("        un bouton « Bravo », à 16 de la gauche et 40 du haut,\n"));
        // retirer le bloc : ses éléments restent, sans place
        VERIFIER(ecran_supprimer(dossier.path(), "d'accueil", 0, &g).isEmpty());
        VERIFIER(!lire().contains("en position libre") && !lire().contains("de la gauche") && lire().contains("un bouton « Bravo »,"));
        // tout l'écran en position libre, chaque élément à la place mesurée
        ecrire("L'écran d'accueil montre :\n    côte à côte :\n        le texte « a »,\n        le texte « b »,\n    le texte « c ».\n");
        QVector<QRect> places = {QRect(0, 0, 88, 24), QRect(0, 0, 40, 24), QRect(48, 0, 40, 24), QRect(), QRect(0, 32, 88, 24)};
        r = ecran_liberer(dossier.path(), "d'accueil", places, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        // le bloc reste un bloc, placé d'un seul tenant, sa règle à l'intérieur (1.81)
        VERIFIER(lire().startsWith("L'écran d'accueil montre :\n    en position libre :\n"
                                   "        côte à côte, à 0 de la gauche et 0 du haut, large de 88, haut de 24 :\n"
                                   "            le texte « a »,\n            le texte « b »,\n"
                                   "        le texte « c », à 0 de la gauche et 32 du haut, large de 88.\n"));
        // un écran vide, libre dès la création
        ecrire("Afficher 1.\n");
        VERIFIER(nouvel_ecran(dossier.path(), chemin, "de saisie", &g, true).isEmpty());
        VERIFIER(lire().contains("L'écran de saisie montre :\n    en position libre :\n"
                                 "        un bouton « Fermer », à 16 de la gauche et 16 du haut.\n"));
    }
    {   // un bloc placé sur la toile : un widget à sa place, à la taille de son contenu ou à la taille dite
        QVector<ElementVue> el(6);
        el[0].sorte = ELEMENT_LIBRE;
        el[1].sorte = ELEMENT_GROUPE;
        el[1].texte = "G";
        el[1].place = true;
        el[1].gauche = 40;
        el[1].haut = 10;
        el[1].largeur = 300;
        el[2].sorte = ELEMENT_TEXTE;
        el[2].texte = "dedans";
        el[3].sorte = ELEMENT_FIN_DE_BLOC;
        el[4].sorte = ELEMENT_ZONE;
        el[4].texte = "Note";
        el[4].type = "texte";
        el[4].plusieurs_lignes = true;
        el[4].place = true;
        el[4].haut = 200;
        el[4].hauteur = 400;   // plus que huit lignes : la hauteur dite se prend entière
        el[5].sorte = ELEMENT_FIN_DE_BLOC;
        VueEcran v = dessiner_ecran("Saisie", el);
        VERIFIER(v.controles[1] && v.controles[1]->parentWidget() == v.controles[0]);
        VERIFIER(v.controles[1]->pos() == QPoint(40, 10) && v.controles[1]->width() == 300 && v.controles[1]->height() > 20);
        VERIFIER(v.controles[2] && v.controles[1]->isAncestorOf(v.controles[2]));
        VERIFIER(v.controles[4]->height() == 400 && v.zones[4]->maximumHeight() > 300);
        delete v.vue;
    }
    {   // la souris : glisser un élément montre la grille, aimante à 8 pixels, écrit la place au lâcher
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    en position libre :\n        un bouton « A », à 16 de la gauche et 16 du haut.\n"
                "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        QWidget *b = o.controle(1);
        VERIFIER(b != nullptr);
        if (b) {
            const QPointF dans(5, 5), global = b->mapToGlobal(QPoint(5, 5));
            QMouseEvent appui(QEvent::MouseButtonPress, dans, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &appui);
            QMouseEvent bouge(QEvent::MouseMove, dans, global + QPointF(37, 21), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &bouge);
            VERIFIER(o.grille_visible() != nullptr);
            VERIFIER(b->pos() == QPoint(56, 40));   // 16 + 37 → 53 → 56 ; 16 + 21 → 37 → 40
            QMouseEvent lache(QEvent::MouseButtonRelease, dans, global + QPointF(37, 21), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(b, &lache);
            VERIFIER(o.grille_visible() == nullptr);
            if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
            VERIFIER(resultat.isEmpty());
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            VERIFIER(QString::fromUtf8(r.readAll()).contains("un bouton « A », à 56 de la gauche et 40 du haut."));
            r.close();   // sous Windows, un fichier ouvert ne se remplace pas : l'atelier ne pourrait pas le réécrire
            // le clavier, sur l'aperçu relu : la poignée dans le coin ; Maj + flèche, 8 pixels ; Alt + flèche, la taille
            o.montrer(dossier.path());
            o.choisir_element(1);
            VERIFIER(o.poignee_visible() != nullptr);
            VERIFIER(o.touche(Qt::Key_Right, Qt::ShiftModifier) && resultat.isEmpty());
            VERIFIER(!o.touche(Qt::Key_A));   // une autre touche ne sert pas
            o.montrer(dossier.path());
            o.choisir_element(1);
            const int h = o.controle(1) ? o.controle(1)->height() : 0;
            VERIFIER(o.touche(Qt::Key_Down, Qt::AltModifier) && resultat.isEmpty());
            QFile r2(dossier.filePath("p.grym"));
            VERIFIER(r2.open(QIODevice::ReadOnly));
            const QString t2 = QString::fromUtf8(r2.readAll());
            VERIFIER(t2.contains(QString("un bouton « A », à 64 de la gauche et 40 du haut, haut de %1.").arg(h + 1)));
            if (!t2.contains("à 64 de la gauche")) std::printf("%s\n", qPrintable(t2));
        }
        VERIFIER(OngletEcrans::aimanter(3) == 0 && OngletEcrans::aimanter(4) == 8 && OngletEcrans::aimanter(-5) == 0);
    }
    {   // les onglets dans un écran libre, les quatre défauts de la capture du 15 octobre : les déplacer par leur barre ;
        // de la place dans la page ; glisser un élément d'un onglet à l'autre ; les supprimer
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    en position libre :\n        le texte « t », à 16 de la gauche et 16 du haut.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        VERIFIER(ecran_ajouter_onglets(dossier.path(), "x", &g).isEmpty());
        OngletEcrans o;
        o.resize(1000, 800);
        o.show();
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        auto onglets = [&]() -> QTabWidget * {
            for (int k = 0; k < 20; k++) if (auto *t = qobject_cast<QTabWidget *>(o.controle(k))) return t;
            return nullptr;
        };
        auto geste_souris = [&](QWidget *w, QPoint de, QPoint vers) {
            const QPoint a = w->mapToGlobal(de), b = a + vers;
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(de), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(de), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(de), QPointF(b), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(de), QPointF(b), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(w, &lache);
        };
        o.montrer(dossier.path());
        QApplication::processEvents();
        QTabWidget *tw = onglets();
        VERIFIER(tw && tw->size() == QSize(480, 320));
        // 2. de la place : le bloc libre de la page remplit la page
        if (tw) VERIFIER(tw->currentWidget()->findChild<QWidget *>("toile") && tw->currentWidget()->findChild<QWidget *>("toile")->height() > 200);
        // 1. saisis par leur barre, les onglets remontent (64 → 24)
        if (tw) geste_souris(tw->tabBar(), tw->tabBar()->tabRect(0).center(), QPoint(0, -40));
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        {   // remontés (de 64 à 24, ou au guide du texte voisin, à quelques pixels)
            QRegularExpressionMatch m = QRegularExpression("les onglets, à 16 de la gauche et (\\d+) du haut, large de 480, haut de 320 :").match(lire());
            VERIFIER(m.hasMatch() && m.captured(1).toInt() <= 30);
        }
        // le seul élément d'un onglet ne le quitte pas (l'onglet resterait vide) : on lui ajoute un voisin d'abord
        {
            o.montrer(dossier.path());
            int seul = -1, second = -1;
            for (int k = 0; k < o.ecrans()[0].elements.size(); k++) {
                if (o.ecrans()[0].elements[k].texte == "Premier onglet") seul = k;
                if (o.ecrans()[0].elements[k].sorte == ELEMENT_ONGLET && o.ecrans()[0].elements[k].texte == "Second") second = k;
            }
            VERIFIER(ecran_mettre_dans(dossier.path(), "x", seul, second, &g).startsWith("C'est le seul élément"));
            int premier = -1;
            for (int k = 0; k < o.ecrans()[0].elements.size(); k++)
                if (o.ecrans()[0].elements[k].sorte == ELEMENT_ONGLET && o.ecrans()[0].elements[k].texte == "Premier") premier = k;
            ElementNouveau v;
            v.sorte = ELEMENT_TEXTE;
            v.texte = "voisin";
            VERIFIER(ecran_ajouter(dossier.path(), "x", v, &g, premier).isEmpty());
        }
        // 3. le texte du premier onglet, lâché sur l'en-tête du second, y est rangé, sous ce qui y est
        o.montrer(dossier.path());
        QApplication::processEvents();
        tw = onglets();
        QLabel *texte = nullptr;
        if (tw) for (QLabel *l : tw->widget(0)->findChildren<QLabel *>()) if (l->text() == "Premier onglet") texte = l;
        VERIFIER(texte != nullptr);
        if (tw && texte) {
            const QPoint cible = tw->tabBar()->mapToGlobal(tw->tabBar()->tabRect(1).center());
            geste_souris(texte, QPoint(3, 3), cible - texte->mapToGlobal(QPoint(3, 3)));
        }
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        VERIFIER(lire().contains("            l'onglet « Second » :\n                en position libre :\n"
                                 "                    le texte « Second onglet », à 16 de la gauche et 16 du haut,\n"
                                 "                    le texte « Premier onglet », à 16 de la gauche et 64 du haut."));
        // 4. supprimer un onglet emporte son contenu ; le dernier emporte les onglets
        o.montrer(dossier.path());
        int second = -1, premier = -1;
        for (int k = 0; k < o.ecrans()[0].elements.size(); k++) {
            if (o.ecrans()[0].elements[k].sorte == ELEMENT_ONGLET && o.ecrans()[0].elements[k].texte == "Second") second = k;
            if (o.ecrans()[0].elements[k].sorte == ELEMENT_ONGLET && o.ecrans()[0].elements[k].texte == "Premier") premier = k;
        }
        VERIFIER(second > 0 && premier > 0);
        VERIFIER(ecran_supprimer(dossier.path(), "x", second, &g).isEmpty());
        VERIFIER(lire().contains("l'onglet « Premier »") && !lire().contains("Second") && !lire().contains("le texte « Premier onglet »"));
        VERIFIER(ecran_supprimer(dossier.path(), "x", premier, &g).isEmpty());
        VERIFIER(!lire().contains("onglet") && lire().contains("le texte « t »"));
    }
    {   // un élément de l'écran, lâché dans la page ouverte d'un onglet : il y passe, là où on l'a lâché, et n'est plus que là
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    en position libre :\n        le texte « dehors », à 16 de la gauche et 16 du haut,\n"
                    "        le texte « reste », à 300 de la gauche et 16 du haut.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        VERIFIER(ecran_ajouter_onglets(dossier.path(), "x", &g).isEmpty());
        OngletEcrans o;
        o.resize(1000, 800);
        o.show();
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QTabWidget *tw = nullptr;
        for (int k = 0; k < 20; k++) if (auto *t = qobject_cast<QTabWidget *>(o.controle(k))) tw = t;
        QLabel *dehors = nullptr;
        for (int k = 0; k < 20; k++) if (auto *l = qobject_cast<QLabel *>(o.controle(k)); l && l->text() == "dehors") dehors = l;
        VERIFIER(tw && dehors);
        if (tw && dehors) {
            const QPoint de(3, 3), a = dehors->mapToGlobal(de);
            const QPoint dans = tw->currentWidget()->mapToGlobal(QPoint(200, 120));   // au milieu de la page « Premier »
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(de), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(dehors, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(de), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(dehors, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(de), QPointF(dans), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(dehors, &bouge);
            VERIFIER(o.texte_etat().contains("seulement là"));
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(de), QPointF(dans), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(dehors, &lache);
        }
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        const QString t = lire();
        QRegularExpressionMatch m = QRegularExpression("l'onglet « Premier » :\n                en position libre :\n"
                                                       "                    le texte « Premier onglet », à 16 de la gauche et 16 du haut,\n"
                                                       "                    le texte « dehors », à (\\d+) de la gauche et (\\d+) du haut").match(t);
        VERIFIER(m.hasMatch() && qAbs(m.captured(1).toInt() - 200) <= 24 && qAbs(m.captured(2).toInt() - 120) <= 24);
        VERIFIER(t.count("le texte « dehors »") == 1 && t.contains("        le texte « reste », à 300 de la gauche et 16 du haut,\n"));
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(t));
        // il n'apparaît que sur cet onglet
        o.montrer(dossier.path());
        QApplication::processEvents();
        tw = nullptr;
        for (int k = 0; k < 20; k++) if (auto *x = qobject_cast<QTabWidget *>(o.controle(k))) tw = x;
        int sur_premier = 0, sur_second = 0;
        if (tw) {
            for (QLabel *l : tw->widget(0)->findChildren<QLabel *>()) sur_premier += l->text() == "dehors";
            for (QLabel *l : tw->widget(1)->findChildren<QLabel *>()) sur_second += l->text() == "dehors";
        }
        VERIFIER(sur_premier == 1 && sur_second == 0);
    }
    {   // un écran mixte : un bloc libre, et des boutons restés en dehors, décrits ; glisser l'un d'eux le range dans le bloc libre,
        // là où on l'a lâché (avant : la conversion de l'écran était refusée, « déjà en position libre », et le bouton revenait)
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    en position libre :\n        le texte « teste », à 0 de la gauche et 0 du haut,\n"
                    "        le texte « autre », à 0 de la gauche et 300 du haut,\n"
                    "    un bouton « Fermer ».\n"
                    "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n");
        }
        OngletEcrans o;
        o.resize(1000, 800);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QPushButton *b = nullptr;
        QWidget *toile = nullptr;
        for (int k = 0; k < 20; k++) {
            if (auto *x = qobject_cast<QPushButton *>(o.controle(k)); x && x->text() == "Fermer") b = x;
            if (o.controle(k) && o.controle(k)->objectName() == "toile") toile = o.controle(k);
        }
        VERIFIER(b && toile);
        if (b && toile) {
            const QPoint m(4, 4), a = b->mapToGlobal(m);
            const QPoint vise = toile->mapToGlobal(QPoint(200, 100)) + QPoint(4, 4);   // le coin du bouton lâché à 200 × 100 du bloc
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(m), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(m), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(m), QPointF(vise), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &bouge);
            // la grille : visible, sans fond (le thème peint tout QWidget), et sous les éléments, qui se voient au travers
            QWidget *gr = o.grille_visible();
            VERIFIER(gr && gr->styleSheet().contains("transparent")
                     && gr->parentWidget()->children().indexOf(gr) < gr->parentWidget()->children().indexOf(toile));
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(m), QPointF(vise), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(b, &lache);
        }
        QFile r(chemin);
        VERIFIER(r.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(r.readAll());
        QRegularExpressionMatch m = QRegularExpression("        un bouton « Fermer », à (\\d+) de la gauche et (\\d+) du haut").match(t);
        VERIFIER(resultat.isEmpty() && m.hasMatch() && qAbs(m.captured(1).toInt() - 200) <= 8 && qAbs(m.captured(2).toInt() - 100) <= 8);
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(t));
    }
    {   // le dernier élément d'un bloc de rangement placé (côte à côte, l'un sous l'autre, groupe) en sort : le bloc vide disparaît ;
        // le dernier élément d'un onglet, lui, reste (une page vide n'a pas de sens)
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    en position libre :\n        le texte « test », à 0 de la gauche et 0 du haut,\n"
                    "        côte à côte, à 600 de la gauche et 40 du haut :\n            un bouton « Kopf ».\n"
                    "Quand on clique sur « Kopf » dans l'écran x :\n    Fermer l'écran.\n");
        }
        OngletEcrans o;
        o.resize(1200, 800);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QPushButton *b = nullptr;
        QWidget *toile = nullptr;
        for (int k = 0; k < 20; k++) {
            if (auto *x = qobject_cast<QPushButton *>(o.controle(k)); x && x->text() == "Kopf") b = x;
            if (o.controle(k) && o.controle(k)->objectName() == "toile" && !toile) toile = o.controle(k);
        }
        VERIFIER(b && toile);
        if (b && toile) {
            const QPoint m(4, 4), a = b->mapToGlobal(m), vise = toile->mapToGlobal(QPoint(200, 160)) + QPoint(4, 4);
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(m), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(m), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(m), QPointF(vise), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(b, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(m), QPointF(vise), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(b, &lache);
        }
        if (!resultat.isEmpty()) std::printf("KOPF geste=[%s]\n", qPrintable(resultat));
        QFile r(chemin);
        VERIFIER(r.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(r.readAll());
        QRegularExpressionMatch m = QRegularExpression("        un bouton « Kopf », à (\\d+) de la gauche et (\\d+) du haut").match(t);
        VERIFIER(resultat.isEmpty() && m.hasMatch() && !t.contains("côte à côte"));
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(t));
    }
    {   // le menu (§ 22.12) dans le dessin : une barre en tête ; l'action clique le bouton invisible, qui garde le câblage
        // d'un bouton ; l'état du bouton (actif si, visible si) se reflète sur l'action
        QVector<ElementVue> el(4);
        el[0].sorte = ELEMENT_MENU;
        el[0].texte = "Membres";
        el[1].sorte = ELEMENT_BOUTON;
        el[1].texte = "Nouveau";
        el[2].sorte = ELEMENT_FIN_DE_BLOC;
        el[3].sorte = ELEMENT_TEXTE;
        el[3].texte = "t";
        VueEcran v = dessiner_ecran("Accueil", el);
        auto *barre = v.vue->findChild<QMenuBar *>();
        VERIFIER(barre && barre->actions().size() == 1 && barre->actions()[0]->text() == "Membres" && !barre->isNativeMenuBar());
        auto *b = qobject_cast<QPushButton *>(v.controles[1]);
        QAction *action = barre && barre->actions().size() ? barre->actions()[0]->menu()->actions().value(0) : nullptr;
        VERIFIER(b && action && action->text() == "Nouveau");
        if (b && action) {
            int clics = 0;
            QObject::connect(b, &QPushButton::clicked, [&] { clics++; });
            action->trigger();
            VERIFIER(clics == 1);
            b->setEnabled(false);
            VERIFIER(!action->isEnabled());
            b->setEnabled(true);
            b->setVisible(false);
            VERIFIER(!action->isVisible());
        }
        delete v.vue;
    }
    {   // le menu dans l'atelier : la palette l'ajoute avec son événement ; un clic sur son titre le choisit, et « Ajouter » y
        // pose un bouton, avec son événement ; la conversion en position libre le laisse en tête, hors du bloc libre
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    le texte « t ».\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        QString r = ecran_ajouter_menu(dossier.path(), "x", &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("L'écran x montre :\n    le menu « Menu » :\n        un bouton « Nouvel élément »,\n    le texte « t ».")
                 && lire().contains("Quand on clique sur « Nouvel élément » dans l'écran x :\n    Remarque : à écrire."));
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QMenuBar *barre = nullptr;
        for (int k = 0; k < 10 && !barre; k++) if (o.controle(k)) barre = o.controle(k)->window()->findChild<QMenuBar *>();
        VERIFIER(barre != nullptr);
        if (barre && !barre->actions().isEmpty()) {
            const QPoint c = barre->actionGeometry(barre->actions()[0]).center();
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(c), QPointF(barre->mapToGlobal(c)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(barre, &appui);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(c), QPointF(barre->mapToGlobal(c)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(barre, &lache);
            if (QMenu *m = barre->actions()[0]->menu()) m->hide();
        }
        VERIFIER(o.cible_ajout() == 0);   // le menu choisi : « Ajouter » y pose
        ElementNouveau n;
        n.sorte = ELEMENT_BOUTON;
        n.texte = "Liste";
        r = ecran_ajouter(dossier.path(), "x", n, &g, o.cible_ajout());
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("        un bouton « Nouvel élément »,\n        un bouton « Liste »,\n    le texte « t ».")
                 && lire().contains("Quand on clique sur « Liste » dans l'écran x :"));
        // la conversion en position libre : le menu reste en tête, hors du bloc libre
        QVector<QRect> places(5);   // le menu, ses deux boutons, sa fin, le texte
        places[4] = QRect(0, 0, 40, 24);   // le texte, seule unité placée
        r = ecran_liberer(dossier.path(), "x", places, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("    le menu « Menu » :\n        un bouton « Nouvel élément »,\n        un bouton « Liste »,\n"
                                 "    en position libre :\n        le texte « t », à 0 de la gauche et 0 du haut, large de 40."));
    }
    {   // un écran décrit avec un graphique devant un texte : glisser le texte déplace le texte, pas le graphique (le graphique
        // n'est pas un bloc ; compté comme tel, il passait pour le bloc du premier niveau qui contenait le texte)
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un état, conservé, a :\n    un nom (texte), unique.\n"
                    "L'écran x montre :\n    le graphique des états conservés, par nom,\n    le texte « bouge ».\n");
        }
        OngletEcrans o;
        o.resize(900, 700);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QLabel *l = nullptr;
        for (int k = 0; k < 10; k++) if (auto *x = qobject_cast<QLabel *>(o.controle(k)); x && x->text() == "bouge") l = x;
        VERIFIER(l != nullptr);
        if (l) {
            const QPoint m(3, 3), a = l->mapToGlobal(m);
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(m), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(m), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(m), QPointF(a + QPoint(300, 0)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(m), QPointF(a + QPoint(300, 0)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(l, &lache);
        }
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(f.readAll());
        QRegularExpressionMatch m = QRegularExpression("le texte « bouge », à (\\d+) de la gauche").match(t);
        QRegularExpressionMatch mg = QRegularExpression("le graphique des états conservés, par nom, à (\\d+) de la gauche").match(t);
        VERIFIER(m.hasMatch() && mg.hasMatch() && m.captured(1).toInt() >= 280 && mg.captured(1).toInt() < 40);
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(t));
    }
    {   // un graphique devant des onglets ne fausse plus la page ouverte ni la cible d'« Ajouter » ; un bouton posé dans un
        // onglet arrive avec son événement
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un état, conservé, a :\n    un nom (texte), unique.\n"
                    "L'écran x montre :\n    le graphique des états conservés, par nom,\n    le texte « t ».\n");
        }
        Geste g;
        VERIFIER(ecran_ajouter_onglets(dossier.path(), "x", &g).isEmpty());
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        int ko = -1;
        for (int k = 0; k < o.ecrans()[0].elements.size(); k++) if (o.ecrans()[0].elements[k].sorte == ELEMENT_ONGLETS) ko = k;
        o.choisir_element(ko);
        const int dans = o.cible_ajout();
        VERIFIER(dans > ko && o.ecrans()[0].elements.value(dans).sorte == ELEMENT_ONGLET && o.ecrans()[0].elements.value(dans).texte == "Premier");
        ElementNouveau n;
        n.sorte = ELEMENT_BOUTON;
        n.texte = "Dedans";
        const QString r = ecran_ajouter(dossier.path(), "x", n, &g, dans);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(f.readAll());
        VERIFIER(r.isEmpty() && t.contains("un bouton « Dedans »") && t.contains("Quand on clique sur « Dedans » dans l'écran x :"));
    }
    {   // le graphique dans le panneau (§ 22.11) : regroupé par, valeur, forme ; le « dont », la clé à deux étapes et la place
        // restent quand on change la forme et la valeur
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une catégorie, conservée, a :\n    un nom (texte), unique.\n"
                    "Un membre, conservé, a :\n    un nom (texte),\n    une catégorie (catégorie).\n"
                    "Une cotisation, conservée, a :\n    un membre (membre),\n    un montant (nombre).\n"
                    "L'écran x montre :\n    en position libre :\n"
                    "        le graphique des cotisations conservées dont le montant est supérieur à 0, par catégorie du membre, "
                    "à 8 de la gauche et 16 du haut, large de 400.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        OngletEcrans o;
        o.resize(1000, 700);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        VERIFIER(o.ecrans().value(0).elements.value(1).graphe_cle.contains(QChar(0x1d)));
        o.choisir_element(1);
        QComboBox *par = nullptr, *valeur = nullptr, *forme = nullptr;
        for (QComboBox *c : o.findChildren<QComboBox *>()) {
            if (c->findText("Secteurs") >= 0) forme = c;
            if (c->findText("Le nombre d'objets") >= 0) valeur = c;
            if (c->currentText() == "catégorie du membre") par = c;
        }
        VERIFIER(par && valeur && forme);
        QPushButton *appliquer = nullptr;
        for (QPushButton *b : o.findChildren<QPushButton *>()) if (b->text() == "Appliquer" && !b->isHidden()) appliquer = b;
        VERIFIER(appliquer != nullptr);
        if (valeur && forme && appliquer) {
            valeur->setCurrentIndex(valeur->findText("La somme de « montant »"));
            forme->setCurrentIndex(1);
            appliquer->click();
        }
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        VERIFIER(lire().contains("        le graphique des cotisations conservées dont le montant est supérieur à 0, par catégorie du membre, "
                                 "avec la somme du montant, en secteurs, à 8 de la gauche et 16 du haut, large de 400."));
        if (!lire().contains("en secteurs")) std::printf("%s\n", qPrintable(lire()));
    }
    {   // la période dans le panneau (§ 22.11) : lue du fichier, changée, retirée ; seule une date en a une
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Une tâche, conservée, a :\n    un nom (texte),\n    une échéance (date),\n    un départ (date).\n"
                    "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        OngletEcrans o;
        o.resize(1000, 700);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        auto panneau = [&](QComboBox **par, QComboBox **periode, QPushButton **appliquer) {
            o.montrer(dossier.path());
            QApplication::processEvents();
            o.choisir_element(0);
            *par = *periode = nullptr;
            *appliquer = nullptr;
            for (QComboBox *c : o.findChildren<QComboBox *>()) {
                if (c->findText("Par mois") >= 0) *periode = c;
                if (c->findText(QString::fromUtf8("échéance")) >= 0 && c->findText("nom") >= 0) *par = c;
            }
            for (QPushButton *b : o.findChildren<QPushButton *>()) if (b->text() == "Appliquer" && !b->isHidden()) *appliquer = b;
            return *par && *periode && *appliquer;
        };
        QComboBox *par, *periode;
        QPushButton *appliquer;
        VERIFIER(panneau(&par, &periode, &appliquer));
        if (par && periode && appliquer) {
            VERIFIER(par->currentText() == QString::fromUtf8("échéance") && periode->currentText() == "Par mois" && periode->isEnabled());
            periode->setCurrentIndex(periode->findText(QString::fromUtf8("Par année")));
            appliquer->click();
            VERIFIER(resultat.isEmpty() && lire().contains(QString::fromUtf8("le graphique des tâches conservées, par année de l'échéance.")));
        }
        VERIFIER(panneau(&par, &periode, &appliquer));
        if (par && periode && appliquer) {
            VERIFIER(periode->currentText() == QString::fromUtf8("Par année"));
            par->setCurrentIndex(par->findText(QString::fromUtf8("départ")));
            VERIFIER(periode->isEnabled());
            periode->setCurrentIndex(periode->findText("Par semaine"));
            appliquer->click();
            VERIFIER(resultat.isEmpty() && lire().contains(QString::fromUtf8("le graphique des tâches conservées, par semaine du départ.")));
        }
        VERIFIER(panneau(&par, &periode, &appliquer));
        if (par && periode && appliquer) {
            par->setCurrentIndex(par->findText("nom"));   // un texte : pas de période
            VERIFIER(!periode->isEnabled() && periode->currentIndex() == 0);
            appliquer->click();
            VERIFIER(resultat.isEmpty() && lire().contains(QString::fromUtf8("le graphique des tâches conservées, par nom.")));
        }
        VERIFIER(panneau(&par, &periode, &appliquer));
        if (par && periode && appliquer) {
            par->setCurrentIndex(par->findText(QString::fromUtf8("échéance")));
            appliquer->click();   // « Chaque date » : une barre par date
            VERIFIER(resultat.isEmpty() && lire().contains(QString::fromUtf8("le graphique des tâches conservées, par échéance.")));
        }
    }
    {   // d'un bloc libre à un autre : un texte sort d'une page d'onglet vers l'écran ; un texte de l'écran entre dans le bloc
        // libre d'un groupe ; chacun là où il est lâché
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    en position libre :\n"
                    "        le texte « dehors », à 600 de la gauche et 0 du haut,\n"
                    "        le groupe « G », à 600 de la gauche et 100 du haut, large de 300, haut de 200 :\n"
                    "            en position libre :\n                le texte « fond », à 8 de la gauche et 8 du haut,\n"
                    "        les onglets, à 0 de la gauche et 0 du haut, large de 400, haut de 300 :\n"
                    "            l'onglet « Un » :\n                en position libre :\n"
                    "                    le texte « reste », à 16 de la gauche et 16 du haut,\n"
                    "                    le texte « sort », à 16 de la gauche et 64 du haut.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        OngletEcrans o;
        o.resize(1200, 800);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        auto glisser = [&](const QString &texte, const QString &dans, QPoint vers) {   // « dans » : un texte du bloc visé
            o.montrer(dossier.path());
            QApplication::processEvents();
            QLabel *l = nullptr;
            QWidget *vers_toile = nullptr;
            for (int k = 0; k < 30; k++) {
                if (auto *x = qobject_cast<QLabel *>(o.controle(k)); x && x->text() == texte) l = x;
                if (auto *x = qobject_cast<QLabel *>(o.controle(k)); x && x->text() == dans) vers_toile = x->parentWidget();
            }
            VERIFIER(l != nullptr);
            if (!l || !vers_toile) return;
            const QPoint m(3, 3), a = l->mapToGlobal(m), cible = vers_toile->mapToGlobal(vers) + m;
            QMouseEvent appui(QEvent::MouseButtonPress, QPointF(m), QPointF(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &appui);
            QMouseEvent loin(QEvent::MouseMove, QPointF(m), QPointF(a + QPoint(0, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &loin);
            QMouseEvent bouge(QEvent::MouseMove, QPointF(m), QPointF(cible), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(l, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, QPointF(m), QPointF(cible), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(l, &lache);
            if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        };
        // 1. « sort » quitte la page de l'onglet pour l'écran, à 424 × 312 du bloc libre de l'écran (à droite des onglets,
        // sous le groupe, dans la zone visible de l'aperçu)
        glisser("sort", "dehors", QPoint(424, 312));
        QString t = lire();
        QRegularExpressionMatch m = QRegularExpression("\n        le texte « sort », à (\\d+) de la gauche et (\\d+) du haut").match(t);
        VERIFIER(m.hasMatch() && qAbs(m.captured(1).toInt() - 424) <= 8 && qAbs(m.captured(2).toInt() - 312) <= 8);
        VERIFIER(t.count("« sort »") == 1 && t.contains("le texte « reste »"));
        // 2. « dehors » entre dans le bloc libre du groupe, à 100 × 80 de ce bloc
        glisser("dehors", "fond", QPoint(100, 80));
        t = lire();
        m = QRegularExpression("en position libre :\n                le texte « fond », à 8 de la gauche et 8 du haut,\n"
                               "                le texte « dehors », à (\\d+) de la gauche et (\\d+) du haut").match(t);
        VERIFIER(m.hasMatch() && qAbs(m.captured(1).toInt() - 100) <= 8 && qAbs(m.captured(2).toInt() - 80) <= 8);
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(t));
    }
    {   // l'interrupteur s'ajoute et se règle dans l'atelier ; une image glissée depuis le Finder entre dans l'écran, copiée
        QTemporaryDir dossier, ailleurs;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un genre, conservé, a :\n    un nom (texte), unique.\n"
                    "L'écran x montre :\n    des genres (genre),\n    le texte « t ».\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_ZONE;
        n.type = "vrai ou faux";
        n.texte = "actif";
        n.interrupteur = true;
        QString r = ecran_ajouter(dossier.path(), "x", n, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("    un actif (vrai ou faux), en interrupteur."));
        // le panneau réécrit une zone multiple sans perdre sa marque
        ElementNouveau m;
        m.sorte = ELEMENT_ZONE;
        m.type = "genre";
        m.texte = "genres";
        m.multiple = true;
        VERIFIER(ecran_modifier(dossier.path(), "x", 0, m, &g).isEmpty() && lire().contains("    des genres (genre),"));
        // une image d'ailleurs, lâchée sur l'aperçu
        const QString png = ailleurs.filePath("vacances.png");
        {
            QFile f(png);
            VERIFIER(f.open(QIODevice::WriteOnly));
            QFile source(QString(GRYM_SOURCE) + "/exemples/pixel.png");
            VERIFIER(source.open(QIODevice::ReadOnly));
            f.write(source.readAll());
        }
        // la copie dans le projet, puis l'ajout (le dépôt depuis le Finder passe par là ; un dépôt fabriqué dans l'essai
        // arrive sans ses données, il ne s'éprouve pas ici)
        QString erreur;
        ElementNouveau im;
        im.sorte = ELEMENT_IMAGE;
        im.texte = OngletEcrans::image_dans_le_projet(dossier.path(), png, &erreur);
        VERIFIER(im.texte == "vacances.png" && erreur.isEmpty());
        VERIFIER(ecran_ajouter(dossier.path(), "x", im, &g).isEmpty());
        VERIFIER(lire().contains("l'image « vacances.png »") && QFile::exists(dossier.filePath("vacances.png")));
    }
    {   // des choix multiples (§ 22.1) : une case par choix, chacune porte sa clé ; l'aperçu sans données en montre une
        QVector<ElementVue> el(2);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Genres";
        el[0].type = "genre";
        el[0].multiple = true;
        el[0].choix = {"baroque", "sacré", "fugue"};
        el[1] = el[0];
        el[1].choix.clear();
        VueEcran v = dessiner_ecran("Saisie", el);
        QWidget *z = v.zones.value(0);
        VERIFIER(z && z->property("multiple").toBool() && z->findChildren<QCheckBox *>().size() == 3);
        if (z) VERIFIER(z->findChildren<QCheckBox *>().value(1)->property("cle").toString() == QString::fromUtf8("sacré"));
        VERIFIER(v.zones.value(1) && v.zones.value(1)->findChildren<QCheckBox *>().size() == 1);
        delete v.vue;
    }
    {   // le curseur (3.141) : le champ reste la zone ; le curseur le suit, et le tient ; lâché, il valide le champ
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = QString::fromUtf8("Lumière");
        el[0].type = "nombre";
        el[0].curseur = QString("-0.6") + QChar(0x1f) + "0.6" + QChar(0x1f) + "0.05";
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *champ = qobject_cast<QLineEdit *>(v.zones.value(0));
        QSlider *g = v.vue ? v.vue->findChild<QSlider *>("curseur") : nullptr;
        VERIFIER(champ && g && g->minimum() == 0 && g->maximum() == 24);
        if (champ && g) {
            int valides = 0;
            QObject::connect(champ, &QLineEdit::editingFinished, [&] { valides++; });
            champ->setText("0,3");                       // la machine donne la valeur : le curseur suit, sans rien valider
            VERIFIER(g->value() == 18 && valides == 0 && !champ->isModified());
            g->setValue(6);                              // le clavier, ou un clic dans le rail
            VERIFIER(champ->text() == QString::fromUtf8("−0,3") && champ->isModified() && valides == 1);
            g->setSliderDown(true);                      // tiré à la souris : rien ne part avant le lâcher
            g->setValue(12);
            VERIFIER(champ->text() == "0" && valides == 1);
            g->setSliderDown(false);
            VERIFIER(valides == 2);
            champ->setText("9");                         // hors bornes : au bout
            VERIFIER(g->value() == 24);
        }
        delete v.vue;
    }
    {   // l'interrupteur (§ 22.6) : une case à cocher (le câblage d'une case reste), dessinée en interrupteur
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Actif";
        el[0].type = "vrai ou faux";
        el[0].interrupteur = true;
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *c = qobject_cast<QCheckBox *>(v.zones.value(0));
        VERIFIER(c && c->objectName() == "interrupteur" && !c->isChecked());
        if (c) {
            c->click();
            VERIFIER(c->isChecked());
            QImage img(c->sizeHint(), QImage::Format_ARGB32);
            c->resize(c->sizeHint());
            c->render(&img);
            VERIFIER(!img.isNull() && c->sizeHint().width() > 44);
        }
        delete v.vue;
    }
    {   // une zone de fichier ou d'image : un bouton « Choisir un fichier… », qui sait s'il n'accepte que des images
        QVector<ElementVue> el(2);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Photo";
        el[0].type = "image";
        el[1].sorte = ELEMENT_ZONE;
        el[1].texte = "Contrat";
        el[1].type = "fichier";
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *photo = qobject_cast<QPushButton *>(v.zones.value(0)), *contrat = qobject_cast<QPushButton *>(v.zones.value(1));
        VERIFIER(photo && photo->property("fichier").toBool() && photo->property("image").toBool());
        VERIFIER(contrat && contrat->property("fichier").toBool() && !contrat->property("image").toBool());
        VERIFIER(photo && photo->text() == QString::fromUtf8("Choisir un fichier…"));
        delete v.vue;
    }
    {   // le titre garde sa hauteur naturelle dans un aperçu plus haut que son contenu ; le clic droit le renomme
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran de recherche, « Recherche », montre :\n    le texte « t ».\n");
        }
        OngletEcrans o;
        o.resize(1000, 1400);   // bien plus haut que l'écran
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        QLabel *titre = nullptr;
        for (QLabel *l : o.findChildren<QLabel *>()) if (l->text() == "Recherche" && l->property("niveau").toString() == "ecran") titre = l;
        VERIFIER(titre && titre->height() <= titre->sizeHint().height() + 2);
        QMenu *m = o.menu_du_titre();   // les trois tailles, la normale cochée, puis « Renommer le titre… »
        VERIFIER(m->actions().size() == 6 && m->actions()[1]->isChecked() && m->actions()[4]->text() == QString::fromUtf8("Renommer le titre…"));
        delete m;
        const int normal = titre ? titre->sizeHint().height() : 0;
        Geste gt;
        VERIFIER(ecran_taille_titre(dossier.path(), "de recherche", 1, &gt).isEmpty());
        o.montrer(dossier.path());
        QApplication::processEvents();
        titre = nullptr;
        for (QLabel *l : o.findChildren<QLabel *>()) if (l->text() == "Recherche" && l->property("niveau").toString() == "ecran") titre = l;
        VERIFIER(titre && titre->sizeHint().height() > normal);   // en grand : plus haut
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains("L'écran de recherche, « Recherche » en grand, montre :"));
        }
        Geste g;
        VERIFIER(ecran_titre(dossier.path(), "de recherche", "Chercher un membre", &g).isEmpty());
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains("L'écran de recherche, « Chercher un membre » en grand, montre :"));   // la taille reste
    }
    {   // l'unité (§ 22.6) : à côté du champ, du bon côté ; le panneau l'écrit
        QVector<ElementVue> el(2);
        el[0].sorte = el[1].sorte = ELEMENT_ZONE;
        el[0].texte = "Montant";
        el[0].type = el[1].type = "nombre";
        el[0].unite = "CHF";
        el[0].unite_devant = true;
        el[1].texte = "Remise";
        el[1].unite = "%";
        VueEcran v = dessiner_ecran("Saisie", el);
        auto unite_de = [&](int k) -> QLabel * {
            QWidget *c = v.controles.value(k);
            return c ? c->findChild<QLabel *>("unite") : nullptr;
        };
        QLabel *chf = unite_de(0), *pc = unite_de(1);
        QWidget *z0 = v.zones.value(0), *z1 = v.zones.value(1);
        v.vue->resize(500, 300);
        v.vue->show();
        QApplication::processEvents();
        VERIFIER(chf && chf->text() == "CHF" && z0 && chf->geometry().left() < z0->geometry().left());   // devant
        VERIFIER(pc && pc->text() == "%" && z1 && pc->geometry().left() > z1->geometry().left());      // derrière
        delete v.vue;
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un montant (nombre),\n    le texte « t ».\n");
        }
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_ZONE;
        n.texte = "montant";
        n.type = "nombre";
        n.unite = "CHF";
        n.unite_devant = true;
        VERIFIER(ecran_modifier(dossier.path(), "x", 0, n, &g).isEmpty());
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains("    un montant (nombre), avec l'unité « CHF » devant,"));
    }
    {   // le masque (§ 22.6) : la frappe cachée
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Code";
        el[0].type = "texte";
        el[0].masque = true;
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *le = qobject_cast<QLineEdit *>(v.zones.value(0));
        VERIFIER(le && le->echoMode() == QLineEdit::Password);
        delete v.vue;
    }
    {   // les bornes (§ 22.6) : la frappe d'un texte s'arrête à sa longueur ; le panneau les écrit
        QVector<ElementVue> el(1);
        el[0].sorte = ELEMENT_ZONE;
        el[0].texte = "Code";
        el[0].type = "texte";
        el[0].longueur_max = 4;
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *le = qobject_cast<QLineEdit *>(v.zones.value(0));
        VERIFIER(le && le->maxLength() == 4);
        delete v.vue;
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    une quantité (nombre),\n    le texte « t ».\n");
        }
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_ZONE;
        n.texte = QString::fromUtf8("quantité");
        n.type = "nombre";
        n.feminin = true;
        n.borne_min = QString::fromUtf8("−2,5");
        n.borne_max = "99";
        const QString r = ecran_modifier(dossier.path(), "x", 0, n, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains(QString::fromUtf8("    une quantité (nombre), de −2,5 à 99,")));
    }
    {   // la recherche (§ 22.6) : demandée, ou au-delà de vingt objets ; les objets qui contiennent la saisie sont proposés
        QVector<ElementVue> el(3);
        for (auto &e : el) { e.sorte = ELEMENT_ZONE; e.texte = "Membre"; e.type = "membre"; }
        el[0].choix = {"Anne", "Bruno"};
        el[0].recherche = true;
        for (int i = 0; i < 25; i++) el[1].choix << QString("M%1").arg(i);
        el[2].choix = {"Anne", "Bruno"};
        VueEcran v = dessiner_ecran("Saisie", el);
        auto *demandee = qobject_cast<QComboBox *>(v.zones.value(0)), *auto_ = qobject_cast<QComboBox *>(v.zones.value(1)),
             *menu = qobject_cast<QComboBox *>(v.zones.value(2));
        VERIFIER(demandee && demandee->isEditable() && demandee->completer()->filterMode() == Qt::MatchContains);
        VERIFIER(auto_ && auto_->isEditable());
        VERIFIER(menu && !menu->isEditable());   // deux objets, rien de demandé : le menu ordinaire
        delete v.vue;
    }
    {   // l'indication (§ 22.6) : le panneau l'écrit, l'aperçu la montre sous le libellé
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un code (texte),\n    le texte « t ».\n");
        }
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_ZONE;
        n.texte = "code";
        n.type = "texte";
        n.indication = "4 chiffres, sans espace";
        VERIFIER(ecran_modifier(dossier.path(), "x", 0, n, &g).isEmpty());
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly)
                 && QString::fromUtf8(f.readAll()).contains("    un code (texte), avec l'indication « 4 chiffres, sans espace »,"));
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        QLabel *ind = o.findChild<QLabel *>("indication");
        VERIFIER(ind && ind->text() == "4 chiffres, sans espace");
        VERIFIER(o.ecrans().value(0).elements.value(0).indication == "4 chiffres, sans espace");
    }
    {   // le clic droit sur un élément propose d'abord de le supprimer ; sur le fond de l'écran, non
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    le texte « garde »,\n    le texte « part ».\n");
        }
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.montrer(dossier.path());
        QApplication::processEvents();
        QMenu *fond = o.menu_des_champs(QPoint(0, 0), -1);
        bool propose = false;
        for (QAction *x : fond->actions()) propose |= x->text().startsWith("Supprimer");
        VERIFIER(!propose);
        delete fond;
        QMenu *m = o.menu_des_champs(QPoint(0, 0), 1);
        QAction *sup = nullptr;
        for (QAction *x : m->actions()) if (x->text() == QString::fromUtf8("Supprimer « part »")) sup = x;
        VERIFIER(sup != nullptr);
        if (sup) sup->trigger();
        delete m;
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        QFile f(chemin);
        VERIFIER(f.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(f.readAll());
        VERIFIER(t.contains("le texte « garde »") && !t.contains("« part »"));
    }
    {   // le clic droit : les champs des entités ; chacun devient la zone qui lui correspond, là où l'on a cliqué
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un genre, conservé, a :\n    un nom (texte), unique.\n"
                    "Une œuvre, conservée, a :\n    un titre (texte),\n    un genre principal (genre),\n    des genres (genre).\n"
                    "L'écran x montre :\n    en position libre :\n        le texte « t », à 0 de la gauche et 0 du haut.\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        OngletEcrans o;
        o.resize(1000, 700);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        auto choisir = [&](const QString &entite, const QString &champ) {
            o.montrer(dossier.path());
            QApplication::processEvents();
            QWidget *toile = o.controle(0);
            VERIFIER(toile != nullptr);
            if (!toile) return;
            QMenu *m = o.menu_des_champs(toile->mapToGlobal(QPoint(200, 96)));
            QAction *a = nullptr;
            for (QAction *x : m->actions())
                if (x->menu() && x->text() == entite)
                    for (QAction *y : x->menu()->actions()) if (y->text() == champ) a = y;
            VERIFIER(a != nullptr);
            if (a) a->trigger();
            if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
            delete m;
        };
        {   // la palette et le clic droit proposent les mêmes éléments, dans le même ordre, les plus récents compris
            const QStringList attendus = {"Bouton", "Texte", "Zone", "Interrupteur", "Choix multiples", "Fichier", "Son", "Liste",
                                          "Graphique", "Image", "Onglets", "Menu"};
            QStringList palette;
            for (QPushButton *b : o.findChildren<QPushButton *>()) if (attendus.contains(b->text())) palette << b->text();
            VERIFIER(palette == attendus);
            o.montrer(dossier.path());
            QApplication::processEvents();
            QMenu *mc = o.menu_des_champs(o.controle(0)->mapToGlobal(QPoint(10, 10)));
            QStringList proposes;
            QAction *onglets = nullptr;
            for (QAction *x : mc->actions()) {
                if (attendus.contains(x->text())) proposes << x->text();
                if (x->text() == "Onglets") onglets = x;
            }
            VERIFIER(proposes == attendus);
            if (onglets) onglets->trigger();   // sans boîte de dialogue : l'ajout se fait d'un coup
            VERIFIER(lire().contains("les onglets"));
            delete mc;
        }
        choisir(QString::fromUtf8("œuvre"), "un titre (texte)");
        QRegularExpressionMatch m = QRegularExpression("        un titre \\(texte\\), à (\\d+) de la gauche et (\\d+) du haut").match(lire());
        VERIFIER(m.hasMatch() && qAbs(m.captured(1).toInt() - 200) <= 8 && qAbs(m.captured(2).toInt() - 96) <= 8);
        choisir(QString::fromUtf8("œuvre"), "un genre principal (genre)");
        VERIFIER(lire().contains("un genre principal (genre)"));
        choisir(QString::fromUtf8("œuvre"), "des genres (genre)");
        VERIFIER(lire().contains("des genres (genre)"));
        if (!m.hasMatch()) std::printf("%s\n", qPrintable(lire()));
    }
    {   // le graphique (§ 22.11) : fabriqué par la palette, dessiné en exemple dans l'aperçu, rempli par les lignes
        QTemporaryDir dossier;
        const QString chemin = dossier.filePath("p.grym");
        {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("Un état, conservé, a :\n    un nom (texte), unique.\n"
                    "Une tâche, conservée, a :\n    un titre (texte),\n    un état (état), facultatif,\n    une durée (nombre).\n"
                    "L'écran x montre :\n    le texte « t ».\n");
        }
        auto lire = [&]() {
            QFile f(chemin);
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        Geste g;
        ElementNouveau n;
        n.sorte = ELEMENT_GRAPHIQUE;
        n.texte = "tâche";
        n.cle = "état";
        QString r = ecran_ajouter(dossier.path(), "x", n, &g);
        if (!r.isEmpty()) std::printf("résultat : %s\n", qPrintable(r));
        VERIFIER(lire().contains("    le graphique des tâches conservées, par état."));
        n.cle = "état";
        n.somme = "durée";
        n.secteurs = true;
        VERIFIER(ecran_modifier(dossier.path(), "x", 1, n, &g).isEmpty());
        VERIFIER(lire().contains("    le graphique des tâches conservées, par état, avec la somme de la durée, en secteurs."));
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        VERIFIER(o.ecrans().size() == 1 && o.ecrans()[0].elements.value(1).sorte == ELEMENT_GRAPHIQUE
                 && (o.ecrans()[0].elements.value(1).graphique & 6) == 6);
        auto *gr = dynamic_cast<Graphique *>(o.controle(1));
        VERIFIER(gr && gr->libelles().size() == 3);   // l'exemple de l'aperçu
        if (gr) {
            gr->donner({"à faire", "fait"}, {nombre_affiche("1'234.5"), nombre_affiche("12,5")});
            VERIFIER(gr->valeurs() == QVector<double>({1234.5, 12.5}));
            QImage img(gr->size(), QImage::Format_ARGB32);
            gr->render(&img);   // le dessin passe sans accroc
            VERIFIER(!img.isNull());
        }
    }
    {   // les guides : glissé près du bord gauche d'un voisin (20, hors de la grille de 8), le texte s'y colle, trait montré ;
        // avec Alt, ni guide ni grille
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    en position libre :\n        un bouton « A », à 20 de la gauche et 20 du haut,\n"
                "        le texte « bien plus long que le bouton », à 200 de la gauche et 120 du haut.\n"
                "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        auto glisser = [&](int k, QPoint de, Qt::KeyboardModifiers m, bool lacher, bool *guide) {
            QWidget *w = o.controle(k);
            if (!w) return;
            const QPoint depart = w->mapToGlobal(QPoint(w->width() / 2, w->height() / 2));
            const QPointF local = w->mapFromGlobal(depart);
            QMouseEvent appui(QEvent::MouseButtonPress, local, QPointF(depart), Qt::LeftButton, Qt::LeftButton, m);
            QApplication::sendEvent(w, &appui);
            QMouseEvent loin(QEvent::MouseMove, local, QPointF(depart + QPoint(0, 60)), Qt::NoButton, Qt::LeftButton, m);
            QApplication::sendEvent(w, &loin);   // au-delà du seuil d'un glisser, puis là où l'on veut
            QMouseEvent bouge(QEvent::MouseMove, local, QPointF(depart + de), Qt::NoButton, Qt::LeftButton, m);
            QApplication::sendEvent(w, &bouge);
            if (guide) *guide = o.guide_visible() != nullptr;
            if (!lacher) return;
            QMouseEvent lache(QEvent::MouseButtonRelease, local, QPointF(depart + de), Qt::LeftButton, Qt::NoButton, m);
            QApplication::sendEvent(w, &lache);
        };
        o.montrer(dossier.path());
        QApplication::processEvents();
        bool guide = false;
        glisser(2, QPoint(23 - 200, 80), Qt::NoModifier, true, &guide);   // gauche 23 (grille : 24), haut 200
        VERIFIER(guide);
        VERIFIER(o.guide_visible() == nullptr);   // effacés au lâcher
        QFile r(dossier.filePath("p.grym"));
        VERIFIER(r.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(r.readAll());
        r.close();   // refermé : sous Windows, l'atelier ne pourrait pas réécrire un fichier encore ouvert
        VERIFIER(t.contains("le texte « bien plus long que le bouton », à 20 de la gauche et 200 du haut."));
        if (!t.contains("à 20 de la gauche et 200")) std::printf("%s\n", qPrintable(t));
        o.montrer(dossier.path());
        QApplication::processEvents();
        guide = true;
        glisser(2, QPoint(3, 0), Qt::AltModifier, true, &guide);   // Alt : 23 au pixel, pas de guide
        VERIFIER(!guide);
        QFile r2(dossier.filePath("p.grym"));
        VERIFIER(r2.open(QIODevice::ReadOnly));
        VERIFIER(QString::fromUtf8(r2.readAll()).contains("à 23 de la gauche et 200 du haut."));
    }
    {   // agrandir à la souris par le coin, l'événement livré au widget réellement sous la souris (un bouton, une zone)
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    en position libre :\n        un bouton « A », à 16 de la gauche et 16 du haut,\n"
                "        une note (texte), à 16 de la gauche et 80 du haut.\n"
                "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        QString resultat = "pas de geste";
        Geste g;
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        for (int k : {1, 2}) {
            o.montrer(dossier.path());
            QApplication::processEvents();
            QWidget *w = o.controle(k);
            VERIFIER(w != nullptr);
            if (!w) continue;
            const QSize avant = w->size();
            const QPoint coin = w->mapToGlobal(QPoint(w->width() - 3, w->height() - 3));
            QWidget *sous = QApplication::widgetAt(coin);
            if (!sous) sous = w->childAt(w->width() - 3, w->height() - 3);
            if (!sous) sous = w;
            (void)avant;
            const QPointF local = sous->mapFromGlobal(coin);
            QMouseEvent appui(QEvent::MouseButtonPress, local, QPointF(coin), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &appui);
            QMouseEvent bouge(QEvent::MouseMove, local, QPointF(coin + QPoint(40, 30)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, local, QPointF(coin + QPoint(40, 30)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &lache);
            if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            const QString t = QString::fromUtf8(r.readAll());
            VERIFIER(t.contains(k == 1 ? "un bouton « A », à 16 de la gauche et 16 du haut, large de" : "une note (texte), à 16 de la gauche et 80 du haut, large de"));
        }
        // le bord droit seul : la largeur, pas la hauteur ; au survol, le curseur l'annonce
        o.montrer(dossier.path());
        QApplication::processEvents();
        if (QWidget *w = o.controle(2)) {
            const QPoint bord = w->mapToGlobal(QPoint(w->width() - 4, w->height() / 2 - 8));
            QWidget *sous = w->childAt(w->mapFromGlobal(bord));
            if (!sous) sous = w;
            const QPointF local = sous->mapFromGlobal(bord);
            QMouseEvent survol(QEvent::MouseMove, local, QPointF(bord), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &survol);
            VERIFIER(sous->cursor().shape() == Qt::SizeHorCursor);
            const int h = w->height();
            QMouseEvent appui(QEvent::MouseButtonPress, local, QPointF(bord), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &appui);
            QMouseEvent bouge(QEvent::MouseMove, local, QPointF(bord + QPoint(48, 40)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &bouge);
            VERIFIER(w->height() == h);
            QMouseEvent lache(QEvent::MouseButtonRelease, local, QPointF(bord + QPoint(48, 40)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(sous, &lache);
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            VERIFIER(QString::fromUtf8(r.readAll()).contains("une note (texte), à 16 de la gauche et 80 du haut, large de 232, haute de 80."));
        }
        // un écran décrit : glisser un élément le passe en position libre, l'élément à sa nouvelle place ; un fantôme
        // et la grille pendant le geste ; les autres gardent ce qu'on voit
        {
            QFile d(dossier.filePath("p.grym"));
            VERIFIER(d.open(QIODevice::WriteOnly | QIODevice::Truncate));
            d.write("L'écran d'accueil montre :\n    le texte « t »,\n    un bouton « A ».\n"
                    "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        }
        o.montrer(dossier.path());
        QApplication::processEvents();
        if (QWidget *w = o.controle(1)) {
            const QPoint milieu = w->mapToGlobal(QPoint(w->width() / 2, w->height() / 2));
            const QPointF local = w->mapFromGlobal(milieu);
            QMouseEvent appui(QEvent::MouseButtonPress, local, QPointF(milieu), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &appui);
            QMouseEvent bouge(QEvent::MouseMove, local, QPointF(milieu + QPoint(200, 40)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &bouge);
            VERIFIER(o.grille_visible() != nullptr);
            QMouseEvent lache(QEvent::MouseButtonRelease, local, QPointF(milieu + QPoint(200, 40)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(w, &lache);
            if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            const QString t = QString::fromUtf8(r.readAll());
            VERIFIER(t.contains("    en position libre :\n        le texte « t », à 0 de la gauche et 0 du haut,"));
            QRegularExpressionMatch m = QRegularExpression("un bouton « A », à (\\d+) de la gauche et (\\d+) du haut").match(t);
            VERIFIER(m.hasMatch() && m.captured(1).toInt() >= 192 && m.captured(2).toInt() >= 40);
            if (!m.hasMatch() || m.captured(1).toInt() < 232) std::printf("%s\n", qPrintable(t));
        }
        // un élément dans un groupe d'un écran décrit : c'est le groupe qui suit le geste (seul le premier niveau a une place)
        {
            QFile d(dossier.filePath("p.grym"));
            VERIFIER(d.open(QIODevice::WriteOnly | QIODevice::Truncate));
            d.write("L'écran d'accueil montre :\n    le texte « t »,\n    le groupe « G » :\n        le texte « dedans ».\n");
        }
        o.montrer(dossier.path());
        QApplication::processEvents();
        if (QWidget *w = o.controle(2)) {
            const QPoint milieu = w->mapToGlobal(QPoint(w->width() / 2, w->height() / 2));
            const QPointF local = w->mapFromGlobal(milieu);
            QMouseEvent appui(QEvent::MouseButtonPress, local, QPointF(milieu), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &appui);
            QMouseEvent bouge(QEvent::MouseMove, local, QPointF(milieu + QPoint(240, 0)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &bouge);
            QMouseEvent lache(QEvent::MouseButtonRelease, local, QPointF(milieu + QPoint(240, 0)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(w, &lache);
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            const QString t = QString::fromUtf8(r.readAll());
            QRegularExpressionMatch m = QRegularExpression("le groupe « G », à (\\d+) de la gauche").match(t);
            VERIFIER(m.hasMatch() && m.captured(1).toInt() >= 232);
            if (!m.hasMatch() || m.captured(1).toInt() < 232) std::printf("GROUPE %s\n", qPrintable(t));
            VERIFIER(t.contains("        le texte « dedans ».") || t.contains("            le texte « dedans »"));
            if (!m.hasMatch() || m.captured(1).toInt() < 232) std::printf("%s\n", qPrintable(t));
        }
        // Maj + flèche sur un élément d'un écran décrit, la touche livrée à l'aperçu qui a pris le focus au clic
        o.activateWindow();
        QApplication::processEvents();
        {
            QFile d(dossier.filePath("p.grym"));
            VERIFIER(d.open(QIODevice::WriteOnly | QIODevice::Truncate));
            d.write("L'écran d'accueil montre :\n    le texte « t »,\n    un bouton « A ».\n"
                    "Quand on clique sur « A » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        }
        o.montrer(dossier.path());
        QApplication::processEvents();
        if (QWidget *w = o.controle(1)) {
            const QPoint milieu = w->mapToGlobal(QPoint(w->width() / 2, w->height() / 2));
            QMouseEvent appui(QEvent::MouseButtonPress, w->mapFromGlobal(milieu), QPointF(milieu), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w, &appui);
            QMouseEvent lache(QEvent::MouseButtonRelease, w->mapFromGlobal(milieu), QPointF(milieu), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(w, &lache);
            QWidget *f = QApplication::focusWidget();
            VERIFIER(f != nullptr);
            QKeyEvent fleche(QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
            if (f) QApplication::sendEvent(f, &fleche);
            QFile r(dossier.filePath("p.grym"));
            VERIFIER(r.open(QIODevice::ReadOnly));
            VERIFIER(QString::fromUtf8(r.readAll()).contains("en position libre :"));
        }
    }

    // A4-c dans l'onglet : choisir un bouton, changer son libellé, « Appliquer » : le geste renomme aussi l'événement
    {
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    le texte « Bonjour »,\n    un bouton « OK ».\n"
                "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        OngletEcrans o;
        o.show();
        o.montrer(dossier.path());
        VERIFIER(o.ecrans().size() == 1 && o.ecrans()[0].elements[1].evenement_ecrit
                 == "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.");
        Geste g;
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        o.choisir_element(1);
        QApplication::processEvents();
        QLineEdit *libelle = nullptr;
        for (QLineEdit *l : o.findChildren<QLineEdit *>()) if (l->text() == "OK" && l->isVisible()) libelle = l;
        VERIFIER(libelle != nullptr);
        if (libelle) libelle->setText("Terminer");
        for (QPushButton *b : o.findChildren<QPushButton *>()) if (b->text() == "Appliquer" && b->isVisible()) b->click();
        if (!resultat.isEmpty()) std::printf("résultat : %s\n", qPrintable(resultat));
        VERIFIER(resultat.isEmpty());
        QFile r(dossier.filePath("p.grym"));
        VERIFIER(r.open(QIODevice::ReadOnly));
        const QString t = QString::fromUtf8(r.readAll());
        VERIFIER(t.contains("un bouton « Terminer »") && t.contains("Quand on clique sur « Terminer » dans l'écran d'accueil"));
    }

    // A4-d : déplacer (ordre, côte à côte créé, l'un sous l'autre dans une rangée, bloc réduit à un élément retiré)
    {
        QTemporaryDir dossier;
        auto lire = [&]() {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran d'accueil montre :\n    le texte « A »,\n    le texte « B »,\n    le texte « C »,\n    un bouton « OK ».\n"
                    "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        }
        const QString d = dossier.path(), e = "d'accueil";
        Geste g;
        auto declaration = [&]() { const QString t = lire(); return t.left(t.indexOf("Quand on")); };
        VERIFIER(ecran_deplacer(d, e, 2, 0, DEPOT_AVANT, &g).isEmpty());   // C au-dessus de A
        VERIFIER(declaration() == "L'écran d'accueil montre :\n    le texte « C »,\n    le texte « A »,\n    le texte « B »,\n"
                                  "    un bouton « OK ».\n");
        VERIFIER(ecran_deplacer(d, e, 2, 0, DEPOT_DROITE, &g).isEmpty());   // B à droite de C : un bloc côte à côte
        VERIFIER(declaration() == "L'écran d'accueil montre :\n    côte à côte :\n        le texte « C »,\n        le texte « B »,\n"
                                  "    le texte « A »,\n    un bouton « OK ».\n");
        VERIFIER(ecran_deplacer(d, e, 4, 1, DEPOT_GAUCHE, &g).isEmpty());   // A à gauche de C, dans la même rangée
        VERIFIER(declaration() == "L'écran d'accueil montre :\n    côte à côte :\n        le texte « A »,\n        le texte « C »,\n"
                                  "        le texte « B »,\n    un bouton « OK ».\n");
        VERIFIER(ecran_deplacer(d, e, 5, 2, DEPOT_APRES, &g).isEmpty());   // OK sous C : l'un sous l'autre, dans la rangée
        VERIFIER(declaration() == "L'écran d'accueil montre :\n    côte à côte :\n        le texte « A »,\n        l'un sous l'autre :\n"
                                  "            le texte « C »,\n            un bouton « OK »,\n        le texte « B ».\n");
        VERIFIER(analyser_source(lire(), false, dossier.filePath("p.grym")).message.isEmpty());
        // sortir B de la rangée, sous le bouton : la rangée réduite à C disparaît
        {
            QFile f(dossier.filePath("p.grym"));
            VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("L'écran d'accueil montre :\n    côte à côte :\n        le texte « C »,\n        le texte « B »,\n"
                    "    le texte « A »,\n    un bouton « OK ».\n"
                    "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        }
        VERIFIER(ecran_deplacer(d, e, 2, 5, DEPOT_APRES, &g).isEmpty());
        VERIFIER(declaration() == "L'écran d'accueil montre :\n    le texte « C »,\n    le texte « A »,\n    un bouton « OK »,\n"
                                  "    le texte « B ».\n");
        VERIFIER(ecran_deplacer(d, e, 0, 0, DEPOT_AVANT, &g) == "Rien à déplacer.");
    }

    // A4-d dans l'onglet : la zone de dépôt, et un dépôt qui devient le geste de déplacement
    {
        VERIFIER(OngletEcrans::cote_de_depot(QSize(200, 40), QPointF(10, 20)) == DEPOT_GAUCHE);
        VERIFIER(OngletEcrans::cote_de_depot(QSize(200, 40), QPointF(190, 20)) == DEPOT_DROITE);
        VERIFIER(OngletEcrans::cote_de_depot(QSize(200, 40), QPointF(100, 10)) == DEPOT_AVANT);
        VERIFIER(OngletEcrans::cote_de_depot(QSize(200, 40), QPointF(100, 30)) == DEPOT_APRES);
        QTemporaryDir dossier;
        QFile f(dossier.filePath("p.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran d'accueil montre :\n    le texte « A »,\n    le texte « B »,\n    un bouton « OK ».\n"
                "Quand on clique sur « OK » dans l'écran d'accueil :\n    Fermer l'écran.\n");
        f.close();
        OngletEcrans o;
        o.resize(900, 600);
        o.show();
        o.montrer(dossier.path());
        QApplication::processEvents();
        Geste g;
        QString resultat = "pas de geste";
        QObject::connect(&o, &OngletEcrans::geste, [&](const std::function<QString(Geste *)> &faire) { resultat = faire(&g); });
        QWidget *a = o.controle(0);
        auto *mime = new QMimeData;
        mime->setData("application/x-grymoir-element", "1");   // B, lâché sur le quart droit de A
        const QPoint ici(a->width() - 2, a->height() / 2);
        QDragEnterEvent entree(ici, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);   // Qt n'accepte un dépôt
        QApplication::sendEvent(a, &entree);                                                    // qu'après l'entrée
        QDragMoveEvent survol(ici, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(a, &survol);
        QDropEvent depot(QPointF(ici), Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(a, &depot);
        if (!resultat.isEmpty()) std::printf("dépôt : %s\n", qPrintable(resultat));
        VERIFIER(resultat.isEmpty());
        QFile r(dossier.filePath("p.grym"));
        VERIFIER(r.open(QIODevice::ReadOnly));
        VERIFIER(QString::fromUtf8(r.readAll()).startsWith("L'écran d'accueil montre :\n    côte à côte :\n        le texte « A »,\n"
                                                           "        le texte « B »,\n    un bouton « OK ».\n"));
        delete mime;
    }


    // --- A5 : les projets et leurs fichiers (docs/atelier.md, § 5 quater) ---
    {   // Nouveau projet : dossier, programme, programme principal ; jamais par-dessus un dossier existant
        QTemporaryDir d;
        QString erreur;
        const QString p = creer_projet(d.filePath("Documents/GrymoiR"), "Gestion de projet", &erreur);
        VERIFIER(p == QDir(d.filePath("Documents/GrymoiR")).filePath("Gestion de projet"));
        QFile f(QDir(p).filePath("Gestion de projet.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly) && f.readAll() == "Remarque : Gestion de projet, le programme principal.\n");
        FichierProjet fp;
        fp.lire(p);
        VERIFIER(fp.programme_principal == "Gestion de projet.grym");
        VERIFIER(analyser_source(QString("Remarque : Gestion de projet, le programme principal.\n"), false).message.isEmpty());
        VERIFIER(creer_projet(d.filePath("Documents/GrymoiR"), "Gestion de projet", &erreur).isEmpty()
                 && erreur.contains("jamais par-dessus"));
        VERIFIER(creer_projet(d.path(), "a/b", &erreur).isEmpty() && creer_projet(d.path(), "  ", &erreur).isEmpty());
        VERIFIER(creer_projet(d.path(), ".cache", &erreur).isEmpty() && creer_projet(d.path(), "« x »", &erreur).isEmpty());
    }
    {   // Projets récents : en tête, sans doublon, huit au plus
        QStringList l;
        for (int k = 0; k < 10; k++) l = recents_avec(l, QString("/p/%1").arg(k));
        // le chemin absolu de « /p/9 » : sous Windows, il prend la lettre du disque (« D:/p/9 »)
        auto a = [](const char *c) { return QFileInfo(QString(c)).absoluteFilePath(); };
        VERIFIER(l.size() == 8 && l.first() == a("/p/9") && l.last() == a("/p/2"));
        l = recents_avec(l, "/p/5");
        VERIFIER(l.size() == 8 && l.first() == a("/p/5") && l.count(a("/p/5")) == 1 && l.at(1) == a("/p/9"));
    }
    {   // Renommer : les « Utiliser » suivent (sous-dossier, forme compacte), la base suit le programme, tout s'annule
        QTemporaryDir dossier;
        auto ecrire = [&](const QString &nom, const QByteArray &texte) {
            QDir().mkpath(QFileInfo(dossier.filePath(nom)).absolutePath());
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write(texte);
        };
        auto lire = [&](const QString &nom) {
            QFile f(dossier.filePath(nom));
            VERIFIER(f.open(QIODevice::ReadOnly));
            return QString::fromUtf8(f.readAll());
        };
        auto existe = [&](const QString &nom) { return QFileInfo::exists(dossier.filePath(nom)); };
        ecrire("donnees.grym", "Un membre, conservé, a : un nom (texte), unique.\n");
        const QString prog = "Remarque : l'association.\nUtiliser « donnees ».\nUtiliser « ecrans/fiches ».\n"
                             "Afficher le nombre de membres conservés.\n";
        ecrire("assoc.grym", prog.toUtf8());
        ecrire("ecrans/fiches.grym", "Utiliser « ../donnees ».\nLe double d'un n vaut n × 2.\n");
        ecrire("outils.grymc", "_utiliser « donnees »\n");
        ecrire("assoc.grymd", "BASE");
        ecrire("assoc.grymd-journal", "JOURNAL");
        ecrire("projet.grymatelier", "programme principal : assoc.grym\n");
        VERIFIER(utilisateurs_de(dossier.path(), dossier.filePath("donnees.grym")).size() == 3);
        VERIFIER(utilisateurs_de(dossier.path(), dossier.filePath("assoc.grym")).isEmpty());

        Geste g;
        QString arrivee;
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "membres", &g, &arrivee).isEmpty());
        VERIFIER(arrivee == QDir(dossier.path()).filePath("membres.grym") && existe("membres.grym") && !existe("donnees.grym"));
        VERIFIER(lire("assoc.grym") == "Remarque : l'association.\nUtiliser « membres ».\nUtiliser « ecrans/fiches ».\n"
                                       "Afficher le nombre de membres conservés.\n");
        VERIFIER(lire("ecrans/fiches.grym").startsWith("Utiliser « ../membres ».\n"));
        VERIFIER(lire("outils.grymc") == "_utiliser « membres »\n");
        VERIFIER(g.avant.size() == 3 && g.renommes.size() == 1);
        // annuler : le nom revient d'abord, puis chaque fichier, octet pour octet
        VERIFIER(annuler_geste(g).isEmpty());
        VERIFIER(existe("donnees.grym") && !existe("membres.grym") && lire("assoc.grym") == prog);
        VERIFIER(lire("ecrans/fiches.grym").startsWith("Utiliser « ../donnees ».\n") && lire("outils.grymc") == "_utiliser « donnees »\n");

        // le programme emporte sa base, son journal, et reste le programme principal
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("assoc.grym"), "association.grym", &g, &arrivee).isEmpty());
        VERIFIER(existe("association.grym") && existe("association.grymd") && existe("association.grymd-journal"));
        VERIFIER(!existe("assoc.grymd") && !existe("assoc.grymd-journal") && lire("association.grymd") == "BASE");
        FichierProjet fp;
        fp.lire(dossier.path());
        VERIFIER(fp.programme_principal == "association.grym");
        VERIFIER(annuler_geste(g).isEmpty());
        fp.lire(dossier.path());
        VERIFIER(existe("assoc.grymd") && existe("assoc.grymd-journal") && fp.programme_principal == "assoc.grym");

        // refus : nom pris (l'une ou l'autre forme), base prise, extension changée, dossier, rien à changer
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "outils", &g, &arrivee).contains("jamais écrasé"));
        ecrire("autre.grymd", "AUTRE");
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("assoc.grym"), "autre", &g, &arrivee).contains("une base n'est jamais écrasée"));
        VERIFIER(lire("autre.grymd") == "AUTRE" && existe("assoc.grym"));
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "x.grymc", &g, &arrivee).contains("grym traduire"));
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "a/b", &g, &arrivee).contains("sans dossier"));
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "donnees", &g, &arrivee) == "Rien à changer.");

        // un nom qui casserait l'analyse est défait : ici, un fichier cassé ailleurs reste cassé, sans bloquer
        ecrire("casse.grym", "Afficher (.\n");
        VERIFIER(renommer_fichier(dossier.path(), dossier.filePath("donnees.grym"), "membres", &g, &arrivee).isEmpty());
        VERIFIER(annuler_geste(g).isEmpty() && existe("donnees.grym"));

        // corbeille : refusée si un autre fichier l'utilise, en le nommant ; le programme principal s'efface
        QString avis;
        const QString refus = supprimer_fichier(dossier.path(), dossier.filePath("donnees.grym"), &avis);
        VERIFIER(refus.contains("est utilisé par") && refus.contains("« assoc.grym »") && refus.contains("« ecrans/fiches.grym »"));
        VERIFIER(existe("donnees.grym"));
        // Sans ~/.local/share, Qt 6.4 a rangé la corbeille dans le dossier courant (files/, info/), constaté le
        // 10 octobre 2026 dans un conteneur Linux : on le crée d'abord.
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
        const bool corbeille = QFile::moveToTrash(dossier.filePath("casse.grym"));
        if (corbeille) {   // une corbeille existe sur ce système
            VERIFIER(supprimer_fichier(dossier.path(), dossier.filePath("assoc.grym"), &avis).isEmpty());
            VERIFIER(!existe("assoc.grym") && existe("assoc.grymd") && avis.contains("reste dans le dossier"));
            fp.lire(dossier.path());
            VERIFIER(fp.programme_principal.isEmpty());
        }
    }

    {   // Une fiche déduite (§ 22.3) : l'état en étiquette (§ 16.15), le courriel et le site en liens (§ 22.13)
        QVector<ElementVue> el(4);
        for (auto &e : el) e.sorte = ELEMENT_TEXTE;
        el[0].texte = QString::fromUtf8("État : actif");
        el[0].valeur_depuis = 7;
        el[0].etiquette = 'v';
        el[1].texte = "Courriel : anne+club@tilleul.ch";
        el[1].valeur_depuis = 11;
        el[1].lien = LIEN_COURRIEL;
        el[2].texte = "Site : https://tilleul.ch/?a=1&b=2";
        el[2].valeur_depuis = 7;
        el[2].lien = LIEN_WEB;
        el[3].texte = "Site : javascript:alert(1)";   // une adresse sans http(s) : jamais un lien
        el[3].valeur_depuis = 7;
        el[3].lien = LIEN_WEB;
        VueEcran v = dessiner_ecran("Anne", el);
        auto *etat = qobject_cast<QLabel *>(v.controles[0]);
        auto *courriel = qobject_cast<QLabel *>(v.controles[1]);
        auto *site = qobject_cast<QLabel *>(v.controles[2]);
        auto *faux = qobject_cast<QLabel *>(v.controles[3]);
        VERIFIER(etat && etat->text().startsWith(QString::fromUtf8("État : <span style=\"background-color:#d7f0dd;color:#1e5b2e")));
        VERIFIER(!etat->openExternalLinks());
        VERIFIER(courriel && courriel->text() == "Courriel : <a href=\"mailto:anne+club@tilleul.ch\">anne+club@tilleul.ch</a>");
        VERIFIER(courriel->openExternalLinks());
        VERIFIER(site && site->text() == "Site : <a href=\"https://tilleul.ch/?a=1&amp;b=2\">https://tilleul.ch/?a=1&amp;b=2</a>");
        VERIFIER(faux && !faux->text().contains("<a") && !faux->openExternalLinks());
        VERIFIER(lien_html(QString::fromUtf8("é l@x.ch"), LIEN_COURRIEL).startsWith("<a href=\"mailto:%C3%A9%20l@x.ch\">"));
        delete v.vue;
    }

    {   // Les sons (§ 15.7) : reconnus à leur signature ; le lecteur ne s'active qu'avec un son ; l'enregistreur annonce
        // le format qu'il écrirait ici (rien à vérifier sans micro : le conteneur n'en a pas)
        QByteArray wav("RIFF\x24\0\0\0WAVEfmt ", 16);
        wav += QByteArray(28, '\0');
        VERIFIER(octets_de_son(wav) && octets_de_son(QByteArray("\0\0\0\x18" "ftypM4A ", 12)) && octets_de_son("OggS....")
                 && octets_de_son("fLaC....") && !octets_de_son(QByteArray("\x89PNG\r\n\x1a\n", 8)) && !octets_de_son(""));
        LecteurSon l;
        VERIFIER(!l.bouton()->isEnabled() && !l.a_un_son());
        l.donner(wav, "memo.wav");
        VERIFIER(l.bouton()->isEnabled() && l.a_un_son() && l.nom_du_son() == "memo.wav");
        l.donner(QByteArray(), QString());
        VERIFIER(!l.bouton()->isEnabled());
        const QString ext = EnregistreurSon::extension_choisie();
        std::printf("enregistrement sur ce système : %s\n", ext.isEmpty() ? "aucun format" : qPrintable(ext));
        VERIFIER(ext.isEmpty() || QStringList({"m4a", "ogg", "flac", "wav"}).contains(ext));

        // la fiche déduite (§ 22.3) : un son devient un lecteur, une image une image, sous « Libellé : valeur »
        QVector<ElementVue> el(2);
        el[0].sorte = el[1].sorte = ELEMENT_TEXTE;
        el[0].texte = QString::fromUtf8("Mémo : memo.wav");
        el[0].valeur_depuis = 7;
        el[0].octets = wav;
        QImage img(4, 4, QImage::Format_RGB32);
        img.fill(Qt::red);
        QByteArray png;
        QBuffer tampon(&png);
        tampon.open(QIODevice::WriteOnly);
        img.save(&tampon, "PNG");
        el[1].texte = "Photo : p.png";
        el[1].valeur_depuis = 8;
        el[1].octets = png;
        VueEcran v = dessiner_ecran("Visite", el);
        auto *lf = v.controles[0] ? v.controles[0]->findChild<LecteurSon *>("lecteur-fiche") : nullptr;
        VERIFIER(lf && lf->a_un_son() && lf->bouton()->isEnabled());
        VERIFIER(v.controles[1] && !v.controles[1]->findChild<LecteurSon *>() && v.controles[1]->findChildren<QLabel *>().size() == 2);
        delete v.vue;
    }

    {   // Une zone (son) dans la fenêtre d'exécution (§ 15.7) : « Écouter » et « Enregistrer » à côté du choix de fichier ;
        // un enregistrement fait le changement de la zone, comme un fichier choisi ; le son affiché se joue depuis le fil
        QTemporaryDir dossier;
        const QString prog = dossier.filePath("p.grym");
        {
            QFile f(prog);
            VERIFIER(f.open(QIODevice::WriteOnly));
            f.write("L'écran x montre :\n    un mémo (son), facultatif,\n    un bouton « OK ».\n"
                    "Quand on clique sur « OK » dans l'écran x :\n    Afficher le format du mémo de l'écran.\n"
                    "    Afficher le mémo de l'écran.\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        }
        Execution e(prog);
        e.show();
        e.demarrer();
        auto attendre = [&](const std::function<bool()> &cond) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < 15000 && !cond()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            return cond();
        };
        auto ok = [&]() -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == "OK" && b->isVisible() && b->isEnabled()) return b;
            return nullptr;
        };
        VERIFIER(attendre([&] { return ok() != nullptr; }));
        auto *micro = e.findChild<EnregistreurSon *>();
        LecteurSon *lecteur = nullptr;
        for (LecteurSon *x : e.findChildren<LecteurSon *>()) if (x->isVisible()) lecteur = x;   // pas celui, caché, du fil
        VERIFIER(micro && micro->isVisible() && lecteur && !lecteur->a_un_son());
        if (micro && micro->enregistre && lecteur) {
            QByteArray wav("RIFF\x24\0\0\0WAVEfmt ", 16);
            wav += QByteArray(28, '\0');
            micro->enregistre(wav, "enregistrement-2026-10-18-1432.wav");   // ce que rend la fin d'un enregistrement
            VERIFIER(lecteur->a_un_son());
            auto bouton_son = [&]() -> QPushButton * {   // la machine le décrit par sa taille : 44 octets
                for (QPushButton *b : e.findChildren<QPushButton *>())
                    if (b->text().startsWith(QString::fromUtf8("un fichier de 44 octets"))) return b;
                return nullptr;
            };
            VERIFIER(attendre([&] { return bouton_son() != nullptr; }));   // la machine a reçu le son, et le montre
            VERIFIER(lecteur->a_un_son());   // sa description à elle : le son reste écoutable
            if (ok()) ok()->click();
            auto *fil = e.findChild<QTextBrowser *>();
            VERIFIER(fil && attendre([&] { return fil->toPlainText().contains(QString::fromUtf8("Écouter « ")); }));
            VERIFIER(fil && fil->toPlainText().contains("WAV") && fil->toHtml().contains("son:0"));
        }
    }

    // Un formulaire demandé depuis un écran (« Nouveau patient » dans la séance) : la question se voit sous l'écran,
    // avec une hauteur réelle ; elle restait repliée à zéro (19 octobre 2026)
    {
        QTemporaryDir d;
        const QString prog = d.filePath("q.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Un client, conservé, a :\n    un nom (texte), unique,\n    une ville (texte), facultative.\n"
                "L'écran x montre :\n    un bouton « Nouveau ».\n"
                "Quand on clique sur « Nouveau » dans l'écran x :\n    Le n vaut un nouveau client saisi.\n"
                "    Conserver le n.\n    Fermer l'écran.\n"
                "Ouvrir l'écran x.\nAfficher le nombre de clients conservés.\n");
        f.close();
        Execution e(prog);
        e.resize(1000, 800);
        e.show();
        e.demarrer();
        auto trouver = [&](const char *texte) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == QString::fromUtf8(texte) && b->isVisible()) return b;
            return nullptr;
        };
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 15000 && !trouver("Nouveau")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(trouver("Nouveau") != nullptr);
        QPushButton *envoyer = nullptr;
        // le clic ne compte qu'une fois l'écran en attente : on le répète jusqu'à la question
        while (z.elapsed() < 15000 && !((envoyer = trouver("Envoyer")) && envoyer->isEnabled())) {
            if (trouver("Nouveau")) trouver("Nouveau")->click();
            QApplication::processEvents(QEventLoop::AllEvents, 50);
        }
        QApplication::processEvents(QEventLoop::AllEvents, 50);
        VERIFIER(envoyer && envoyer->isEnabled());
        // le champ « Nom » est visible, et pas écrasé à zéro pixel
        QLineEdit *nom = nullptr;
        for (QLineEdit *l : e.findChildren<QLineEdit *>()) if (l->isEnabled() && !qobject_cast<QComboBox *>(l->parent())) { nom = l; break; }
        VERIFIER(nom && nom->isVisible() && nom->visibleRegion().boundingRect().height() > 10);
        if (nom) nom->setText("Ana");
        if (envoyer) envoyer->click();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 15000 && !fil().contains("Terminé") && !fil().contains("\n1")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(fil().contains("1"));
        e.close();
    }

    // Une zone (date) a son calendrier : le jour choisi s'écrit « 15.03.2027 » et la zone change (19 octobre 2026)
    {
        QTemporaryDir d;
        const QString prog = d.filePath("c.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran x montre :\n    une échéance (date), facultative,\n    un bouton « Fini ».\n"
                "Quand on change l'échéance dans l'écran x :\n    Afficher « choisi » puis l'échéance de l'écran.\n"
                "Quand on clique sur « Fini » dans l'écran x :\n    Fermer l'écran.\n"
                "Ouvrir l'écran x.\n");
        f.close();
        Execution e(prog);
        e.resize(1000, 800);
        e.show();
        e.demarrer();
        QAction *cal = nullptr;
        QElapsedTimer z;
        z.start();
        auto attend = [&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) return true;
            return false;
        };
        while (z.elapsed() < 15000 && !(cal = e.findChild<QAction *>("calendrier"))) QApplication::processEvents(QEventLoop::AllEvents, 20);
        while (z.elapsed() < 15000 && !attend()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(cal != nullptr);
        if (cal) cal->trigger();
        QApplication::processEvents(QEventLoop::AllEvents, 50);
        QCalendarWidget *grille = nullptr;
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *c = w->findChild<QCalendarWidget *>("calendrier")) grille = c;
        VERIFIER(grille != nullptr);
        if (grille) {
            VERIFIER(grille->firstDayOfWeek() == Qt::Monday);
            emit grille->clicked(QDate(2027, 3, 15));
        }
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 15000 && !fil().contains("choisi 15.03.2027")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(fil().contains("choisi 15.03.2027"));
        e.close();
    }

    // Une zone (son) dans un écran : le bouton du micro, « ● Dicter », est actif quand l'écran attend ; il restait grisé
    // (19 octobre 2026, la séance de Cabinet)
    {
        QTemporaryDir d;
        const QString prog = d.filePath("m.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran x montre :\n    un mémo (son), facultatif,\n    un bouton « Fini ».\n"
                "Quand on clique sur « Fini » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto dicter = [&]() -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->text() == QString::fromUtf8("● Dicter")) return b;
            return nullptr;
        };
        auto attend = [&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) return true;
            return false;
        };
        while (z.elapsed() < 15000 && !(dicter() && attend())) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents(QEventLoop::AllEvents, 50);
        VERIFIER(dicter() != nullptr);
        VERIFIER(dicter() && dicter()->isEnabled());
        e.close();
    }

    // Le micro se demande à l'ouverture d'un programme qui a un son, et seulement alors (19 octobre 2026)
    for (int avec = 0; avec < 2; avec++) {
        QTemporaryDir d;
        const QString prog = d.filePath("p.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(avec ? "Une visite, conservée, a :\n    un mémo (son), facultatif.\nAfficher « prêt ».\n"
                     : "Une visite, conservée, a :\n    une note (texte), facultative.\nAfficher « prêt ».\n");
        f.close();
        Execution e(prog);
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 15000 && !fil().contains(QString::fromUtf8("prêt"))) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents(QEventLoop::AllEvents, 50);
        VERIFIER(e.property("micro_demande").toBool() == (avec == 1));
        e.close();
    }

    // Le texte calculé (2.24) : l'atelier le montre, relu à chaque attente
    {
        QTemporaryDir d;
        const QString prog = d.filePath("t.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran x montre :\n    une ville (texte), facultative,\n    le texte \"Ville : \" suivi de la ville de l'écran,\n"
                "    un bouton « Fini ».\nQuand on ouvre l'écran x :\n    La ville de l'écran devient « Bulle ».\n"
                "Quand on clique sur « Fini » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto vu = [&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("Ville : Bulle")) return true;
            return false;
        };
        while (z.elapsed() < 15000 && !vu()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(vu());
        e.close();
    }

    // Un document (2.25) : un vrai PDF, enregistré, et l'aperçu demandé (sans l'ouvrir : GRYMOIR_SANS_APERCU)
    {
        qputenv("GRYMOIR_SANS_APERCU", "1");
        QTemporaryDir d;
        const QString prog = d.filePath("doc.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("La personne vaut « Anne ».\n"
                "Le document de reçu, « Reçu », montre :\n    le texte \"Pour \" suivi de la personne,\n    le texte « Merci ».\n"
                "Enregistrer le document de reçu dans « recu.pdf ».\nOuvrir le document de reçu.\n"
                "Le s vaut un saut de ligne.\n"
                "La charge vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s "
                "suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s "
                "suivi du s suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s "
                "suivi du s suivi du s suivi du s suivi du s suivi du s suivi du s suivi du s "
                "suivi de « 50.00 » suivi du s suivi de « CHF » suivi du s "
                "suivi du s suivi du s suivi du s suivi du s suivi du s suivi du s suivi du s "
                "suivi de « NON » suivi du s suivi du s suivi du s suivi de « EPD ».\n"
                "Le document de facture montre :\n    le texte « Facture »,\n    la section paiement de la charge.\n"
                "Enregistrer le document de facture dans « facture.pdf ».\nAfficher « fini ».\n");
        f.close();
        Execution e(prog);
        e.placer_ecriture(d.path());
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 20000 && !fil().contains("fini")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        QFile pdf(d.filePath("recu.pdf"));
        VERIFIER(pdf.open(QIODevice::ReadOnly));
        VERIFIER(pdf.read(5) == "%PDF-");
        QFile facture(d.filePath("facture.pdf"));   // la section paiement d'une QR-facture (2.28) : la page se fait
        VERIFIER(facture.open(QIODevice::ReadOnly) && facture.read(5) == "%PDF-" && facture.size() > 2000);
        const QString montre = e.property("dernier_document").toString();
        VERIFIER(!montre.isEmpty() && QFile::exists(montre));
    }
    // « Ouvrir » un fichier (2.26) : montré sous son nom d'origine, pour la visionneuse qui va avec
    {
        QTemporaryDir d;
        { QFile t(d.filePath("ticket.png")); VERIFIER(t.open(QIODevice::WriteOnly)); t.write("pas une vraie image"); }
        const QString prog = d.filePath("o.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("Le t vaut le fichier « ticket.png ».\nOuvrir le t.\nAfficher « fini ».\n");
        f.close();
        Execution e(prog);
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 20000 && !fil().contains("fini")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        const QString montre = e.property("dernier_document").toString();
        VERIFIER(montre.endsWith("/ticket.png") && QFile::exists(montre));
        e.close();
        e.close();
    }

    // « avec le choix d'un dossier » (2.32) : l'icône au bout du champ, qui ouvre le sélecteur de dossiers
    {
        QTemporaryDir d;
        const QString prog = d.filePath("dossier.grym");
        QFile f(prog);
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write("L'écran x montre :\n    un dossier (texte), facultatif, avec le choix d'un dossier,\n    un bouton « Fini ».\n"
                "Quand on clique sur « Fini » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        f.close();
        Execution e(prog);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto action = [&]() -> QAction * { return e.findChild<QAction *>("choix-dossier"); };
        while (z.elapsed() < 15000 && !action()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        VERIFIER(action() != nullptr);
        e.close();
    }

    // Cabinet, « Nouvelle séance » : le soin choisi propose son prix, avec ou sans patient (19 octobre 2026)
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        Execution e(d.filePath("Praxis.grym"));
        e.resize(1400, 1000);
        e.show();
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto attend = [&] {
            for (QLabel *l : e.findChildren<QLabel *>()) if (l->text() == QString::fromUtf8("L'écran attend.")) return true;
            return false;
        };
        auto bouton = [&](const QString &t) -> QPushButton * {
            for (QPushButton *b : e.findChildren<QPushButton *>()) if (b->isVisible() && b->text() == t) return b;
            return nullptr;
        };
        auto patienter = [&](std::function<bool()> c) {
            QElapsedTimer y;
            y.start();
            while (y.elapsed() < 20000 && !c()) QApplication::processEvents(QEventLoop::AllEvents, 20);
            QApplication::processEvents(QEventLoop::AllEvents, 100);
        };
        auto libelle0 = [&](const QString &t) -> QLineEdit * {   // une zone de texte, par son libellé
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->isVisible() && (l->text() == t || l->text() == t + " *") && l->buddy()) return qobject_cast<QLineEdit *>(l->buddy());
            return nullptr;
        };
        // le premier lancement (base chiffrée, 21 octobre 2026) : le mot de passe vient de l'exécution (ici, la variable
        // d'environnement) ; la bienvenue demande le dossier des sauvegardes ; comme une personne, la zone tapée puis un
        // seul clic sur « Continuer », sans que la zone ait envoyé sa valeur (le clic l'envoie d'abord, 21 octobre 2026)
        patienter([&] { return bouton(QString::fromUtf8("Continuer")) && attend(); });
        VERIFIER(bouton(QString::fromUtf8("Continuer")) != nullptr);
        {
            QLineEdit *z = libelle0(QString::fromUtf8("Dossier"));
            VERIFIER(z != nullptr);
            if (z) {
                z->setFocus();
                z->setText(d.filePath("sauvegardes-essai"));
                z->setModified(true);
            }
            if (auto *b = bouton(QString::fromUtf8("Continuer"))) b->click();
        }
        patienter([&] { return bouton(QString::fromUtf8("Nouvelle séance")) && attend(); });
        {   // le titre calculé (2.33) : « Bonjour » et le prénom de la configuration
            QLabel *titre = e.findChild<QLabel *>("titre-ecran");
            VERIFIER(titre && titre->text() == QString::fromUtf8("Bonjour Nicolas"));
            // la signature calculée (2.33), lue dans la fiche du cabinet : le bandeau, et son image
            QWidget *bandeau = e.findChild<QWidget *>("bandeau");
            QLabel *image = bandeau ? bandeau->findChild<QLabel *>() : nullptr;
            VERIFIER(image && !image->pixmap().isNull());
        }
        {   // l'accueil défile dans une fenêtre trop basse pour lui : un ascenseur
            e.resize(1200, 360);
            QApplication::processEvents(QEventLoop::AllEvents, 200);
            QScrollArea *defile = e.findChild<QScrollArea *>("defilement-ecran");
            VERIFIER(defile && defile->isVisible() && defile->verticalScrollBar()->maximum() > 0);
            e.resize(1400, 1000);
            QApplication::processEvents(QEventLoop::AllEvents, 100);
        }
        VERIFIER(bouton(QString::fromUtf8("Nouvelle séance")) != nullptr);
        if (auto *b = bouton(QString::fromUtf8("Nouvelle séance"))) b->click();
        auto libelle = [&](const QString &t) -> QWidget * {   // le contrôle d'une zone, par son libellé
            for (QLabel *l : e.findChildren<QLabel *>())
                if (l->isVisible() && (l->text() == t || l->text() == t + " *") && l->buddy()) return l->buddy();
            return nullptr;
        };
        patienter([&] { return libelle("Soin") && attend(); });
        auto *soin = qobject_cast<QComboBox *>(libelle("Soin"));
        auto *prix = qobject_cast<QLineEdit *>(libelle("Prix"));
        VERIFIER(soin && prix);
        if (soin && prix) {
            const int k = soin->findText("Kriya Massage");
            VERIFIER(k >= 0);
            soin->setCurrentIndex(k);
            emit soin->activated(k);
            patienter([&] { return prix->text() == "100"; });
            VERIFIER(prix->text() == "100");   // sans patient : le tarif du soin
        }
        e.close();
    }

    // Praxis 2, chantier B (23 octobre 2026) : la facture tiers payant d'une ordonnance : ses séances faites, cotées en
    // points (24 points × 4 quarts d'heure × 1,10 = 105,60, valeurs inventées des essais), son exemplaire et sa copie en PDF ;
    // réglée, ses séances sont encaissées
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "La claire vaut le patient conservé dont le nom = « Claire Monney ».\n"
            "Le soin d'ergo vaut le soin conservé dont le nom = « Ergothérapie ».\n"
            "L'ordo d'essai vaut une nouvelle ordonnance :\n"
            "    Le patient vaut la claire.\n"
            "    La date vaut aujourd'hui − 10 jours.\n"
            "    Le médecin vaut « Dre Morel ».\n"
            "    Le maximum de séances vaut 9.\n"
            "    Le cas vaut « maladie ».\n"
            "Conserver l'ordo d'essai.\n"
            "La séance d'essai vaut une nouvelle séance :\n"
            "    Le patient vaut la claire.\n"
            "    Le soin vaut le soin d'ergo.\n"
            "    La date vaut aujourd'hui − 5 jours.\n"
            "    Le prix vaut 105,6.\n"
            "    Le statut vaut « faite ».\n"
            "    Le paiement vaut « assurance ».\n"
            "La durée de la séance d'essai devient 60.\n"
            "Rattacher la séance d'essai.\n"
            "Conserver la séance d'essai.\n"
            "Décompter l'ordo d'essai.\n"
            "Pour chaque décompte conservé :\n"
            "    Afficher « essai tiers payant » puis le numéro du décompte puis l'arrondi du montant du décompte à 0,01 puis l'état du décompte puis la suite du décompte.\n"
            "    Si l'exemplaire du décompte est présent et la copie du décompte est présente, afficher « essai pdf deux ».\n"
            "Afficher « essai cotation » puis le total de points de la séance d'essai puis le chiffre du tarif de la séance d'essai.\n"
            "Afficher « essai avant règlement » puis le nombre de séances conservées dont l'encaissement est présent et le paiement = « assurance ».\n"
            "Afficher « fin des essais ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 40000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai tiers payant TP-2026-0001 105,60 à régler se poursuit"))
                 || t.contains(QString::fromUtf8("essai tiers payant TP-2026-0001 105.60 à régler se poursuit")));
        VERIFIER(t.contains(QString::fromUtf8("essai pdf deux")));
        VERIFIER(t.contains(QString::fromUtf8("essai cotation 96 7601")));
        VERIFIER(t.contains(QString::fromUtf8("essai avant règlement 0")));
    }

    // Calendly (25 octobre 2026) : un faux Calendly local ; trois réservations sur deux pages (28 octobre 2026) deviennent trois
    // séances prévues : A rapprochée de Claire Monney par son natel, avec le soin qui porte le nom du type de rendez-vous ; B,
    // une patiente nouvelle, son prénom et son nom de famille à part ; C, un homonyme de Claire Monney sans courriel ni natel,
    // une fiche nouvelle « Claire Monney (2) », à vérifier (jamais rapprochée par le seul nom) ; relues, rien ne double ; une
    // réservation disparue annule sa séance, une réservation de la seconde page non ; le jeton part dans l'en-tête
    {
        QTcpServer service;
        VERIFIER(service.listen(QHostAddress::LocalHost));
        QByteArray recu;
        bool les_deux = true;
        const QString demain = QDateTime::currentDateTimeUtc().addDays(2).toString("yyyy-MM-dd") + "T09:30:00Z";
        QObject::connect(&service, &QTcpServer::newConnection, &service, [&] {
            QTcpSocket *so = service.nextPendingConnection();
            QObject::connect(so, &QTcpSocket::readyRead, so, [&, so] {
                const QByteArray requete = so->readAll();
                recu += requete;
                if (!requete.contains("\r\n\r\n")) return;
                const QByteArray ligne = requete.left(requete.indexOf("\r\n"));
                const QByteArray base = "http://127.0.0.1:" + QByteArray::number(service.serverPort());
                const QByteArray quand = demain.toUtf8();
                auto evenement = [&](const char *id, const char *nom) {
                    return "{\"uri\":\"" + base + "/scheduled_events/" + id + "\",\"name\":\"" + nom + "\",\"start_time\":\"" + quand + "\"}";
                };
                QByteArray corps;
                if (ligne.contains("/users/me")) corps = "{\"resource\":{\"uri\":\"" + base + "/users/NS\"}}";
                else if (ligne.contains("/invitees")) {
                    if (ligne.contains("/scheduled_events/A/"))
                        corps = "{\"collection\":[{\"name\":\"Claire M.\",\"email\":null,\"text_reminder_number\":\"+41 79 000 00 03\"}],\"pagination\":{}}";
                    else if (ligne.contains("/scheduled_events/B/"))
                        corps = "{\"collection\":[{\"name\":\"L\\u00e9a E.\",\"first_name\":\"L\\u00e9a\",\"last_name\":\"Essai\",\"email\":\"lea@exemple.ch\",\"text_reminder_number\":\"+41 79 000 00 11\"}],\"pagination\":{}}";
                    else
                        corps = "{\"collection\":[{\"name\":\"Claire Monney\",\"email\":null,\"text_reminder_number\":null}],\"pagination\":{}}";
                } else if (ligne.contains("page_token=2")) {
                    corps = "{\"collection\":[" + evenement("C", "Rendez-vous") + "],\"pagination\":{\"next_page\":null}}";
                } else if (ligne.contains("/scheduled_events")) {
                    corps = "{\"collection\":[" + evenement("A", "kriya massage");
                    if (les_deux) corps += "," + evenement("B", "Rendez-vous");
                    corps += "],\"pagination\":{\"next_page\":\"" + base + "/scheduled_events?page_token=2\"}}";
                }
                so->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(corps.size())
                          + "\r\nConnection: close\r\n\r\n" + corps);
                so->disconnectFromHost();
            });
        });
        qputenv("GRYM_ESSAI_REDIRECTION", ("https://api.calendly.com=http://127.0.0.1:" + QByteArray::number(service.serverPort())));
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "Le cab vaut le cabinet conservé.\n"
            "L'agenda du cab devient « Calendly ».\n"
            "Le jeton Calendly du cab devient « jeton-essai-9 ».\n"
            "Relire les réservations, qui donne l'état d'essai.\n"
            "Relire les réservations, qui donne l'état d'essai.\n"
            "Afficher « essai état » puis l'état d'essai.\n"
            "Afficher « essai calendly » puis le nombre de séances conservées dont la réservation Calendly est présente puis le nombre de patients conservés dont le courriel = « lea@exemple.ch ».\n"
            "Pour chaque séance conservée dont la réservation Calendly finit par « /A » :\n"
            "    Afficher « essai claire » puis le nom du patient de la séance puis le statut de la séance puis le nom du soin de la séance.\n"
            "Pour chaque séance conservée dont la réservation Calendly finit par « /C » :\n"
            "    Afficher « essai homonyme » puis le nom du patient de la séance puis le statut de la séance puis la vérification due du patient de la séance.\n"
            "Afficher « essai fiches » puis l'alerte des fiches d'aujourd'hui.\n"
            "Afficher « fin des essais calendly ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        {
            Execution e(d.filePath("Praxis.grym"));
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            while (z.elapsed() < 40000 && !fil().contains("fin des essais calendly")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            const QString t = fil();
            VERIFIER(t.contains(QString::fromUtf8("essai état Rendez-vous relus à")));
            VERIFIER(t.contains(QString::fromUtf8("essai calendly 3 1")));   // trois séances, une patiente nouvelle, rien en double
            VERIFIER(t.contains(QString::fromUtf8("essai claire Claire Monney prévue Kriya Massage")));
            VERIFIER(t.contains(QString::fromUtf8("essai homonyme Claire Monney (2) prévue vrai")));
            VERIFIER(t.contains(QString::fromUtf8("essai fiches Fiches créées par le site, à relire et enregistrer : Claire Monney (2), Léa Essai.")));
            VERIFIER(recu.contains("Authorization: Bearer jeton-essai-9"));
            VERIFIER(recu.contains("page_token=2"));
            e.close();
        }
        // la réservation B disparaît de la première page : sa séance prévue est annulée à la relecture suivante ; C, sur la
        // seconde, reste prévue
        les_deux = false;
        VERIFIER(f.open(QIODevice::ReadOnly));
        source = QString::fromUtf8(f.readAll());
        f.close();
        source.replace(QString::fromUtf8("finit par « /A »"), QString::fromUtf8("finit par « /B »"));
        source.replace(QString::fromUtf8("essai claire » puis le nom du patient de la séance puis"),
                       QString::fromUtf8("essai lea » puis le nom du patient de la séance puis le prénom du patient de la séance puis"));
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        {
            Execution e(d.filePath("Praxis.grym"));
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            while (z.elapsed() < 40000 && !fil().contains("fin des essais calendly")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            const QString t = fil();
            VERIFIER(t.contains(QString::fromUtf8("essai lea Léa Essai Léa annulée")));
            VERIFIER(t.contains(QString::fromUtf8("essai homonyme Claire Monney (2) prévue vrai")));
            e.close();
        }
        qunsetenv("GRYM_ESSAI_REDIRECTION");
    }

    // Les rappels SMS manqués (28 octobre 2026) : le préfixe « NS » de Nicolas, posé même dans une base qui ne l'a pas ; un faux ASPSMS refuse le premier envoi (crédit épuisé) ; la séance reste
    // sans référence et l'accueil le dit ; « Rattraper les rappels » annule d'abord la référence attendue chez ASPSMS (un rappel
    // reçu sans réponse ne part jamais deux fois), puis renvoie, et l'alerte se tait
    {
        QTcpServer service;
        VERIFIER(service.listen(QHostAddress::LocalHost));
        QByteArray recu;
        int envois = 0;
        QObject::connect(&service, &QTcpServer::newConnection, &service, [&] {
            QTcpSocket *so = service.nextPendingConnection();
            QObject::connect(so, &QTcpSocket::readyRead, so, [&, so] {
                const QByteArray requete = so->readAll();
                recu += requete;
                if (!requete.contains("\r\n\r\n")) return;
                const QByteArray ligne = requete.left(requete.indexOf("\r\n"));
                QByteArray corps = "{\"ErrorCode\":\"1\",\"ErrorDescription\":\"Ok\"}";
                if (ligne.contains("SendSimpleSMS") && ++envois == 1)
                    corps = "{\"ErrorCode\":\"9\",\"ErrorDescription\":\"Not enough credits\"}";
                so->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(corps.size())
                          + "\r\nConnection: close\r\n\r\n" + corps);
                so->disconnectFromHost();
            });
        });
        qputenv("GRYM_ESSAI_REDIRECTION", ("https://webapi.aspsms.com=http://127.0.0.1:" + QByteArray::number(service.serverPort())));
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "Le cab vaut le cabinet conservé.\n"
            "Le préfixe SMS du cab devient absent.\n"
            "Régler le cabinet.\n"
            "Afficher « essai préfixe » puis le préfixe SMS du cab.\n"
            "L'identifiant SMS du cab devient « essai-cle ».\n"
            "La clé SMS du cab devient « secret-api-9 ».\n"
            "La claire vaut le patient conservé dont le nom = « Claire Monney ».\n"
            "Le rappel par SMS de la claire devient vrai.\n"
            "La séance d'essai vaut une nouvelle séance :\n"
            "    Le patient vaut la claire.\n"
            "    Le soin vaut le soin conservé dont le nom = « EPI ».\n"
            "    La date vaut aujourd'hui + 3 jours.\n"
            "    Le prix vaut 130.\n"
            "    Le statut vaut « prévue ».\n"
            "    Le paiement vaut « à payer ».\n"
            "L'heure de la séance d'essai devient 10:00.\n"
            "Conserver la séance d'essai.\n"
            "Programmer le rappel de la séance d'essai.\n"
            "Afficher « essai sms un » puis l'alerte des rappels d'aujourd'hui et de maintenant.\n"
            "Rattraper les rappels.\n"
            "Afficher « essai sms deux » puis la référence de rappel de la séance d'essai puis « / » puis l'alerte des rappels d'aujourd'hui et de maintenant.\n"
            "Afficher « fin des essais sms ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        {
            Execution e(d.filePath("Praxis.grym"));
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            while (z.elapsed() < 40000 && !fil().contains("fin des essais sms")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            const QString t = fil();
            VERIFIER(t.contains(QString::fromUtf8("essai sms un Un rappel SMS n'a pas pu être confié à ASPSMS")));
            VERIFIER(t.contains(QString::fromUtf8("essai préfixe NS")));   // une base d'avant reçoit « NS » au lancement
            VERIFIER(t.contains(QString::fromUtf8("essai sms deux NS-")));
            VERIFIER(t.count(QString::fromUtf8("n'a pas pu être confié")) == 1);   // l'alerte s'est tue
            VERIFIER(envois == 2);
            VERIFIER(recu.contains("ASPSMSDeactivatePendingSMSWithTransactionReferenceNumber"));
            e.close();
        }
        qunsetenv("GRYM_ESSAI_REDIRECTION");
    }

    // L'envoi à un service web (2.42) : un faux service sur la machine elle-même ; le corps JSON reçu tel qu'envoyé, le secret
    // compris ; la réponse lue champ par champ ; la lecture (GET) et ses valeurs dans l'adresse ; un statut 401, une erreur
    // rattrapable ; ce qui précède l'envoi est validé
    {
        QTcpServer service;
        VERIFIER(service.listen(QHostAddress::LocalHost));
        QByteArray recu;
        QObject::connect(&service, &QTcpServer::newConnection, &service, [&] {
            QTcpSocket *so = service.nextPendingConnection();
            QObject::connect(so, &QTcpSocket::readyRead, so, [&, so] {
                recu += so->readAll();
                const int fin = recu.indexOf("\r\n\r\n");
                if (fin < 0) return;
                const int lg = recu.indexOf("Content-Length:");
                const int attendu = lg >= 0 ? recu.mid(lg + 15, recu.indexOf("\r\n", lg) - lg - 15).trimmed().toInt() : 0;
                if (recu.size() - fin - 4 < attendu) return;
                const bool refuse = recu.contains("/refus");
                const QByteArray corps = refuse ? QByteArray("{\"erreur\": \"clé inconnue\"}")
                                                : QByteArray("{\"StatusCode\": \"1\", \"Ref\": {\"n\": 42}, \"Liste\": [\"a\", \"b\"]}");
                so->write((refuse ? QByteArray("HTTP/1.1 401 Unauthorized\r\n") : QByteArray("HTTP/1.1 200 OK\r\n"))
                          + "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(corps.size())
                          + "\r\nConnection: close\r\n\r\n" + corps);
                so->disconnectFromHost();
            });
        });
        const QString base = QString("http://127.0.0.1:%1").arg(service.serverPort());
        QTemporaryDir d;
        QFile f(d.filePath("envoi.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(QString::fromUtf8(
            "La base est chiffrée.\n"
            "Un compte, conservé, a :\n    un nom (texte), unique,\n    une clé (secret), facultative.\n"
            "Le c vaut un nouveau compte :\n    Le nom vaut « essai ».\n    La clé vaut « cle-secrete-17 ».\nConserver le c.\n"
            "La r vaut l'envoi à « %1/sms » de :\n    « UserName » : le nom du c,\n    « Password » : la clé du c,\n"
            "    « Recu » : 12,5,\n    « Jour » : 01.10.2026.\n"
            "Afficher « essai statut » puis le champ « StatusCode » de la r puis le champ « Ref.n » de la r puis le champ « Liste.1 » de la r.\n"
            "La l vaut la lecture de « %1/etat » avec :\n    l'en-tête « Authorization » : \"Bearer \" suivi de la clé du c,\n    « ref » : « a b ».\n"
            "Afficher « essai lecture » puis le champ « StatusCode » de la l.\n"
            "La n vaut l'envoi à « %1/annule » avec :\n    « Userkey » : le nom du c,\n    « Password » : la clé du c,\n"
            "et du tableau :\n    « 1234 »,\n    « 1235 ».\n"
            "Afficher « essai annule » puis le champ « StatusCode » de la n.\n"
            "Essayer :\n    La x vaut l'envoi à « %1/refus » de :\n        « a » : 1.\n"
            "En cas d'échec :\n    Afficher « essai refus » puis le motif de l'échec.\n"
            "Afficher « fin des essais ».\n").arg(base).toUtf8());
        f.close();
        Execution e(d.filePath("envoi.grym"));   // le mot de passe des essais : GRYM_MOT_DE_PASSE_BASE, posé pour tous
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 30000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai statut 1 42 b")));
        VERIFIER(t.contains(QString::fromUtf8("essai lecture 1")));
        VERIFIER(t.contains(QString::fromUtf8("essai refus Le service a répondu 401")));
        VERIFIER(recu.contains("POST /sms"));
        VERIFIER(recu.contains("Authorization: Bearer cle-secrete-17"));   // l'en-tête, le secret compris (2.60)
        VERIFIER(recu.contains("GET /etat?ref=a%20b"));                     // il n'est pas parti dans l'adresse
        VERIFIER(recu.contains("\"Password\":\"cle-secrete-17\""));
        VERIFIER(recu.contains("\"Recu\":12.5") && recu.contains("\"Jour\":\"2026-10-01\""));
        VERIFIER(recu.contains("GET /etat?ref=a%20b"));
        VERIFIER(t.contains(QString::fromUtf8("essai annule 1")));   // 2.43 : l'adresse et un tableau
        VERIFIER(recu.contains("POST /annule?Userkey=essai&Password=cle-secrete-17"));
        VERIFIER(recu.contains("[\"1234\",\"1235\"]"));
        if (!t.contains("fin des essais")) printf("TRACE %s\n", t.right(600).toUtf8().constData());
    }

    // Praxis 2 (23 octobre 2026) : la complémentaire ; un soin hors ordonnance « à l'assurance » se facture en tiers payant à
    // l'assureur complémentaire, ou à celui de la base s'il n'y en a pas ; en tiers garant, refusé : le patient paie
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "La claire vaut le patient conservé dont le nom = « Claire Monney ».\n"
            "La kinésio vaut un nouveau soin :\n"
            "    Le nom vaut « Kinésiologie ».\n"
            "    Le tarif vaut 120.\n"
            "    L'ordonnance exigée vaut faux.\n"
            "    La facturation vaut « assurance ».\n"
            "Le code tarifaire de la kinésio devient « 1200 ».\n"
            "Conserver la kinésio.\n"
            "La séance complémentaire vaut une nouvelle séance :\n"
            "    Le patient vaut la claire.\n"
            "    Le soin vaut la kinésio.\n"
            "    La date vaut aujourd'hui − 3 jours.\n"
            "    Le prix vaut 120.\n"
            "    Le statut vaut « faite ».\n"
            "    Le paiement vaut « assurance ».\n"
            "Conserver la séance complémentaire.\n"
            "Décompter la complémentaire de la claire.\n"
            "Pour chaque décompte conservé :\n"
            "    Afficher « essai complémentaire » puis le numéro du décompte puis le montant du décompte puis le nom de l'assureur du décompte.\n"
            "Afficher « essai chiffre » puis le chiffre du tarif de la séance complémentaire.\n"
            "La facturation complémentaire de la claire devient « tiers garant ».\n"
            "Essayer :\n"
            "    Décompter la complémentaire de la claire.\n"
            "En cas d'échec :\n"
            "    Afficher « essai garant » puis le motif de l'échec.\n"
            "Afficher « fin des essais ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 40000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai complémentaire TP-2026-0001 120 Caisse d'essai")));
        VERIFIER(t.contains(QString::fromUtf8("essai chiffre 1200")));
        VERIFIER(t.contains(QString::fromUtf8("essai garant Ce patient est en tiers garant")));
        if (!t.contains("fin des essais") || !t.contains(QString::fromUtf8("essai chiffre"))) printf("TRACE %s\n", t.right(500).toUtf8().constData());
    }

    // Praxis 2 (23 octobre 2026) : une facture tiers payant par année civile ; l'annonce du traitement à l'assureur ; au-delà
    // de 36 séances sur ordonnance, l'accord du médecin conseil
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "La claire vaut le patient conservé dont le nom = « Claire Monney ».\n"
            "Le soin d'ergo vaut le soin conservé dont le nom = « Ergothérapie ».\n"
            "Le nouvel an vaut le premier janvier d'aujourd'hui.\n"
            "L'ordo d'essai vaut une nouvelle ordonnance :\n"
            "    Le patient vaut la claire.\n"
            "    La date vaut le nouvel an − 10 jours.\n"
            "    Le médecin vaut « Dre Morel ».\n"
            "    Le maximum de séances vaut 9.\n"
            "    Le cas vaut « maladie ».\n"
            "Conserver l'ordo d'essai.\n"
            "Pour chaque décalage de 1 à 2 :\n"
            "    La séance d'essai vaut une nouvelle séance :\n"
            "        Le patient vaut la claire.\n"
            "        Le soin vaut le soin d'ergo.\n"
            "        La date vaut le nouvel an − 5 jours + (décalage − 1) × 8 jours.\n"
            "        Le prix vaut 105,6.\n"
            "        Le statut vaut « faite ».\n"
            "        Le paiement vaut « assurance ».\n"
            "    La durée de la séance d'essai devient 60.\n"
            "    Rattacher la séance d'essai.\n"
            "    Conserver la séance d'essai.\n"
            "Décompter l'ordo d'essai.\n"
            "Décompter l'ordo d'essai.\n"
            "Pour chaque décompte conservé :\n"
            "    Le dc vaut le décompte.\n"
            "    Afficher « essai année » puis le nombre de séances conservées dont le décompte = le dc puis la suite du dc.\n"
            "Afficher « essai décomptes » puis le nombre de décomptes conservés.\n"
            "L'ordonnance annoncée devient l'ordo d'essai.\n"
            "Le jour d'annonce de l'ordo d'essai devient aujourd'hui.\n"
            "La lettre d'annonce de l'ordo d'essai devient le document d'annonce.\n"
            "Si la lettre d'annonce de l'ordo d'essai est présente, afficher « essai annonce ».\n"
            "Pour chaque rang de 1 à 4 :\n"
            "    L'ordo suivante vaut une nouvelle ordonnance :\n"
            "        Le patient vaut la claire.\n"
            "        La date vaut aujourd'hui − 40 jours.\n"
            "        Le médecin vaut « Dre Morel ».\n"
            "        Le maximum de séances vaut 9.\n"
            "        Le cas vaut « maladie ».\n"
            "    Conserver l'ordo suivante.\n"
            "Pour chaque rang de 1 à 34 :\n"
            "    La séance suivante vaut une nouvelle séance :\n"
            "        Le patient vaut la claire.\n"
            "        Le soin vaut le soin d'ergo.\n"
            "        La date vaut aujourd'hui − 30 jours.\n"
            "        Le prix vaut 105,6.\n"
            "        Le statut vaut « faite ».\n"
            "        Le paiement vaut « assurance ».\n"
            "    Rattacher la séance suivante.\n"
            "    Conserver la séance suivante.\n"
            "Afficher « essai cumul » puis le nombre de séances conservées dont le patient = la claire et l'ordonnance est présente.\n"
            "La séance de trop vaut une nouvelle séance :\n"
            "    Le patient vaut la claire.\n"
            "    Le soin vaut le soin d'ergo.\n"
            "    La date vaut aujourd'hui − 29 jours.\n"
            "    Le prix vaut 105,6.\n"
            "    Le statut vaut « faite ».\n"
            "    Le paiement vaut « assurance ».\n"
            "Essayer :\n"
            "    Rattacher la séance de trop.\n"
            "    Afficher « essai 37e acceptée ».\n"
            "En cas d'échec :\n"
            "    Afficher « essai 37e refusée ».\n"
            "L'ordo d'accord vaut une nouvelle ordonnance :\n"
            "    Le patient vaut la claire.\n"
            "    La date vaut aujourd'hui − 35 jours.\n"
            "    Le médecin vaut « Dre Morel ».\n"
            "    Le maximum de séances vaut 9.\n"
            "    Le cas vaut « maladie ».\n"
            "Conserver l'ordo d'accord.\n"
            "L'accord du médecin conseil de l'ordo d'accord devient aujourd'hui − 1 jour.\n"
            "Rattacher la séance de trop.\n"
            "Si l'ordonnance de la séance de trop = l'ordo d'accord, afficher « essai 37e avec accord ».\n"
            "Afficher « fin des essais ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 60000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai décomptes 2")));
        VERIFIER(t.count(QString::fromUtf8("essai année 1")) == 2);
        VERIFIER(t.contains(QString::fromUtf8("essai annonce")));
        VERIFIER(t.contains(QString::fromUtf8("essai cumul 36")));
        VERIFIER(t.contains(QString::fromUtf8("essai 37e refusée")));
        VERIFIER(t.contains(QString::fromUtf8("essai 37e avec accord")));
    }

    // Cabinet : la facture réunit les séances à payer du patient ; une séance encaissée la règle en partie, la dernière
    // la règle, et la quittance de toutes ses séances se fait seule, une fois (20 octobre 2026)
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "Le marc vaut le patient conservé dont le nom = « Marc Dupraz ».\n"
            "Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :\n"
            "    Si la facture de la séance est absente, facturer la séance.\n"
            "Pour chaque facture conservée :\n"
            "    Afficher « essai facture » puis le montant de la facture puis l'état de la facture.\n"
            "Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :\n"
            "    Encaisser la séance et « Twint ».\n"
            "    Sortir de la boucle.\n"
            "Pour chaque facture conservée :\n"
            "    Afficher « essai partiel » puis l'état de la facture puis le nombre de quittances conservées.\n"
            "Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :\n"
            "    Encaisser la séance et « Twint ».\n"
            "Pour chaque facture conservée :\n"
            "    Afficher « essai réglée » puis l'état de la facture.\n"
            "Pour chaque quittance conservée :\n"
            "    Afficher « essai quittance » puis le montant de la quittance puis le moyen de la quittance.\n"
            "Afficher « essai liées » puis le nombre de séances conservées dont le patient = le marc et la quittance est présente.\n"
            "Afficher « fin des essais ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));   // avant la connexion
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 40000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai facture 260 à régler")));
        VERIFIER(t.contains(QString::fromUtf8("essai partiel en partie réglée 0")));
        VERIFIER(t.contains(QString::fromUtf8("essai réglée réglée")));
        VERIFIER(t.contains(QString::fromUtf8("essai quittance 260 Twint")));
        VERIFIER(t.count(QString::fromUtf8("essai quittance")) == 1);
        VERIFIER(t.contains(QString::fromUtf8("essai liées 2")));
        if (!t.contains("fin des essais")) std::printf("%s\n", t.right(800).toUtf8().constData());
        e.close();
    }

    // La base chiffrée (2.37) : l'exécution demande le mot de passe dans une fenêtre, choisi puis confirmé la première
    // fois ; trop court, refusé dans la fenêtre ; accepté, le programme tourne et les clés naissent à côté de la base ;
    // au lancement suivant, une fenêtre d'un seul champ ; un mot de passe faux s'y redemande, « Renoncer » arrête
    // l'exécution, une fenêtre refermée autrement revient (6 novembre 2026). La fenêtre tourne
    // dans sa propre boucle : une minuterie la remplit de l'intérieur, comme une personne.
    {
        QTemporaryDir d;
        QFile f(d.filePath("app.grym"));
        VERIFIER(f.open(QIODevice::WriteOnly));
        f.write(QString::fromUtf8("La base est chiffrée.\nUne note, conservée, a :\n    un texte (texte).\n"
                                  "La n vaut une nouvelle note :\n    Le texte vaut « secret-anamnese ».\nConserver la n.\n"
                                  "Afficher « notes » puis le nombre de notes conservées.\nAfficher « fin des essais ».\n").toUtf8());
        f.close();
        auto fenetre = [] () -> QDialog * {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *dl = qobject_cast<QDialog *>(w); dl && dl->isVisible() && dl->windowTitle().contains("ot de passe de la base"))
                    return dl;
            return nullptr;
        };
        // les gestes, dans l'ordre : chaque passage de la minuterie en fait un si la fenêtre est là
        struct Geste { QString a, b; };
        QList<Geste> gestes;
        QStringList titres, motifs;
        int champs_premiere = 0;
        bool motif_vu = false;
        QTimer minuterie;
        minuterie.setInterval(50);
        QObject::connect(&minuterie, &QTimer::timeout, [&] {
            QDialog *dl = fenetre();
            if (!dl || gestes.isEmpty()) return;
            for (QLabel *l : dl->findChildren<QLabel *>()) motif_vu |= l->text() == QString::fromUtf8("Au moins huit caractères.");
            if (titres.isEmpty() || titres.last() != dl->windowTitle() || gestes.size() == 1) titres << dl->windowTitle();
            const auto zones = dl->findChildren<QLineEdit *>();
            if (!champs_premiere) for (QLineEdit *z : zones) champs_premiere += z->isVisibleTo(dl) ? 1 : 0;
            for (QLabel *l : dl->findChildren<QLabel *>()) motifs << l->text();
            const Geste g = gestes.takeFirst();
            // « <renoncer> » : le bouton Renoncer ; « <fermer> » : la fenêtre refermée autrement (Échap, croix, macOS)
            if (g.a == "<renoncer>") {
                for (QPushButton *bt : dl->findChildren<QPushButton *>()) if (bt->text() == "Renoncer") { bt->click(); break; }
                return;
            }
            if (g.a == "<fermer>") { dl->reject(); return; }
            if (zones.size() >= 1) zones[0]->setText(g.a);
            if (zones.size() >= 2) zones[1]->setText(g.b);
            for (QPushButton *bt : dl->findChildren<QPushButton *>())
                if (bt->text() == "Choisir" || bt->text() == "Ouvrir") { bt->click(); break; }
        });
        minuterie.start();
        qunsetenv("GRYM_MOT_DE_PASSE_BASE");   // la fenêtre, cette fois
        auto attendre = [&](std::function<bool()> c, int ms) {
            QElapsedTimer z;
            z.start();
            while (z.elapsed() < ms && !c()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        {
            gestes = { { "court", "court" }, { "essai-essai", "essai-essai" } };
            Execution e(d.filePath("app.grym"));
            e.demarrer();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            attendre([&] { return fil().contains("fin des essais"); }, 60000);   // Argon2id : 64 Mio, trois passes
            VERIFIER(!titres.isEmpty() && titres.first() == QString::fromUtf8("Choisir le mot de passe de la base"));
            VERIFIER(champs_premiere == 2);
            VERIFIER(motif_vu);
            VERIFIER(gestes.isEmpty());
            VERIFIER(fil().contains("notes 1"));
            VERIFIER(QFile::exists(d.filePath("app.grymd.clés")));
            e.close();
        }
        {
            QFile b(d.filePath("app.grymd"));
            VERIFIER(b.open(QIODevice::ReadOnly));
            VERIFIER(!b.readAll().contains("secret-anamnese"));
        }
        {   // l'aperçu de la migration, avant chaque lancement depuis l'atelier, ne demande pas le mot de passe : sinon
            // « Lancer » le demandait deux fois (22 octobre 2026). Une fenêtre qui s'ouvrirait prendrait ce geste.
            gestes = { { "essai-essai", "" } };
            titres.clear();
            bool refusee = true;
            const QString a = apercu_migration(d.filePath("app.grym"), &refusee);
            QApplication::processEvents();
            VERIFIER(titres.isEmpty());
            VERIFIER(gestes.size() == 1);
            VERIFIER(!refusee);
            VERIFIER(a.startsWith(QString::fromUtf8("La base est chiffrée")));
            gestes.clear();
        }
        {   // un mot de passe faux se redemande dans la fenêtre, motif affiché, sans arrêter l'exécution (6 novembre
            // 2026) ; seul « Renoncer » arrête, sans mot de passe
            gestes = { { "faux-faux", "" }, { "<renoncer>", "" } };
            titres.clear();
            motifs.clear();
            champs_premiere = 0;
            Execution e(d.filePath("app.grym"));
            e.demarrer();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            auto arrete = [&] { return fil().contains(QString::fromUtf8("sans son mot de passe, rien ne s'ouvre")); };
            attendre(arrete, 60000);
            VERIFIER(arrete());
            VERIFIER(gestes.isEmpty());
            VERIFIER(motifs.contains(QString::fromUtf8("Mot de passe faux : essaie encore.")));
            VERIFIER(!titres.isEmpty() && titres.first() == QString::fromUtf8("Mot de passe de la base"));
            VERIFIER(champs_premiere == 1);
            VERIFIER(!fil().contains("notes"));
            e.close();
        }
        {   // une fenêtre refermée sans « Renoncer » (Échap, croix, la saisie rapide sous macOS) revient ; un mot de passe
            // faux, puis le bon : le programme tourne, sans relancer l'application (6 novembre 2026)
            gestes = { { "<fermer>", "" }, { "faux-faux", "" }, { "essai-essai", "" } };
            titres.clear();
            motifs.clear();
            Execution e(d.filePath("app.grym"));
            e.demarrer();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            attendre([&] { return fil().contains("fin des essais"); }, 60000);
            VERIFIER(gestes.isEmpty());
            VERIFIER(motifs.contains(QString::fromUtf8("La fenêtre s'était refermée : donne le mot de passe, puis « Ouvrir ».")));
            VERIFIER(motifs.contains(QString::fromUtf8("Mot de passe faux : essaie encore.")));
            VERIFIER(fil().contains("notes 2"));
            e.close();
        }
        minuterie.stop();
        qputenv("GRYM_MOT_DE_PASSE_BASE", "essai-essai");
    }

    // La clé de secours (étape 3) : créée, posée dans un projet ; la fabrication emporte sa partie publique, jamais le
    // fichier secret ni des clés de base ; une base dont le client a oublié le mot de passe se rouvre par elle
    {
        QTemporaryDir d;
        const QString cle = d.filePath("moi.grymsecours");
        VERIFIER(!secours_creer_fichier(cle, "court").isEmpty());   // douze caractères au moins
        VERIFIER(secours_creer_fichier(cle, "superadmin-essai").isEmpty());
        VERIFIER(!secours_creer_fichier(cle, "superadmin-essai").isEmpty());   // jamais écrasée
        QDir().mkpath(d.filePath("projet"));
        const QString projet = d.filePath("projet");
        VERIFIER(secours_poser(cle, projet).isEmpty());
        VERIFIER(QFile::exists(QDir(projet).filePath(QString::fromUtf8("clé-de-secours.pub"))));
        QFile p(QDir(projet).filePath("app.grym"));
        VERIFIER(p.open(QIODevice::WriteOnly));
        p.write(QString::fromUtf8("La base est chiffrée.\nUne note, conservée, a :\n    un texte (texte).\n"
                                  "Si le nombre de notes conservées est nul :\n    La n vaut une nouvelle note :\n"
                                  "        Le texte vaut « a ».\n    Conserver la n.\nAfficher « notes » puis le nombre de notes conservées.\n").toUtf8());
        p.close();
        QFile::copy(cle, QDir(projet).filePath("oublie.grymsecours"));   // posé là par erreur : la fabrication l'écarte
        QString erreur;
        VERIFIER(preparer_programme(projet, "app.grym", "App", d.filePath("prog"), &erreur));
        VERIFIER(QFile::exists(d.filePath(QString::fromUtf8("prog/clé-de-secours.pub"))));
        VERIFIER(!QFile::exists(d.filePath("prog/oublie.grymsecours")));
        // la base du client, créée avec la clé publique ; il oublie son mot de passe ; le secours lui en donne un neuf
        qputenv("GRYM_MOT_DE_PASSE_BASE", "mot-du-client");
        {
            Execution e(QDir(projet).filePath("app.grym"));
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            while (z.elapsed() < 30000 && !fil().contains("notes 1")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(fil().contains("notes 1"));
            e.close();
        }
        const QString base = QDir(projet).filePath("app.grymd");
        VERIFIER(!secours_rouvrir(cle, "faux-faux-faux", base, "nouveau-du-client", QString()).isEmpty());
        VERIFIER(secours_rouvrir(cle, "superadmin-essai", base, "nouveau-du-client", QString()).isEmpty());
        qputenv("GRYM_MOT_DE_PASSE_BASE", "nouveau-du-client");
        {
            Execution e(QDir(projet).filePath("app.grym"));
            e.demarrer();
            QElapsedTimer z;
            z.start();
            auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
            while (z.elapsed() < 30000 && !fil().contains("notes 1")) QApplication::processEvents(QEventLoop::AllEvents, 20);
            VERIFIER(fil().contains("notes 1"));
            e.close();
        }
        qputenv("GRYM_MOT_DE_PASSE_BASE", "essai-essai");
    }

    // Praxis (21 octobre 2026) : une séance facturée qui passe annulée, ou absente quand le cabinet ne facture pas les
    // absences, annule sa facture (sinon jamais réglée) ; les autres séances se facturent à nouveau ; une séance
    // facturée qui reste faite garde la sienne
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(
            "Le marc vaut le patient conservé dont le nom = « Marc Dupraz ».\n"
            "Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :\n"
            "    Si la facture de la séance est absente, facturer la séance.\n"
            "Afficher « essai facturées » puis le nombre de séances conservées dont le patient = le marc et la facture est présente.\n"
            "Pour chaque séance conservée dont le patient = le marc et la facture est présente :\n"
            "    Dégager la séance et « faite ».\n"
            "Afficher « essai restée » puis le nombre de factures conservées.\n"
            "Pour chaque séance conservée dont le patient = le marc et la facture est présente :\n"
            "    Dégager la séance et « absence ».\n"
            "    Sortir de la boucle.\n"
            "Afficher « essai absence » puis le nombre de factures conservées puis le nombre de factures supprimées puis le nombre de séances conservées dont la facture est présente.\n"
            "Afficher « essai pièces » puis le compte des pièces du marc puis le compte des pièces du patient conservé dont le nom = « Anne Rochat ».\n"
            "Afficher « essai prévues » puis l'alerte des passées d'aujourd'hui puis « | ».\n"
            "Afficher « essai passées » puis l'alerte des passées de (aujourd'hui + 10 jours).\n"
            "Afficher « fin des essais ».\n");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 40000 && !fil().contains("fin des essais")) QApplication::processEvents(QEventLoop::AllEvents, 20);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai facturées 2")));
        VERIFIER(t.contains(QString::fromUtf8("essai restée 1")));
        VERIFIER(t.contains(QString::fromUtf8("essai absence 0 1 0")));
        // la facture annulée compte encore : Marc Dupraz s'archive, il ne se supprime plus ; Anne Rochat, sans pièce, si
        VERIFIER(t.contains(QString::fromUtf8("essai pièces 1 0")));
        // les séances prévues passées : aucune aujourd'hui ; dans dix jours, les cinq des données d'essai
        VERIFIER(t.contains(QString::fromUtf8("essai prévues |")) || t.contains(QString::fromUtf8("essai prévues  |")));
        VERIFIER(t.contains(QString::fromUtf8("essai passées 5 séances prévues sont passées")));
        if (!t.contains("fin des essais")) std::printf("%s\n", t.right(800).toUtf8().constData());
        e.close();
    }

    // Cabinet (20 octobre 2026) : la dernière séance d'une facture offerte n'empêche pas la quittance des autres ; une
    // quittance faite à part n'empêche pas celle du solde ; une séance prévue, une absence non facturée refusées, puis
    // facturée une fois le réglage allumé ; une facture annulée va dans la corbeille, son numéro jamais repris ; aucune
    // séance à payer n'a de date d'encaissement ; la base sauvegardée
    {
        QTemporaryDir d;
        VERIFIER(copier_praxis_essai(d.path()));
        QFile f(d.filePath("Praxis.grym"));
        VERIFIER(f.open(QIODevice::ReadOnly));
        QString source = QString::fromUtf8(f.readAll());
        f.close();
        const QString essai = QString::fromUtf8(R"GRYM(Le marc vaut le patient conservé dont le nom = « Marc Dupraz ».
Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :
    Si la facture de la séance est absente, attester la séance.
Le premier vaut vrai.
Pour chaque séance conservée dont le patient = le marc et le paiement = « à payer » et le statut = « faite » :
    Si le premier, encaisser la séance et « Twint ».
    Sinon, encaisser la séance et « offert ».
    Le premier devient faux.
Pour chaque quittance conservée dont le patient = le marc :
    Afficher « essai A » puis le montant de la quittance puis le moyen de la quittance.
Consigner « Julien Pasquier » et « Toucher Thérapeutique » et −40 et 100 et « faite » et « à payer ».
Consigner « Julien Pasquier » et « Toucher Thérapeutique » et −35 et 100 et « faite » et « à payer ».
Le julien vaut le patient conservé dont le nom = « Julien Pasquier ».
Pour chaque séance conservée dont le patient = le julien et le paiement = « à payer » et le statut = « faite » :
    Si la facture de la séance est absente, attester la séance.
Le premier devient vrai.
Pour chaque séance conservée dont le patient = le julien et le paiement = « à payer » et le statut = « faite » :
    Si le premier :
        Encaisser la séance et « espèces ».
        Attester la séance.
    Sinon, encaisser la séance et « Twint ».
    Le premier devient faux.
Pour chaque quittance conservée dont le patient = le julien, par numéro :
    Afficher « essai B » puis le montant de la quittance puis le moyen de la quittance.
Pour chaque facture conservée dont le patient = le julien :
    Afficher « essai B état » puis l'état de la facture.
Le louis vaut le patient conservé dont le nom = « Louis Bapst ».
Pour chaque séance conservée dont le patient = le louis et le statut = « prévue » :
    Essayer :
        Attester la séance.
    En cas d'échec :
        Afficher « essai C » puis le motif de l'échec.
La claire vaut le patient conservé dont le nom = « Claire Monney ».
Pour chaque séance conservée dont le patient = la claire et le statut = « absence » :
    Essayer :
        Attester la séance.
    En cas d'échec :
        Afficher « essai D » puis le motif de l'échec.
La facturation des absences du cabinet conservé devient vrai.
Pour chaque séance conservée dont le patient = la claire et le statut = « absence » :
    Attester la séance.
Pour chaque facture conservée dont le patient = la claire :
    Afficher « essai E » puis le montant de la facture.
L'anne vaut le patient conservé dont le nom = « Anne Rochat ».
Pour chaque séance conservée dont le patient = l'anne et le paiement = « à payer » et le statut = « faite » :
    Attester la séance.
Pour chaque facture conservée dont le patient = l'anne :
    Annuler la facture.
Pour chaque séance conservée dont le patient = l'anne et le paiement = « à payer » et le statut = « faite » :
    Attester la séance.
Pour chaque facture conservée dont le patient = l'anne :
    Afficher « essai G » puis le numéro de la facture.
Relancer la facture conservée dont le patient = la claire.
Relancer la relance en cours.
Afficher « essai J rappel » puis le rang du rappel en cours puis le nombre de rappels conservés.
Afficher le numéro de la relance en cours.
Afficher « essai H » puis le nombre de factures supprimées puis le nombre de séances conservées dont la facture est absente et le patient = l'anne et le statut = « faite » et le paiement = « à payer ».
Afficher « essai F » puis le nombre de séances conservées dont l'encaissement est présent et le paiement = « à payer ».
Sauvegarder la base dans « essai.grymd ».
Le dossier de sauvegarde du cabinet conservé devient « sync/Cabinet ».
Archiver les données.
Si l'échec de sauvegarde est absent, afficher « essai I sans échec ».
Archiver les données.
Afficher « fin des essais ».
)GRYM");
        const int k = source.indexOf(QString::fromUtf8("Remarque : le mot de passe, l'application l'a déjà demandé"));   // avant la connexion
        VERIFIER(k > 0);
        source.insert(k, essai);
        VERIFIER(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(source.toUtf8());
        f.close();
        Execution e(d.filePath("Praxis.grym"));
        e.demarrer();
        QElapsedTimer z;
        z.start();
        auto fil = [&] { return e.findChild<QTextBrowser *>()->toPlainText(); };
        while (z.elapsed() < 60000 && !fil().contains("fin des essais") && !fil().contains(QString::fromUtf8("annulée"))) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents(QEventLoop::AllEvents, 300);
        const QString t = fil();
        VERIFIER(t.contains(QString::fromUtf8("essai A 130 Twint")));
        VERIFIER(t.count(QString::fromUtf8("essai A")) == 1);
        VERIFIER(t.contains(QString::fromUtf8("essai B 100 espèces")));
        VERIFIER(t.contains(QString::fromUtf8("essai B 100 Twint")));
        VERIFIER(t.contains(QString::fromUtf8("essai B état réglée")));
        VERIFIER(t.contains(QString::fromUtf8("essai C Une séance prévue se facture une fois faite")));
        VERIFIER(t.contains(QString::fromUtf8("essai D Le cabinet ne facture pas les absences")));
        VERIFIER(t.contains(QString::fromUtf8("essai E 130")));
        VERIFIER(t.contains(QString::fromUtf8("essai F 0")));
        VERIFIER(t.contains(QString::fromUtf8("-0005")) && t.contains(QString::fromUtf8("essai G F-")));   // F-…-0004 annulée, jamais reprise
        VERIFIER(t.contains(QString::fromUtf8("essai H 1 0")));
        // le rappel d'une facture (2.36) : son document se fait, et sa section paiement passe la vérification du QR suisse
        // (un collage mal lu y aurait collé le numéro à la ligne « EPD », 2.35)
        VERIFIER(t.contains(QString::fromUtf8("essai J rappel 2 2")));   // deux rappels gardés, le second numéroté 2 (21 octobre 2026)
        VERIFIER(t.contains("fin des essais"));
        VERIFIER(t.contains(QString::fromUtf8("essai I sans échec")));
        {   // la sauvegarde automatique : une copie chiffrée du jour dans le dossier choisi, créé ; la seconde le même jour, rien
            // 24 octobre 2026 : « Praxis-AAAA-MM-JJ-HHMM.coffre », une par jour passé
            const QString motif = "Praxis-" + QDate::currentDate().toString("yyyy-MM-dd") + "-*.coffre";
            QElapsedTimer y;
            y.start();
            auto trouve = [&] { return QDir(d.filePath("sync/Cabinet")).entryList({motif}, QDir::Files); };
            while (y.elapsed() < 10000 && trouve().isEmpty()) QApplication::processEvents(QEventLoop::AllEvents, 50);
            const QString du_jour = trouve().isEmpty() ? QString() : d.filePath("sync/Cabinet/" + trouve().first());
            QFile coffre(du_jour);
            VERIFIER(coffre.open(QIODevice::ReadOnly) && coffre.read(12) == "GRYMCOFFRE2\n");   // base chiffrée : le format 2
            VERIFIER(QDir(d.filePath("sync/Cabinet")).entryList(QDir::Files).size() == 1);
        }
        QFile copie(d.filePath("essai.grymd"));
        VERIFIER(copie.open(QIODevice::ReadOnly) && copie.read(12) == "GRYMCOFFRE2\n");   // la copie d'une base chiffrée
        if (!t.contains("fin des essais") || !t.contains("essai F")) std::printf("%s\n", t.right(1500).toUtf8().constData());
        e.close();
    }

    std::printf("%d/%d tests réussis, en %lld s\n", total - echecs, total, (long long)(duree_des_essais.elapsed() / 1000));
    return echecs ? 1 : 0;
}
