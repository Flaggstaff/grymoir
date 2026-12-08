// GrymoiR : l'atelier, l'aperçu (grammaire 3.76, § 22.32). Voir apercu.h.
#ifdef GRYMOIR_GES
// GStreamer d'abord : ses en-têtes emploient « signals », que Qt définit en mot-clé
#include <ges/ges.h>
#include <gst/app/gstappsink.h>
#endif

#include "apercu.h"
#include <QJsonObject>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QCloseEvent>
#include <QMouseEvent>
#include <QScreen>
#include "gst_environnement.h"
#ifdef GRYMOIR_GES
#include "moteur_film.h"
#endif
#include "palette_montage.h"
#include "theme.h"

#include <QApplication>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include "vue_ecran.h"
#include <QKeyEvent>
#include <functional>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

// Un nombre de cellule tel que la machine l'écrit (« 1'200 », « 2,5 ») ; repli sinon.
static double nombre_lu(QString x, double repli) {
    if (x.startsWith(QChar(0x1d))) x = x.mid(2);
    x.remove(QChar('\'')).remove(QChar(0x2019)).remove(QChar(' ')).remove(QChar(0x202f));
    x.replace(QChar(0x2212), QChar('-')).replace(QChar(','), QChar('.'));
    bool ok = false;
    const double v = x.toDouble(&ok);
    return ok ? v : repli;
}
static QString cellule(const QStringList &c, int r, int nc, int k) {
    if (k >= nc || r * nc + k >= c.size()) return QString();
    const QString &x = c[r * nc + k];
    return x.startsWith(QChar(0x1d)) ? x.mid(2) : x;
}

struct Apercu::Moteur {
#ifdef GRYMOIR_GES
    GESTimeline *ligne = nullptr;
    GESPipeline *tuyau = nullptr;
    GstElement *puits = nullptr;   // appsink : les images, en BGRx
    Film::Rendu *film = nullptr;   // 3.100 : le montage de l'aperçu du film ; il garde ce que sa ligne de temps emploie
    void detruire() {
        if (tuyau) {
            // un saut en cours fini d'abord : arrêté au milieu d'un changement d'état, le tuyau de GES restait parfois
            // coincé (6 décembre 2026, vu par le guetteur de test_atelier)
            gst_element_get_state(GST_ELEMENT(tuyau), nullptr, nullptr, 5 * GST_SECOND);
            gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_NULL);
            gst_object_unref(tuyau);   // libère aussi la ligne de temps et le puits
        } else if (ligne)
            gst_object_unref(ligne);
        tuyau = nullptr;
        ligne = nullptr;
        puits = nullptr;
        delete film;
        film = nullptr;
    }
#endif
};

Apercu::Apercu(QWidget *parent) : QWidget(parent), m_(new Moteur) {
    setObjectName("apercu");
    setAccessibleName(QString::fromUtf8("Aperçu"));
    setMinimumSize(320, 220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    // la barre de transport, sur le fond sombre du banc (palette_montage.h) : début, image d'avant, lire, image d'après, fin
    auto *barre = new QHBoxLayout;
    barre->setContentsMargins(8, 4, 8, 6);
    barre->setSpacing(6);
    auto petit = [this, barre](const char *texte, const char *bulle, std::function<void()> f) {
        auto *b = new QPushButton(QString::fromUtf8(texte));
        b->setToolTip(QString::fromUtf8(bulle));
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedWidth(38);
        connect(b, &QPushButton::clicked, this, f);
        barre->addWidget(b);
    };
    barre->addStretch(1);
    petit("⏮", "Au début (Début)", [this] { pas(-tete_); });
    petit("◀", "Une image avant (flèche gauche ; Maj : une seconde)", [this] { pas(-1); });
    bouton_ = new QPushButton(QString::fromUtf8("Lire"));
    bouton_->setObjectName("apercu-lire");
    bouton_->setToolTip(QString::fromUtf8("Lire ou arrêter (espace)"));
    bouton_->setFocusPolicy(Qt::NoFocus);
    bouton_->setMinimumWidth(86);
    barre->addWidget(bouton_);
    petit("▶", "Une image après (flèche droite ; Maj : une seconde)", [this] { pas(1); });
    petit("⏭", "À la fin (Fin)", [this] { pas(fin_ - tete_); });
    petit("⛶", "Plein écran (F ; Échap pour en sortir)", [this] { plein_ecran(true); });
    petit("📷", "Capturer cette image en PNG, dans le dossier Images", [this] { capturer(); });
    voix_ = new QPushButton(QString::fromUtf8("🎙"));
    voix_->setObjectName("apercu-voix");
    voix_->setToolTip(QString::fromUtf8("Voix off : enregistrer au micro pendant que le film défile, sans son ; un second clic arrête"));
    voix_->setFocusPolicy(Qt::NoFocus);
    voix_->hide();
    connect(voix_, &QPushButton::clicked, this, [this] { emit voix_voulue(); });
    barre->addWidget(voix_);
    // atelier 1.115 : « Tout voir », caché tant qu'aucune ligne de temps n'est reliée (Apercu::permettre_tout_voir)
    tout_voir_ = new QPushButton(QString::fromUtf8("Tout voir"));
    tout_voir_->setObjectName("apercu-tout-voir");
    tout_voir_->setToolTip(QString::fromUtf8("Tout voir : le montage entier dans la ligne de temps (+ et − pour grossir et réduire)"));
    tout_voir_->setFocusPolicy(Qt::NoFocus);
    tout_voir_->hide();
    connect(tout_voir_, &QPushButton::clicked, this, [this] { emit tout_voir_voulu(); });
    barre->addWidget(tout_voir_);
    temps_ = new QLabel;
    temps_->setObjectName("apercu-temps");
    barre->addSpacing(10);
    barre->addWidget(temps_);
    barre->addStretch(1);
    setStyleSheet(QString(
        "QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 7px; padding: 5px 8px; font-weight: 600; min-height: 22px; }"
        "QPushButton:hover { border-color: %4; }"
        "QPushButton:disabled { color: %3; }"
        "QPushButton#apercu-lire { background: %4; color: #231C3A; border-color: %4; }"
        "QLabel#apercu-temps { color: %2; font-family: monospace; font-weight: 600; }")
        .arg(Banc::blanc().name(), Banc::encre().name(), Banc::bord().name(), Banc::accent().name()));
    auto *pile = new QVBoxLayout(this);
    pile->setContentsMargins(0, 0, 0, 0);
    pile->addStretch(1);
    pile->addLayout(barre);
    qApp->installEventFilter(this);
    horloge_ = new QTimer(this);
    horloge_->setInterval(15);
    connect(horloge_, &QTimer::timeout, this, &Apercu::tic);
    connect(bouton_, &QPushButton::clicked, this, [this] { lecture_ ? arreter() : lire(); });
#ifdef GRYMOIR_GES
    // les greffons embarqués avec l'application (Windows) se trouvent avant gst_init (gst_environnement.h)
    static const bool pret = [] { gst_environnement_embarque(); gst_init(nullptr, nullptr); return ges_init(); }();
    if (!pret) bouton_->setEnabled(false);
#else
    bouton_->setEnabled(false);
#endif
    ecrire_temps();
}

namespace {
// La fenêtre du plein écran : elle ne fait que dessiner la dernière image de son aperçu, au plus grand, sur du noir.
class PleinEcran : public QWidget {
public:
    explicit PleinEcran(Apercu *a) : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint), apercu_(a) {
        setObjectName("apercu-plein");
        setAttribute(Qt::WA_DeleteOnClose, false);
        setCursor(Qt::BlankCursor);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        const QImage i = apercu_->image();
        if (i.isNull()) return;
        const QSize t = i.size().scaled(size(), Qt::KeepAspectRatio);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRect((width() - t.width()) / 2, (height() - t.height()) / 2, t.width(), t.height()), i);
    }
    void mouseDoubleClickEvent(QMouseEvent *) override { apercu_->plein_ecran(false); }
    void closeEvent(QCloseEvent *e) override { e->ignore(); apercu_->plein_ecran(false); }   // la croix, Cmd+W : il en sort
private:
    Apercu *apercu_;
};
}   // namespace

QString Apercu::capturer() {
#ifdef GRYMOIR_GES
    if (!film_ || signature_.isEmpty() || fin_ <= 0) {
        emit capture_dite(QString::fromUtf8("Rien à capturer : le montage est vide."), false);
        return QString();
    }
    if (lecture_) arreter();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // 6 décembre 2026 : par grym-film, dans son propre processus, et borné. Fait ici, l'image du montage bloquait parfois
    // pour de bon : GES restait dans un changement d'état de son tuyau (vu sous Linux par le guetteur de test_atelier, une
    // fois sur trois ; sans doute le blocage de l'essai de l'atelier sur un Mac). Un processus coincé, lui, s'arrête.
    QImage vue;
    QString erreur;
    bool ok = false;
    QTemporaryDir tmp;
    QFile feuille(tmp.filePath("montage.clap"));
    if (tmp.isValid() && feuille.open(QIODevice::WriteOnly) && feuille.write(signature_.toUtf8()) > 0) {
        feuille.close();
        QProcess outil;
        outil.start(outil_livre("grym-film", QCoreApplication::applicationDirPath()),
                    { "image", feuille.fileName(), QString::number(qBound(0L, tete_, fin_ - 1)), "1080", tmp.filePath("vue.png"), QDir::currentPath() });
        if (!outil.waitForFinished(120000)) {
            outil.kill();
            outil.waitForFinished(5000);
            erreur = QString::fromUtf8("La capture n'a pas abouti en deux minutes : elle est abandonnée.");
        } else if (outil.exitStatus() != QProcess::NormalExit || outil.exitCode() != 0) {
            erreur = QString::fromUtf8(outil.readAllStandardError()).trimmed();
            if (erreur.isEmpty()) erreur = QString::fromUtf8("La capture n'a pas abouti : grym-film s'est arrêté.");
        } else
            ok = vue.load(tmp.filePath("vue.png"));
        if (!ok && erreur.isEmpty()) erreur = QString::fromUtf8("La capture n'a pas abouti.");
    } else
        erreur = QString::fromUtf8("La capture n'a pas de place pour travailler (dossier temporaire).");
    QApplication::restoreOverrideCursor();
    if (!ok) { emit capture_dite(erreur, false); return QString(); }
    QString dossier = qEnvironmentVariable("GRYM_DOSSIER_CAPTURES");   // les essais
    if (dossier.isEmpty()) dossier = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dossier.isEmpty() || !QDir().mkpath(dossier)) dossier = QDir::homePath();
    // le nom du montage, sans ce qu'un nom de fichier refuse ; le temps de la tête, comme l'écrit Le Clap
    QString nom = QJsonDocument::fromJson(signature_.toUtf8()).object().value("projet").toObject().value("nom").toString().trimmed();
    nom.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), "-");
    if (nom.isEmpty()) nom = QString::fromUtf8("montage");
    QString temps = Banc::temps(tete_, num_, den_);
    temps.replace(QRegularExpression(QStringLiteral("[:.]")), "-");
    QString chemin = QDir(dossier).filePath(nom + "-" + temps + ".png");
    for (int k = 2; QFileInfo::exists(chemin) && k < 1000; k++) chemin = QDir(dossier).filePath(QString("%1-%2 (%3).png").arg(nom, temps).arg(k));
    if (!vue.save(chemin, "PNG")) {
        emit capture_dite(QString::fromUtf8("L'image ne s'écrit pas dans « %1 ».").arg(QDir::toNativeSeparators(dossier)), false);
        return QString();
    }
    emit capture_dite(QString::fromUtf8("Image capturée en %1 × %2 : %3").arg(vue.width()).arg(vue.height()).arg(QDir::toNativeSeparators(chemin)), true);
    return chemin;
#else
    emit capture_dite(QString::fromUtf8("Cet atelier a été construit sans GStreamer : pas de capture."), false);
    return QString();
#endif
}

static QElapsedTimer sortie_du_plein_ecran;
bool Apercu::plein_ecran_quitte_a_l_instant() { return sortie_du_plein_ecran.isValid() && sortie_du_plein_ecran.elapsed() < 400; }

void Apercu::plein_ecran(bool oui) {
    if (oui == (plein_ != nullptr)) return;
    if (!oui) {
        sortie_du_plein_ecran.start();
        QWidget *w = plein_;
        plein_ = nullptr;
        w->hide();
        w->deleteLater();
        if (window()) { window()->raise(); window()->activateWindow(); }
        return;
    }
    plein_ = new PleinEcran(this);
    if (QScreen *e = window() ? window()->screen() : nullptr) plein_->setGeometry(e->geometry());   // l'écran où est le banc
    plein_->showFullScreen();
    plein_->raise();
    plein_->activateWindow();
}

Apercu::~Apercu() {
    if (plein_) { plein_->hide(); delete plein_; plein_ = nullptr; }
#ifdef GRYMOIR_GES
    m_->detruire();
#endif
    delete m_;
}

bool Apercu::moteur() const {
#ifdef GRYMOIR_GES
    return true;
#else
    return false;
#endif
}

long Apercu::position() const { return tete_; }

QString Apercu::temps_ecrit() const {
    return Banc::temps(tete_, num_, den_) + QString::fromUtf8("  /  ") + Banc::temps(fin_, num_, den_);
}

void Apercu::ecrire_temps() {
    temps_->setText(temps_ecrit());
    temps_->setToolTip(QString::fromUtf8("Image %1 sur %2").arg(tete_).arg(fin_));
    emit tete_montree(tete_);
}

void Apercu::pas(long images) {
    if (lecture_) arreter();
    const long cible = qBound(0L, tete_ + images, qMax(0L, fin_));
    if (cible == tete_) return;
    aller_a(cible);
    emit tete_changee(tete_);
}

// Les raccourcis de Le Clap, tant que l'écran de l'aperçu est dessus et qu'on n'écrit pas dans une zone : espace lit et
// arrête ; les flèches avancent d'une image, d'une seconde avec Maj ; Début et Fin ; + et - pour la ligne de temps. La
// zone de la tête de lecture, où l'on ne tape que des chiffres, les laisse passer aussi.
bool Apercu::eventFilter(QObject *o, QEvent *e) {
    if (e->type() != QEvent::KeyPress || !isVisible()) return QWidget::eventFilter(o, e);
    if (QWidget *modale = QApplication::activeModalWidget(); modale && modale != window()) return false;
    if (QWidget *active = QApplication::activeWindow(); active && active != window() && active != plein_) return false;
    auto *k = static_cast<QKeyEvent *>(e);
    if (k->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    QWidget *f = QApplication::focusWidget();
    const bool tete = f && f == qobject_cast<QWidget *>(property("zone-tete").value<QObject *>());
    if (f && !tete && (f->inherits("QLineEdit") || f->inherits("QTextEdit") || f->inherits("QPlainTextEdit")
                       || f->inherits("QAbstractSpinBox") || f->inherits("QComboBox"))) return false;
    const long seconde = qMax(1L, (long)((num_ + den_ / 2) / den_));
    const bool maj = k->modifiers() & Qt::ShiftModifier;
    switch (k->key()) {
    case Qt::Key_F: if (tete) return false; plein_ecran(!plein_); return true;   // atelier 1.100 : le plein écran de Le Clap
    case Qt::Key_Escape: if (!plein_) return false; plein_ecran(false); return true;
    case Qt::Key_Space: if (!bouton_->isEnabled()) return false; lecture_ ? arreter() : lire(); return true;
    case Qt::Key_Left: if (tete) return false; pas(maj ? -seconde : -1); return true;
    case Qt::Key_Right: if (tete) return false; pas(maj ? seconde : 1); return true;
    case Qt::Key_Home: if (tete) return false; pas(-tete_); return true;
    case Qt::Key_End: if (tete) return false; pas(fin_ - tete_); return true;
    // atelier 1.136 : K met en pause, J recule d'une seconde (et met en pause), comme les monteurs ; L reste « Lier »
    case Qt::Key_K: if (tete) return false; if (lecture_) arreter(); return true;
    case Qt::Key_J: if (tete) return false; if (lecture_) arreter(); pas(-qMin<long>(seconde, tete_)); return true;
    case Qt::Key_Plus: case Qt::Key_Equal: if (tete) return false; emit zoom_voulu(true); return true;
    case Qt::Key_Minus: if (tete) return false; emit zoom_voulu(false); return true;
    default: return false;
    }
}

void Apercu::donner_film(const QString &clap) {
    film_ = true;
    if (clap == signature_) return;   // le même montage : la tête reste où elle est, sans rien relire
    signature_ = clap;
    reconstruire_film(clap);
    aller_a(tete_);
}

// Le montage entier, lu et monté par le moteur du film, en 540 lignes : ce que le film rend, l'aperçu le montre (la
// retouche, le placement, le fond vert, les titres, les fondus, la vitesse, les effets du son). Un montage illisible ou
// vide laisse l'aperçu noir.
void Apercu::reconstruire_film(const QString &clap) {
    rendus_ = 0;
    introuvables_ = 0;
    fin_ = 0;
    num_ = 30;
    den_ = 1;
#ifdef GRYMOIR_GES
    m_->detruire();
    auto *film = new Film::Rendu;
    QString erreur;
    if (!film->lire(clap.toUtf8(), QDir::currentPath(), &erreur) || film->bilan().images <= 0) {
        delete film;
        update();
        return;
    }
    num_ = film->cadence_num();
    den_ = film->cadence_den();
    fin_ = (long)film->bilan().images;
    introuvables_ = film->bilan().medias_a_relier.size();
    m_->ligne = static_cast<GESTimeline *>(film->monter(540));
    m_->film = film;
    rendus_ = film->bilan().rendus;
    brancher();
#else
    Q_UNUSED(clap);
#endif
    update();
}

void Apercu::brancher() {
#ifdef GRYMOIR_GES
    m_->tuyau = ges_pipeline_new();
    ges_pipeline_set_timeline(m_->tuyau, m_->ligne);
    m_->puits = gst_element_factory_make("appsink", nullptr);
    GstCaps *bgrx = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "BGRx", nullptr);
    g_object_set(m_->puits, "caps", bgrx, "max-buffers", 1, "drop", TRUE, "sync", TRUE, nullptr);
    gst_caps_unref(bgrx);
    ges_pipeline_preview_set_video_sink(m_->tuyau, m_->puits);
    // atelier 1.151 : le son passe par « level », qui relève la crête de chaque voie pour les vumètres, puis par la sortie
    // du système ; les essais n'ont pas de carte son : un puits muet, qui ne suit pas l'horloge, comme le « fakesink »
    // d'avant (7 décembre 2026 : réglé sur l'horloge, l'essai de l'atelier s'est bloqué une fois sur un Mac, à la
    // fermeture d'un aperçu)
    // L'essai des vumètres, lui, demande un puits à l'heure (GRYMOIR_SON_A_L_HEURE) : libre, le son file d'un trait
    // jusqu'au bout du montage, la lecture s'arrête au premier tour et éteint les vumètres avant qu'on les voie
    const bool essais = !qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS");
    const bool a_l_heure = !qEnvironmentVariableIsEmpty("GRYMOIR_SON_A_L_HEURE");
    GstElement *son = gst_parse_bin_from_description(essais
        ? (a_l_heure ? "audioconvert ! audio/x-raw,channels=2 ! level interval=50000000 post-messages=true ! fakesink sync=true"
                     : "audioconvert ! audio/x-raw,channels=2 ! level interval=50000000 post-messages=true ! fakesink sync=false")
        : "audioconvert ! audio/x-raw,channels=2 ! level interval=50000000 post-messages=true ! autoaudiosink", TRUE, nullptr);
    if (son) ges_pipeline_preview_set_audio_sink(m_->tuyau, son);
    else if (essais) ges_pipeline_preview_set_audio_sink(m_->tuyau, gst_element_factory_make("fakesink", nullptr));
    ges_pipeline_set_mode(m_->tuyau, GES_PIPELINE_MODE_PREVIEW);
    gst_element_set_state(GST_ELEMENT(m_->tuyau), GST_STATE_PAUSED);
    if (muet_) muet(true);   // un montage relu pendant une prise de voix reste sans son
#endif
}

// La voix off (atelier 1.109) : le bouton du micro, et la lecture sans son pendant la prise.
void Apercu::permettre_voix() {
    if (voix_) voix_->show();
}

void Apercu::permettre_tout_voir() {
    if (tout_voir_) tout_voir_->show();
}

void Apercu::montrer_prise(bool en_cours) {
    if (!voix_) return;
    voix_->setText(QString::fromUtf8(en_cours ? "■ Voix" : "🎙"));
    voix_->setProperty("prise", en_cours);
}

void Apercu::muet(bool oui) {
    muet_ = oui;
#ifdef GRYMOIR_GES
    if (!m_ || !m_->tuyau) return;
    // le « playsink » que GES range dans son tuyau porte « mute » : on le cherche par sa fabrique, pas par son nom
    GstIterator *it = gst_bin_iterate_recurse(GST_BIN(m_->tuyau));
    GValue v = G_VALUE_INIT;
    bool fini = false;
    while (!fini) {
        switch (gst_iterator_next(it, &v)) {
        case GST_ITERATOR_OK: {
            GstElement *e = GST_ELEMENT(g_value_get_object(&v));
            GstElementFactory *f = gst_element_get_factory(e);
            if (f && g_strcmp0(GST_OBJECT_NAME(f), "playsink") == 0) g_object_set(e, "mute", oui ? TRUE : FALSE, nullptr);
            g_value_reset(&v);
            break;
        }
        case GST_ITERATOR_RESYNC: gst_iterator_resync(it); break;
        default: fini = true; break;
        }
    }
    g_value_unset(&v);
    gst_iterator_free(it);
#endif
}

void Apercu::donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes) {
    if (film_) return;   // 3.100 : l'aperçu du film reçoit son montage par donner_film
    const QString signature = QString::number(nb_lignes) + "|" + QString::number(nb_colonnes) + "|" + cellules.join(QChar(0x1f));
    if (signature == signature_) return;   // rien n'a changé : la tête reste où elle est, sans relire les fichiers
    signature_ = signature;
    reconstruire(cellules, nb_lignes, nb_colonnes);
    aller_a(tete_);
}

void Apercu::reconstruire(const QStringList &c, int n, int nc) {
    rendus_ = 0;
    introuvables_ = 0;
    fin_ = 0;
    // la cadence : la septième colonne de la première ligne, « 30000/1001 » ou « 30 »
    num_ = 30;
    den_ = 1;
    if (n > 0 && nc >= 7) {
        const QStringList f = cellule(c, 0, nc, 6).trimmed().split('/');
        const int a = f.value(0).toInt(), b = f.size() > 1 ? f.value(1).toInt() : 1;
        if (a > 0 && b > 0) { num_ = a; den_ = b; }
    }
    for (int r = 0; r < n; r++)
        fin_ = qMax(fin_, (long)nombre_lu(cellule(c, r, nc, 1), 0) + (long)nombre_lu(cellule(c, r, nc, 2), 0));
#ifdef GRYMOIR_GES
    m_->detruire();
    if (!n || nc < 5) { update(); return; }
    auto temps = [this](double images) -> GstClockTime {
        return images <= 0 ? 0 : gst_util_uint64_scale((guint64)std::llround(images), (guint64)GST_SECOND * (guint64)den_, (guint64)num_);
    };
    GESTimeline *tl = ges_timeline_new();
    GESTrack *video = GES_TRACK(ges_video_track_new()), *audio = GES_TRACK(ges_audio_track_new());
    GstCaps *contrainte = gst_caps_new_simple("video/x-raw", "width", G_TYPE_INT, 960, "height", G_TYPE_INT, 540,
                                              "framerate", GST_TYPE_FRACTION, num_, den_, nullptr);
    ges_track_set_restriction_caps(video, contrainte);
    gst_caps_unref(contrainte);
    ges_timeline_add_track(tl, video);
    ges_timeline_add_track(tl, audio);
    QVector<GESLayer *> couches;   // une couche par piste, la piste 1 dessus (priorité 0)
    for (int r = 0; r < n; r++) {
        const QString fichier = cellule(c, r, nc, 3).trimmed();
        if (fichier.isEmpty()) continue;   // un titre, un carton : pas rendu
        if (!QFileInfo(fichier).isFile()) { introuvables_++; continue; }
        const int piste = qBound(1, (int)nombre_lu(cellule(c, r, nc, 0), 1), 64);
        while (couches.size() < piste) couches << ges_timeline_append_layer(tl);
        GError *e = nullptr;
        const QByteArray uri = QUrl::fromLocalFile(QFileInfo(fichier).absoluteFilePath()).toEncoded();
        GESUriClipAsset *a = ges_uri_clip_asset_request_sync(uri.constData(), &e);
        if (!a) { g_clear_error(&e); introuvables_++; continue; }
        const double debut = nombre_lu(cellule(c, r, nc, 1), 0), duree = nombre_lu(cellule(c, r, nc, 2), 0);
        const double entree = nombre_lu(cellule(c, r, nc, 4), 0);
        GESClip *clip = ges_layer_add_asset(couches[piste - 1], GES_ASSET(a), temps(debut),
                                            ges_uri_clip_asset_is_image(a) ? 0 : temps(entree), temps(duree), GES_TRACK_TYPE_UNKNOWN);
        gst_object_unref(a);
        if (clip) rendus_++;
    }
    ges_timeline_commit_sync(tl);
    m_->ligne = tl;
    brancher();
#else
    Q_UNUSED(c);
#endif
    update();
}

void Apercu::aller_a(long image) {
    tete_ = qMax(0L, image);
    ecrire_temps();
#ifdef GRYMOIR_GES
    if (!m_->tuyau) { update(); return; }
    if (lecture_) arreter();
    // un tuyau qui n'a pas fini de se mettre en pause ignore la recherche : elle attend son tour dans tic()
    if (gst_element_get_state(GST_ELEMENT(m_->tuyau), nullptr, nullptr, 0) == GST_STATE_CHANGE_SUCCESS) chercher();
    else recherche_ = true;
    attente_ = 400;   // six secondes au plus pour l'image de cette tête
    horloge_->start();
#endif
}

#ifdef GRYMOIR_GES
void Apercu::chercher() {
    recherche_ = false;
    const GstClockTime t = gst_util_uint64_scale((guint64)tete_, (guint64)GST_SECOND * (guint64)den_, (guint64)num_);
    gst_element_seek_simple(GST_ELEMENT(m_->tuyau), GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), (gint64)t);
}
#endif

void Apercu::lire() {
#ifdef GRYMOIR_GES
    if (!m_->tuyau) return;
    if (tete_ >= fin_) aller_a(0);
    lecture_ = true;
    bouton_->setText(QString::fromUtf8("Arrêter"));
    gst_element_set_state(GST_ELEMENT(m_->tuyau), GST_STATE_PLAYING);
    horloge_->start();
#endif
}

void Apercu::arreter() {
#ifdef GRYMOIR_GES
    if (!lecture_ || !m_->tuyau) return;
    lecture_ = false;
    bouton_->setText(QString::fromUtf8("Lire"));
    gst_element_set_state(GST_ELEMENT(m_->tuyau), GST_STATE_PAUSED);
    gint64 pos = 0;
    if (gst_element_query_position(GST_ELEMENT(m_->tuyau), GST_FORMAT_TIME, &pos))
        tete_ = (long)std::llround((double)pos * num_ / ((double)GST_SECOND * den_));
    horloge_->stop();
    niveaux_.clear();   // atelier 1.151 : à l'arrêt, les vumètres s'éteignent
    update();
    ecrire_temps();
    emit tete_changee(tete_);
#endif
}

void Apercu::tic() {
#ifdef GRYMOIR_GES
    if (!m_->puits) { horloge_->stop(); return; }
    if (recherche_) {   // la recherche attend que le tuyau soit en pause ; l'image d'avant ne compte pas
        if (gst_element_get_state(GST_ELEMENT(m_->tuyau), nullptr, nullptr, 0) == GST_STATE_CHANGE_SUCCESS) chercher();
        else if (--attente_ <= 0) horloge_->stop();
        return;
    }
    GstSample *s = lecture_ ? gst_app_sink_try_pull_sample(GST_APP_SINK(m_->puits), 0)
                            : gst_app_sink_try_pull_preroll(GST_APP_SINK(m_->puits), 0);
    if (s) {
        GstBuffer *b = gst_sample_get_buffer(s);
        const GstStructure *st = gst_caps_get_structure(gst_sample_get_caps(s), 0);
        int w = 0, h = 0;
        gst_structure_get_int(st, "width", &w);
        gst_structure_get_int(st, "height", &h);
        GstMapInfo carte;
        if (b && w > 0 && h > 0 && gst_buffer_map(b, &carte, GST_MAP_READ)) {
            if (carte.size >= (gsize)w * (gsize)h * 4)
                image_ = QImage(carte.data, w, h, w * 4, QImage::Format_RGB32).copy();   // la copie survit au tampon
            gst_buffer_unmap(b, &carte);
        }
        gst_sample_unref(s);
        update();
        if (!lecture_) { horloge_->stop(); return; }
    }
    if (lecture_) lire_niveaux();
    if (lecture_) {
        gint64 pos = 0;
        if (gst_element_query_position(GST_ELEMENT(m_->tuyau), GST_FORMAT_TIME, &pos)) {
            tete_ = (long)std::llround((double)pos * num_ / ((double)GST_SECOND * den_));
            ecrire_temps();
        }
        if (tete_ >= fin_ && fin_ > 0) arreter();   // au bout du montage
    } else if (--attente_ <= 0)
        horloge_->stop();
#else
    horloge_->stop();
#endif
}

// Les messages « level » arrivés depuis le dernier tour : le dernier donne la crête de chaque voie (atelier 1.151).
void Apercu::lire_niveaux() {
#ifdef GRYMOIR_GES
    if (!m_->tuyau) return;
    GstBus *bus = gst_element_get_bus(GST_ELEMENT(m_->tuyau));
    bool vu = false;
    while (GstMessage *m = gst_bus_pop_filtered(bus, GST_MESSAGE_ELEMENT)) {
        const GstStructure *st = gst_message_get_structure(m);
        const GValue *pic = st && gst_structure_has_name(st, "level") ? gst_structure_get_value(st, "peak") : nullptr;
        if (pic) {
            QVector<double> n;
            if (GST_VALUE_HOLDS_ARRAY(pic))
                for (guint k = 0; k < gst_value_array_get_size(pic); k++) n << g_value_get_double(gst_value_array_get_value(pic, k));
            else {   // « level » range ses crêtes dans un GValueArray, que GLib dit dépassé
                G_GNUC_BEGIN_IGNORE_DEPRECATIONS
                if (G_VALUE_HOLDS(pic, g_value_array_get_type())) {
                    const GValueArray *t = static_cast<const GValueArray *>(g_value_get_boxed(pic));
                    for (guint k = 0; t && k < t->n_values; k++) n << g_value_get_double(g_value_array_get_nth(const_cast<GValueArray *>(t), k));
                }
                G_GNUC_END_IGNORE_DEPRECATIONS
            }
            if (!n.isEmpty()) { niveaux_ = n; vu = true; }
        }
        gst_message_unref(m);
    }
    gst_object_unref(bus);
    if (vu) update();
#endif
}

void Apercu::paintEvent(QPaintEvent *) {
    if (plein_) plein_->update();   // la même image, au plus grand
    QPainter p(this);
    const QRect cadre = rect().adjusted(0, 0, 0, -(bouton_->sizeHint().height() + 14));
    p.fillRect(rect(), Banc::barre());
    p.fillRect(cadre, Banc::ecran());
    // atelier 1.151 : les vumètres, deux barres au bord droit, de − 60 à 0 dB : vertes, jaunes au-delà de − 12, rouges
    // au-delà de − 3
    auto vumetres = [&]() {
        if (niveaux_.isEmpty()) return;
        const int h = cadre.height() - 16, l = 5;
        for (int k = 0; k < niveaux_.size() && k < 2; k++) {
            const QRect fond(cadre.right() - 8 - (2 - k) * (l + 3) + 3, cadre.top() + 8, l, h);
            p.fillRect(fond, QColor(0, 0, 0, 150));
            const double part = qBound(0.0, (niveaux_[k] + 60) / 60.0, 1.0);
            const int haut = (int)std::lround(h * part);
            const QColor c = niveaux_[k] > -3 ? QColor(0xE5, 0x48, 0x48) : niveaux_[k] > -12 ? QColor(0xE5, 0xB1, 0x2E) : QColor(0x3C, 0xC8, 0x6E);
            p.fillRect(QRect(fond.left(), fond.bottom() + 1 - haut, l, haut), c);
        }
    };
    if (!image_.isNull()) {
        const QSize t = image_.size().scaled(cadre.size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(cadre.center().x() - t.width() / 2, cadre.center().y() - t.height() / 2, t.width(), t.height()), image_);
        vumetres();
        return;
    }
    vumetres();
    p.setPen(Banc::pale());
    p.drawText(cadre.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
               moteur() ? (introuvables_ ? QString::fromUtf8("Aperçu : %1 fichier(s) introuvable(s).").arg(introuvables_)
                                         : QString::fromUtf8("Aperçu"))
                        : QString::fromUtf8("Aperçu : cet atelier a été construit sans GStreamer (GES)."));
}
