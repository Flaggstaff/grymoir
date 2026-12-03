// GrymoiR : l'atelier, l'aperçu (grammaire 3.76, § 22.32). Voir apercu.h.
#ifdef GRYMOIR_GES
// GStreamer d'abord : ses en-têtes emploient « signals », que Qt définit en mot-clé
#include <ges/ges.h>
#include <gst/app/gstappsink.h>
#endif

#include "apercu.h"
#include "gst_environnement.h"
#include "theme.h"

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
    void detruire() {
        if (tuyau) {
            gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_NULL);
            gst_object_unref(tuyau);   // libère aussi la ligne de temps et le puits
        } else if (ligne)
            gst_object_unref(ligne);
        tuyau = nullptr;
        ligne = nullptr;
        puits = nullptr;
    }
#endif
};

Apercu::Apercu(QWidget *parent) : QWidget(parent), m_(new Moteur) {
    setObjectName("apercu");
    setAccessibleName(QString::fromUtf8("Aperçu"));
    setMinimumSize(320, 220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto *barre = new QHBoxLayout;
    barre->setContentsMargins(6, 0, 6, 4);
    bouton_ = new QPushButton(QString::fromUtf8("Lire"));
    bouton_->setObjectName("apercu-lire");
    temps_ = new QLabel;
    temps_->setObjectName("apercu-temps");
    barre->addWidget(bouton_);
    barre->addWidget(temps_);
    barre->addStretch(1);
    auto *pile = new QVBoxLayout(this);
    pile->setContentsMargins(0, 0, 0, 0);
    pile->addStretch(1);
    pile->addLayout(barre);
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

Apercu::~Apercu() {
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

void Apercu::ecrire_temps() {
    const double s = num_ > 0 ? (double)tete_ * den_ / num_ : 0;
    const int min = (int)(s / 60);
    temps_->setText(QString("%1:%2  ·  image %3").arg(min).arg(s - min * 60, 5, 'f', 2, QChar('0')).arg(tete_));
}

void Apercu::donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes) {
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
    m_->tuyau = ges_pipeline_new();
    ges_pipeline_set_timeline(m_->tuyau, tl);
    m_->puits = gst_element_factory_make("appsink", nullptr);
    GstCaps *bgrx = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "BGRx", nullptr);
    g_object_set(m_->puits, "caps", bgrx, "max-buffers", 1, "drop", TRUE, "sync", TRUE, nullptr);
    gst_caps_unref(bgrx);
    ges_pipeline_preview_set_video_sink(m_->tuyau, m_->puits);
    if (!qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS"))   // les essais n'ont pas de carte son
        ges_pipeline_preview_set_audio_sink(m_->tuyau, gst_element_factory_make("fakesink", nullptr));
    ges_pipeline_set_mode(m_->tuyau, GES_PIPELINE_MODE_PREVIEW);
    gst_element_set_state(GST_ELEMENT(m_->tuyau), GST_STATE_PAUSED);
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

void Apercu::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRect cadre = rect().adjusted(0, 0, 0, -(bouton_->sizeHint().height() + 8));
    p.fillRect(cadre, Qt::black);
    if (!image_.isNull()) {
        const QSize t = image_.size().scaled(cadre.size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(cadre.center().x() - t.width() / 2, cadre.center().y() - t.height() / 2, t.width(), t.height()), image_);
        return;
    }
    p.setPen(Theme::courant().couleur("texte-2"));
    p.drawText(cadre.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
               moteur() ? (introuvables_ ? QString::fromUtf8("Aperçu : %1 fichier(s) introuvable(s).").arg(introuvables_)
                                         : QString::fromUtf8("Aperçu"))
                        : QString::fromUtf8("Aperçu : cet atelier a été construit sans GStreamer (GES)."));
}
