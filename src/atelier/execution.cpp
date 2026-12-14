// GrymoiR : l'atelier, exécution d'un programme dans sa propre fenêtre.
#include "courriel.h"
#include "releve.h"
#include <QDateTime>
#include <QProcess>
#include "execution.h"
#include "agenda.h"
#include "ligne_temps.h"
#include "apercu.h"
#include "ecoute.h"
#include "rapport.h"
#include "transcription.h"
#include "arrangement.h"
#include "voix.h"
#include "theme.h"
#include "vue_ecran.h"
#include <QUrl>
// L'autorisation du micro (Qt 6.5 et suivants), comme dans son.cpp ; Qt 6.4 n'en a pas besoin.
#include "micro.h"
#include "video_son.h"
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include "son.h"

#include <QApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QHash>
#include <QCompleter>
#include <QFile>
#include <QFileDialog>
#include <QProgressBar>
#include <QStandardPaths>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QAbstractButton>
#include <QButtonGroup>
#include <functional>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QElapsedTimer>
#include <QMap>
#include <QPointer>
#include <thread>
#include <QPushButton>
#include <QShortcut>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStyle>
#include <QGuiApplication>
#include <QScreen>
#include <QSplitter>
#include <QFrame>
#include <QTabWidget>
#include <QAction>
#include <QTableWidget>
#include <QSvgRenderer>
#include <QPainter>
#include <QHeaderView>
#include <QTextBrowser>
#include <QDesktopServices>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QVBoxLayout>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include "analyseur.h"
#include "compilateur.h"
#include "vm.h"
#include "texte.h"
#include "veilleur.h"
}

extern volatile std::sig_atomic_t grym_fermeture_demandee;   // principal.cpp ; tests/test_atelier.cpp

// Une touche seule (3.94) : « Suppr » (rangée en 0x7F ; le retour arrière aussi, la touche « delete » d'un Mac), « , », « ; »
// ou « . », pressée sans Ctrl, Alt ni Cmd, clique son bouton tant que sa fenêtre est active, le bouton visible et actif, et
// que le focus n'est pas dans une zone où l'on écrit. Elle se compare au texte de la touche, pas à sa position : le
// point-virgule de Maj+virgule (clavier suisse) passe comme celui d'un clavier américain. Filtre de l'application, détruit
// avec le bouton.
ToucheSeule::ToucheSeule(char touche, QPushButton *bouton) : QObject(bouton), touche_(touche), bouton_(bouton) {
    qApp->installEventFilter(this);
}

bool ToucheSeule::eventFilter(QObject *o, QEvent *e) {
    if (e->type() != QEvent::KeyPress || !bouton_) return QObject::eventFilter(o, e);
    auto *k = static_cast<QKeyEvent *>(e);
    if (k->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    const bool voulue = touche_ == '\x7f' ? (k->key() == Qt::Key_Delete || k->key() == Qt::Key_Backspace)
                                          : isalnum((unsigned char)touche_) ? k->text().toUpper() == QString(QChar(touche_))   // 3.103 : une lettre, « s » ou « S »
                                          : k->text() == QString(QChar(touche_));
    if (!voulue || !bouton_->isVisible() || !bouton_->isEnabled()) return false;
    if (bouton_->property("arranger").toBool()) return false;   // atelier 1.115 : en mode « Arranger », la touche ne joue rien
    QWidget *fenetre = bouton_->window();
    if (QApplication::activeModalWidget() && QApplication::activeModalWidget() != fenetre) return false;
    QWidget *f = QApplication::focusWidget();
    if (f && f->window() != fenetre) return false;
    if (!f && QApplication::activeWindow() && QApplication::activeWindow() != fenetre) return false;
    if (f && (f->inherits("QLineEdit") || f->inherits("QTextEdit") || f->inherits("QPlainTextEdit")
              || f->inherits("QAbstractSpinBox") || f->inherits("QComboBox"))) return false;
    // le clic part après le filtre : l'événement du bouton peut redessiner l'écran et détruire ce filtre avec lui
    QPointer<QPushButton> b = bouton_;
    QMetaObject::invokeMethod(b, [b] {
        if (!b || !b->isVisible() || !b->isEnabled()) return;
        b->setFocus(Qt::ShortcutFocusReason);
        b->click();
    }, Qt::QueuedConnection);
    return true;
}

static bool est_fichier(const Champ *c) {
    return c->type && (std::strcmp(c->type, "fichier") == 0 || std::strcmp(c->type, "image") == 0 || std::strcmp(c->type, "son") == 0);
}

static bool est_oui_non(const Champ *c) { return c->type && std::strcmp(c->type, "vrai ou faux") == 0; }

// Les formats de son que la machine reconnaît (§ 15.7, format_son de src/vm.c) ; les autres sont des images.
static bool format_de_son(const char *f) {
    if (!f) return false;
    for (const char *s : {"WAV", "MP3", "AAC", "M4A", "Ogg", "WebM", "FLAC"}) if (std::strcmp(f, s) == 0) return true;
    return false;
}

// --------------------------------------------------------------------------------------------
// L'interface de la machine (src/interface.h), côté fil de la machine
// --------------------------------------------------------------------------------------------

static int iface_disponible(void *) { return 1; }

static Issue iface_formulaire(void *contexte, Chaine *sortie, Champ *champs, size_t n, size_t *arret,
                              Validation valider, void *vcontexte) {
    return static_cast<Travail *>(contexte)->formulaire(sortie, champs, n, arret, valider, vcontexte);
}

static void iface_effacer(void *contexte, Chaine *sortie) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    emit t->effacer();
}

static void iface_image(void *contexte, Chaine *sortie, const unsigned char *octets, size_t taille, const char *format,
                        const char *description) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    const QByteArray o(reinterpret_cast<const char *>(octets), (qsizetype)taille);
    if (format_de_son(format)) emit t->son(o, QString::fromUtf8(description ? description : ""));   // § 15.7
    else emit t->image(o, QString::fromUtf8(description ? description : ""));
}

static void iface_fiche(void *contexte, Chaine *sortie, const char *titre, const LigneFiche *lignes, size_t n) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    // Les images de la fiche voyagent à part : le HTML les désigne par « image:K », la fenêtre les range.
    QList<QByteArray> images, sons;
    QString h = "<p><b>" + QString::fromUtf8(titre).toHtmlEscaped() + "</b></p><table cellspacing=\"0\" cellpadding=\"3\">";
    for (size_t k = 0; k < n; k++) {
        h += "<tr><td style=\"color:" + Theme::courant().hex("texte-2") + "\">" + QString::fromUtf8(lignes[k].libelle).toHtmlEscaped() + "</td><td>";
        if (lignes[k].format && lignes[k].octets && format_de_son(lignes[k].format)) {   // un son : un lien qui le joue
            h += QString::fromUtf8("<a href=\"son-fiche:%1\">▶ Écouter</a> ").arg(sons.size() / 2);   // rang définitif : la fenêtre
            sons.append(QByteArray(lignes[k].texte ? lignes[k].texte : ""));
            sons.append(QByteArray(reinterpret_cast<const char *>(lignes[k].octets), (qsizetype)lignes[k].taille));
        } else if (lignes[k].format && lignes[k].octets) {
            h += QString("<img src=\"image:%1\"><br>").arg(images.size());
            images.append(QByteArray(reinterpret_cast<const char *>(lignes[k].octets), (qsizetype)lignes[k].taille));
        }
        const QString valeur = QString::fromUtf8(lignes[k].texte ? lignes[k].texte : "");
        const auto p = teinte_etiquette(lignes[k].etiquette ? QChar(lignes[k].etiquette) : QChar());   // § 16.15
        const QString lien = lien_html(valeur, lignes[k].lien);   // § 22.13
        if (!p.first.isEmpty())
            h += "<span style=\"background-color:" + p.first + ";color:" + p.second + ";font-weight:600\">&#8201;"
                 + valeur.toHtmlEscaped() + "&#8201;</span>";
        else if (!lien.isEmpty()) h += lien;
        else h += valeur.toHtmlEscaped();
        h += "</td></tr>";
    }
    h += "</table>";
    emit t->fiche(h, images, sons);
}

// --- Écrans (grammaire, § 22) : la machine décrit, la fenêtre montre ---

// Une zone sur plusieurs lignes valide quand on la quitte : Entrée y va à la ligne (§ 22.6).
class SortieDeZone : public QObject {
public:
    SortieDeZone(QObject *parent, std::function<void()> f) : QObject(parent), quand(std::move(f)) {}
protected:
    bool eventFilter(QObject *, QEvent *e) override {
        if (e->type() == QEvent::FocusOut) quand();
        return false;
    }
private:
    std::function<void()> quand;
};

static void iface_ecran_ouvrir(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *el, size_t n) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    QVector<int> sortes;
    QStringList textes;
    QVector<QStringList> colonnes;
    for (size_t k = 0; k < n; k++) {
        sortes << (int)el[k].sorte;
        textes << QString::fromUtf8(el[k].texte);
        QStringList c;
        for (size_t q = 0; q < el[k].nb_colonnes; q++) c << QString::fromUtf8(el[k].colonnes[q]);
        colonnes << c;
    }
    if (!t->nb_colonnes.isEmpty() || !t->types_zones.isEmpty())   // un écran est déjà ouvert : il passe dessous
        t->dessous.push_back({t->nb_colonnes, t->types_zones, t->facultatives, t->choix_zones, t->options_zones, t->images, t->places,
                          t->graphiques, t->pistes_nommees});
    t->nb_colonnes.clear();
    for (const auto &c : colonnes) t->nb_colonnes << c.size();
    t->types_zones.clear();
    t->facultatives.clear();
    t->choix_zones.clear();
    t->options_zones.clear();
    t->images.clear();
    t->places.clear();
    t->graphiques.clear();
    t->pistes_nommees.clear();
    t->indications.clear();
    t->confirmations.clear();
    t->sources.clear();
    {   // 3.133 : le titre français, même quand l'écran montre sa traduction ; la clé du rangement des boutons (3.118)
        const char *ts = t->machine ? machine_ecran_titre_source(t->machine) : nullptr;
        t->titre_source = QString::fromUtf8(ts ? ts : titre);
    }
    t->longueurs.clear();
    t->unites.clear();
    t->curseurs.clear();
    t->valeurs_fiche.clear();
    t->silences.clear();
    for (size_t k = 0; k < n; k++) {
        t->silences << (el[k].sorte == ELEMENT_ECOUTE || el[k].sorte == ELEMENT_ECOUTES ? el[k].silence : 0);   // 2.69, 2.70
        // le rang de la valeur, en caractères Qt : la machine le donne en octets UTF-8
        t->valeurs_fiche << (el[k].sorte == ELEMENT_TEXTE && el[k].valeur_depuis && el[k].texte
                                 && el[k].valeur_depuis <= strlen(el[k].texte)
                             ? QVector<int>{(int)QString::fromUtf8(el[k].texte, (qsizetype)el[k].valeur_depuis).size(),
                                            (int)(unsigned char)el[k].etiquette, el[k].lien}
                             : QVector<int>());
        t->places << (el[k].place ? QVector<int>{el[k].gauche, el[k].haut, el[k].largeur, el[k].hauteur} : QVector<int>());
        // un graphique : sa forme ; l'aperçu (3.76) : −(sa tête + 2), un nombre négatif que nul graphique ne prend
        // 3.91, 3.97, 3.124 : les drapeaux d'une ligne de temps (2 : les pistes nommées, 4 : les couleurs, 8 et 16 : les
        // fondus, une paire ou deux ; 32 : le dessin des plans, 3.136 ; 64 : les images clés, 3.151, que 0x40 d'une liste
        // des pistes ne gêne pas : celle-ci n'est jamais une ligne de temps) ; au-dessus, la touche
        // seule d'un bouton (3.103), qui n'est jamais une ligne de temps
        // plus haut encore, pour une ligne de temps : le rang + 1 du bouton que clique l'onglet de sa tête (3.106)
        t->pistes_nommees << (el[k].ligne_de_temps | ((el[k].touche & 0x7F) << 8)
                              | ((el[k].ligne_de_temps || (el[k].sorte == ELEMENT_BOUTON && el[k].choisit)) && el[k].tete >= 0
                                     ? (int)(el[k].tete + 1) << 16 : 0)
                              | (el[k].apercu && el[k].voix > 0 ? (int)el[k].voix << 16 : 0)   // 3.115 : la zone de la voix d'un aperçu, rang + 1
                              | (el[k].sorte == ELEMENT_BOUTON && el[k].mobile ? 0x80 : 0)   // 3.118 : « Les boutons se déplacent. »
                              | (el[k].support ? 0x40 : 0));   // 3.109 : la liste des pistes de la ligne de temps qui précède
        t->graphiques << (el[k].sorte == ELEMENT_GRAPHIQUE ? el[k].graphique : el[k].apercu ? -(int)(el[k].tete + 2) : 0);
        t->images << (el[k].octets ? QByteArray(reinterpret_cast<const char *>(el[k].octets), (qsizetype)el[k].taille) : QByteArray());
        t->types_zones << (el[k].sorte == ELEMENT_ZONE ? QString::fromUtf8(el[k].type) : QString());
        t->options_zones << ((el[k].plusieurs_lignes ? 1 : 0) | (el[k].lecture_seule ? 2 : 0) | (el[k].interrupteur ? 4 : 0)
                             | (el[k].multiple ? 8 : 0) | (el[k].recherche ? 16 : 0) | (el[k].masque ? 32 : 0)
                             | (el[k].principal ? 64 : 0) | (el[k].tuile ? 128 : 0) | (el[k].a_cote_du_titre ? 256 : 0) | (el[k].inverse ? 512 : 0) | (el[k].cartes ? 1024 : 0) | (el[k].capitales ? 2048 : 0)
                             | (el[k].dossier ? 4096 : 0) | (el[k].destructif ? 8192 : 0) | (el[k].agenda ? 16384 : 0)
                             | (el[k].objets ? 32768 : 0)   // une zone liée : un menu, même vide (3 novembre 2026)
                             | ((el[k].largeur_caracteres & 0xFF) << 16)
                             | ((el[k].raccourci & 0x7F) << 24)   // « , au clavier « N » » (2.68)
                             | (el[k].ligne_de_temps ? (int)0x80000000u : 0));   // le dernier bit : « , en ligne de temps » (3.69, H6)
        t->facultatives << el[k].facultatif;
        t->sources << QString::fromUtf8(el[k].source ? el[k].source : "");   // 3.133 : le nom français d'un texte traduit
        t->indications << QString::fromUtf8(el[k].indication ? el[k].indication : "");
        // « question ␟ mot ␟ m » : le « m » d'une confirmation « … si l'écran est modifié » (2.67)
        t->confirmations << (el[k].confirmation ? QString::fromUtf8(el[k].confirmation) + QChar(0x1f)
                                                      + QString::fromUtf8(el[k].confirmation_mot ? el[k].confirmation_mot : "")
                                                      + QChar(0x1f) + (el[k].confirmation_si_modifie ? "m" : "")
                                                : QString());
        t->unites << (el[k].unite ? QString(el[k].unite_devant ? "<" : ">") + QString::fromUtf8(el[k].unite) : QString());
        t->longueurs << (el[k].borne_max && el[k].type && strcmp(el[k].type, "texte") == 0 ? (int)atol(el[k].borne_max) : 0);
        t->curseurs << (el[k].curseur && el[k].borne_min && el[k].borne_max   // 3.141
                            ? QString::fromUtf8(el[k].borne_min) + QChar(0x1f) + QString::fromUtf8(el[k].borne_max) + QChar(0x1f)
                                  + QString::fromUtf8(el[k].pas ? el[k].pas : "")
                            : QString());
        QStringList ch;
        for (size_t q = 0; q < el[k].nb_choix; q++) ch << QString::fromUtf8(el[k].choix[q]);
        t->choix_zones << ch;
    }
    emit t->ecran_ouvert(QString::fromUtf8(titre), sortes, textes, colonnes);
}

// La bascule de langue (3.143, atelier 1.138) : les textes de l'écran à cette profondeur, copiés (la machine ne les prête
// que pendant l'appel) ; la fenêtre les pose sur l'écran déjà dessiné (retraduire_ecran), sans le refaire. Les choix d'une
// zone, que la fenêtre relit à chaque changement des clés (ecran_choix), suivent dans la description gardée.
// 3.128, 3.143 : la langue de session (« de »…), dite avant tout dessin et à chaque bascule : le chrome des écrans la suit. La
// machine tourne sur son fil : on ne fait que poser la langue.
static void iface_langue(void *contexte, const char *code) {
    definir_langue_chrome(QString::fromUtf8(code));
    emit static_cast<Travail *>(contexte)->langue_dite();
}

static void iface_ecran_redessiner(void *contexte, size_t profondeur, const char *titre, const ElementEcran *el, size_t n) {
    auto *t = static_cast<Travail *>(contexte);
    QVector<ElementVue> v((int)n);
    auto texte = [](const char *x) { return QString::fromUtf8(x ? x : ""); };
    for (size_t k = 0; k < n; k++) {
        ElementVue &e = v[(int)k];
        e.sorte = (int)el[k].sorte;
        e.texte = texte(el[k].texte);
        e.source = texte(el[k].source);
        for (size_t q = 0; q < el[k].nb_colonnes; q++) e.colonnes << texte(el[k].colonnes[q]);
        for (size_t q = 0; q < el[k].nb_choix; q++) e.choix << texte(el[k].choix[q]);
        e.indication = texte(el[k].indication);
        e.unite = texte(el[k].unite);
        e.unite_devant = el[k].unite_devant;
        e.confirmation = texte(el[k].confirmation);
        e.confirmation_mot = texte(el[k].confirmation_mot);
        e.facultatif = el[k].facultatif;
        e.objets = el[k].objets;
        e.type = texte(el[k].type);
        // le rang de la valeur d'une fiche, en caractères Qt (la machine le donne en octets UTF-8), comme à l'ouverture
        if (el[k].sorte == ELEMENT_TEXTE && el[k].valeur_depuis && el[k].texte && el[k].valeur_depuis <= strlen(el[k].texte)) {
            e.valeur_depuis = (int)QString::fromUtf8(el[k].texte, (qsizetype)el[k].valeur_depuis).size();
            e.etiquette = el[k].etiquette ? QChar((unsigned char)el[k].etiquette) : QChar();
            e.lien = el[k].lien;
        }
    }
    if (profondeur == 0) {
        for (int k = 0; k < v.size() && k < t->choix_zones.size(); k++)
            if (v[k].sorte == ELEMENT_ZONE && !v[k].objets) t->choix_zones[k] = v[k].choix;
    } else if (profondeur <= (size_t)t->dessous.size()) {
        auto &d = t->dessous[t->dessous.size() - (int)profondeur];
        for (int k = 0; k < v.size() && k < d.choix_zones.size(); k++)
            if (v[k].sorte == ELEMENT_ZONE && !v[k].objets) d.choix_zones[k] = v[k].choix;
    }
    emit t->ecran_redessine((int)profondeur, texte(titre), v);
}

static void iface_ecran_lignes(void *contexte, size_t element, const char *const *cellules, size_t nb_lignes) {
    auto *t = static_cast<Travail *>(contexte);
    // le nombre de colonnes se déduit du total ; la fenêtre connaît les titres
    QStringList c;   // nb_lignes × nb_colonnes cellules, ligne par ligne
    for (size_t k = 0; cellules && k < nb_lignes * t->colonnes_de(element); k++) c << QString::fromUtf8(cellules[k]);
    emit t->ecran_lignes((int)element, c, (int)nb_lignes);
}

static void iface_ecran_apparence(void *contexte, int couleur, const unsigned char *logo, size_t taille, const char *) {
    auto *t = static_cast<Travail *>(contexte);
    emit t->apparence(couleur, logo ? QByteArray(reinterpret_cast<const char *>(logo), (qsizetype)taille) : QByteArray());
}

static void iface_ecran_theme(void *contexte, const char *const *noms, const char *const *clair, const char *const *sombre,
                              size_t n, int clair_impose, const unsigned char *police, size_t taille_police) {
    auto *t = static_cast<Travail *>(contexte);
    QStringList ln, lc, ls;
    for (size_t k = 0; k < n; k++) {
        ln << QString::fromUtf8(noms[k]);
        lc << QString::fromUtf8(clair[k]);
        ls << (sombre[k] ? QString::fromUtf8(sombre[k]) : QString());
    }
    emit t->theme(ln, lc, ls, clair_impose,   // 0 : le système ; 1 : clair imposé ; 2 : sombre imposé (3.85)
                  police ? QByteArray(reinterpret_cast<const char *>(police), (qsizetype)taille_police) : QByteArray());
}

static void iface_montrer_document(void *contexte, const unsigned char *octets, size_t taille, const char *nom) {   // 2.25, 2.26
    emit static_cast<Travail *>(contexte)->document(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille),
                                                    QString::fromUtf8(nom ? nom : "document.pdf"));
}

// « Envoyer un courriel à … » (2.94, § 22.27) : SMTP sur TLS implicite, attendu sur place, dans src/atelier/courriel.cpp
static int iface_courriel(void *contexte, const char *serveur, const char *compte, const char *cle, const char *de,
                          const char *a, const char *objet, const char *texte, char **erreur) {
    (void)contexte;
    QString e;
    if (grym_courriel(QString::fromUtf8(serveur), QString::fromUtf8(compte), QString::fromUtf8(cle), QString::fromUtf8(de),
                      QString::fromUtf8(a), QString::fromUtf8(objet), QString::fromUtf8(texte), &e))
        return 1;
    *erreur = grym_dupliquer(e.toUtf8().constData());
    return 0;
}

// « Quand un courriel arrive dans la messagerie … : » (3.65, § 25.3) : la relève, en IMAP, dans src/atelier/releve.cpp ;
// seulement dans le veilleur de l'application (grym-atelier veiller)
static int iface_relever(void *contexte, const char *serveur, const char *compte, const char *cle, long long *uidvalidite,
                         long long **uids, size_t *n, char **erreur) {
    (void)contexte;
    QString e;
    qint64 v = 0;
    QList<qint64> l;
    if (!grym_relever(QString::fromUtf8(serveur), QString::fromUtf8(compte), QString::fromUtf8(cle), &v, &l, &e)) {
        *erreur = grym_dupliquer(e.toUtf8().constData());
        return 0;
    }
    *uidvalidite = v;
    *n = static_cast<size_t>(l.size());
    *uids = static_cast<long long *>(grym_allouer((l.isEmpty() ? 1 : l.size()) * sizeof **uids));
    for (qsizetype k = 0; k < l.size(); k++) (*uids)[k] = l[k];
    return 1;
}

static int iface_relever_message(void *contexte, const char *serveur, const char *compte, const char *cle, long long uidvalidite,
                                 long long uid, char **octets, size_t *taille, char **erreur) {
    (void)contexte;
    QString e;
    QByteArray o;
    if (!grym_relever_message(QString::fromUtf8(serveur), QString::fromUtf8(compte), QString::fromUtf8(cle), uidvalidite, uid,
                              &o, &e)) {
        *erreur = grym_dupliquer(e.toUtf8().constData());
        return 0;
    }
    *taille = static_cast<size_t>(o.size());
    *octets = static_cast<char *>(grym_allouer(o.isEmpty() ? 1 : static_cast<size_t>(o.size())));
    if (!o.isEmpty()) memcpy(*octets, o.constData(), static_cast<size_t>(o.size()));
    return 1;
}

// « l'envoi à … de : », « la lecture de … » (2.42) : dans le fil de l'exécution, une requête HTTPS attendue sur place, 15 s
// au plus ; le chiffrement est celui de Qt Network, avec les certificats du système
static int iface_envoyer(void *contexte, int lecture, const char *adresse, const char *corps, const char *entetes,
                         long *statut, char **reponse, char **erreur) {
    (void)contexte;
    QNetworkAccessManager reseau;
    QString cible = QString::fromUtf8(adresse);
    // pour les essais seulement : « https://api.calendly.com=http://127.0.0.1:4242 » envoie à un faux service local
    const QString redirection = qEnvironmentVariable("GRYM_ESSAI_REDIRECTION");
    // la cible ne peut être que cette machine elle-même : une variable d'environnement mal posée n'envoie jamais un jeton
    // ou une clé ailleurs (relecture du 26 octobre 2026)
    if (const qsizetype egal = redirection.indexOf('='); egal > 0 && cible.startsWith(redirection.left(egal))
        && (redirection.mid(egal + 1).startsWith("http://127.0.0.1:") || redirection.mid(egal + 1).startsWith("http://localhost:")))
        cible = redirection.mid(egal + 1) + cible.mid(egal);
    QNetworkRequest requete{QUrl(cible)};
    requete.setRawHeader("Accept", "application/json");
    // « l'en-tête « Authorization » : … » (2.60) : une ligne « Nom: valeur » chacun
    for (const QByteArray &ligne : QByteArray(entetes ? entetes : "").split('\n')) {
        const qsizetype deux = ligne.indexOf(": ");
        if (deux > 0) requete.setRawHeader(ligne.left(deux), ligne.mid(deux + 2));
    }
    requete.setTransferTimeout(15000);
    QNetworkReply *r;
    if (lecture) r = reseau.get(requete);
    else {
        requete.setHeader(QNetworkRequest::ContentTypeHeader, "application/json; charset=utf-8");
        r = reseau.post(requete, QByteArray(corps ? corps : ""));
    }
    QEventLoop attente;
    QObject::connect(r, &QNetworkReply::finished, &attente, &QEventLoop::quit);
    QTimer garde;
    garde.setSingleShot(true);
    QObject::connect(&garde, &QTimer::timeout, &attente, &QEventLoop::quit);
    garde.start(16000);
    if (!r->isFinished()) attente.exec();
    const QByteArray recu = r->isFinished() ? r->readAll() : QByteArray();
    const QVariant code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const bool fini = r->isFinished();
    const QNetworkReply::NetworkError e = r->error();
    const QString message = r->errorString();
    r->abort();
    r->deleteLater();
    if (!fini) {
        *erreur = grym_dupliquer("Le service n'a pas répondu en 15 secondes.");
        return 0;
    }
    if (!code.isValid()) {   // rien de HTTP : réseau, nom, certificat
        *erreur = grym_formater("L'envoi n'a pas abouti : %s.", message.toUtf8().constData());
        return 0;
    }
    (void)e;
    *statut = code.toLongLong();
    *reponse = grym_dupliquer(recu.constData());
    return 1;
}

// « Copier t dans le presse-papiers. » (3.73) : la machine tourne dans son fil ; le presse-papiers se touche dans celui de
// l'interface
static void iface_copier(void *, const char *texte) {
    const QString t = QString::fromUtf8(texte ? texte : "");
    QMetaObject::invokeMethod(qApp, [t] { QGuiApplication::clipboard()->setText(t); }, Qt::QueuedConnection);
}

// le son d'une zone (son) venu de la machine (atelier 1.32) : copié, car la machine ne le prête que pendant l'appel
static void iface_ecran_son(void *contexte, size_t k, const unsigned char *octets, size_t taille, const char *nom) {
    emit static_cast<Travail *>(contexte)->ecran_son((int)k, octets ? QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille) : QByteArray(),
                                                    QString::fromUtf8(nom ? nom : ""));
}

static void iface_ouvrir_adresse(void *contexte, const char *adresse) {   // 2.41
    emit static_cast<Travail *>(contexte)->adresse(QString::fromUtf8(adresse));
}

static void iface_ecran_texte(void *contexte, size_t k, const char *texte) {   // le texte calculé (2.24)
    emit static_cast<Travail *>(contexte)->ecran_texte((int)k, QString::fromUtf8(texte ? texte : ""));
}

static void iface_ecran_signature(void *contexte, const unsigned char *octets, size_t taille, const char *) {
    auto *t = static_cast<Travail *>(contexte);
    emit t->signature(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille));
}

// « la sortie de la commande « rigctl » avec les arguments » (3.04, § 15.10) : QProcess, sans shell, 30 s au plus ; Mac,
// Windows et Linux
static int iface_commande(void *contexte, const char *programme, const char *const *arguments, size_t nb, char **sortie,
                          size_t *taille, char **erreurs, int *code, char **erreur) {
    auto *t = static_cast<Travail *>(contexte);
    QStringList args;
    for (size_t k = 0; k < nb; k++) args << QString::fromUtf8(arguments[k]);
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.setStandardInputFile(QProcess::nullDevice());
    // atelier 1.37 : la commande part du dossier où le programme écrit ses fichiers (ses chemins relatifs sont les siens),
    // et un outil livré avec l'atelier (grym-film, docs/film.md) se trouve à côté de lui avant d'être cherché dans le PATH
    const QString ici = !t->dossier_ecriture.isEmpty() ? t->dossier_ecriture : QFileInfo(t->chemin_du_programme()).absolutePath();
    if (QFileInfo(ici).isDir()) p.setWorkingDirectory(ici);
    QString lance = QString::fromUtf8(programme);
    bool livre = false;
    if (!lance.contains('/') && !lance.contains('\\')) {
        // atelier 1.88 : sous macOS, aussi à côté du paquet « .app », où la construction pose grym-film
        const QString voisin = outil_livre(lance, QCoreApplication::applicationDirPath());
        if (!voisin.isEmpty()) { lance = voisin; livre = true; }
    }
    p.start(lance, args);
    if (!p.waitForStarted(10000)) {
        *erreur = grym_dupliquer((p.error() == QProcess::FailedToStart
                                      ? QStringLiteral("La commande « %1 » est introuvable.")
                                      : QStringLiteral("La commande « %1 » ne peut pas démarrer.")).arg(QString::fromUtf8(programme)).toUtf8().constData());
        return 0;
    }
    // atelier 1.97 : un outil livré avec l'atelier (grym-film) a 2 minutes, pas 30 secondes : à son tout premier
    // lancement, GStreamer passe en revue tous ses greffons, et l'arrêter là faisait croire à une panne
    const int limite = livre ? 120 : 30;
    if (!p.waitForFinished(limite * 1000)) {
        p.kill();
        p.waitForFinished(2000);
        *erreur = grym_dupliquer(QStringLiteral("La commande « %1 » n'a pas fini en %2 secondes : arrêtée.").arg(QString::fromUtf8(programme)).arg(limite).toUtf8().constData());
        return 0;
    }
    const QByteArray o = p.readAllStandardOutput(), e = p.readAllStandardError();
    QByteArray sans_nul = o;
    if (sans_nul.contains('\0')) { sans_nul.replace('\0', ""); sans_nul.append('\xff'); }   // un octet nul : pas du texte
    *taille = (size_t)sans_nul.size();
    *sortie = static_cast<char *>(grym_allouer(*taille + 1));
    memcpy(*sortie, sans_nul.constData(), *taille);
    (*sortie)[*taille] = 0;
    *erreurs = grym_dupliquer(QString::fromUtf8(e).toUtf8().constData());
    *code = p.exitStatus() == QProcess::CrashExit ? -1 : p.exitCode();
    return 1;
}

// « Toutes les 10 secondes dans l'écran X : » (3.03) : l'intervalle de l'écran attendu ; un changement repart de maintenant
static void iface_ecran_minuterie(void *contexte, long ms) {
    auto *t = static_cast<Travail *>(contexte);
    if (ms != t->minuterie_ms) t->minuterie_echeance = 0;
    t->minuterie_ms = ms;
}

static Issue iface_ecran_attendre(void *contexte, Chaine *sortie, Evenement *e) {
    return static_cast<Travail *>(contexte)->attendre_evenement(sortie, e);
}

static void iface_ecran_erreur(void *contexte, Chaine *sortie, const char *message) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    emit t->ecran_erreur(QString::fromUtf8(message));
}

// « L'écran X permet d'annuler. » (3.67) : avant chaque attente, ce qui se défait et ce qui se refait
static void iface_ecran_annulation(void *contexte, int annuler, int refaire) {
    emit static_cast<Travail *>(contexte)->ecran_annulation(annuler, refaire);
}

static void iface_amorcer(void *contexte, const char *texte) {   // 2.80
    static_cast<Travail *>(contexte)->amorce = texte ? QString::fromUtf8(texte) : QString();
}

static void iface_ecran_signaler(void *contexte, Chaine *sortie, const char *message) {   // 2.71
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    emit t->ecran_signal(QString::fromUtf8(message));
}

static void iface_ecran_choix(void *contexte, size_t k, const char *const *c, size_t n) {   // 3 novembre 2026
    QStringList l;
    for (size_t q = 0; q < n; q++) l << QString::fromUtf8(c[q]);
    emit static_cast<Travail *>(contexte)->ecran_choix((int)k, l);
}

static void iface_ecran_valeurs(void *contexte, const char *const *v, size_t n) {
    QStringList l;
    for (size_t k = 0; k < n; k++) l << (v[k] ? QString::fromUtf8(v[k]) : QString());
    emit static_cast<Travail *>(contexte)->ecran_valeurs(l);
}

static void iface_ecran_taille_titre(void *contexte, int taille) { static_cast<Travail *>(contexte)->taille_titre = taille; }   // § 22.5

static void iface_ecran_image(void *contexte, size_t k, const unsigned char *octets, size_t taille, const char *) {   // § 22.8
    emit static_cast<Travail *>(contexte)->ecran_image((int)k, octets ? QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille)
                                                                    : QByteArray());
}

// Une zone d'écran à transcrire (24 octobre 2026) : la machine n'attend pas ; la fenêtre transcrit en arrière-plan.
static void iface_ecran_transcrire(void *contexte, size_t cible, const unsigned char *octets, size_t taille) {
    auto *t = static_cast<Travail *>(contexte);
    t->transcriptions_en_cours++;   // compté ici, dans le fil de la machine : un clic qui suit l'attend déjà
    emit t->transcrire_zone((int)cible, QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille));
}

// La transcription d'un son (§ 15.8) : dans le fil de la machine, la fenêtre reste libre pendant ce temps.
// La durée d'un son que la machine ne mesure pas seule (grammaire 3.115 ; elle lit le WAV) : décodé comme pour la
// transcription, 16 000 échantillons par seconde ; −1 s'il ne se décode pas.
static long iface_duree_son(void *, const unsigned char *octets, size_t taille) {
    std::vector<float> pcm;
    QString probleme;
    if (!decoder_en_16k(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille), &pcm, &probleme, {})) return -1;
    return (long)((pcm.size() * 1000ull + 8000ull) / 16000ull);
}

static char *iface_transcrire(void *contexte, const unsigned char *octets, size_t taille, char **erreur) {
    QString probleme;
    const QString amorce = contexte ? static_cast<Travail *>(contexte)->amorce : QString();
    const QString texte = transcrire_son(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille),
                                         modele_de_transcription(), &probleme, amorce);
    if (!probleme.isEmpty()) {
        *erreur = grym_dupliquer(probleme.toUtf8().constData());
        return nullptr;
    }
    return grym_dupliquer(texte.toUtf8().constData());
}

// L'avancement d'un long calcul de la machine (18 novembre 2026) : la transcription d'un entretien, la séparation de ses
// voix, son allègement en MP3 durent des minutes, et la fenêtre, libre, ne montrait rien. Une petite fenêtre du fil de
// l'interface dit ce qui se fait ; elle ne bloque rien et n'interrompt rien (pas de bouton : un calcul interrompu
// laisserait l'événement à moitié fait). Demandée depuis le fil de la machine, elle se ferme quand le calcul rend la main.
static QPointer<QProgressDialog> fenetre_avancement;   // lue et écrite dans le fil de l'interface seulement
static void montrer_avancement(const QString &texte, int fait, int total) {
    if (!qobject_cast<QApplication *>(qApp)) return;   // 3.64 : le veilleur de l'application n'a pas de fenêtre
    QMetaObject::invokeMethod(qApp, [texte, fait, total] {
        if (!fenetre_avancement) {
            auto *d = new QProgressDialog(QApplication::activeWindow());
            d->setWindowTitle(QString::fromUtf8("Un instant…"));
            d->setCancelButton(nullptr);
            d->setWindowModality(Qt::NonModal);
            d->setWindowFlag(Qt::WindowCloseButtonHint, false);
            d->setMinimumDuration(0);
            d->setAutoClose(false);
            d->setAutoReset(false);
            d->setMinimumWidth(460);
            fenetre_avancement = d;
        }
        fenetre_avancement->setRange(0, total);   // 0 sur 0 : une barre qui va et vient, la durée n'est pas connue
        fenetre_avancement->setValue(fait);
        fenetre_avancement->setLabelText(texte);
        fenetre_avancement->show();
    }, Qt::QueuedConnection);
}
struct Avancement {   // montre à la construction, ferme à la destruction, quel que soit le chemin de sortie
    explicit Avancement(const QString &texte) { montrer_avancement(texte, 0, 0); }
    ~Avancement() {
        if (!qobject_cast<QApplication *>(qApp)) return;
        QMetaObject::invokeMethod(qApp, [] {
            if (fenetre_avancement) { fenetre_avancement->close(); fenetre_avancement->deleteLater(); }
        }, Qt::QueuedConnection);
    }
};
// Le texte d'un avancement : « Transcription : morceau 12 sur 85 », et, dès que trois morceaux sont faits, le temps qui
// reste, estimé d'après le temps passé (une règle de trois : les morceaux n'ont pas tous la même longueur).
QString texte_avancement(int fait, int total, qint64 passe_ms) {
    QString t = QString::fromUtf8("Transcription : morceau %1 sur %2").arg(qMin(fait + 1, total)).arg(total);
    if (fait >= 3 && fait < total) {
        const qint64 reste_s = passe_ms * (total - fait) / fait / 1000;
        t += reste_s < 60 ? QString::fromUtf8(" ; encore moins d'une minute")
                          : QString::fromUtf8(" ; encore environ %1 min").arg((reste_s + 59) / 60);
    }
    return t;
}

// « les segments de x » (3.39) : comme la transcription, dans le fil de la machine ; un tableau JSON.
static char *iface_transcrire_segments(void *contexte, const unsigned char *octets, size_t taille, char **erreur) {
    QString probleme;
    const QString amorce = contexte ? static_cast<Travail *>(contexte)->amorce : QString();
    Avancement fenetre(QString::fromUtf8("Lecture de l'enregistrement…"));
    QElapsedTimer chrono;
    const QString json = transcrire_segments_son(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille),
                                                 modele_de_transcription(), &probleme, amorce, [&chrono](int fait, int total) {
                                                     if (!chrono.isValid()) chrono.start();
                                                     montrer_avancement(texte_avancement(fait, total, chrono.elapsed()), fait, qMax(total, 1));
                                                 });
    if (!probleme.isEmpty()) {
        *erreur = grym_dupliquer(probleme.toUtf8().constData());
        return nullptr;
    }
    return grym_dupliquer(json.toUtf8().constData());
}

// « x en MP3 » (3.43) : le son allégé, dans le fil de la machine.
static int iface_compresser(void *contexte, const unsigned char *octets, size_t taille, unsigned char **sortie,
                            size_t *taille_sortie, char **erreur) {
    (void)contexte;
    QString probleme;
    Avancement fenetre(QString::fromUtf8("Allègement de l'enregistrement en MP3…"));
    const QByteArray mp3 = compresser_en_mp3(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille), &probleme);
    if (mp3.isEmpty()) {
        *erreur = grym_dupliquer((probleme.isEmpty() ? QString("le son ne se lit pas.") : probleme).toUtf8().constData());
        return 0;
    }
    *sortie = static_cast<unsigned char *>(malloc((size_t)mp3.size()));
    if (!*sortie) { *erreur = grym_dupliquer("la mémoire manque."); return 0; }
    memcpy(*sortie, mp3.constData(), (size_t)mp3.size());
    *taille_sortie = (size_t)mp3.size();
    return 1;
}

// « Écouter x, de d à f. » (3.41) : le son copié, joué dans le fil de la fenêtre, sans attendre.
static void iface_jouer(void *contexte, const unsigned char *octets, size_t taille, double debut, double fin) {
    (void)contexte;
    const QByteArray o = octets ? QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille) : QByteArray();
    QMetaObject::invokeMethod(qApp, [o, debut, fin] { jouer_extrait(o, debut, fin); }, Qt::QueuedConnection);
}

// « les voix de x » (3.40) : qui parle quand, dans le fil de la machine ; un tableau JSON.
static char *iface_separer_voix(void *contexte, const unsigned char *octets, size_t taille, long nombre, char **erreur) {
    (void)contexte;
    QString probleme;
    Avancement fenetre(QString::fromUtf8("Séparation des voix : qui parle quand…"));
    const QString json = separer_voix_son(QByteArray(reinterpret_cast<const char *>(octets), (qsizetype)taille), (int)nombre,
                                          &probleme);
    if (!probleme.isEmpty()) {
        *erreur = grym_dupliquer(probleme.toUtf8().constData());
        return nullptr;
    }
    return grym_dupliquer(json.toUtf8().constData());
}

// « La base est chiffrée. » (2.37) : le mot de passe, demandé dans une fenêtre du fil de l'interface, qui attend ; la
// première fois, choisi puis confirmé, au moins huit caractères. Rien n'est gardé ici : la machine le garde en mémoire.
// Le 6 novembre 2026 : sous macOS, une saisie rapide pouvait refermer la fenêtre sans mot de passe, et l'application
// s'arrêtait (« sans son mot de passe, rien ne s'ouvre »). Seul « Renoncer » renonce désormais : une fenêtre refermée
// autrement revient, la saisie prend le clavier dès l'ouverture, et un mot de passe faux se redemande ici, motif affiché.
// Ce qui a refermé la fenêtre s'écrit sur la sortie d'erreur, pour trouver la cause.
static QString demande_mot_de_passe(bool nouveau, bool refuse, bool *renonce) {
    *renonce = false;
    QDialog d;
    d.setWindowTitle(nouveau ? QString("Choisir le mot de passe de la base") : QString("Mot de passe de la base"));
    d.setMinimumWidth(520);   // le titre entier, sous macOS aussi
    d.setWindowModality(Qt::ApplicationModal);
    auto *l = new QVBoxLayout(&d);
    auto *texte = new QLabel(nouveau ? QString("Les données de cette application sont chiffrées. Choisis leur mot de passe "
                                               "et note-le en lieu sûr : sans lui, rien ne les ouvrira.")
                                     : QString("Les données de cette application sont chiffrées : donne leur mot de passe."));
    texte->setWordWrap(true);
    l->addWidget(texte);
    auto *a = new QLineEdit, *b = new QLineEdit;
    a->setEchoMode(QLineEdit::Password);
    b->setEchoMode(QLineEdit::Password);
    a->setAccessibleName("Mot de passe");
    b->setAccessibleName("Confirmation");
    auto *formulaire = new QFormLayout;
    formulaire->addRow("Mot de passe", a);
    if (nouveau) formulaire->addRow("Confirmation", b);
    else b->hide();
    l->addLayout(formulaire);
    auto *motif = new QLabel(refuse ? QString("Mot de passe faux : essaie encore.") : QString());
    motif->setStyleSheet("color: #B3261E;");
    l->addWidget(motif);
    auto *boutons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = boutons->button(QDialogButtonBox::Ok), *renoncer = boutons->button(QDialogButtonBox::Cancel);
    ok->setText(nouveau ? "Choisir" : "Ouvrir");
    ok->setDefault(true);   // Entrée ; le bouton principal du thème
    ok->setProperty("role", "principal");   // la feuille du thème : fond d'accent
    renoncer->setText("Renoncer");
    renoncer->setAutoDefault(false);   // Entrée ne le choisit jamais, même s'il a le clavier
    l->addWidget(boutons);
    bool par_renoncer = false;
    QObject::connect(renoncer, &QPushButton::clicked, &d, [&] { par_renoncer = true; d.reject(); });
    QObject::connect(boutons, &QDialogButtonBox::accepted, &d, [&] {
        if (a->text().isEmpty()) { motif->setText("Donne le mot de passe."); a->setFocus(); return; }
        if (nouveau && a->text().size() < 8) { motif->setText("Au moins huit caractères."); return; }
        if (nouveau && a->text() != b->text()) { motif->setText("Les deux saisies diffèrent."); return; }
        d.accept();
    });
    // la saisie prend le clavier dès que la fenêtre paraît, l'application passant devant (macOS)
    QTimer::singleShot(0, &d, [&] {
        d.raise();
        d.activateWindow();
        a->setFocus(Qt::ActiveWindowFocusReason);
    });
    for (int fois = 0; fois < 5; fois++) {
        const int r = d.exec();
        if (r == QDialog::Accepted) return a->text();
        if (par_renoncer) { *renonce = true; return QString(); }
        std::fprintf(stderr, "Mot de passe de la base : fenêtre refermée sans « Renoncer » (saisie de %d caractères) : "
                             "elle revient.\n", (int)a->text().size());
        std::fflush(stderr);
        motif->setText("La fenêtre s'était refermée : donne le mot de passe, puis « Ouvrir ».");
        QTimer::singleShot(0, &d, [&] { d.raise(); d.activateWindow(); a->setFocus(Qt::ActiveWindowFocusReason); });
    }
    *renonce = true;
    return QString();
}

// Le dernier mot de passe donné pour la base (3.64) : le veilleur de l'application le reçoit à son lancement, par
// GRYM_MOT_DE_PASSE_BASE, comme les sessions de l'aiguilleur ; il est effacé d'ici aussitôt. Lu et écrit dans le fil de
// l'interface seulement.
static QByteArray mot_de_passe_pour_veilleur;

char *atelier_demander_mot_de_passe(void *, int nouveau) {
    QString mdp;
    bool renonce = false;
    auto faire = [&] {
        mdp = demande_mot_de_passe((nouveau & 1) != 0, (nouveau & 2) != 0, &renonce);
        mot_de_passe_pour_veilleur.fill(0);
        mot_de_passe_pour_veilleur = mdp.toUtf8();
    };
    if (QThread::currentThread() == qApp->thread()) faire();
    else QMetaObject::invokeMethod(qApp, faire, Qt::BlockingQueuedConnection);
    return mdp.isEmpty() ? nullptr : grym_dupliquer(mdp.toUtf8().constData());
}

// Un rapport en PDF (§ 15.6) : appelé dans le fil de la machine, dessiné dans celui de l'interface, qui attend.
static unsigned char *iface_rendre_pdf(void *, const char *html, size_t *taille, char **erreur) {
    QByteArray octets;
    QString probleme;
    const QString page = QString::fromUtf8(html);
    auto faire = [&] { octets = pdf_depuis_html(page, &probleme); };
    if (QThread::currentThread() == qApp->thread()) faire();
    else QMetaObject::invokeMethod(qApp, faire, Qt::BlockingQueuedConnection);
    if (octets.isEmpty()) {
        *erreur = grym_dupliquer((probleme.isEmpty() ? QString("Le PDF n'a pas pu être fabriqué.") : probleme).toUtf8().constData());
        return nullptr;
    }
    auto *o = static_cast<unsigned char *>(malloc((size_t)octets.size()));
    memcpy(o, octets.constData(), (size_t)octets.size());
    *taille = (size_t)octets.size();
    return o;
}

static void iface_ecran_erreurs_zones(void *contexte, const size_t *els, const char *const *msgs, size_t n) {   // § 22.6
    QVector<int> e;
    QStringList m;
    for (size_t k = 0; k < n; k++) { e << (int)els[k]; m << QString::fromUtf8(msgs[k]); }
    emit static_cast<Travail *>(contexte)->ecran_erreurs_zones(e, m);
}

static void iface_ecran_etats(void *contexte, const unsigned char *etats, size_t n) {   // § 22.6
    QVector<int> l;
    for (size_t k = 0; k < n; k++) l << etats[k];
    emit static_cast<Travail *>(contexte)->ecran_etats(l);
}

static void iface_ecran_fermer(void *contexte, Chaine *sortie) {
    auto *t = static_cast<Travail *>(contexte);
    t->vider_sortie(sortie);
    if (!t->dessous.isEmpty()) {   // l'écran du dessous reprend sa description
        const auto d = t->dessous.takeLast();
        t->nb_colonnes = d.nb_colonnes;
        t->types_zones = d.types_zones;
        t->facultatives = d.facultatives;
        t->choix_zones = d.choix_zones;
        t->options_zones = d.options_zones;
        t->images = d.images;
        t->places = d.places;
        t->graphiques = d.graphiques;
        t->pistes_nommees = d.pistes_nommees;
    } else {
        t->places.clear();
        t->graphiques.clear();
        t->pistes_nommees.clear();
        t->nb_colonnes.clear();
        t->types_zones.clear();
        t->facultatives.clear();
        t->choix_zones.clear();
        t->options_zones.clear();
        t->images.clear();
    }
    emit t->ecran_ferme();
}

Issue Travail::attendre_evenement(Chaine *sortie, Evenement *e) {
    vider_sortie(sortie);
    emit ecran_attente();
    if (minuterie_ms > 0) {   // une minuterie (3.03) : l'attente s'arrête à l'échéance, comptée depuis la précédente
        const qint64 maintenant = QDateTime::currentMSecsSinceEpoch();
        if (minuterie_echeance <= 0) minuterie_echeance = maintenant + minuterie_ms;
        const qint64 reste = minuterie_echeance - maintenant;
        if (!reponse.tryAcquire(1, reste > 0 ? (int)qMin<qint64>(reste, 86400000) : 0)) {
            // personne n'a rien fait avant l'échéance : la suivante part de celle-ci, ou de maintenant si on a pris du retard
            minuterie_echeance += minuterie_ms;
            if (minuterie_echeance <= QDateTime::currentMSecsSinceEpoch()) minuterie_echeance = QDateTime::currentMSecsSinceEpoch() + minuterie_ms;
            *e = Evenement{EVENEMENT_MINUTERIE, 0, 0, nullptr, nullptr, 0, nullptr, 0};
            return ISSUE_REPONDU;
        }
        if (issue == 2) return ISSUE_INTERROMPU;
        *e = evenement;
        return ISSUE_REPONDU;
    }
    reponse.acquire();   // la fenêtre remplit `issue` et `evenement`, puis libère
    if (issue == 2) return ISSUE_INTERROMPU;
    *e = evenement;
    return ISSUE_REPONDU;
}

Travail::Travail(const QString &c) : chemin(c) {}

void Travail::vider_sortie(Chaine *sortie) {
    if (sortie->n) {
        emit texte(QString::fromUtf8(sortie->d, (qsizetype)sortie->n));
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
}

Issue Travail::formulaire(Chaine *sortie, Champ *c, size_t nb, size_t *arret, Validation valider, void *vcontexte) {
    vider_sortie(sortie);
    champs = c;
    n = nb;
    refus = QVector<QString>((int)nb);
    acceptes = QVector<bool>((int)nb, false);
    nouvelle = true;
    for (;;) {
        emit question();
        reponse.acquire();   // la fenêtre remplit `issue` et `saisies`, puis libère
        nouvelle = false;
        *arret = 0;
        for (size_t k = 0; k < nb; k++)
            if (!acceptes[(int)k]) { *arret = k; break; }
        if (issue == 1) return ISSUE_ANNULE;
        if (issue == 2) return ISSUE_INTERROMPU;
        bool tout = true;
        for (size_t k = 0; k < nb; k++) {
            if (acceptes[(int)k]) continue;
            Champ *ch = &c[k];
            const Saisie &s = saisies[(int)k];
            refus[(int)k].clear();
            ch->vider = ch->videable && s.vider;
            if (est_fichier(ch) && s.fichier && !ch->vider) {   // le fichier choisi passe à la machine, qui le garde
                ch->fichier_recu = 1;
                ch->taille = (size_t)s.octets.size();
                ch->octets = static_cast<unsigned char *>(std::malloc(ch->taille ? ch->taille : 1));
                if (!ch->octets) std::abort();
                std::memcpy(ch->octets, s.octets.constData(), ch->taille);
                ch->nom_fichier = grym_dupliquer(s.nom_fichier.toUtf8().constData());
            }
            ch->ligne = grym_dupliquer(ch->vider || est_fichier(ch) ? "" : s.ligne.toUtf8().constData());
            char *message = nullptr;
            const int res = valider(vcontexte, k, &message);
            if (res < 0) {
                std::free(message);
                *arret = k;
                return ISSUE_ARRET;
            }
            if (res > 0) {
                refus[(int)k] = QString::fromUtf8(message ? message : "Réponse refusée.");
                tout = false;
            } else {
                acceptes[(int)k] = true;
            }
            std::free(message);
        }
        if (tout) {
            QString echo;
            for (size_t k = 0; k < nb; k++) {
                const Champ *ch = &c[k];
                const Saisie &s = saisies[(int)k];
                const bool cache = ch->type && std::strcmp(ch->type, "mot de passe") == 0;   // 3.17 : jamais en écho
                const QString valeur = ch->vider ? QString("(vidé)")
                                     : est_fichier(ch) ? (s.fichier ? s.nom_fichier : QString("(inchangé)"))
                                     : cache ? QString("••••••")
                                     : s.ligne;
                echo += QString::fromUtf8(ch->libelle) + (ch->question ? " " : " : ") + valeur + "\n";
            }
            emit reponses(echo);
            return ISSUE_REPONDU;
        }
    }
}

// Dossier du programme et base à côté de lui, comme grym lancer (grammaire, § 15.2, § 16.5).
static void situer(Machine *m, const QString &chemin, const QString &base_imposee, const QString &ecriture) {
    const QFileInfo i(chemin);
    machine_dossier(m, i.absolutePath().toUtf8().constData());
    if (!ecriture.isEmpty()) machine_dossier_ecriture(m, ecriture.toUtf8().constData());
    const QString base = !base_imposee.isEmpty() ? base_imposee : i.absolutePath() + "/" + i.completeBaseName() + ".grymd";
    machine_base(m, base.toUtf8().constData());
}

void Travail::run() {
    // 3.64 : l'état d'une analyse est à ce fil (GRYM_PAR_FIL, texte.h) ; il se rend à la fin du fil, quelle que soit la sortie
    struct OublierLeFil {
        OublierLeFil() = default;
        OublierLeFil(const OublierLeFil &) = delete;
        OublierLeFil &operator=(const OublierLeFil &) = delete;
        ~OublierLeFil() { analyse_oublier_fil(); }
    } const oubli;
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) {
        emit fin(false, QString("Impossible d'ouvrir « %1 ».").arg(chemin), QString());
        return;
    }
    const QByteArray source = f.readAll();
    Portee *portee = portee_creer();
    const QByteArray chemin_utf8 = chemin.toUtf8();
    portee_fichier(portee, chemin_utf8.constData());   // les fichiers utilisés se cherchent à côté (§ 21)
    Programme p = {};
    Diagnostic d = {};
    const bool compacte = chemin.endsWith(".grymc", Qt::CaseInsensitive);
    const int lu = compacte ? analyser_compact(source.constData(), (size_t)source.size(), portee, &p, &d)
                            : analyser(source.constData(), (size_t)source.size(), portee, 0, &p, &d);
    Module *module = lu ? compiler(&p, &d) : nullptr;
    programme_liberer(&p);
    // un son quelque part (champ d'entité, zone d'écran) : la fenêtre demande le micro tout de suite, pas au premier clic
    for (size_t k = 0; module && k < module->nb_classes; k++)
        for (size_t q = 0; q < module->classes[k].nb_champs; q++)
            if (module->classes[k].types && module->classes[k].types[q]
                && std::strcmp(module->classes[k].types[q], "son") == 0) {
                emit utilise_micro();
                k = module->nb_classes;
                break;
            }
    portee_detruire(portee);
    // motif : ce que la fenêtre montre (3.148 : enveloppé hors du français s'il n'est pas traduit) ; nullptr : le motif nu
    auto signaler = [&](const Diagnostic &e, const char *motif = nullptr) {
        // la même ligne que grym lancer : l'atelier la lit pour mener à l'erreur
        const QByteArray ou = e.fichier ? QByteArray(e.fichier) : chemin.toUtf8();   // un fichier utilisé, peut-être
        if (e.ligne) std::fprintf(stderr, "%s:%d:%d : erreur : %s\n", ou.constData(), e.ligne, e.colonne, e.message);
        else std::fprintf(stderr, "%s : erreur : %s\n", ou.constData(), e.message);
        std::fflush(stderr);
        const QString dans = e.fichier ? QString(" dans « %1 »").arg(QFileInfo(QString::fromUtf8(e.fichier)).fileName()) : QString();
        const QString texte = QString::fromUtf8(motif ? motif : e.message);
        return e.ligne ? QString("Erreur%1, ligne %2 : %3").arg(dans).arg(e.ligne).arg(texte)
                       : QString("Erreur%1 : %2").arg(dans, texte);
    };
    if (!module) {
        const QString message = signaler(d);
        diagnostic_liberer(&d);
        emit fin(false, message, QString());
        return;
    }
    Machine *m = machine_creer();
    machine = m;   // 3.133 : iface_ecran_ouvrir y lit le titre français
    Interface i = {this, iface_disponible, iface_formulaire, iface_effacer, 1, iface_image, iface_fiche,
                   iface_ecran_ouvrir, iface_ecran_lignes, iface_ecran_attendre, iface_ecran_erreur, iface_ecran_fermer,
                   iface_ecran_valeurs, iface_ecran_apparence, iface_ecran_etats, iface_ecran_image,
                   iface_ecran_taille_titre, iface_ecran_erreurs_zones, iface_rendre_pdf,
                   iface_transcrire, iface_ecran_theme, iface_ecran_signature, iface_ecran_texte,
                   iface_montrer_document, iface_ouvrir_adresse, iface_envoyer, iface_ecran_transcrire,
                   1,    // les écoutes captent le son (2.69)
                   iface_ecran_signaler, iface_amorcer, iface_ecran_choix, iface_courriel, iface_ecran_minuterie, iface_commande,
                   iface_transcrire_segments,   // « les segments de x » (3.39)
                   iface_separer_voix,          // « les voix de x » (3.40)
                   iface_jouer,                 // « Écouter x » (3.41)
                   iface_compresser,            // « x en MP3 » (3.43)
                   nullptr, nullptr,            // 3.65 : la relève se fait dans le veilleur de l'application, pas ici
                   iface_ecran_annulation,      // 3.67
                   iface_copier,                // 3.73
                   iface_ecran_son,             // atelier 1.32
                   iface_duree_son,             // 3.115 : « la durée du mémo »
                   iface_langue,                // 3.128, 3.143 : la langue de session, pour le chrome des écrans
                   iface_ecran_redessiner};     // 3.143, atelier 1.138 : la bascule de langue
    machine_interface(m, &i);
    // 3.143 : le journal de l'hôte (un choix de langue qui ne se range pas dans la base) : le terminal, comme grym servir,
    // et le fil d'exécution (Ctrl+J)
    machine_journal(m, [](void *contexte, const char *texte) {
        std::fprintf(stderr, "%s\n", texte);
        std::fflush(stderr);
        emit static_cast<Travail *>(contexte)->journal(QString::fromUtf8(texte));
    }, this);
    machine_demande_mot_de_passe(m, atelier_demander_mot_de_passe, nullptr);   // « La base est chiffrée. » (2.37)
    // 3.64 : les échecs d'échéances que la base n'a pas encore montrés, chacun dans une fenêtre, à l'ouverture
    machine_montrer_echecs(m, [](void *contexte, const char *texte) {
        emit static_cast<Travail *>(contexte)->echec_d_echeance(QString::fromUtf8(texte));
    }, this);
    machine_essais_mot_de_passe(m, 5);   // un mot de passe faux se redemande, sans relancer l'application (6 novembre 2026)
    situer(m, chemin, base_imposee, dossier_ecriture);
    Chaine sortie = {};
    grym_interruption = 0;
    const int ok = machine_executer(m, module, &sortie, &d);
    if (sortie.d) vider_sortie(&sortie);
    std::free(sortie.d);
    QString message, annulation;
    if (!ok) {
        char *motif = machine_motif_affiche(m, d.message);
        message = signaler(d, motif);
        std::free(motif);
        diagnostic_liberer(&d);
        char *a = machine_annulation(m, 0);   // ce qui s'est affiché reste, rien de ce qui a été écrit (§ 3.3)
        if (a) annulation = QString::fromUtf8(a);
        std::free(a);
    }
    machine = nullptr;
    machine_detruire(m);
    module_detruire(module);
    emit fin(ok, message, annulation);
}

// --------------------------------------------------------------------------------------------
// La fenêtre, côté fil principal
// --------------------------------------------------------------------------------------------

Execution::Execution(const QString &chemin) : travail(chemin) {
    definir_langue_chrome("fr");   // 3.143 : une exécution part du français ; « L'application parle … » dira la sienne
    setWindowTitle(QFileInfo(chemin).fileName() + " – exécution");
    fil = new QTextBrowser;
    fil->setOpenLinks(false);
    // une fiche affichée (§ 22.13) : un courriel s'écrit, une adresse web s'ouvre, par le système ; rien d'autre
    connect(fil, &QTextBrowser::anchorClicked, this, [this](const QUrl &u) {
        if (u.scheme() == "mailto" || u.scheme() == "http" || u.scheme() == "https") QDesktopServices::openUrl(u);
        else if (u.scheme() == "son") jouer_son_du_fil(u.path().toInt());   // « son:3 » : un son du fil (§ 15.7)
    });
    lecteur_fil = new LecteurSon(this);
    lecteur_fil->hide();   // ses messages vont dans la barre d'état
    lecteur_fil->signaler = [this](const QString &m) { etat->setText(m); };
    fil->setFont(Theme::courant().police_code(13));

    zone = new QWidget;
    auto *defilement = new QScrollArea;
    defilement->setWidget(zone);
    defilement->setWidgetResizable(true);

    bouton_envoyer = new QPushButton(texte_chrome(CH_ENVOYER));
    bouton_envoyer->setProperty("role", "principal");
    bouton_annuler = new QPushButton(texte_chrome(CH_ANNULER));
    bouton_arreter = new QPushButton(texte_chrome(CH_ARRETER));
    etat = new QLabel(texte_chrome(CH_EN_COURS));
    connect(bouton_envoyer, &QPushButton::clicked, this, [this] { envoyer(0); });
    connect(bouton_annuler, &QPushButton::clicked, this, [this] { envoyer(1); });
    connect(bouton_arreter, &QPushButton::clicked, this, &Execution::arreter);
    // Échap ferme l'écran ouvert par son bouton « Fermer » (2.67) ; une fenêtre de confirmation ouverte le prend d'abord
    auto *echap = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    echap->setContext(Qt::WindowShortcut);
    connect(echap, &QShortcut::activated, this, &Execution::fermer_par_echap);
    // 3.67, § 22.30 : Ctrl+Z défait le dernier geste d'un écran qui « permet d'annuler », la touche de « Refaire » du système
    // le refait. Dans une zone de texte qui a le curseur, Ctrl+Z reste celui de la frappe : la zone le prend d'abord.
    raccourci_annuler = new QShortcut(QKeySequence::Undo, this);
    raccourci_annuler->setObjectName("annuler-geste");
    raccourci_annuler->setContext(Qt::WindowShortcut);
    raccourci_annuler->setEnabled(false);
    connect(raccourci_annuler, &QShortcut::activated, this, &Execution::annuler_geste);
    raccourci_refaire = new QShortcut(QKeySequence::Redo, this);
    raccourci_refaire->setObjectName("refaire-geste");
    raccourci_refaire->setContext(Qt::WindowShortcut);
    raccourci_refaire->setEnabled(false);
    connect(raccourci_refaire, &QShortcut::activated, this, &Execution::refaire_geste);
    connect(&travail, &Travail::ecran_annulation, this, [this](int annuler, int refaire) {
        raccourci_annuler->setEnabled(annuler > 0);
        raccourci_refaire->setEnabled(refaire > 0);
    });
    bouton_envoyer->setEnabled(false);
    bouton_annuler->setEnabled(false);
    bouton_envoyer->setDefault(true);

    auto *boutons = new QHBoxLayout;
    boutons->addWidget(etat, 1);
    boutons->addWidget(bouton_arreter);
    boutons->addWidget(bouton_annuler);
    boutons->addWidget(bouton_envoyer);
    bas = new QWidget;
    auto *colonne = new QVBoxLayout(bas);
    colonne->addWidget(defilement, 1);
    colonne->addLayout(boutons);

    partage = new QSplitter(Qt::Vertical);
    partage->addWidget(fil);
    partage->addWidget(bas);
    partage->setStretchFactor(0, 3);
    partage->setStretchFactor(1, 1);
    setCentralWidget(partage);
    resize(820, 680);
    // Ctrl+J : le fil d'exécution et la zone des questions, à la demande, sous un écran (comme la console d'un navigateur)
    auto *voir_fil = new QAction(QString::fromUtf8("Fil d'exécution"), this);
    voir_fil->setShortcut(QKeySequence("Ctrl+J"));
    connect(voir_fil, &QAction::triggered, this, [this] { console = !console; ranger(); });
    addAction(voir_fil);

    // Le fil de la machine émet ; ces signaux arrivent ici, dans l'ordre, par la file des événements.
    connect(&travail, &Travail::texte, this, [this](const QString &t) { ecrire(t); });
    connect(&travail, &Travail::effacer, this, [this] {
        fil->clear();
        lecteur_fil->donner(QByteArray(), QString());   // les liens « son:K » disparaissent avec le texte
        sons_du_fil.clear();
        son_joue = -1;
    });
    connect(&travail, &Travail::son, this, [this](const QByteArray &octets, const QString &nom) {
        const int k = lien_son(nom, octets);
        QTextCursor c(fil->document());
        c.movePosition(QTextCursor::End);
        c.insertHtml(QString::fromUtf8("<a href=\"son:%1\">▶ Écouter « %2 »</a>").arg(k).arg(nom.toHtmlEscaped()));
        c.insertBlock();
        c.setCharFormat(QTextCharFormat());
        fil->setTextCursor(c);
        fil->ensureCursorVisible();
    });
    connect(&travail, &Travail::image, this, [this](const QByteArray &octets, const QString &description) {
        const QImage img = QImage::fromData(octets);
        if (img.isNull()) {   // format que Qt ne lit pas ici (WebP sans son greffon) : la description
            ecrire(description + "\n");
            return;
        }
        const QUrl nom(QString("image:%1").arg(images++));
        fil->document()->addResource(QTextDocument::ImageResource, nom, img);
        QTextCursor c(fil->document());
        c.movePosition(QTextCursor::End);
        QTextImageFormat format;
        format.setName(nom.toString());
        if (img.width() > 480) format.setWidth(480);
        c.insertImage(format);
        c.insertText("\n");
        fil->setTextCursor(c);
        fil->ensureCursorVisible();
    });
    connect(&travail, &Travail::fiche, this, [this](const QString &html, const QList<QByteArray> &liste,
                                                   const QList<QByteArray> &sons) {
        QString h = html;
        for (int k = 0; 2 * k + 1 < sons.size(); k++)   // les sons de la fiche : « son:K » devient leur rang dans le fil
            h.replace(QString("\"son-fiche:%1\"").arg(k),
                      QString("\"son:%1\"").arg(lien_son(QString::fromUtf8(sons[2 * k]), sons[2 * k + 1])));
        for (int k = 0; k < liste.size(); k++) {
            const QImage img = QImage::fromData(liste[k]);
            const QString nom = QString("image:%1").arg(images++);
            fil->document()->addResource(QTextDocument::ImageResource, QUrl(nom),
                                         img.width() > 240 ? img.scaledToWidth(240, Qt::SmoothTransformation) : img);
            h.replace(QString("\"image:%1\"").arg(k), "\"" + nom + "\"");
        }
        QTextCursor c(fil->document());
        c.movePosition(QTextCursor::End);
        c.insertHtml(h);
        c.insertBlock();
        c.setCharFormat(QTextCharFormat());
        fil->setTextCursor(c);
        fil->ensureCursorVisible();
    });
    connect(&travail, &Travail::question, this, &Execution::poser);
    // 3.64 (grammaire § 23.9) : une échéance a échoué sans personne ; l'application le dit à son ouverture, une fois. Une
    // fenêtre qui n'arrête rien : le programme continue derrière elle.
    connect(&travail, &Travail::echec_d_echeance, this, [this](const QString &texte) {
        auto *boite = new QMessageBox(QMessageBox::Warning, QString::fromUtf8("Une échéance a échoué"), texte, QMessageBox::Ok, this);
        boite->setObjectName("echec_echeance");
        boite->setAttribute(Qt::WA_DeleteOnClose);
        boite->setModal(false);
        boite->show();
    });
    // le veilleur de l'application part quand son programme attend pour la première fois : la base est alors ouverte
    connect(&travail, &Travail::question, this, &Execution::lancer_veilleur);
    connect(&travail, &Travail::ecran_attente, this, &Execution::lancer_veilleur);
    connect(&travail, &Travail::utilise_micro, this, &Execution::demander_micro);
    connect(&travail, &Travail::document, this, [this](const QByteArray &pdf, const QString &nom) {
        // « Ouvrir le document … » (2.25) : le PDF dans la visionneuse du système (Aperçu sous macOS), d'où l'on
        // imprime ; GRYMOIR_SANS_APERCU (les essais, les captures) le garde sans l'ouvrir
        // chacun dans son dossier : son nom d'origine (« ticket.jpg »), et la visionneuse qui va avec son extension
        const QString sous = documents.filePath(QString::number(++nb_documents));
        QDir().mkpath(sous);
        QString propre = QFileInfo(nom).fileName();
        if (propre.isEmpty()) propre = "document.pdf";
        const QString chemin = sous + "/" + propre;
        QFile f(chemin);
        if (!f.open(QIODevice::WriteOnly) || f.write(pdf) != pdf.size()) { etat->setText("Le document n'a pas pu être écrit."); return; }
        f.close();
        setProperty("dernier_document", chemin);
        if (qEnvironmentVariableIsEmpty("GRYMOIR_SANS_APERCU")) QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
    });
    connect(&travail, &Travail::adresse, this, [this](const QString &url) {
        // « Ouvrir le lien … » (2.41) : le navigateur du système ; les essais la notent sans l'ouvrir
        setProperty("derniere_adresse", url);
        const QUrl u(url);
        if ((u.scheme() == "http" || u.scheme() == "https") && qEnvironmentVariableIsEmpty("GRYMOIR_SANS_APERCU"))
            QDesktopServices::openUrl(u);
    });
    connect(&travail, &Travail::ecran_ouvert, this, &Execution::montrer_ecran);
    connect(&travail, &Travail::langue_dite, this, [this] {   // 3.143 : « Envoyer », « Annuler », « Arrêter » dans la langue de session
        bouton_envoyer->setText(texte_chrome(CH_ENVOYER));
        bouton_annuler->setText(texte_chrome(CH_ANNULER));
        bouton_arreter->setText(texte_chrome(CH_ARRETER));
        for (int l = LANGUE_FRANCAIS; l <= LANGUE_ANGLAIS; l++)   // « En cours… » seulement s'il est affiché (pas « Terminé. »)
            if (etat->text() == QString::fromUtf8(chrome((Langue)l, CH_EN_COURS))) etat->setText(texte_chrome(CH_EN_COURS));
        if (arrangement) arrangement->retraduire();
    });
    // 3.143 (atelier 1.138) : la bascule de langue. L'écran ouvert, ou un écran recouvert, garde ses contrôles et prend ses
    // nouveaux textes : ce qui est tapé, la ligne choisie, l'onglet, le focus restent. Les lignes de l'écran du dessus
    // suivent (ecran_lignes) : la ligne choisie y garde son rang, ses cellules venant d'une autre langue.
    connect(&travail, &Travail::ecran_redessine, this, [this](int profondeur, const QString &titre, const QVector<ElementVue> &v) {
        if (profondeur < 0 || profondeur > recouverts.size()) return;
        const bool dessus = profondeur == 0;
        EcranMontre *r = dessus ? nullptr : &recouverts[recouverts.size() - profondeur];
        const QVector<QWidget *> &ctl = dessus ? controles_ecran : r->controles;
        const QVector<QTableWidget *> &tab = dessus ? tables : r->tables;
        if (ctl.size() != v.size()) return;   // pas l'écran décrit : rien
        for (QTableWidget *t : tab)
            if (t && t->currentRow() >= 0 && t->item(t->currentRow(), 0))
                t->setProperty("rang-garde", t->item(t->currentRow(), 0)->data(Qt::UserRole).toInt());
        retraduire_ecran(dessus ? vue_ecran : r->vue, ctl, tab, dessus ? zones : r->zones, titre, v);
        if (dessus) setWindowTitle(titre);
        else r->titre = titre;
    });
    connect(&travail, &Travail::journal, this, [this](const QString &t) { ecrire(t + "\n", true); });
    connect(&travail, &Travail::apparence, this, [this](int couleur, const QByteArray &octets) {
        // L'accent dans la palette de cinq (§ 22.5 ; même ordre que « _ordre » des jetons), pour ce processus seul :
        // l'atelier qui a lancé le programme garde le sien.
        Theme &t = Theme::courant();
        const QStringList accents = t.accents();
        if (couleur >= 0 && couleur < accents.size()) t.appliquer(t.mode(), accents[couleur]);
        logo = QPixmap();
        if (!octets.isEmpty() && !logo.loadFromData(octets)) {
            // un logo SVG (2.13) : dessiné ici, net, sans dépendre d'un greffon de lecture d'images
            QSvgRenderer rendu(octets);
            if (rendu.isValid()) {
                const QSize t = rendu.defaultSize().isEmpty() ? QSize(256, 256) : rendu.defaultSize().scaled(256, 256, Qt::KeepAspectRatio);
                QImage image(t, QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                QPainter p(&image);
                rendu.render(&p);
                p.end();
                logo = QPixmap::fromImage(image);
            }
        }
        if (!logo.isNull()) {
            setWindowIcon(logo);
            QApplication::setWindowIcon(logo);
        }
    });
    connect(&travail, &Travail::signature, this, [this](const QByteArray &octets) {
        // le bandeau (2.16) : une image, ou un SVG dessiné ici à la hauteur voulue, net
        signature = QPixmap();
        if (signature.loadFromData(octets)) return;
        QSvgRenderer rendu(octets);
        if (!rendu.isValid()) return;
        const QSize t = rendu.defaultSize().isEmpty() ? QSize(800, 100) : rendu.defaultSize().scaled(QSize(4000, 156), Qt::KeepAspectRatio);
        QImage image(t, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        rendu.render(&p);
        p.end();
        signature = QPixmap::fromImage(image);
    });
    connect(&travail, &Travail::theme, this, [](const QStringList &noms, const QStringList &clair, const QStringList &sombre,
                                                int clair_impose, const QByteArray &police) {
        // le thème libre (§ 22.5, 2.13), pour ce processus seul : l'atelier qui a lancé le programme garde le sien
        QMap<QString, QString> c, s;
        for (int k = 0; k < noms.size(); k++) {
            c[noms[k]] = clair.value(k);
            if (!sombre.value(k).isEmpty()) s[noms[k]] = sombre.value(k);
        }
        Theme::courant().personnaliser(c, s, clair_impose, police);
    });
    connect(&travail, &Travail::ecran_lignes, this, [this](int element, const QStringList &cellules, int nb_lignes) {
        if (auto *gr = dynamic_cast<Graphique *>(controles_ecran.value(element))) {   // libellé, valeur ; une ligne par groupe (§ 22.11)
            QStringList noms;
            QVector<double> vals;
            for (int r = 0; r < nb_lignes && 2 * r + 1 < cellules.size(); r++) {
                noms << cellules[2 * r];
                vals << nombre_affiche(cellules[2 * r + 1]);
            }
            gr->donner(noms, vals);
            return;
        }
        if (QWidget *cadre = controles_ecran.value(element); cadre && cadre->objectName() == "ecoutes") {
            ecoutes_du_cadre(cadre, element, cellules.mid(0, nb_lignes));   // un bandeau par ligne (2.70)
            return;
        }
        if (element < 0 || element >= tables.size() || !tables[element]) return;
        QTableWidget *t = tables[element];
        if (auto *ag = qobject_cast<Agenda *>(t->property("agenda").value<QObject *>())) {   // 2.74 : la grille horaire
            ag->donner_lignes(cellules, nb_lignes, (int)travail.colonnes_de((size_t)element));
        }
        if (auto *lt = qobject_cast<LigneDeTemps *>(t->property("pistes_de").value<QObject *>()))   // 3.109 : toutes ses pistes
            lt->donner_pistes(cellules, nb_lignes, (int)travail.colonnes_de((size_t)element));
        if (auto *lt = qobject_cast<LigneDeTemps *>(t->property("ligne_de_temps").value<QObject *>()))   // 3.69 (H6)
            lt->donner_lignes(cellules, nb_lignes, (int)travail.colonnes_de((size_t)element));
        if (auto *ap = qobject_cast<Apercu *>(t->property("apercu").value<QObject *>()))   // 3.76 (H5)
            ap->donner_lignes(cellules, nb_lignes, (int)travail.colonnes_de((size_t)element));
        const int nc = t->columnCount();
        // Atelier 1.157 : des colonnes « à la taille du contenu » se remesurent à chaque cellule posée, sur toutes les lignes, dès que la
        // liste est à l'écran : 600 tours relus après la fermeture d'un tour bloquaient l'application 45 secondes (Drogman,
        // 14 décembre 2026). La mesure est suspendue le temps du remplissage, puis faite une fois.
        QHeaderView *titres = t->horizontalHeader();
        const bool a_mesurer = nc > 0 && titres->sectionResizeMode(0) == QHeaderView::ResizeToContents;
        if (a_mesurer) titres->setSectionResizeMode(QHeaderView::Interactive);
        t->setUpdatesEnabled(false);
        t->setRowCount(nb_lignes);
        for (int r = 0; r < nb_lignes; r++) {
            const bool total = r * nc < cellules.size() && cellules[r * nc].startsWith(QChar(0x1c));   // § 22.3
            for (int c = 0; c < nc && r * nc + c < cellules.size(); c++) {
                QString x = cellules[r * nc + c];
                if (total && c == 0) x = x.mid(1);
                auto *i = new CelluleTriable(x);   // 70 avant 130, les dates dans l'ordre du calendrier
                if (total) {   // en gras, ni sélectionnable ni choisie
                    QFont f = i->font();
                    f.setBold(true);
                    i->setFont(f);
                    i->setFlags(Qt::ItemIsEnabled);
                    i->setData(ROLE_TOTAL, true);
                }
                if (x.size() > 1 && x[0] == QChar(0x1d)) {   // une étiquette (§ 16.15) : les couleurs du navigateur
                    const auto p = teinte_etiquette(x[1]);
                    i->setText(x.mid(2));
                    if (!p.first.isEmpty()) {
                        i->setBackground(QColor(p.first));
                        i->setForeground(QColor(p.second));
                        QFont f = i->font();
                        f.setBold(true);
                        i->setFont(f);
                    }
                }
                i->setData(Qt::UserRole, r);   // le rang dans la liste de la machine, quel que soit le tri à l'écran
                t->setItem(r, c, i);
            }
        }
        // l'ordre du programme d'abord ; un tri choisi à l'écran (clic sur un titre) se garde d'une relecture à l'autre
        const int col = t->property("tri").isValid() ? t->property("tri").toInt() : -1;
        if (col >= 0) t->sortItems(col, (Qt::SortOrder)t->property("ordre").toInt());
        epingler_total(t);
        if (a_mesurer) titres->setSectionResizeMode(QHeaderView::ResizeToContents);
        t->setUpdatesEnabled(true);
        if (t->property("rang-garde").isValid()) {   // 3.143 : après une bascule de langue, la ligne choisie, par son rang
            const int rang = t->property("rang-garde").toInt();
            t->setProperty("rang-garde", QVariant());
            for (int r = 0; r < t->rowCount(); r++)
                if (t->item(r, 0) && t->item(r, 0)->data(Qt::UserRole).toInt() == rang) { t->setCurrentCell(r, t->currentColumn() >= 0 ? t->currentColumn() : 0); break; }
        }
        if (auto *jeu = qobject_cast<QWidget *>(t->property("cartes").value<QObject *>())) {
            // les cartes (2.19) : la première colonne en grand, les étiquettes à droite, la deuxième dessous, les autres
            // jointes par « · » ; un clic choisit la ligne, comme un double-clic dans une liste
            auto *g = qobject_cast<QGridLayout *>(jeu->layout());
            for (QPushButton *b : jeu->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) b->deleteLater();
            for (QLabel *l : jeu->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly)) l->deleteLater();
            int n = 0;
            for (int r = 0; r < nb_lignes && g; r++) {
                if (r * nc >= cellules.size() || cellules[r * nc].startsWith(QChar(0x1c))) continue;
                auto *b = new QPushButton(jeu);
                b->setProperty("role", "carte");
                auto *dedans = new QVBoxLayout(b);
                dedans->setContentsMargins(20, 16, 20, 16);
                dedans->setSpacing(6);
                auto *tete = new QHBoxLayout;
                auto *grand = new QLabel(cellules[r * nc].startsWith(QChar(0x1d)) ? cellules[r * nc].mid(2) : cellules[r * nc]);
                grand->setProperty("niveau", "carte-grand");
                tete->addWidget(grand, 1);
                QStringList detail;
                QString nom;
                for (int c = 1; c < nc && r * nc + c < cellules.size(); c++) {
                    const QString x = cellules[r * nc + c];
                    if (x.size() > 1 && x[0] == QChar(0x1d)) {   // une étiquette : sa couleur, comme dans une liste
                        auto *e = new QLabel(x.mid(2));
                        const auto p = teinte_etiquette(x[1]);
                        if (!p.first.isEmpty())
                            e->setStyleSheet(QString("background: %1; color: %2; font-weight: 600; font-size: 12px; "
                                                     "padding: 3px 9px; border-radius: 9px;").arg(p.first, p.second));
                        tete->addWidget(e, 0, Qt::AlignTop);
                    } else if (!x.isEmpty()) {
                        if (nom.isEmpty()) nom = x; else detail << x;
                    }
                }
                dedans->addLayout(tete);
                if (!nom.isEmpty()) { auto *l = new QLabel(nom); l->setProperty("niveau", "carte-nom"); dedans->addWidget(l); }
                if (!detail.isEmpty()) { auto *l = new QLabel(detail.join(QString::fromUtf8(" · "))); l->setProperty("niveau", "carte-detail"); dedans->addWidget(l); }
                for (QLabel *l : b->findChildren<QLabel *>()) l->setAttribute(Qt::WA_TransparentForMouseEvents);
                b->setAccessibleName(grand->text() + " " + nom);
                b->setMinimumHeight(dedans->sizeHint().height());
                connect(b, &QPushButton::clicked, this, [this, element, r, t] {
                    // la ligne choisie dans la table cachée : « la séance choisie de l'écran » se lit là
                    for (int q = 0; q < t->rowCount(); q++)
                        if (t->item(q, 0) && t->item(q, 0)->data(Qt::UserRole).toInt() == r) { t->setCurrentCell(q, 0); break; }
                    envoyer_evenement(EVENEMENT_CHOIX, element, r);
                });
                g->addWidget(b, n / 3, n % 3);
                n++;
            }
            if (!n && g) {
                auto *vide = new QLabel(texte_chrome(CH_RIEN_POUR_LINSTANT), jeu);
                vide->setProperty("niveau", "carte-detail");
                g->addWidget(vide, 0, 0, 1, 3);
            }
        }
    });
    // les clés d'une zone liée, changées depuis l'ouverture (3 novembre 2026) : le menu les reprend, la valeur choisie
    // gardée ; elles arrivent avant les valeurs, qui la posent ensuite
    connect(&travail, &Travail::ecran_choix, this, [this](int k, const QStringList &c) {
        if (k >= 0 && k < travail.choix_zones.size()) travail.choix_zones[k] = c;
        if (k < 0 || k >= zones.size()) return;
        auto *m = qobject_cast<QComboBox *>(zones[k]);
        if (!m) return;
        const QString garde = m->currentText();
        const QSignalBlocker silence(m);
        m->clear();
        m->addItem(QString());
        m->addItems(c);
        if (!garde.isEmpty() && m->findText(garde) < 0) m->addItem(garde);
        m->setCurrentIndex(qMax(0, m->findText(garde)));
    });
    // le son d'une zone (son) venu de la machine (atelier 1.32) : un feuillet rouvert s'écoute. Il suit ecran_valeurs : la
    // description qu'elle vient de montrer est celle de ce son, qu'elle ne retirera donc pas à la prochaine attente.
    connect(&travail, &Travail::ecran_son, this, [this](int k, const QByteArray &octets, const QString &nom) {
        if (k < 0 || k >= zones.size() || !zones[k]) return;
        auto *bf = qobject_cast<QPushButton *>(zones[k]);
        if (!bf) return;
        auto *lecteur = qobject_cast<LecteurSon *>(bf->property("lecteur").value<QObject *>());
        if (!lecteur) return;
        lecteur->donner(octets, nom);
        bf->setProperty("son-envoye", false);
        bf->setProperty("valeur-son", octets.isEmpty() ? QString() : bf->property("valeur-recue").toString());
    });
    connect(&travail, &Travail::ecran_valeurs, this, [this](const QStringList &v) {
        // l'aperçu (3.76) suit la zone de sa tête : les valeurs se posent en silence, il la relit une fois posées
        QTimer::singleShot(0, this, [this] {
            for (Apercu *ap : findChildren<Apercu *>()) {
                auto *zone = qobject_cast<QLineEdit *>(ap->property("zone-tete").value<QObject *>());
                bool ok = false;
                const long i = zone ? zone->text().trimmed().remove(QChar('\'')).toLong(&ok) : 0;
                if (ok && i != ap->position()) ap->aller_a(i);
            }
        });
        for (int k = 0; k < v.size() && k < zones.size(); k++) {
            QWidget *z = zones[k];
            if (!z) continue;
            QSignalBlocker b(z);   // montrer la valeur n'est pas un changement
            if (z->property("multiple").toBool()) {   // les clés cochées, U+001E entre elles
                const QStringList coches = v[k].split(QChar(0x1e), Qt::SkipEmptyParts);
                for (QCheckBox *c : z->findChildren<QCheckBox *>()) {
                    QSignalBlocker bc(c);
                    c->setChecked(coches.contains(c->property("cle").toString()));
                }
            } else if (auto *l = qobject_cast<QLineEdit *>(z)) {
                if (!l->property("masque").toBool() || l->text().isEmpty() == v[k].isEmpty()) l->setText(v[k]);
                suivre_curseur(l);   // 3.141
                // masqué : la valeur de la machine ne s'y réécrit pas, sauf pour vider le champ quand elle l'est
            }
            else if (auto *bf = qobject_cast<QPushButton *>(z); bf && bf->property("fichier").toBool()) {   // le fichier actuel
                bf->setText(v[k].isEmpty() ? texte_chrome(CH_CHOISIR_FICHIER) : v[k] + texte_chrome(CH_CHANGER_FICHIER));
                bf->setProperty("valeur-recue", v[k]);   // atelier 1.32 : ecran_son, qui suit, la reconnaît pour sienne
                // La machine décrit le son à sa façon (« un fichier de 44 octets ») : la première valeur après un envoi
                // est celle du son envoyé ; une autre ensuite (vidé, ou venu d'un objet) n'est plus le son connu ici.
                if (auto *lecteur = qobject_cast<LecteurSon *>(bf->property("lecteur").value<QObject *>())) {
                    if (bf->property("son-envoye").toBool()) {
                        bf->setProperty("son-envoye", false);
                        bf->setProperty("valeur-son", v[k]);
                    } else if (v[k].isEmpty() || v[k] != bf->property("valeur-son").toString())
                        lecteur->donner(QByteArray(), QString());
                }
            }
            else if (z->property("radios").toBool()) {   // boutons radio (§ 22.7) : celui de la valeur, sinon aucun
                auto *g = z->findChild<QButtonGroup *>();
                if (g) {
                    g->setExclusive(false);
                    for (auto *b : g->buttons()) b->setChecked(b->property("valeur").toString() == v[k]);
                    g->setExclusive(true);
                }
            } else if (auto *p = qobject_cast<QPlainTextEdit *>(z)) {
                if (p->toPlainText() != v[k]) p->setPlainText(v[k]);
                p->document()->setModified(false);
            }
            else if (auto *c = qobject_cast<QCheckBox *>(z)) c->setChecked(v[k] == "oui");
            else if (auto *m = qobject_cast<QComboBox *>(z)) {
                // un objet créé pendant que l'écran est ouvert (« Nouveau patient ») n'est pas encore dans la liste : il
                // s'y ajoute, au lieu de laisser la zone vide (le navigateur fait de même)
                if (!v[k].isEmpty() && m->findText(v[k]) < 0) m->addItem(v[k]);
                m->setCurrentIndex(qMax(0, m->findText(v[k])));
            }
        }
    });
    connect(&travail, &Travail::ecran_etats, this, [this](const QVector<int> &e) {   // § 22.6
        etats_recus = e;
        for (int k = 0; k < e.size() && k < controles_ecran.size(); k++) {
            QWidget *w = controles_ecran[k];
            if (!w) continue;
            w->setVisible(!(e[k] & 2));
            QWidget *actif = k < zones.size() && zones[k] ? zones[k] : w;   // une zone : son contrôle, le libellé reste lisible
            if (!actif->property("lecture-seule").toBool()) actif->setEnabled(!(e[k] & 1));
            // § 15.7 : le micro suit l'état de sa zone, pas celui de l'écran entier ; isEnabled() regardait aussi l'écran,
            // encore désactivé à ce moment (il ne l'est plus qu'en attente) : le micro restait grisé pour de bon
            if (auto *micro = qobject_cast<QWidget *>(actif->property("micro").value<QObject *>()))
                micro->setEnabled(!(e[k] & 1) && !actif->property("lecture-seule").toBool());
        }
    });
    connect(&travail, &Travail::ecran_erreurs_zones, this, [this](const QVector<int> &els, const QStringList &msgs) {
        // les zones en faute (§ 22.6) : chacune son message sous son libellé, jusqu'au prochain geste
        effacer_erreurs_zones();
        // une saisie refusée arrête le clic qui la suivait (6 décembre 2026) : « Enregistrer » partait avec l'ancienne
        // valeur, et l'écran se fermait sur un refus que personne ne voyait
        if (!els.isEmpty()) { clic_en_attente = -1; ecran_du_clic = nullptr; }
        for (int i = 0; i < els.size(); i++) {
            QWidget *conteneur = controles_ecran.value(els[i]);
            auto *rang = conteneur ? qobject_cast<QVBoxLayout *>(conteneur->layout()) : nullptr;
            if (!rang) continue;
            auto *l = new QLabel(msgs.value(i));
            l->setObjectName("erreur-zone");
            l->setWordWrap(true);
            l->setStyleSheet("color: #b3261e; font-weight: 600;");
            rang->insertWidget(qMin(1, rang->count()), l);   // sous le libellé
        }
    });
    connect(&travail, &Travail::transcrire_zone, this, &Execution::transcrire_dans);   // en arrière-plan (24 octobre 2026)
    connect(&travail, &Travail::ecran_texte, this, [this](int k, const QString &t) {   // le texte calculé (2.24)
        if (k < 0) {   // le titre calculé (2.33) : le titre de l'écran montré, et celui de la fenêtre
            if (vue_ecran)
                if (auto *l = vue_ecran->findChild<QLabel *>("titre-ecran")) l->setText(t);
            setWindowTitle(t);
            return;
        }
        if (k < tables.size() && tables[k])   // la grille d'un agenda (2.74)
            if (auto *ag = qobject_cast<Agenda *>(tables[k]->property("agenda").value<QObject *>())) { ag->donner_grille(t); return; }
        if (k < tables.size() && tables[k])   // l'aperçu du film (3.100) : son montage, le texte d'un « .clap »
            if (auto *ap = qobject_cast<Apercu *>(tables[k]->property("apercu").value<QObject *>())) { ap->donner_film(t); return; }
        if (auto *l = qobject_cast<QLabel *>(controles_ecran.value(k))) l->setText(t);
    });
    connect(&travail, &Travail::ecran_image, this, [this](int k, const QByteArray &o) {   // l'image calculée (§ 22.8)
        auto *l = qobject_cast<QLabel *>(controles_ecran.value(k));
        if (!l) return;
        const QVector<int> p = k < travail.places.size() ? travail.places[k] : QVector<int>();
        montrer_image(l, o, QString(), p.size() == 4 ? p[2] : 0, p.size() == 4 ? p[3] : 0);
        if (p.size() == 4) l->resize(taille_placee(l, p[2], p[3]));   // en position libre : sa boîte suit l'image
    });
    connect(&travail, &Travail::ecran_attente, this, [this] {
        attente_ecran = true;
        occupe_minuterie->stop();   // atelier 1.94 : le geste est fini
        occupe->hide();
        if (vue_ecran) vue_ecran->setEnabled(true);
        etat->setText("L'écran attend.");
        if (!transcrits_a_envoyer.isEmpty()) {   // un texte transcrit pendant que la machine travaillait : il part d'abord
            const int cible = transcrits_a_envoyer.firstKey();
            texte_envoye = transcrits_a_envoyer.take(cible).toUtf8();
            envoyer_evenement(EVENEMENT_CHANGEMENT, cible, 0);
            return;
        }
        if (!captures.isEmpty()) {   // un passage capté pendant que la machine travaillait (2.69)
            const int avant = captures.size();
            envoyer_capture();
            if (captures.size() < avant && !attente_ecran) return;
        }
        while (!changements_en_attente.isEmpty()) {   // une zone changée pendant le travail : son événement, maintenant
            const ChangementGarde c = changements_en_attente.takeFirst();
            if (!vue_ecran || vue_ecran != c.ecran) {   // un autre écran : le changement n'a plus de sens
                remettre_menu_langue(c.menu);   // le menu de l'écran recouvert ne doit pas montrer une langue qui n'est pas prise
                continue;
            }
            texte_envoye = c.texte;
            envoyer_evenement(EVENEMENT_CHANGEMENT, c.element, 0);
            return;
        }
        if (focus_a_rendre) {   // 3.143 : après la bascule de langue, le contrôle qui avait le focus le retrouve (point 1)
            QWidget *f = focus_a_rendre;
            focus_a_rendre = nullptr;
            if (vue_ecran && vue_ecran->isAncestorOf(f) && f->isVisible() && f->isEnabled()) f->setFocus(Qt::OtherFocusReason);
        }
        if (travail.transcriptions_en_cours == 0 && clic_apres_transcription >= 0) {   // le clic retenu, maintenant que tout est là
            const int k = clic_apres_transcription;
            clic_apres_transcription = -1;
            cliquer(k);
            return;
        }
        if (clic_en_attente >= 0) {   // le clic qu'une zone avait devancé : un seul geste suffit
            const int k = clic_en_attente;
            const bool meme_ecran = vue_ecran && vue_ecran == ecran_du_clic;
            clic_en_attente = -1;
            ecran_du_clic = nullptr;
            if (meme_ecran) cliquer(k);   // une autre zone encore modifiée part d'abord, puis le clic
        }
    });
    connect(&travail, &Travail::ecran_erreur, this, [this](const QString &m) {
        if (erreur_ecran) { erreur_ecran->setText(m); erreur_ecran->show(); }
        if (signal_ecran) signal_ecran->hide();   // un refus efface ce qu'avait dit le geste précédent
    });
    // « Signaler » (2.71) : par-dessus l'écran, au pied de la fenêtre ; il ne prend ni le focus ni les clics
    signal_ecran = new QLabel(this);
    signal_ecran->setProperty("message", "signal");
    signal_ecran->setWordWrap(true);
    signal_ecran->setAttribute(Qt::WA_TransparentForMouseEvents);
    signal_ecran->setAccessibleName(QString::fromUtf8("Message"));
    signal_ecran->hide();
    signal_minuterie = new QTimer(this);
    signal_minuterie->setSingleShot(true);
    connect(signal_minuterie, &QTimer::timeout, signal_ecran, &QWidget::hide);
    connect(&travail, &Travail::ecran_signal, this, [this](const QString &m) {
        signal_ecran->setText(m);
        signal_ecran->show();
        placer_signal();
        signal_ecran->raise();
        // le temps de lire : 4 secondes, plus une par tranche de 40 caractères, 10 au plus
        signal_minuterie->start(qMin(10000, 4000 + 1000 * (int)(m.size() / 40)));
    });
    // Un geste qui dure (atelier 1.94) : passé une demi-seconde sans que l'écran attende de nouveau, « Un instant… » et
    // une barre qui va et vient, au pied de la fenêtre ; ni focus ni clics. Elle s'ôte quand l'écran attend ou se ferme.
    occupe = new QWidget(this);
    occupe->setObjectName("occupe");
    occupe->setAttribute(Qt::WA_TransparentForMouseEvents);
    {
        auto *pile = new QVBoxLayout(occupe);
        pile->setContentsMargins(0, 0, 0, 0);
        pile->setSpacing(4);
        auto *mot = new QLabel(texte_chrome(CH_TRAVAIL_EN_COURS), occupe);
        mot->setProperty("message", "occupe");   // habillé comme un signalement, sans en être un
        mot->setAlignment(Qt::AlignCenter);
        auto *barre = new QProgressBar(occupe);
        barre->setRange(0, 0);   // sans mesure : elle va et vient
        barre->setTextVisible(false);
        barre->setFixedHeight(6);
        pile->addWidget(mot);
        pile->addWidget(barre);
    }
    occupe->hide();
    occupe_minuterie = new QTimer(this);
    occupe_minuterie->setSingleShot(true);
    connect(occupe_minuterie, &QTimer::timeout, this, [this] {
        if (attente_ecran || !vue_ecran) return;
        occupe->show();
        placer_occupe();
        occupe->raise();
    });
    connect(&travail, &Travail::ecran_ferme, this, [this] {
        occupe_minuterie->stop();
        occupe->hide();
        if (vue_ecran) { vue_ecran->deleteLater(); vue_ecran = nullptr; }
        tables.clear();
        boutons_ecran.clear();
        zones.clear();
        controles_ecran.clear();
        erreur_ecran = nullptr;
        attente_ecran = false;
        if (!recouverts.isEmpty()) {   // l'écran du dessous revient (§ 22.3)
            const EcranMontre e = recouverts.takeLast();
            if (recouverts.isEmpty() && reduction) {   // l'écran principal retrouve sa taille
                setGeometry(geometry().adjusted(-reduction, -reduction, reduction, reduction));
                reduction = 0;
            }
            vue_ecran = e.vue;
            erreur_ecran = e.erreur;
            tables = e.tables;
            boutons_ecran = e.boutons;
            zones = e.zones;
            controles_ecran = e.controles;
            vue_ecran->show();
            vue_ecran->setEnabled(false);
            setWindowTitle(e.titre);
        }
        ranger();
    });
    connect(&travail, &Travail::reponses, this, [this](const QString &echo) {
        QTextCursor c(fil->document());
        c.movePosition(QTextCursor::End);
        QTextCharFormat format;
        format.setFont(fil->font());
        format.setForeground(Theme::courant().couleur("accent"));
        c.insertText(echo, format);
        fil->setTextCursor(c);
        fil->ensureCursorVisible();
    });
    connect(&travail, &Travail::fin, this, &Execution::terminer);

    // Un signal d'arrêt venu de l'atelier (grym_interruption) débloque aussi une question en attente.
    auto *veille = new QTimer(this);
    connect(veille, &QTimer::timeout, this, [this] {
        if (grym_fermeture_demandee && !fermer_a_la_fin) {   // l'atelier a demandé l'arrêt : on ferme ensuite
            fermer_a_la_fin = true;
            if (fini) close();
        }
        if (grym_interruption && attente) envoyer(2);
        if (grym_interruption && attente_ecran) {
            attente_ecran = false;
            travail.issue = 2;
            travail.reponse.release();
        }
    });
    veille->start(150);
}

void Execution::demarrer() {
    // atelier 1.97 : le moteur du film, s'il est livré, se prépare dès l'ouverture, à part : son premier lancement fait
    // l'inventaire des greffons de GStreamer, qui peut durer ; le premier geste de montage ne l'attend plus autant
    if (!qEnvironmentVariableIsSet("GRYMOIR_ESSAIS")) {
        const QString film = outil_livre("grym-film", QCoreApplication::applicationDirPath());
        if (!film.isEmpty()) QProcess::startDetached(film, { "sorties" });
    }
    ranger();
    travail.start();
}

// Le micro, à l'ouverture d'un programme qui en a besoin (§ 15.7). macOS ne demande qu'une fois : jamais décidé, la
// question part tout de suite ; déjà refusé, on dit où le rendre, avec un bouton qui ouvre la bonne page des réglages.
// Ailleurs (Linux, Windows, Qt 6.4), rien à demander.
void Execution::demander_micro() {
    setProperty("micro_demande", true);   // pour les essais : la demande est partie
    // les essais (GRYMOIR_ESSAIS) ne demandent rien à macOS : une boîte invisible (QT_QPA_PLATFORM=offscreen) les
    // bloquait jusqu'à ce qu'on les interrompe
    if (!qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS")) return;
    switch (etat_micro()) {
    case EtatMicro::Indecis:
        ::demander_micro(this, [this](EtatMicro e) {
            if (e == EtatMicro::Refuse) demander_micro();
        });
        return;
    case EtatMicro::Refuse: {
        if (micro_signale) return;   // une fois par lancement
        micro_signale = true;
        // une boîte qui n'arrête rien : le programme continue derrière elle
        auto *boite = new QMessageBox(QMessageBox::Information, QString::fromUtf8("Micro"),
                                      QString::fromUtf8("Ce programme sait enregistrer des dictées, mais le micro lui est refusé."),
                                      QMessageBox::NoButton, this);
        boite->setAttribute(Qt::WA_DeleteOnClose);
        boite->setInformativeText(QString::fromUtf8("Pour l'autoriser : ") + ou_autoriser_micro()
                                  + QString::fromUtf8(", puis cocher cette application. Elle se relance ensuite."));
        const QUrl page = page_reglages_micro();   // atelier 1.36 : la page de chaque système, aucune sous Linux
        QPushButton *ouvrir = page.isEmpty() ? nullptr : boite->addButton(QString::fromUtf8("Ouvrir les réglages"), QMessageBox::AcceptRole);
        boite->addButton(page.isEmpty() ? QString::fromUtf8("Fermer") : QString::fromUtf8("Plus tard"), QMessageBox::RejectRole);
        connect(boite, &QMessageBox::buttonClicked, this, [ouvrir, page](QAbstractButton *b) {
            if (ouvrir && b == ouvrir) QDesktopServices::openUrl(page);
        });
        boite->setModal(false);
        boite->show();
        return;
    }
    case EtatMicro::Accorde:
        return;
    }
}

// Détruite pendant l'exécution (fin brutale du processus principal) : on arrête la machine, qui annule,
// et on l'attend ; un fil détruit en marche emporterait tout sans annulation.
// Le veilleur de l'application (3.64). macOS et Linux : un QProcess (jamais fork() dans un programme à plusieurs fils),
// dont le veilleur surveille le père par GRYM_VEILLEUR_PARENT, et que SIGTERM arrête après l'occurrence en cours.
// Windows : veilleur_fils_lancer, comme l'aiguilleur (CreateProcess, un événement pour l'arrêt).
#ifdef Q_OS_WIN
static VeilleurFils veilleur_windows;
#endif

void Execution::lancer_veilleur() {
    if (!veilleur_voulu || veilleur_lance) return;
    veilleur_lance = true;   // une fois, quoi qu'il arrive
    // un programme sans échéance : le veilleur le dit (« rien à veiller ») et s'arrête aussitôt, de lui-même
    const QByteArray programme = travail.chemin_du_programme().toUtf8();
    const QByteArray base = travail.base_imposee.toUtf8(), ecriture = travail.dossier_ecriture.toUtf8();
#ifdef Q_OS_WIN
    if (!mot_de_passe_pour_veilleur.isEmpty()) qputenv("GRYM_MOT_DE_PASSE_BASE", mot_de_passe_pour_veilleur);
    veilleur_fils_lancer(&veilleur_windows, QCoreApplication::applicationFilePath().toUtf8().constData(), programme.constData(),
                         base.isEmpty() ? nullptr : base.constData(), ecriture.isEmpty() ? nullptr : ecriture.constData());
    if (!mot_de_passe_pour_veilleur.isEmpty()) qunsetenv("GRYM_MOT_DE_PASSE_BASE");
#else
    veilleur = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("GRYM_VEILLEUR_PARENT", QString::number(QCoreApplication::applicationPid()));
    env.remove("GRYM_SESSION");
    if (!mot_de_passe_pour_veilleur.isEmpty()) env.insert("GRYM_MOT_DE_PASSE_BASE", QString::fromUtf8(mot_de_passe_pour_veilleur));
    veilleur->setProcessEnvironment(env);
    veilleur->setProcessChannelMode(QProcess::ForwardedChannels);   // son journal, dans celui de l'application
    veilleur->setStandardInputFile(QProcess::nullDevice());
    QStringList args{"veiller", QString::fromUtf8(programme)};
    if (!base.isEmpty()) args << "--base" << QString::fromUtf8(base);
    if (!ecriture.isEmpty()) args << "--ecriture" << QString::fromUtf8(ecriture);
    veilleur->start(QCoreApplication::applicationFilePath(), args);
#endif
    mot_de_passe_pour_veilleur.fill(0);
    mot_de_passe_pour_veilleur.clear();
}

// L'application se ferme : le veilleur finit l'occurrence en cours (30 s au plus), puis s'arrête ; au-delà, il est arrêté
// net, sa transaction s'annule et l'occurrence reste à jouer (comme pour les autres hôtes, § 23.7).
void Execution::arreter_veilleur() {
#ifdef Q_OS_WIN
    veilleur_fils_arreter(&veilleur_windows);
#else
    if (!veilleur) return;
    if (veilleur->state() != QProcess::NotRunning) {
        hide();   // la fenêtre disparaît tout de suite ; le veilleur peut prendre jusqu'à 30 s pour finir
        veilleur->terminate();
        if (!veilleur->waitForFinished(30000)) {
            veilleur->kill();
            veilleur->waitForFinished(5000);
        }
    }
    veilleur->deleteLater();
    veilleur = nullptr;
#endif
}

// « grym-atelier veiller programme … » : voir execution.h
int veiller_application(const char *programme, const char *base, const char *ecriture, bool un_tour) {
    static Interface i = {};   // sans écran : la machine n'ouvre rien, ne demande rien
    i.envoyer = iface_envoyer;
    i.courriel = iface_courriel;
    i.transcrire = iface_transcrire;
    i.duree_son = iface_duree_son;
    i.transcrire_segments = iface_transcrire_segments;
    i.separer_voix = iface_separer_voix;
    i.compresser = iface_compresser;
    i.relever = iface_relever;   // 3.65
    i.relever_message = iface_relever_message;
    veilleur_hote(&i);
    return veilleur_veiller(programme, base && *base ? base : nullptr, ecriture && *ecriture ? ecriture : nullptr, un_tour ? 1 : 0);
}

Execution::~Execution() {
    arreter_veilleur();   // 3.64 : rien hors d'une application fabriquée
    if (travail.isRunning()) {
        grym_interruption = 1;
        attente = attente_ecran = false;
        // La machine peut être entre deux attentes : un écran fermé, celui d'en dessous pas encore annoncé (son signal
        // ne passera plus, la boucle d'événements est finie). On lui redit « fermé » jusqu'à ce qu'elle s'arrête, sans
        // jamais laisser plus d'un jeton d'avance ; avant, la fenêtre fermée sur deux écrans emboîtés attendait toujours.
        do {
            travail.issue = 2;
            if (travail.reponse.available() == 0) travail.reponse.release();
        } while (!travail.wait(50));
    }
}

void Execution::ecrire(const QString &t, bool erreur) {
    const bool premiere = fil->document()->isEmpty();
    QTextCursor c(fil->document());
    c.movePosition(QTextCursor::End);
    QTextCharFormat format;
    format.setFont(fil->font());
    if (erreur) format.setForeground(Theme::courant().couleur("danger"));
    c.insertText(t, format);
    fil->setTextCursor(c);
    fil->ensureCursorVisible();
    if (premiere) ranger();
}

void Execution::poser() {
    delete zone->layout();
    qDeleteAll(zone->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    auto *forme = new QFormLayout(zone);
    const int n = (int)travail.n;
    controles = QVector<QWidget *>(n, nullptr);
    videurs = QVector<QWidget *>(n, nullptr);
    const bool premiere = travail.nouvelle;
    if (premiere) {
        travail.saisies = QVector<Saisie>(n);
        fichiers_choisis = QVector<Saisie>(n);
    }
    QWidget *focus = nullptr;
    for (int k = 0; k < n; k++) {
        const Champ *ch = &travail.champs[k];
        const bool accepte = travail.acceptes[k];
        // la valeur à montrer : ce qui a été tapé (après un refus), sinon la valeur actuelle ou de départ
        const QString valeur = !premiere ? travail.saisies[k].ligne : QString::fromUtf8(ch->valeur ? ch->valeur : "");
        QWidget *w = nullptr;
        if (est_fichier(ch)) {
            auto *ligne = new QWidget;
            auto *h = new QHBoxLayout(ligne);
            h->setContentsMargins(0, 0, 0, 0);
            auto *choisir = new QPushButton("Choisir…");
            auto *nom = new QLabel(accepte ? "reçu"
                                   : !fichiers_choisis[k].nom_fichier.isEmpty() ? fichiers_choisis[k].nom_fichier
                                   : ch->valeur ? QString("actuel : %1").arg(QString::fromUtf8(ch->valeur))
                                                : QString("aucun"));
            choisir->setEnabled(!accepte);
            const bool image = std::strcmp(ch->type, "image") == 0, son = std::strcmp(ch->type, "son") == 0;
            LecteurSon *lecteur = nullptr;
            EnregistreurSon *micro = nullptr;
            if (son) {   // § 15.7 : écouter ce qui est choisi ou enregistré ; enregistrer au micro
                lecteur = new LecteurSon;
                micro = new EnregistreurSon;
                lecteur->signaler = [this](const QString &m) { etat->setText(m); };
                if (fichiers_choisis[k].fichier) lecteur->donner(fichiers_choisis[k].octets, fichiers_choisis[k].nom_fichier);
                micro->setEnabled(!accepte);
                micro->enregistre = [this, k, nom, lecteur](const QByteArray &octets, const QString &n) {
                    fichiers_choisis[k].fichier = true;
                    fichiers_choisis[k].octets = octets;
                    fichiers_choisis[k].nom_fichier = n;
                    nom->setText(n);
                    lecteur->donner(octets, n);
                };
            }
            connect(choisir, &QPushButton::clicked, this, [this, k, nom, image, son, lecteur] {
                const QString c = QFileDialog::getOpenFileName(this, texte_chrome(CH_CHOISIR_FICHIER).remove(QChar(0x2026)), QString(),
                                                               image ? "Images (*.png *.jpg *.jpeg *.gif *.webp)"
                                                               : son ? filtre_sons() : QString());
                if (c.isEmpty()) return;
                QByteArray octets;
                QString n, e;
                if (son) {   // une vidéo (3.71) : son son seul, en MP3 ; illisible, un message, et la zone ne change pas
                    if (!lire_son_choisi(c, &octets, &n, &e)) { etat->setText(e); return; }
                } else {
                    QFile f(c);
                    if (!f.open(QIODevice::ReadOnly)) return;
                    octets = f.readAll();
                    n = QFileInfo(c).fileName();
                }
                fichiers_choisis[k].fichier = true;
                fichiers_choisis[k].octets = octets;
                fichiers_choisis[k].nom_fichier = n;
                nom->setText(fichiers_choisis[k].nom_fichier);
                if (lecteur) lecteur->donner(fichiers_choisis[k].octets, fichiers_choisis[k].nom_fichier);
            });
            h->addWidget(choisir);
            if (lecteur) { h->addWidget(lecteur); h->addWidget(micro); }
            h->addWidget(nom, 1);
            w = ligne;
        } else if (est_oui_non(ch) || ch->suggestions_completes) {
            auto *menu = new QComboBox;
            QString v = valeur;
            if (est_oui_non(ch)) {
                if (v == "vrai") v = "oui";
                if (v == "faux") v = "non";
                if (ch->facultatif || (v != "oui" && v != "non")) menu->addItem(QString());
                menu->addItems({"oui", "non"});
            } else {   // un lien, tous les objets connus : un menu (docs/v2.md, § 10)
                menu->addItem(QString());
                QStringList cles;
                for (size_t j = 0; j < ch->nb_suggestions; j++) cles << QString::fromUtf8(ch->suggestions[j]);
                if (!v.isEmpty() && !cles.contains(v)) menu->addItem(v);   // dans la corbeille : jamais perdu
                menu->addItems(cles);
            }
            menu->setCurrentIndex(qMax(0, menu->findText(v)));
            w = menu;
        } else {
            auto *ligne = new QLineEdit(valeur);
            if (ch->nb_suggestions) {
                QStringList cles;
                for (size_t j = 0; j < ch->nb_suggestions; j++) cles << QString::fromUtf8(ch->suggestions[j]);
                auto *completion = new QCompleter(cles, ligne);
                completion->setCaseSensitivity(Qt::CaseInsensitive);
                ligne->setCompleter(completion);
            }
            connect(ligne, &QLineEdit::returnPressed, this, [this] { envoyer(0); });
            if (ch->type && std::strcmp(ch->type, "date") == 0) ajouter_calendrier(ligne);   // comme dans un écran
            if (ch->type && std::strcmp(ch->type, "mot de passe") == 0) {   // la connexion (3.17) : rien ne se voit
                ligne->setEchoMode(QLineEdit::Password);
                ligne->setText(QString());
            }
            w = ligne;
        }
        w->setEnabled(!accepte);
        controles[k] = w;
        QWidget *rangee = w;
        if (ch->videable || !travail.refus[k].isEmpty()) {
            rangee = new QWidget;
            auto *v = new QVBoxLayout(rangee);
            v->setContentsMargins(0, 0, 0, 0);
            auto *h = new QHBoxLayout;
            h->addWidget(w, 1);
            if (ch->videable) {
                auto *vider = new QCheckBox("vider");
                vider->setEnabled(!accepte);
                videurs[k] = vider;
                h->addWidget(vider);
            }
            v->addLayout(h);
            if (!travail.refus[k].isEmpty()) {
                auto *r = new QLabel(travail.refus[k]);
                r->setProperty("erreur", true);
                r->setWordWrap(true);
                v->addWidget(r);
            }
        }
        forme->addRow(QString::fromUtf8(ch->libelle), rangee);
        if (!accepte && !focus) focus = w;
    }
    // la zone des champs grandit selon la question, jusqu'aux trois cinquièmes de la fenêtre
    const int total = partage->height();
    // les contrôles neufs ne sont pas encore montrés, leur taille pas encore calculée : on l'estime
    int rangees = n;
    for (int k = 0; k < n; k++) rangees += !travail.refus[k].isEmpty();
    const int voulu = qMin(bouton_envoyer->sizeHint().height() + 48 + rangees * (QLineEdit().sizeHint().height() + 10),
                           total * 3 / 5);
    attente = true;
    ranger();
    // sous un écran, le partage a trois volets (écran, fil, questions) : la question prend sa place en bas, le fil
    // reste replié s'il l'était ; avec deux volets seulement, l'écran en recevait la taille et la question restait
    // invisible (« Nouveau patient » depuis la séance ne montrait rien)
    QList<int> tailles;
    for (int k = 0; k < partage->count(); k++) tailles << 0;
    const int dernier = partage->count() - 1;
    const int fil_rang = partage->indexOf(fil);
    const int haut = vue_ecran && !fini ? partage->indexOf(vue_ecran) : fil_rang;
    tailles[dernier] = voulu;
    if (fil_rang >= 0 && fil_rang != haut && fil->isVisible()) {
        tailles[fil_rang] = (total - voulu) / 4;
        tailles[haut] = total - voulu - tailles[fil_rang];
    } else if (haut >= 0) {
        tailles[haut] = total - voulu;
    }
    partage->setSizes(tailles);
    bouton_envoyer->setEnabled(true);
    bouton_annuler->setEnabled(true);
    etat->setText("En attente d'une réponse.");
    if (focus) focus->setFocus();
}

void Execution::envoyer(int issue) {
    if (!attente) return;
    const int n = (int)travail.n;
    for (int k = 0; k < n && issue == 0; k++) {
        if (travail.acceptes[k]) continue;
        Saisie s = fichiers_choisis[k];
        if (auto *l = qobject_cast<QLineEdit *>(controles[k])) s.ligne = l->text();
        else if (auto *m = qobject_cast<QComboBox *>(controles[k])) s.ligne = m->currentText();
        if (auto *v = qobject_cast<QCheckBox *>(videurs[k])) s.vider = v->isChecked();
        travail.saisies[k] = s;
    }
    attente = false;
    ranger();
    bouton_envoyer->setEnabled(false);
    bouton_annuler->setEnabled(false);
    for (QWidget *w : controles) if (w) w->setEnabled(false);
    etat->setText(texte_chrome(CH_EN_COURS));
    travail.issue = issue;
    travail.reponse.release();
}

void Execution::arreter() {
    grym_interruption = 1;   // la machine s'arrête au prochain saut arrière ou appel ; le journal annule
    if (attente) envoyer(2);
    if (attente_ecran) {
        attente_ecran = false;
        travail.issue = 2;
        travail.reponse.release();
    }
}

void Execution::montrer_ecran(const QString &titre, const QVector<int> &sortes, const QStringList &textes,
                              const QVector<QStringList> &colonnes) {
    if (vue_ecran) {   // l'écran ouvert passe dessous, masqué ; il reviendra à la fermeture de celui-ci
        vue_ecran->hide();
        recouverts.push_back({vue_ecran, erreur_ecran, tables, boutons_ecran, zones, windowTitle(), controles_ecran});
        vue_ecran = nullptr;
        // l'écran principal est plus grand : un écran qui le recouvre rend la fenêtre de 5 mm plus petite de chaque côté,
        // l'accueil la lui rend en revenant (24 octobre 2026)
        if (recouverts.size() == 1 && !isMaximized() && !isFullScreen()) {
            const QScreen *ec = screen() ? screen() : QGuiApplication::primaryScreen();
            reduction = qRound(5.0 / 25.4 * (ec ? ec->logicalDotsPerInch() : 96.0));
            setGeometry(geometry().adjusted(reduction, reduction, -reduction, -reduction));
        }
    }
    QVector<ElementVue> elements(sortes.size());
    for (int k = 0; k < sortes.size(); k++) {
        elements[k].sorte = sortes[k];
        elements[k].texte = textes[k];
        elements[k].colonnes = colonnes[k];
        elements[k].type = k < travail.types_zones.size() ? travail.types_zones[k] : QString();
        elements[k].choix = k < travail.choix_zones.size() ? travail.choix_zones[k] : QStringList();
        elements[k].facultatif = k < travail.facultatives.size() && travail.facultatives[k];
        elements[k].indication = travail.indications.value(k);
        elements[k].source = travail.sources.value(k);   // 3.133
        if (const QString c = travail.confirmations.value(k); !c.isEmpty()) {   // 2.65
            elements[k].confirmation = c.section(QChar(0x1f), 0, 0);
            elements[k].confirmation_mot = c.section(QChar(0x1f), 1, 1);
            elements[k].confirmation_si_modifie = c.section(QChar(0x1f), 2, 2) == "m";   // 2.67
        }
        elements[k].unite = travail.unites.value(k).mid(1);
        elements[k].unite_devant = travail.unites.value(k).startsWith('<');
        elements[k].longueur_max = travail.longueurs.value(k);
        elements[k].curseur = travail.curseurs.value(k);   // 3.141
        if (k < travail.images.size()) elements[k].octets = travail.images[k];
        const int o = k < travail.options_zones.size() ? travail.options_zones[k] : 0;
        elements[k].plusieurs_lignes = o & 1;
        elements[k].lecture_seule = o & 2;
        elements[k].interrupteur = o & 4;   // § 22.6
        elements[k].principal = o & 64;     // 2.14
        elements[k].tuile = o & 128;        // 2.15
        elements[k].a_cote_du_titre = o & 256;   // 2.17
        elements[k].inverse = o & 512;           // 2.18
        elements[k].cartes = o & 1024;           // 2.19
        elements[k].capitales = o & 2048;        // 2.20
        elements[k].multiple = o & 8;   // § 22.1
        elements[k].recherche = o & 16;   // § 22.6
        elements[k].masque = o & 32;   // § 22.6
        elements[k].dossier = o & 4096;   // 2.32
        elements[k].destructif = o & 8192;   // 2.72
        elements[k].agenda = o & 16384;      // 2.74
        elements[k].objets = o & 32768;      // 3 novembre 2026
        elements[k].largeur_caracteres = (o >> 16) & 0xFF;   // 2.34
        elements[k].raccourci = (char)((o >> 24) & 0x7F);       // 2.68
        elements[k].ligne_de_temps = ((unsigned)o & 0x80000000u) != 0 ? qMax(1, travail.pistes_nommees.value(k) & 0xFF) : 0;   // 3.69 (H6), 3.91
        elements[k].touche = (char)((travail.pistes_nommees.value(k) >> 8) & 0x7F);   // 3.103
        elements[k].coupe = travail.pistes_nommees.value(k) >> 16;   // 3.106 ; un bouton (3.112) : le rang + 1 de la zone de ses fichiers
        elements[k].support = !elements[k].ligne_de_temps && (travail.pistes_nommees.value(k) & 0x40) != 0;   // 3.109 ; 0x40 d'une ligne de temps : ses images clés (3.151)
        elements[k].mobile = !elements[k].ligne_de_temps && (travail.pistes_nommees.value(k) & 0x80) != 0;   // 3.118
        elements[k].graphique = qMax(0, travail.graphiques.value(k));   // § 22.11
        elements[k].apercu = travail.graphiques.value(k) < 0;           // 3.76
        elements[k].tete = elements[k].apercu ? -travail.graphiques.value(k) - 2 : -1;
        if (travail.valeurs_fiche.value(k).size() == 3) {   // une valeur de fiche (§ 22.3)
            const QVector<int> &f = travail.valeurs_fiche[k];
            elements[k].valeur_depuis = f[0];
            elements[k].etiquette = f[1] ? QChar(f[1]) : QChar();
            elements[k].lien = f[2];
        }
        if (k < travail.places.size() && travail.places[k].size() == 4) {   // position libre (§ 22.9)
            const QVector<int> &p = travail.places[k];
            elements[k].place = true;
            elements[k].gauche = p[0];
            elements[k].haut = p[1];
            elements[k].largeur = p[2];
            elements[k].hauteur = p[3];
        }
    }
    // Le logo : grand sur l'écran que le programme ouvre lui-même (aucun écran dessous), petit sur les autres.
    const int taille = Theme::courant().mesure(recouverts.isEmpty() ? "logo-accueil" : "logo-titre");
    // avec une signature (2.16), le logo ne se pose plus près du titre : il reste l'icône de la fenêtre
    VueEcran v = dessiner_ecran(titre, elements, signature.isNull() ? logo : QPixmap(), taille);   // le même dessin que l'aperçu
    serrer_ecran(v.vue);   // les zones serrées, la place en trop en bas (24 octobre 2026)
    {   // 3.118 : « Les boutons se déplacent. » : le rangement que la personne a gardé pour cet écran, et le mode « Arranger »
        QVector<QPushButton *> mobiles;
        for (int k = 0; k < elements.size() && k < v.controles.size(); k++)
            if (elements[k].sorte == ELEMENT_BOUTON && elements[k].mobile && !elements[k].tuile && !elements[k].a_cote_du_titre)
                if (auto *b = qobject_cast<QPushButton *>(v.controles[k])) mobiles << b;
        if (!arrangement) arrangement = new Arrangement(this);
        // 3.133 : la clé est le titre français, la même dans toutes les langues ; jamais un titre traduit
        arrangement->donner(travail.titre_source.isEmpty() ? titre : travail.titre_source, mobiles, v.titre);
    }
    taille_du_titre(v.titre, travail.taille_titre);
    vue_ecran = v.vue;
    erreur_ecran = v.erreur;
    tables = v.tables;
    zones = v.zones;
    controles_ecran = v.controles;
    boutons_ecran = v.boutons;
    setWindowTitle(titre);
    for (int k = 0; k < sortes.size(); k++) {   // les événements, branchés sur les contrôles dessinés
        if (sortes[k] == ELEMENT_LANGUE) {   // 3.143 : choisir une langue ; la machine fait le geste seule
            if (auto *c = qobject_cast<QComboBox *>(v.controles[k]))
                connect(c, &QComboBox::activated, this, [this, k, c](int i) { changer_langue(k, c->itemData(i).toString()); });
            continue;
        }
        if (sortes[k] == ELEMENT_ECOUTE && v.controles[k] && v.controles[k]->layout()) {   // 2.69 : le vrai bandeau
            QWidget *cadre = v.controles[k];
            if (auto *apercu = cadre->findChild<QLabel *>("ecoute-apercu")) apercu->deleteLater();
            // les essais (GRYMOIR_ESSAIS) n'ouvrent ni entrée ni micro : ils nourrissent le bandeau à la main
            auto *e = new Ecoute(textes[k], travail.silences.value(k), cadre, qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS"));
            cadre->layout()->addWidget(e);
            e->capte = [this, e, k](const QByteArray &wav, const QString &nom) {
                captures.push_back({QPointer<QWidget>(e), k, wav, nom});
                envoyer_capture();
            };
            continue;
        }
        if (auto *tab = v.tables[k]; tab && tab->property("agenda").isValid()) {   // l'agenda (2.74) : un clic choisit, le glisser dépose
            if (auto *ag = qobject_cast<Agenda *>(tab->property("agenda").value<QObject *>())) {
                connect(ag, &Agenda::choisir, this, [this, k](int rang) { envoyer_evenement(EVENEMENT_CHOIX, k, rang); });
                connect(ag, &Agenda::deplacer, this, [this, k](int rang, const QString &arrivee) {
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_DEPLACEMENT, k, rang);
                });
                connect(ag, &Agenda::creneau, this, [this, k](const QString &arrivee) {   // 2.75
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_CRENEAU, k, -1);
                });
            }
        }
        if (auto *tab = v.tables[k]; tab && tab->property("ligne_de_temps").isValid()) {   // 3.69 (H6) : choisir, déplacer, retailler
            if (auto *lt = qobject_cast<LigneDeTemps *>(tab->property("ligne_de_temps").value<QObject *>())) {
                lt->donner_dossier(QFileInfo(travail.chemin_du_programme()).absolutePath());   // 3.136 : un chemin relatif part du programme
                // l'objet touché devient la ligne choisie de la table cachée : « le plan choisi de l'écran » (un bouton
                // « Couper » agit sur lui), comme un clic dans la liste
                const auto choisir_ligne = [tab](int rang) {
                    for (int r = 0; r < tab->rowCount(); r++)
                        if (const QTableWidgetItem *i = tab->item(r, 0); i && i->data(Qt::UserRole).toInt() == rang) { tab->setCurrentCell(r, 0); return; }
                };
                connect(lt, &LigneDeTemps::choisir, this, [this, k, choisir_ligne](int rang) {
                    choisir_ligne(rang);
                    envoyer_evenement(EVENEMENT_CHOIX, k, rang);
                });
                connect(lt, &LigneDeTemps::deplacer, this, [this, k, choisir_ligne](int rang, const QString &arrivee) {
                    choisir_ligne(rang);
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_DEPLACEMENT, k, rang);
                });
                // 3.106 : l'onglet de la tête, cliqué, fait le clic du bouton nommé par « , la coupe par « Couper » »
                if (const int rang_bouton = k < elements.size() ? elements[k].coupe - 1 : -1; rang_bouton >= 0) {
                    QPointer<QWidget> vue = v.vue;
                    connect(lt, &LigneDeTemps::coupe_voulue, this, [vue, rang_bouton] {
                        if (!vue) return;
                        for (QPushButton *b : vue->findChildren<QPushButton *>())
                            if (b->property("indice").isValid() && b->property("indice").toInt() == rang_bouton && b->isVisible() && b->isEnabled()) {
                                b->setFocus(Qt::ShortcutFocusReason);
                                b->click();
                                return;
                            }
                    });
                }
                connect(lt, &LigneDeTemps::retailler, this, [this, k, choisir_ligne](int rang, const QString &arrivee) {
                    choisir_ligne(rang);
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_RETAILLE, k, rang);
                });
                // 3.124 : une poignée de fondu lâchée, ou cliquée deux fois ; « entrée|sortie », et le programme décide
                connect(lt, &LigneDeTemps::fondre, this, [this, k, choisir_ligne](int rang, const QString &arrivee) {
                    choisir_ligne(rang);
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_FONDU, k, rang);
                });
                // 3.151 : une image clé lâchée ailleurs ; « départ|arrivée », et le programme décide
                connect(lt, &LigneDeTemps::deplacer_cle, this, [this, k, choisir_ligne](int rang, const QString &arrivee) {
                    choisir_ligne(rang);
                    texte_envoye = arrivee.toUtf8();
                    envoyer_evenement(EVENEMENT_CLE, k, rang);
                });
            }
        }
        if (auto *tab = v.tables[k]; tab && tab->property("apercu").isValid()) {   // 3.76 (H5) : la tête de lecture, dans les deux sens
            auto *ap = qobject_cast<Apercu *>(tab->property("apercu").value<QObject *>());
            const int t = k < elements.size() ? elements[k].tete : -1;
            auto *zone = t >= 0 && t < v.zones.size() ? qobject_cast<QLineEdit *>(v.zones[t]) : nullptr;
            if (ap && zone) {
                ap->setProperty("zone-tete", QVariant::fromValue<QObject *>(zone));
                ap->aller_a(zone->text().toLong());
                connect(zone, &QLineEdit::textChanged, ap, [ap](const QString &x) {
                    bool ok = false;
                    const long i = x.trimmed().remove(QChar('\'')).toLong(&ok);
                    if (ok && i != ap->position()) ap->aller_a(i);
                });
                connect(ap, &Apercu::tete_changee, zone, [zone](long i) { zone->setText(QString::number(i)); });
                // 3.115 : « , qui enregistre la voix dans la prise de voix ». Le micro de la barre de lecture lance la prise
                // et le film, en muet ; un second clic arrête les deux, ramène la tête au départ de la prise, puis la zone
                // (son) reçoit la voix : son changement se joue avec la tête là où la voix commence.
                const int vz = k < elements.size() ? elements[k].coupe - 1 : -1;
                auto *bz = vz >= 0 && vz < v.zones.size() ? qobject_cast<QPushButton *>(v.zones[vz]) : nullptr;
                if (bz && bz->property("son").toBool()) {   // son enregistreur naît plus bas, avec les zones : on le prend au clic
                    ap->permettre_voix();
                    connect(ap, &Apercu::voix_voulue, bz, [this, ap, bz, zone] {
                        auto *micro = qobject_cast<EnregistreurSon *>(bz->property("micro").value<QObject *>());
                        if (!micro) return;
                        if (!micro->enregistre_en_cours()) {
                            ap->setProperty("depart-voix", QVariant::fromValue<qlonglong>(ap->position()));
                            micro->basculer();
                            if (!micro->enregistre_en_cours()) {   // pas de micro, ou refusé : l'enregistreur a dit pourquoi
                                etat->setText(micro->message()->text());
                                return;
                            }
                            ap->muet(true);
                            ap->montrer_prise(true);
                            ap->lire();
                            return;
                        }
                        ap->arreter();
                        ap->muet(false);
                        ap->montrer_prise(false);
                        const long depart = (long)ap->property("depart-voix").toLongLong();
                        ap->aller_a(depart);
                        zone->setText(QString::number(depart));
                        micro->basculer();   // la fin de la prise : la zone change, son événement se joue
                    });
                }
                // atelier 1.40 : la ligne de temps du même écran dessine la tête, à la cadence de l'aperçu ; sa règle,
                // cliquée ou parcourue, mène la tête par la zone ; + et - la resserrent ou l'étirent
                LigneDeTemps *lt = nullptr;
                for (QTableWidget *t2 : v.tables)
                    if (t2)
                        if (auto *x = qobject_cast<LigneDeTemps *>(t2->property("ligne_de_temps").value<QObject *>())) lt = x;
                if (lt) {
                    const auto suivre = [lt, ap](long i) {
                        lt->donner_cadence(ap->cadence_num(), ap->cadence_den());
                        lt->placer_tete(i);
                    };
                    suivre(ap->position());
                    connect(ap, &Apercu::tete_montree, lt, suivre);
                    connect(lt, &LigneDeTemps::tete_voulue, zone, [zone](long i) {
                        zone->setText(QString::number(i));
                        zone->setModified(true);
                    });
                    connect(ap, &Apercu::zoom_voulu, lt, &LigneDeTemps::zoomer);
                    connect(ap, &Apercu::tout_voir_voulu, lt, &LigneDeTemps::tout_voir);   // atelier 1.115
                    ap->permettre_tout_voir();
                    // atelier 1.103 : la capture se signale comme un « Signaler » du programme ; un échec, comme un refus
                    connect(ap, &Apercu::capture_dite, this, [this](const QString &m, bool reussie) {
                        if (reussie) emit travail.ecran_signal(m);
                        else emit travail.ecran_erreur(m);
                    });
                }
            }
        }
        if (auto *tab = v.tables[k]) {
            tab->setToolTip("Double-clic ou Entrée : choisir ; clic sur un titre : trier");
            connect(tab, &QTableWidget::cellActivated, this, [this, k, tab](int ligne, int) {
                const QTableWidgetItem *i = tab->item(ligne, 0);
                if (i && i->data(ROLE_TOTAL).toBool()) return;   // la ligne de total ne mène nulle part (§ 22.3)
                envoyer_evenement(EVENEMENT_CHOIX, k, i ? i->data(Qt::UserRole).toInt() : ligne);
            });
        } else if (QWidget *z = v.zones[k]) {   // la validation d'une zone (Entrée, ou la quitter) est un événement
            if (z->property("multiple").toBool()) {   // des choix multiples : chaque case change la zone (§ 22.1)
                for (QCheckBox *c : z->findChildren<QCheckBox *>())
                    connect(c, &QCheckBox::toggled, this, [this, k, z] {
                        QStringList coches;
                        for (QCheckBox *x : z->findChildren<QCheckBox *>()) if (x->isChecked()) coches << x->property("cle").toString();
                        texte_envoye = coches.join(QChar(0x1e)).toUtf8();
                        envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                    });
            } else if (auto *bf = qobject_cast<QPushButton *>(z); bf && bf->property("fichier").toBool()) {
                // une zone de fichier ou d'image : choisir un fichier ; ses octets et son nom font le changement
                LecteurSon *lecteur = nullptr;
                if (bf->property("son").toBool()) {   // un son (§ 15.7) : l'écouter, ou l'enregistrer au micro
                    auto *ligne = qobject_cast<QHBoxLayout *>(bf->parentWidget() ? bf->parentWidget()->layout() : nullptr);
                    lecteur = new LecteurSon;
                    auto *micro = new EnregistreurSon;
                    if (ligne) {   // avant l'espace qui pousse à droite
                        ligne->insertWidget(1, lecteur);
                        ligne->insertWidget(2, micro);
                    }
                    lecteur->signaler = [this](const QString &m) { etat->setText(m); };
                    micro->setVisible(!bf->property("lecture-seule").toBool() && bf->isEnabled());
                    bf->setProperty("lecteur", QVariant::fromValue<QObject *>(lecteur));
                    bf->setProperty("micro", QVariant::fromValue<QObject *>(micro));
                    micro->enregistre = [this, k, lecteur, bf](const QByteArray &octets, const QString &nom) {
                        lecteur->donner(octets, nom);
                        bf->setProperty("son-envoye", true);
                        octets_envoyes = octets;
                        fichier_envoye = true;
                        texte_envoye = nom.toUtf8();
                        envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                    };
                }
                connect(bf, &QPushButton::clicked, this, [this, k, bf, lecteur] {
                    const QString f = QFileDialog::getOpenFileName(this, texte_chrome(CH_CHOISIR_FICHIER).remove(QChar(0x2026)), QString(),
                                                                   bf->property("image").toBool()
                                                                       ? "Images (*.png *.jpg *.jpeg *.gif *.webp)"
                                                                   : lecteur ? filtre_sons()
                                                                             : QString());
                    if (f.isEmpty()) return;
                    QByteArray octets;
                    QString nom, e;
                    if (lecteur) {   // une vidéo (3.71) : son son seul, en MP3 ; illisible, un message, et la zone ne change pas
                        if (!lire_son_choisi(f, &octets, &nom, &e)) { etat->setText(e); return; }
                    } else {
                        QFile fichier(f);
                        if (!fichier.open(QIODevice::ReadOnly)) { etat->setText("Le fichier ne s'ouvre pas : " + f); return; }
                        octets = fichier.readAll();
                        nom = QFileInfo(f).fileName();
                    }
                    octets_envoyes = octets;
                    fichier_envoye = true;
                    texte_envoye = nom.toUtf8();
                    if (lecteur) {
                        lecteur->donner(octets_envoyes, nom);
                        bf->setProperty("son-envoye", true);
                    }
                    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                });
            } else if (auto *c = qobject_cast<QCheckBox *>(z)) {
                connect(c, &QCheckBox::toggled, this, [this, k](bool x) {
                    texte_envoye = x ? "oui" : "non";
                    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                });
            } else if (auto *m = qobject_cast<QComboBox *>(z)) {
                connect(m, &QComboBox::activated, this, [this, k, m](int) {
                    texte_envoye = m->currentText().toUtf8();
                    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                });
                if (m->isEditable())   // une recherche (§ 22.6) : la saisie validée, ou une proposition choisie, change la zone
                    connect(m->lineEdit(), &QLineEdit::editingFinished, this, [this, k, m] {
                        if (m->currentText().toUtf8() == texte_envoye) return;
                        texte_envoye = m->currentText().toUtf8();
                        envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                    });
            } else if (z->property("radios").toBool()) {   // un bouton radio choisi : la zone change (§ 22.7)
                if (auto *g = z->findChild<QButtonGroup *>())
                    connect(g, &QButtonGroup::buttonClicked, this, [this, k](QAbstractButton *b) {
                        texte_envoye = b->property("valeur").toString().toUtf8();
                        envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                    });
            } else if (auto *p = qobject_cast<QPlainTextEdit *>(z)) {   // plusieurs lignes : l'événement à la sortie (§ 22.6)
                p->installEventFilter(new SortieDeZone(p, [this, k, p] {
                    if (!p->document()->isModified()) return;
                    p->document()->setModified(false);
                    texte_envoye = p->toPlainText().toUtf8();
                    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                }));
            } else if (auto *l = qobject_cast<QLineEdit *>(z)) {
                connect(l, &QLineEdit::editingFinished, this, [this, k, l] {
                    if (!l->isModified()) return;   // quittée sans changement : pas d'événement
                    l->setModified(false);
                    texte_envoye = l->text().toUtf8();
                    // quittée pour un bouton de l'écran (« Entrer ») : son clic suivra la valeur, sans second clic
                    int bouton = -1;
                    if (auto *fb = qobject_cast<QPushButton *>(QApplication::focusWidget()))
                        for (int q = 0; q < controles_ecran.size(); q++)
                            if (controles_ecran[q] == fb) bouton = q;
                    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
                    if (bouton >= 0) { clic_en_attente = bouton; ecran_du_clic = vue_ecran; }
                });
                connect(l, &QLineEdit::returnPressed, this, [this] {
                    // « Entrée » dans une zone : le bouton principal de l'écran, comme un clic (21 octobre 2026)
                    int principal = -1;
                    for (int q = 0; q < controles_ecran.size() && principal < 0; q++)
                        if (auto *b = qobject_cast<QPushButton *>(controles_ecran[q]))
                            if (b->property("role").toString() == "principal") principal = q;
                    if (principal < 0) return;
                    if (attente_ecran) cliquer(principal);
                    else { clic_en_attente = principal; ecran_du_clic = vue_ecran; }
                });
            }
        } else if (auto *b = qobject_cast<QPushButton *>(v.controles[k])) {
            const bool si_modifie = elements[k].confirmation_si_modifie;
            // la croix de la fenêtre retrouve la question du bouton « Fermer » par ces propriétés (31 octobre 2026)
            // 3.143 : la question et le mot se lisent au clic, dans la langue du moment (la bascule les change)
            b->setProperty("confirmation", elements[k].confirmation);
            b->setProperty("confirmation_mot", elements[k].confirmation_mot);
            b->setProperty("confirmation_si_modifie", si_modifie);
            b->setProperty("indice", k);
            if (const char r = elements[k].raccourci; r && !isalnum((unsigned char)r)) {
                // « , au clavier « Suppr » », « « , » », « « ; » », « « . » » (3.94) : la touche seule, sans Ctrl, comme dans
                // Le Clap, tant qu'on n'écrit pas dans une zone (le filtre vit avec le bouton)
                new ToucheSeule(r, b);
                b->setToolTip(r == '\x7f' ? QString("Suppr") : QString(QChar(r)));
            } else if (const char r = elements[k].raccourci) {
                // « , au clavier « N » » (2.68) : Cmd+N sous macOS (Qt::CTRL y est la touche Cmd), Ctrl+N ailleurs. Le
                // raccourci vit avec le bouton : masqué (écran recouvert, « visible si ») ou inactif, il ne part pas. Le
                // bouton prend le focus d'abord, comme sous la souris : la zone quittée envoie sa saisie avant le clic.
                const QKeySequence touches(QKeySequence(QString("Ctrl+") + QChar(r)));
                auto *raccourci = new QShortcut(touches, b);
                raccourci->setContext(Qt::WindowShortcut);
                connect(raccourci, &QShortcut::activated, b, [b] {
                    if (!b->isVisible() || !b->isEnabled()) return;
                    if (b->property("arranger").toBool()) return;   // atelier 1.115 : en mode « Arranger », le raccourci non plus
                    b->setFocus(Qt::ShortcutFocusReason);
                    b->click();
                });
                b->setToolTip(touches.toString(QKeySequence::NativeText));
            }
            if (const char t = elements[k].touche) {
                // « , à la touche « S » » (3.103) : la lettre seule, sans Ctrl ni Cmd, en minuscule comme en majuscule
                new ToucheSeule(t, b);
                b->setToolTip(b->toolTip().isEmpty() ? QString(QChar(t)) : b->toolTip() + ", " + QChar(t));
            }
            const int zone_des_fichiers = elements[k].coupe - 1;   // 3.112 : −1 pour un bouton ordinaire
            connect(b, &QPushButton::clicked, this, [this, k, b, si_modifie, zone_des_fichiers] {
                const QString question = b->property("confirmation").toString(), mot = b->property("confirmation_mot").toString();
                // « , qui choisit des fichiers pour le dépôt de fichiers » (3.112) : le sélecteur du système d'abord ; les
                // chemins choisis s'ajoutent à la zone, qui part, et le clic la suit (un seul geste). Rien de choisi : rien.
                if (const int z = zone_des_fichiers; z >= 0 && z < zones.size()) {
                    auto *p = qobject_cast<QPlainTextEdit *>(zones[z]);
                    if (!p || p->isReadOnly() || !p->isEnabled() || !attente_ecran) return;
                    QStringList fichiers;
                    if (qEnvironmentVariableIsSet("GRYM_FICHIERS_CHOISIS"))   // les essais : sans fenêtre du système
                        fichiers = qEnvironmentVariable("GRYM_FICHIERS_CHOISIS").split('\n', Qt::SkipEmptyParts);
                    else {
                        static QString dernier_dossier;
                        if (dernier_dossier.isEmpty() || !QDir(dernier_dossier).exists())
                            dernier_dossier = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
                        fichiers = QFileDialog::getOpenFileNames(this, texte_chrome(CH_CHOISIR_FICHIERS), dernier_dossier,
                            QString::fromUtf8("Vidéos, images et sons (*.mp4 *.mov *.mkv *.webm *.m4v *.avi *.mts *.mxf *.png *.jpg *.jpeg "
                                              "*.webp *.gif *.tif *.tiff *.wav *.mp3 *.m4a *.aac *.flac *.ogg);;Tous les fichiers (*)"));
                        if (!fichiers.isEmpty()) dernier_dossier = QFileInfo(fichiers.first()).absolutePath();
                    }
                    if (fichiers.isEmpty()) return;
                    for (QString &f : fichiers) f = QDir::toNativeSeparators(f);
                    QTextCursor c = p->textCursor();
                    c.movePosition(QTextCursor::End);
                    const QString deja = p->toPlainText();
                    c.insertText((deja.isEmpty() || deja.endsWith('\n') ? QString() : QString("\n")) + fichiers.join('\n') + '\n');
                    p->setTextCursor(c);
                    p->document()->setModified(false);   // elle part ici, pas en la quittant
                    texte_envoye = p->toPlainText().toUtf8();
                    clic_en_attente = k;
                    ecran_du_clic = vue_ecran;
                    envoyer_evenement(EVENEMENT_CHANGEMENT, z, 0);
                    return;
                }
                // « … si l'écran est modifié » (2.67) : sans saisie en attente d'être écrite, le clic part sans question
                const bool sans_question = question.isEmpty()
                    || (si_modifie && !(etats_recus.value(k) & ETAT_MODIFIE) && !saisie_en_suspens());
                if (sans_question) {
                    if (clic_en_attente == k) { clic_en_attente = -1; ecran_du_clic = nullptr; }   // déjà gardé : une fois
                    cliquer(k);
                    return;
                }
                confirmer(k, b, question, mot);
            });
        }
    }
    // L'écran garde une largeur de lecture (« largeur-contenu ») et se centre dans une fenêtre plus large, comme une page
    auto *cadre = new QWidget;
    auto *centre = new QHBoxLayout(cadre);
    // l'écran principal (celui qui n'en recouvre aucun : l'accueil) a 5 mm de marge de plus tout autour, pour qu'on le
    // reconnaisse ; les écrans ouverts par-dessus n'en ont pas (24 octobre 2026)
    {
        const QScreen *ecran_m = screen() ? screen() : QGuiApplication::primaryScreen();
        const int m = recouverts.isEmpty() ? qRound(5.0 / 25.4 * (ecran_m ? ecran_m->logicalDotsPerInch() : 96.0)) : 0;
        centre->setContentsMargins(m, m, m, m);
        cadre->setProperty("marge_principale", m);
    }
    // atelier 1.76 : un écran qui porte une ligne de temps est un banc de travail, pas une page ; il prend toute la
    // fenêtre, et la fenêtre tout l'écran disponible (4 décembre 2026 : « ce petit rectangle, c'est pas top »)
    const bool banc = vue_ecran->findChild<LigneDeTemps *>() != nullptr;
    if (!banc) vue_ecran->setMaximumWidth(Theme::courant().mesure("largeur-contenu"));
    else if (!isMaximized() && !isFullScreen()) setWindowState(windowState() | Qt::WindowMaximized);
    // rien qui ait besoin de hauteur (une liste, un graphique, un texte sur plusieurs lignes, des onglets) : l'écran
    // reste en haut, l'espace libre dessous, comme une page ; sinon Qt répartissait la hauteur entre les éléments et
    // l'écran flottait au milieu de la fenêtre. Les blocs « côte à côte » s'étirent toujours : on regarde leur contenu.
    const bool etire = [this] {   // une table en cartes (2.19) ne s'étire pas : elle est cachée, ses cartes ont leur hauteur
                           for (QTableWidget *t : vue_ecran->findChildren<QTableWidget *>()) if (!t->property("cartes").isValid()) return true;
                           return false;
                       }() || [this] {   // un texte sur plusieurs lignes posé au pixel (§ 22.9) a sa hauteur : il ne s'étire pas
                              for (QPlainTextEdit *t : vue_ecran->findChildren<QPlainTextEdit *>())
                              {
                                  bool place = false;   // la zone, ou le bloc qui la contient, est posée au pixel
                                  for (QWidget *w = t; w && w != vue_ecran && !place; w = w->parentWidget())
                                      place = w->property("place").toBool();
                                  if (!place) return true;
                              }
                              return false;
                          }()
                       || !vue_ecran->findChildren<QTabWidget *>().isEmpty()
                       || [this] {   // Graphique n'a pas de méta-objet à lui : findChildren les prendrait tous pour des graphiques
                              for (QWidget *w : vue_ecran->findChildren<QWidget *>()) if (dynamic_cast<Graphique *>(w)) return true;
                              return false;
                          }();
    if (auto *pile = qobject_cast<QBoxLayout *>(vue_ecran->layout()); pile && !etire) pile->addStretch(1);
    if (!signature.isNull())
        if (auto *pile = qobject_cast<QBoxLayout *>(vue_ecran->layout())) {   // le bandeau (2.16) : la signature, un filet dessous
            auto *bandeau = new QWidget;
            bandeau->setObjectName("bandeau");
            bandeau->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);   // l'espace libre ne va jamais au bandeau
            auto *b = new QVBoxLayout(bandeau);
            b->setContentsMargins(0, 0, 0, Theme::courant().mesure("espace-2"));
            b->setSpacing(Theme::courant().mesure("espace-4"));
            auto *image = new QLabel;
            const qreal densite = devicePixelRatioF();
            // 26 pixels de haut pour une signature en longueur (un nom écrit) ; une image plus carrée (un logo en lettrage) monte
            // jusqu'à 125, pour garder environ 208 pixels de large : un carré de 26 ne se lisait pas (2.52)
            const qreal rapport = signature.height() > 0 ? qreal(signature.width()) / signature.height() : 8;
            const int haut = qBound(26, qRound(208 / rapport), 125);   // 24 octobre : 30 % de plus, à la demande de Lorianne
            QPixmap p = signature.scaledToHeight(qRound(haut * densite), Qt::SmoothTransformation);
            p.setDevicePixelRatio(densite);
            image->setPixmap(p);
            image->setAccessibleName(QString::fromUtf8("Signature"));
            b->addWidget(image, 0, Qt::AlignLeft);
            auto *filet = new QFrame;
            filet->setFrameShape(QFrame::HLine);
            filet->setProperty("role", "filet");
            b->addWidget(filet);
            pile->insertWidget(0, bandeau);
        }
    centre->addWidget(vue_ecran, 1);
    // plus haut ou plus large que la fenêtre, l'écran défile (un ascenseur) ; sinon, rien ne change à ce qu'on voit
    auto *defile = new QScrollArea;
    defile->setObjectName("defilement-ecran");
    defile->setFrameShape(QFrame::NoFrame);
    defile->setWidgetResizable(true);
    defile->setWidget(cadre);
    defile->viewport()->setAutoFillBackground(false);
    cadre->setAutoFillBackground(false);
    if (ajuster_fenetre && recouverts.isEmpty()) {
        // un écran qui n'en recouvre aucun (la connexion, puis l'accueil) décide de la largeur de la fenêtre : la sienne,
        // plus les marges, jamais plus que l'écran disponible ; la hauteur, les trois quarts de cette largeur ; les écrans
        // qu'il ouvre gardent cette fenêtre, et défilent s'ils sont plus grands
        if (QScreen *ecran = screen() ? screen() : QGuiApplication::primaryScreen()) {
            const QRect dispo = ecran->availableGeometry();
            const QSize voulu = cadre->sizeHint() + QSize(2 * Theme::courant().mesure("espace-6") + 24, 2 * Theme::courant().mesure("espace-6") + 24);
            const int l = qMin(qMax(voulu.width(), Theme::courant().mesure("largeur-contenu") + 48), dispo.width());
            const int h = qMin(l * 3 / 4, dispo.height());   // 75 % de la largeur (21 octobre 2026), sans dépasser l'écran
            setWindowState(windowState() & ~(Qt::WindowMaximized | Qt::WindowFullScreen));
            setGeometry(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, QSize(l, h), dispo));
        }
    }
    vue_ecran = defile;
    ecran_vu = true;
    vue_ecran->setEnabled(false);   // actif seulement quand la machine attend un événement
    partage->insertWidget(0, vue_ecran);
    partage->setSizes({height() * 2 / 3, height() / 6, height() / 6});
    ranger();
}

void Execution::ranger() {
    const bool ecran = vue_ecran && !fini;
    // une application fabriquée, avant son premier écran (le mot de passe de la base, les migrations) : une fenêtre
    // vide plutôt que le fil et les boutons de l'atelier (10 novembre 2026) ; une ligne affichée, une question, la fin
    // ou Ctrl+J les montrent (un programme sans écran garde ainsi son fil dès sa première ligne)
    const bool avant_le_premier = ajuster_fenetre && !vue_ecran && !fini && !attente && fil->document()->isEmpty();
    fil->setVisible((!ecran && !avant_le_premier) || console);
    bas->setVisible((!ecran && !avant_le_premier) || console || attente);
}

void Execution::effacer_erreurs_zones() {
    for (QWidget *c : controles_ecran)
        if (c) for (QLabel *l : c->findChildren<QLabel *>("erreur-zone", Qt::FindDirectChildrenOnly)) l->deleteLater();
}

void Execution::confirmer(int k, QWidget *bouton, const QString &question, const QString &mot, bool par_la_croix) {
    auto *d = new QDialog(this);
    d->setObjectName("confirmation");
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowModality(Qt::WindowModal);   // sous macOS, une feuille qui descend de la fenêtre
    d->setWindowTitle(question);
    auto *pile = new QVBoxLayout(d);
    auto *q = new QLabel(question);
    q->setProperty("niveau", "titre-confirmation");
    q->setWordWrap(true);
    QFont f = q->font();
    f.setBold(true);
    q->setFont(f);
    pile->addWidget(q);
    QLineEdit *saisie = nullptr;
    if (!mot.isEmpty()) {
        auto *consigne = new QLabel(texte_chrome(CH_CONFIRMER_AVANT) + mot + texte_chrome(CH_CONFIRMER_APRES));
        consigne->setWordWrap(true);
        pile->addWidget(consigne);
        saisie = new QLineEdit;
        saisie->setObjectName("mot-confirmation");
        pile->addWidget(saisie);
    }
    auto *boutons = new QDialogButtonBox;
    QPushButton *annuler = boutons->addButton(texte_chrome(CH_ANNULER), QDialogButtonBox::RejectRole);
    const QString libelle = qobject_cast<QPushButton *>(bouton) ? qobject_cast<QPushButton *>(bouton)->text() : QString();
    QPushButton *oui = boutons->addButton(libelle.isEmpty() ? texte_chrome(CH_CONFIRMER) : libelle, QDialogButtonBox::AcceptRole);
    oui->setObjectName("confirmer");
    oui->setProperty("role", "danger");
    annuler->setDefault(true);   // Entrée annule : confirmer demande un geste voulu
    annuler->setAutoDefault(true);
    oui->setAutoDefault(false);
    pile->addWidget(boutons);
    if (saisie) {
        oui->setEnabled(false);
        connect(saisie, &QLineEdit::textChanged, oui, [oui, mot](const QString &t) {
            oui->setEnabled(t.trimmed().compare(mot, Qt::CaseInsensitive) == 0);
        });
        saisie->setFocus();
    } else
        annuler->setFocus();
    connect(boutons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    connect(boutons, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QPointer<QWidget> ecran = vue_ecran;
    connect(d, &QDialog::accepted, this, [this, k, ecran, par_la_croix] {
        if (!ecran || ecran != vue_ecran) return;   // l'écran a changé entre-temps : le clic ne vise plus rien
        if (clic_en_attente == k) { clic_en_attente = -1; ecran_du_clic = nullptr; }
        if (par_la_croix) {   // confirmée, la croix fait ce qu'elle aurait fait sans question : fermer l'écran, puis la fenêtre
            if (!attente_ecran) return;
            fermer_a_la_fin = true;
            envoyer_evenement(EVENEMENT_FERMETURE, 0, 0);
            return;
        }
        cliquer(k);
    });
    d->open();
}

// Une zone tapée que la machine n'a pas encore reçue (2.67) : elle partira avant le clic, et marquera l'écran.
bool Execution::saisie_en_suspens() const {
    for (QWidget *z : zones) {
        if (!z || !z->isEnabled()) continue;
        if (auto *l = qobject_cast<QLineEdit *>(z); l && l->isModified() && !l->isReadOnly()) return true;
        if (auto *p = qobject_cast<QPlainTextEdit *>(z); p && p->document()->isModified() && !p->isReadOnly()) return true;
    }
    return false;
}

// Échap (2.67) : le bouton « Fermer » visible et actif de l'écran, comme un clic, sa confirmation comprise ; un écran
// sans bouton « Fermer » (l'accueil et son « Fermer l'application ») n'en fait rien.
void Execution::fermer_par_echap() {
    // atelier 1.100 : l'aperçu en plein écran prend Échap pour lui ; l'écran ne se ferme pas avec
    for (Apercu *a : findChildren<Apercu *>())
        if (a->en_plein_ecran()) { a->plein_ecran(false); return; }
    if (Apercu::plein_ecran_quitte_a_l_instant()) return;   // le même appui, déjà servi par l'aperçu
    if (arrangement && arrangement->en_cours()) { arrangement->terminer(); return; }   // atelier 1.115 : Échap termine « Arranger »
    if (!vue_ecran || !attente_ecran) return;
    for (QWidget *w : controles_ecran)
        if (auto *b = qobject_cast<QPushButton *>(w); b && nom_du_bouton(b) == QString::fromUtf8("Fermer") && b->isVisible() && b->isEnabled()) {
            b->click();
            return;
        }
}

void Execution::cliquer(int k) {
    if (!attente_ecran) return;
    for (int q = 0; q < zones.size(); q++) {   // une zone tapée mais pas encore envoyée : elle d'abord
        auto *z = qobject_cast<QLineEdit *>(zones[q]);
        if (!z || !z->isModified() || !z->isEnabled() || z->isReadOnly()) continue;
        z->setModified(false);
        texte_envoye = z->text().toUtf8();
        clic_en_attente = k;
        ecran_du_clic = vue_ecran;
        envoyer_evenement(EVENEMENT_CHANGEMENT, q, 0);
        return;
    }
    envoyer_evenement(EVENEMENT_CLIC, k, 0);
}

// Le menu des langues montre la langue de la session (sa propriété `langue`), pas un choix jeté
void Execution::remettre_menu_langue(QWidget *menu) {
    auto *c = qobject_cast<QComboBox *>(menu);
    if (!c) return;
    const int i = c->findData(c->property("langue").toString());
    if (i < 0) return;
    const QSignalBlocker bloc(c);
    c->setCurrentIndex(i);
}

void Execution::changer_langue(int k, const QString &code) {
    auto *c = qobject_cast<QComboBox *>(controles_ecran.value(k));
    if (!c || c->property("langue").toString() == code) return;   // point 5 : la langue en cours, rien
    focus_a_rendre = QApplication::focusWidget();
    if (focus_a_rendre == c) focus_a_rendre = nullptr;   // le menu des langues lui-même garde le sien
    const QByteArray texte = code.toUtf8();
    auto garder = [&] {   // le choix part quand l'écran attend de nouveau, après la saisie
        for (int q = changements_en_attente.size() - 1; q >= 0; q--)
            if (changements_en_attente[q].element == k) changements_en_attente.remove(q);
        changements_en_attente.push_back({k, texte, vue_ecran, c});
    };
    if (!attente_ecran) { garder(); return; }
    // une zone tapée mais pas encore envoyée : elle d'abord, comme avant un clic ; la machine relit l'écran après le choix,
    // et une saisie qu'elle n'aurait pas reçue s'effacerait (point 1)
    for (int q = 0; q < zones.size(); q++) {
        QWidget *z = zones[q];
        if (!z || !z->isEnabled()) continue;
        if (auto *l = qobject_cast<QLineEdit *>(z); l && l->isModified() && !l->isReadOnly()) {
            l->setModified(false);
            texte_envoye = l->text().toUtf8();
        } else if (auto *p = qobject_cast<QPlainTextEdit *>(z); p && p->document()->isModified() && !p->isReadOnly()) {
            p->document()->setModified(false);
            texte_envoye = p->toPlainText().toUtf8();
        } else
            continue;
        envoyer_evenement(EVENEMENT_CHANGEMENT, q, 0);
        garder();
        return;
    }
    texte_envoye = texte;
    envoyer_evenement(EVENEMENT_CHANGEMENT, k, 0);
}

void Execution::annuler_geste() { if (attente_ecran) envoyer_evenement(EVENEMENT_ANNULER, 0, 0); }
void Execution::refaire_geste() { if (attente_ecran) envoyer_evenement(EVENEMENT_REFAIRE, 0, 0); }

void Execution::envoyer_evenement(SorteEvenement sorte, int element, int ligne) {
    effacer_erreurs_zones();   // les messages tiennent jusqu'au prochain geste (§ 22.6)
    if (!attente_ecran) {
        // un clic arrivé avant que la machine attende (l'écran vient de s'ouvrir, actif mais pas encore à l'écoute) : gardé,
        // il part dès qu'elle attend, comme celui qui suit une zone (0.94) ; il se perdait en silence (1er novembre 2026)
        if (sorte == EVENEMENT_CLIC && vue_ecran && clic_en_attente < 0) { clic_en_attente = element; ecran_du_clic = vue_ecran; }
        if (sorte == EVENEMENT_CHANGEMENT && vue_ecran && !fichier_envoye) {   // le dernier état d'une zone suffit
            for (int q = changements_en_attente.size() - 1; q >= 0; q--)
                if (changements_en_attente[q].element == element) changements_en_attente.remove(q);
            changements_en_attente.push_back({element, texte_envoye, vue_ecran, nullptr});
        }
        return;
    }
    if (sorte == EVENEMENT_CLIC && travail.transcriptions_en_cours > 0) {
        // un clic pendant une transcription : il attend le texte, pour qu'« Enregistrer » ne parte pas sans lui
        clic_apres_transcription = element;
        etat->setText(QString::fromUtf8("Transcription en cours : le clic suivra."));
        return;
    }
    attente_ecran = false;
    if (occupe_minuterie) occupe_minuterie->start(500);   // atelier 1.94 : s'il dure, il se verra
    if (vue_ecran) vue_ecran->setEnabled(false);
    if (erreur_ecran) erreur_ecran->hide();
    etat->setText(texte_chrome(CH_EN_COURS));
    // la ligne sélectionnée de chaque liste accompagne l'événement : « le compositeur choisi de l'écran »
    lignes_choisies = QVector<long>(tables.size(), -1);
    for (int k = 0; k < tables.size(); k++)
        if (tables[k] && tables[k]->currentRow() >= 0 && tables[k]->item(tables[k]->currentRow(), 0))
            lignes_choisies[k] = tables[k]->item(tables[k]->currentRow(), 0)->data(Qt::UserRole).toInt();
    if (sorte == EVENEMENT_CAPTURE && ligne_capture >= 0 && element < lignes_choisies.size())
        lignes_choisies[element] = ligne_capture;   // le poste qui a capté (2.70)
    const bool avec_fichier = (sorte == EVENEMENT_CHANGEMENT || sorte == EVENEMENT_CAPTURE) && fichier_envoye;
    travail.evenement = {sorte, (size_t)element, (size_t)ligne,
                         sorte == EVENEMENT_CHANGEMENT || sorte == EVENEMENT_CAPTURE || sorte == EVENEMENT_DEPLACEMENT
                                 || sorte == EVENEMENT_CRENEAU || sorte == EVENEMENT_RETAILLE || sorte == EVENEMENT_FONDU
                                 || sorte == EVENEMENT_CLE
                             ? texte_envoye.constData() : nullptr,
                         lignes_choisies.constData(), (size_t)lignes_choisies.size(),
                         avec_fichier ? reinterpret_cast<const unsigned char *>(octets_envoyes.constData()) : nullptr,
                         avec_fichier ? (size_t)octets_envoyes.size() : 0};
    fichier_envoye = false;   // les octets restent dans octets_envoyes jusqu'à l'événement suivant : la machine les lit
    travail.issue = 0;
    travail.reponse.release();
}

// Les bandeaux des écoutes d'une entité (2.70), d'après les clés de ses objets : ceux qui restent ne sont pas touchés (ils
// n'interrompent pas leur passage en cours), les nouveaux s'ajoutent, les disparus s'en vont ; l'ordre suit la liste. Les
// clés, gardées sur le cadre, donnent à chaque passage capté sa ligne au moment où il part.
void Execution::ecoutes_du_cadre(QWidget *cadre, int element, const QStringList &noms) {
    if (auto *apercu = cadre->findChild<QLabel *>("ecoute-apercu")) apercu->deleteLater();
    auto *pile = qobject_cast<QVBoxLayout *>(cadre->layout());
    if (!pile) return;
    QHash<QString, QWidget *> bords;   // chaque bandeau dans son cadre, comme « une écoute »
    // un poste renommé (1er novembre 2026) : un seul nom parti et un seul venu au même tour ; le branchement le suit
    const QStringList avant = cadre->property("noms").toStringList();
    QStringList partis, venus;
    for (const QString &n : avant) if (!noms.contains(n)) partis << n;
    for (const QString &n : noms) if (!avant.contains(n)) venus << n;
    if (partis.size() == 1 && venus.size() == 1) Ecoute::reporter_reglages(partis.first(), venus.first());
    for (QWidget *bord : cadre->findChildren<QWidget *>("ecoute-poste", Qt::FindDirectChildrenOnly)) {
        Ecoute *e = bord->findChild<Ecoute *>();
        if (e && noms.contains(e->nom_ecoute()) && !bords.contains(e->nom_ecoute())) bords.insert(e->nom_ecoute(), bord);
        else { pile->removeWidget(bord); bord->deleteLater(); }
    }
    for (const QString &n : noms) {
        if (bords.contains(n)) continue;
        auto *bord = new QFrame(cadre);
        bord->setObjectName("ecoute-poste");
        bord->setFrameShape(QFrame::StyledPanel);
        auto *dedans = new QVBoxLayout(bord);
        auto *e = new Ecoute(n, travail.silences.value(element), bord, qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS"), false);
        dedans->addWidget(e);
        e->capte = [this, e, element](const QByteArray &wav, const QString &nom) {
            captures.push_back({QPointer<QWidget>(e), element, wav, nom});
            envoyer_capture();
        };
        bords.insert(n, bord);
    }
    for (const QString &n : noms) {   // l'ordre de la liste
        pile->removeWidget(bords.value(n));
        pile->addWidget(bords.value(n));
    }
    cadre->setProperty("noms", noms);
}

// Le premier passage capté par l'écran qui attend (2.69) ; ceux d'un écran détruit sont oubliés, ceux d'un écran
// recouvert attendent son retour.
void Execution::envoyer_capture() {
    if (!attente_ecran || !vue_ecran) return;
    for (int i = 0; i < captures.size(); i++) {
        QWidget *src = captures[i].source;
        // l'écran montré est la zone de défilement qui enveloppe le dessin (1er novembre 2026 : comparer au dessin
        // lui-même jetait chaque passage)
        const bool ici = src && vue_ecran->isAncestorOf(src);
        bool vivant = ici;
        for (const EcranMontre &r : recouverts) vivant |= src && r.vue && r.vue->isAncestorOf(src);
        if (!vivant) { captures.removeAt(i--); continue; }
        if (!ici) continue;
        const Capture c = captures.takeAt(i);
        ligne_capture = -1;
        QWidget *cadre = c.source && c.source->parentWidget() ? c.source->parentWidget()->parentWidget() : nullptr;
        if (auto *e = qobject_cast<Ecoute *>(c.source.data()); e && cadre && cadre->objectName() == "ecoutes") {
            // une écoute d'entité (2.70) : sa ligne dans la liste, telle qu'elle est maintenant ; disparue, le passage aussi
            ligne_capture = cadre->property("noms").toStringList().indexOf(e->nom_ecoute());
            if (ligne_capture < 0) { i--; continue; }
        }
        octets_envoyes = c.wav;
        texte_envoye = c.nom.toUtf8();
        fichier_envoye = true;
        envoyer_evenement(EVENEMENT_CAPTURE, c.element, 0);
        return;
    }
}

void Execution::terminer(bool ok, const QString &erreur, const QString &annulation) {
    fini = true;
    attente = false;
    ranger();
    travail.saisies.clear();
    delete zone->layout();
    qDeleteAll(zone->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    bouton_envoyer->setEnabled(false);
    bouton_annuler->setEnabled(false);
    bouton_arreter->setEnabled(false);
    vue_ecran = nullptr;   // ses widgets viennent d'être détruits avec la zone
    if (!ok) {
        ecrire("\n" + erreur + "\n", true);
        if (!annulation.isEmpty()) ecrire(annulation + "\n", true);
    }
    etat->setText(ok ? "Terminé." : "Terminé sur une erreur.");
    setWindowTitle(windowTitle().replace("exécution", ok ? "terminé" : "erreur"));
    // un programme à écrans qui finit bien (« Fermer l'application », le dernier écran fermé) : la fenêtre se ferme aussi,
    // au lieu de rester sur une page vide (24 octobre 2026) ; sur une erreur, elle reste, pour la montrer
    if (ok && ecran_vu && qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS")) fermer_a_la_fin = true;
    if (fermer_a_la_fin) close();
}

void Execution::placer_signal() {   // 2.71 : centré, en bas, sans dépasser la fenêtre
    if (!signal_ecran || signal_ecran->isHidden()) return;
    const int marge = 16;
    const int largeur = qMin(560, width() - 2 * marge);
    signal_ecran->setFixedWidth(largeur);
    signal_ecran->adjustSize();
    signal_ecran->move((width() - largeur) / 2, height() - signal_ecran->height() - marge);
}

void Execution::placer_occupe() {   // atelier 1.94 : centré, au pied de la fenêtre, au-dessus d'un signalement
    if (!occupe || occupe->isHidden()) return;
    const int marge = 16;
    const int largeur = qMin(420, width() - 2 * marge);
    occupe->setFixedWidth(largeur);
    occupe->adjustSize();
    const int dessous = signal_ecran && !signal_ecran->isHidden() ? signal_ecran->height() + 8 : 0;
    occupe->move((width() - largeur) / 2, height() - occupe->height() - marge - dessous);
}

void Execution::resizeEvent(QResizeEvent *e) {
    QMainWindow::resizeEvent(e);
    placer_occupe();
    placer_signal();
}

void Execution::closeEvent(QCloseEvent *e) {
    if (fini) {
        travail.wait();
        e->accept();
        return;
    }
    if (attente_ecran) {
        // la croix (ou Cmd+Q) sur un écran dont le bouton « Fermer » poserait sa question la pose aussi (31 octobre 2026) :
        // sinon une saisie pas encore enregistrée partait sans un mot ; « Annuler » laisse tout ouvert, comme avant le geste
        for (QDialog *d : findChildren<QDialog *>("confirmation"))
            if (d->isVisible()) { e->ignore(); return; }   // une question déjà posée : on y répond d'abord
        for (QWidget *w : controles_ecran) {
            auto *b = qobject_cast<QPushButton *>(w);
            if (!b || nom_du_bouton(b) != QString::fromUtf8("Fermer") || !b->isVisible() || !b->isEnabled()) continue;
            const QString question = b->property("confirmation").toString();
            if (question.isEmpty()) break;
            const int k = b->property("indice").toInt();
            const bool si_modifie = b->property("confirmation_si_modifie").toBool();
            if (si_modifie && !(etats_recus.value(k) & ETAT_MODIFIE) && !saisie_en_suspens()) break;
            e->ignore();
            confirmer(k, b, question, b->property("confirmation_mot").toString(), true);
            return;
        }
        fermer_a_la_fin = true;   // la croix d'un écran le ferme ; le programme continue, puis la fenêtre se ferme (§ 22.2)
        envoyer_evenement(EVENEMENT_FERMETURE, 0, 0);
        e->ignore();
        return;
    }
    fermer_a_la_fin = true;
    arreter();   // ailleurs, fermer pendant l'exécution l'arrête d'abord, proprement
    e->ignore();
}

// --- Les sons du fil (§ 15.7) ---

int Execution::lien_son(const QString &nom, const QByteArray &octets) {
    sons_du_fil.append({nom, octets});
    return sons_du_fil.size() - 1;
}

void Execution::jouer_son_du_fil(int k) {
    if (k < 0 || k >= sons_du_fil.size()) return;
    if (k != son_joue) {   // un autre son : il remplace le précédent
        lecteur_fil->donner(sons_du_fil[k].second, sons_du_fil[k].first);
        son_joue = k;
    }
    lecteur_fil->basculer();   // le même : arrêter, ou reprendre au début
}

// La transcription en arrière-plan (24 octobre 2026) : la zone cible dit qu'elle attend, Whisper travaille dans un fil à part,
// la page reste libre ; le texte revient dans la zone, puis part à la machine comme une saisie.
void Execution::transcrire_dans(int cible, const QByteArray &octets) {
    QWidget *c = controles_ecran.value(cible);
    // un pointeur d'un écran déjà refait ne vaut plus rien : seule une zone de l'écran montré compte
    if (c && !findChildren<QWidget *>().contains(c)) c = nullptr;
    QPointer<QPlainTextEdit> zone_t = c ? (qobject_cast<QPlainTextEdit *>(c) ? qobject_cast<QPlainTextEdit *>(c)
                                                                               : c->findChild<QPlainTextEdit *>()) : nullptr;
    if (zone_t) {
        zone_t->setPlainText(QString::fromUtf8("⏳ Transcription en cours…"));
        zone_t->setReadOnly(true);
    }
    if (fini || !c) { travail.transcriptions_en_cours--; return; }
    QPointer<Execution> moi(this);
    QPointer<QWidget> ecran(c);   // la zone même : si l'écran change, elle disparaît, et le texte ne part pas
    std::thread([moi, cible, octets, zone_t, ecran] {
        QString probleme;
        QString texte = transcrire_son(octets, modele_de_transcription(), &probleme);
        if (!probleme.isEmpty()) texte = QString::fromUtf8("⚠ Transcription impossible : %1").arg(probleme);
        else if (texte.trimmed().isEmpty()) texte = QString::fromUtf8("⚠ Rien n'a été reconnu dans cet enregistrement.");
        if (!moi) return;
        QMetaObject::invokeMethod(moi.data(), [moi, cible, texte, zone_t, ecran] {
            if (!moi) return;
            moi->travail.transcriptions_en_cours--;
            if (zone_t) { zone_t->setReadOnly(false); zone_t->setPlainText(texte); zone_t->document()->setModified(false); }
            if (!ecran || moi->fini) {   // l'écran a changé entre-temps : le texte ne part pas, le clic retenu non plus
                if (moi->travail.transcriptions_en_cours == 0) moi->clic_apres_transcription = -1;
                return;
            }
            if (moi->attente_ecran) {
                moi->texte_envoye = texte.toUtf8();
                moi->envoyer_evenement(EVENEMENT_CHANGEMENT, cible, 0);
            } else {
                moi->transcrits_a_envoyer.insert(cible, texte);
            }
        }, Qt::QueuedConnection);
    }).detach();
}
