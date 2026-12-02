// GrymoiR : l'atelier, la liste en ligne de temps (grammaire 3.69, § 22.31). Voir ligne_temps.h.
#include "ligne_temps.h"
#include "theme.h"

#include <QMouseEvent>
#include <QPainter>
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

LigneDeTemps::LigneDeTemps(QWidget *parent) : QWidget(parent) {
    setObjectName("ligne-de-temps");
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(QString::fromUtf8("Ligne de temps"));
    recalculer();
}

void LigneDeTemps::donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes) {
    blocs_.clear();
    for (int r = 0; r < nb_lignes && nb_colonnes >= 3 && (r + 1) * nb_colonnes <= cellules.size(); r++) {
        const auto c = [&](int k) { const QString &x = cellules[r * nb_colonnes + k]; return x.startsWith(QChar(0x1d)) ? x.mid(2) : x; };
        Bloc b;
        // un objet sans piste ou sans début ne se place pas ; sans durée, il vaut une image
        if (!entier_lu(c(0), &b.piste) || !entier_lu(c(1), &b.debut)) continue;
        if (!entier_lu(c(2), &b.duree) || b.duree < 1) b.duree = 1;
        b.piste = qBound(1, b.piste, 64);
        b.debut = qMax(0, b.debut);
        for (int k = 3; k < nb_colonnes; k++) if (!c(k).isEmpty()) b.textes << c(k);
        b.rang = r;
        blocs_.append(b);
    }
    recalculer();
}

void LigneDeTemps::recalculer() {
    pistes_ = 1;
    fin_ = 0;
    for (const Bloc &b : blocs_) {
        pistes_ = qMax(pistes_, b.piste);
        fin_ = qMax(fin_, b.debut + b.duree);
    }
    // dans l'écran, la ligne de temps défile de gauche à droite : son cadre prend la hauteur de ses pistes
    if (auto *defile = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr))
        defile->setFixedHeight(sizeHint().height() + defile->horizontalScrollBar()->sizeHint().height() + 2);
    updateGeometry();
    update();
}

QSize LigneDeTemps::sizeHint() const {
    // la place de tout le montage, et un tiers de plus pour glisser au-delà de la fin
    return QSize(largeur_noms() + (int)((fin_ + qMax(60, fin_ / 3)) * ppi_) + 8, haut_regle() + (pistes_ + 1) * haut_piste() + 4);
}
QSize LigneDeTemps::minimumSizeHint() const { return sizeHint(); }   // tout le montage : le cadre défile, il ne serre pas

// Les pistes se montrent de la première, en haut, à la dernière, plus une bande vide pour en poser sur une nouvelle.
int LigneDeTemps::piste_de(int y) const {
    return qBound(1, (y - haut_regle()) / haut_piste() + 1, pistes_ + 1);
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

QPoint LigneDeTemps::point_de(int piste, int image) const {
    return QPoint(x_de(image), haut_regle() + (piste - 1) * haut_piste() + haut_piste() / 2);
}

LigneDeTemps::Geste LigneDeTemps::geste_sous(const QPoint &p, int *rang) const {
    // l'objet dessiné en dernier est dessus : on le cherche à rebours
    for (int k = blocs_.size() - 1; k >= 0; k--) {
        const QRect r = place(blocs_[k].rang);
        if (!r.adjusted(-3, 0, 3, 0).contains(p)) continue;
        *rang = blocs_[k].rang;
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

void LigneDeTemps::paintEvent(QPaintEvent *) {
    const Theme &t = Theme::courant();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), t.couleur("surface"));
    QFont f = font();
    QFont petite = f;   // le thème donne ses polices en pixels, où pointSizeF() vaut -1
    if (f.pixelSize() > 0) petite.setPixelSize(qMax(10, f.pixelSize() - 2));
    else petite.setPointSizeF(qMax(7.0, f.pointSizeF() - 2));
    // les bandes des pistes, une sur deux plus sombre, et leur numéro à gauche
    for (int k = 1; k <= pistes_ + 1; k++) {
        const int y = haut_regle() + (k - 1) * haut_piste();
        if (k % 2 == 0) p.fillRect(QRect(largeur_noms(), y, width(), haut_piste()), t.couleur("surface-alt"));
        p.setPen(t.couleur("separateur"));
        p.drawLine(0, y, width(), y);
        p.setPen(t.couleur("texte-2"));
        p.setFont(petite);
        if (k <= pistes_) p.drawText(QRect(0, y, largeur_noms() - 6, haut_piste()), Qt::AlignRight | Qt::AlignVCenter, QString::number(k));
    }
    // la règle : un trait toutes les 10 images, un nombre là où il tient
    p.setPen(t.couleur("separateur"));
    p.drawLine(largeur_noms(), haut_regle() - 1, width(), haut_regle() - 1);
    static const int PAS[] = {5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000};
    int pas = PAS[0];   // le plus petit pas qui laisse 60 pixels entre deux nombres
    for (int q : PAS) { pas = q; if (q * ppi_ >= 60) break; }
    for (int i = 0; x_de(i) < width(); i += pas) {
        p.setPen(t.couleur("separateur"));
        p.drawLine(x_de(i), haut_regle() - 6, x_de(i), haut_regle() - 1);
        p.setPen(t.couleur("texte-2"));
        p.drawText(QRect(x_de(i) + 3, 2, 80, haut_regle() - 6), Qt::AlignLeft | Qt::AlignVCenter, QString::number(i));
    }
    p.drawLine(largeur_noms(), 0, largeur_noms(), height());
    // les objets
    p.setFont(f);
    for (const Bloc &b : blocs_) {
        const QRect r = place(b.rang);
        if (glisse_ && b.rang == saisi_) p.setOpacity(0.35);
        p.setPen(QPen(t.couleur("accent"), b.rang == choisi_ ? 3 : 1));
        p.setBrush(t.couleur("fond"));
        p.drawRoundedRect(r, 4, 4);
        p.setPen(t.couleur("texte"));
        p.drawText(r.adjusted(5, 2, -5, -2), Qt::AlignLeft | Qt::AlignVCenter, b.textes.join(QString::fromUtf8(" · ")));
        p.setOpacity(1.0);
    }
    // l'objet qu'on glisse ou qu'on retaille, à son arrivée
    if (glisse_ && bloc(saisi_)) {
        int piste = 1, debut = 0, duree = 1;
        arrivee(&piste, &debut, &duree);
        const QRect r(x_de(debut), haut_regle() + (piste - 1) * haut_piste() + 3, qMax(3, (int)(duree * ppi_)), haut_piste() - 6);
        p.setPen(QPen(t.couleur("accent"), 2, Qt::DashLine));
        p.setBrush(t.couleur("accent-doux"));
        p.drawRoundedRect(r, 4, 4);
        p.setPen(t.couleur("texte"));
        p.setFont(petite);
        p.drawText(r.adjusted(5, 2, -5, -2), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromUtf8("%1 → %2").arg(debut).arg(debut + duree));
    }
}

void LigneDeTemps::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    geste_ = geste_sous(e->position().toPoint(), &saisi_);
    depart_ = courant_ = e->position().toPoint();
    glisse_ = false;
}

void LigneDeTemps::mouseMoveEvent(QMouseEvent *e) {
    if (saisi_ < 0) {
        int rang = -1;
        const Geste g = geste_sous(e->position().toPoint(), &rang);
        setCursor(g == BORD_GAUCHE || g == BORD_DROIT ? Qt::SizeHorCursor : g == DEPLACER ? Qt::OpenHandCursor : Qt::ArrowCursor);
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
    if (e->button() != Qt::LeftButton || saisi_ < 0) return;
    courant_ = e->position().toPoint();
    const int rang = saisi_;
    const bool glisse = glisse_;
    const Bloc *b = bloc(rang);
    int piste = b ? b->piste : 1, debut = b ? b->debut : 0, duree = b ? b->duree : 1;
    if (glisse) arrivee(&piste, &debut, &duree);
    const Geste g = geste_;
    saisi_ = -1;
    glisse_ = false;
    geste_ = AUCUN;
    setCursor(Qt::ArrowCursor);
    choisi_ = rang;
    update();
    if (!glisse || !b) { emit choisir(rang); return; }
    if (piste == b->piste && debut == b->debut && duree == b->duree) return;   // reposé à sa place : rien
    if (g == DEPLACER) emit deplacer(rang, QString("%1|%2").arg(piste).arg(debut));
    else emit retailler(rang, QString("%1|%2").arg(debut).arg(duree));
}

void LigneDeTemps::wheelEvent(QWheelEvent *e) {
    if (!(e->modifiers() & Qt::ControlModifier)) { e->ignore(); return; }   // la molette seule fait défiler
    const double avant = ppi_;
    ppi_ = qBound(0.05, ppi_ * (e->angleDelta().y() > 0 ? 1.25 : 0.8), 24.0);
    if (ppi_ != avant) recalculer();
    e->accept();
}
