// GrymoiR : l'atelier, la liste en ligne de temps (grammaire 3.69, § 22.31). Voir ligne_temps.h.
#include "ligne_temps.h"
#include <QPointer>
#include <QTimer>
#include "palette_montage.h"
#include "dessins.h"
#include "theme.h"

#include <QMouseEvent>
#include <QDir>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

// Un nombre entier tel que la machine l'écrit (« 1'200 », « −3 ») ; faux s'il n'y a pas de chiffre.
static bool entier_lu(QString x, int *n) {
    if (x.startsWith(QChar(0x1d))) x = x.mid(2);   // une cellule colorée (§ 22.3)
    bool negatif = false, chiffre = false;
    long v = 0;
    for (const QChar c : x.trimmed()) {
        if (c == u'-' || c == QChar(0x2212)) { if (!chiffre) negatif = true; continue; }
        if (c.isDigit()) { chiffre = true; v = v * 10 + c.digitValue(); if (v > 100000000) v = 100000000; }
    }
    if (chiffre) *n = (int)(negatif ? -v : v);
    return chiffre;
}

// Un nombre tel que la machine l'écrit (« 1,5 », « 1'200,25 », « −0,5 ») ; `defaut` s'il ne se lit pas.
static double nombre_lu(QString x, double defaut) {
    if (x.startsWith(QChar(0x1d))) x = x.mid(2);
    x = x.trimmed().remove(QChar('\'')).remove(QChar(0x2019)).replace(QChar(0x2212), QChar('-')).replace(QChar(','), QChar('.'));
    bool ok = false;
    const double v = x.toDouble(&ok);
    return ok ? v : defaut;
}

LigneDeTemps::LigneDeTemps(QWidget *parent) : QWidget(parent) {
    setObjectName("ligne-de-temps");
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);   // un clic sur la ligne de temps quitte la zone de saisie : les touches du banc répondent
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(QString::fromUtf8("Ligne de temps"));
    recalculer();
}

void LigneDeTemps::donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes) {
    blocs_.clear();
    noms_.clear();
    for (int r = 0; r < nb_lignes && nb_colonnes >= 3 && (r + 1) * nb_colonnes <= cellules.size(); r++) {
        const auto c = [&](int k) { const QString &x = cellules[r * nb_colonnes + k]; return x.startsWith(QChar(0x1d)) ? x.mid(2) : x; };
        Bloc b;
        // un objet sans piste ou sans début ne se place pas ; sans durée, il vaut une image
        if (!entier_lu(c(0), &b.piste) || !entier_lu(c(1), &b.debut)) continue;
        if (!entier_lu(c(2), &b.duree) || b.duree < 1) b.duree = 1;
        b.piste = qBound(1, b.piste, 64);
        b.debut = qMax(0, b.debut);
        // les colonnes de fin : le nom de la piste (3.91), puis la valeur colorée qui donne sa couleur à l'objet (3.97),
        // puis les fondus (3.124), puis le dessin (3.136) ; on les retire depuis la fin : le dessin d'abord, puis les
        // fondus, puis la couleur, puis le nom
        int reste = nb_colonnes;
        if (cles_ && reste - 1 >= 3) {   // 3.151 : la toute dernière, « 0;45;90 », les images clés depuis le début de l'objet
            reste -= 1;
            for (const QString &x : c(reste).split(QChar(';'), Qt::SkipEmptyParts)) {
                int v = 0;
                if (entier_lu(x, &v) && v >= 0 && !b.cles.contains(v)) b.cles << v;
            }
            std::sort(b.cles.begin(), b.cles.end());
        }
        if (dessin_ && reste - 3 >= 3) {   // 3.136 : les trois toutes dernières, le chemin, l'entrée et la vitesse
            reste -= 3;
            b.fichier = c(reste).trimmed();
            if (!entier_lu(c(reste + 1), &b.entree) || b.entree < 0) b.entree = 0;
            b.vitesse = nombre_lu(c(reste + 2), 1.0);
            if (!(b.vitesse > 0)) b.vitesse = 1.0;
        }
        if (fondus_ && reste - fondus_ >= 3) {
            reste -= fondus_;
            // la première paire vaut pour l'objet dont l'un des deux champs au moins est présent ; sinon la seconde,
            // s'il y en a une ; un champ absent (une cellule vide) vaut 0
            int e1 = 0, s1 = 0, e2 = 0, s2 = 0;
            const bool a_e1 = entier_lu(c(reste), &e1), a_s1 = entier_lu(c(reste + 1), &s1);
            if (fondus_ == 4) { entier_lu(c(reste + 2), &e2); entier_lu(c(reste + 3), &s2); }
            const bool premiere = a_e1 || a_s1 || fondus_ != 4;
            b.fondu_entree = qMax(0, premiere ? e1 : e2);
            b.fondu_sortie = qMax(0, premiere ? s1 : s2);
        }
        const int col_couleur = colorees_ && reste > 3 ? --reste : -1;
        const int col_nom = nommees_ && reste > 3 ? --reste : -1;
        for (int k = 3; k < reste; k++) if (!c(k).isEmpty()) b.textes << c(k);
        if (col_nom >= 0 && !c(col_nom).trimmed().isEmpty() && !noms_.contains(b.piste))
            noms_[b.piste] = c(col_nom).trimmed();   // le premier objet de la piste la nomme
        if (col_couleur >= 0) {   // « ␝ lettre valeur » : l'étiquette d'une valeur colorée (§ 16.15)
            const QString &x = cellules[r * nb_colonnes + col_couleur];
            if (x.size() > 1 && x[0] == QChar(0x1d)) b.teinte = x[1];
        }
        b.rang = r;
        blocs_.append(b);
    }
    recalculer();
}

QString LigneDeTemps::nom_de_piste(int piste) const {
    return noms_.value(piste, pistes_donnees_.value(piste, QString::number(piste)));
}

void LigneDeTemps::donner_pistes(const QStringList &cellules, int nb_lignes, int nb_colonnes) {
    pistes_donnees_.clear();
    for (int r = 0; r < nb_lignes && nb_colonnes >= 1 && (r + 1) * nb_colonnes <= cellules.size(); r++) {
        int rang = 0;
        if (!entier_lu(cellules[r * nb_colonnes], &rang) || rang < 1 || rang > 64) continue;
        pistes_donnees_[rang] = nb_colonnes >= 2 && !cellules[r * nb_colonnes + 1].trimmed().isEmpty()
                                    ? cellules[r * nb_colonnes + 1].trimmed() : QString::number(rang);
    }
    recalculer();
}

QColor LigneDeTemps::couleur_de_piste(int piste) const { return Banc::plan(piste); }

QColor LigneDeTemps::couleur_de(int rang) const {
    const Bloc *b = bloc(rang);
    if (!b) return QColor();
    const QColor c = Banc::plan_selon(b->teinte);
    return c.isValid() ? c : Banc::plan(b->piste);
}

QStringList LigneDeTemps::textes_de(int rang) const {
    const Bloc *b = bloc(rang);
    return b ? b->textes : QStringList();
}

void LigneDeTemps::recalculer() {
    {   // la colonne des pistes : la pastille, puis le plus long nom, en gras et en petit comme au dessin
        QFont f = font();
        if (f.pixelSize() > 0) f.setPixelSize(qMax(10, f.pixelSize() - 2));
        else f.setPointSizeF(qMax(7.0, f.pointSizeF() - 2));
        f.setBold(true);
        const QFontMetrics m(f);
        int plus_long = 0;
        for (int k = 1; k <= 64; k++) {
            if (!noms_.contains(k) && !pistes_donnees_.contains(k)) continue;
            plus_long = qMax(plus_long, m.horizontalAdvance(nom_de_piste(k)));
        }
        largeur_noms_ = qBound(44, 22 + plus_long + 10, 150);
    }
    pistes_ = 1;
    fin_ = 0;
    for (const Bloc &b : blocs_) {
        pistes_ = qMax(pistes_, b.piste);
        fin_ = qMax(fin_, b.debut + b.duree);
    }
    if (!pistes_donnees_.isEmpty()) pistes_ = qMax(pistes_, pistes_donnees_.lastKey());   // 3.109 : toutes les pistes, même vides
    // dans l'écran, la ligne de temps défile de gauche à droite : son cadre prend la hauteur de ses pistes
    if (auto *defile = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr))
        defile->setFixedHeight(sizeHint().height() + defile->horizontalScrollBar()->sizeHint().height() + 2);
    updateGeometry();
    update();
}

QSize LigneDeTemps::sizeHint() const {
    // la place de tout le montage, et un tiers de plus pour glisser au-delà de la fin
    return QSize(largeur_noms() + (int)((fin_ + qMax(60, fin_ / 3)) * ppi_) + 8, haut_regle() + rangees() * haut_piste() + 4);
}
QSize LigneDeTemps::minimumSizeHint() const { return sizeHint(); }   // tout le montage : le cadre défile, il ne serre pas

// Les pistes se montrent de la première, en haut, à la dernière, plus une bande vide pour en poser sur une nouvelle.
int LigneDeTemps::piste_de(int y) const {
    return qBound(1, (y - haut_regle()) / haut_piste() + 1, rangees());
}

const LigneDeTemps::Bloc *LigneDeTemps::bloc(int rang) const {
    for (const Bloc &b : blocs_) if (b.rang == rang) return &b;
    return nullptr;
}

QRect LigneDeTemps::place(int rang) const {
    const Bloc *b = bloc(rang);
    if (!b) return QRect();
    const int y = haut_regle() + (b->piste - 1) * haut_piste();
    return QRect(x_de(b->debut), y + 3, qMax(3, (int)(b->duree * ppi_)), haut_piste() - 6);
}

// Une poignée de fondu (3.124) : un rond de 13 points, à 2 points du haut de l'objet. Celle d'entrée a son centre au bout
// du fondu, comptée depuis le bord gauche ; celle de sortie de même depuis le bord droit ; sans fondu, elles touchent les
// bords. Un objet de moins de 34 points de large n'en porte pas : elles se toucheraient.
QRect LigneDeTemps::place_poignee(const Bloc &b, bool sortie, int fondu) const {
    const QRect r = place(b.rang);
    if (!fondus_ || r.width() < 34) return QRect();
    const int ecart = qBound(0, (int)(fondu * ppi_) - 7, r.width() - 13);
    return QRect(sortie ? r.left() + r.width() - 13 - ecart : r.left() + ecart, r.top() + 2, 13, 13);
}

void LigneDeTemps::fondus_montres(const Bloc &b, int *entree, int *sortie) const {
    *entree = b.fondu_entree;
    *sortie = b.fondu_sortie;
    if (glisse_ && b.rang == saisi_ && geste_ == FONDU_ENTREE) *entree = fondu_propose();
    if (glisse_ && b.rang == saisi_ && geste_ == FONDU_SORTIE) *sortie = fondu_propose();
}

QRect LigneDeTemps::poignee(int rang, bool sortie) const {
    const Bloc *b = bloc(rang);
    if (!b) return QRect();
    int entree = 0, fin = 0;
    fondus_montres(*b, &entree, &fin);
    return place_poignee(*b, sortie, sortie ? fin : entree);
}

int LigneDeTemps::fondu(int rang, bool sortie) const {
    const Bloc *b = bloc(rang);
    return !b || !fondus_ ? 0 : sortie ? b->fondu_sortie : b->fondu_entree;
}

// Ce que propose la poignée tirée : le fondu de départ, plus le chemin de la souris (vers la droite pour l'entrée, vers la
// gauche pour la sortie), entre 0 et ce que l'autre fondu laisse de la durée. L'aimant : à moins de 8 points de la valeur
// qui amène le bout du fondu sous la tête de lecture, si elle est dessinée, il la prend ; à moins de 6 points de zéro, 0.
int LigneDeTemps::fondu_propose() const {
    const Bloc *b = bloc(saisi_);
    if (!b || (geste_ != FONDU_ENTREE && geste_ != FONDU_SORTIE)) return 0;
    const bool sortie = geste_ == FONDU_SORTIE;
    const int delta = (int)std::lround((courant_.x() - depart_.x()) / ppi_);
    const int plafond = qMax(0, b->duree - (sortie ? b->fondu_entree : b->fondu_sortie));
    int v = qBound(0, (sortie ? b->fondu_sortie - delta : b->fondu_entree + delta), plafond);
    if (tete_ >= 0 && x_de((int)tete_) >= largeur_noms()) {
        const long cible = sortie ? b->debut + b->duree - tete_ : tete_ - b->debut;
        if (cible > 0 && cible <= plafond && std::abs(v - cible) * ppi_ < 8) return (int)cible;
    }
    if (v * ppi_ < 6) v = 0;
    return v;
}

QPoint LigneDeTemps::point_de(int piste, int image) const {
    return QPoint(x_de(image), haut_regle() + (piste - 1) * haut_piste() + haut_piste() / 2);
}

// Le losange d'une image clé (3.151) : 11 points, au bas de l'objet, centré sur l'image de la clé. Une clé hors de l'objet
// (au-delà de sa durée) ne se dessine pas.
QRect LigneDeTemps::place_losange(const Bloc &b, int image) const {
    if (!cles_ || image < 0 || image > b.duree) return QRect();
    const QRect r = place(b.rang);
    return QRect(x_de(b.debut + image) - 5, r.bottom() - 12, 11, 11);
}

QList<int> LigneDeTemps::cles_de(int rang) const {
    const Bloc *b = bloc(rang);
    return b && cles_ ? b->cles : QList<int>();
}

QRect LigneDeTemps::losange(int rang, int k) const {
    const Bloc *b = bloc(rang);
    if (!b || k < 0 || k >= b->cles.size()) return QRect();
    const int image = glisse_ && geste_ == CLE && saisi_ == rang && cle_saisie_ == k ? cle_proposee() : b->cles[k];
    return place_losange(*b, image);
}

// Où la clé tirée arriverait : son image, plus le chemin de la souris, dans l'objet (de 0 à sa durée). L'aimant : à moins
// de 8 points de la tête de lecture, si elle est dessinée et dans l'objet, elle la prend.
int LigneDeTemps::cle_proposee() const {
    const Bloc *b = bloc(saisi_);
    if (!b || geste_ != CLE || cle_saisie_ < 0 || cle_saisie_ >= b->cles.size()) return 0;
    const int delta = (int)std::lround((courant_.x() - depart_.x()) / ppi_);
    const int v = qBound(0, b->cles[cle_saisie_] + delta, b->duree);
    if (tete_ >= 0 && x_de((int)tete_) >= largeur_noms()) {
        const long cible = tete_ - b->debut;
        if (cible >= 0 && cible <= b->duree && std::abs(v - cible) * ppi_ < 8) return (int)cible;
    }
    return v;
}

LigneDeTemps::Geste LigneDeTemps::geste_sous(const QPoint &p, int *rang) const {
    // l'objet dessiné en dernier est dessus : on le cherche à rebours
    for (int k = blocs_.size() - 1; k >= 0; k--) {
        const QRect r = place(blocs_[k].rang);
        if (!r.adjusted(-3, 0, 3, 0).contains(p)) continue;
        *rang = blocs_[k].rang;
        // 3.151 : un losange d'image clé passe avant tout le reste ; la dernière clé dessinée est dessus
        for (int q = blocs_[k].cles.size() - 1; cles_ && q >= 0; q--)
            if (place_losange(blocs_[k], blocs_[k].cles[q]).adjusted(-2, -2, 2, 2).contains(p)) { cle_sous_ = q; return CLE; }
        // 3.124 : une poignée de fondu passe avant le bord et avant le déplacement
        if (fondus_) {
            if (place_poignee(blocs_[k], false, blocs_[k].fondu_entree).contains(p)) return FONDU_ENTREE;
            if (place_poignee(blocs_[k], true, blocs_[k].fondu_sortie).contains(p)) return FONDU_SORTIE;
        }
        const int bord = qMin(6, r.width() / 3);
        if (p.x() <= r.left() + bord) return BORD_GAUCHE;
        if (p.x() >= r.right() - bord) return BORD_DROIT;
        return DEPLACER;
    }
    *rang = -1;
    return AUCUN;
}

// L'aimant : une image à moins de 8 pixels du début de la ligne de temps ou d'un bord d'un autre objet s'y colle.
int LigneDeTemps::aimanter(int image, int rang) const {
    const double seuil = 8.0 / ppi_;
    int meilleur = image;
    double ecart = seuil + 1;
    auto essayer = [&](int cible) {
        const double d = std::abs(cible - image);
        if (d <= seuil && d < ecart) { ecart = d; meilleur = cible; }
    };
    essayer(0);
    for (const Bloc &b : blocs_) {
        if (b.rang == rang) continue;
        essayer(b.debut);
        essayer(b.debut + b.duree);
    }
    return meilleur;
}

void LigneDeTemps::arrivee(int *piste, int *debut, int *duree) const {
    const Bloc *b = bloc(saisi_);
    if (!b) return;
    const int delta = (int)std::lround((courant_.x() - depart_.x()) / ppi_);
    *piste = b->piste;
    *debut = b->debut;
    *duree = b->duree;
    if (geste_ == DEPLACER) {
        *piste = piste_de(courant_.y());
        int d = qMax(0, b->debut + delta);
        const int collee = aimanter(d, b->rang);   // le début s'aimante, sinon la fin
        if (collee != d) d = collee;
        else d = qMax(0, aimanter(d + b->duree, b->rang) - b->duree);
        *debut = d;
    } else if (geste_ == BORD_GAUCHE) {
        const int fin = b->debut + b->duree;
        *debut = qBound(0, aimanter(b->debut + delta, b->rang), fin - 1);
        *duree = fin - *debut;
    } else if (geste_ == BORD_DROIT) {
        *duree = qMax(1, aimanter(b->debut + b->duree + delta, b->rang) - b->debut);
    }
}

void LigneDeTemps::placer_tete(long image) {
    if (image == tete_) return;
    tete_ = image;
    // la tête sortie du cadre l'y ramène : pendant la lecture, la ligne de temps défile avec elle
    if (auto *defile = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr); defile && image >= 0)
        defile->ensureVisible(x_de((int)image), height() / 2, 80, 0);
    update();
}

void LigneDeTemps::donner_cadence(int num, int den) {
    if (num == num_ && den == den_) return;
    num_ = num;
    den_ = den > 0 ? den : 1;
    update();
}

void LigneDeTemps::zoomer(bool plus) {
    const double avant = ppi_;
    ppi_ = qBound(0.05, ppi_ * (plus ? 1.25 : 0.8), 24.0);
    if (ppi_ != avant) recalculer();
}

// « Tout voir » (atelier 1.115) : l'échelle qui fait tenir le montage entier dans le cadre, de son début à sa dernière
// image, avec une marge de 24 points à droite ; le cadre revient au début. Un montage vide garde son échelle.
void LigneDeTemps::donner_dessin(bool oui) {
    if (oui && !dessin_)
        connect(&Dessins::commun(), &Dessins::pret, this, [this](const QString &) { update(); });
    dessin_ = oui;
    update();
}

QString LigneDeTemps::chemin_de(const Bloc &b) const {
    if (b.fichier.isEmpty()) return QString();
    QString f = b.fichier;
    if (f.startsWith(QStringLiteral("~/"))) f = QDir::homePath() + f.mid(1);
    if (QDir::isRelativePath(f) && !dossier_.isEmpty()) f = QDir(dossier_).filePath(f);
    return QDir::cleanPath(f);
}

const DessinPlan *LigneDeTemps::dessin_de(const Bloc &b) const {
    if (!dessin_ || num_ <= 0) return nullptr;
    const QString f = chemin_de(b);
    return f.isEmpty() ? nullptr : Dessins::commun().dessin(f);
}

QString LigneDeTemps::dessin(int rang) const {
    const Bloc *b = bloc(rang);
    if (!b || !dessin_ || num_ <= 0 || chemin_de(*b).isEmpty()) return QString();
    const DessinPlan *d = dessin_de(*b);
    if (!d) return QStringLiteral("attente");
    if (d->illisible || d->genre.isEmpty()) return QStringLiteral("illisible");
    if (d->genre == QString::fromUtf8("vidéo")) return d->cretes.isEmpty() ? QString::fromUtf8("vidéo") : QString::fromUtf8("vidéo+son");
    return d->genre;
}

// La forme d'onde (onde() de Le Clap) : pour chaque colonne de points, la plus grande crête du passage du fichier qu'elle
// couvre, de a à b secondes ; sa racine carrée fait la demi-hauteur du trait, centré.
static void onde(QPainter &p, const QByteArray &c, double a, double b, int x0, int y0, int w, int h, const QColor &coul, int de, int a_x) {
    const double mid = y0 + h / 2.0;
    for (int x = qMax(0, de); x < qMin(w, a_x); x++) {
        const long i0 = (long)std::floor((a + (b - a) * x / w) * 100);
        const long i1 = qMax(i0 + 1, (long)std::floor((a + (b - a) * (x + 1) / w) * 100));
        int mx = 0;
        for (long i = qMax(0L, i0); i < i1 && i < c.size(); i++) mx = qMax(mx, (int)(unsigned char)c[(qsizetype)i]);
        const double hh = std::sqrt(qMin(1.0, mx / 255.0)) * h / 2;
        p.fillRect(QRectF(x0 + x, mid - hh, 1, qMax(1.0, hh * 2)), coul);
    }
}

// Le dessin d'un plan (dessinerClips() de Le Clap) : une image, répétée ; une vidéo, ses vignettes, chacune celle du passage
// du fichier qu'elle couvre (l'entrée et la vitesse comptées), et, si elle a du son, sa forme d'onde dans une bande de 14
// points en bas ; un son, sa forme d'onde sur toute la hauteur. Une bande sombre de 18 points en haut garde le nom lisible.
// Le volume du plan ne change pas la hauteur de l'onde (Le Clap la règle) : la ligne de temps ne le connaît pas.
void LigneDeTemps::dessiner_plan(QPainter &p, const Bloc &b, const QRect &r) const {
    const DessinPlan *d = dessin_de(b);
    if (!d || d->illisible || d->genre.isEmpty()) return;
    QPainterPath forme;
    forme.addRoundedRect(r, 6, 6);
    p.save();
    p.setClipPath(forme, Qt::IntersectClip);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const int w = r.width(), h = r.height();
    const double ips = (double)num_ / den_;
    const double debut = b.entree / ips, fin = debut + b.duree / ips * b.vitesse;   // le passage du fichier, en secondes
    const QRect vu = visibleRegion().boundingRect();   // seulement ce qui se voit : un plan grossi peut faire des milliers de points
    const int de = qMax(0, vu.left() - r.left() - 1), a_x = qMin(w, vu.right() - r.left() + 2);
    if (d->genre == QString::fromUtf8("image") && !d->bande.isNull()) {
        const int tw = qMax(1, (int)std::lround((double)h * d->bande.width() / d->bande.height()));
        for (int x = (de / tw) * tw; x < a_x; x += tw) p.drawImage(QRect(r.left() + x, r.top(), tw, h), d->bande);
    } else if (d->genre == QString::fromUtf8("vidéo") && d->vignettes > 0 && !d->bande.isNull()) {
        const int bh = d->cretes.isEmpty() ? h : h - 14;
        const int tw = qMax(16, (int)std::lround((double)bh * d->largeur / qMax(1, d->hauteur)));
        for (int x = (de / tw) * tw; x < a_x; x += tw) {
            const double st = debut + (x + tw / 2.0) / ppi_ / ips * b.vitesse;
            const int i = qBound(0, d->pas > 0 ? (int)std::floor(st / d->pas) : 0, d->vignettes - 1);
            p.drawImage(QRect(r.left() + x, r.top(), tw, bh), d->bande, QRect(i * d->largeur, 0, d->largeur, d->hauteur));
        }
        if (!d->cretes.isEmpty()) {
            p.fillRect(QRect(r.left(), r.top() + h - 14, w, 14), QColor(0, 0, 0, 140));
            onde(p, d->cretes, debut, fin, r.left(), r.top() + h - 14, w, 14, QColor(255, 255, 255, 217), de, a_x);
        }
    } else if (d->genre == QString::fromUtf8("son") && !d->cretes.isEmpty()) {
        p.fillRect(r, QColor(0, 0, 0, 46));
        onde(p, d->cretes, debut, fin, r.left(), r.top() + 16, w, h - 18, QColor(255, 255, 255, 230), de, a_x);
    }
    if (d->genre != QString::fromUtf8("son")) p.fillRect(QRect(r.left(), r.top(), w, 18), QColor(0, 0, 0, 64));
    p.restore();
}

void LigneDeTemps::tout_voir() {
    auto *defile = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr);
    const int cadre = defile ? defile->viewport()->width() : width();
    const int marge = 24;
    if (fin_ > 0 && cadre > largeur_noms() + marge) {
        const double avant = ppi_;
        ppi_ = qBound(0.05, double(cadre - largeur_noms() - marge) / fin_, 24.0);
        if (ppi_ != avant) recalculer();
    }
    if (defile) {
        defile->horizontalScrollBar()->setValue(0);
        QPointer<QScrollArea> c = defile;   // après la mise en page aussi : la plage de la barre change avec la largeur
        QTimer::singleShot(0, this, [c] { if (c) c->horizontalScrollBar()->setValue(0); });
    }
}

// Le dessin est celui de Le Clap, thème sombre (palette_montage.h) : des pistes noires, une règle en secondes, des plans
// pleins à la couleur de leur piste, le plan choisi cerclé de jaune, la tête de lecture en rose.
void LigneDeTemps::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Banc::piste());
    QFont f = font();
    QFont petite = f;   // le thème donne ses polices en pixels, où pointSizeF() vaut -1
    if (f.pixelSize() > 0) petite.setPixelSize(qMax(10, f.pixelSize() - 2));
    else petite.setPointSizeF(qMax(7.0, f.pointSizeF() - 2));
    QFont grasse = petite;
    grasse.setBold(true);
    // la colonne des pistes et la règle, sur le fond des en-têtes
    p.fillRect(QRect(0, 0, largeur_noms(), height()), Banc::entete());
    p.fillRect(QRect(0, 0, width(), haut_regle()), Banc::entete());
    for (int k = 1; k <= rangees(); k++) {
        const int y = haut_regle() + (k - 1) * haut_piste();
        p.setPen(Banc::bord());
        p.drawLine(0, y, width(), y);
        if (k > pistes_) continue;
        p.fillRect(QRect(8, y + haut_piste() / 2 - 5, 10, 10), Banc::plan(k));   // la pastille de la piste
        p.setPen(Banc::encre());
        p.setFont(grasse);
        const QRect ou(22, y, largeur_noms() - 26, haut_piste());   // son nom (3.91), sinon son numéro
        p.drawText(ou, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(nom_de_piste(k), Qt::ElideRight, ou.width()));
    }
    p.setPen(Banc::bord());
    p.drawLine(0, haut_regle() + rangees() * haut_piste(), width(), haut_regle() + rangees() * haut_piste());
    // la règle : en secondes si la cadence est connue (le pas qui laisse 70 pixels, comme Le Clap), sinon en images
    p.setFont(petite);
    if (num_ > 0) {
        const double ips = (double)num_ / den_;
        static const double PAS[] = {0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
        double pas = PAS[0];
        for (double q : PAS) { pas = q; if (q * ips * ppi_ >= 70) break; }
        for (int n = 0;; n++) {
            const double t = n * pas;
            const int x = x_de((int)std::lround(t * ips));
            if (x >= width()) break;
            p.setPen(Banc::pale());
            p.drawLine(x, 14, x, haut_regle() - 1);
            for (int k = 1; k < 5; k++) {
                const int xx = x_de((int)std::lround((t + pas * k / 5) * ips));
                p.drawLine(xx, 21, xx, haut_regle() - 1);
            }
            p.setPen(Banc::encre());
            const long s = (long)t;
            const QString ecrit = pas < 1 ? Banc::temps((long)std::lround(t * ips), num_, den_)
                                          : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
            p.drawText(QRect(x + 3, 1, 90, 14), Qt::AlignLeft | Qt::AlignVCenter, ecrit);
        }
    } else {
        static const int PAS[] = {5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000};
        int pas = PAS[0];   // le plus petit pas qui laisse 60 pixels entre deux nombres
        for (int q : PAS) { pas = q; if (q * ppi_ >= 60) break; }
        for (int i = 0; x_de(i) < width(); i += pas) {
            p.setPen(Banc::pale());
            p.drawLine(x_de(i), 14, x_de(i), haut_regle() - 1);
            p.setPen(Banc::encre());
            p.drawText(QRect(x_de(i) + 3, 1, 90, 14), Qt::AlignLeft | Qt::AlignVCenter, QString::number(i));
        }
    }
    p.setPen(Banc::bord());
    p.drawLine(largeur_noms(), 0, largeur_noms(), height());
    // les objets : pleins, à la couleur de leur piste ; celui qu'on a choisi, cerclé de la couleur d'accent
    p.setFont(grasse);
    p.setClipRect(QRect(largeur_noms() + 1, haut_regle(), width(), height()));
    for (const Bloc &b : blocs_) {
        const QRect r = place(b.rang);
        const bool fond = geste_ == FONDU_ENTREE || geste_ == FONDU_SORTIE || geste_ == CLE;   // 3.124 : une poignée tirée laisse l'objet en place ; une clé aussi (3.151)
        if (glisse_ && b.rang == saisi_ && !fond) p.setOpacity(0.35);
        const bool sel = b.rang == choisi_;
        p.setPen(QPen(sel ? Banc::accent() : QColor(0, 0, 0, 90), sel ? 2.5 : 1.5));
        p.setBrush(couleur_de(b.rang));
        p.drawRoundedRect(r, 6, 6);
        if (dessin_) dessiner_plan(p, b, r);   // 3.136 : vignettes et forme d'onde, comme Le Clap
        // les poignées des bords, un reflet clair, comme sur un plan de Le Clap
        if (r.width() > 28) {
            QLinearGradient g(r.left(), 0, r.left() + 9, 0), d(r.right() - 9, 0, r.right(), 0);
            g.setColorAt(0, QColor(255, 255, 255, 90)); g.setColorAt(1, QColor(255, 255, 255, 0));
            d.setColorAt(0, QColor(255, 255, 255, 0)); d.setColorAt(1, QColor(255, 255, 255, 90));
            p.setPen(Qt::NoPen);
            p.setBrush(g); p.drawRoundedRect(QRect(r.left() + 1, r.top() + 1, 9, r.height() - 2), 5, 5);
            p.setBrush(d); p.drawRoundedRect(QRect(r.right() - 9, r.top() + 1, 9, r.height() - 2), 5, 5);
        }
        // 3.124 : la zone fondue, un dégradé noir sur la largeur du fondu, du bord vers l'intérieur
        int fondu_e = 0, fondu_s = 0;
        if (fondus_) fondus_montres(b, &fondu_e, &fondu_s);
        const DessinPlan *dp = dessin_ ? dessin_de(b) : nullptr;
        if ((fondu_e > 0 || fondu_s > 0) && dp && dp->genre == QString::fromUtf8("son")) {
            // 3.136 : sur un son, l'enveloppe des fondus, une ligne jaune du haut de l'onde, comme Le Clap
            const int y1 = r.top() + 17, y0 = r.bottom() - 2;
            const int le = qMin(r.width(), (int)(fondu_e * ppi_)), ls = qMin(r.width(), (int)(fondu_s * ppi_));
            p.save();
            p.setPen(QPen(QColor(0xFF, 0xC9, 0x3C), 1.5));
            p.setBrush(Qt::NoBrush);
            const QPointF pts[] = { QPointF(r.left(), fondu_e > 0 ? y0 : y1), QPointF(r.left() + le, y1),
                                    QPointF(r.left() + r.width() - ls, y1), QPointF(r.left() + r.width(), fondu_s > 0 ? y0 : y1) };
            p.drawPolyline(pts, 4);
            p.restore();
        } else if (fondu_e > 0 || fondu_s > 0) {
            QPainterPath forme;
            forme.addRoundedRect(r, 6, 6);
            p.save();
            p.setClipPath(forme, Qt::IntersectClip);
            p.setPen(Qt::NoPen);
            if (const int l = qMin(r.width(), (int)(fondu_e * ppi_)); l > 0) {
                QLinearGradient g(r.left(), 0, r.left() + l, 0);
                g.setColorAt(0, QColor(0, 0, 0, 215)); g.setColorAt(1, QColor(0, 0, 0, 0));
                p.fillRect(QRect(r.left(), r.top(), l, r.height()), g);
            }
            if (const int l = qMin(r.width(), (int)(fondu_s * ppi_)); l > 0) {
                QLinearGradient g(r.left() + r.width() - l, 0, r.left() + r.width(), 0);
                g.setColorAt(0, QColor(0, 0, 0, 0)); g.setColorAt(1, QColor(0, 0, 0, 215));
                p.fillRect(QRect(r.left() + r.width() - l, r.top(), l, r.height()), g);
            }
            p.restore();
        }
        const QString nom = b.textes.join(QString::fromUtf8(" · "));
        const QRect ou = r.adjusted(12, 3, -12, -3);
        p.setPen(QColor(0, 0, 0, 150));   // l'ombre du texte
        p.drawText(ou.translated(0, 1), Qt::AlignLeft | Qt::AlignTop, p.fontMetrics().elidedText(nom, Qt::ElideRight, ou.width()));
        p.setPen(Qt::white);
        p.drawText(ou, Qt::AlignLeft | Qt::AlignTop, p.fontMetrics().elidedText(nom, Qt::ElideRight, ou.width()));
        if (num_ > 0 && ou.width() > 70) {   // sa durée, en petit, sous son nom
            // 3.136 : sur un plan dessiné, en haut à droite, dans la bande du nom : en bas, l'onde la cacherait
            const bool dessine = dp && !dp->illisible && !dp->genre.isEmpty();
            p.setFont(petite);
            p.setPen(QColor(255, 255, 255, 215));
            p.drawText(ou, (dessine ? Qt::AlignRight | Qt::AlignTop : Qt::AlignLeft | Qt::AlignBottom), Banc::temps(b.duree, num_, den_));
            p.setFont(grasse);
        }
        // 3.124 : les deux poignées de fondu, blanches et cerclées de sombre ; à la couleur d'accent sous la souris ou tirée
        for (int cote = 0; fondus_ && cote < 2; cote++) {
            const QRect rond = place_poignee(b, cote == 1, cote == 1 ? fondu_s : fondu_e);
            if (rond.isNull()) break;
            const bool tiree = glisse_ && b.rang == saisi_ && geste_ == (cote == 1 ? FONDU_SORTIE : FONDU_ENTREE);
            const bool survolee = saisi_ < 0 && survol_ == b.rang && survol_sortie_ == (cote == 1);
            p.setPen(QPen(QColor(0, 0, 0, 190), 1.5));
            p.setBrush(tiree || survolee ? Banc::accent() : QColor(Qt::white));
            p.drawEllipse(QRectF(rond).adjusted(0.75, 0.75, -0.75, -0.75));
        }
        // 3.151 : les images clés, des losanges blancs cerclés de sombre au bas de l'objet ; celle qu'on tire, à la couleur
        // d'accent, là où elle arriverait
        for (int q = 0; cles_ && q < b.cles.size(); q++) {
            const bool tiree = glisse_ && geste_ == CLE && b.rang == saisi_ && q == cle_saisie_;
            const QRect l = place_losange(b, tiree ? cle_proposee() : b.cles[q]);
            if (l.isNull()) continue;
            const QPointF c = QRectF(l).center();
            const QPointF pts[] = { QPointF(c.x(), l.top()), QPointF(l.right() + 1, c.y()), QPointF(c.x(), l.bottom() + 1), QPointF(l.left(), c.y()) };
            p.setPen(QPen(QColor(0, 0, 0, 190), 1.5));
            p.setBrush(tiree ? Banc::accent() : QColor(Qt::white));
            p.drawPolygon(pts, 4);
        }
        p.setOpacity(1.0);
    }
    // l'objet qu'on glisse ou qu'on retaille, à son arrivée
    if (glisse_ && bloc(saisi_) && geste_ != FONDU_ENTREE && geste_ != FONDU_SORTIE && geste_ != CLE) {
        int piste = 1, debut = 0, duree = 1;
        arrivee(&piste, &debut, &duree);
        const QRect r(x_de(debut), haut_regle() + (piste - 1) * haut_piste() + 3, qMax(3, (int)(duree * ppi_)), haut_piste() - 6);
        p.setPen(QPen(Banc::accent(), 2, Qt::DashLine));
        QColor voile = Banc::accent();
        voile.setAlpha(60);
        p.setBrush(voile);
        p.drawRoundedRect(r, 6, 6);
        p.setPen(Banc::encre());
        p.setFont(petite);
        p.drawText(r.adjusted(8, 2, -5, -2), Qt::AlignLeft | Qt::AlignVCenter,
                   num_ > 0 ? QString::fromUtf8("%1 → %2").arg(Banc::temps(debut, num_, den_), Banc::temps(debut + duree, num_, den_))
                            : QString::fromUtf8("%1 → %2").arg(debut).arg(debut + duree));
    }
    p.setClipping(false);
    // la tête de lecture : un trait sur toute la hauteur, et son onglet dans la règle
    if (tete_ >= 0 && x_de((int)tete_) >= largeur_noms()) {
        const int x = x_de((int)tete_);
        p.setPen(QPen(Banc::tete(), 2));
        p.drawLine(x, haut_regle() - 2, x, height());
        p.setPen(Qt::NoPen);
        p.setBrush(Banc::tete());
        QPolygon onglet;
        if (coupe_) {   // 3.106 : un onglet plus large, marqué de ciseaux
            onglet << QPoint(x - 9, 4) << QPoint(x + 9, 4) << QPoint(x + 9, 18) << QPoint(x, 25) << QPoint(x - 9, 18);
            p.drawPolygon(onglet);
            QFont f = p.font();
            f.setPixelSize(12);
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(QRect(x - 9, 3, 18, 16), Qt::AlignCenter, QString(QChar(0x2702)));
        } else {
            onglet << QPoint(x - 6, 10) << QPoint(x + 6, 10) << QPoint(x + 6, 18) << QPoint(x, 25) << QPoint(x - 6, 18);
            p.drawPolygon(onglet);
        }
    }
}

QRect LigneDeTemps::onglet() const {
    if (tete_ < 0 || x_de((int)tete_) < largeur_noms()) return QRect();
    return QRect(x_de((int)tete_) - 9, 4, 19, 21);
}

void LigneDeTemps::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    if (coupe_ && onglet().contains(e->position().toPoint())) {   // 3.106 : l'onglet de la tête, tenu
        onglet_tenu_ = true;
        saisi_ = -1;
        depart_ = e->position().toPoint();
        return;
    }
    if (tete_ >= 0 && e->position().y() < haut_regle() && e->position().x() >= largeur_noms()) {   // la règle : la tête y vient
        regle_ = true;
        saisi_ = -1;
        emit tete_voulue(qMax(0, image_de(e->position().toPoint().x())));
        return;
    }
    cle_sous_ = -1;
    geste_ = geste_sous(e->position().toPoint(), &saisi_);
    cle_saisie_ = geste_ == CLE ? cle_sous_ : -1;   // 3.151
    depart_ = courant_ = e->position().toPoint();
    glisse_ = false;
}

void LigneDeTemps::mouseMoveEvent(QMouseEvent *e) {
    if (onglet_tenu_) {   // glissé de 4 pixels, l'onglet mène la tête comme la règle ; il ne coupera pas
        if ((e->position().toPoint() - depart_).manhattanLength() < 4) return;
        onglet_tenu_ = false;
        regle_ = true;
    }
    if (regle_) { emit tete_voulue(qMax(0, image_de(e->position().toPoint().x()))); return; }
    if (saisi_ < 0) {
        if (coupe_ && onglet().contains(e->position().toPoint())) { setCursor(Qt::PointingHandCursor); return; }
        int rang = -1;
        const Geste g = geste_sous(e->position().toPoint(), &rang);
        const bool poignee = g == FONDU_ENTREE || g == FONDU_SORTIE;   // 3.124 : elle se colore sous la souris
        if ((poignee ? rang : -1) != survol_ || (poignee && survol_sortie_ != (g == FONDU_SORTIE))) {
            survol_ = poignee ? rang : -1;
            survol_sortie_ = g == FONDU_SORTIE;
            update();
        }
        setCursor(g == BORD_GAUCHE || g == BORD_DROIT || poignee || g == CLE ? Qt::SizeHorCursor : g == DEPLACER ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    courant_ = e->position().toPoint();
    if (!glisse_ && (courant_ - depart_).manhattanLength() >= 4) glisse_ = true;
    if (glisse_) {
        if (geste_ == DEPLACER) setCursor(Qt::ClosedHandCursor);
        update();
    }
}

void LigneDeTemps::mouseReleaseEvent(QMouseEvent *e) {
    if (onglet_tenu_) { onglet_tenu_ = false; emit coupe_voulue(); return; }
    if (regle_) { regle_ = false; return; }
    if (e->button() != Qt::LeftButton || saisi_ < 0) return;
    courant_ = e->position().toPoint();
    const int rang = saisi_;
    const bool glisse = glisse_;
    const Bloc *b = bloc(rang);
    int piste = b ? b->piste : 1, debut = b ? b->debut : 0, duree = b ? b->duree : 1;
    if (glisse) arrivee(&piste, &debut, &duree);
    const Geste g = geste_;
    const int propose = glisse && b && (g == FONDU_ENTREE || g == FONDU_SORTIE) ? fondu_propose() : 0;   // 3.124
    const int cle = cle_saisie_;   // 3.151
    const int cle_arrivee = glisse && b && g == CLE ? cle_proposee() : 0;
    // une poignée de fondu cliquée sans bouger sur l'objet déjà choisi : rien à dire au programme. Le premier clic d'un
    // double clic n'occupe donc pas la machine, et le second arrive (une fenêtre occupée ne reçoit pas la souris)
    const bool deja = !glisse && (g == FONDU_ENTREE || g == FONDU_SORTIE) && choisi_ == rang;
    saisi_ = -1;
    glisse_ = false;
    geste_ = AUCUN;
    cle_saisie_ = -1;
    setCursor(Qt::ArrowCursor);
    choisi_ = rang;
    update();
    if (deja) return;
    if (!glisse || !b) { emit choisir(rang); return; }
    if (g == CLE) {   // 3.151 : une image clé lâchée ; rien si elle n'a pas bougé
        if (cle >= 0 && cle < b->cles.size() && cle_arrivee != b->cles[cle])
            emit deplacer_cle(rang, QString("%1|%2").arg(b->cles[cle]).arg(cle_arrivee));
        return;
    }
    if (g == FONDU_ENTREE || g == FONDU_SORTIE) {   // une poignée de fondu lâchée : rien si la valeur n'a pas changé
        const int entree = g == FONDU_ENTREE ? propose : b->fondu_entree, sortie = g == FONDU_SORTIE ? propose : b->fondu_sortie;
        if (entree != b->fondu_entree || sortie != b->fondu_sortie) emit fondre(rang, QString("%1|%2").arg(entree).arg(sortie));
        return;
    }
    if (piste == b->piste && debut == b->debut && duree == b->duree) return;   // reposé à sa place : rien
    // 3.146 : les touches tenues au lâcher, « |Ctrl+Maj+Alt » (Cmd et Option sur un Mac), lues par le programme
    QStringList t;
    if (e->modifiers() & Qt::ControlModifier) t << "Ctrl";
    if (e->modifiers() & Qt::ShiftModifier) t << "Maj";
    if (e->modifiers() & Qt::AltModifier) t << "Alt";
    const QString touches = t.isEmpty() ? QString() : "|" + t.join('+');
    if (g == DEPLACER) emit deplacer(rang, QString("%1|%2").arg(piste).arg(debut) + touches);
    else emit retailler(rang, QString("%1|%2").arg(debut).arg(duree) + touches);
}

// Un double clic sur une poignée de fondu remet ce fondu à zéro, l'autre inchangé (3.124) ; déjà à zéro, rien. Ailleurs,
// le double clic reste un appui, comme avant.
void LigneDeTemps::mouseDoubleClickEvent(QMouseEvent *e) {
    int rang = -1;
    const Geste g = e->button() == Qt::LeftButton && !regle_ && !onglet_tenu_ ? geste_sous(e->position().toPoint(), &rang) : AUCUN;
    const Bloc *b = bloc(rang);
    if (!b || (g != FONDU_ENTREE && g != FONDU_SORTIE)) { mousePressEvent(e); return; }
    saisi_ = -1;   // le relâchement qui suit ne fait rien
    glisse_ = false;
    geste_ = AUCUN;
    choisi_ = rang;
    update();
    const int entree = g == FONDU_ENTREE ? 0 : b->fondu_entree, sortie = g == FONDU_SORTIE ? 0 : b->fondu_sortie;
    if (entree != b->fondu_entree || sortie != b->fondu_sortie) emit fondre(rang, QString("%1|%2").arg(entree).arg(sortie));
}

void LigneDeTemps::leaveEvent(QEvent *e) {
    if (survol_ >= 0) { survol_ = -1; update(); }
    QWidget::leaveEvent(e);
}

void LigneDeTemps::wheelEvent(QWheelEvent *e) {
    // atelier 1.82 : la molette seule grossit ou réduit, autour de la souris ; avec Ctrl aussi, comme dans Le Clap. Avec
    // Maj, ou tournée de côté (un pavé tactile), elle laisse le cadre défiler.
    const QPoint d = e->angleDelta();
    if ((e->modifiers() & Qt::ShiftModifier) || qAbs(d.x()) > qAbs(d.y()) || d.y() == 0) { e->ignore(); return; }
    auto *defile = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr);
    const int x = e->position().toPoint().x();
    const double image = (x - largeur_noms()) / ppi_;   // l'image sous la souris, avec sa fraction
    const int vu = defile ? x - defile->horizontalScrollBar()->value() : x;
    zoomer(d.y() > 0);
    if (defile && x >= largeur_noms()) {   // elle reste sous la souris : le cadre défile d'autant
        const int voulu = largeur_noms() + (int)std::lround(image * ppi_) - vu;
        resize(qMax(width(), sizeHint().width()), height());   // la largeur nouvelle, sans attendre la mise en page
        defile->horizontalScrollBar()->setRange(0, qMax(0, sizeHint().width() - defile->viewport()->width()));
        defile->horizontalScrollBar()->setValue(voulu);
        QPointer<QScrollArea> cadre = defile;
        QTimer::singleShot(0, this, [cadre, voulu] { if (cadre) cadre->horizontalScrollBar()->setValue(voulu); });
    }
    e->accept();
}
