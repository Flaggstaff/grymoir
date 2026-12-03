// GrymoiR : où GStreamer trouve ses greffons quand l'application les embarque (chantier 9 ; docs/film.md, § 6).
// Sous Windows, l'installateur pose les greffons dans « lib/gstreamer-1.0 » à côté de l'exécutable : sans ces variables,
// GStreamer les chercherait dans une installation du système qui n'existe pas. Ailleurs (Linux, macOS de développement),
// le dossier n'existe pas et rien ne change : GStreamer du système sert. À appeler avant gst_init.
#ifndef GRYMOIR_GST_ENVIRONNEMENT_H
#define GRYMOIR_GST_ENVIRONNEMENT_H

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

inline void gst_environnement_embarque() {
    const QString ici = QCoreApplication::applicationDirPath();
    const QString greffons = ici + "/lib/gstreamer-1.0";
    if (!QFileInfo(greffons).isDir()) return;
    qputenv("GST_PLUGIN_SYSTEM_PATH_1_0", QDir::toNativeSeparators(greffons).toUtf8());
    qputenv("GST_PLUGIN_PATH_1_0", QByteArray());
    for (const char *nom : { "gst-plugin-scanner.exe", "gst-plugin-scanner" }) {
        const QString analyseur = ici + "/" + nom;
        if (QFileInfo(analyseur).isFile()) { qputenv("GST_PLUGIN_SCANNER_1_0", QDir::toNativeSeparators(analyseur).toUtf8()); break; }
    }
    // le registre des greffons : dans les données de l'utilisateur, jamais dans le dossier du programme (non modifiable)
    const QString donnees = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/GrymoiR";
    QDir().mkpath(donnees);
    qputenv("GST_REGISTRY_1_0", QDir::toNativeSeparators(donnees + "/gstreamer-registre.bin").toUtf8());
}

#endif
