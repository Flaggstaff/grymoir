// GrymoiR : le moteur du film (chantier 9 ; docs/film.md). Voir moteur_film.h.
// Les en-têtes de GStreamer d'abord : leurs macros (« signals ») ne supportent pas celles de Qt.
#include <ges/ges.h>
#include <gst/controller/gstdirectcontrolbinding.h>
#include <gst/controller/gstinterpolationcontrolsource.h>
#include <gst/pbutils/pbutils.h>
#include <gst/video/gstvideofilter.h>
#include <gst/video/video.h>

#include "moteur_film.h"

#include "gst_environnement.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QLinearGradient>
#include <QPen>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <functional>

namespace Film {

// ---------- le voile (film 0.14) ----------
// Ce que Le Clap fait à l'image entière après ses filtres CSS (dessinerExtrait) : la mosaïque, les voiles de couleur
// (« source-atop » : chaque point vers la couleur, de sa part), la vignette (un dégradé radial vers le noir). Et le
// sépia de ses filtres (sepia() de CSS, une matrice), ici fait au même endroit. GStreamer n'a rien qui le fasse : un
// petit élément, enregistré par le programme, sans greffon à livrer. Propriétés : sepia (0 à 1), voiles
// (« r,g,b,a;r,g,b,a », de 0 à 255 et de 0 à 1, dans l'ordre), vignette (0 à 1), mosaique (le côté d'un carreau, en
// part de la largeur de l'image ; 0 : aucune).
struct GrymVoile {
    GstVideoFilter parent;
    double sepia = 0, vignette = 0, mosaique = 0;
    int nb_voiles = 0;
    double voiles[2][4] = {};
};
struct GrymVoileClass { GstVideoFilterClass parent; };
G_DEFINE_TYPE(GrymVoile, grym_voile, GST_TYPE_VIDEO_FILTER)

enum { PROP_0, PROP_SEPIA, PROP_VOILES, PROP_VIGNETTE, PROP_MOSAIQUE };

static void grym_voile_set_property(GObject *o, guint id, const GValue *v, GParamSpec *ps) {
    auto *g = reinterpret_cast<GrymVoile *>(o);
    switch (id) {
    case PROP_SEPIA: g->sepia = g_value_get_double(v); break;
    case PROP_VIGNETTE: g->vignette = g_value_get_double(v); break;
    case PROP_MOSAIQUE: g->mosaique = g_value_get_double(v); break;
    case PROP_VOILES: {
        g->nb_voiles = 0;
        const QStringList l = QString::fromUtf8(g_value_get_string(v) ? g_value_get_string(v) : "").split(';', Qt::SkipEmptyParts);
        for (const QString &x : l) {
            const QStringList c = x.split(',');
            if (c.size() != 4 || g->nb_voiles >= 2) continue;
            for (int k = 0; k < 4; k++) g->voiles[g->nb_voiles][k] = c[k].toDouble();
            g->nb_voiles++;
        }
        break;
    }
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
    }
}
static void grym_voile_get_property(GObject *o, guint id, GValue *v, GParamSpec *ps) {
    auto *g = reinterpret_cast<GrymVoile *>(o);
    switch (id) {
    case PROP_SEPIA: g_value_set_double(v, g->sepia); break;
    case PROP_VIGNETTE: g_value_set_double(v, g->vignette); break;
    case PROP_MOSAIQUE: g_value_set_double(v, g->mosaique); break;
    case PROP_VOILES: g_value_set_string(v, ""); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
    }
}

static inline guint8 octet(double x) { return (guint8)qBound(0.0, std::floor(x + 0.5), 255.0); }

// BGRx ou BGRA, en place : l'ordre de Le Clap, sépia (dans ses filtres), puis mosaïque, voiles, vignette
static GstFlowReturn grym_voile_transform(GstVideoFilter *f, GstVideoFrame *trame) {
    auto *g = reinterpret_cast<GrymVoile *>(f);
    const int L = GST_VIDEO_FRAME_WIDTH(trame), H = GST_VIDEO_FRAME_HEIGHT(trame), pas = GST_VIDEO_FRAME_PLANE_STRIDE(trame, 0);
    guint8 *d = static_cast<guint8 *>(GST_VIDEO_FRAME_PLANE_DATA(trame, 0));
    if (g->sepia > 0) {   // sepia(x) de CSS (Filter Effects, § 13.1.1)
        const double x = 1 - qBound(0.0, g->sepia, 1.0);
        const double m[3][3] = { { 0.393 + 0.607 * x, 0.769 - 0.769 * x, 0.189 - 0.189 * x },
                                 { 0.349 - 0.349 * x, 0.686 + 0.314 * x, 0.168 - 0.168 * x },
                                 { 0.272 - 0.272 * x, 0.534 - 0.534 * x, 0.131 + 0.869 * x } };
        for (int y = 0; y < H; y++)
            for (guint8 *p = d + y * pas, *fin = p + 4 * L; p < fin; p += 4) {
                const double r = p[2], v = p[1], b = p[0];
                p[2] = octet(m[0][0] * r + m[0][1] * v + m[0][2] * b);
                p[1] = octet(m[1][0] * r + m[1][1] * v + m[1][2] * b);
                p[0] = octet(m[2][0] * r + m[2][1] * v + m[2][2] * b);
            }
    }
    if (g->mosaique > 0) {   // des carreaux de la couleur moyenne, depuis le coin en haut à gauche
        const int c = qMax(2, (int)std::lround(g->mosaique * L));
        for (int y0 = 0; y0 < H; y0 += c)
            for (int x0 = 0; x0 < L; x0 += c) {
                const int y1 = qMin(H, y0 + c), x1 = qMin(L, x0 + c);
                double s[3] = {0, 0, 0};
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                        for (int k = 0; k < 3; k++) s[k] += d[y * pas + 4 * x + k];
                const double n = (double)(y1 - y0) * (x1 - x0);
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                        for (int k = 0; k < 3; k++) d[y * pas + 4 * x + k] = octet(s[k] / n);
            }
    }
    for (int i = 0; i < g->nb_voiles; i++) {   // fillRect en « source-atop » : chaque point vers la couleur, de a
        const double a = qBound(0.0, g->voiles[i][3], 1.0), cr = g->voiles[i][0], cv = g->voiles[i][1], cb = g->voiles[i][2];
        for (int y = 0; y < H; y++)
            for (guint8 *p = d + y * pas, *fin = p + 4 * L; p < fin; p += 4) {
                p[2] = octet(p[2] * (1 - a) + cr * a);
                p[1] = octet(p[1] * (1 - a) + cv * a);
                p[0] = octet(p[0] * (1 - a) + cb * a);
            }
    }
    if (g->vignette > 0) {   // createRadialGradient(centre, r × (0,75 − vg × 0,4), centre, r) : transparent, puis noir à 0,35 + vg × 0,6
        const double r = std::hypot(L, H) / 2, r0 = r * (0.75 - g->vignette * 0.4), fond = 0.35 + g->vignette * 0.6;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < L; x++) {
                const double t = qBound(0.0, (std::hypot(x + 0.5 - L / 2.0, y + 0.5 - H / 2.0) - r0) / (r - r0), 1.0);
                if (t <= 0) continue;
                guint8 *p = d + y * pas + 4 * x;
                for (int k = 0; k < 3; k++) p[k] = octet(p[k] * (1 - t * fond));
            }
    }
    return GST_FLOW_OK;
}

static void grym_voile_class_init(GrymVoileClass *k) {
    auto *o = G_OBJECT_CLASS(k);
    o->set_property = grym_voile_set_property;
    o->get_property = grym_voile_get_property;
    const auto lecture_ecriture = static_cast<GParamFlags>(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    g_object_class_install_property(o, PROP_SEPIA, g_param_spec_double("sepia", "sepia", "sepia()", 0, 1, 0, lecture_ecriture));
    g_object_class_install_property(o, PROP_VOILES, g_param_spec_string("voiles", "voiles", "r,g,b,a;…", "", lecture_ecriture));
    g_object_class_install_property(o, PROP_VIGNETTE, g_param_spec_double("vignette", "vignette", "vignette", 0, 1, 0, lecture_ecriture));
    g_object_class_install_property(o, PROP_MOSAIQUE, g_param_spec_double("mosaique", "mosaique", "mosaïque", 0, 1, 0, lecture_ecriture));
    auto *e = GST_ELEMENT_CLASS(k);
    gst_element_class_set_static_metadata(e, "Voile de GrymoiR", "Filter/Effect/Video", "Le voile, la vignette et la mosaïque de Le Clap", "GrymoiR");
    GstCaps *caps = gst_caps_from_string("video/x-raw, format=(string){ BGRx, BGRA }");
    gst_element_class_add_pad_template(e, gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS, caps));
    gst_element_class_add_pad_template(e, gst_pad_template_new("src", GST_PAD_SRC, GST_PAD_ALWAYS, caps));
    gst_caps_unref(caps);
    GST_VIDEO_FILTER_CLASS(k)->transform_frame_ip = grym_voile_transform;
}
static void grym_voile_init(GrymVoile *g) {
    g->sepia = g->vignette = g->mosaique = 0;
    g->nb_voiles = 0;
}

void initialiser() {
    static bool fait = false;
    if (fait) return;
    fait = true;
    gst_environnement_embarque();
    gst_init(nullptr, nullptr);
    ges_init();
    gst_element_register(nullptr, "grymvoile", GST_RANK_NONE, grym_voile_get_type());   // film 0.14
}

static bool present(const char *fabrique) {
    GstElementFactory *f = gst_element_factory_find(fabrique);
    if (!f) return false;
    gst_object_unref(f);
    return true;
}

// ---------- la cadence, le temps ----------

static void lire_cadence(const QString &ecrit, int *num, int *den) {
    const QStringList f = ecrit.trimmed().split('/');
    const int a = f.value(0).toInt(), b = f.size() > 1 ? f.value(1).toInt() : 1;
    *num = 30;
    *den = 1;
    if (a > 0 && b > 0 && a / b <= 240) { *num = a; *den = b; }
}

// Une image d'une vidéo ouverte dans `lecteur` (un playbin en pause dont la sortie d'images est `puits`, un appsink en
// BGRx), à `instant` nanosecondes : nulle si elle ne se lit pas. La recherche est exacte, comme celle de Le Clap.
static QImage image_a(GstElement *lecteur, GstElement *puits, gint64 instant) {
    QImage vue;
    if (!gst_element_seek_simple(lecteur, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), instant)
        || gst_element_get_state(lecteur, nullptr, nullptr, 60 * GST_SECOND) != GST_STATE_CHANGE_SUCCESS)
        return vue;
    GstSample *e = nullptr;
    g_signal_emit_by_name(puits, "try-pull-preroll", (guint64)(20 * GST_SECOND), &e);
    if (!e) return vue;
    GstCaps *c = gst_sample_get_caps(e);
    GstStructure *st = c ? gst_caps_get_structure(c, 0) : nullptr;
    int l = 0, h = 0;
    GstMapInfo carte;
    GstBuffer *b = gst_sample_get_buffer(e);
    if (st && gst_structure_get_int(st, "width", &l) && gst_structure_get_int(st, "height", &h) && l > 0 && h > 0 && b
        && gst_buffer_map(b, &carte, GST_MAP_READ)) {
        const int rang = l * 4;
        if ((gsize)rang * (gsize)h <= carte.size) vue = QImage(carte.data, l, h, rang, QImage::Format_RGB32).copy();
        gst_buffer_unmap(b, &carte);
    }
    gst_sample_unref(e);
    return vue;
}

// Les vignettes d'une vidéo (vignettes() de Le Clap) : N = round(durée / 1,5 s), borné de 2 à 16 ; la vignette i est
// l'image à i × pas + pas / 2 (au plus 0,05 s avant la fin), réduite à la hauteur h. Vide si une seule ne se lit pas.
static QImage vignettes_video(const QString &fichier, qint64 ms, int n, int l, int h) {
    GstElement *lecteur = gst_element_factory_make("playbin", nullptr);
    GstElement *puits = gst_element_factory_make("appsink", nullptr);
    GstElement *muet = gst_element_factory_make("fakesink", nullptr);
    if (!lecteur || !puits || !muet) {
        if (lecteur) gst_object_unref(lecteur);
        if (puits) gst_object_unref(puits);
        if (muet) gst_object_unref(muet);
        return QImage();
    }
    GstCaps *bgrx = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "BGRx", nullptr);
    g_object_set(puits, "caps", bgrx, "max-buffers", 1, "drop", TRUE, nullptr);
    gst_caps_unref(bgrx);
    const QByteArray uri = QUrl::fromLocalFile(QFileInfo(fichier).absoluteFilePath()).toEncoded();
    g_object_set(lecteur, "uri", uri.constData(), "video-sink", puits, "audio-sink", muet, nullptr);
    QImage bande(l * n, h, QImage::Format_RGB32);
    bande.fill(Qt::black);
    bool tout = gst_element_set_state(lecteur, GST_STATE_PAUSED) != GST_STATE_CHANGE_FAILURE
                && gst_element_get_state(lecteur, nullptr, nullptr, 60 * GST_SECOND) == GST_STATE_CHANGE_SUCCESS;
    // assemblées ligne à ligne, sans QPainter : grym-film tourne aussi sans plate-forme graphique (une application
    // empaquetée n'a pas forcément le greffon « offscreen »)
    const double pas = (double)ms / n;
    for (int i = 0; i < n && tout; i++) {
        const double t = std::min((double)ms - 50.0, i * pas + pas / 2);   // en millisecondes
        const QImage vue = image_a(lecteur, puits, (gint64)std::llround(std::max(0.0, t) * GST_MSECOND));
        if (vue.isNull()) { tout = false; break; }
        const QImage petite = vue.scaled(l, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < h; y++)
            std::memcpy(bande.scanLine(y) + (size_t)i * l * 4, petite.constScanLine(y), (size_t)l * 4);
    }
    gst_element_set_state(lecteur, GST_STATE_NULL);
    gst_object_unref(lecteur);
    return tout ? bande : QImage();
}

// Les crêtes d'un son (cretes() de Le Clap) : pour chaque centième de seconde, la plus grande valeur absolue des
// échantillons, tous canaux confondus, de 0 à 1, rendue en octet (× 255). Le son est lu en entier, sans les images, aussi
// vite que la machine décode. `n` crêtes ; un échantillon au-delà est oublié. Vide si le son ne se lit pas.
static QByteArray cretes_du_son(const QString &fichier, int n) {
    GstElement *lecteur = gst_element_factory_make("playbin", nullptr);
    GstElement *puits = gst_element_factory_make("appsink", nullptr);
    // une sortie d'images muette, même sans images voulues : laissé à lui-même, le playbin d'une vidéo choisit sa sortie,
    // et sous Linux la sortie DirectFB tombe (libfusion ; vu le 6 décembre 2026, comme dans video_son.h)
    GstElement *aveugle = gst_element_factory_make("fakesink", nullptr);
    if (!lecteur || !puits || !aveugle) {
        if (lecteur) gst_object_unref(lecteur);
        if (puits) gst_object_unref(puits);
        if (aveugle) gst_object_unref(aveugle);
        return QByteArray();
    }
    GstCaps *f32 = gst_caps_new_simple("audio/x-raw", "format", G_TYPE_STRING, "F32LE", "layout", G_TYPE_STRING, "interleaved", nullptr);
    g_object_set(puits, "caps", f32, "sync", FALSE, nullptr);
    gst_caps_unref(f32);
    const QByteArray uri = QUrl::fromLocalFile(QFileInfo(fichier).absoluteFilePath()).toEncoded();
    g_object_set(lecteur, "uri", uri.constData(), "audio-sink", puits, "video-sink", aveugle, "flags", 0x2, nullptr);   // 0x2 : le son seul (GST_PLAY_FLAG_AUDIO)
    QVector<float> c(n, 0.0f);
    bool lu = false;
    if (gst_element_set_state(lecteur, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE) {
        for (;;) {
            GstSample *e = nullptr;
            g_signal_emit_by_name(puits, "try-pull-sample", (guint64)(60 * GST_SECOND), &e);
            if (!e) break;   // la fin, ou plus rien depuis une minute
            GstCaps *caps = gst_sample_get_caps(e);
            GstStructure *st = caps ? gst_caps_get_structure(caps, 0) : nullptr;
            int taux = 0, canaux = 0;
            GstBuffer *b = gst_sample_get_buffer(e);
            GstMapInfo carte;
            if (st && gst_structure_get_int(st, "rate", &taux) && gst_structure_get_int(st, "channels", &canaux) && taux > 0
                && canaux > 0 && b && GST_BUFFER_PTS_IS_VALID(b) && gst_buffer_map(b, &carte, GST_MAP_READ)) {
                lu = true;
                const float *x = reinterpret_cast<const float *>(carte.data);
                const gsize trames = carte.size / sizeof(float) / (gsize)canaux;
                const double t0 = (double)GST_BUFFER_PTS(b) / GST_SECOND;
                for (gsize j = 0; j < trames; j++) {
                    const long i = (long)std::floor((t0 + (double)j / taux) * 100.0);
                    if (i < 0 || i >= n) continue;
                    for (int k = 0; k < canaux; k++) {
                        const float v = std::fabs(x[j * canaux + k]);
                        if (v > c[i]) c[i] = v;
                    }
                }
                gst_buffer_unmap(b, &carte);
            }
            gst_sample_unref(e);
        }
    }
    gst_element_set_state(lecteur, GST_STATE_NULL);
    gst_object_unref(lecteur);
    if (!lu) return QByteArray();
    QByteArray o(n, '\0');
    for (int i = 0; i < n; i++) o[i] = (char)(unsigned char)std::lround(std::min(1.0f, c[i]) * 255.0f);
    return o;
}

QByteArray dessin_en_json(const Dessin &d) {
    QJsonObject o;
    o["genre"] = d.genre;
    o["vignettes"] = d.vignettes;
    o["pas"] = (double)d.pas;
    o["largeur"] = d.largeur;
    o["hauteur"] = d.hauteur;
    o["son"] = d.son;
    o["cretes"] = d.cretes;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool dessiner(const QString &fichier, const QString &dossier, Dessin *d, QString *erreur) {
    Mesures m;
    if (!mesurer(fichier, &m, erreur)) return false;
    const QString nom = QFileInfo(fichier).fileName();
    if (!QDir().mkpath(dossier)) { *erreur = QString::fromUtf8("Le dossier « %1 » ne se crée pas.").arg(dossier); return false; }
    QDir ici(dossier);
    for (const char *vieux : { "vignettes.png", "cretes.bin", "dessin.json" }) ici.remove(QString::fromUtf8(vieux));
    *d = Dessin();
    d->genre = m.genre;
    d->hauteur = 64;
    if (m.genre == QString::fromUtf8("vidéo") || m.genre == QString::fromUtf8("image")) {
        if (m.largeur <= 0 || m.hauteur <= 0) { *erreur = QString::fromUtf8("« %1 » n'a pas de taille d'image.").arg(nom); return false; }
        d->largeur = std::max(24, (int)std::lround(64.0 * m.largeur / m.hauteur));
        QImage bande;
        if (m.genre == QString::fromUtf8("image")) {
            const QImage i(fichier);
            if (!i.isNull()) bande = i.scaled(d->largeur, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
            d->vignettes = 1;
        } else {
            d->vignettes = std::clamp((int)std::lround(m.millisecondes / 1500.0), 2, 16);
            d->pas = m.millisecondes / d->vignettes;
            bande = vignettes_video(fichier, m.millisecondes, d->vignettes, d->largeur, 64);
        }
        if (bande.isNull()) { *erreur = QString::fromUtf8("Les images de « %1 » ne se lisent pas.").arg(nom); return false; }
        if (!bande.save(ici.filePath("vignettes.png"), "PNG")) { *erreur = QString::fromUtf8("« %1 » ne s'écrit pas.").arg(ici.filePath("vignettes.png")); return false; }
    }
    if (m.genre == QString::fromUtf8("son") || (m.genre == QString::fromUtf8("vidéo") && m.pistes_son > 0)) {
        const int n = std::max(1, (int)std::ceil(m.millisecondes / 10.0));
        const QByteArray c = cretes_du_son(fichier, n);
        if (c.isEmpty() && m.genre == QString::fromUtf8("son")) { *erreur = QString::fromUtf8("Le son de « %1 » ne se lit pas.").arg(nom); return false; }
        if (!c.isEmpty()) {
            QFile f(ici.filePath("cretes.bin"));
            if (!f.open(QIODevice::WriteOnly) || f.write(c) != c.size()) { *erreur = QString::fromUtf8("« %1 » ne s'écrit pas.").arg(f.fileName()); return false; }
            d->son = true;
            d->cretes = n;
        }
    }
    QFile j(ici.filePath("dessin.json"));
    if (!j.open(QIODevice::WriteOnly) || j.write(dessin_en_json(*d)) < 0) { *erreur = QString::fromUtf8("« %1 » ne s'écrit pas.").arg(j.fileName()); return false; }
    return true;
}

bool extraire_son(const QString &fichier, qint64 entree, qint64 sortie, const QString &cadence, QString *chemin, QString *erreur) {
    initialiser();
    const QFileInfo i(fichier);
    if (!i.isFile()) { *erreur = QString::fromUtf8("« %1 » n'est pas sur le disque.").arg(fichier); return false; }
    const QStringList f = cadence.trimmed().split('/');
    const double num = f.value(0).toDouble(), den = f.size() > 1 ? f.value(1).toDouble() : 1.0;
    if (num <= 0 || den <= 0 || entree < 0 || sortie <= entree) {
        *erreur = QString::fromUtf8("Un passage va d'une image à une image plus loin : « grym-film son film.mp4 0 300 30 ».");
        return false;
    }
    static int compte = 0;
    const QString sortie_wav = QDir::temp().filePath(QString("grym-son-%1-%2-%3.wav").arg(QCoreApplication::applicationPid()).arg(QDateTime::currentMSecsSinceEpoch()).arg(++compte));
    const QByteArray uri = QUrl::fromLocalFile(i.absoluteFilePath()).toEncoded();
    GError *e = nullptr;
    // uridecodebin ne montre que le son ; 16 kHz, mono, 16 bits : ce que lit le transcripteur
    GstElement *tuyau = gst_parse_launch(("uridecodebin name=s caps=audio/x-raw uri=\"" + uri + "\" ! audioconvert ! audioresample "
                                          "! audio/x-raw,format=S16LE,channels=1,rate=16000 ! wavenc ! filesink name=f").constData(), &e);
    if (!tuyau) {
        *erreur = QString::fromUtf8("GStreamer ne peut pas lire de son sur cet ordinateur : %1").arg(e ? QString::fromUtf8(e->message) : QString());
        g_clear_error(&e);
        return false;
    }
    g_clear_error(&e);
    GstElement *puits = gst_bin_get_by_name(GST_BIN(tuyau), "f");
    g_object_set(puits, "location", sortie_wav.toUtf8().constData(), nullptr);
    gst_object_unref(puits);
    const gint64 t0 = (gint64)std::llround((double)entree * den / num * GST_SECOND), t1 = (gint64)std::llround((double)sortie * den / num * GST_SECOND);
    bool ok = false;
    gst_element_set_state(tuyau, GST_STATE_PAUSED);
    if (gst_element_get_state(tuyau, nullptr, nullptr, 60 * GST_SECOND) == GST_STATE_CHANGE_SUCCESS
        && gst_element_seek(tuyau, 1.0, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE),
                            GST_SEEK_TYPE_SET, t0, GST_SEEK_TYPE_SET, t1)) {
        gst_element_set_state(tuyau, GST_STATE_PLAYING);
        GstBus *bus = gst_element_get_bus(tuyau);
        // une heure de son se décode en bien moins de dix minutes ; au-delà, quelque chose est coincé
        GstMessage *m = gst_bus_timed_pop_filtered(bus, 600 * GST_SECOND, GstMessageType(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
        ok = m && GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS;
        if (m) gst_message_unref(m);
        gst_object_unref(bus);
    }
    gst_element_set_state(tuyau, GST_STATE_NULL);
    gst_object_unref(tuyau);
    if (!ok || QFileInfo(sortie_wav).size() <= 44) {
        QFile::remove(sortie_wav);
        *erreur = QString::fromUtf8("Le son de « %1 » ne se lit pas.").arg(i.fileName());
        return false;
    }
    *chemin = sortie_wav;
    return true;
}

bool figer(const QString &fichier, qint64 image, const QString &cadence, QString *sortie, QString *erreur) {
    Mesures m;
    if (!mesurer(fichier, &m, erreur)) return false;
    const QFileInfo i(fichier);
    if (m.genre != QString::fromUtf8("vidéo")) {
        *erreur = QString::fromUtf8("« %1 » n'est pas une vidéo : un arrêt sur image se prend dans une vidéo.").arg(i.fileName());
        return false;
    }
    const QStringList f = cadence.trimmed().split('/');
    const double num = f.value(0).toDouble(), den = f.size() > 1 ? f.value(1).toDouble() : 1.0;
    if (image < 0 || num <= 0 || den <= 0 || image >= en_images(m.millisecondes, cadence)) {
        *erreur = QString::fromUtf8("« %1 » n'a pas d'image %2 : elle en compte %3.").arg(i.fileName()).arg(image).arg(en_images(m.millisecondes, cadence));
        return false;
    }
    const QString illisible = QString::fromUtf8("L'image %1 de « %2 » ne se lit pas.").arg(image).arg(i.fileName());
    GstElement *lecteur = gst_element_factory_make("playbin", nullptr);
    GstElement *puits = gst_element_factory_make("appsink", nullptr);
    GstElement *muet = gst_element_factory_make("fakesink", nullptr);
    if (!lecteur || !puits || !muet) {
        if (lecteur) gst_object_unref(lecteur);
        if (puits) gst_object_unref(puits);
        if (muet) gst_object_unref(muet);
        *erreur = QString::fromUtf8("GStreamer ne peut pas lire de vidéo sur cet ordinateur.");
        return false;
    }
    GstCaps *bgrx = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "BGRx", nullptr);
    g_object_set(puits, "caps", bgrx, "max-buffers", 1, "drop", TRUE, nullptr);
    gst_caps_unref(bgrx);
    const QByteArray uri = QUrl::fromLocalFile(i.absoluteFilePath()).toEncoded();
    g_object_set(lecteur, "uri", uri.constData(), "video-sink", puits, "audio-sink", muet, nullptr);
    bool ok = false;
    QImage vue;
    gst_element_set_state(lecteur, GST_STATE_PAUSED);
    if (gst_element_get_state(lecteur, nullptr, nullptr, 60 * GST_SECOND) == GST_STATE_CHANGE_SUCCESS) {
        const gint64 instant = (gint64)std::llround((double)image * den / num * GST_SECOND);
        if (gst_element_seek_simple(lecteur, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), instant)
            && gst_element_get_state(lecteur, nullptr, nullptr, 60 * GST_SECOND) == GST_STATE_CHANGE_SUCCESS) {
            GstSample *e = nullptr;
            g_signal_emit_by_name(puits, "try-pull-preroll", (guint64)(20 * GST_SECOND), &e);
            if (e) {
                GstCaps *c = gst_sample_get_caps(e);
                GstStructure *st = c ? gst_caps_get_structure(c, 0) : nullptr;
                int l = 0, h = 0;
                GstMapInfo carte;
                GstBuffer *b = gst_sample_get_buffer(e);
                if (st && gst_structure_get_int(st, "width", &l) && gst_structure_get_int(st, "height", &h) && l > 0 && h > 0 && b
                    && gst_buffer_map(b, &carte, GST_MAP_READ)) {
                    const int rang = (l * 4 + 3) / 4 * 4;
                    if ((gsize)rang * (gsize)h <= carte.size)
                        vue = QImage(carte.data, l, h, rang, QImage::Format_RGB32).copy();
                    gst_buffer_unmap(b, &carte);
                }
                gst_sample_unref(e);
            }
        }
    }
    gst_element_set_state(lecteur, GST_STATE_NULL);
    gst_object_unref(lecteur);
    if (vue.isNull()) { *erreur = illisible; return false; }
    const QString ou = i.absoluteDir().filePath(QString("arret-%1-%2.png").arg(i.completeBaseName()).arg(image));
    ok = vue.save(ou, "PNG");
    if (!ok) { *erreur = QString::fromUtf8("L'arrêt sur image ne s'écrit pas dans « %1 ».").arg(QDir::toNativeSeparators(i.absolutePath())); return false; }
    *sortie = ou;
    return true;
}

bool image_du_montage(const QByteArray &clap, const QString &dossier, qint64 image, int lignes, QImage *vue, QString *erreur) {
    initialiser();
    Rendu film;
    if (!film.lire(clap, dossier, erreur)) return false;
    if (image < 0 || image >= film.bilan().images) {
        *erreur = QString::fromUtf8("Le montage n'a pas d'image %1 : il en compte %2.").arg(image).arg(film.bilan().images);
        return false;
    }
    GESTimeline *ligne = static_cast<GESTimeline *>(film.monter(lignes));
    if (!ligne) { *erreur = QString::fromUtf8("Le montage ne se monte pas."); return false; }
    GESPipeline *tuyau = ges_pipeline_new();
    ges_pipeline_set_timeline(tuyau, ligne);   // le tuyau garde la ligne : il la libère avec lui
    GstElement *puits = gst_element_factory_make("appsink", nullptr);
    GstCaps *bgrx = gst_caps_new_simple("video/x-raw", "format", G_TYPE_STRING, "BGRx", nullptr);
    g_object_set(puits, "caps", bgrx, "max-buffers", 1, "drop", TRUE, nullptr);
    gst_caps_unref(bgrx);
    ges_pipeline_preview_set_video_sink(tuyau, puits);
    ges_pipeline_preview_set_audio_sink(tuyau, gst_element_factory_make("fakesink", nullptr));
    ges_pipeline_set_mode(tuyau, GES_PIPELINE_MODE_PREVIEW);
    QImage recu;
    const double ips = (double)film.cadence_num() / film.cadence_den();
    const gint64 instant = (gint64)std::llround((double)image / ips * GST_SECOND);
    gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_PAUSED);
    if (gst_element_get_state(GST_ELEMENT(tuyau), nullptr, nullptr, 60 * GST_SECOND) == GST_STATE_CHANGE_SUCCESS
        && gst_element_seek_simple(GST_ELEMENT(tuyau), GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), instant)) {
        // l'image demandée : celle dont l'instant est le bon, à une demi-image près (un saut se sert parfois en deux temps)
        for (int tour = 0; tour < 200 && recu.isNull(); tour++) {
            GstSample *e = nullptr;
            g_signal_emit_by_name(puits, "try-pull-preroll", (guint64)(100 * GST_MSECOND), &e);
            if (!e) continue;
            GstBuffer *b = gst_sample_get_buffer(e);
            const gint64 pts = b ? (gint64)GST_BUFFER_PTS(b) : -1;
            if (b && llabs(pts - instant) <= (gint64)(GST_SECOND / ips / 2) + 1) {
                GstCaps *c = gst_sample_get_caps(e);
                GstStructure *st = c ? gst_caps_get_structure(c, 0) : nullptr;
                int l = 0, h = 0;
                GstMapInfo carte;
                if (st && gst_structure_get_int(st, "width", &l) && gst_structure_get_int(st, "height", &h) && l > 0 && h > 0
                    && gst_buffer_map(b, &carte, GST_MAP_READ)) {
                    if ((gsize)l * 4 * (gsize)h <= carte.size) recu = QImage(carte.data, l, h, l * 4, QImage::Format_RGB32).copy();
                    gst_buffer_unmap(b, &carte);
                }
            } else
                g_usleep(5000);
            gst_sample_unref(e);
        }
    }
    // le saut fini avant de tout arrêter : un tuyau de GES arrêté au milieu d'un changement d'état restait parfois coincé
    gst_element_get_state(GST_ELEMENT(tuyau), nullptr, nullptr, 10 * GST_SECOND);
    gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_NULL);
    gst_object_unref(tuyau);
    if (recu.isNull()) { *erreur = QString::fromUtf8("L'image %1 du montage ne se rend pas.").arg(image); return false; }
    *vue = recu;
    return true;
}

// ---------- la sonie (film 0.16) ----------

double CompteurSonie::Biquad::passer(double x) {
    const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
}

void CompteurSonie::ajouter(const float *e, qint64 paires) {
    for (qint64 i = 0; i < paires; i++) {
        for (int v = 0; v < 2; v++) {
            const double x = e[2 * i + v];
            crete = qMax(crete, std::fabs(x));
            const double k = k2[v].passer(k1[v].passer(x));
            somme += k * k;
        }
        if (++dans_quart == 4800) {   // 100 ms à 48 kHz
            quarts << somme;
            somme = 0;
            dans_quart = 0;
        }
    }
}

// La sonie d'un bloc de 400 ms : −0,691 + 10 log10 de la somme, sur les deux voies, des moyennes des carrés pondérés.
Sonie CompteurSonie::resultat() const {
    Sonie s;
    s.crete = crete > 0 ? 20 * std::log10(crete) : -120;
    QVector<double> blocs;   // la somme des moyennes des deux voies, par bloc
    for (int j = 0; j + 3 < quarts.size(); j++) blocs << (quarts[j] + quarts[j + 1] + quarts[j + 2] + quarts[j + 3]) / 19200.0;
    auto sonie = [](double z) { return z > 0 ? -0.691 + 10 * std::log10(z) : -1000.0; };
    double total = 0;
    int n = 0;
    for (double z : blocs) if (sonie(z) > -70) { total += z; n++; }
    if (!n) return s;
    const double relative = sonie(total / n) - 10;
    total = 0;
    n = 0;
    for (double z : blocs) if (sonie(z) > -70 && sonie(z) > relative) { total += z; n++; }
    if (!n) return s;
    s.lufs = sonie(total / n);
    s.silence = false;
    return s;
}

bool mesurer_sonie(const QString &fichier, Sonie *s, QString *erreur) {
    initialiser();
    const QFileInfo i(fichier);
    if (!i.isFile()) { *erreur = QString::fromUtf8("« %1 » n'existe pas.").arg(fichier); return false; }
    GstElement *lecteur = gst_element_factory_make("playbin", nullptr);
    GstElement *bac = gst_parse_bin_from_description(
        "audioconvert ! audioresample ! audio/x-raw,format=F32LE,rate=48000,channels=2,layout=interleaved ! appsink name=puits sync=false",
        TRUE, nullptr);
    GstElement *muet = gst_element_factory_make("fakesink", nullptr);
    if (!lecteur || !bac || !muet) {
        if (lecteur) gst_object_unref(lecteur);
        if (bac) gst_object_unref(bac);
        if (muet) gst_object_unref(muet);
        *erreur = QString::fromUtf8("GStreamer ne peut pas lire de son sur cet ordinateur.");
        return false;
    }
    GstElement *puits = gst_bin_get_by_name(GST_BIN(bac), "puits");
    const QByteArray uri = QUrl::fromLocalFile(i.absoluteFilePath()).toEncoded();
    g_object_set(lecteur, "uri", uri.constData(), "audio-sink", bac, "video-sink", muet, nullptr);
    gst_element_set_state(lecteur, GST_STATE_PLAYING);
    CompteurSonie compte;
    bool lu = false, erreur_vue = false;
    GstBus *bus = gst_element_get_bus(lecteur);
    for (;;) {
        GstSample *e = nullptr;
        g_signal_emit_by_name(puits, "try-pull-sample", (guint64)(2 * GST_SECOND), &e);
        if (e) {
            GstBuffer *b = gst_sample_get_buffer(e);
            GstMapInfo carte;
            if (b && gst_buffer_map(b, &carte, GST_MAP_READ)) {
                compte.ajouter(reinterpret_cast<const float *>(carte.data), (qint64)(carte.size / (2 * sizeof(float))));
                lu = true;
                gst_buffer_unmap(b, &carte);
            }
            gst_sample_unref(e);
            continue;
        }
        gboolean fini = FALSE;
        g_object_get(puits, "eos", &fini, nullptr);
        if (fini) break;
        if (GstMessage *m = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR)) { erreur_vue = true; gst_message_unref(m); break; }
        GstState etat = GST_STATE_NULL;
        gst_element_get_state(lecteur, &etat, nullptr, 0);
        if (etat != GST_STATE_PLAYING && !lu) { erreur_vue = true; break; }   // rien ne vient, et rien ne joue
    }
    gst_object_unref(bus);
    gst_element_set_state(lecteur, GST_STATE_NULL);
    gst_object_unref(puits);
    gst_object_unref(lecteur);
    if (!lu || erreur_vue) {
        *erreur = QString::fromUtf8("« %1 » n'a pas de son qui se lise.").arg(i.fileName());
        return false;
    }
    *s = compte.resultat();
    return true;
}

bool sonie_du_montage(const QByteArray &clap, const QString &dossier, Sonie *s, QString *erreur) {
    QTemporaryDir provisoire;
    if (!provisoire.isValid()) { *erreur = QString::fromUtf8("Le dossier provisoire de la mesure ne se crée pas."); return false; }
    Rendu son;
    Reglages r;
    r.format = QStringLiteral("WAV");
    if (!son.lire(clap, dossier, erreur) || !son.preparer(provisoire.filePath("sonie.wav"), r, erreur) || !son.demarrer(erreur)) return false;
    for (;;) {
        const Rendu::Etat e = son.avancer(200);
        if (e == Rendu::ERREUR) { *erreur = son.erreur(); return false; }
        if (e == Rendu::FINI) break;
    }
    return mesurer_sonie(son.bilan().fichier, s, erreur);
}

double gain_vise(const Sonie &s, double cible) {
    if (s.silence) return 0;
    return qMin(cible - s.lufs, -1.0 - s.crete);
}

qint64 en_images(qint64 millisecondes, const QString &cadence) {
    int num, den;
    lire_cadence(cadence, &num, &den);
    return (qint64)std::floor((double)millisecondes * num / (1000.0 * den) + 0.5);
}

// ---------- mesurer un média ----------

static QString fraction_reduite(int n, int d) {
    if (n <= 0 || d <= 0) return QString();
    int a = n, b = d;
    while (b) { const int r = a % b; a = b; b = r; }
    n /= a;
    d /= a;
    return d == 1 ? QString::number(n) : QString("%1/%2").arg(n).arg(d);
}

bool mesurer(const QString &fichier, Mesures *m, QString *erreur) {
    initialiser();
    const QFileInfo i(fichier);
    const QString nom = i.fileName();
    if (!i.isFile()) { *erreur = QString::fromUtf8("« %1 » est introuvable.").arg(nom); return false; }
    const QString ni = QString::fromUtf8("« %1 » n'est ni une vidéo, ni une image, ni un son que GStreamer sache lire.").arg(nom);
    GError *e = nullptr;
    GstDiscoverer *d = gst_discoverer_new(20 * GST_SECOND, &e);
    if (!d) { g_clear_error(&e); *erreur = QString::fromUtf8("GStreamer ne peut pas mesurer de média sur cet ordinateur."); return false; }
    const QByteArray uri = QUrl::fromLocalFile(i.absoluteFilePath()).toEncoded();
    GstDiscovererInfo *info = gst_discoverer_discover_uri(d, uri.constData(), &e);
    g_clear_error(&e);
    bool ok = false;
    if (info && (gst_discoverer_info_get_result(info) == GST_DISCOVERER_OK
                 || gst_discoverer_info_get_result(info) == GST_DISCOVERER_MISSING_PLUGINS)) {
        GList *images = gst_discoverer_info_get_video_streams(info), *sons = gst_discoverer_info_get_audio_streams(info);
        *m = Mesures();
        m->taille = i.size();
        m->pistes_son = (int)g_list_length(sons);
        m->millisecondes = (qint64)(gst_discoverer_info_get_duration(info) / GST_MSECOND);
        auto codec = [](GstDiscovererStreamInfo *s) {
            GstCaps *c = gst_discoverer_stream_info_get_caps(s);
            QString t;
            if (c) {
                gchar *x = gst_pb_utils_get_codec_description(c);
                if (x) { t = QString::fromUtf8(x); g_free(x); }
                gst_caps_unref(c);
            }
            return t;
        };
        if (images) {
            GstDiscovererVideoInfo *v = GST_DISCOVERER_VIDEO_INFO(images->data);
            m->largeur = (int)gst_discoverer_video_info_get_width(v);
            m->hauteur = (int)gst_discoverer_video_info_get_height(v);
            m->codec_image = codec(GST_DISCOVERER_STREAM_INFO(v));
            if (gst_discoverer_video_info_is_image(v)) {
                m->genre = QString::fromUtf8("image");
                m->millisecondes = 0;
            } else {
                m->genre = QString::fromUtf8("vidéo");
                m->cadence = fraction_reduite((int)gst_discoverer_video_info_get_framerate_num(v),
                                              (int)gst_discoverer_video_info_get_framerate_denom(v));
            }
            ok = true;
        } else if (sons) {
            m->genre = QString::fromUtf8("son");
            ok = true;
        }
        if (sons) m->codec_son = codec(GST_DISCOVERER_STREAM_INFO(sons->data));
        gst_discoverer_stream_info_list_free(images);
        gst_discoverer_stream_info_list_free(sons);
    }
    if (info) gst_discoverer_info_unref(info);
    g_object_unref(d);
    if (!ok) *erreur = ni;
    return ok;
}

// ---------- les sorties ----------

struct Format {
    const char *nom, *extension;
    const char *conteneur;          // nullptr : pas de conteneur (MP3, FLAC)
    const char *image;              // nullptr : le son seul
    const char *son;
    const char *encodeurs[10];      // des images, la carte graphique d'abord ; le premier présent sert
    const char *logiciels[4];       // ceux qui n'emploient pas la carte graphique
    const char *encodeurs_son[6];   // l'un d'eux doit être là ; vide : rien à encoder
    double poids;                   // le débit, par rapport au H.264
};

static const Format FORMATS[] = {
    { "MP4 H.264", "mp4", "video/quicktime,variant=iso", "video/x-h264", "audio/mpeg,mpegversion=4",
      { "nvh264enc", "nvautogpuh264enc", "amfh264enc", "qsvh264enc", "vah264enc", "x264enc", "mfh264enc", "openh264enc", nullptr },
      { "x264enc", "openh264enc", nullptr }, { "avenc_aac", "fdkaacenc", "voaacenc", "faac", "mfaacenc", nullptr }, 1.0 },
    { "MP4 H.265", "mp4", "video/quicktime,variant=iso", "video/x-h265", "audio/mpeg,mpegversion=4",
      { "nvh265enc", "nvautogpuh265enc", "amfh265enc", "qsvh265enc", "vah265enc", "x265enc", "mfh265enc", nullptr },
      { "x265enc", nullptr }, { "avenc_aac", "fdkaacenc", "voaacenc", "faac", "mfaacenc", nullptr }, 0.7 },
    { "MP4 AV1", "mp4", "video/quicktime,variant=iso", "video/x-av1", "audio/mpeg,mpegversion=4",
      { "nvav1enc", "nvautogpuav1enc", "amfav1enc", "qsvav1enc", "vaav1enc", "svtav1enc", nullptr },
      { "svtav1enc", nullptr }, { "avenc_aac", "fdkaacenc", "voaacenc", "faac", "mfaacenc", nullptr }, 0.6 },
    { "MOV ProRes", "mov", "video/quicktime,variant=apple", "video/x-prores", "audio/x-raw,format=S16LE,layout=interleaved",
      { "avenc_prores_ks", nullptr }, { "avenc_prores_ks", nullptr }, { nullptr }, 0 },
    { "WebM VP9", "webm", "video/webm", "video/x-vp9", "audio/x-opus",
      { "vp9enc", nullptr }, { "vp9enc", nullptr }, { "opusenc", nullptr }, 0.7 },
    { "WAV", "wav", "audio/x-wav", nullptr, "audio/x-raw,format=S16LE,layout=interleaved", { nullptr }, { nullptr }, { "wavenc", nullptr }, 0 },
    { "MP3", "mp3", nullptr, nullptr, "audio/mpeg,mpegversion=1,layer=3", { nullptr }, { nullptr }, { "lamemp3enc", nullptr }, 0 },
    { "FLAC", "flac", nullptr, nullptr, "audio/x-flac", { nullptr }, { nullptr }, { "flacenc", nullptr }, 0 },
};

static const Format *format_nomme(const QString &nom) {
    for (const Format &f : FORMATS)
        if (nom.compare(QString::fromUtf8(f.nom), Qt::CaseInsensitive) == 0) return &f;
    return nullptr;
}

QStringList formats() {
    QStringList l;
    for (const Format &f : FORMATS) l << QString::fromUtf8(f.nom);
    return l;
}

static const char *encodeur_images(const Format &f, bool logiciel) {
    for (const char *const *e = logiciel ? f.logiciels : f.encodeurs; *e; e++)
        if (present(*e)) return *e;
    return nullptr;
}

QString encodeur_de(const QString &format, bool logiciel) {
    initialiser();
    const Format *f = format_nomme(format);
    const char *e = f && f->image ? encodeur_images(*f, logiciel) : nullptr;
    return e ? QString::fromUtf8(e) : QString();
}

static bool possible(const Format &f) {
    if (f.image && !encodeur_images(f, false)) return false;
    if (!f.encodeurs_son[0]) return true;
    for (const char *const *e = f.encodeurs_son; *e; e++)
        if (present(*e)) return true;
    return false;
}

QStringList formats_possibles() {
    initialiser();
    QStringList l;
    for (const Format &f : FORMATS)
        if (possible(f)) l << QString::fromUtf8(f.nom);
    return l;
}

QString extension(const QString &format) {
    const Format *f = format_nomme(format);
    return f ? QString::fromUtf8(f->extension) : QString();
}

bool lire_reglages(const QString &texte, Reglages *r, QString *erreur) {
    *r = Reglages();
    bool format_dit = false;
    for (const QString &brut : texte.split(',', Qt::SkipEmptyParts)) {
        const QString mot = brut.trimmed();
        const QString bas = mot.toLower();
        static const QRegularExpression lignes(QStringLiteral("^(\\d{3,4}) ?p$"));
        const QRegularExpressionMatch l = lignes.match(bas);
        if (mot.isEmpty()) continue;
        if (l.hasMatch()) {
            r->hauteur = l.captured(1).toInt();
            if (r->hauteur < 120 || r->hauteur > 4320) {
                *erreur = QString::fromUtf8("Un film a de 120 à 4320 lignes : « %1 » n'en est pas.").arg(mot);
                return false;
            }
        } else if (bas == "4k") r->hauteur = 2160;
        else if (bas == QString::fromUtf8("légère") || bas == "standard" || bas == "haute" || bas == QString::fromUtf8("maître")) r->qualite = bas;
        else if (bas == "logiciel") r->logiciel = true;
        else if (bas.startsWith("sonie")) {   // film 0.16 : « sonie -14 », la sonie visée, en LUFS
            QString n = bas.mid(5).trimmed();
            n.replace(QChar(0x2212), QChar('-')).replace(QChar(','), QChar('.'));
            if (n.endsWith("lufs")) n = n.left(n.size() - 4).trimmed();
            bool ok = false;
            const double v = n.toDouble(&ok);
            if (!ok || v < -40 || v > 0) {
                *erreur = QString::fromUtf8("La sonie visée va de −40 à 0 LUFS : « %1 » n'y est pas.").arg(mot);
                return false;
            }
            r->sonie = v;
        }
        else if (const Format *f = format_nomme(mot)) { r->format = QString::fromUtf8(f->nom); format_dit = true; }
        else {
            *erreur = QString::fromUtf8("Format de sortie inconnu : « %1 ». Les formats : %2 ; puis, au choix, les lignes (« 1080p »), "
                                        "la qualité (légère, standard, haute, maître) et « logiciel ».").arg(mot, formats().join(", "));
            return false;
        }
    }
    (void)format_dit;
    r->hauteur &= ~1;
    return true;
}

// Le débit des images, en kilobits par seconde. Les valeurs de « standard » sont celles que YouTube recommande pour un
// envoi en H.264 (Aide YouTube, « Paramètres d'encodage recommandés », citées de mémoire le 3 décembre 2026).
static int debit_kbit(const Format &f, const Reglages &r, int num, int den) {
    const int h = r.hauteur;
    double base = h <= 480 ? 2500 : h <= 720 ? 5000 : h <= 1080 ? 8000 : h <= 1440 ? 16000 : 40000;
    if ((double)num / den > 30.5) base *= 1.5;
    const double q = r.qualite == QString::fromUtf8("légère") ? 0.6 : r.qualite == "haute" ? 2 : r.qualite == QString::fromUtf8("maître") ? 4 : 1;
    return (int)std::lround(base * q * (f.poids > 0 ? f.poids : 1));
}

// Les réglages de l'encodeur : chacun nomme son débit à sa façon.
static GstStructure *proprietes_encodeur(const char *enc, int kbit, int num, int den) {
    const QByteArray e(enc);
    const int deux_secondes = (int)std::lround(2.0 * num / den);
    if (e == "x264enc") return gst_structure_new("element-properties", "bitrate", G_TYPE_UINT, (guint)kbit, "key-int-max", G_TYPE_UINT, (guint)deux_secondes, nullptr);
    if (e == "openh264enc") return gst_structure_new("element-properties", "bitrate", G_TYPE_UINT, (guint)kbit * 1000u, nullptr);
    if (e == "vp9enc")
        return gst_structure_new("element-properties", "target-bitrate", G_TYPE_INT, kbit * 1000, "deadline", G_TYPE_INT64, (gint64)1,
                                 "cpu-used", G_TYPE_INT, 4, "keyframe-max-dist", G_TYPE_INT, deux_secondes, nullptr);
    if (e == "svtav1enc") return gst_structure_new("element-properties", "target-bitrate", G_TYPE_UINT, (guint)kbit, "preset", G_TYPE_UINT, 8u, nullptr);
    if (e == "avenc_prores_ks") return nullptr;   // le débit d'un ProRes vient de son profil
    return gst_structure_new("element-properties", "bitrate", G_TYPE_UINT, (guint)kbit, nullptr);   // x265enc, nv*, amf*, qsv*, va*, mf*
}

// ---------- le montage lu ----------

struct Media {
    QString id, nom, genre, chemin;   // chemin : absolu, vide s'il manque
};
struct Piste {
    QString id, genre;
    bool muet = false, cache = false;
    double volume = 1;
};
struct Plan {
    QJsonObject j;
    int piste = 0, media = -1;
    QString cle, type;   // media, carton, titre
    qint64 debut = 0, duree = 0, entree = 0, sortie = 0;
    double vitesse = 1;
    // film 0.12 : sur la piste principale, la transition avec le plan d'avant (en images, déjà bornée comme disposer()
    // la borne), son genre (« fondu » par défaut), et le rang de ce plan d'avant dans `plans`
    qint64 transition = 0;
    QString genre_transition;
    int precedent = -1;
};

struct Rendu::Prive {
    Bilan bilan;
    QList<Media> medias;
    QList<Piste> pistes;
    QList<Plan> plans;
    int num = 30, den = 1;
    bool vertical = false;
    GESPipeline *tuyau = nullptr;
    GstClockTime duree = 0;
    QString erreur, partiel, fichier;
    bool son_seul = false;
    double gain = 1;   // film 0.16 : le gain de la sonie visée, sur tout le son
    QMap<QString, int> manques;

    GstClockTime temps(qint64 images) const {
        return images <= 0 ? 0 : gst_util_uint64_scale((guint64)images, (guint64)GST_SECOND * (guint64)den, (guint64)num);
    }
    qint64 dixiemes(int n) const { return (qint64)std::floor((double)n * num / (10.0 * den) + 0.5); }
    void noter(const char *quoi) { manques[QString::fromUtf8(quoi)]++; }
    void fermer() {
        if (tuyau) {
            gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_NULL);
            gst_object_unref(tuyau);
            tuyau = nullptr;
        }
    }
};

Rendu::Rendu() : p_(new Prive) {}
Rendu::~Rendu() {
    p_->fermer();
    delete p_;
}
const Bilan &Rendu::bilan() const { return p_->bilan; }
QString Rendu::erreur() const { return p_->erreur; }

static qint64 entier(const QJsonObject &o, const char *cle, qint64 defaut = 0) {
    const QJsonValue v = o.value(QLatin1String(cle));
    return v.isDouble() ? (qint64)std::floor(v.toDouble() + 0.5) : defaut;
}

bool Rendu::lire(const QByteArray &clap, const QString &dossier, QString *erreur) {
    Prive &p = *p_;
    QJsonParseError mal;
    const QJsonDocument doc = QJsonDocument::fromJson(clap, &mal);
    if (!doc.isObject()) { *erreur = QString::fromUtf8("Ce fichier n'est pas un montage : son JSON ne se lit pas (%1).").arg(mal.errorString()); return false; }
    const QJsonObject racine = doc.object();
    if (racine.value("app").toString() != "le-clap") { *erreur = QString::fromUtf8("Ce fichier n'est pas un montage de Le Clap."); return false; }
    const int version = racine.value("version").toInt(0);
    if (version != 2) {
        *erreur = version == 1 ? QString::fromUtf8("Ce montage est en version 1, celle de Le Clap : importe-le d'abord dans l'application, qui l'écrit en version 2.")
                               : QString::fromUtf8("Ce montage est en version %1 : le moteur ne lit que la version 2.").arg(version);
        return false;
    }
    const QJsonObject projet = racine.value("projet").toObject();
    if (projet.isEmpty()) { *erreur = QString::fromUtf8("Ce montage n'a pas de projet."); return false; }
    p.bilan = Bilan();
    p.bilan.nom = projet.value("nom").toString();
    p.bilan.cadence = projet.value("cadence").toString("30");
    lire_cadence(p.bilan.cadence, &p.num, &p.den);
    p.vertical = projet.value("format").toString() == "9:16";

    // les médias : un chemin relatif part du dossier donné, « ~/ » du dossier de l'utilisateur
    const QDir base(dossier);
    for (const QJsonValue &v : projet.value("medias").toArray()) {
        const QJsonObject o = v.toObject();
        Media m;
        m.id = o.value("id").toString();
        m.nom = o.value("nom").toString();
        m.genre = o.value("genre").toString();
        QString ecrit = o.value("chemin").toString();
        if (!ecrit.isEmpty()) {
            if (ecrit.startsWith("~/")) ecrit = QDir::homePath() + ecrit.mid(1);
            const QString absolu = QDir::isAbsolutePath(ecrit) ? ecrit : base.absoluteFilePath(ecrit);
            if (QFileInfo(absolu).isFile()) m.chemin = QFileInfo(absolu).absoluteFilePath();
        }
        p.medias << m;
    }
    p.bilan.medias = p.medias.size();

    // les pistes, dans l'ordre de l'écran : les titres dessus, puis les images, la principale, les sons
    auto rang_genre = [](const QString &g) { return g == "titres" ? 0 : g == "images" ? 1 : g == "principale" ? 2 : 3; };
    QList<QJsonObject> lues;
    for (const QJsonValue &v : projet.value("pistes").toArray()) lues << v.toObject();
    std::stable_sort(lues.begin(), lues.end(), [&](const QJsonObject &a, const QJsonObject &b) {
        return rang_genre(a.value("genre").toString()) < rang_genre(b.value("genre").toString());
    });
    QMap<QString, qint64> debuts_principale;
    QSet<int> utiles;
    for (int passe = 0; passe < 2; passe++) {   // la principale d'abord : les plans liés la suivent
        for (int k = 0; k < lues.size(); k++) {
            const QJsonObject &lp = lues[k];
            const QString genre = lp.value("genre").toString();
            if ((genre == "principale") != (passe == 0)) continue;
            while (p.pistes.size() < lues.size()) p.pistes << Piste();
            Piste &pi = p.pistes[k];
            pi.id = lp.value("id").toString();
            pi.genre = genre;
            pi.muet = lp.value("muet").toBool();
            pi.cache = lp.value("cache").toBool();
            pi.volume = lp.value("volume").isDouble() ? lp.value("volume").toDouble() : 1;
            qint64 fin = 0, debut_precedent = 0, duree_precedent = 0;
            bool premier = true;
            int rang_precedent = -1;   // film 0.12 : le plan d'avant sur la piste principale
            for (const QJsonValue &v : lp.value("plans").toArray()) {
                Plan pl;
                pl.j = v.toObject();
                pl.piste = k;
                pl.cle = pl.j.value("id").toString();
                pl.type = genre == "titres" ? QStringLiteral("titre") : pl.j.value("type").toString("media");
                pl.entree = entier(pl.j, "entree");
                pl.sortie = entier(pl.j, "sortie");
                pl.vitesse = pl.j.value("vitesse").isDouble() && pl.j.value("vitesse").toDouble() > 0 ? pl.j.value("vitesse").toDouble() : 1;
                pl.duree = entier(pl.j, "duree");
                if (pl.type == "media") {
                    const QString mid = pl.j.value("media").toString();
                    for (int m = 0; m < p.medias.size(); m++)
                        if (p.medias[m].id == mid) pl.media = m;
                    // l'étendue (règles.grym) : sur une piste son, la sortie moins l'entrée ; une vidéo, la même chose
                    // divisée par sa vitesse, une image au moins ; une image, sa durée
                    const QString gm = pl.media >= 0 ? p.medias[pl.media].genre : QString();
                    if (genre == "sons") { pl.duree = pl.sortie - pl.entree; pl.vitesse = 1; }
                    else if (gm == QString::fromUtf8("vidéo"))
                        pl.duree = qMax<qint64>(1, (qint64)std::floor((double)(pl.sortie - pl.entree) / pl.vitesse + 0.5));
                    else pl.vitesse = 1;
                    if (pl.media >= 0) utiles << pl.media;
                }
                if (genre == "principale") {   // disposer (règles.grym), en images
                    const qint64 decalage = entier(pl.j, "decalage");
                    qint64 fondu = 0;
                    if (!premier && decalage <= 0)
                        fondu = qMax<qint64>(0, qMin(entier(pl.j, "transition"), qMin(pl.duree / 2, duree_precedent / 2)));
                    qint64 place = fin - fondu + decalage;
                    place = premier ? qMax<qint64>(0, place) : qMax(place, debut_precedent + p.dixiemes(1));
                    pl.debut = place;
                    pl.transition = fondu;
                    pl.genre_transition = pl.j.value("genre_transition").toString().isEmpty() ? QStringLiteral("fondu")
                                                                                             : pl.j.value("genre_transition").toString();
                    pl.precedent = rang_precedent;
                    rang_precedent = p.plans.size();
                    fin = qMax(fin, place + pl.duree);
                    debut_precedent = place;
                    duree_precedent = pl.duree;
                    premier = false;
                    debuts_principale[pl.cle] = place;
                } else {
                    pl.debut = qMax<qint64>(0, entier(pl.j, "debut"));
                    const QJsonObject lien = pl.j.value("lien").toObject();
                    const QString vers = lien.value("plan").toString();
                    if (!vers.isEmpty() && debuts_principale.contains(vers))
                        pl.debut = qMax<qint64>(0, debuts_principale[vers] + entier(lien, "decalage"));
                }
                p.plans << pl;
            }
        }
    }
    for (const Plan &pl : p.plans) {
        p.bilan.images = qMax(p.bilan.images, pl.debut + pl.duree);
        PlanPlace pp;
        pp.cle = pl.cle;
        pp.piste = p.pistes[pl.piste].id;
        pp.debut = pl.debut;
        pp.duree = pl.duree;
        p.bilan.places << pp;
    }
    p.bilan.plans = p.plans.size();
    for (int m = 0; m < p.medias.size(); m++)
        if (utiles.contains(m) && p.medias[m].chemin.isEmpty()) p.bilan.medias_a_relier << p.medias[m].nom;
    return true;
}

// ---------- Un titre, dessiné comme dans Le Clap (dessinerTitre) ----------

// « #rrggbb », « #rgb », « rgba(0,0,0,.55) », « rgb(…) » ; autre chose : le défaut
static QColor couleur_css(const QString &ecrit, const QColor &defaut) {
    const QString e = ecrit.trimmed();
    static const QRegularExpression rvba(QStringLiteral("^rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*(?:,\\s*([0-9.]+)\\s*)?\\)$"));
    const QRegularExpressionMatch m = rvba.match(e);
    if (m.hasMatch()) {
        QColor c(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());
        if (!m.captured(4).isEmpty()) c.setAlphaF(qBound(0.0, m.captured(4).toDouble(), 1.0));
        return c;
    }
    const QColor c(e);
    return c.isValid() ? c : defaut;
}

// le texte coupé aux mots, pour tenir dans « max » (lignesTexte)
static QStringList lignes_texte(const QFontMetricsF &fm, const QString &texte, double max) {
    QStringList lignes;
    for (const QString &par : texte.split('\n')) {
        QString l;
        static const QRegularExpression blancs(QStringLiteral("\\s+"));
        for (const QString &mot : par.split(blancs)) {
            const QString e = l.isEmpty() ? mot : l + ' ' + mot;
            if (fm.horizontalAdvance(e) > max && !l.isEmpty()) { lignes << l; l = mot; }
            else l = e;
        }
        lignes << l;
    }
    return lignes;
}

// L'image d'un titre, transparente autour : le texte de 54 unités (une unité : le petit côté ÷ 720), la seconde ligne
// de 28, à sa position (haut, centre, tiers, libre, sinon bas), sur son bandeau s'il en a un, sinon sur son ombre.
// Les polices de Le Clap ne sont pas embarquées : une police sans empattement, grasse pour le texte.
// Les titres dessinés, en PNG, pour la durée du programme : un dossier pour tous les rendus et tous les aperçus.
static QTemporaryDir &dossier_des_titres() {
    static QTemporaryDir d;
    return d;
}

static int nb_titres_dessines = 0;
int titres_dessines() { return nb_titres_dessines; }

// film 0.13 : `lettres` ≥ 0 n'écrit que ce nombre de lettres (la machine à écrire de Le Clap : les lignes l'une après
// l'autre, chaque morceau centré comme sa ligne), le bandeau entier ; `centre` reçoit le centre du bandeau (celui des
// animations), `total` le nombre de lettres des lignes.
static QImage dessiner_titre(const QJsonObject &ti, int W, int H, int lettres = -1, QPointF *centre = nullptr, int *total = nullptr) {
    QImage image(W, H, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter g(&image);
    g.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const double u = qMin(W, H) / 720.0;
    const double taille = ti.value("taille").isDouble() && ti.value("taille").toDouble() > 0 ? ti.value("taille").toDouble() : 1;
    const double t1 = 54 * u * taille, t2 = 28 * u * taille;
    QFont f1(QStringLiteral("Bricolage Grotesque"));
    f1.setStyleHint(QFont::SansSerif);
    f1.setWeight(QFont::ExtraBold);
    f1.setPixelSize(qMax(4, (int)std::lround(t1)));
    QFont f2(QStringLiteral("Atkinson Hyperlegible"));
    f2.setStyleHint(QFont::SansSerif);
    f2.setPixelSize(qMax(4, (int)std::lround(t2)));
    const QFontMetricsF m1(f1), m2(f2);
    const QStringList l1 = lignes_texte(m1, ti.value("texte").toString(), W * 0.86);
    const QString sous = ti.value("sous").toString();
    const QStringList l2 = sous.isEmpty() ? QStringList() : lignes_texte(m2, sous, W * 0.82);
    const double hT = l1.size() * t1 * 1.1 + l2.size() * t2 * 1.3 + (l2.isEmpty() ? 0 : 8 * u);
    const double pad = 18 * u;
    const QString pos = ti.value("position").toString();
    double y0;
    if (pos == "libre") y0 = (ti.value("y").isDouble() ? ti.value("y").toDouble() : 0.5) * H - hT / 2;
    else if (pos == "haut") y0 = 46 * u;
    else if (pos == "centre" || pos == "milieu") y0 = (H - hT) / 2;
    else if (pos == "tiers") y0 = H * 0.62;
    else y0 = H - hT - 56 * u;
    const bool gauche = pos == "tiers";
    double wMax = 0;
    for (const QString &l : l1) wMax = qMax(wMax, m1.horizontalAdvance(l));
    for (const QString &l : l2) wMax = qMax(wMax, m2.horizontalAdvance(l));
    const double x = gauche ? 56 * u : pos == "libre" ? (ti.value("x").isDouble() ? ti.value("x").toDouble() : 0.5) * W : W / 2.0;
    if (centre) *centre = QPointF(gauche ? x + wMax / 2 : x, y0 + hT / 2);   // cxb, cyb de dessinerTitre()
    if (total) { *total = 0; for (const QString &l : l1) *total += l.size(); for (const QString &l : l2) *total += l.size(); }
    int reste = lettres < 0 ? INT_MAX : lettres;
    const QColor encre = couleur_css(ti.value("encre").toString(), Qt::white);
    const bool bandeau = ti.value("bandeau").toBool();
    if (bandeau) {
        const double bx = gauche ? x - pad : x - wMax / 2 - pad;
        g.fillRect(QRectF(bx, y0 - pad * 0.7, wMax + pad * 2, hT + pad * 1.4), couleur_css(ti.value("fond_bandeau").toString(), QColor(0, 0, 0, 140)));
        if (gauche) g.fillRect(QRectF(bx, y0 - pad * 0.7, 6 * u, hT + pad * 1.4), encre);
    }
    auto ecrire = [&](const QFont &f, const QFontMetricsF &fm, const QString &ligne, double yy) {
        if (reste <= 0) return;
        const QString l = reste >= ligne.size() ? ligne : ligne.left(reste);
        reste -= ligne.size();
        const double xx = gauche ? x : x - fm.horizontalAdvance(l) / 2;
        g.setFont(f);
        if (!bandeau) {   // l'ombre : noire à 75 %, 2 unités plus bas (sans le flou de 10 unités de Le Clap)
            g.setPen(QColor(0, 0, 0, 150));
            g.drawText(QPointF(xx, yy + fm.ascent() + 2 * u), l);
        }
        g.setPen(encre);
        g.drawText(QPointF(xx, yy + fm.ascent()), l);
    };
    double y = y0;
    for (const QString &l : l1) { ecrire(f1, m1, l, y); y += t1 * 1.1; }
    if (!l2.isEmpty()) {
        y += 8 * u;
        for (const QString &l : l2) { ecrire(f2, m2, l, y); y += t2 * 1.3; }
    }
    return image;
}

// film 0.14 : l'image d'un carton, comme dessinerCarton de Le Clap : le fond, le motif (« degrade » : un dégradé du coin
// en haut à gauche, blanc à 14 %, au coin en bas à droite, noir à 25 % ; « cadre » : un rectangle de l'encre à 60 %,
// épais de 4 unités, à 36 unités des bords), le texte de 78 unités, centré, la seconde ligne de 34, à 85 %.
static QImage dessiner_carton(const QJsonObject &k, int W, int H) {
    // opaque, sans couche alpha : un PNG RGBA plein écran arrêtait le rendu en ProRes (not-negotiated), un PNG RGB non
    QImage image(W, H, QImage::Format_RGB32);
    image.fill(couleur_css(k.value("fond").toString(), QColor(0x23, 0x1C, 0x3A)));
    QPainter g(&image);
    g.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const double u = qMin(W, H) / 720.0;
    const QString motif = k.value("motif").toString();
    const QColor encre = couleur_css(k.value("encre").toString(), Qt::white);
    if (motif == "degrade") {
        QLinearGradient d(0, 0, W, H);
        d.setColorAt(0, QColor(255, 255, 255, 36));
        d.setColorAt(1, QColor(0, 0, 0, 64));
        g.fillRect(QRectF(0, 0, W, H), d);
    } else if (motif == "cadre") {
        QColor c = encre;
        c.setAlphaF(c.alphaF() * 0.6);
        g.setPen(QPen(c, 4 * u));
        g.setBrush(Qt::NoBrush);
        g.drawRect(QRectF(36 * u, 36 * u, W - 72 * u, H - 72 * u));
    }
    const double taille = k.value("taille").isDouble() && k.value("taille").toDouble() > 0 ? k.value("taille").toDouble() : 1;
    const double t1 = 78 * u * taille, t2 = 34 * u * taille;
    QFont f1(QStringLiteral("Bricolage Grotesque"));
    f1.setStyleHint(QFont::SansSerif);
    f1.setWeight(QFont::ExtraBold);
    f1.setPixelSize(qMax(4, (int)std::lround(t1)));
    QFont f2(QStringLiteral("Atkinson Hyperlegible"));
    f2.setStyleHint(QFont::SansSerif);
    f2.setPixelSize(qMax(4, (int)std::lround(t2)));
    const QFontMetricsF m1(f1), m2(f2);
    const QStringList l1 = lignes_texte(m1, k.value("texte").toString(), W * 0.84);
    const QString sous = k.value("sous").toString();
    const QStringList l2 = sous.isEmpty() ? QStringList() : lignes_texte(m2, sous, W * 0.8);
    const double hT = l1.size() * t1 * 1.08 + (l2.isEmpty() ? 0 : 24 * u + l2.size() * t2 * 1.25);
    // textBaseline « middle » : y est le milieu des lettres ; la ligne de base de Qt est plus bas de (ascent − descent) / 2
    auto ecrire = [&](const QFont &f, const QFontMetricsF &fm, const QString &l, double y) {
        g.setFont(f);
        g.drawText(QPointF(W / 2.0 - fm.horizontalAdvance(l) / 2, y + (fm.ascent() - fm.descent()) / 2), l);
    };
    double y = H / 2.0 - hT / 2 + t1 * 0.54;
    g.setPen(encre);
    for (const QString &l : l1) { ecrire(f1, m1, l, y); y += t1 * 1.08; }
    if (!l2.isEmpty()) {
        y += 24 * u - t1 * 0.54 + t2 * 0.62;
        QColor c = encre;
        c.setAlphaF(c.alphaF() * 0.85);
        g.setPen(c);
        for (const QString &l : l2) { ecrire(f2, m2, l, y); y += t2 * 1.25; }
    }
    return image;
}

// ---------- GES ----------

static guint32 couleur(const QString &hex, guint32 defaut) {   // « #231C3A » → 0xFF231C3A (ARGB)
    if (hex.size() != 7 || hex[0] != '#') return defaut;
    bool ok = false;
    const uint v = hex.mid(1).toUInt(&ok, 16);
    return ok ? 0xFF000000u | v : defaut;
}

// Une rampe sur une propriété d'un élément de piste : des points (temps du média, valeur), reliés en ligne droite.
static void rampe(GESClip *clip, GType genre, const char *propriete, const char *liaison, const QList<QPair<GstClockTime, double>> &points) {
    GESTrackElement *te = ges_clip_find_track_element(clip, nullptr, genre);
    if (!te) return;
    GstControlSource *cs = gst_interpolation_control_source_new();
    g_object_set(cs, "mode", GST_INTERPOLATION_MODE_LINEAR, nullptr);
    if (ges_track_element_set_control_source(te, cs, propriete, liaison))
        for (const auto &pt : points) gst_timed_value_control_source_set(GST_TIMED_VALUE_CONTROL_SOURCE(cs), pt.first, pt.second);
    gst_object_unref(cs);
    gst_object_unref(te);
}

// Les transitions de la piste principale (film 0.12), comme Le Clap les dessine (dessinerV1()) : k va de 0 à 1 sur la
// transition, depuis le début du plan qui entre. Le plan qui entre se pose sur celui qui sort ; GES les mêle par sa
// transition (le type « fade-in » : le second s'allume de k sur le premier, qui ne s'éteint pas, comme chez Le Clap ; ou
// un volet SMPTE pour le balayage, le volet et l'iris) ; le reste se fait par images clés sur les deux plans : la
// transparence (le noir), la place (glissement, poussée, zoom) et le flou.
struct Anime {
    GESClip *clip = nullptr;
    GstClockTime duree = 0, entree = 0;   // dans la ligne de temps ; l'entrée du média
    double vitesse = 1;
    double x = 0, y = 0, w = 0, h = 0;    // le cadre de l'image dans le film ; w = 0 : inconnu
    qint64 noir_entree = 0, noir_sortie = 0;   // le fondu au noir du plan, en images (déjà borné), 0 : aucun
    GstClockTime de = 0, ds = 0;          // les mêmes, en temps
    QString entrant, sortant;             // le genre de la transition qui l'amène, et de celle qui l'emmène
    GstClockTime t_entrant = 0, t_sortant = 0;
    // film 0.14 : le zoom lent d'une image (dessinerBrut : × 1 + 0,12 p, décalée de kb_dx p et kb_dy p, p de 0 à 1 sur
    // le plan) et le zoom sur un point (progresZoomPoint : le point vient au centre en grandissant jusqu'à zp_z)
    bool kb = false;
    double kb_dx = 0, kb_dy = 0;
    bool zp = false, zp_retour = false;
    double zp_z = 2, zp_x = 0.5, zp_y = 0.5;
    GstClockTime zp_debut = 0, zp_monte = 0, zp_tient = 0;
    // film 0.15 : les images clés du plan (docs/clap-2.md, § 6), par réglage : px, py, echelle, opacite, volume ; le temps
    // depuis le début du plan. Une place animée garde de quoi se recalculer : l'image ajustée au film, zoomée par le
    // placement (lb × hb), le décalage du placement (tx, ty), et les valeurs fixes du plan, que les clés remplacent
    struct Cle { GstClockTime t = 0; double v = 0; bool adoucie = false; };
    QMap<QString, QList<Cle>> cles;
    bool place_cles = false;
    double lb = 0, hb = 0, tx = 0, ty = 0, k0 = 1, px0 = 0.5, py0 = 0.5;
};

// La valeur d'un réglage animé au temps x du plan : celle de la première clé avant elle, de la dernière après ; entre
// deux clés, en ligne droite, ou adoucie (3q² − 2q³) si la clé d'où l'on part le dit
static double valeur_cle(const QList<Anime::Cle> &c, GstClockTime x, double defaut) {
    if (c.isEmpty()) return defaut;
    if (x <= c.first().t) return c.first().v;
    for (int i = 0; i + 1 < c.size(); i++)
        if (x < c[i + 1].t) {
            double q = (double)(x - c[i].t) / (double)(c[i + 1].t - c[i].t);
            if (c[i].adoucie) q = q * q * (3 - 2 * q);
            return c[i].v + (c[i + 1].v - c[i].v) * q;
        }
    return c.last().v;
}

// Les instants où suivre des clés : chacune, et 12 pas sur une pente adoucie (GES relie les points en ligne droite)
static void instants_cles(const QList<Anime::Cle> &c, const std::function<void(GstClockTime)> &ajouter) {
    for (int i = 0; i < c.size(); i++) {
        ajouter(c[i].t);
        if (c[i].adoucie && i + 1 < c.size())
            for (int n = 1; n < 12; n++) ajouter(c[i].t + (c[i + 1].t - c[i].t) * n / 12);
    }
}

// progresZoomPoint de Le Clap, au temps x du plan : −1 hors du zoom, sinon la part, en douceur (3p² − 2p³)
static double progres_zoom_point(const Anime &a, GstClockTime x) {
    if (!a.zp || x < a.zp_debut) return -1;
    const double lt = (double)(x - a.zp_debut), mo = (double)qMax<GstClockTime>(a.zp_monte, GST_SECOND / 20), ti = (double)a.zp_tient;
    double q;
    if (lt < mo) q = lt / mo;
    else if (!a.zp_retour || lt < mo + ti) q = 1;
    else if (lt < 2 * mo + ti) q = 1 - (lt - mo - ti) / mo;
    else return -1;
    return q * q * (3 - 2 * q);
}

static bool genre_connu(const QString &g) {
    static const QStringList genres = { "fondu", "noir", "balayage", "volet", "glisser", "pousser", "zoom", "iris", "flou" };
    return genres.contains(g);
}

// Les images clés d'un plan de la piste principale qu'une transition touche. Les instants : les bornes de chaque pente,
// et 12 pas sur chaque transition (le second plan du noir s'allume en (2k − 1) / k, que GES multiplie par son k : 12 pas
// suffisent à suivre la courbe). Le temps d'une image clé est celui du média : l'entrée, plus le temps du plan × la vitesse.
static void animer(const Anime &a, int largeur, int hauteur, GESEffect *flou) {
    if (!a.clip || a.duree == 0) return;
    QList<GstClockTime> t;
    auto ajouter = [&](GstClockTime x) { if (x <= a.duree && !t.contains(x)) t << x; };
    ajouter(0); ajouter(a.duree);
    ajouter(a.de); ajouter(a.duree - qMin(a.ds, a.duree));
    for (int i = 0; i <= 12; i++) {
        if (a.t_entrant) ajouter(a.t_entrant * i / 12);
        if (a.t_sortant) ajouter(a.duree - a.t_sortant + a.t_sortant * i / 12);
    }
    if (a.zp)   // 12 pas sur la montée, et autant sur le retour
        for (int i = 0; i <= 12; i++) {
            ajouter(a.zp_debut + a.zp_monte * i / 12);
            if (a.zp_retour) ajouter(a.zp_debut + a.zp_monte + a.zp_tient + a.zp_monte * i / 12);
        }
    for (auto it = a.cles.begin(); it != a.cles.end(); ++it)
        if (it.key() != "volume") instants_cles(it.value(), ajouter);   // film 0.15
    std::sort(t.begin(), t.end());
    const bool place = a.place_cles || (a.w > 0 && (a.kb || a.zp || a.entrant == "glisser" || a.entrant == "pousser" || a.entrant == "zoom" || a.sortant == "pousser"));
    const bool flous = flou && (a.entrant == "flou" || a.sortant == "flou");
    const bool alpha = a.noir_entree > 0 || a.noir_sortie > 0 || a.entrant == "noir" || a.sortant == "noir" || a.cles.contains("opacite");
    QList<QPair<GstClockTime, double>> pa, px, py, pw, ph, pf;
    for (GstClockTime x : t) {
        const double k = a.t_entrant ? qBound(0.0, (double)x / a.t_entrant, 1.0) : 1.0;
        const double ks = a.t_sortant ? qBound(0.0, ((double)x - (double)(a.duree - a.t_sortant)) / a.t_sortant, 1.0) : 0.0;
        const GstClockTime m = a.entree + (GstClockTime)(x * a.vitesse);
        // le noir du plan (facteurNoir), puis celui des transitions
        double v = 1;
        if (a.noir_entree > 0 && a.de > 0 && x < a.de) v *= (double)x / a.de;
        if (a.noir_sortie > 0 && a.ds > 0 && x > a.duree - a.ds) v *= (double)(a.duree - x) / a.ds;
        if (a.entrant == "noir") v *= k < 0.5 ? 0.0 : (2 * k - 1) / k;   // GES multiplie par k : (2k − 1) en tout
        if (a.sortant == "noir") v *= ks < 0.5 ? 1 - 2 * ks : 0.0;
        v *= valeur_cle(a.cles.value("opacite"), x, 1);   // film 0.15
        pa << qMakePair(m, qBound(0.0, v, 1.0));
        if (place) {
            double cx = a.x, cy = a.y, cw = a.w, ch = a.h;
            if (a.place_cles) {   // film 0.15 : le cadre de l'incrustation, aux valeurs des clés à cet instant
                const double ke = qMax(0.0, valeur_cle(a.cles.value("echelle"), x, a.k0));
                cw = a.lb * ke; ch = a.hb * ke;
                cx = largeur * valeur_cle(a.cles.value("px"), x, a.px0) + a.tx * largeur * ke - cw / 2;
                cy = hauteur * valeur_cle(a.cles.value("py"), x, a.py0) + a.ty * hauteur * ke - ch / 2;
            }
            if (a.kb) {   // autour du centre de l'image, qui se décale
                const double q = a.duree ? (double)x / a.duree : 0, kk = 1 + 0.12 * q;
                cx += cw * (1 - kk) / 2 + a.kb_dx * q;
                cy += ch * (1 - kk) / 2 + a.kb_dy * q;
                cw *= kk; ch *= kk;
            }
            if (const double q = progres_zoom_point(a, x); q >= 0) {   // translate(W/2, H/2), scale(k), translate(−fx W, −fy H)
                const double kz = 1 + (a.zp_z - 1) * q;
                const double fx = qBound(0.5 / kz, 0.5 + (a.zp_x - 0.5) * q, 1 - 0.5 / kz), fy = qBound(0.5 / kz, 0.5 + (a.zp_y - 0.5) * q, 1 - 0.5 / kz);
                cx = largeur / 2.0 + kz * (cx - fx * largeur);
                cy = hauteur / 2.0 + kz * (cy - fy * hauteur);
                cw *= kz; ch *= kz;
            }
            if (a.entrant == "glisser" || a.entrant == "pousser") cx += (1 - k) * largeur;
            if (a.entrant == "zoom") {
                const double z = 0.55 + 0.45 * k;   // autour du centre du film
                cx = largeur / 2.0 + z * (cx - largeur / 2.0); cy = hauteur / 2.0 + z * (cy - hauteur / 2.0);
                cw *= z; ch *= z;
            }
            if (a.sortant == "pousser") cx -= ks * largeur;
            px << qMakePair(m, std::round(cx)); py << qMakePair(m, std::round(cy));
            // des tailles paires : un format 4:2:2 (ProRes) refuse une largeur impaire, et le tuyau s'arrêtait (not-negotiated)
            pw << qMakePair(m, (double)qMax(2, ((int)std::lround(cw) + 1) & ~1)); ph << qMakePair(m, (double)qMax(2, ((int)std::lround(ch) + 1) & ~1));
        }
        if (flous) {   // blur(22 points pour 1280 de large), comme cssEffets()
            double f = 0;
            if (a.entrant == "flou") f += (1 - k) * 22;
            if (a.sortant == "flou") f += ks * 22;
            pf << qMakePair(m, qMin(20.0, f * largeur / 1280.0));
        }
    }
    if (alpha) rampe(a.clip, GES_TYPE_VIDEO_SOURCE, "alpha", "direct", pa);
    if (place) {
        rampe(a.clip, GES_TYPE_VIDEO_SOURCE, "posx", "direct-absolute", px);
        rampe(a.clip, GES_TYPE_VIDEO_SOURCE, "posy", "direct-absolute", py);
        rampe(a.clip, GES_TYPE_VIDEO_SOURCE, "width", "direct-absolute", pw);
        rampe(a.clip, GES_TYPE_VIDEO_SOURCE, "height", "direct-absolute", ph);
    }
    if (flous) {
        GstControlSource *cs = gst_interpolation_control_source_new();
        g_object_set(cs, "mode", GST_INTERPOLATION_MODE_LINEAR, nullptr);
        if (ges_track_element_set_control_source(GES_TRACK_ELEMENT(flou), cs, "sigma", "direct-absolute"))
            for (const auto &pt : pf) gst_timed_value_control_source_set(GST_TIMED_VALUE_CONTROL_SOURCE(cs), pt.first, pt.second);
        gst_object_unref(cs);
    }
}

// Les animations d'un titre (film 0.13), comme etatAnim() de Le Clap : p va de 0 (caché) à 1 (en place), e = 1 − (1 − p)³.
// a : la transparence ; dx, dy : le décalage ; s : l'échelle, autour du centre du bandeau ; l : la part des lettres.
struct EtatAnim { double a = 1, dx = 0, dy = 0, s = 1, l = 1; };

static bool animation_connue(const QString &g) {
    static const QStringList genres = { "aucune", "fondu", "gauche", "droite", "monte", "descend", "zoom", "rebond", "machine" };
    return genres.contains(g);
}

static EtatAnim etat_anim(const QString &type, double p, int W, int H) {
    const double e = 1 - std::pow(1 - p, 3);
    EtatAnim o;
    if (type.isEmpty() || type == "aucune" || p >= 1) return o;
    if (type == "fondu") o.a = p;
    else if (type == "gauche") { o.dx = -(1 - e) * W * 0.4; o.a = qMin(1.0, p * 2); }
    else if (type == "droite") { o.dx = (1 - e) * W * 0.4; o.a = qMin(1.0, p * 2); }
    else if (type == "monte") { o.dy = (1 - e) * H * 0.2; o.a = p; }
    else if (type == "descend") { o.dy = -(1 - e) * H * 0.2; o.a = p; }
    else if (type == "zoom") { o.s = 0.3 + 0.7 * e; o.a = p; }
    else if (type == "rebond") { const double q = p - 1; o.s = qMax(0.01, 1 + 2.70158 * q * q * q + 1.70158 * q * q); o.a = qMin(1.0, p * 3); }
    else if (type == "machine") o.l = p;
    return o;
}

// Le montage lu, confié à GES : une ligne de temps de `lignes` lignes (le petit côté), ses pistes, ses plans, leurs effets.
// Elle sert au rendu (preparer) comme à l'aperçu du film (grammaire 3.100) : ce que l'un rend, l'autre le montre.
static GESTimeline *monter_ligne(Rendu::Prive &p, int lignes) {
    const int petit = lignes & ~1, grand = (petit * 16 / 9) & ~1;
    const int largeur = p.vertical ? petit : grand, hauteur = p.vertical ? grand : petit;
    p.bilan.largeur = p.son_seul ? 0 : largeur;
    p.bilan.hauteur = p.son_seul ? 0 : hauteur;

    GESTimeline *tl = ges_timeline_new();
    if (!p.son_seul) {
        GESTrack *video = GES_TRACK(ges_video_track_new());
        GstCaps *c = gst_caps_new_simple("video/x-raw", "width", G_TYPE_INT, largeur, "height", G_TYPE_INT, hauteur,
                                         "framerate", GST_TYPE_FRACTION, p.num, p.den, nullptr);
        ges_track_set_restriction_caps(video, c);
        gst_caps_unref(c);
        ges_timeline_add_track(tl, video);
    }
    GESTrack *audio = GES_TRACK(ges_audio_track_new());
    GstCaps *ca = gst_caps_new_simple("audio/x-raw", "rate", G_TYPE_INT, 48000, "channels", G_TYPE_INT, 2, nullptr);
    ges_track_set_restriction_caps(audio, ca);
    gst_caps_unref(ca);
    ges_timeline_add_track(tl, audio);

    QList<GESLayer *> couches;
    for (const Piste &pi : p.pistes) {
        GESLayer *c = ges_timeline_append_layer(tl);
        if (pi.genre == "principale") ges_layer_set_auto_transition(c, TRUE);   // deux plans qui se chevauchent : un fondu
        couches << c;
    }
    const bool tempo = present("pitch");
    p.manques.clear();
    p.bilan.rendus = 0;
    p.bilan.refuses.clear();
    // film 0.12 : les plans que touche une transition de la piste principale ; chacun sait ce qui l'amène et l'emmène
    QVector<Anime> animes(p.plans.size());
    QVector<GESEffect *> flous(p.plans.size(), nullptr);
    for (int i = 0; i < p.plans.size(); i++) {
        const Plan &b = p.plans[i];
        if (b.transition <= 0 || b.precedent < 0 || p.son_seul) continue;
        animes[i].entrant = b.genre_transition;
        animes[i].t_entrant = p.temps(b.debut + b.transition) - p.temps(b.debut);
        animes[b.precedent].sortant = b.genre_transition;
        animes[b.precedent].t_sortant = animes[i].t_entrant;
    }
    for (const Plan &pl : p.plans) {
        const int ip = (int)(&pl - p.plans.constData());
        const Piste &pi = p.pistes[pl.piste];
        if (pl.duree <= 0) continue;
        if (pi.genre == "titres" && pi.cache) continue;   // la piste des titres cachée
        const GstClockTime debut = p.temps(pl.debut), duree = p.temps(pl.debut + pl.duree) - debut;
        GESClip *clip = nullptr;
        const QJsonObject &j = pl.j;
        // film 0.15 : les images clés, par réglage, rangées dans le temps ; un réglage inconnu se compte
        for (const QJsonValue &v : j.value("images_cles").toArray()) {
            const QJsonObject o = v.toObject();
            const QString pr = o.value("propriete").toString();
            static const QStringList connues = { "px", "py", "echelle", "opacite", "volume" };
            if (!connues.contains(pr) || !o.value("valeur").isDouble()) { p.noter("image clé d'un réglage inconnu"); continue; }
            Anime::Cle c;
            c.t = p.temps(entier(o, "image"));
            c.v = o.value("valeur").toDouble();
            c.adoucie = o.value("courbe").toString() == "adoucie";
            animes[ip].cles[pr] << c;
        }
        for (auto it = animes[ip].cles.begin(); it != animes[ip].cles.end(); ++it)
            std::stable_sort(it.value().begin(), it.value().end(), [](const Anime::Cle &x, const Anime::Cle &y) { return x.t < y.t; });
        if (pl.type == "media") {
            if (pl.media < 0) { p.bilan.refuses << pl.cle; continue; }
            const Media &m = p.medias[pl.media];
            const bool piste_son = pi.genre == "sons";
            if (p.son_seul && m.genre == "image") continue;
            GError *e = nullptr;
            const QByteArray uri = QUrl::fromLocalFile(m.chemin).toEncoded();
            GESUriClipAsset *a = ges_uri_clip_asset_request_sync(uri.constData(), &e);
            if (!a) {
                p.bilan.refuses << QString::fromUtf8("%1 (« %2 » : %3)").arg(pl.cle, m.nom, e ? QString::fromUtf8(e->message) : QString("?"));
                g_clear_error(&e);
                continue;
            }
            const bool image = ges_uri_clip_asset_is_image(a);
            const GstClockTime entree = image ? 0 : p.temps(pl.entree);
            const bool vite = !image && !piste_son && std::fabs(pl.vitesse - 1) > 1e-6;
            // un plan ralenti ou accéléré : posé d'abord sur l'étendue de son média, puis ramené à sa durée une fois
            // les effets de vitesse en place (GES borne la durée par ce que le média peut donner)
            const GstClockTime etendue = vite ? qMin(duree, p.temps(pl.entree + (pl.sortie - pl.entree)) - entree) : duree;
            clip = ges_layer_add_asset(couches[pl.piste], GES_ASSET(a), debut, entree, etendue,
                                       piste_son || p.son_seul ? GES_TRACK_TYPE_AUDIO : GES_TRACK_TYPE_UNKNOWN);
            // l'image d'origine, pour le cadre « remplir »
            int lm = 0, hm = 0;
            if (GstDiscovererInfo *info = ges_uri_clip_asset_get_info(a)) {
                GList *vs = gst_discoverer_info_get_video_streams(info);
                if (vs) {
                    lm = (int)gst_discoverer_video_info_get_width(GST_DISCOVERER_VIDEO_INFO(vs->data));
                    hm = (int)gst_discoverer_video_info_get_height(GST_DISCOVERER_VIDEO_INFO(vs->data));
                }
                gst_discoverer_stream_info_list_free(vs);
            }
            gst_object_unref(a);
            if (!clip) { p.bilan.refuses << pl.cle; continue; }
            // Les effets du son (chaineEffets de Le Clap), dans son ordre : la hauteur, en demi-tons, sans changer la durée ;
            // l'effet radio ; le gain ; l'écho.
            const QJsonObject afx = j.value("effets_son").toObject();
            const double demi = afx.value("hauteur").toDouble();
            const QByteArray hauteur_son = std::fabs(demi) > 0.05 ? " pitch=" + QByteArray::number(std::pow(2.0, demi / 12.0), 'f', 6) : QByteArray();
            bool hauteur_posee = false;
            if (vite) {
                const QByteArray v = QByteArray::number(pl.vitesse, 'f', 6);
                bool pose = true;
                if (!p.son_seul) pose = ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(("videorate rate=" + v).constData())));
                if (tempo) {
                    ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(("pitch tempo=" + v + hauteur_son).constData())));
                    hauteur_posee = true;
                }
                else ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "mute", TRUE, nullptr);
                if (!pose) p.noter("vitesse différente de 1");
                else {
                    ges_timeline_element_set_duration(GES_TIMELINE_ELEMENT(clip), duree);
                    if (!tempo) p.noter("son d'un plan ralenti ou accéléré (coupé : le greffon « pitch » manque)");
                }
            }
            if (!image && !afx.isEmpty()) {
                auto effet = [&](const QByteArray &ligne, const char *greffon, const char *quoi) {
                    if (!present(greffon) || !ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(ligne.constData()))))
                        p.manques[QString::fromUtf8("%1 (le greffon « %2 » manque)").arg(QString::fromUtf8(quoi), QString::fromLatin1(greffon))]++;
                };
                if (!hauteur_son.isEmpty() && !hauteur_posee) effet("pitch" + hauteur_son, "pitch", "hauteur du son");
                double ampli = std::pow(10.0, afx.value("gain").toDouble() / 20.0);
                if (afx.value("radio").toBool()) {
                    // un passe-bande à 1 700 Hz, Q 0,9 (ses coupures à −3 dB : 1 000 et 2 890 Hz), puis × 2,2
                    effet("audiochebband mode=band-pass lower-frequency=1000 upper-frequency=2890 poles=4", "audiochebband", "effet radio");
                    ampli *= 2.2;
                }
                if (std::fabs(ampli - 1) > 1e-6)
                    effet("audioamplify clipping-method=clip amplification=" + QByteArray::number(ampli, 'f', 6), "audioamplify", "gain du son");
                const double echo = afx.value("echo").toDouble();
                if (echo > 0) {
                    const double delai = qBound(0.03, afx.value("echo_secondes").isDouble() ? afx.value("echo_secondes").toDouble() : 0.3, 1.5);
                    effet("audioecho max-delay=2000000000 delay=" + QByteArray::number((qint64)(delai * 1e9))
                          + " intensity=" + QByteArray::number(qMin(1.0, 0.8 * echo), 'f', 4)
                          + " feedback=" + QByteArray::number(qMin(0.95, 0.2 + 0.45 * echo), 'f', 4), "audioecho", "écho");
                }
                if (afx.value("sat").toDouble() > 0) p.noter("distorsion du son (saturation)");
            }
            const bool muet = j.value("muet").toBool() || pi.muet;
            const double vol = muet ? 0 : (j.value("volume").isDouble() ? j.value("volume").toDouble() : 1) * pi.volume * p.gain;
            ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "volume", vol, nullptr);   // sans son : ignoré
            // les fondus du son : le volume monte de zéro, puis y redescend
            const qint64 fe = entier(j, "fondu_son_entree"), fs = entier(j, "fondu_son_sortie");
            if (!image && !muet && animes[ip].cles.contains("volume")) {
                // film 0.15 : le volume suit ses clés (elles remplacent celui du plan), multiplié par celui de la piste et
                // par les fondus du son ; des points aux clés, aux bornes des fondus, et 12 pas sur une pente adoucie
                const QList<Anime::Cle> &cv = animes[ip].cles["volume"];
                const double v = pl.vitesse;
                const GstClockTime de = qMin<GstClockTime>(p.temps(fe), duree / 2), ds = qMin<GstClockTime>(p.temps(fs), duree / 2);
                QList<GstClockTime> t;
                auto ajouter = [&](GstClockTime x) { if (x <= duree && !t.contains(x)) t << x; };
                ajouter(0); ajouter(duree); ajouter(de); ajouter(duree - ds);
                instants_cles(cv, ajouter);
                std::sort(t.begin(), t.end());
                QList<QPair<GstClockTime, double>> pv;
                for (GstClockTime x : t) {
                    double f = 1;
                    if (fe > 0 && de > 0 && x < de) f *= (double)x / de;
                    if (fs > 0 && ds > 0 && x > duree - ds) f *= (double)(duree - x) / ds;
                    pv << qMakePair(entree + (GstClockTime)(x * v), qMax(0.0, valeur_cle(cv, x, 1)) * pi.volume * p.gain * f);
                }
                rampe(clip, GES_TYPE_AUDIO_SOURCE, "volume", "direct-absolute", pv);
            } else if (!image && vol > 0 && (fe > 0 || fs > 0)) {
                const double v = pl.vitesse;
                const GstClockTime t0 = entree, t1 = entree + (GstClockTime)(duree * v);
                const GstClockTime de = qMin<GstClockTime>((GstClockTime)(p.temps(fe) * v), (t1 - t0) / 2);
                const GstClockTime ds = qMin<GstClockTime>((GstClockTime)(p.temps(fs) * v), (t1 - t0) / 2);
                rampe(clip, GES_TYPE_AUDIO_SOURCE, "volume", "direct-absolute",
                      { { t0, fe > 0 ? 0.0 : vol }, { t0 + de, vol }, { t1 - ds, vol }, { t1, fs > 0 ? 0.0 : vol } });
            }
            if (!p.son_seul && !piste_son) {
                // La place de l'image dans le film, comme Le Clap la dessine (dessinerBrut, puis la piste d'images) :
                // ajustée au film, ou le couvrant (« remplir ») ; puis le placement, autour du centre (zoom, décalage en
                // parts du film) ; puis, sur une piste d'images en incrustation, le tout réduit de « echelle » dans un
                // cadre centré en (px, py).
                const double k = j.value("echelle").isDouble() ? j.value("echelle").toDouble() : 1;
                // film 0.15 : une place animée par clés se calcule comme une incrustation, sur toute piste d'images
                const bool cles_place = animes[ip].cles.contains("px") || animes[ip].cles.contains("py") || animes[ip].cles.contains("echelle");
                const bool incruste = (pi.genre == "images" && k > 0 && k < 0.999) || cles_place;
                const bool remplir = j.value("cadre").toString() == "remplir";
                const QJsonObject tf = j.value("placement").toObject();
                const double zoom = tf.value("zoom").isDouble() && tf.value("zoom").toDouble() > 0 ? tf.value("zoom").toDouble() : 1;
                const double tx = tf.value("x").toDouble(), ty = tf.value("y").toDouble(), rot = tf.value("rot").toDouble();
                const bool place = std::fabs(zoom - 1) > 1e-6 || std::fabs(tx) > 1e-6 || std::fabs(ty) > 1e-6;
                if (lm > 0 && hm > 0 && (incruste || remplir || place)) {
                    const double e2 = remplir ? qMax((double)largeur / lm, (double)hauteur / hm) : qMin((double)largeur / lm, (double)hauteur / hm);
                    const double ech = incruste ? k : 1;
                    const double w = lm * e2 * zoom * ech, h = hm * e2 * zoom * ech;
                    const double cx = (incruste ? largeur * (j.value("px").isDouble() ? j.value("px").toDouble() : 0.5) : largeur / 2.0) + tx * largeur * ech;
                    const double cy = (incruste ? hauteur * (j.value("py").isDouble() ? j.value("py").toDouble() : 0.5) : hauteur / 2.0) + ty * hauteur * ech;
                    const int wi = qMax(2, ((int)std::lround(w) + 1) & ~1), hi = qMax(2, ((int)std::lround(h) + 1) & ~1);
                    ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "posx", (int)std::lround(cx - wi / 2.0),
                                                              "posy", (int)std::lround(cy - hi / 2.0), "width", wi, "height", hi, nullptr);
                    animes[ip].x = std::lround(cx - wi / 2.0); animes[ip].y = std::lround(cy - hi / 2.0);
                    animes[ip].w = wi; animes[ip].h = hi;
                    if (cles_place) {
                        Anime &an = animes[ip];
                        an.place_cles = true;
                        an.lb = lm * e2 * zoom; an.hb = hm * e2 * zoom;
                        an.tx = tx; an.ty = ty; an.k0 = ech;
                        an.px0 = j.value("px").isDouble() ? j.value("px").toDouble() : 0.5;
                        an.py0 = j.value("py").isDouble() ? j.value("py").toDouble() : 0.5;
                    }
                } else if (incruste) {
                    if (cles_place) p.noter("images clés de la place d'un média de taille inconnue");   // un média dont la taille est inconnue : le cadre de l'incrustation, sans plus
                    const int w = (int)std::lround(largeur * k), h = (int)std::lround(hauteur * k);
                    ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip),
                        "posx", (int)std::lround(largeur * (j.value("px").isDouble() ? j.value("px").toDouble() : 0.5) - w / 2.0),
                        "posy", (int)std::lround(hauteur * (j.value("py").isDouble() ? j.value("py").toDouble() : 0.5) - h / 2.0),
                        "width", w, "height", h, nullptr);
                    if (place) p.noter("placement d'un média de taille inconnue");
                } else if (place) p.noter("placement d'un média de taille inconnue");
                else if (lm > 0 && hm > 0) {   // film 0.12 : sans placement, l'image ajustée au film, centrée
                    const double e2 = qMin((double)largeur / lm, (double)hauteur / hm);
                    animes[ip].w = std::lround(lm * e2); animes[ip].h = std::lround(hm * e2);
                    animes[ip].x = std::lround((largeur - animes[ip].w) / 2.0); animes[ip].y = std::lround((hauteur - animes[ip].h) / 2.0);
                }
                // film 0.14 : le zoom lent d'une image (« zoom ») et le zoom sur un point, par images clés (animer)
                if (animes[ip].w > 0) {
                    const double e3 = zoom * (incruste ? k : 1);
                    if (image && j.value("zoom").toBool()) {
                        animes[ip].kb = true;
                        const int sens = !pl.cle.isEmpty() && (pl.cle.at(0).unicode() % 2) ? 1 : -1;   // c.id.charCodeAt(0) % 2
                        animes[ip].kb_dx = sens * 0.03 * largeur * e3;
                        animes[ip].kb_dy = -0.02 * hauteur * e3;
                    }
                    const QJsonObject zp = j.value("zoom_point").toObject();
                    if (zp.value("actif").toBool()) {
                        animes[ip].zp = true;
                        animes[ip].zp_z = zp.value("z").isDouble() ? zp.value("z").toDouble() : 2;
                        animes[ip].zp_x = zp.value("x").isDouble() ? zp.value("x").toDouble() : 0.5;
                        animes[ip].zp_y = zp.value("y").isDouble() ? zp.value("y").toDouble() : 0.5;
                        animes[ip].zp_debut = p.temps(entier(zp, "debut"));
                        animes[ip].zp_monte = zp.contains("montee") ? p.temps(entier(zp, "montee")) : (GstClockTime)(0.8 * GST_SECOND);   // Le Clap : 0,8 s sans elle
                        animes[ip].zp_tient = zp.contains("tenue") ? p.temps(entier(zp, "tenue")) : 2 * GST_SECOND;
                        animes[ip].zp_retour = zp.value("retour").toBool();
                    }
                }
                // le flou d'une transition (film 0.12) : un gaussianblur de plus, piloté dans le temps
                if (animes[ip].entrant == "flou" || animes[ip].sortant == "flou") {
                    GESEffect *f = present("gaussianblur") ? ges_effect_new("gaussianblur sigma=0") : nullptr;
                    if (f && ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(f))) flous[ip] = f;
                    else p.noter("flou d'une transition (le greffon « gaussianblur » manque)");
                }
                // la rotation, en degrés, dans le sens des aiguilles : l'image tourne dans son cadre (ses coins y sont coupés)
                if (std::fabs(rot) > 1e-6) {
                    const QByteArray angle = QByteArray::number(-rot * M_PI / 180.0, 'f', 6);   // « rotate » tourne dans l'autre sens
                    if (!present("rotate") || !ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(("rotate angle=" + angle).constData()))))
                        p.noter("rotation (le greffon « rotate » manque)");
                }
                // La retouche (cssEffets de Le Clap) : le filtre, puis brightness(1 + lum), contrast(1 + con),
                // saturate(1 + sat). Chacune est une droite sur la lumière (gain, décalage) et un facteur sur la couleur :
                // elles se composent en un seul « videobalance ». Le flou : blur(flou × 24 points pour 1280 de large).
                if (j.contains("retouche")) {
                    const QJsonObject fx = j.value("retouche").toObject();
                    double ga = 1, de = 0, co = 1;   // lumière : y × ga + de (de 0 à 1) ; couleur : × co
                    auto lumiere = [&](double b) { ga *= b; de *= b; co *= b; };
                    auto contraste = [&](double c) { ga *= c; de = de * c + 0.5 * (1 - c); co *= c; };
                    auto saturation = [&](double x) { co *= x; };
                    const QString filtre = fx.value("filtre").toString("aucun");
                    double sepia = 0, vignette = 0;   // film 0.14 : rendus par le voile (grymvoile)
                    QStringList voiles;
                    if (filtre == "chaud") { sepia = 0.22; voiles << "255,150,60,0.10"; saturation(1.2); }
                    else if (filtre == "froid") { voiles << "70,140,255,0.14"; saturation(0.92); lumiere(1.03); }
                    else if (filtre == "vif") { saturation(1.6); contraste(1.12); }
                    else if (filtre == "delave") { saturation(0.55); contraste(0.88); lumiere(1.08); }
                    else if (filtre == "sepia") { sepia = 0.85; contraste(1.05); }
                    else if (filtre == "nb") { saturation(0); contraste(1.12); }
                    else if (filtre == "drame") { contraste(1.45); saturation(0.75); lumiere(0.9); }
                    else if (filtre == "nuit") { voiles << "40,70,180,0.22"; lumiere(0.62); saturation(0.55); contraste(1.15); }
                    else if (filtre == "ancien") { sepia = 0.55; vignette = 0.55; contraste(1.25); lumiere(0.95); saturation(0.8); }
                    else if (filtre == "reve") { voiles << "255,170,230,0.12"; saturation(1.25); lumiere(1.1); contraste(0.92); }
                    else if (filtre != "aucun" && !filtre.isEmpty()) p.noter("filtre inconnu");
                    if (fx.value("lum").toDouble() != 0) lumiere(1 + fx.value("lum").toDouble());
                    if (fx.value("con").toDouble() != 0) contraste(1 + fx.value("con").toDouble());
                    if (fx.value("sat").toDouble() != 0) saturation(qMax(0.0, 1 + fx.value("sat").toDouble()));
                    if (std::fabs(ga - 1) > 1e-6 || std::fabs(de) > 1e-6 || std::fabs(co - 1) > 1e-6) {
                        // videobalance : y' = 16 + (y − 16) × contrast + brightness × 255, sur une lumière de 16 à 235
                        const QByteArray r = "videobalance contrast=" + QByteArray::number(qBound(0.0, ga, 2.0), 'f', 4)
                                             + " brightness=" + QByteArray::number(qBound(-1.0, de * 219.0 / 255.0, 1.0), 'f', 4)
                                             + " saturation=" + QByteArray::number(qBound(0.0, co, 2.0), 'f', 4);
                        if (!present("videobalance") || !ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(r.constData()))))
                            p.noter("retouche de la lumière et de la couleur (le greffon « videobalance » manque)");
                    }
                    const double flou = fx.value("flou").toDouble() * 24.0 * largeur / 1280.0;
                    if (flou > 0.05) {
                        const QByteArray r = "gaussianblur sigma=" + QByteArray::number(qMin(20.0, flou), 'f', 3);
                        if (!present("gaussianblur") || !ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(r.constData()))))
                            p.noter("flou (le greffon « gaussianblur » manque)");
                    }
                    // film 0.14 : le reste de dessinerExtrait, par le voile, après la lumière, la couleur et le flou. Le sépia
                    // y vient aussi : chez Le Clap, avant eux (quelques niveaux d'écart). La température : un voile orangé
                    // ou bleuté de |temp| × 0,24. La mosaïque : des carreaux de (4 + m × 44) points pour 1280 de large,
                    // comptés sur l'image placée. La vignette : la plus forte, du réglage ou du filtre.
                    const double temp = fx.value("temp").toDouble(), mosaique = fx.value("mosaique").toDouble();
                    if (temp > 0) voiles << QString("255,140,40,%1").arg(temp * 0.24, 0, 'f', 4);
                    else if (temp < 0) voiles << QString("60,130,255,%1").arg(-temp * 0.24, 0, 'f', 4);
                    vignette = qMax(vignette, fx.value("vignette").toDouble());
                    double carreau = 0;
                    if (mosaique > 0) {
                        const double cote = qMax(2.0, std::round((4 + mosaique * 44) * largeur / 1280.0));
                        carreau = cote / qMax(1.0, animes[ip].w > 0 ? animes[ip].w : (double)largeur);
                    }
                    if (sepia > 0 || !voiles.isEmpty() || vignette > 0 || carreau > 0) {
                        const QByteArray r = "videoconvert ! grymvoile sepia=" + QByteArray::number(sepia, 'f', 4) + " voiles=\""
                                             + voiles.join(';').toUtf8() + "\" vignette=" + QByteArray::number(qBound(0.0, vignette, 1.0), 'f', 4)
                                             + " mosaique=" + QByteArray::number(qBound(0.0, carreau, 1.0), 'f', 6) + " ! videoconvert";
                        if (!ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(r.constData()))))
                            p.noter("voile, vignette ou mosaïque");
                    }
                }
            }
            // Le fond vert (detourer de Le Clap) : en couleur (Cb, Cr), tout ce qui est à moins de t0 = 8 + tolérance × 110
            // de la clé disparaît, puis l'image revient peu à peu jusqu'à t1 = t0 + 4 + douceur × 70. Le greffon « alpha »
            // efface de même dans un rayon (noise-level, 64 au plus), mais adoucit par un angle autour de la teinte de la
            // clé, pas par une distance : la douceur est approchée, et le reflet vert des bords (débordement) reste.
            if (!p.son_seul && !piste_son && j.value("incrustation").toObject().value("actif").toBool()) {
                const QJsonObject ck = j.value("incrustation").toObject();
                const guint32 cle = couleur(ck.value("couleur").toString(), 0xFF00B140u);
                const int kr = (cle >> 16) & 255, kg = (cle >> 8) & 255, kb = cle & 255;
                const double cb = -0.1687 * kr - 0.3313 * kg + 0.5 * kb, cr = 0.5 * kr - 0.4187 * kg - 0.0813 * kb;
                const double t0 = 8 + (ck.value("tolerance").isDouble() ? ck.value("tolerance").toDouble() : 0.35) * 110;
                const double t1 = t0 + 4 + (ck.value("douceur").isDouble() ? ck.value("douceur").toDouble() : 0.3) * 70;
                const double angle = qBound(1.0, std::atan2(t1, qMax(1.0, std::hypot(cb, cr))) * 180.0 / M_PI, 89.0);
                const QByteArray r = "alpha method=custom target-r=" + QByteArray::number(kr) + " target-g=" + QByteArray::number(kg)
                                     + " target-b=" + QByteArray::number(kb) + " angle=" + QByteArray::number(angle, 'f', 2)
                                     + " noise-level=" + QByteArray::number(qMin(64.0, t0), 'f', 2);
                if (!present("alpha") || !ges_container_add(GES_CONTAINER(clip), GES_TIMELINE_ELEMENT(ges_effect_new(r.constData()))))
                    p.noter("fond vert (le greffon « alpha » manque)");
                else if (ck.value("debordement").toDouble() > 0) p.noter("reflet vert des bords (débordement)");
            }
            if (image && j.value("zoom").toBool() && animes[ip].w <= 0) p.noter("zoom lent d'une image de taille inconnue");
        } else {
            if (p.son_seul) continue;
            // un carton couvre l'image ; un titre se pose dessus, sans fond
            const bool carton = pl.type == "carton";
            const QJsonObject c = carton ? j.value("carton").toObject() : j;
            const QString sous = c.value("sous").toString();
            const QString ecrit = sous.isEmpty() ? c.value("texte").toString() : c.value("texte").toString() + "\n" + sous;
            const double taille = c.value("taille").isDouble() && c.value("taille").toDouble() > 0 ? c.value("taille").toDouble() : 1;
            const int corps = qMax(8, (int)std::lround(qMin(largeur, hauteur) * (carton ? 0.09 : 0.06) * taille));
            bool dessine = false;
            // Un titre se dessine comme dans Le Clap, dès que Qt peut écrire (une application à écran, même invisible) :
            // son image, transparente, se pose comme une image fixe. Sinon, le titre de GES, à la taille approchée.
            if (carton && qobject_cast<QGuiApplication *>(QCoreApplication::instance()) && dossier_des_titres().isValid()) {
                // film 0.14 : le carton dessiné comme Le Clap le dessine, motif compris, posé comme une image fixe
                const QByteArray empreinte = QCryptographicHash::hash("carton|" + QJsonDocument(c).toJson(QJsonDocument::Compact) + '|'
                                                                      + QByteArray::number(largeur) + 'x' + QByteArray::number(hauteur),
                                                                      QCryptographicHash::Sha1).toHex();
                const QString png = dossier_des_titres().filePath(QString("carton-%1.png").arg(QString::fromLatin1(empreinte)));
                GError *e = nullptr;
                const bool pret = QFileInfo(png).isFile() || dessiner_carton(c, largeur, hauteur).save(png, "PNG");
                GESUriClipAsset *a = pret ? ges_uri_clip_asset_request_sync(QUrl::fromLocalFile(png).toEncoded().constData(), &e) : nullptr;
                g_clear_error(&e);
                if (a) {
                    clip = ges_layer_add_asset(couches[pl.piste], GES_ASSET(a), debut, 0, duree, GES_TRACK_TYPE_VIDEO);
                    gst_object_unref(a);
                }
                if (clip) {
                    dessine = true;
                    animes[ip].x = 0; animes[ip].y = 0; animes[ip].w = largeur; animes[ip].h = hauteur;
                }
            }
            if (!carton && qobject_cast<QGuiApplication *>(QCoreApplication::instance()) && dossier_des_titres().isValid()) {
                // nommé d'après ce qui le dessine : le même titre à la même taille garde son fichier, que GES ne remesure pas
                // l'image du titre, ou celle de ses `lettres` premières lettres (la machine à écrire)
                auto poser = [&](int lettres, GstClockTime t0, GstClockTime dt) -> GESClip * {
                    const QByteArray empreinte = QCryptographicHash::hash(QJsonDocument(c).toJson(QJsonDocument::Compact) + '|' + QByteArray::number(largeur)
                                                                          + 'x' + QByteArray::number(hauteur) + '|' + QByteArray::number(lettres),
                                                                          QCryptographicHash::Sha1).toHex();
                    const QString png = dossier_des_titres().filePath(QString("titre-%1.png").arg(QString::fromLatin1(empreinte)));
                    GError *e = nullptr;
                    bool pret = QFileInfo(png).isFile();
                    if (!pret) {
                        pret = dessiner_titre(c, largeur, hauteur, lettres).save(png, "PNG");
                        nb_titres_dessines++;
                    }
                    GESUriClipAsset *a = pret
                                         ? ges_uri_clip_asset_request_sync(QUrl::fromLocalFile(png).toEncoded().constData(), &e) : nullptr;
                    g_clear_error(&e);
                    GESClip *pose = nullptr;
                    if (a) {
                        pose = ges_layer_add_asset(couches[pl.piste], GES_ASSET(a), t0, 0, dt, GES_TRACK_TYPE_VIDEO);
                        gst_object_unref(a);
                    }
                    return pose;
                };
                if (!c.contains("animation_entree")) clip = poser(-1, debut, duree);
                else {
                    // film 0.13 : animé comme dessinerTitre() de Le Clap ; l'animation dure d (0,6 s sans durée, au moins
                    // 0,05 s, au plus la moitié du titre), à l'entrée et à la sortie. Chaque image du titre a son état ;
                    // la machine à écrire pose une image par nombre de lettres, les autres se font par images clés (la
                    // transparence, la place et la taille de l'image, grande comme le film).
                    const QString ae = c.value("animation_entree").toString(), as = c.value("animation_sortie").toString();
                    for (const QString &g : { ae, as })
                        if (!g.isEmpty() && !animation_connue(g)) p.noter(QString::fromUtf8("animation de titre « %1 »").arg(g).toUtf8().constData());
                    QPointF centre;
                    int total = 0;
                    dessiner_titre(c, largeur, hauteur, -1, &centre, &total);
                    const double dur = (double)duree / GST_SECOND;
                    const qint64 da = entier(c, "duree_animation");
                    const double d = qMax(0.05, qMin(da > 0 ? (double)p.temps(da) / GST_SECOND : 0.6, dur / 2));
                    const qint64 n = qMax<qint64>(1, pl.duree);
                    QVector<EtatAnim> etats(n + 1);
                    QVector<int> lettres(n + 1);
                    bool bouge = false, efface = false;
                    for (qint64 f = 0; f <= n; f++) {
                        const double tl = (double)(p.temps(pl.debut + f) - debut) / GST_SECOND;
                        const EtatAnim E = etat_anim(ae, qBound(0.0, tl / d, 1.0), largeur, hauteur);
                        const EtatAnim S = etat_anim(as, qBound(0.0, (dur - tl) / d, 1.0), largeur, hauteur);
                        EtatAnim &o = etats[f];
                        o.dx = E.dx + S.dx; o.dy = E.dy + S.dy; o.s = E.s * S.s; o.l = qMin(E.l, S.l); o.a = E.a * S.a;
                        lettres[f] = o.l < 1 ? (int)std::floor(total * o.l) : -1;
                        bouge = bouge || o.dx != 0 || o.dy != 0 || o.s != 1;
                        efface = efface || o.a < 1;
                    }
                    for (qint64 f0 = 0; f0 < n;) {   // une image par suite d'images au même nombre de lettres
                        qint64 f1 = f0 + 1;
                        while (f1 < n && lettres[f1] == lettres[f0]) f1++;
                        const GstClockTime t0 = p.temps(pl.debut + f0), t1 = f1 >= n ? debut + duree : p.temps(pl.debut + f1);
                        GESClip *morceau = poser(lettres[f0], t0, t1 - t0);
                        if (!morceau) { clip = nullptr; break; }
                        if (!clip) clip = morceau;
                        const GstClockTime entree = ges_timeline_element_get_inpoint(GES_TIMELINE_ELEMENT(morceau));
                        QList<QPair<GstClockTime, double>> pa, px, py, pw, ph;
                        for (qint64 f = f0; f <= f1; f++) {
                            const GstClockTime t = f >= n ? debut + duree : p.temps(pl.debut + f);
                            const GstClockTime m = entree + (t - t0);
                            const EtatAnim &o = etats[f];
                            pa << qMakePair(m, qBound(0.0, o.a, 1.0));
                            px << qMakePair(m, std::round(centre.x() * (1 - o.s) + o.dx));
                            py << qMakePair(m, std::round(centre.y() * (1 - o.s) + o.dy));
                            pw << qMakePair(m, (double)qMax(2, ((int)std::lround(largeur * o.s) + 1) & ~1));   // paires (ProRes)
                            ph << qMakePair(m, (double)qMax(2, ((int)std::lround(hauteur * o.s) + 1) & ~1));
                        }
                        if (efface) rampe(morceau, GES_TYPE_VIDEO_SOURCE, "alpha", "direct", pa);
                        if (bouge) {
                            rampe(morceau, GES_TYPE_VIDEO_SOURCE, "posx", "direct-absolute", px);
                            rampe(morceau, GES_TYPE_VIDEO_SOURCE, "posy", "direct-absolute", py);
                            rampe(morceau, GES_TYPE_VIDEO_SOURCE, "width", "direct-absolute", pw);
                            rampe(morceau, GES_TYPE_VIDEO_SOURCE, "height", "direct-absolute", ph);
                        }
                        f0 = f1;
                    }
                }
                if (clip) dessine = true;
            }
            if (!dessine) {
            clip = GES_CLIP(ges_title_clip_new());
            ges_timeline_element_set_start(GES_TIMELINE_ELEMENT(clip), debut);
            ges_timeline_element_set_duration(GES_TIMELINE_ELEMENT(clip), duree);
            if (!ges_layer_add_clip(couches[pl.piste], clip)) { p.bilan.refuses << pl.cle; continue; }
            ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "text", ecrit.toUtf8().constData(),
                "color", couleur(c.value("encre").toString(), 0xFFFFFFFFu),
                "font-desc", QString("Sans Bold %1px").arg(corps).toUtf8().constData(),
                "background", carton ? couleur(c.value("fond").toString(), 0xFF000000u) : 0x00000000u, nullptr);
            if (!carton) {
                const QString pos = c.value("position").toString();
                if (pos == "haut") ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "valignment", GES_TEXT_VALIGN_TOP, nullptr);
                else if (pos == "centre" || pos == "milieu") ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "valignment", GES_TEXT_VALIGN_CENTER, nullptr);
                else ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "valignment", GES_TEXT_VALIGN_BOTTOM, nullptr);
                if (c.value("bandeau").toBool()) p.noter("bandeau d'un titre");
                if (!c.value("animation_entree").toString().isEmpty() || !c.value("animation_sortie").toString().isEmpty()) p.noter("animation de titre");
            } else {
                ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(clip), "valignment", GES_TEXT_VALIGN_CENTER, nullptr);
                if (!c.value("motif").toString().isEmpty() && c.value("motif").toString() != "uni") p.noter("motif d'un carton");
            }
            }
        }
        if (!clip) continue;
        p.bilan.rendus++;
        // le noir : l'image s'ouvre de la transparence, ou s'y ferme ; le fondu d'un titre fait les deux
        if (!p.son_seul && p.pistes[pl.piste].genre != "sons") {
            qint64 ne = entier(j, "fondu_noir_entree"), ns = entier(j, "fondu_noir_sortie");
            if (pl.type == "titre") ne = ns = j.contains("animation_entree") ? 0 : entier(j, "fondu");   // animé : Le Clap ignore le fondu
            const double v = pl.type == "media" ? pl.vitesse : 1;
            Anime &an = animes[ip];
            an.clip = clip;
            an.duree = duree;
            an.entree = ges_timeline_element_get_inpoint(GES_TIMELINE_ELEMENT(clip));
            an.vitesse = v;
            if (ne > 0 || ns > 0) {
                const GstClockTime t0 = an.entree, t1 = t0 + (GstClockTime)(duree * v);
                const GstClockTime de = qMin<GstClockTime>((GstClockTime)(p.temps(ne) * v), (t1 - t0) / 2);
                const GstClockTime ds = qMin<GstClockTime>((GstClockTime)(p.temps(ns) * v), (t1 - t0) / 2);
                if (an.entrant.isEmpty() && an.sortant.isEmpty() && !an.cles.contains("opacite"))
                    rampe(clip, GES_TYPE_VIDEO_SOURCE, "alpha", "direct",
                          { { t0, ne > 0 ? 0.0 : 1.0 }, { t0 + de, 1.0 }, { t1 - ds, 1.0 }, { t1, ns > 0 ? 0.0 : 1.0 } });
                else {   // une transition ou l'opacité animée le touche : le noir se mêle à leurs images clés (animer)
                    an.noir_entree = ne; an.noir_sortie = ns;
                    an.de = (GstClockTime)(de / v); an.ds = (GstClockTime)(ds / v);
                }
            }
        }
        // ce que le moteur ne rend pas encore se compte, pour le dire
        auto actif = [&](const char *groupe) { return j.value(QLatin1String(groupe)).toObject().value("actif").toBool(); };
        if (actif("zoom_point") && !animes[ip].zp) p.noter("zoom sur un point d'un média de taille inconnue");
        if (pl.transition > 0 && !genre_connu(pl.genre_transition))
            p.noter(QString::fromUtf8("transition « %1 » (rendue en fondu enchaîné)").arg(pl.genre_transition).toUtf8().constData());
    }
    // film 0.12 : le genre de chaque transition, puis les images clés des plans qu'elles touchent
    for (int i = 0; i < p.plans.size(); i++) {
        const Plan &b = p.plans[i];
        if (b.transition <= 0 || b.precedent < 0 || p.son_seul || !animes[i].clip || !animes[b.precedent].clip) continue;
        const QString &g = b.genre_transition;
        const GstClockTime debut = p.temps(b.debut);
        GESVideoStandardTransitionType type = GES_VIDEO_STANDARD_TRANSITION_TYPE_FADE_IN;
        if (g == "balayage") type = GES_VIDEO_STANDARD_TRANSITION_TYPE_BAR_WIPE_LR;
        else if (g == "volet") type = GES_VIDEO_STANDARD_TRANSITION_TYPE_BAR_WIPE_TB;
        else if (g == "iris") type = GES_VIDEO_STANDARD_TRANSITION_TYPE_IRIS_RECT;
        else if (g == "glisser" || g == "pousser") type = GES_VIDEO_STANDARD_TRANSITION_TYPE_BAR_WIPE_LR;
        GList *cl = ges_layer_get_clips(couches[b.piste]);
        for (GList *x = cl; x; x = x->next) {
            if (!GES_IS_TRANSITION_CLIP(x->data) || ges_timeline_element_get_start(GES_TIMELINE_ELEMENT(x->data)) != debut) continue;
            g_object_set(x->data, "vtype", type, nullptr);
            if (GESTrackElement *te = ges_clip_find_track_element(GES_CLIP(x->data), nullptr, GES_TYPE_VIDEO_TRANSITION)) {
                // un bord net, comme le découpage de Le Clap. Le volet découpe le plan qui entre dans son propre cadre :
                // pour le glissement et la poussée, décalé de (1 − k) × W et découvert sur k × W depuis sa gauche, il se
                // montre tout entier là où il arrive (vu le 6 décembre 2026 ; inversé, il ne se montrait plus du tout)
                ges_video_transition_set_border(GES_VIDEO_TRANSITION(te), 0);
                gst_object_unref(te);
            }
        }
        g_list_free_full(cl, gst_object_unref);
        if ((g == "glisser" || g == "pousser" || g == "zoom") && (animes[i].w <= 0 || (g == "pousser" && animes[b.precedent].w <= 0)))
            p.noter(QString::fromUtf8("transition « %1 » sur un média de taille inconnue").arg(g).toUtf8().constData());
    }
    for (int i = 0; i < p.plans.size(); i++)
        if (!animes[i].entrant.isEmpty() || !animes[i].sortant.isEmpty() || animes[i].kb || animes[i].zp || animes[i].place_cles
            || animes[i].cles.contains("opacite"))
            animer(animes[i], largeur, hauteur, flous[i]);
    ges_timeline_commit_sync(tl);
    p.duree = ges_timeline_get_duration(tl);
    p.bilan.pas_rendus.clear();
    for (auto it = p.manques.begin(); it != p.manques.end(); ++it)
        p.bilan.pas_rendus << QString::fromUtf8("%1 (%2 plan%3)").arg(it.key()).arg(it.value()).arg(it.value() > 1 ? "s" : "");

    return tl;
}

bool Rendu::preparer(const QString &sortie, const Reglages &r, QString *erreur) {
    initialiser();
    Prive &p = *p_;
    const Format *f = format_nomme(r.format);
    if (!f) { *erreur = QString::fromUtf8("Format de sortie inconnu : « %1 ».").arg(r.format); return false; }
    if (!possible(*f)) {
        *erreur = QString::fromUtf8("Le format « %1 » demande un encodeur que cet ordinateur n'a pas. Les formats possibles ici : %2.")
                      .arg(r.format, formats_possibles().join(", "));
        return false;
    }
    if (!p.bilan.medias_a_relier.isEmpty()) {
        *erreur = QString::fromUtf8("Des médias sont à relier, leur fichier manque : %1.").arg(p.bilan.medias_a_relier.join(", "));
        return false;
    }
    if (p.bilan.images <= 0) { *erreur = QString::fromUtf8("Le montage est vide : il n'y a rien à rendre."); return false; }
    p.son_seul = f->image == nullptr;
    const char *enc = p.son_seul ? nullptr : encodeur_images(*f, r.logiciel);
    if (!p.son_seul && !enc) {
        *erreur = QString::fromUtf8("Le format « %1 » n'a pas d'encodeur logiciel sur cet ordinateur.").arg(r.format);
        return false;
    }
    p.bilan.encodeur = enc ? QString::fromUtf8(enc) : QString();
    p.gain = std::pow(10.0, r.gain_db / 20.0);   // film 0.16
    GESTimeline *tl = monter_ligne(p, r.hauteur);

    p.tuyau = ges_pipeline_new();
    ges_pipeline_set_timeline(p.tuyau, tl);
    if (sortie.isEmpty()) return true;   // vérifier seulement

    // le fichier : l'extension du format, et jamais par-dessus un fichier qui existe
    QFileInfo voulu(sortie);
    const QString ext = QString::fromUtf8(f->extension);
    static const QStringList connues = { "mp4", "mov", "webm", "mkv", "wav", "mp3", "flac", "m4v" };
    QString tronc = voulu.absolutePath() + "/" + (connues.contains(voulu.suffix().toLower()) ? voulu.completeBaseName() : voulu.fileName());
    if (!QDir().mkpath(voulu.absolutePath())) { *erreur = QString::fromUtf8("Le dossier « %1 » ne se crée pas.").arg(voulu.absolutePath()); return false; }
    QString fichier = tronc + "." + ext;
    for (int n = 2; QFileInfo::exists(fichier) || QFileInfo::exists(fichier + ".partiel"); n++) fichier = QString("%1 (%2).%3").arg(tronc).arg(n).arg(ext);
    p.fichier = fichier;
    p.partiel = fichier + ".partiel";
    p.bilan.fichier = fichier;

    GstEncodingProfile *profil = nullptr;
    auto caps = [](const char *t) { return gst_caps_from_string(t); };
    GstEncodingProfile *son = GST_ENCODING_PROFILE(gst_encoding_audio_profile_new(caps(f->son), nullptr, nullptr, 0));
    if (f->conteneur) {
        GstEncodingContainerProfile *c = gst_encoding_container_profile_new("film", nullptr, caps(f->conteneur), nullptr);
        if (f->image) {
            GstEncodingVideoProfile *v = gst_encoding_video_profile_new(caps(f->image), nullptr, nullptr, 0);
            gst_encoding_profile_set_preset_name(GST_ENCODING_PROFILE(v), enc);
            if (GstStructure *s = proprietes_encodeur(enc, debit_kbit(*f, r, p.num, p.den), p.num, p.den))
                gst_encoding_profile_set_element_properties(GST_ENCODING_PROFILE(v), s);
            gst_encoding_container_profile_add_profile(c, GST_ENCODING_PROFILE(v));
        }
        gst_encoding_container_profile_add_profile(c, son);
        profil = GST_ENCODING_PROFILE(c);
    } else
        profil = son;
    const QByteArray uri = QUrl::fromLocalFile(p.partiel).toEncoded();
    const bool pret = ges_pipeline_set_render_settings(p.tuyau, uri.constData(), profil) && ges_pipeline_set_mode(p.tuyau, GES_PIPELINE_MODE_RENDER);
    gst_encoding_profile_unref(profil);
    if (!pret) {
        *erreur = QString::fromUtf8("Le rendu en « %1 » ne se prépare pas sur cet ordinateur.").arg(r.format);
        p.fermer();
        return false;
    }
    return true;
}

void *Rendu::monter(int lignes) {
    initialiser();
    p_->son_seul = false;
    p_->manques.clear();
    p_->bilan.rendus = 0;
    p_->bilan.refuses.clear();
    return monter_ligne(*p_, lignes);
}

int Rendu::cadence_num() const { return p_->num; }
int Rendu::cadence_den() const { return p_->den; }

bool Rendu::demarrer(QString *erreur) {
    Prive &p = *p_;
    if (!p.tuyau || p.partiel.isEmpty()) { *erreur = QString::fromUtf8("Le rendu n'est pas préparé."); return false; }
    if (gst_element_set_state(GST_ELEMENT(p.tuyau), GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        // la raison est sur le bus
        avancer(0);
        *erreur = p.erreur.isEmpty() ? QString::fromUtf8("Le rendu ne démarre pas.") : p.erreur;
        arreter();
        return false;
    }
    return true;
}

Rendu::Etat Rendu::avancer(int attente_ms) {
    Prive &p = *p_;
    if (!p.tuyau) return p.erreur.isEmpty() ? FINI : ERREUR;
    GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(p.tuyau));
    GstMessage *m = gst_bus_timed_pop_filtered(bus, (GstClockTime)attente_ms * GST_MSECOND, (GstMessageType)(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
    gst_object_unref(bus);
    if (!m) return EN_COURS;
    Etat etat = EN_COURS;
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS) {
        p.fermer();
        if (QFile::rename(p.partiel, p.fichier)) etat = FINI;
        else { p.erreur = QString::fromUtf8("Le film est rendu, mais « %1 » ne prend pas son nom.").arg(p.partiel); etat = ERREUR; }
    } else {
        GError *e = nullptr;
        gchar *detail = nullptr;
        gst_message_parse_error(m, &e, &detail);
        p.erreur = QString::fromUtf8("GStreamer s'arrête : %1").arg(e ? QString::fromUtf8(e->message) : QString("?"));
        if (detail) p.erreur += QString::fromUtf8("\n") + QString::fromUtf8(detail);
        g_clear_error(&e);
        g_free(detail);
        p.fermer();
        QFile::remove(p.partiel);
        etat = ERREUR;
    }
    gst_message_unref(m);
    return etat;
}

double Rendu::part() const {
    const Prive &p = *p_;
    gint64 pos = 0;
    if (!p.tuyau || p.duree == 0 || !gst_element_query_position(GST_ELEMENT(p.tuyau), GST_FORMAT_TIME, &pos)) return 0;
    return qBound(0.0, (double)pos / (double)p.duree, 1.0);
}

void Rendu::arreter() {
    Prive &p = *p_;
    p.fermer();
    if (!p.partiel.isEmpty()) QFile::remove(p.partiel);
}

}   // namespace Film
