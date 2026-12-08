// GrymoiR : l'atelier, le volet « Traduire… » (conception 7, § 9.4 ; atelier 1.128). Le clic droit sur un élément de
// l'aperçu de l'onglet Écrans, ou sur son titre, l'ouvre : le texte français tel qu'il s'affiche, en lecture seule, et une
// ligne par langue déclarée (« L'application parle … »), le français exclu, pré-remplie depuis le catalogue.
// « Enregistrer » écrit le tableau des traductions (traductions.csv, ou celui que le programme nomme déjà) : UTF-8 sans
// marque d'ordre, « ; », fins de ligne « \n », toutes les lignes et colonnes gardées, colonnes inconnues comprises. S'il
// n'est pas encore lu par le programme, la phrase « Les traductions se lisent dans « traductions.csv ». » s'écrit sur la
// ligne qui suit « L'application parle … ». Que du texte brut : une traduction « <b>x</b> » se montre telle quelle.
#ifndef GRYM_ATELIER_TRADUCTION_H
#define GRYM_ATELIER_TRADUCTION_H

#include "reecriture.h"

#include <functional>

#include <QDialog>
#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

extern "C" {
#include "langues.h"
}

class QLabel;
class QLineEdit;
class QPushButton;

// Ce que le programme principal dit de ses traductions, lu de son arbre.
struct ProgrammeTraduit {
    QString chemin;                 // absolu
    bool lu = false;                // le fichier s'analyse
    QVector<int> langues;           // les langues déclarées, le français exclu, dans l'ordre écrit (textes_langues)
    QHash<QString, QString> ou;     // les textes que la machine traduit (textes_extraire), clé en NFC → « fichier.grym:ligne »
    QString catalogue;              // « Les traductions se lisent dans « … ». » : le nom tel qu'écrit ; vide sans la phrase
    QHash<QString, int> phrases;    // « En allemand, « … » se dit « … ». » : « langue␟clé » → la ligne de la phrase
    QHash<QString, QString> dites;  // la même clé → la traduction écrite dans le programme
    QHash<QString, QString> libelles;   // atelier 1.133 : un nom demandé (« numéro RCC ») → son libellé déduit (« Numéro RCC »)
};
// `noms` (atelier 1.133) : des noms de champs ou de zones dont on veut le libellé déduit, calculé avec les sigles du
// programme, comme la machine l'affiche (libelle_capitale), dans `libelles`.
ProgrammeTraduit lire_programme_traduit(const QString &programme, const QStringList &noms = QStringList());

// Vide si le programme s'analyse et se compile (catalogue des traductions compris), sinon le refus : « a.grym, ligne 2 : … ».
QString refus_de_compilation(const QString &programme);

// L'infobulle de « Traduire… » grisé, sans « L'application parle … » (point 5 de la relecture).
QString infobulle_sans_langues();

class VoletTraduction : public QDialog {
    Q_OBJECT
public:
    // `francais` : le texte tel qu'écrit entre les guillemets ; `programme` : le chemin du programme principal ; `langues` :
    // les langues déclarées, le français exclu.
    VoletTraduction(const QString &francais, const QString &programme, const QVector<int> &langues, QWidget *parent = nullptr);

    QLineEdit *francais_vu() const { return vu; }
    QLineEdit *saisie(int langue) const { return saisies.value(langue); }
    int nb_saisies() const { return saisies.size(); }
    QString titre_de(int langue) const;          // « Allemand »
    QPushButton *bouton_enregistrer() const { return enregistrer_b; }
    QString erreur() const;                      // le refus montré dans le volet, vide sinon

    // Le geste d'« Enregistrer » : refusé ici (montré dans le volet, qui reste ouvert), ou proposé par `geste`, puis fermé.
    void enregistrer();

signals:
    void geste(const std::function<QString(Geste *)> &faire);   // comme OngletEcrans::geste : la fenêtre l'applique

private:
    QString cle, programme, chemin_csv;
    bool declarer = false;           // la phrase « Les traductions se lisent dans … » est à écrire
    QVector<int> langues;
    ProgrammeTraduit lu;
    QLineEdit *vu = nullptr;
    QMap<int, QLineEdit *> saisies;
    QPushButton *enregistrer_b = nullptr;
    QLabel *refus = nullptr;
};

#endif
