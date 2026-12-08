// Le mode « Arranger » : voir arrangement.h
#include "arrangement.h"
#include "vue_ecran.h"
#include <QApplication>
#include <QBoxLayout>
#include <QContextMenuEvent>
#include <QFrame>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QStyle>

namespace {
// La rangée qui porte directement ce contrôle : cherchée dans les rangées de son parent
QLayout *rangee_de(QLayout *l, QWidget *w) {
    if (!l) return nullptr;
    for (int k = 0; k < l->count(); k++) {
        QLayoutItem *i = l->itemAt(k);
        if (i->widget() == w) return l;
        if (QLayout *x = rangee_de(i->layout(), w)) return x;
    }
    return nullptr;
}
QLayout *rangee_de(QWidget *w) { return w && w->parentWidget() ? rangee_de(w->parentWidget()->layout(), w) : nullptr; }

void poser(QLayout *l, int place, QWidget *w) {
    if (auto *f = dynamic_cast<RangeesDeBoutons *>(l)) f->inserer(place, w);
    else if (auto *b = qobject_cast<QBoxLayout *>(l)) b->insertWidget(place, w);
    else l->addWidget(w);
    w->show();
}
const QChar SEP(0x1f);
}

Arrangement::Arrangement(QWidget *fenetre) : QObject(fenetre), fenetre_(fenetre) {
    bandeau_ = new QFrame(fenetre);
    bandeau_->setObjectName("arranger");
    bandeau_->setProperty("message", "occupe");
    auto *l = new QHBoxLayout(bandeau_);
    l->setContentsMargins(14, 8, 14, 8);
    mot_ = new QLabel(texte_chrome(CH_ARRANGER_BANDEAU), bandeau_);
    auto *mot = mot_.data();
    mot->setProperty("message", "occupe");
    l->addWidget(mot);
    auto *o = new QPushButton(texte_chrome(CH_VERSION_ORIGINE), bandeau_);
    bouton_origine_ = o;
    o->setObjectName("arranger-origine");
    auto *t = new QPushButton(texte_chrome(CH_TERMINER), bandeau_);
    bouton_terminer_ = t;
    t->setObjectName("arranger-terminer");
    t->setProperty("role", "principal");
    l->addWidget(o);
    l->addWidget(t);
    connect(o, &QPushButton::clicked, this, &Arrangement::origine);
    connect(t, &QPushButton::clicked, this, &Arrangement::terminer);
    bandeau_->hide();
    fenetre->installEventFilter(this);   // la fenêtre change de taille : le bandeau reste en haut, au milieu
}

// Le bouton « Arranger » se pose sur la ligne du titre, à droite, comme un bouton « à côté du titre » (2.17) : le titre
// seul dans la pile de l'écran passe dans une ligne à lui ; avec un logo, la ligne existe déjà.
static void poser_pres_du_titre(QWidget *titre, QPushButton *b) {
    QLayout *l = rangee_de(titre);
    if (auto *h = qobject_cast<QHBoxLayout *>(l)) { h->addWidget(b, 0, Qt::AlignVCenter); return; }
    auto *pile = qobject_cast<QVBoxLayout *>(l);
    if (!pile) { b->hide(); return; }
    const int q = pile->indexOf(titre);
    pile->removeWidget(titre);
    auto *ligne = new QHBoxLayout;
    ligne->addWidget(titre, 1);
    ligne->addWidget(b, 0, Qt::AlignVCenter);
    pile->insertLayout(q, ligne);
}

void Arrangement::donner(const QString &cle, const QVector<QPushButton *> &mobiles, QWidget *titre) {
    cle_ = cle;
    mobiles_.clear();
    conteneurs_.clear();
    tire_ = nullptr;
    cible_ = nullptr;
    for (QPushButton *b : mobiles) {
        if (!b) continue;
        QLayout *l = rangee_de(b);
        if (!l) continue;
        mobiles_ << b;
        if (!conteneurs_.contains(l)) conteneurs_ << l;
        b->installEventFilter(this);
    }
    origine_ = rangement();
    const QStringList garde = QSettings().value("boutons rangés/" + cle_).toStringList();
    if (!garde.isEmpty()) appliquer(garde);
    if (mobiles_.isEmpty()) en_cours_ = false;
    if (entree_) entree_->deleteLater();
    entree_ = nullptr;
    if (!mobiles_.isEmpty() && titre && titre->parentWidget() && titre->isVisibleTo(titre->parentWidget())) {
        entree_ = new QPushButton(texte_chrome(CH_ARRANGER), titre->parentWidget());
        entree_->setObjectName("arranger-ouvrir");
        entree_->setToolTip(texte_chrome(CH_ARRANGER_AIDE));
        entree_->setFocusPolicy(Qt::NoFocus);
        connect(entree_, &QPushButton::clicked, this, &Arrangement::commencer);
        poser_pres_du_titre(titre, entree_);
    }
    habiller();
}

QStringList Arrangement::rangement() const {
    QStringList r;
    for (int c = 0; c < conteneurs_.size(); c++) {
        QLayout *l = conteneurs_[c];
        if (!l) continue;
        for (int k = 0; k < l->count(); k++)
            if (auto *b = qobject_cast<QPushButton *>(l->itemAt(k)->widget()))
                if (mobiles_.contains(b)) r << QString::number(c) + SEP + nom_du_bouton(b);   // 3.133 : le nom français
    }
    return r;
}

// Chaque bouton nommé va au bout du groupe dit, dans l'ordre donné : l'ordre final est celui de la liste. Un bouton que
// la liste ne nomme pas (le programme a changé depuis) reste où il est ; un nom qui n'existe plus est passé.
void Arrangement::appliquer(const QStringList &rangement) {
    for (const QString &ligne : rangement) {
        const int s = ligne.indexOf(SEP);
        if (s < 0) continue;
        const int c = ligne.left(s).toInt();
        const QString nom = ligne.mid(s + 1);
        if (c < 0 || c >= conteneurs_.size() || !conteneurs_[c]) continue;
        QPushButton *b = nullptr;
        for (const QPointer<QPushButton> &x : mobiles_) if (x && nom_du_bouton(x) == nom) { b = x; break; }
        if (!b) continue;
        if (QLayout *avant = rangee_de(b)) avant->removeWidget(b);
        poser(conteneurs_[c], -1, b);
    }
}

bool Arrangement::deplacer(QPushButton *b, QPushButton *cible, bool apres) {
    if (!b || !cible || b == cible || !mobiles_.contains(b) || !mobiles_.contains(cible)) return false;
    QLayout *vers = rangee_de(cible);
    if (!vers) return false;
    const QStringList avant = rangement();
    if (QLayout *de = rangee_de(b)) de->removeWidget(b);
    poser(vers, vers->indexOf(cible) + (apres ? 1 : 0), b);
    if (rangement() == avant) return false;
    garder();
    return true;
}

void Arrangement::garder() {
    const QStringList r = rangement();
    if (r == origine_) QSettings().remove("boutons rangés/" + cle_);
    else QSettings().setValue("boutons rangés/" + cle_, r);
}

void Arrangement::origine() {
    appliquer(origine_);
    QSettings().remove("boutons rangés/" + cle_);
}

// 3.143 : la langue de session change : le bouton de l'écran et le bandeau suivent (le rangement, lui, se garde sous le français)
void Arrangement::retraduire() {
    if (entree_) {
        entree_->setText(texte_chrome(CH_ARRANGER));
        entree_->setToolTip(texte_chrome(CH_ARRANGER_AIDE));
    }
    if (mot_) mot_->setText(texte_chrome(CH_ARRANGER_BANDEAU));
    if (bouton_origine_) bouton_origine_->setText(texte_chrome(CH_VERSION_ORIGINE));
    if (bouton_terminer_) bouton_terminer_->setText(texte_chrome(CH_TERMINER));
    if (en_cours_) placer_bandeau();
}

void Arrangement::commencer() {
    if (mobiles_.isEmpty()) return;
    en_cours_ = true;
    habiller();
}

void Arrangement::terminer() {
    en_cours_ = false;
    tire_ = nullptr;
    habiller();
}

void Arrangement::habiller() {
    for (const QPointer<QPushButton> &b : mobiles_) {
        if (!b) continue;
        b->setProperty("arranger", en_cours_);
        b->setProperty("cible", false);
        b->setCursor(en_cours_ ? Qt::OpenHandCursor : Qt::ArrowCursor);
        b->style()->unpolish(b);
        b->style()->polish(b);
    }
    if (entree_ && rangee_de(entree_)) entree_->setVisible(!en_cours_);
    bandeau_->setVisible(en_cours_);
    if (en_cours_) { placer_bandeau(); bandeau_->raise(); }
}

void Arrangement::placer_bandeau() {
    bandeau_->adjustSize();
    bandeau_->move(qMax(0, (fenetre_->width() - bandeau_->width()) / 2), 8);
}

QPushButton *Arrangement::mobile_sous(const QPoint &global) const {
    for (const QPointer<QPushButton> &b : mobiles_)
        if (b && b->isVisible() && QRect(b->mapToGlobal(QPoint(0, 0)), b->size()).contains(global)) return b;
    return nullptr;
}

// Lâché hors d'un bouton : la rangée dont le cadre contient le point ; à défaut, la première rangée du groupe sous le point
QLayout *Arrangement::conteneur_sous(const QPoint &global) const {
    for (const QPointer<QLayout> &l : conteneurs_) {
        if (!l || !l->parentWidget()) continue;
        const QRect r(l->parentWidget()->mapToGlobal(l->geometry().topLeft()), l->geometry().size());
        if (r.adjusted(-4, -4, 4, 4).contains(global)) return l;
    }
    for (const QPointer<QLayout> &l : conteneurs_) {
        QWidget *p = l ? l->parentWidget() : nullptr;
        if (p && p != fenetre_ && p->isVisible() && QRect(p->mapToGlobal(QPoint(0, 0)), p->size()).contains(global)
            && p->layout() != l && !p->inherits("QScrollArea") && p->objectName() != "ecran") return l;
    }
    return nullptr;
}

bool Arrangement::eventFilter(QObject *o, QEvent *e) {
    if (o == fenetre_) {
        if (e->type() == QEvent::Resize && en_cours_) placer_bandeau();
        return false;
    }
    auto *b = qobject_cast<QPushButton *>(o);
    if (!b || !mobiles_.contains(b)) return false;
    if (e->type() == QEvent::ContextMenu && !en_cours_) {
        QMenu menu(b);
        QAction *a = menu.addAction(texte_chrome(CH_ARRANGER_BOUTONS));
        if (menu.exec(static_cast<QContextMenuEvent *>(e)->globalPos()) == a) commencer();
        return true;
    }
    if (!en_cours_) return false;
    switch (e->type()) {
    case QEvent::MouseButtonPress:
        if (static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) { tire_ = b; b->setCursor(Qt::ClosedHandCursor); }
        return true;
    case QEvent::MouseMove: {
        if (!tire_) return true;
        QPushButton *c = mobile_sous(static_cast<QMouseEvent *>(e)->globalPosition().toPoint());
        if (c == tire_) c = nullptr;
        if (c != cible_) {
            for (QPushButton *x : {cible_.data(), c}) {
                if (!x) continue;
                x->setProperty("cible", x == c);
                x->style()->unpolish(x);
                x->style()->polish(x);
            }
            cible_ = c;
        }
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (!tire_) return true;
        const QPoint g = static_cast<QMouseEvent *>(e)->globalPosition().toPoint();
        QPushButton *tire = tire_, *c = mobile_sous(g);
        tire_ = nullptr;
        cible_ = nullptr;
        if (c && c != tire) deplacer(tire, c, g.x() > c->mapToGlobal(QPoint(c->width() / 2, 0)).x());
        else if (!c) {
            if (QLayout *l = conteneur_sous(g); l && l != rangee_de(tire)) {
                if (QLayout *de = rangee_de(tire)) de->removeWidget(tire);
                poser(l, -1, tire);
                garder();
            }
        }
        habiller();
        return true;
    }
    case QEvent::MouseButtonDblClick:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::ContextMenu:
        return true;   // en mode « Arranger », un bouton ne fait rien d'autre que se laisser tirer
    default:
        return false;
    }
}
