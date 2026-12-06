#pragma once
// Le dessin des plans d'une ligne de temps (grammaire 3.136, atelier 1.131 ; décision du 6 décembre 2026) : pour un
// fichier, les vignettes et les crêtes que « grym-film dessiner » calcule comme Le Clap (docs/film.md, § 3 bis). Le calcul
// part en arrière-plan, un fichier à la fois ; son résultat est gardé sur le disque, dans le cache de l'utilisateur, à une
// clé faite du chemin, de la taille et de la date du fichier : un rush déjà vu se redessine sans rien recalculer, un
// fichier changé se recalcule.
#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

struct DessinPlan {
    QString genre;          // « vidéo », « image » ou « son » ; vide si le fichier ne se dessine pas
    QImage bande;           // les vignettes, côte à côte
    int vignettes = 0;
    double pas = 0;         // secondes entre deux vignettes
    int largeur = 0, hauteur = 64;   // d'une vignette
    QByteArray cretes;      // une crête par centième de seconde, 0 à 255 ; vide sans son
    bool illisible = false; // absent, ou rien ne s'en lit
};

class Dessins : public QObject {
    Q_OBJECT
public:
    static Dessins &commun();
    // Le dessin du fichier (un chemin absolu) : nullptr tant qu'il se calcule, et le calcul part s'il ne court pas ;
    // « pret » le dira. Un fichier absent ou illisible rend un dessin « illisible », tout de suite ou à la fin du calcul.
    const DessinPlan *dessin(const QString &chemin);

signals:
    void pret(const QString &chemin);

private:
    explicit Dessins(QObject *parent);
    QString cle(const QString &chemin) const;   // le chemin, la taille et la date ; « absent » si le fichier manque
    QString dossier(const QString &cle) const;  // le dossier du cache pour cette clé
    bool lire(const QString &dossier, DessinPlan *d) const;
    void suivant();
    QHash<QString, DessinPlan> faits_;          // par clé
    QStringList file_;                          // les chemins en attente
    QProcess *calcul_ = nullptr;
    QString en_cours_, cle_en_cours_;
};
