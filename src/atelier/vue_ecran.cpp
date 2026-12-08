// GrymoiR : l'atelier, le dessin d'un écran.
#include "vue_ecran.h"
#include "agenda.h"
#include "ligne_temps.h"
#include "apercu.h"
#include "relecture.h"
#include "son.h"
extern "C" {
#include "chemins.h"
#include "langues.h"
}
#include <atomic>
#include <QFontInfo>
#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QActionGroup>

#include <QLocale>

#include <QPainter>
#include "theme.h"

#include <QBoxLayout>
#include <QSvgRenderer>
#include <QGridLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QIdentityProxyModel>
#include <QHeaderView>
#include <QLabel>
#include <QImage>
#include <QUrl>
#include <QHash>
#include <QGroupBox>
#include <QTabWidget>
#include <QLineEdit>
#include <QSlider>
#include <cmath>
#include <QRadioButton>
#include <QButtonGroup>
#include <QPlainTextEdit>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDropEvent>
#include <QMimeData>
#include <QTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QLayout>
#include <QScrollArea>
#include <QTableWidget>
#include <QRegularExpression>
#include <QCollator>
#include <QAbstractItemView>
#include <QCalendarWidget>
#include <QDir>
#include <QFileDialog>
#include <QToolButton>
#include <QDate>
#include <QFile>
#include <QFrame>
#include <QTextCharFormat>
#include <QVBoxLayout>



extern "C" {
#include "interface.h"
}

namespace {

// La recherche d'une zone (§ 22.6, 2.40) : sans égard aux majuscules ni aux accents, comme « contient » (§ 16.4).
// « helene » propose « Hélène Rochat ». Le texte comparé est plié : décomposé (NFD), sans ses accents, en minuscules.
QString plier(const QString &t) {
    QString d = t.normalized(QString::NormalizationForm_D), r;
    r.reserve(d.size());
    for (QChar c : d)
        if (c.category() != QChar::Mark_NonSpacing) r += c;
    return r.toCaseFolded();
}

constexpr int ROLE_PLIE = Qt::UserRole + 40;

// Le modèle du menu, tel quel, avec en plus son texte plié : la proposition choisie garde son rang dans le menu.
class TextesPlies : public QIdentityProxyModel {
public:
    using QIdentityProxyModel::QIdentityProxyModel;
    QVariant data(const QModelIndex &i, int role) const override {
        if (role == ROLE_PLIE) return plier(QIdentityProxyModel::data(i, Qt::DisplayRole).toString());
        return QIdentityProxyModel::data(i, role);
    }
};

// Compare la saisie pliée aux textes pliés ; remet dans la zone le texte d'origine, accents compris.
class CompletionSansAccents : public QCompleter {
public:
    using QCompleter::QCompleter;
    QStringList splitPath(const QString &chemin) const override { return {plier(chemin)}; }
    QString pathFromIndex(const QModelIndex &i) const override { return i.data(Qt::DisplayRole).toString(); }
};

}   // namespace

QPair<QString, QString> teinte_etiquette(QChar lettre) {
    static const QHash<QChar, QPair<QString, QString>> teintes = {
        {'b', {"#dbe8f7", "#1d4f8c"}}, {'v', {"#d7f0dd", "#1e5b2e"}}, {'t', {"#d3efec", "#0f5b55"}},
        {'p', {"#e9def5", "#5b2a86"}}, {'g', {"#e6e6e6", "#3d3d3d"}}, {'r', {"#f9dcda", "#8c1d18"}},
        {'o', {"#fde6cc", "#7a3d00"}}};
    return teintes.value(lettre);
}

QString lien_html(const QString &valeur, int lien) {
    if (lien == LIEN_COURRIEL && !valeur.isEmpty())
        return "<a href=\"mailto:" + QString::fromLatin1(QUrl::toPercentEncoding(valeur, "@+")) + "\">" + valeur.toHtmlEscaped() + "</a>";
    if (lien == LIEN_WEB && (valeur.startsWith("http://") || valeur.startsWith("https://")))
        return "<a href=\"" + valeur.toHtmlEscaped() + "\">" + valeur.toHtmlEscaped() + "</a>";
    return QString();
}

void montrer_image(QLabel *l, const QByteArray &octets, const QString &repli, int largeur, int hauteur) {
    QPixmap p;
    if (octets.isEmpty() || !p.loadFromData(octets)) {
        l->setPixmap(QPixmap());
        l->setText(repli);
        return;
    }
    const qreal densite = l->devicePixelRatioF();
    const int lmax = largeur > 0 ? largeur : 480, hmax = hauteur > 0 ? hauteur : 320;
    if (p.width() > lmax || p.height() > hmax)
        p = p.scaled(qRound(lmax * densite), qRound(hmax * densite), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    else
        p = p.scaled(qRound(p.width() * densite), qRound(p.height() * densite), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    p.setDevicePixelRatio(densite);
    l->setText(QString());
    l->setPixmap(p);
}

// « , en curseur » (3.141) : le curseur d'un champ se place sur la valeur écrite, sans rien envoyer
void suivre_curseur(QLineEdit *champ) {
    auto *g = champ ? qobject_cast<QSlider *>(champ->property("curseur").value<QObject *>()) : nullptr;
    if (!g) return;
    QString s = champ->text();
    s.remove(' ').remove('\'').replace(',', '.').replace(QString::fromUtf8("−"), "-");
    bool ok = false;
    const double v = s.toDouble(&ok), bas = g->property("bas").toDouble(), pas = g->property("pas").toDouble();
    if (!ok || pas <= 0) return;
    const QSignalBlocker b(g);
    g->setValue(qBound(g->minimum(), (int)std::lround((v - bas) / pas), g->maximum()));
}

// « en interrupteur » (§ 22.6) : une case à cocher dessinée en interrupteur, un rail et un bouton ; le câblage d'une case
// (toggled, setChecked) reste le même.
namespace {
class Interrupteur : public QCheckBox {
public:
    explicit Interrupteur(const QString &texte) : QCheckBox(texte) { setObjectName("interrupteur"); }
    QSize sizeHint() const override {
        const QSize t = fontMetrics().size(Qt::TextSingleLine, text());
        return QSize(44 + 8 + t.width(), qMax(24, t.height() + 4));
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF rail(1, (height() - 22) / 2.0, 42, 22);
        const QColor accent = palette().color(QPalette::Highlight);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? accent : palette().color(QPalette::Mid));
        if (!isEnabled()) p.setOpacity(0.5);
        p.drawRoundedRect(rail, 11, 11);
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF(isChecked() ? rail.right() - 20 : rail.left() + 2, rail.top() + 2, 18, 18));
        p.setOpacity(1);
        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(QRect(52, 0, width() - 52, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
        if (hasFocus()) {
            p.setPen(QPen(accent, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(rail.adjusted(-2, -2, 2, 2), 13, 13);
        }
    }
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }
};
}  // namespace

void taille_du_titre(QLabel *titre, int taille) {
    if (!titre) return;
    titre->setStyleSheet(QString());
    if (!taille) return;
    const int px = QFontInfo(titre->font()).pixelSize();
    // sur la taille du thème pour un titre d'écran (20 px), pas sur la police de l'application (14 px), que le libellé
    // porte encore avant que la feuille ne s'applique : « en grand » faisait 22 px au lieu de 32 (2.17 : 40 px, gras)
    (void)px;
    titre->setStyleSheet(taille > 0 ? QString("font-size: 40px; font-weight: 700;") : QString("font-size: 15px;"));
}

double nombre_affiche(const QString &t) {
    QString b;
    for (QChar c : t) {
        if (c.isDigit() || c == '-' || c == '.') b += c;
        else if (c == ',') b += '.';
    }
    return b.toDouble();
}

Graphique::Graphique(bool s, QWidget *parent) : QWidget(parent), secteurs(s) {
    setObjectName("graphique");
    setMinimumSize(160, 100);
    noms = {QString::fromUtf8("…"), QString::fromUtf8("…"), QString::fromUtf8("…")};   // l'aperçu, sans données
    vals = {3, 2, 1};
}

void Graphique::donner(const QStringList &l, const QVector<double> &v) {
    exemple = false;
    noms = l;
    vals = v;
    updateGeometry();
    update();
}

QSize Graphique::sizeHint() const { return QSize(420, secteurs ? 220 : qMax(100, (int)noms.size() * 30 + 16)); }

void Graphique::paintEvent(QPaintEvent *) {
    static const char *const teintes[] = {"#2f6f8f", "#c0633a", "#5a8f3c", "#8f5aa8", "#c49a2c", "#3c8f86", "#a84a6a", "#6a6a6a"};
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (exemple) p.setOpacity(0.35);   // l'aperçu : un exemple, pas des données
    const QColor texte = palette().color(QPalette::WindowText);
    if (noms.isEmpty()) { p.setPen(texte); p.drawText(rect(), Qt::AlignCenter, QString::fromUtf8("Aucune donnée.")); return; }
    double max = 0, total = 0;
    for (double v : vals) { max = qMax(max, v); if (v > 0) total += v; }
    if (secteurs) {
        const int d = qMin(height() - 16, width() / 2 - 16);
        const QRectF disque(8, 8, d, d);
        double fait = 0;
        for (int i = 0; i < vals.size() && total > 0; i++) {
            if (vals[i] <= 0) continue;
            p.setBrush(QColor(teintes[i % 8]));
            p.setPen(Qt::NoPen);
            // Qt compte en seizièmes de degré, à partir de trois heures, dans le sens inverse : de midi, dans le sens horaire
            p.drawPie(disque, qRound((90 - fait * 360) * 16), -qRound(vals[i] / total * 360 * 16));
            fait += vals[i] / total;
        }
        for (int i = 0; i < noms.size(); i++) {
            const int y = 8 + i * 24;
            p.setBrush(QColor(teintes[i % 8]));
            p.setPen(Qt::NoPen);
            p.drawRect(d + 24, y, 14, 14);
            p.setPen(texte);
            p.drawText(d + 46, y + 12, noms[i] + " : " + QLocale().toString(vals.value(i)));
        }
        return;
    }
    const int gauche = qMin(140, width() / 3), large = width() - gauche - 64;
    for (int i = 0; i < noms.size(); i++) {
        const int y = 8 + i * 30;
        p.setPen(texte);
        p.drawText(QRect(0, y, gauche - 8, 20), Qt::AlignRight | Qt::AlignVCenter, noms[i]);
        const double l = max > 0 && vals.value(i) > 0 ? large * vals[i] / max : 0;
        p.fillRect(QRectF(gauche, y, l, 20), QColor(teintes[0]));
        p.drawText(QRectF(gauche + l + 6, y, 60, 20), Qt::AlignLeft | Qt::AlignVCenter, QLocale().toString(vals.value(i)));
    }
}

QSize taille_placee(QWidget *w, int largeur, int hauteur) {
    QSize t = w->sizeHint().expandedTo(w->minimumSizeHint());
    if (largeur > 0) t.setWidth(largeur);
    if (hauteur > 0) t.setHeight(hauteur);
    return t;
}

// « en position libre : » (§ 22.9) : une toile, dont chaque enfant a sa géométrie ; elle mesure ce qu'ils occupent.
namespace {
class Toile : public QWidget {
public:
    Toile() { setObjectName("toile"); }
    QSize sizeHint() const override { return minimumSizeHint(); }
    QSize minimumSizeHint() const override {
        QRect r;
        for (QObject *o : children())
            if (auto *w = qobject_cast<QWidget *>(o); w && !w->isHidden() && w->property("place").toBool()) r |= w->geometry();
        return QSize(r.right() + 1, r.bottom() + 1).expandedTo(QSize(1, 1));
    }
};
}  // namespace

// Un élément de menu (§ 22.12) : l'action suit l'état du bouton invisible qui porte son événement.
namespace {
class MiroirDAction : public QObject {
public:
    MiroirDAction(QAction *a, QObject *parent) : QObject(parent), action(a) {}
    bool eventFilter(QObject *o, QEvent *ev) override {
        auto *w = static_cast<QWidget *>(o);
        if (ev->type() == QEvent::EnabledChange) action->setEnabled(w->isEnabled());
        else if (ev->type() == QEvent::ShowToParent || ev->type() == QEvent::HideToParent) action->setVisible(!w->isHidden());
        return false;
    }
private:
    QAction *action;
};
}  // namespace

// La langue du chrome : posée par l'exécution (un autre fil que celui de l'écran), lue au dessin
static std::atomic<int> langue_chrome_courante{LANGUE_FRANCAIS};

void definir_langue_chrome(const QString &code) {
    const QByteArray c = code.toUtf8();
    const Langue l = langue_par_nom(c.constData());
    langue_chrome_courante = l == LANGUE_AUCUNE ? (int)LANGUE_FRANCAIS : (int)l;
}

Langue langue_du_chrome() { return (Langue)langue_chrome_courante.load(); }

QString texte_chrome(ChromeId id) { return QString::fromUtf8(chrome(langue_du_chrome(), id)); }

QLocale locale_du_chrome() { return QLocale(QString::fromLatin1(langue_locale(langue_du_chrome()))); }

// Une valeur de fiche (§ 22.3) dans son libellé : le libellé, puis la valeur en étiquette (§ 16.15) ou en lien (§ 22.13).
// Au dessin, et à la bascule de langue (3.143), qui change le libellé.
void montrer_valeur_de_fiche(QLabel *l, const ElementVue &e) {
    const QString valeur = e.texte.mid(e.valeur_depuis);
    QString h = e.texte.left(e.valeur_depuis).toHtmlEscaped();
    const auto p = teinte_etiquette(e.etiquette);
    const QString lien = lien_html(valeur, e.lien);
    if (!p.first.isEmpty())   // le texte riche de QLabel n'arrondit pas : un fond pâle, entouré d'espaces fines
        h += "<span style=\"background-color:" + p.first + ";color:" + p.second + ";font-weight:600\">&#8201;"
             + valeur.toHtmlEscaped() + "&#8201;</span>";
    else if (!lien.isEmpty()) {
        h += lien;
        l->setOpenExternalLinks(true);   // le logiciel de courriel, le navigateur du système
        l->setTextInteractionFlags(Qt::TextBrowserInteraction);
        l->setToolTip(e.lien == LIEN_COURRIEL ? texte_chrome(CH_ECRIRE_A) + valeur : texte_chrome(CH_OUVRIR) + valeur);
    } else h += valeur.toHtmlEscaped();
    l->setText(h);
}

namespace {
// « un choix de langue » (3.143) : le nom du menu pour un lecteur d'écran (et le titre du sous-menu, dans un menu), dans la
// langue en cours, comme le navigateur le dit (src/serveur.c)
QString nom_du_choix_de_langue(const QString &code) {
    const QByteArray c = code.toUtf8();
    const Langue l = langue_par_nom(c.constData());
    return QString::fromUtf8(chrome(l, CH_NOM_CHOIX_LANGUE));
}

// Le menu des langues : chacune dans sa propre langue (« Deutsch »), son code en donnée ; la langue en cours choisie, et
// gardée dans la propriété « langue » (choisir la langue en cours ne fait rien, point 5 de l'étape 4).
QComboBox *choix_de_langue(const ElementVue &e) {
    auto *c = new QComboBox;
    c->setObjectName("choix-langue");
    for (const QString &code : e.choix) {
        const QByteArray o = code.toUtf8();
        const char *nom = langue_autonyme(langue_par_nom(o.constData()));
        c->addItem(nom ? QString::fromUtf8(nom) : code, code);
    }
    c->setCurrentIndex(qMax(0, c->findData(e.texte)));
    c->setProperty("langue", e.texte);
    c->setAccessibleName(nom_du_choix_de_langue(e.texte));
    c->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    return c;
}
}  // namespace

// La hauteur en trop d'un écran va sous son dernier élément : les zones restent serrées les unes sous les autres, sauf
// si une zone haute peut grandir (24 octobre 2026). À l'exécution seulement : l'aperçu de l'onglet Écrans garde sa grille.
void serrer_ecran(QWidget *vue) {
    auto *pile = vue ? qobject_cast<QVBoxLayout *>(vue->layout()) : nullptr;
    if (!pile) return;
    for (int k = 0; k < pile->count(); k++)
        if (QWidget *x = pile->itemAt(k)->widget(); x && (x->sizePolicy().verticalPolicy() & QSizePolicy::ExpandFlag)
                                                      && x->maximumHeight() >= QWIDGETSIZE_MAX) return;
    pile->addStretch(1);
}

VueEcran dessiner_ecran(const QString &titre, const QVector<ElementVue> &elements) {
    return dessiner_ecran(titre, elements, QPixmap(), 0);
}

VueEcran dessiner_ecran(const QString &titre, const QVector<ElementVue> &elements, const QPixmap &logo,
                        int taille_logo) {
    VueEcran r;
    const int n = elements.size();
    r.controles = QVector<QWidget *>(n, nullptr);
    r.tables = QVector<QTableWidget *>(n, nullptr);
    r.zones = QVector<QWidget *>(n, nullptr);
    // Mesures du thème (src/atelier/theme/grymoir-jetons.json) : marges, écarts des blocs, hauteur des lignes.
    const Theme &t = Theme::courant();
    r.vue = new QWidget;
    auto *pile = new QVBoxLayout(r.vue);
    const int marge = t.mesure("marge-ecran");
    pile->setContentsMargins(marge, marge, marge, marge);
    pile->setSpacing(t.mesure("l-un-sous-l-autre"));
    r.titre = new QLabel(titre);
    r.titre->setObjectName("titre-ecran");   // un titre calculé (2.33) le retrouve par ce nom
    r.titre->setTextFormat(Qt::PlainText);
    r.titre->setProperty("niveau", "ecran");   // la taille et la graisse viennent de la feuille du thème
    // sa hauteur naturelle, jamais plus : extensible, il prenait toute la hauteur libre de l'aperçu et s'y centrait
    r.titre->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    r.titre->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    if (logo.isNull() || taille_logo <= 0) {
        pile->addWidget(r.titre);
    } else {   // le logo à gauche du titre, sa hauteur fixée, ses proportions gardées (§ 22.5)
        auto *entete = new QHBoxLayout;
        entete->setSpacing(t.mesure("espace-4"));
        r.logo = new QLabel;
        const qreal densite = r.vue->devicePixelRatioF();
        QPixmap p = logo.scaledToHeight(qRound(taille_logo * densite), Qt::SmoothTransformation);
        p.setDevicePixelRatio(densite);
        r.logo->setPixmap(p);
        r.logo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        entete->addWidget(r.logo);
        entete->addWidget(r.titre, 1);
        pile->addLayout(entete);
    }
    RangeesDeBoutons *flux = nullptr;   // dans un bloc « côte à côte » : des boutons qui passent à la ligne
    QHBoxLayout *rangee = nullptr;   // des boutons qui se suivent : une ligne, en bas à droite (§ 3.3)
    // « Fermer », partout au même endroit (3 novembre 2026) : le dernier bouton de la dernière rangée, en bas à droite de
    // l'écran, où qu'il soit écrit ; seul, sur une rangée à lui. Son rang ne change pas : la machine le connaît toujours.
    QPushButton *fermer = nullptr;
    QHBoxLayout *rangee_finale = nullptr;
    QGridLayout *grille = nullptr;   // des tuiles qui se suivent : une grille (2.15)
    QHBoxLayout *ligne_titre = nullptr;   // la ligne du titre, quand un bouton s'y met (2.17)
    int tuiles_posees = 0;
    // Les conteneurs ouverts : une boîte (« côte à côte », « l'un sous l'autre », un groupe, l'écran) ou une toile
    // (« en position libre : »). Un bloc posé sur une toile y est un widget placé, que sa fin remet à sa taille (§ 22.9).
    struct Niveau { QBoxLayout *boite; QWidget *toile; QWidget *place; int largeur, hauteur; QTabWidget *onglets = nullptr; };
    QVector<Niveau> niveaux = {{pile, nullptr, nullptr, 0, 0}};
    // Pose w dans le conteneur ouvert : sur une toile, à la place de e ; dans une boîte, à la suite.
    auto poser = [&](QWidget *w, const ElementVue &e, int etirement = 0) {
        const Niveau &ici = niveaux.last();
        if (!ici.toile) {
            QWidget *hote = ici.boite->parentWidget();
            if (e.sorte == ELEMENT_LIBRE && hote && ici.boite != pile) {   // dans un conteneur (page, groupe…) : il le remplit
                w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
                ici.boite->addWidget(w, 1);
            } else if (e.sorte == ELEMENT_LIBRE) ici.boite->addWidget(w, 0, Qt::AlignLeft | Qt::AlignTop);
            else ici.boite->addWidget(w, etirement);
            return;
        }
        w->setParent(ici.toile);
        w->setProperty("place", true);
        w->setGeometry(QRect(QPoint(e.gauche, e.haut), taille_placee(w, e.largeur, e.hauteur)));
    };
    auto ouvrir = [&](QWidget *w, QBoxLayout *b, QWidget *toile, const ElementVue &e) {
        const bool sur_toile = niveaux.last().toile != nullptr;
        if (w) poser(w, e, 1);
        else niveaux.last().boite->addLayout(b, 1);
        niveaux.push_back({b, toile, sur_toile ? w : nullptr, e.largeur, e.hauteur});
    };
    QMenuBar *barre = nullptr;    // les menus de l'écran (§ 22.12), en tête, dans la vue et non dans la barre système
    QMenu *menu_ouvert = nullptr;
    for (int k = 0; k < n; k++) {
        const ElementVue &e = elements[k];
        // le choix de langue (3.143) se range comme un bouton : dans la rangée des boutons, sans la couper
        const bool en_rangee = e.sorte == ELEMENT_BOUTON || e.sorte == ELEMENT_LANGUE;
        if (!en_rangee || niveaux.last().toile || e.tuile || e.a_cote_du_titre) rangee = nullptr;
        if (!en_rangee || niveaux.last().toile || e.tuile || e.a_cote_du_titre) flux = nullptr;
        if (!en_rangee && e.sorte != ELEMENT_FIN_DE_BLOC) rangee_finale = nullptr;   // un élément après : plus la fin
        if (e.sorte != ELEMENT_BOUTON || !e.tuile) grille = nullptr;   // une grille de tuiles s'arrête au premier autre élément
        if (e.sorte == ELEMENT_MENU) {   // « le menu « Membres » : » : un menu de la barre, en tête de l'écran (§ 22.12)
            if (!barre) {
                barre = new QMenuBar;
                barre->setNativeMenuBar(false);   // l'écran vit dans la fenêtre de l'atelier : sa barre reste à lui
                pile->insertWidget(0, barre);
            }
            menu_ouvert = barre->addMenu(e.texte);
            continue;
        }
        if (e.sorte == ELEMENT_FIN_DE_BLOC && menu_ouvert) { menu_ouvert = nullptr; continue; }
        if (e.sorte == ELEMENT_LANGUE && menu_ouvert) {
            // 3.143 : le choix de langue dans un menu (§ 22.12) : un sous-menu des langues, cochées ; un menu des langues
            // invisible, qui reçoit les états et que l'exécution câble comme l'autre
            QMenu *sous = menu_ouvert->addMenu(nom_du_choix_de_langue(e.texte));
            QComboBox *c = choix_de_langue(e);
            c->setParent(barre);
            c->setFixedSize(0, 0);
            c->setFocusPolicy(Qt::NoFocus);   // invisible : Tab ne s'y arrête pas
            c->setProperty("element-de-menu", true);
            c->setProperty("menu-langue", QVariant::fromValue<QObject *>(sous));
            auto *groupe = new QActionGroup(sous);
            groupe->setExclusive(true);
            for (int i = 0; i < c->count(); i++) {
                QAction *a = sous->addAction(c->itemText(i));
                a->setCheckable(true);
                a->setChecked(i == c->currentIndex());
                groupe->addAction(a);
                QObject::connect(a, &QAction::triggered, c, [c, i] {
                    c->setCurrentIndex(i);
                    emit c->activated(i);
                });
            }
            QObject::connect(c, &QComboBox::currentIndexChanged, sous, [sous](int i) {
                const QList<QAction *> l = sous->actions();
                if (i >= 0 && i < l.size()) l[i]->setChecked(true);
            });
            c->installEventFilter(new MiroirDAction(sous->menuAction(), c));
            r.controles[k] = c;
            continue;
        }
        if (e.sorte == ELEMENT_BOUTON && menu_ouvert) {
            // un élément de menu : une action, et un bouton invisible qu'elle clique. Le bouton garde le câblage d'un
            // bouton (son événement) et reçoit les états (actif si, visible si), que l'action reflète.
            QAction *action = menu_ouvert->addAction(e.texte);
            auto *b = new QPushButton(e.texte, barre);
            b->setFixedSize(0, 0);
            b->setProperty("element-de-menu", true);
            b->setProperty("action", QVariant::fromValue<QObject *>(action));   // 3.143 : la bascule de langue la renomme
            QObject::connect(action, &QAction::triggered, b, &QPushButton::click);
            b->installEventFilter(new MiroirDAction(action, b));
            r.boutons << b;
            r.controles[k] = b;
            continue;
        }
        if (e.sorte == ELEMENT_LIBRE) {
            auto *toile = new Toile;
            ouvrir(toile, nullptr, toile, e);
            r.controles[k] = toile;
            continue;
        }
        if (e.sorte == ELEMENT_COTE_A_COTE || e.sorte == ELEMENT_L_UN_SOUS_L_AUTRE) {
            QBoxLayout *b = e.sorte == ELEMENT_COTE_A_COTE ? static_cast<QBoxLayout *>(new QHBoxLayout)
                                                           : static_cast<QBoxLayout *>(new QVBoxLayout);
            b->setSpacing(t.mesure(e.sorte == ELEMENT_COTE_A_COTE ? "cote-a-cote" : "l-un-sous-l-autre"));
            QWidget *w = nullptr;
            if (niveaux.last().toile) {   // posé sur une toile : un widget qui porte la boîte
                w = new QWidget;
                w->setObjectName("bloc");
                b->setContentsMargins(0, 0, 0, 0);
                w->setLayout(b);
                r.controles[k] = w;
            }
            ouvrir(w, b, nullptr, e);
            continue;
        }
        if (e.sorte == ELEMENT_ONGLETS) {   // « les onglets : » : un widget d'onglets, placé comme un bloc (§ 22.10)
            auto *tw = new QTabWidget;
            tw->setDocumentMode(true);
            r.controles[k] = tw;
            const bool sur_toile = niveaux.last().toile != nullptr;
            poser(tw, e, 1);
            niveaux.push_back({nullptr, nullptr, sur_toile ? tw : nullptr, e.largeur, e.hauteur, tw});
            continue;
        }
        if (e.sorte == ELEMENT_ONGLET) {   // « l'onglet « Identité » : » : une page, ses éléments l'un sous l'autre
            auto *page = new QWidget;
            page->setProperty("page", true);
            auto *b = new QVBoxLayout(page);
            b->setSpacing(t.mesure("l-un-sous-l-autre"));
            b->setAlignment(Qt::AlignTop);
            if (QTabWidget *tw = niveaux.last().onglets) tw->addTab(page, e.texte);
            r.controles[k] = page;
            niveaux.push_back({b, nullptr, nullptr, 0, 0});
            continue;
        }
        if (e.sorte == ELEMENT_GROUPE) {   // « le groupe « Adresse » : » : un cadre titré, ses éléments l'un sous l'autre (§ 22.7)
            auto *cadre = new QGroupBox(e.texte);
            if (e.inverse) cadre->setProperty("role", "inverse");   // 2.18 : fond d'accent, texte clair (feuille du thème)
            auto *b = new QVBoxLayout(cadre);
            b->setSpacing(t.mesure("l-un-sous-l-autre"));
            r.controles[k] = cadre;
            if (niveaux.last().toile) ouvrir(cadre, b, nullptr, e);
            else { niveaux.last().boite->addWidget(cadre); niveaux.push_back({b, nullptr, nullptr, 0, 0}); }
            continue;
        }
        if (e.sorte == ELEMENT_FIN_DE_BLOC) {
            if (niveaux.size() <= 1) continue;
            const Niveau fin = niveaux.takeLast();
            // une colonne (« l'un sous l'autre ») à côté d'une plus haute : ses zones restent en haut, serrées ; sans
            // ce ressort, Qt répartissait la hauteur en trop entre elles, et la colonne courte s'étirait (27 octobre 2026)
            if (!fin.toile && !fin.onglets && qobject_cast<QVBoxLayout *>(fin.boite)
                && qobject_cast<QHBoxLayout *>(niveaux.last().boite))
                fin.boite->addStretch(1);
            if (fin.toile) fin.toile->updateGeometry();
            if (fin.place) {   // rempli : sa taille naturelle est connue maintenant
                if (fin.boite) fin.boite->activate();
                if (fin.onglets) fin.onglets->adjustSize();
                fin.place->resize(taille_placee(fin.place, fin.largeur, fin.hauteur));
            }
            if (niveaux.last().toile) niveaux.last().toile->updateGeometry();
            continue;
        }
        QBoxLayout *ici = niveaux.last().boite;
        QWidget *const toile = niveaux.last().toile;
        auto poser_ici = [&](QWidget *w, int etirement = 0) { poser(w, e, etirement); };
#define poser poser_ici
        // Un bouton (ou le choix de langue) à la suite des précédents : la rangée en bas à droite, ou sa place (§ 22.9)
        auto ranger_en_bouton = [&](QWidget *b) {
            // Dans un bloc « côte à côte », les boutons d'un groupe passent à la ligne selon la place (5 décembre 2026) : dix
            // boutons d'affilée rendaient le banc de montage plus large que la fenêtre, et tout l'écran défilait de côté
            if (!toile) {
                bool cote_a_cote = false;
                for (const auto &niv : niveaux)
                    if (qobject_cast<QHBoxLayout *>(niv.boite)) cote_a_cote = true;
                if (cote_a_cote) {
                    if (!flux) {
                        flux = new RangeesDeBoutons(t.mesure("espace-2"));
                        ici->addLayout(flux);
                    }
                    flux->addWidget(b);
                    return;
                }
            }
            if (!rangee && !toile) {
                rangee = new QHBoxLayout;
                rangee->setSpacing(t.mesure("espace-2"));
                rangee->addStretch(1);
                ici->addLayout(rangee);
            }
            if (toile) poser(b); else { rangee->addWidget(b); rangee_finale = rangee; }   // en position libre : chaque bouton à sa place (§ 22.9)
        };
        if (e.sorte == ELEMENT_LANGUE) {   // « un choix de langue » (3.143) : un menu des langues, rangé comme un bouton
            QComboBox *c = choix_de_langue(e);
            r.controles[k] = c;
            ranger_en_bouton(c);
        } else if (e.sorte == ELEMENT_ECOUTES) {   // « les écoutes des postes conservés » (2.70) : un bandeau par poste, à l'exécution
            auto *cadre = new QWidget;
            cadre->setObjectName("ecoutes");
            auto *pile = new QVBoxLayout(cadre);
            pile->setContentsMargins(0, 0, 0, 0);
            pile->setSpacing(t.mesure("espace-2"));
            auto *l = new QLabel(QString::fromUtf8("Les écoutes des %1s : un bandeau par objet, à l'exécution").arg(e.texte));
            l->setTextFormat(Qt::PlainText);
            l->setWordWrap(true);
            l->setObjectName("ecoute-apercu");
            pile->addWidget(l);
            cadre->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
            poser(cadre);
            r.controles[k] = cadre;
        } else if (e.sorte == ELEMENT_ECOUTE) {   // « une écoute « Stryker » » (2.69) : un cadre ; l'exécution y pose le bandeau
            auto *cadre = new QFrame;
            cadre->setObjectName("ecoute");
            cadre->setFrameShape(QFrame::StyledPanel);
            cadre->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);   // sa hauteur, pas plus : la liste prend le reste
            auto *pile = new QVBoxLayout(cadre);
            pile->setContentsMargins(t.mesure("espace-2"), t.mesure("espace-2"), t.mesure("espace-2"), t.mesure("espace-2"));
            auto *l = new QLabel(QString::fromUtf8("Écoute « %1 » : l'entrée son, le niveau et le seuil, à l'exécution").arg(e.texte));
            l->setTextFormat(Qt::PlainText);
            l->setWordWrap(true);
            l->setObjectName("ecoute-apercu");
            pile->addWidget(l);
            poser(cadre);
            r.controles[k] = cadre;
        } else if (e.sorte == ELEMENT_IMAGE) {   // « l'image « plan.png » » (§ 22.8) : sa taille, sans dépasser 480 × 320
            auto *l = new QLabel;
            montrer_image(l, e.octets, e.texte, e.largeur, e.hauteur);   // sans le fichier : son nom
            l->setToolTip(e.texte);
            poser(l);
            r.controles[k] = l;
        } else if (e.sorte == ELEMENT_TEXTE && e.valeur_depuis > 0 && e.valeur_depuis <= e.texte.size() && !e.octets.isEmpty()) {
            // une image ou un son d'une fiche déduite (§ 15.7) : le libellé et le nom, puis l'image ou le lecteur
            auto *boite = new QWidget;
            auto *pile = new QVBoxLayout(boite);
            pile->setContentsMargins(0, 0, 0, 0);
            pile->setSpacing(t.mesure("espace-1"));
            auto *l = new QLabel(e.texte);
            l->setTextFormat(Qt::PlainText);
            l->setWordWrap(true);
            pile->addWidget(l);
            if (!octets_de_son(e.octets)) {   // une image ; une image illisible ici montre son nom
                auto *i = new QLabel;
                montrer_image(i, e.octets, e.texte.mid(e.valeur_depuis));
                pile->addWidget(i);
            } else {
                auto *lecteur = new LecteurSon;
                lecteur->setObjectName("lecteur-fiche");
                lecteur->donner(e.octets, e.texte.mid(e.valeur_depuis));
                pile->addWidget(lecteur);
            }
            poser(boite);
            r.controles[k] = boite;
        } else if (e.sorte == ELEMENT_TEXTE && e.valeur_depuis > 0 && e.valeur_depuis <= e.texte.size()) {
            // une valeur de fiche (§ 22.3) : le libellé, puis la valeur en étiquette (§ 16.15) ou en lien (§ 22.13)
            auto *l = new QLabel;
            l->setWordWrap(true);
            l->setTextFormat(Qt::RichText);
            montrer_valeur_de_fiche(l, e);
            poser(l);
            r.controles[k] = l;
        } else if (e.sorte == ELEMENT_TEXTE) {
            auto *l = new QLabel(e.texte);
            l->setTextFormat(Qt::PlainText);   // 3.133 : une traduction (« <b>x</b> ») s'affiche telle qu'écrite, jamais en HTML
            l->setWordWrap(true);
            if (e.capitales) {   // 2.20 : capitales espacées, petites, en couleur secondaire (feuille du thème)
                l->setProperty("niveau", "capitales");
                QFont f = l->font();
                f.setCapitalization(QFont::AllUppercase);
                f.setLetterSpacing(QFont::PercentageSpacing, 116);
                l->setFont(f);
            }
            poser(l);
            r.controles[k] = l;
        } else if (e.sorte == ELEMENT_ZONE) {   // les contrôles des formulaires (docs/v2.md, § 10)
            QWidget *w;
            if (e.multiple) {   // des choix multiples : une case par objet (§ 22.1) ; l'aperçu, sans données, en montre une
                w = new QWidget;
                w->setProperty("multiple", true);
                auto *f = new QHBoxLayout(w);
                f->setContentsMargins(0, 0, 0, 0);
                f->setSpacing(t.mesure("espace-4"));
                const QStringList choix = e.choix.isEmpty() ? QStringList{QString::fromUtf8("…")} : e.choix;
                for (const QString &c : choix) {
                    auto *b = new QCheckBox(c);
                    b->setProperty("cle", c);
                    f->addWidget(b);
                }
                f->addStretch(1);
            }
            else if (e.type == "vrai ou faux" && e.interrupteur) w = new Interrupteur(e.texte);   // § 22.6
            else if (e.type == "vrai ou faux") w = new QCheckBox(e.texte);   // la case porte son libellé : un clic dessus la coche
            else if (e.type == "fichier" || e.type == "image" || e.type == "son") {   // une zone de fichier, d'image ou de son : choisir un fichier
                auto *b = new QPushButton(texte_chrome(CH_CHOISIR_FICHIER));
                b->setProperty("fichier", true);
                b->setProperty("image", e.type == "image");
                b->setProperty("son", e.type == "son");   // l'exécution y ajoute « Écouter » et « Enregistrer » (§ 15.7)
                w = b;
            }
            else if (en_boutons_radio(e)) {   // « (« actif », « suspendu » ou « retiré ») » : tous visibles d'un coup (§ 22.7)
                w = new QWidget;
                w->setProperty("radios", true);
                auto *rang = new QHBoxLayout(w);
                rang->setContentsMargins(0, 0, 0, 0);
                rang->setSpacing(t.mesure("espace-4"));
                auto *groupe = new QButtonGroup(w);
                groupe->setExclusive(true);
                QStringList valeurs = e.choix;
                if (e.facultatif) valeurs.prepend(QString());   // « — » : la zone reste absente
                for (const QString &v : valeurs) {
                    auto *b = new QRadioButton(v.isEmpty() ? QString::fromUtf8("—") : v);
                    b->setProperty("valeur", v);
                    if (v.isEmpty()) b->setToolTip(texte_chrome(CH_AUCUNE_VALEUR));
                    groupe->addButton(b);
                    rang->addWidget(b);
                }
                rang->addStretch(1);
            } else if (!e.choix.isEmpty() || e.recherche || e.objets) {
                auto *m = new QComboBox;
                m->addItem(QString());
                m->addItems(e.choix);
                if (e.recherche || e.choix.size() > RECHERCHE_AU_DELA) {
                    // « avec recherche », ou beaucoup d'objets : on tape, les objets qui contiennent la saisie sont proposés,
                    // sans égard aux majuscules ni aux accents (2.40)
                    m->setEditable(true);
                    m->setInsertPolicy(QComboBox::NoInsert);
                    auto *plies = new TextesPlies(m);
                    plies->setSourceModel(m->model());
                    auto *completion = new CompletionSansAccents(plies, m);
                    completion->setCompletionRole(ROLE_PLIE);
                    completion->setFilterMode(Qt::MatchContains);
                    completion->setCompletionMode(QCompleter::PopupCompletion);
                    completion->setCaseSensitivity(Qt::CaseInsensitive);
                    completion->setMaxVisibleItems(12);
                    m->setCompleter(completion);
                    m->lineEdit()->setPlaceholderText(texte_chrome(CH_TAPE_POUR_CHERCHER));
                    m->setProperty("recherche", true);
                }
                w = m;
            } else if (e.plusieurs_lignes) {   // « sur plusieurs lignes » (§ 22.6) : Tab passe à la suite, Entrée va à la ligne
                auto *p = new QPlainTextEdit;
                p->setProperty("role", "zone");   // atelier 1.88 : bordée comme une zone d'une ligne (theme/grymoir.qss.modele)
                installer_relecture(p);   // un texte transcrit : nombres et mots douteux surlignés (§ 15.8)
                p->setTabChangesFocus(true);
                p->setMinimumHeight(p->fontMetrics().lineSpacing() * 4 + 2 * p->frameWidth() + 8);
                if (e.hauteur <= 0)   // une hauteur dite (§ 22.9) se prend entière ; sinon, huit lignes au plus
                    p->setMaximumHeight(p->fontMetrics().lineSpacing() * 8 + 2 * p->frameWidth() + 8);
                w = p;
            } else w = new QLineEdit;
            if (e.lecture_seule) {   // « en lecture seule » : montrée, sélectionnable, jamais modifiée
                if (auto *l = qobject_cast<QLineEdit *>(w)) l->setReadOnly(true);
                else if (auto *p = qobject_cast<QPlainTextEdit *>(w)) p->setReadOnly(true);
                else w->setEnabled(false);
                w->setProperty("lecture-seule", true);
            }
            r.zones[k] = w;
            auto *conteneur = new QWidget;   // le libellé et le contrôle, un seul élément à choisir dans l'aperçu
            auto *rang = new QVBoxLayout(conteneur);   // le libellé au-dessus du contrôle (maquette, § 5 et 8)
            rang->setContentsMargins(0, 0, 0, 0);
            rang->setSpacing(t.mesure("espace-1"));
            if (!qobject_cast<QCheckBox *>(w)) {
                // une zone à remplir avant d'agir porte un astérisque (§ 22.6) ; une case a toujours une valeur
                const bool requise = !e.facultatif && !e.lecture_seule;
                auto *libelle = new QLabel(requise ? e.texte + QString::fromUtf8(" *") : e.texte);
                libelle->setTextFormat(Qt::PlainText);
                if (requise) libelle->setToolTip(texte_chrome(CH_OBLIGATOIRE));
                libelle->setProperty("requise", requise);   // 3.143 : l'astérisque reste à la bascule de langue
                libelle->setProperty("niveau", "etiquette");
                libelle->setBuddy(w);
                // le libellé reste collé à son champ : la place en trop va au champ, jamais au libellé (24 octobre 2026)
                libelle->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
                rang->addWidget(libelle);
            }
            if (auto *le = qobject_cast<QLineEdit *>(w); le && e.type == "date" && !e.lecture_seule)
                ajouter_calendrier(le);   // un calendrier au bout du champ (19 octobre 2026)
            if (auto *le = qobject_cast<QLineEdit *>(w); le && e.dossier && !e.lecture_seule)
                ajouter_choix_dossier(le);   // le sélecteur de dossiers du système au bout du champ (2.32)
            if (auto *le = qobject_cast<QLineEdit *>(w); le && e.type == QString::fromUtf8("vidéo") && !e.lecture_seule)
                ajouter_choix_video(le);   // atelier 1.37 : le sélecteur de fichiers au bout d'une zone (vidéo)
            if (!e.lecture_seule && (e.type == "texte" || e.type == QString::fromUtf8("vidéo"))
                && (qobject_cast<QLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w)))
                accepter_fichiers_deposes(w);   // atelier 1.37 : un fichier glissé depuis le bureau y laisse son chemin
            if (auto *le = qobject_cast<QLineEdit *>(w)) {   // courriel, téléphone, adresse web : le bon clavier (§ 16.1)
                if (e.type == "courriel") le->setInputMethodHints(Qt::ImhEmailCharactersOnly);
                else if (e.type == QString::fromUtf8("téléphone")) le->setInputMethodHints(Qt::ImhDialableCharactersOnly);
                else if (e.type == "adresse web") le->setInputMethodHints(Qt::ImhUrlCharactersOnly);
            }
            if (e.masque)   // « masqué » (§ 22.6) : la frappe cachée
                if (auto *le = qobject_cast<QLineEdit *>(w)) {
                    le->setEchoMode(QLineEdit::Password);
                    le->setProperty("masque", true);
                }
            if (e.largeur_caracteres > 0) {   // « large de 12 caractères » (2.34) : la largeur de N caractères moyens, et les marges
                if (auto *le = qobject_cast<QLineEdit *>(w)) {
                    const QFontMetrics fm(le->font());
                    const QMargins m = le->textMargins();
                    le->setFixedWidth(fm.averageCharWidth() * e.largeur_caracteres + m.left() + m.right() + 2 * t.mesure("espace-3") + 4);
                } else if (auto *liste = qobject_cast<QComboBox *>(w)) {   // une liste de choix ou d'objets aussi (31 octobre 2026)
                    const QFontMetrics fm(liste->font());
                    liste->setFixedWidth(fm.averageCharWidth() * e.largeur_caracteres + 2 * t.mesure("espace-3") + 40);
                }
            }
            else if (!e.place && !e.plusieurs_lignes && e.largeur == 0) {
                // sans largeur écrite, une zone ne prend plus toute la colonne : une largeur selon son type (24 octobre 2026)
                int car = 0;
                if (e.type == "texte" || e.type == "courriel" || e.type == "adresse web" || e.type == "mot de passe"
                    || e.type == QString::fromUtf8("vidéo")) car = 40;   // vidéo (3.68) : un chemin
                else if (e.type == "téléphone") car = 18;
                else if (e.type == "nombre" || e.type == "nombre entier" || e.type == "montant") car = 14;
                else if (e.type == "date") car = 16;
                else if (e.type == "heure") car = 9;
                // une liste de choix ou d'objets (un patient, un soin) : comme un texte, plus toute la colonne (31 octobre 2026)
                else if (qobject_cast<QComboBox *>(w)) car = 40;
                if (car) {
                    const QFontMetrics fm(w->font());
                    w->setMaximumWidth(fm.averageCharWidth() * car + 2 * t.mesure("espace-3") + 40);
                }
            }
            if (e.longueur_max > 0) {   // « au plus N caractères » (§ 22.6) : la frappe s'arrête là
                if (auto *le = qobject_cast<QLineEdit *>(w)) le->setMaxLength(e.longueur_max);
            }
            if (!e.indication.isEmpty()) {   // l'indication (§ 22.6) : plus petite, plus pâle, sous le libellé
                auto *ind = new QLabel(e.indication);
                ind->setTextFormat(Qt::PlainText);
                ind->setObjectName("indication");
                ind->setWordWrap(true);
                const QFont f = ind->font();   // la taille passe par la feuille de style, en pixels comme le thème : un
                                               // setPointSizeF ici recevait -0,9 et Qt le signalait (10 novembre 2026)
                QPalette pal = ind->palette();
                QColor c = pal.color(QPalette::WindowText);
                c.setAlphaF(0.7);
                pal.setColor(QPalette::WindowText, c);
                ind->setPalette(pal);
                ind->setStyleSheet(QString("font-size: %1px;").arg(qRound(QFontInfo(f).pixelSize() * 0.9)));
                rang->addWidget(ind);
            }
            if (auto *champ = qobject_cast<QLineEdit *>(w); champ && !e.curseur.isEmpty()) {
                // « , en curseur » (3.141) : le curseur, puis le champ, étroit, qui reste la zone : la machine lui donne sa
                // valeur et en reçoit le changement ; le curseur le suit et le tient. Lâché (ou bougé au clavier), le curseur
                // valide le champ comme une frappe : un seul événement par geste.
                const QStringList c = e.curseur.split(QChar(0x1f));
                const double bas = c.value(0).toDouble(), haut = c.value(1).toDouble();
                const bool entier = e.type == "nombre entier";
                double pas = c.value(2).toDouble();
                if (pas <= 0) pas = entier ? 1 : (haut - bas) / 100;
                int decimales = 0;   // celles du pas : « 0.05 », deux ; le pas choisi, celles qu'il lui faut
                if (c.value(2).contains('.')) decimales = c.value(2).section('.', 1).size();
                else if (!entier) while (decimales < 6 && std::fabs(pas * std::pow(10, decimales) - std::round(pas * std::pow(10, decimales))) > 1e-9) decimales++;
                const int crans = qMax(1, (int)std::lround((haut - bas) / pas));
                auto *glissiere = new QSlider(Qt::Horizontal);
                glissiere->setObjectName("curseur");
                glissiere->setRange(0, crans);
                glissiere->setSingleStep(1);
                glissiere->setPageStep(qMax(1, crans / 10));
                glissiere->setAccessibleName(e.texte);
                champ->setMaximumWidth(QFontMetrics(champ->font()).averageCharWidth() * 8 + 2 * t.mesure("espace-3"));
                auto ecrire = [bas, pas, decimales](int i) {
                    QString s = QString::number(bas + i * pas, 'f', decimales);
                    if (s.contains('.')) { while (s.endsWith('0')) s.chop(1); if (s.endsWith('.')) s.chop(1); }
                    if (s == "-0") s = "0";
                    return s.replace('.', ',').replace('-', QString::fromUtf8("−"));
                };
                glissiere->setProperty("bas", bas);
                glissiere->setProperty("pas", pas);
                champ->setProperty("curseur", QVariant::fromValue<QObject *>(glissiere));
                QObject::connect(champ, &QLineEdit::textChanged, glissiere, [champ] { suivre_curseur(champ); });
                QObject::connect(glissiere, &QSlider::valueChanged, champ, [champ, glissiere, ecrire](int i) {
                    champ->setText(ecrire(i));
                    champ->setModified(true);
                    if (!glissiere->isSliderDown()) emit champ->editingFinished();   // le clavier, un clic dans le rail
                });
                QObject::connect(glissiere, &QSlider::sliderReleased, champ, [champ] { emit champ->editingFinished(); });
                suivre_curseur(champ);
                auto *ligne = new QHBoxLayout;
                ligne->setSpacing(t.mesure("espace-2"));
                ligne->addWidget(glissiere, 1);
                ligne->addWidget(champ);
                if (!e.unite.isEmpty()) {
                    auto *u = new QLabel(e.unite);
                    u->setTextFormat(Qt::PlainText);
                    u->setObjectName("unite");
                    ligne->addWidget(u);
                }
                rang->addLayout(ligne);
            } else if (!e.unite.isEmpty()) {   // l'unité, d'un côté ou de l'autre du champ (§ 22.6)
                auto *ligne = new QHBoxLayout;
                ligne->setSpacing(t.mesure("espace-1"));
                auto *u = new QLabel(e.unite);
                u->setTextFormat(Qt::PlainText);
                u->setObjectName("unite");
                if (e.unite_devant) ligne->addWidget(u);
                ligne->addWidget(w, 1);
                if (!e.unite_devant) ligne->addWidget(u);
                rang->addLayout(ligne);
            } else if (w->property("son").toBool()) {   // un son : le choix de fichier, puis l'écoute et le micro à côté
                auto *ligne = new QWidget;
                ligne->setObjectName("ligne-son");
                auto *h = new QHBoxLayout(ligne);
                h->setContentsMargins(0, 0, 0, 0);
                h->setSpacing(t.mesure("espace-2"));
                h->addWidget(w);
                h->addStretch(1);
                rang->addWidget(ligne);
            } else {
                // seule une zone sur plusieurs lignes prend la hauteur en trop ; les autres gardent la leur, libellé collé
                const bool haute = qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QTextEdit *>(w);
                rang->addWidget(w, haute ? 1 : 0);
            }
            // un contrôle qui ne grandit pas (tous, sauf une zone haute libre de grandir) : son conteneur non plus ; la
            // place en trop va sous le dernier élément, pas entre un libellé et son champ
            if (!(w->sizePolicy().verticalPolicy() & QSizePolicy::ExpandFlag) || w->maximumHeight() < QWIDGETSIZE_MAX)
                conteneur->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
            poser(conteneur);
            r.controles[k] = conteneur;
        } else if (e.sorte == ELEMENT_GRAPHIQUE) {   // « le graphique des tâches conservées, par état » (§ 22.11)
            auto *gr = new Graphique(e.graphique & 2);
            r.controles[k] = gr;
            poser(gr, 1);
        } else if (e.sorte == ELEMENT_LISTE) {
            auto *tab = new QTableWidget(0, e.colonnes.size());
            tab->setHorizontalHeaderLabels(e.colonnes);
            tab->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);   // les titres entiers
            tab->horizontalHeader()->setStretchLastSection(true);
            tab->verticalHeader()->hide();
            tab->verticalHeader()->setDefaultSectionSize(t.mesure("hauteur-ligne"));
            tab->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            tab->setShowGrid(false);   // les lignes se séparent par un trait (feuille du thème), pas par une grille
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
            QFont chiffres = tab->font();   // chiffres de largeur fixe : les colonnes de nombres s'alignent
            chiffres.setFeature(QFont::Tag("tnum"), 1);
            tab->setFont(chiffres);
#endif
            tab->setSelectionBehavior(QAbstractItemView::SelectRows);
            tab->setSelectionMode(QAbstractItemView::SingleSelection);
            tab->setEditTriggers(QAbstractItemView::NoEditTriggers);
            // Un clic sur un titre trie à l'écran, sans toucher au programme (§ 22.1) ; un second clic inverse.
            QObject::connect(tab->horizontalHeader(), &QHeaderView::sectionClicked, tab, [tab](int c) {
                const bool meme = tab->property("tri").isValid() && tab->property("tri").toInt() == c;
                const Qt::SortOrder o = meme && tab->property("ordre").toInt() == Qt::AscendingOrder ? Qt::DescendingOrder
                                                                                                    : Qt::AscendingOrder;
                tab->setProperty("tri", c);
                tab->setProperty("ordre", (int)o);
                tab->horizontalHeader()->setSortIndicatorShown(true);
                tab->horizontalHeader()->setSortIndicator(c, o);
                tab->sortItems(c, o);
                epingler_total(tab);
            });
            r.tables[k] = tab;
            r.controles[k] = tab;
            if (e.support) {   // 3.109 : les pistes de la ligne de temps qui précède ; la table les garde, cachée
                LigneDeTemps *sa_ligne = nullptr;
                for (int q = (int)k - 1; q >= 0 && !sa_ligne; q--)
                    if (r.tables[q]) sa_ligne = qobject_cast<LigneDeTemps *>(r.tables[q]->property("ligne_de_temps").value<QObject *>());
                tab->setFixedHeight(0);
                tab->hide();
                if (sa_ligne) {
                    tab->setParent(sa_ligne);
                    tab->setProperty("pistes_de", QVariant::fromValue<QObject *>(sa_ligne));
                } else
                    poser(tab);
            } else if (e.agenda) {   // 2.74 : la table garde les lignes, cachée ; l'agenda les dessine dans sa grille
                auto *ag = new Agenda;
                tab->setParent(ag);
                tab->setFixedHeight(0);
                tab->hide();
                tab->setProperty("agenda", QVariant::fromValue<QObject *>(ag));
                poser(ag);
            } else if (e.apercu) {   // 3.76 (H5) : la table garde les plans, cachée ; l'aperçu les rend
                auto *ap = new Apercu;
                tab->setParent(ap);
                tab->setFixedHeight(0);
                tab->hide();
                tab->setProperty("apercu", QVariant::fromValue<QObject *>(ap));
                poser(ap);
            } else if (e.ligne_de_temps) {   // 3.69 (H6) : la table garde les lignes, cachée ; la ligne de temps les dessine
                auto *lt = new LigneDeTemps;
                lt->nommer_pistes(e.ligne_de_temps & 2);   // 3.91 : une colonne de fin nomme les pistes
                lt->colorer_selon(e.ligne_de_temps & 4);   // 3.97 : la suivante colore les objets
                lt->donner_fondus(e.ligne_de_temps & 8 ? (e.ligne_de_temps & 16 ? 4 : 2) : 0);   // 3.124 : puis les fondus
                lt->donner_dessin(e.ligne_de_temps & 32);   // 3.136 : les trois toutes dernières, le dessin des plans
                lt->donner_cles(e.ligne_de_temps & 64);     // 3.151 : la toute dernière, les images clés
                lt->permettre_coupe(e.coupe > 0);          // 3.106 : l'onglet de la tête coupe
                tab->setParent(lt);
                tab->setFixedHeight(0);
                tab->hide();
                tab->setProperty("ligne_de_temps", QVariant::fromValue<QObject *>(lt));
                auto *defile = new QScrollArea;   // un long montage défile de gauche à droite
                defile->setObjectName("ligne-de-temps-defile");
                defile->setWidget(lt);
                defile->setWidgetResizable(true);
                defile->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
                defile->setFrameShape(QFrame::NoFrame);
                // le cadre est celui du banc de montage, sombre comme les pistes (palette_montage.h)
                defile->setStyleSheet("QScrollArea#ligne-de-temps-defile, QScrollArea#ligne-de-temps-defile > QWidget { background: #0F0C16; }");
                defile->setFixedHeight(lt->sizeHint().height() + 20);   // la ligne de temps la suit quand ses pistes changent
                poser(defile);
            } else if (e.cartes) {   // 2.19 : la table garde les lignes, cachée ; les cartes se dessinent à chaque relecture
                auto *jeu = new QWidget;
                jeu->setObjectName("cartes");
                auto *g = new QGridLayout(jeu);
                g->setContentsMargins(0, 0, 0, 0);
                g->setSpacing(t.mesure("espace-4"));
                for (int c = 0; c < 3; c++) g->setColumnStretch(c, 1);
                tab->setParent(jeu);
                tab->setFixedHeight(0);   // cachée, et sans hauteur si un « visible si » la remontre
                tab->hide();
                tab->setProperty("cartes", QVariant::fromValue<QObject *>(jeu));
                poser(jeu);
            } else
                poser(tab, 1);
        } else if (e.tuile && !toile) {
            // une tuile (2.15) : grande, son titre et son image en tête, sa description dessous ; des tuiles qui se
            // suivent forment une grille de quatre colonnes
            if (!grille) {
                auto *g = new QWidget;
                grille = new QGridLayout(g);
                grille->setContentsMargins(0, 0, 0, 0);
                grille->setSpacing(t.mesure("espace-4"));
                for (int c = 0; c < 4; c++) grille->setColumnStretch(c, 1);
                ici->addWidget(g);
                tuiles_posees = 0;
            }
            auto *b = new QPushButton;
            if (!e.source.isEmpty()) b->setProperty("source", e.source);   // 3.133 : son nom français
            b->setProperty("role", e.principal ? "tuile-principale" : "tuile");
            b->setAccessibleName(e.texte);
            b->setMinimumHeight(120);
            b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            auto *dedans = new QVBoxLayout(b);
            dedans->setContentsMargins(20, 18, 20, 18);
            auto *tete = new QHBoxLayout;
            auto *titre_tuile = new QLabel(e.texte);
            titre_tuile->setTextFormat(Qt::PlainText);
            titre_tuile->setProperty("niveau", "tuile");
            tete->addWidget(titre_tuile, 1);
            if (!e.octets.isEmpty()) {
                QPixmap p;
                if (!p.loadFromData(e.octets)) {
                    QSvgRenderer rendu(e.octets);
                    if (rendu.isValid()) {
                        QImage image(QSize(66, 66), QImage::Format_ARGB32_Premultiplied);
                        image.fill(Qt::transparent);
                        QPainter peintre(&image);
                        rendu.render(&peintre);
                        peintre.end();
                        p = QPixmap::fromImage(image);
                    }
                }
                if (!p.isNull()) {
                    const qreal densite = b->devicePixelRatioF();
                    QPixmap petit = p.scaledToWidth(qRound(22 * densite), Qt::SmoothTransformation);
                    petit.setDevicePixelRatio(densite);
                    auto *img = new QLabel;
                    img->setPixmap(petit);
                    tete->addWidget(img, 0, Qt::AlignTop);
                }
            }
            dedans->addLayout(tete);
            dedans->addStretch(1);
            if (!e.indication.isEmpty()) {
                auto *d = new QLabel(e.indication);
                d->setTextFormat(Qt::PlainText);
                d->setProperty("niveau", "tuile-description");
                d->setWordWrap(true);
                dedans->addWidget(d);
            }
            for (QLabel *l : b->findChildren<QLabel *>()) l->setAttribute(Qt::WA_TransparentForMouseEvents);
            r.boutons << b;
            r.controles[k] = b;
            grille->addWidget(b, tuiles_posees / 4, tuiles_posees % 4);
            tuiles_posees++;
        } else {
            auto *b = new QPushButton(e.texte);
            if (!e.source.isEmpty()) b->setProperty("source", e.source);   // 3.133 : son nom français, que les gestes visent
            if (e.principal) b->setProperty("role", "principal");   // la feuille du thème : fond d'accent (2.14)
            else if (e.destructif) b->setProperty("role", "danger");   // bordure et texte rouges (2.72)
            r.boutons << b;
            r.controles[k] = b;
            if (e.a_cote_du_titre && !toile) {   // 2.17 : sur la ligne du titre, à droite
                if (!ligne_titre) {
                    for (int q = 0; q < pile->count() && !ligne_titre; q++) {
                        if (pile->itemAt(q)->widget() == r.titre) {   // le titre seul : il passe dans une ligne à lui
                            pile->removeWidget(r.titre);
                            ligne_titre = new QHBoxLayout;
                            ligne_titre->setSpacing(t.mesure("espace-2"));
                            ligne_titre->addWidget(r.titre, 1);
                            pile->insertLayout(q, ligne_titre);
                        } else if (auto *h = qobject_cast<QHBoxLayout *>(pile->itemAt(q)->layout()); h && h->indexOf(r.titre) >= 0)
                            ligne_titre = h;   // avec le logo : la ligne existe déjà
                    }
                }
                if (ligne_titre) { ligne_titre->addWidget(b, 0, Qt::AlignVCenter); continue; }
            }
            if (!toile && !fermer && (e.source.isEmpty() ? e.texte : e.source) == QString::fromUtf8("Fermer")) { fermer = b; continue; }   // posé à la fin
            ranger_en_bouton(b);
        }
    }
#undef poser
    if (fermer) {   // « Fermer » en bas à droite : au bout de la dernière rangée, ou sur une rangée à lui
        if (!rangee_finale) {
            rangee_finale = new QHBoxLayout;
            rangee_finale->setSpacing(t.mesure("espace-2"));
            rangee_finale->addStretch(1);
            pile->addLayout(rangee_finale);
        }
        rangee_finale->addWidget(fermer);
    }
    r.erreur = new QLabel;
    r.erreur->setTextFormat(Qt::PlainText);   // le motif d'un refus, traduit peut-être
    r.erreur->setProperty("message", "erreur");   // le cadre du message d'erreur, selon la feuille du thème
    r.erreur->setWordWrap(true);
    r.erreur->hide();
    pile->insertWidget(1, r.erreur);   // sous le titre : l'utilisateur le voit avant de chercher ce qui a raté
    return r;
}

void retraduire_ecran(QWidget *vue, const QVector<QWidget *> &controles, const QVector<QTableWidget *> &tables,
                      const QVector<QWidget *> &zones, const QString &titre, const QVector<ElementVue> &elements) {
    if (!vue) return;
    if (auto *l = vue->findChild<QLabel *>("titre-ecran")) l->setText(titre);
    QMenuBar *barre = vue->findChild<QMenuBar *>();
    int menus = 0;   // le rang du menu dans la barre (§ 22.12)
    for (int k = 0; k < elements.size(); k++) {
        const ElementVue &e = elements[k];
        QWidget *w = controles.value(k);
        if (e.sorte == ELEMENT_MENU) {
            const QList<QAction *> l = barre ? barre->actions() : QList<QAction *>();
            if (menus < l.size()) l[menus]->setText(e.texte);
            menus++;
            continue;
        }
        if (!w) continue;
        switch (e.sorte) {
        case ELEMENT_BOUTON: {
            auto *b = qobject_cast<QPushButton *>(w);
            if (!b) break;
            if (!e.source.isEmpty()) b->setProperty("source", e.source);   // le français, que les gestes visent, ne change pas
            if (b->property("confirmation").isValid()) {   // la question d'un bouton « à confirmer » (2.65), lue au clic
                b->setProperty("confirmation", e.confirmation);
                b->setProperty("confirmation_mot", e.confirmation_mot);
            }
            if (b->property("role").toString().startsWith("tuile")) {   // une tuile (2.15) : son titre et sa description
                b->setAccessibleName(e.texte);
                for (QLabel *l : b->findChildren<QLabel *>()) {
                    if (l->property("niveau").toString() == "tuile") l->setText(e.texte);
                    else if (l->property("niveau").toString() == "tuile-description") l->setText(e.indication);
                }
                break;
            }
            b->setText(e.texte);
            if (auto *a = qobject_cast<QAction *>(b->property("action").value<QObject *>())) a->setText(e.texte);   // dans un menu
            break;
        }
        case ELEMENT_TEXTE:
            if (auto *l = qobject_cast<QLabel *>(w)) {
                if (e.valeur_depuis > 0 && e.valeur_depuis <= e.texte.size()) montrer_valeur_de_fiche(l, e);
                else l->setText(e.texte);
            }
            break;
        case ELEMENT_GROUPE:
            if (auto *g = qobject_cast<QGroupBox *>(w)) g->setTitle(e.texte);
            break;
        case ELEMENT_ONGLET:   // la page d'un onglet : son titre est celui de l'onglet qui la montre
            for (QWidget *p = w->parentWidget(); p; p = p->parentWidget())
                if (auto *tw = qobject_cast<QTabWidget *>(p)) {
                    tw->setTabText(tw->indexOf(w), e.texte);
                    break;
                }
            break;
        case ELEMENT_LISTE:
            if (QTableWidget *t = tables.value(k); t && t->columnCount() == e.colonnes.size()) t->setHorizontalHeaderLabels(e.colonnes);
            break;
        case ELEMENT_LANGUE:
            if (auto *c = qobject_cast<QComboBox *>(w)) {
                const QSignalBlocker silence(c);
                c->setCurrentIndex(qMax(0, c->findData(e.texte)));
                c->setProperty("langue", e.texte);
                c->setAccessibleName(nom_du_choix_de_langue(e.texte));
                if (auto *sous = qobject_cast<QMenu *>(c->property("menu-langue").value<QObject *>())) {
                    sous->setTitle(nom_du_choix_de_langue(e.texte));
                    const QList<QAction *> l = sous->actions();
                    if (c->currentIndex() < l.size()) l[c->currentIndex()]->setChecked(true);
                }
            }
            break;
        case ELEMENT_ZONE: {
            QWidget *z = zones.value(k);
            for (QLabel *l : w->findChildren<QLabel *>()) {   // le libellé, l'indication, l'unité, chacun à sa place
                if (l->property("niveau").toString() == "etiquette") {
                    l->setText(l->property("requise").toBool() ? e.texte + QString::fromUtf8(" *") : e.texte);
                    if (l->property("requise").toBool()) l->setToolTip(texte_chrome(CH_OBLIGATOIRE));   // 3.143 : le chrome aussi
                }
                else if (l->objectName() == "indication") l->setText(e.indication);
                else if (l->objectName() == "unite") l->setText(e.unite);
            }
            if (!z) break;
            // 3.143 : le chrome de la zone suit la langue : icônes du dossier et du calendrier, invite de la recherche
            for (QAction *a : z->findChildren<QAction *>("choix-dossier")) a->setToolTip(texte_chrome(CH_CHOISIR_DOSSIER));
            for (QAction *a : z->findChildren<QAction *>("calendrier")) a->setToolTip(texte_chrome(CH_CHOISIR_CALENDRIER));
            if (auto *rech = qobject_cast<QComboBox *>(z); rech && rech->property("recherche").toBool() && rech->lineEdit())
                rech->lineEdit()->setPlaceholderText(texte_chrome(CH_TAPE_POUR_CHERCHER));
            if (auto *c = qobject_cast<QCheckBox *>(z)) c->setText(e.texte);   // une case porte son libellé (et l'interrupteur)
            else if (auto *m = qobject_cast<QComboBox *>(z); m && !e.objets && m->count() == e.choix.size() + 1) {
                // les valeurs permises, dans la nouvelle langue ; la valeur choisie garde son rang
                const QSignalBlocker silence(m);
                for (int i = 0; i < e.choix.size(); i++) m->setItemText(i + 1, e.choix[i]);
            } else if (z->property("radios").toBool()) {   // les boutons radio (§ 22.7) : chacun garde son rang, et son état
                QStringList valeurs = e.choix;
                if (e.facultatif) valeurs.prepend(QString());
                if (auto *g = z->findChild<QButtonGroup *>()) {
                    const QList<QAbstractButton *> l = g->buttons();
                    for (int i = 0; i < l.size() && i < valeurs.size(); i++) {
                        l[i]->setText(valeurs[i].isEmpty() ? QString::fromUtf8("—") : valeurs[i]);
                        l[i]->setProperty("valeur", valeurs[i]);
                        if (valeurs[i].isEmpty()) l[i]->setToolTip(texte_chrome(CH_AUCUNE_VALEUR));
                    }
                }
            }
            break;
        }
        default:
            break;
        }
    }
}

void epingler_total(QTableWidget *t) {
    for (int r = 0; r < t->rowCount() - 1; r++) {
        QTableWidgetItem *premier = t->item(r, 0);
        if (!premier || !premier->data(ROLE_TOTAL).toBool()) continue;
        QList<QTableWidgetItem *> cases;
        for (int c = 0; c < t->columnCount(); c++) cases << t->takeItem(r, c);
        const bool tri = t->isSortingEnabled();
        t->setSortingEnabled(false);
        t->removeRow(r);
        const int fin = t->rowCount();
        t->insertRow(fin);
        for (int c = 0; c < cases.size(); c++) if (cases[c]) t->setItem(fin, c, cases[c]);
        t->setSortingEnabled(tri);
        return;
    }
}

// La clé de tri d'un texte de cellule : 0 un nombre, 1 une date, 2 une heure (la valeur dans *v), -1 un texte.
static int cle_de_tri(const QString &t, double *v) {
    const QString x = t.trimmed();
    if (x.isEmpty()) return -1;
    static const QRegularExpression date("^(\\d{2})\\.(\\d{2})\\.(\\d{4})$"), heure("^(\\d{1,2}):(\\d{2})$"),
        nombre("^[-\u2212]?\\d{1,3}(['\u2019]\\d{3})*(,\\d+)?$|^[-\u2212]?\\d+(,\\d+)?$");
    QRegularExpressionMatch m = date.match(x);
    if (m.hasMatch()) { *v = m.captured(3).toInt() * 10000.0 + m.captured(2).toInt() * 100 + m.captured(1).toInt(); return 1; }
    m = heure.match(x);
    if (m.hasMatch()) { *v = m.captured(1).toInt() * 60.0 + m.captured(2).toInt(); return 2; }
    if (nombre.match(x).hasMatch()) {
        QString b = x;
        b.remove('\'').remove(QChar(0x2019)).replace(',', '.').replace(QChar(0x2212), '-');
        *v = b.toDouble();
        return 0;
    }
    return -1;
}

bool CelluleTriable::operator<(const QTableWidgetItem &autre) const {
    double a = 0, b = 0;
    const int ka = cle_de_tri(text(), &a), kb = cle_de_tri(autre.text(), &b);
    if (ka >= 0 && ka == kb) return a < b;
    if (ka != kb && (ka < 0 || kb < 0) && (text().trimmed().isEmpty() || autre.text().trimmed().isEmpty()))
        return text().trimmed().isEmpty() && !autre.text().trimmed().isEmpty();   // une case vide d'abord
    // « élodie » avant « Fabien » ; « ä » avec « a » en allemand : le collateur de la langue de session (3.143)
    static const QCollator collateurs[4] = {QCollator(QLocale(QString::fromLatin1(langue_locale(LANGUE_FRANCAIS)))),
                                            QCollator(QLocale(QString::fromLatin1(langue_locale(LANGUE_ALLEMAND)))),
                                            QCollator(QLocale(QString::fromLatin1(langue_locale(LANGUE_ITALIEN)))),
                                            QCollator(QLocale(QString::fromLatin1(langue_locale(LANGUE_ANGLAIS))))};
    return collateurs[langue_du_chrome()].compare(text(), autre.text()) < 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Le calendrier d'une zone (date)
// ---------------------------------------------------------------------------------------------------------------

// Une icône Lucide (vendor/lucide), à la couleur du texte secondaire du thème courant, thème libre compris.
static QIcon icone_lucide(const char *nom) {
    QFile f(QString(":/icones/%1.svg").arg(QString::fromUtf8(nom)));
    if (!f.open(QIODevice::ReadOnly)) return QIcon();
    QByteArray svg = f.readAll();
    svg.replace("currentColor", Theme::courant().hex("texte-2").toUtf8());
    QSvgRenderer rendu(svg);
    QImage image(48, 48, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    rendu.render(&p);
    p.end();
    return QIcon(QPixmap::fromImage(image));
}

// « ~/… » comme le cœur l'entend (grym_chemin_utilisateur) : le dossier choisi et celui où le programme écrit sont le même
static QString depuis_maison(const QString &ecrit) {
    if (!ecrit.startsWith("~/")) return ecrit;
    char *c = grym_chemin_utilisateur(ecrit.toUtf8().constData());
    const QString r = QString::fromUtf8(c ? c : "");
    free(c);
    return r.isEmpty() ? QDir::homePath() + ecrit.mid(1) : r;
}

void ajouter_choix_dossier(QLineEdit *champ) {
    QAction *ouvrir = champ->addAction(icone_lucide("folder-open"), QLineEdit::TrailingPosition);
    ouvrir->setToolTip(texte_chrome(CH_CHOISIR_DOSSIER));
    ouvrir->setObjectName("choix-dossier");
    QObject::connect(ouvrir, &QAction::triggered, champ, [champ] {
        if (!champ->isEnabled() || champ->isReadOnly()) return;
        QString depart = champ->text().trimmed();
        depart = depuis_maison(depart);   // « ~/Documents » : le vrai dossier, même déplacé par OneDrive (3.78)
        if (depart.isEmpty() || !QDir(depart).exists()) depart = QDir::homePath();
        const QString d = QFileDialog::getExistingDirectory(champ->window(), texte_chrome(CH_CHOISIR_DOSSIER), depart);
        if (d.isEmpty()) return;   // annulé : rien ne change
        champ->setText(QDir::toNativeSeparators(d));
        champ->setModified(true);
        champ->setFocus();
        emit champ->editingFinished();   // la zone change, comme après une frappe (§ 22.2)
    });
}

void ajouter_choix_video(QLineEdit *champ) {
    QAction *ouvrir = champ->addAction(icone_lucide("folder-open"), QLineEdit::TrailingPosition);
    ouvrir->setToolTip(QString::fromUtf8("Choisir une vidéo"));
    ouvrir->setObjectName("choix-video");
    QObject::connect(ouvrir, &QAction::triggered, champ, [champ] {
        if (!champ->isEnabled() || champ->isReadOnly()) return;
        QString depart = champ->text().trimmed();
        depart = depuis_maison(depart);   // « ~/Documents » : le vrai dossier, même déplacé par OneDrive (3.78)
        depart = QFileInfo(depart).absolutePath();
        if (champ->text().trimmed().isEmpty() || !QDir(depart).exists())
            depart = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        const QString f = QFileDialog::getOpenFileName(champ->window(), QString::fromUtf8("Choisir une vidéo"), depart,
                                                       QString::fromUtf8("Vidéos (*.mp4 *.mov *.mkv *.webm *.m4v);;Tous les fichiers (*)"));
        if (f.isEmpty()) return;   // annulé : rien ne change
        champ->setText(QDir::toNativeSeparators(f));
        champ->setModified(true);
        champ->setFocus();
        emit champ->editingFinished();   // la zone change, comme après une frappe (§ 22.2)
    });
}

// Un fichier glissé depuis le bureau ou l'explorateur sur une zone de texte y laisse son chemin (atelier 1.37) : une zone
// d'une ligne garde le premier, une zone sur plusieurs lignes les prend tous, un par ligne, à la suite de ce qu'elle a.
namespace {
class DepotDeFichiers : public QObject {
public:
    using QObject::QObject;
    static QStringList chemins(const QMimeData *m) {
        QStringList l;
        if (!m || !m->hasUrls()) return l;
        for (const QUrl &u : m->urls())
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) l << QDir::toNativeSeparators(u.toLocalFile());
        return l;
    }
protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove) {
            auto *d = static_cast<QDragMoveEvent *>(e);
            if (chemins(d->mimeData()).isEmpty()) return false;
            d->acceptProposedAction();
            return true;
        }
        if (e->type() != QEvent::Drop) return false;
        auto *d = static_cast<QDropEvent *>(e);
        const QStringList l = chemins(d->mimeData());
        if (l.isEmpty()) return false;
        d->acceptProposedAction();
        QObject *zone = parent();
        if (auto *le = qobject_cast<QLineEdit *>(zone)) {
            if (le->isReadOnly() || !le->isEnabled()) return true;
            le->setText(l.first());
            le->setModified(true);
            le->setFocus();
            emit le->editingFinished();
        } else if (auto *p = qobject_cast<QPlainTextEdit *>(zone)) {
            if (p->isReadOnly() || !p->isEnabled()) return true;
            // par le curseur, pas par setPlainText : le texte compte ainsi pour une frappe (la zone se sait modifiée, et
            // l'envoie en la quittant), et Ctrl+Z le défait
            QTextCursor c = p->textCursor();
            c.movePosition(QTextCursor::End);
            const QString t = p->toPlainText();
            c.insertText((t.isEmpty() || t.endsWith('\n') ? QString() : QString("\n")) + l.join('\n') + '\n');
            p->setTextCursor(c);
            p->setFocus();
        }
        return true;
        (void)o;
    }
};
}   // namespace

QString outil_livre(const QString &nom, const QString &dossier_de_l_atelier) {
    if (nom.isEmpty() || nom.contains('/') || nom.contains('\\')) return QString();
    QStringList dossiers{dossier_de_l_atelier};
    const QString d = QDir::fromNativeSeparators(dossier_de_l_atelier);
    if (d.endsWith(".app/Contents/MacOS")) dossiers << QDir::cleanPath(d + "/../../..");   // à côté du paquet
    for (const QString &dossier : dossiers)
        for (const QString &suffixe : { QString(), QStringLiteral(".exe") }) {
            const QFileInfo f(QDir(dossier).filePath(nom + suffixe));
            if (f.isFile() && f.isExecutable()) return f.absoluteFilePath();
        }
    return QString();
}

void accepter_fichiers_deposes(QWidget *zone) {
    auto *depot = new DepotDeFichiers(zone);
    zone->setAcceptDrops(true);
    zone->installEventFilter(depot);
    if (auto *p = qobject_cast<QPlainTextEdit *>(zone)) {   // le texte d'une zone longue vit dans sa vue
        p->viewport()->setAcceptDrops(true);
        p->viewport()->installEventFilter(depot);
    }
}

void ajouter_calendrier(QLineEdit *champ) {
    QAction *ouvrir = champ->addAction(icone_lucide("calendar"), QLineEdit::TrailingPosition);
    ouvrir->setToolTip(texte_chrome(CH_CHOISIR_CALENDRIER));
    ouvrir->setObjectName("calendrier");
    QObject::connect(ouvrir, &QAction::triggered, champ, [champ] {
        if (!champ->isEnabled() || champ->isReadOnly()) return;
        auto *cadre = new QFrame(champ, Qt::Popup);
        cadre->setAttribute(Qt::WA_DeleteOnClose);
        cadre->setFrameShape(QFrame::StyledPanel);
        auto *pile = new QVBoxLayout(cadre);
        pile->setContentsMargins(4, 4, 4, 4);
        auto *cal = new QCalendarWidget;
        cal->setObjectName("calendrier");
        cal->setLocale(locale_du_chrome());   // 3.143 : de_CH, it_CH, en_GB, fr_CH
        cal->setFirstDayOfWeek(Qt::Monday);
        cal->setGridVisible(false);
        cal->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
        cal->setHorizontalHeaderFormat(QCalendarWidget::SingleLetterDayNames);   // L M M J V S D : jamais tronqués
        // des jours lisibles : la marge des cellules du thème coupait « 10 » à « 31 » en « … » (24 octobre 2026)
        cal->setMinimumWidth(420);
        if (auto *vue = cal->findChild<QAbstractItemView *>("qt_calendar_calendarview")) {
            vue->setStyleSheet("QAbstractItemView::item { padding: 0px; margin: 0px; }");
            vue->setTextElideMode(Qt::ElideNone);
        }
        // les flèches du mois, aux chevrons du thème plutôt qu'aux icônes vertes du style Fusion
        if (auto *b = cal->findChild<QToolButton *>("qt_calendar_prevmonth")) b->setIcon(icone_lucide("chevron-left"));
        if (auto *b = cal->findChild<QToolButton *>("qt_calendar_nextmonth")) b->setIcon(icone_lucide("chevron-right"));
        QPalette pal = cal->palette();   // le jour choisi à la couleur d'accent, son texte lisible dessus
        pal.setColor(QPalette::Highlight, Theme::courant().couleur("accent"));
        pal.setColor(QPalette::HighlightedText, Theme::courant().couleur("sur-accent"));
        cal->setPalette(pal);
        QTextCharFormat dimanche;   // le week-end comme les autres jours : pas de rouge, réservé aux erreurs
        dimanche.setForeground(champ->palette().color(QPalette::Text));
        cal->setWeekdayTextFormat(Qt::Saturday, dimanche);
        cal->setWeekdayTextFormat(Qt::Sunday, dimanche);
        const QDate deja = QDate::fromString(champ->text().trimmed(), "dd.MM.yyyy");
        cal->setSelectedDate(deja.isValid() ? deja : QDate::currentDate());
        pile->addWidget(cal);
        QObject::connect(cal, &QCalendarWidget::clicked, cadre, [champ, cadre](const QDate &d) {
            champ->setText(d.toString("dd.MM.yyyy"));
            champ->setModified(true);
            cadre->close();
            champ->setFocus();
            emit champ->editingFinished();   // la zone change, comme après une frappe (§ 22.2)
        });
        cadre->adjustSize();
        QPoint ou = champ->mapToGlobal(QPoint(0, champ->height() + 2));
        cadre->move(ou);
        cadre->show();
        cal->setFocus();
    });
}
