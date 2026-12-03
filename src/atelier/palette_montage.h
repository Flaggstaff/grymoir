// GrymoiR : les couleurs du banc de montage (la ligne de temps, l'aperçu, la fenêtre du rendu). Ce sont celles du thème
// sombre de Le Clap 1.0 (ses variables CSS, relevées le 3 décembre 2026) : un monteur travaille sur fond sombre, pour
// que l'écran ne fausse pas l'œil sur l'image. Ces éléments restent sombres quel que soit le thème de l'application.
#ifndef GRYMOIR_PALETTE_MONTAGE_H
#define GRYMOIR_PALETTE_MONTAGE_H

#include <QColor>
#include <QString>

namespace Banc {
inline QColor fond() { return QColor("#17131F"); }
inline QColor barre() { return QColor("#211B2E"); }
inline QColor bord() { return QColor("#4A4160"); }
inline QColor encre() { return QColor("#EEE9F7"); }
inline QColor pale() { return QColor("#A69DBF"); }
inline QColor blanc() { return QColor("#1D1828"); }
inline QColor piste() { return QColor("#0F0C16"); }
inline QColor entete() { return QColor("#221C30"); }
inline QColor accent() { return QColor("#E5B12E"); }
inline QColor tete() { return QColor("#FF6F98"); }
inline QColor ecran() { return QColor("#0E0B18"); }
// La couleur d'un plan selon sa piste, dans l'ordre où Le Clap range les siennes : les titres, les images posées
// dessus, la piste principale, la musique, la voix ; une sixième pour les pistes suivantes, puis on recommence.
inline QColor plan(int piste) {
    static const char *const C[] = { "#E29B34", "#9E70DC", "#6E7DF0", "#3BA56B", "#D9678D", "#3AB3A2" };
    return QColor(C[((piste > 0 ? piste : 1) - 1) % 6]);
}
// La couleur d'un plan selon une valeur colorée (grammaire 3.97, § 16.15) : la lettre de l'étiquette, aux teintes des
// plans de Le Clap en thème sombre (bleu : une vidéo ; turquoise : une image ; violet : un carton ; orange : un titre ;
// vert : la musique ; rouge : la voix). Une lettre inconnue, ou aucune : une couleur invalide, et le plan garde celle de sa
// piste.
inline QColor plan_selon(QChar lettre) {
    switch (lettre.unicode()) {
    case 'b': return QColor("#6E7DF0");
    case 't': return QColor("#3AB3A2");
    case 'p': return QColor("#9E70DC");
    case 'o': return QColor("#E29B34");
    case 'v': return QColor("#3BA56B");
    case 'r': return QColor("#D9678D");
    case 'g': return QColor("#8A8399");
    default: return QColor();
    }
}
// Le temps comme Le Clap l'écrit (tc()) : minutes, secondes, images, « 1:07.12 ».
inline QString temps(long image, int num, int den) {
    if (image < 0) image = 0;
    if (num <= 0 || den <= 0) return QString::number(image);
    const long par_seconde = (num + den / 2) / den > 0 ? (num + den / 2) / den : 1;   // 30000/1001 compte 30 images
    const long s = image / par_seconde, i = image % par_seconde;
    return QString("%1:%2.%3").arg(s / 60).arg(s % 60, 2, 10, QChar('0')).arg(i, 2, 10, QChar('0'));
}
}   // namespace Banc

#endif
