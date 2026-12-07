// GrymoiR : grym-film, la ligne de commande du moteur du film (chantier 9 ; docs/film.md).
//
//   grym-film mesurer fichier [cadence]            un média mesuré, en JSON : genre, images, largeur, hauteur, cadence…
//   grym-film figer film.mp4 image cadence         l'arrêt sur image : « arret-<nom>-<image>.png » à côté ; dit son chemin
//   grym-film son fichier entrée sortie cadence    le son d'un passage, en WAV 16 kHz mono, au dossier temporaire ; dit son chemin
//   grym-film image montage.clap image lignes s.png  la capture : une image du montage entier, à la hauteur dite
//   grym-film sorties                              les formats de sortie possibles sur cet ordinateur, un par ligne
//   grym-film verifier montage.clap                le montage lu et placé : ses plans, ses médias à relier
//   grym-film rendre montage.clap sortie réglages  rend le film dans sa fenêtre d'avancement, et rend la main aussitôt
//                                    --attendre    le rend ici, sans fenêtre, et n'en revient qu'à la fin
//                                    --feuille     le montage est une feuille de rendu que l'application va écrire :
//                                                  la fenêtre l'attend, la lit, puis la retire
//
// Un programme GrymoiR l'appelle par « la sortie de la commande « grym-film » avec les arguments » (grammaire, § 15.10) :
// la commande a trente secondes, un film en demande davantage, d'où la fenêtre à part. Les chemins relatifs partent du
// dossier de travail : celui du programme, que l'atelier donne à la commande. Code de sortie : 0 tout va, 1 un refus
// (sa phrase en première ligne des erreurs), 2 un appel mal écrit.
#include <cmath>
#include "moteur_film.h"
#include "palette_montage.h"

#include <QApplication>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <cstdio>

static void dire(FILE *ou, const QString &t) {
    const QByteArray o = t.toUtf8();
    fwrite(o.constData(), 1, (size_t)o.size(), ou);
    fputc('\n', ou);
    fflush(ou);
}

static int usage() {
    dire(stderr, QString::fromUtf8("Usage : grym-film mesurer fichier [cadence] | sorties | verifier montage.clap | "
                                   "figer film.mp4 image cadence | son fichier entrée sortie cadence | dessiner fichier dossier | image montage.clap image lignes sortie.png | sonie fichier | rendre montage.clap sortie « réglages » [--attendre]"));
    return 2;
}

static bool lire_fichier(const QString &chemin, QByteArray *octets, QString *erreur) {
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) { *erreur = QString::fromUtf8("Le montage « %1 » ne se lit pas.").arg(chemin); return false; }
    *octets = f.readAll();
    return true;
}

// Un nombre de décibels ou de LUFS, à la française : « −20,0 », « + 6,0 » avec `signe`
static QString decibels(double v, bool signe = false) {
    QString t = QString::number(std::fabs(v), 'f', 1).replace('.', ',');
    if (v < -0.05) return QString::fromUtf8("−") + t;
    return signe ? QString::fromUtf8("+ ") + t : t;
}

// film 0.16 : la sonie visée. Le montage se mesure d'abord (son son rendu en WAV), puis le gain qui l'amène à la sonie
// visée, sans que sa crête dépasse −1 dBFS, s'inscrit dans les réglages ; `compte` dit ce qui a été mesuré et fait.
static bool regler_sonie(const QByteArray &clap, Film::Reglages *r, QString *compte, QString *mal) {
    if (std::isnan(r->sonie)) return true;
    Film::Sonie s;
    if (!Film::sonie_du_montage(clap, QDir::currentPath(), &s, mal)) return false;
    if (s.silence) {
        *compte = QString::fromUtf8("Sonie : le montage est silencieux, il garde son son tel quel.");
        return true;
    }
    r->gain_db = Film::gain_vise(s, r->sonie);
    *compte = QString::fromUtf8("Sonie mesurée : %1 LUFS, crête %2 dBFS ; gain de %3 dB, vers %4 LUFS.")
                  .arg(decibels(s.lufs), decibels(s.crete), decibels(r->gain_db, true), decibels(s.lufs + r->gain_db));
    if (r->gain_db < r->sonie - s.lufs - 0.05)
        *compte += QString::fromUtf8(" La crête l'arrête avant %1 LUFS : il y faudrait un limiteur.").arg(decibels(r->sonie));
    return true;
}

static QString duree_lisible(qint64 secondes) {
    return QString("%1:%2").arg(secondes / 60).arg(secondes % 60, 2, 10, QChar('0'));
}

// La fenêtre d'avancement : le film se rend pendant que l'application de montage reste libre. Avec `feuille`, le
// montage est une feuille de rendu que l'application écrit à la fin de son événement (« Enregistrer », grammaire
// § 15.2) : la fenêtre l'attend, la lit, puis la retire. Tout refus se dit dans la fenêtre.
static int fenetre(const QString &montage, const QString &sortie, const QString &reglages, bool feuille) {
    Film::Rendu rendu;
    QWidget w;
    w.setWindowTitle(QString::fromUtf8("Export du film"));
    auto *v = new QVBoxLayout(&w);
    auto *titre = new QLabel(QString::fromUtf8("<b>Export du film</b>"));
    auto *detail = new QLabel(QString::fromUtf8("Préparation…"));
    detail->setWordWrap(true);
    detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *barre = new QProgressBar;
    barre->setRange(0, 0);   // en attente : la barre va et vient
    auto *boutons = new QHBoxLayout;
    auto *ouvrir = new QPushButton(QString::fromUtf8("Ouvrir le dossier"));
    auto *fermer = new QPushButton(QString::fromUtf8("Annuler"));
    ouvrir->setEnabled(false);
    boutons->addStretch(1);
    boutons->addWidget(ouvrir);
    boutons->addWidget(fermer);
    v->addWidget(titre);
    v->addWidget(barre);
    v->addWidget(detail);
    v->addLayout(boutons);
    w.setMinimumWidth(480);
    // les couleurs du banc de montage (palette_montage.h) : la fenêtre du rendu est de la même maison que la ligne de temps
    w.setStyleSheet(QString(
        "QWidget { background: %1; color: %2; }"
        "QProgressBar { background: %3; border: 1px solid %4; border-radius: 6px; min-height: 14px; max-height: 14px; }"
        "QProgressBar::chunk { background: %5; border-radius: 5px; }"
        "QPushButton { background: %6; border: 1px solid %4; border-radius: 7px; padding: 6px 14px; font-weight: 600; }"
        "QPushButton:hover { border-color: %5; }"
        "QPushButton:disabled { color: %4; }")
        .arg(Banc::fond().name(), Banc::encre().name(), Banc::piste().name(), Banc::bord().name(), Banc::accent().name(), Banc::blanc().name()));
    barre->setTextVisible(false);
    v->setContentsMargins(18, 16, 18, 14);
    v->setSpacing(10);
    enum { ATTENTE, RENDU, FIN } etape = ATTENTE;
    int code = 0;
    QString quoi, sonie_dite;
    QElapsedTimer depuis;
    depuis.start();
    QTimer horloge;
    auto finir = [&](int c, const QString &texte) {
        horloge.stop();
        etape = FIN;
        code = c;
        barre->setRange(0, 1000);
        barre->setValue(c == 0 ? 1000 : 0);
        detail->setText(texte);
        fermer->setText(QString::fromUtf8("Fermer"));
        ouvrir->setEnabled(c == 0);
        dire(c == 0 ? stdout : stderr, texte);
        if (qEnvironmentVariableIsSet("GRYM_FILM_FERMER")) QTimer::singleShot(0, &w, [&w] { w.close(); });   // les essais
    };
    QObject::connect(&horloge, &QTimer::timeout, &w, [&] {
        if (etape == ATTENTE) {
            if (!QFileInfo(montage).isFile()) {
                if (depuis.elapsed() > 20000) finir(1, QString::fromUtf8("La feuille de rendu « %1 » n'est pas arrivée : l'application a-t-elle refusé l'export ?").arg(montage));
                return;
            }
            QByteArray clap;
            Film::Reglages r;
            QString mal;
            const bool lu = lire_fichier(montage, &clap, &mal);
            if (lu && feuille) QFile::remove(montage);
            const bool regle = lu && Film::lire_reglages(reglages, &r, &mal);
            if (regle && !std::isnan(r.sonie)) {   // film 0.16 : la mesure d'abord ; la fenêtre le dit, le temps qu'elle dure
                detail->setText(QString::fromUtf8("Mesure de la sonie du montage…"));
                QApplication::processEvents();
            }
            if (!regle || !regler_sonie(clap, &r, &sonie_dite, &mal) || !rendu.lire(clap, QDir::currentPath(), &mal)
                || !rendu.preparer(sortie, r, &mal) || !rendu.demarrer(&mal)) {
                finir(1, mal);
                return;
            }
            const Film::Bilan &b = rendu.bilan();
            titre->setText(QString::fromUtf8("<b>%1</b>").arg(QFileInfo(b.fichier).fileName().toHtmlEscaped()));
            quoi = b.encodeur.isEmpty() ? QString::fromUtf8("son seul")
                                        : QString::fromUtf8("%1 × %2, encodeur %3").arg(b.largeur).arg(b.hauteur).arg(b.encodeur);
            detail->setText(quoi);
            barre->setRange(0, 1000);
            depuis.restart();
            etape = RENDU;
            return;
        }
        const Film::Rendu::Etat e = rendu.avancer(0);
        if (e == Film::Rendu::EN_COURS) {
            const double part = rendu.part();
            barre->setValue((int)(part * 1000));
            QString reste;
            if (part > 0.02) reste = QString::fromUtf8(" · reste environ %1").arg(duree_lisible((qint64)(depuis.elapsed() / 1000.0 * (1 - part) / part)));
            detail->setText(QString::fromUtf8("%1\n%2 %%3").arg(quoi).arg((int)(part * 100)).arg(reste));
            return;
        }
        if (e == Film::Rendu::ERREUR) { finir(1, rendu.erreur()); return; }
        const Film::Bilan &b = rendu.bilan();
        QString t = QString::fromUtf8("Film prêt en %1 : %2").arg(duree_lisible(depuis.elapsed() / 1000), QDir::toNativeSeparators(b.fichier));
        if (!b.pas_rendus.isEmpty()) t += QString::fromUtf8("\n\nPas encore rendu par le moteur : %1.").arg(b.pas_rendus.join(" ; "));
        if (!b.refuses.isEmpty()) t += QString::fromUtf8("\n\nPlans refusés : %1.").arg(b.refuses.join(", "));
        if (!sonie_dite.isEmpty()) t += "\n\n" + sonie_dite;
        finir(0, t);
    });
    QObject::connect(fermer, &QPushButton::clicked, &w, [&] { w.close(); });
    QObject::connect(ouvrir, &QPushButton::clicked, &w, [&] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(rendu.bilan().fichier).absolutePath()));
    });
    horloge.start(100);
    w.show();
    w.raise();
    w.activateWindow();
    QApplication::exec();
    if (etape != FIN) {   // fermée ou annulée en route : le rendu s'arrête, le fichier inachevé part
        rendu.arreter();
        code = 1;
    }
    return code;
}

int main(int argc, char **argv) {
    bool avec_fenetre = false;
    for (int k = 1; k < argc; k++)
        if (qstrcmp(argv[k], "--fenetre") == 0) avec_fenetre = true;
    // Sans fenêtre (« --attendre », un script, les essais), les titres ne se dessinent comme dans Le Clap que si Qt a de
    // quoi écrire : une plate-forme nommée (QT_QPA_PLATFORM=offscreen) suffit ; sans elle, le moteur garde le titre de GES.
    QScopedPointer<QCoreApplication> app(avec_fenetre ? new QApplication(argc, argv)
                                         : !qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") ? new QGuiApplication(argc, argv)
                                         : new QCoreApplication(argc, argv));
    QCoreApplication::setApplicationName("grym-film");
    QStringList a = QCoreApplication::arguments().mid(1);
    // macOS passe les arguments d'un programme à l'autre avec leurs accents décomposés (« e » puis l'accent) : « légère »
    // n'était plus « légère », et le rendu lancé par l'application y butait (« Format de sortie inconnu », 5 décembre 2026)
    for (QString &x : a) x = x.normalized(QString::NormalizationForm_C);
    // « ~/ » : le dossier de l'utilisateur, comme dans un programme GrymoiR et dans un « .clap » (film 0.9) ; la voix off
    // gardée par L'HyperClap se mesure par ce chemin-là
    for (QString &x : a) if (x.startsWith("~/")) x = QDir::homePath() + x.mid(1);
    const bool attendre = a.removeAll("--attendre") > 0;
    a.removeAll("--fenetre");
    const bool feuille = a.removeAll("--feuille") > 0;
    if (a.isEmpty()) return usage();
    const QString commande = a.takeFirst();
    QString mal;

    if (commande == "mesurer" && (a.size() == 1 || a.size() == 2)) {
        Film::Mesures m;
        if (!Film::mesurer(a[0], &m, &mal)) { dire(stderr, mal); return 1; }
        QJsonObject o;
        o["genre"] = m.genre;
        o["millisecondes"] = (double)m.millisecondes;
        o["images"] = (double)Film::en_images(m.millisecondes, a.value(1, "30"));
        o["largeur"] = m.largeur;
        o["hauteur"] = m.hauteur;
        o["cadence"] = m.cadence;
        o["pistes_son"] = m.pistes_son;
        o["codec_image"] = m.codec_image;
        o["codec_son"] = m.codec_son;
        o["taille"] = (double)m.taille;
        o["nom"] = QFileInfo(a[0]).fileName();
        dire(stdout, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
        return 0;
    }
    if (commande == "figer" && a.size() == 3) {   // l'arrêt sur image : le PNG, à côté de la vidéo ; son chemin sur la sortie
        QString ou;
        bool entier = false;
        const qint64 image = a[1].toLongLong(&entier);
        if (!entier) { dire(stderr, QString::fromUtf8("Image attendue, un nombre entier : « grym-film figer film.mp4 120 30 ».")); return 1; }
        if (!Film::figer(a[0], image, a[2], &ou, &mal)) { dire(stderr, mal); return 1; }
        dire(stdout, ou);
        return 0;
    }
    if (commande == "son" && a.size() == 4) {   // film 0.14 : le son d'un passage, pour les sous-titres
        bool e1 = false, e2 = false;
        const qint64 de = a[1].toLongLong(&e1), a_ = a[2].toLongLong(&e2);
        if (!e1 || !e2) { dire(stderr, QString::fromUtf8("Images attendues, des nombres entiers : « grym-film son film.mp4 0 300 30 ».")); return 1; }
        QString ou;
        if (!Film::extraire_son(a[0], de, a_, a[3], &ou, &mal)) { dire(stderr, mal); return 1; }
        dire(stdout, ou);
        return 0;
    }
    if (commande == "dessiner" && a.size() == 2) {   // ce que la ligne de temps dessine sur un plan (grammaire 3.136)
        Film::Dessin d;
        if (!Film::dessiner(a[0], a[1], &d, &mal)) { dire(stderr, mal); return 1; }
        dire(stdout, QString::fromUtf8(Film::dessin_en_json(d)));
        return 0;
    }
    if (commande == "image" && (a.size() == 4 || a.size() == 5)) {   // la capture : une image du montage entier, en PNG ; le dossier des chemins relatifs, s'il est dit
        QFile f(a[0]);
        if (!f.open(QIODevice::ReadOnly)) { dire(stderr, QString::fromUtf8("« %1 » ne se lit pas.").arg(a[0])); return 1; }
        bool e1 = false, e2 = false;
        const qint64 image = a[1].toLongLong(&e1);
        const int lignes = a[2].toInt(&e2);
        if (!e1 || !e2 || lignes < 16) { dire(stderr, QString::fromUtf8("Image et hauteur attendues : « grym-film image montage.clap 120 1080 sortie.png ».")); return 1; }
        QImage vue;
        if (!Film::image_du_montage(f.readAll(), a.size() == 5 ? a[4] : QFileInfo(a[0]).absolutePath(), image, lignes, &vue, &mal)) { dire(stderr, mal); return 1; }
        if (!vue.save(a[3], "PNG")) { dire(stderr, QString::fromUtf8("« %1 » ne s'écrit pas.").arg(a[3])); return 1; }
        dire(stdout, QFileInfo(a[3]).absoluteFilePath());
        return 0;
    }
    if (commande == "sorties" && a.isEmpty()) {
        for (const QString &f : Film::formats_possibles()) dire(stdout, f);
        return 0;
    }
    if (commande == "verifier" && a.size() == 1) {
        QByteArray clap;
        Film::Rendu rendu;
        if (!lire_fichier(a[0], &clap, &mal) || !rendu.lire(clap, QDir::currentPath(), &mal)) { dire(stderr, mal); return 1; }
        const Film::Bilan &b = rendu.bilan();
        dire(stdout, QString::fromUtf8("Montage « %1 » : %2 plans, %3 médias, %4 images par seconde, %5 images.")
                         .arg(b.nom).arg(b.plans).arg(b.medias).arg(b.cadence).arg(b.images));
        for (const Film::PlanPlace &pp : b.places)
            dire(stdout, QString::fromUtf8("  %1 %2 début %3, durée %4").arg(pp.piste, pp.cle).arg(pp.debut).arg(pp.duree));
        if (!b.medias_a_relier.isEmpty()) {
            dire(stderr, QString::fromUtf8("Des médias sont à relier, leur fichier manque : %1.").arg(b.medias_a_relier.join(", ")));
            return 1;
        }
        return 0;
    }
    if (commande == "sonie" && a.size() == 1) {   // film 0.16 : la sonie d'un son, d'une vidéo, ou d'un montage entier
        Film::Sonie s;
        bool fait = false;
        if (a[0].endsWith(".clap", Qt::CaseInsensitive)) {
            QByteArray clap;
            fait = lire_fichier(a[0], &clap, &mal) && Film::sonie_du_montage(clap, QFileInfo(a[0]).absolutePath(), &s, &mal);
        } else
            fait = Film::mesurer_sonie(a[0], &s, &mal);
        if (!fait) { dire(stderr, mal); return 1; }
        QJsonObject o;
        o["lufs"] = s.silence ? QJsonValue() : QJsonValue(std::round(s.lufs * 100) / 100);
        o["crete"] = std::round(s.crete * 100) / 100;
        dire(stdout, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
        return 0;
    }
    if (commande == "rendre" && a.size() == 3) {
        if (avec_fenetre) return fenetre(a[0], a[1], a[2], feuille);
        QString sonie_dite;
        QByteArray clap;
        Film::Reglages r;
        Film::Rendu rendu;
        if (!Film::lire_reglages(a[2], &r, &mal)) { dire(stderr, mal); return 1; }
        if (feuille) {
            // la feuille de rendu n'est pas encore écrite (l'application l'écrit à la fin de son événement) : une feuille
            // qui traîne est celle d'un rendu d'avant, on l'ôte ; la fenêtre attendra la nouvelle
            if (Film::extension(r.format).isEmpty() || !Film::formats_possibles().contains(r.format)) {
                dire(stderr, QString::fromUtf8("Le format « %1 » demande un encodeur que cet ordinateur n'a pas. Les formats possibles ici : %2.")
                                 .arg(r.format, Film::formats_possibles().join(", ")));
                return 1;
            }
            QFile::remove(a[0]);
        } else if (!lire_fichier(a[0], &clap, &mal) || (attendre && !regler_sonie(clap, &r, &sonie_dite, &mal))
                   || !rendu.lire(clap, QDir::currentPath(), &mal) || !rendu.preparer(a[1], r, &mal)) {
            dire(stderr, mal);
            return 1;
        }
        const Film::Bilan &b = rendu.bilan();
        if (!attendre) {
            // le rendu part dans son propre processus, avec sa fenêtre, et la commande rend la main
            rendu.arreter();
            QStringList args = { "rendre", a[0], a[1], a[2], "--fenetre" };
            if (feuille) args << "--feuille";
            // ses sorties ne sont pas celles de la commande : qui lit la sortie de la commande n'attend pas la fin du film
            QProcess detache;
            detache.setProgram(QCoreApplication::applicationFilePath());
            detache.setArguments(args);
            detache.setWorkingDirectory(QDir::currentPath());
            detache.setStandardInputFile(QProcess::nullDevice());
            // GRYM_FILM_JOURNAL (atelier 1.103) : un fichier où la fenêtre écrit ce qu'elle dit, pour savoir pourquoi un rendu
            // n'aboutit pas (les essais, ou un diagnostic à la main) ; sinon ses sorties ne vont nulle part
            const QString journal = qEnvironmentVariable("GRYM_FILM_JOURNAL");
            detache.setStandardOutputFile(journal.isEmpty() ? QProcess::nullDevice() : journal, QIODevice::Append);
            detache.setStandardErrorFile(journal.isEmpty() ? QProcess::nullDevice() : journal, QIODevice::Append);
            if (!detache.startDetached()) {
                dire(stderr, QString::fromUtf8("La fenêtre du rendu ne démarre pas."));
                return 1;
            }
            dire(stdout, feuille ? QString::fromUtf8("Rendu lancé.") : QString::fromUtf8("Rendu lancé : %1").arg(QDir::toNativeSeparators(b.fichier)));
            return 0;
        }
        if (!rendu.demarrer(&mal)) { dire(stderr, mal); return 1; }
        int dernier = -1;
        for (;;) {
            const Film::Rendu::Etat e = rendu.avancer(200);
            if (e == Film::Rendu::ERREUR) { dire(stderr, rendu.erreur()); return 1; }
            if (e == Film::Rendu::FINI) break;
            const int pc = (int)(rendu.part() * 100);
            if (pc / 10 != dernier / 10) { dernier = pc; dire(stderr, QString("  %1 %").arg(pc)); }
        }
        dire(stdout, QString::fromUtf8("Film prêt : %1").arg(QDir::toNativeSeparators(b.fichier)));
        if (!b.encodeur.isEmpty()) dire(stdout, QString::fromUtf8("Encodeur : %1, %2 × %3.").arg(b.encodeur).arg(b.largeur).arg(b.hauteur));
        dire(stdout, QString::fromUtf8("Plans rendus : %1 sur %2.").arg(b.rendus).arg(b.plans));
        if (!sonie_dite.isEmpty()) dire(stdout, sonie_dite);
        for (const QString &x : b.refuses) dire(stdout, QString::fromUtf8("Plan refusé : %1.").arg(x));
        for (const QString &x : b.pas_rendus) dire(stdout, QString::fromUtf8("Pas encore rendu : %1.").arg(x));
        return 0;
    }
    return usage();
}
