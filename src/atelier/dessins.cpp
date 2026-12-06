// Le dessin des plans d'une ligne de temps : voir dessins.h
#include "dessins.h"
#include "vue_ecran.h"   // outil_livre

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

Dessins &Dessins::commun() {
    // parenté à l'application : le calcul en cours s'arrête avec elle
    static Dessins *d = new Dessins(QCoreApplication::instance());
    return *d;
}

Dessins::Dessins(QObject *parent) : QObject(parent) {}

QString Dessins::cle(const QString &chemin) const {
    const QFileInfo i(chemin);
    if (!i.isFile()) return chemin + QStringLiteral("|absent");
    return QStringLiteral("%1|%2|%3").arg(i.absoluteFilePath()).arg(i.size()).arg(i.lastModified().toMSecsSinceEpoch());
}

QString Dessins::dossier(const QString &cle) const {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QByteArray h = QCryptographicHash::hash(cle.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir(base.isEmpty() ? QDir::tempPath() + "/grymoir-dessins" : base + "/dessins").filePath(QString::fromLatin1(h));
}

// Ce que « grym-film dessiner » a écrit dans le dossier : dessin.json, vignettes.png, cretes.bin
bool Dessins::lire(const QString &ici, DessinPlan *d) const {
    QFile j(QDir(ici).filePath("dessin.json"));
    if (!j.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(j.readAll()).object();
    if (o.isEmpty()) return false;
    *d = DessinPlan();
    d->genre = o.value("genre").toString();
    d->vignettes = o.value("vignettes").toInt();
    d->pas = o.value("pas").toDouble() / 1000.0;
    d->largeur = o.value("largeur").toInt();
    d->hauteur = o.value("hauteur").toInt(64);
    if (d->vignettes > 0 && !d->bande.load(QDir(ici).filePath("vignettes.png"))) return false;
    if (o.value("son").toBool()) {
        QFile c(QDir(ici).filePath("cretes.bin"));
        if (!c.open(QIODevice::ReadOnly)) return false;
        d->cretes = c.readAll();
    }
    return !d->genre.isEmpty();
}

const DessinPlan *Dessins::dessin(const QString &chemin) {
    const QString k = cle(chemin);
    if (auto i = faits_.constFind(k); i != faits_.constEnd()) return &i.value();
    if (k.endsWith(QStringLiteral("|absent"))) {
        DessinPlan d;
        d.illisible = true;
        return &faits_.insert(k, d).value();
    }
    if (file_.contains(chemin) || en_cours_ == chemin) return nullptr;   // pas de lecture du cache pendant que grym-film l'écrit
    DessinPlan d;
    if (lire(dossier(k), &d)) return &faits_.insert(k, d).value();   // déjà calculé, une autre fois
    file_ << chemin;
    if (!calcul_) suivant();
    return nullptr;
}

void Dessins::suivant() {
    if (calcul_ || file_.isEmpty()) return;
    en_cours_ = file_.takeFirst();
    cle_en_cours_ = cle(en_cours_);
    const QString ici = dossier(cle_en_cours_);
    calcul_ = new QProcess(this);
    calcul_->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(calcul_, &QProcess::finished, this, [this, ici](int code, QProcess::ExitStatus etat) {
        DessinPlan d;
        if (etat != QProcess::NormalExit || code != 0 || !lire(ici, &d)) {
            d = DessinPlan();
            d.illisible = true;
        }
        faits_.insert(cle_en_cours_, d);
        const QString fini = en_cours_;
        calcul_->deleteLater();
        calcul_ = nullptr;
        en_cours_.clear();
        emit pret(fini);
        suivant();
    });
    connect(calcul_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !calcul_) return;   // grym-film introuvable : rien ne se dessinera
        DessinPlan d;
        d.illisible = true;
        faits_.insert(cle_en_cours_, d);
        const QString fini = en_cours_;
        calcul_->deleteLater();
        calcul_ = nullptr;
        en_cours_.clear();
        emit pret(fini);
        suivant();
    });
    calcul_->start(outil_livre("grym-film", QCoreApplication::applicationDirPath()), { "dessiner", en_cours_, ici });
}
