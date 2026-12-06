// GrymoiR : l'atelier, le volet « Traduire… » (conception 7, § 9.4 ; atelier 1.128).
#include "traduction.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

extern "C" {
#include "analyseur.h"
#include "texte.h"
#include "textes.h"
}

namespace {

QString nfc(const QString &t) { return t.normalized(QString::NormalizationForm_C); }

QString titre_langue(int l) {   // « Allemand », comme l'en-tête de « grym textes »
    const QString n = QString::fromUtf8(langue_nom((Langue)l));
    return n.left(1).toUpper() + n.mid(1);
}

// La clé d'une phrase « En allemand, « … » se dit « … ». » dans ProgrammeTraduit.
QString cle_de(int langue, const QString &francais) { return QString::number(langue) + QChar(0x1f) + nfc(francais); }

// ---- Le tableau : lu par csv_lignes, comme le compilateur le lit ; écrit cellule par cellule, comme « grym textes » ----

using Rangees = QVector<QStringList>;

int rangee(void *ctx, char **cellules, size_t nb, size_t, size_t) {
    QStringList l;
    for (size_t k = 0; k < nb; k++) l << QString::fromUtf8(cellules[k]);
    static_cast<Rangees *>(ctx)->push_back(l);
    return 0;
}

// Rend vide, ou le refus (le tableau n'est pas lisible tel quel : le réécrire perdrait quelque chose).
QString lire_tableau(const QByteArray &octets, const QString &nom, Rangees *r) {
    QByteArray s = octets;
    if (s.startsWith("\xEF\xBB\xBF")) s.remove(0, 3);   // la marque d'ordre d'Excel : ôtée, et pas réécrite
    if (QString::fromUtf8(s).toUtf8() != s || s.contains('\0'))
        return QString("« %1 » n'est pas en UTF-8 : enregistre-le en « CSV UTF-8 », puis recommence.").arg(nom);
    if (csv_lignes(s.constData(), (size_t)s.size(), ';', rangee, r) < 0)
        return QString("« %1 » : un guillemet n'est pas refermé.").arg(nom);
    return QString();
}

QByteArray ecrire_tableau(const Rangees &r) {
    Chaine c = {};
    for (const QStringList &l : r) {
        for (int k = 0; k < l.size(); k++) {
            if (k) chaine_ajouter(&c, ";");
            csv_cellule(&c, l[k].toUtf8().constData());
        }
        chaine_ajouter(&c, "\n");
    }
    char *t = chaine_rendre(&c);
    const QByteArray b(t);
    free(t);
    return b;
}

// La colonne de ce titre, comme le compilateur les lit : sans égard à la casse ni aux espaces autour ; −1 sinon.
int colonne(const QStringList &titres, const QString &nom) {
    for (int k = 0; k < titres.size(); k++)
        if (nfc(titres[k].trimmed()).toLower() == nfc(nom).toLower()) return k;
    return -1;
}

// La ligne de cette clé (la première, comme le compilateur), à partir de 1 ; −1 sinon.
int ligne_de(const Rangees &r, int fr, const QString &cle) {
    for (int k = 1; k < r.size(); k++)
        if (fr < r[k].size() && nfc(r[k][fr]) == cle) return k;
    return -1;
}

}  // namespace

ProgrammeTraduit lire_programme_traduit(const QString &programme) {
    ProgrammeTraduit r;
    r.chemin = QFileInfo(programme).absoluteFilePath();
    QFile f(r.chemin);
    if (programme.isEmpty() || !f.open(QIODevice::ReadOnly)) return r;
    const QByteArray source = f.readAll(), c = r.chemin.toUtf8();
    Portee *portee = portee_creer();
    portee_fichier(portee, c.constData());
    Programme p = {};
    Diagnostic d = {};
    const int ok = r.chemin.endsWith(".grymc", Qt::CaseInsensitive)
                       ? analyser_compact(source.constData(), (size_t)source.size(), portee, &p, &d)
                       : analyser(source.constData(), (size_t)source.size(), portee, 0, &p, &d);
    portee_detruire(portee);
    diagnostic_liberer(&d);
    if (!ok) return r;
    r.lu = true;
    Langue ls[4];
    const int nl = textes_langues(&p, ls);
    for (int k = 0; k < nl; k++) r.langues << ls[k];
    if (nl) {   // les textes, et leur Où, comme « grym textes » les écrit (le chemin : le nom du programme, dans son dossier)
        TexteVisible *t = nullptr;
        size_t n = 0;
        const QByteArray nom = QFileInfo(r.chemin).fileName().toUtf8();
        textes_extraire(&p, nom.constData(), &t, &n);
        for (size_t k = 0; k < n; k++) r.ou.insert(QString::fromUtf8(t[k].francais), QString::fromUtf8(t[k].ou));
        textes_liberer(t, n);
    }
    for (size_t k = 0; k < p.nb; k++) {
        const Noeud *ph = p.phrases[k];
        if (ph->type == P_CATALOGUE && ph->texte) r.catalogue = QString::fromUtf8(ph->texte);
        if (ph->type == P_TRADUCTION && ph->texte && ph->texte2) {
            const QString cle = cle_de(ph->langues[0], QString::fromUtf8(ph->texte));
            r.phrases.insert(cle, ph->ligne);
            r.dites.insert(cle, QString::fromUtf8(ph->texte2));
        }
    }
    programme_liberer(&p);
    return r;
}

QString infobulle_sans_langues() {
    return QString::fromUtf8("Déclare d'abord les langues : « L'application parle français et … »");
}

VoletTraduction::VoletTraduction(const QString &francais, const QString &prog, const QVector<int> &l, QWidget *parent)
    : QDialog(parent), cle(nfc(francais)), programme(QFileInfo(prog).absoluteFilePath()), langues(l) {
    setWindowTitle("Traduire");
    lu = lire_programme_traduit(programme);
    const QString nom = lu.catalogue.isEmpty() ? QString("traductions.csv") : lu.catalogue;
    declarer = lu.catalogue.isEmpty();
    chemin_csv = QFileInfo(programme).absoluteDir().filePath(nom);

    // ce que le tableau dit déjà de ce texte ; illisible, les lignes restent vides et « Enregistrer » dira pourquoi
    QHash<int, QString> deja;
    QFile f(chemin_csv);
    if (f.open(QIODevice::ReadOnly)) {
        Rangees r;
        if (lire_tableau(f.readAll(), nom, &r).isEmpty() && !r.isEmpty()) {
            const int fr = colonne(r[0], QString::fromUtf8(langue_nom(LANGUE_FRANCAIS)));
            const int k = fr >= 0 ? ligne_de(r, fr, cle) : -1;
            for (int x : langues) {
                const int c = colonne(r[0], QString::fromUtf8(langue_nom((Langue)x)));
                if (k >= 0 && c >= 0) deja.insert(x, r[k].value(c));
            }
        }
    }

    auto *forme = new QFormLayout;
    auto etiquette = [this](const QString &t) {   // du texte brut, jamais du HTML
        auto *e = new QLabel(t, this);
        e->setTextFormat(Qt::PlainText);
        return e;
    };
    vu = new QLineEdit(cle, this);
    vu->setReadOnly(true);
    vu->setObjectName("francais");
    forme->addRow(etiquette(titre_langue(LANGUE_FRANCAIS)), vu);
    for (int x : langues) {
        auto *s = new QLineEdit(this);
        s->setObjectName(QString("langue-%1").arg(QString::fromUtf8(langue_code((Langue)x))));
        const QString ici = cle_de(x, cle);
        if (lu.phrases.contains(ici)) {   // « En allemand, « … » se dit « … ». » : c'est le programme qui la tient
            s->setText(lu.dites.value(ici));
            s->setReadOnly(true);
            s->setToolTip(QString("Traduite dans le programme, ligne %1 : elle se change là.").arg(lu.phrases.value(ici)));
        } else {
            s->setText(deja.value(x));
        }
        auto *e = etiquette(titre_langue(x));
        forme->addRow(e, s);
        saisies.insert(x, s);
    }
    auto *ou = etiquette(QString("Dans « %1 »%2").arg(nom, lu.ou.contains(cle) ? QString(", pour %1").arg(lu.ou.value(cle)) : QString()));
    ou->setEnabled(false);
    refus = etiquette(QString());
    refus->setWordWrap(true);
    refus->setStyleSheet("color: #c0392b");
    refus->hide();
    auto *boutons = new QDialogButtonBox(this);
    enregistrer_b = boutons->addButton("Enregistrer", QDialogButtonBox::AcceptRole);
    enregistrer_b->setDefault(true);
    boutons->addButton("Annuler", QDialogButtonBox::RejectRole);
    connect(enregistrer_b, &QPushButton::clicked, this, &VoletTraduction::enregistrer);
    connect(boutons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *v = new QVBoxLayout(this);
    v->addLayout(forme);
    v->addWidget(ou);
    v->addWidget(refus);
    v->addWidget(boutons);
}

QString VoletTraduction::titre_de(int langue) const {
    QLineEdit *s = saisies.value(langue);
    auto *forme = findChild<QFormLayout *>();
    if (!s || !forme) return QString();
    auto *e = qobject_cast<QLabel *>(forme->labelForField(s));
    return e ? e->text() : QString();
}

QString VoletTraduction::erreur() const { return refus->isHidden() ? QString() : refus->text(); }

void VoletTraduction::enregistrer() {
    auto refuser = [this](const QString &t) {
        refus->setText(t);
        refus->show();
    };
    QMap<int, QString> voulu;   // ce que le tableau doit dire, langue par langue (pas ce que le programme tient)
    for (int x : langues) {
        QLineEdit *s = saisies.value(x);
        if (!s || s->isReadOnly()) continue;
        for (QChar ch : s->text())
            if (ch.unicode() < 0x20)
                return refuser(QString("Un caractère de commande (U+%1) ne se met pas dans un texte affiché.")
                                   .arg(QString("%1").arg(ch.unicode(), 4, 16, QChar('0')).toUpper()));
        voulu.insert(x, s->text());
    }
    const QString nom = QFileInfo(chemin_csv).fileName();
    QFile f(chemin_csv);
    const bool existe = f.exists();
    QByteArray ancien;
    if (existe) {
        if (!f.open(QIODevice::ReadOnly)) return refuser(QString("« %1 » ne s'ouvre pas.").arg(nom));
        ancien = f.readAll();
        f.close();
    }
    Rangees r;
    const QString probleme = lire_tableau(ancien, nom, &r);
    if (!probleme.isEmpty()) return refuser(probleme);
    const QString francais = titre_langue(LANGUE_FRANCAIS);
    if (r.isEmpty()) {   // un tableau neuf : « Français;<langues déclarées>;Où »
        QStringList titres{francais};
        for (int x : langues) titres << titre_langue(x);
        titres << QString::fromUtf8("Où");
        r << titres;
    }
    const int fr = colonne(r[0], francais);
    if (fr < 0)
        return refuser(QString("Le catalogue « %1 » n'a pas de colonne « Français » : la clé de chaque ligne est le texte français.")
                           .arg(nom));
    for (auto i = voulu.constBegin(); i != voulu.constEnd(); ++i) {   // une langue déclarée sans colonne : avant « Où »
        if (colonne(r[0], titre_langue(i.key())) >= 0) continue;
        const int ou = colonne(r[0], QString::fromUtf8("Où"));
        const int c = ou >= 0 ? ou : r[0].size();
        for (QStringList &l : r) {
            while (l.size() < c) l << QString();
            l.insert(c, QString());
        }
        r[0][c] = titre_langue(i.key());
    }
    int k = ligne_de(r, fr, cle);
    bool rien = true;
    for (const QString &t : voulu) rien &= t.isEmpty();
    if (k < 0 && rien) {   // rien à écrire pour un texte que le tableau ne connaît pas
        accept();
        return;
    }
    if (k < 0) {
        QStringList l;
        for (int c = 0; c < r[0].size(); c++) l << QString();
        l[fr] = cle;
        const int ou = colonne(r[0], QString::fromUtf8("Où"));
        if (ou >= 0) l[ou] = lu.ou.value(cle);
        r << l;
        k = r.size() - 1;
    }
    for (auto i = voulu.constBegin(); i != voulu.constEnd(); ++i) {
        const int c = colonne(r[0], titre_langue(i.key()));
        while (r[k].size() <= c) r[k] << QString();
        r[k][c] = i.value();
    }
    const QByteArray nouveau = ecrire_tableau(r);
    if (existe && nouveau == ancien && !declarer) {
        accept();
        return;
    }
    const QString dossier = QFileInfo(programme).absolutePath(), prog = programme, chemin = chemin_csv, cle_vue = cle;
    const bool phrase = declarer;
    emit geste([=](Geste *g) -> QString {
        QSaveFile s(chemin);   // le tableau d'abord : la phrase qui le fait lire le trouve
        if (!s.open(QIODevice::WriteOnly) || s.write(nouveau) != nouveau.size() || !s.commit())
            return QString("« %1 » n'a pas pu être écrit.").arg(nom);
        if (phrase) {
            Geste d;
            const QString e = declarer_catalogue(dossier, prog, nom, &d);
            if (!e.isEmpty()) {   // le tableau revient comme il était
                if (existe) {
                    QSaveFile x(chemin);
                    if (x.open(QIODevice::WriteOnly)) {
                        x.write(ancien);
                        x.commit();
                    }
                } else {
                    QFile::remove(chemin);
                }
                return e;
            }
            g->avant = d.avant;
        }
        g->avant.insert(chemin, existe ? ancien : QByteArray());
        g->description = QString("Traduire « %1 »").arg(cle_vue);
        return QString();
    });
    accept();
}
