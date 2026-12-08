#pragma once
// Le mode « Arranger » (grammaire 3.118, atelier 1.112 ; décision du 5 décembre 2026). Un programme qui dit « Les boutons
// se déplacent. » laisse la personne ranger ses boutons : changer leur ordre, les passer d'un groupe à l'autre. Un clic
// droit sur un bouton ouvre le mode ; on tire alors un bouton sur un autre, il se place avant lui (après, si on le lâche
// sur sa moitié droite), ou dans un groupe, au bout. « Version d'origine » remet tout comme le programme l'a écrit.
// Le rangement est gardé par écran, dans les réglages de l'application, et repris à chaque dessin de l'écran. Les clics
// des boutons ne changent pas : un bouton déplacé fait ce qu'il faisait.
// Atelier 1.115 : le mode s'annonce. Un écran qui a des boutons mobiles porte un bouton « Arranger » sur la ligne de son
// titre, à droite ; tant que le mode est ouvert, ni la touche ni le raccourci d'un bouton ne le jouent (la fenêtre
// d'exécution lit la propriété « arranger » du bouton), et Échap termine le mode au lieu de fermer l'écran.
#include <QLabel>
#include <QObject>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QVector>

// Le nom d'un bouton tel que le programme l'écrit (grammaire 3.133) : son texte français, gardé dans la propriété « source »
// quand l'écran en montre la traduction ; sinon son texte. Les gestes et le rangement le visent, quelle que soit la langue.
inline QString nom_du_bouton(const QPushButton *b) {
    const QVariant s = b->property("source");
    return s.isValid() && !s.toString().isEmpty() ? s.toString() : b->text();
}

class QFrame;
class QLayout;
class QPushButton;
class QWidget;

class Arrangement : public QObject {
    Q_OBJECT
public:
    explicit Arrangement(QWidget *fenetre);
    // À chaque dessin de l'écran : sa clé (son titre) et ses boutons mobiles, dans l'ordre du programme. Le rangement
    // gardé pour cette clé est repris ; le mode, s'il était ouvert, le reste.
    // Le titre de l'écran, s'il est donné, reçoit à sa droite le bouton « Arranger » qui ouvre le mode.
    void donner(const QString &cle, const QVector<QPushButton *> &mobiles, QWidget *titre = nullptr);
    bool en_cours() const { return en_cours_; }
    void commencer();
    void terminer();
    void retraduire();   // le chrome (bouton, bandeau) dans la langue de session
    void origine();   // la version du programme, et l'oubli du rangement gardé
    // Le bouton b se place avant la cible, ou après ; rend faux si rien ne change
    bool deplacer(QPushButton *b, QPushButton *cible, bool apres);
    // Pour les essais et le rangement gardé : « 0␟Couper », « 0␟Enlever », « 1␟Titre »… le groupe, puis le libellé
    QStringList rangement() const;
    QFrame *bandeau() const { return bandeau_; }
    QPushButton *entree() const { return entree_; }   // le bouton « Arranger » de l'écran courant, ou rien

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void appliquer(const QStringList &rangement);
    void garder();
    void habiller();
    void placer_bandeau();
    QPushButton *mobile_sous(const QPoint &global) const;
    QLayout *conteneur_sous(const QPoint &global) const;
    QWidget *fenetre_;
    QFrame *bandeau_ = nullptr;
    QPointer<QLabel> mot_;
    QPointer<QPushButton> bouton_origine_, bouton_terminer_;
    QString cle_;
    QVector<QPointer<QPushButton>> mobiles_;
    QVector<QPointer<QLayout>> conteneurs_;   // les rangées qui portent des boutons mobiles, dans l'ordre de l'écran
    QStringList origine_;
    QPointer<QPushButton> tire_, cible_, entree_;
    bool en_cours_ = false;
};
