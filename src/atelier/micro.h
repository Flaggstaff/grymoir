// L'accord du micro (24 octobre 2026). Sous macOS, AVFoundation directement (micro.mm) : la couche de permissions de Qt
// répondait « refusé » sans jamais poser la question, et l'application n'apparaissait pas dans Réglages Système, Micro.
// Ailleurs (micro.cpp) : la permission de Qt quand elle existe, sinon l'accord.
#pragma once
#include <QObject>
#include <functional>
#include <QString>
#include <QUrl>

enum class EtatMicro { Indecis, Accorde, Refuse };

EtatMicro etat_micro();
// pose la question une fois ; la réponse arrive dans le fil principal, si le contexte vit encore
void demander_micro(QObject *contexte, std::function<void(EtatMicro)> fin);

// Où rendre le micro, et où choisir l'entrée du son, selon le système (atelier 1.36) : les messages ne parlaient que des
// Réglages Système du Mac, aussi sous Windows et Linux. Les chemins de Windows 11 sont écrits de mémoire : pas vérifiés
// sur un Windows en français.
inline QString ou_autoriser_micro() {
#if defined(Q_OS_MACOS)
    return QString::fromUtf8("Réglages Système, Confidentialité et sécurité, Microphone");
#elif defined(Q_OS_WIN)
    return QString::fromUtf8("Paramètres, Confidentialité et sécurité, Microphone (l'accès des applications de bureau)");
#else
    return QString::fromUtf8("les réglages du son et de la confidentialité du système");
#endif
}
inline QString ou_choisir_entree() {
#if defined(Q_OS_MACOS)
    return QString::fromUtf8("Réglages Système, Son, Entrée");
#elif defined(Q_OS_WIN)
    return QString::fromUtf8("Paramètres, Système, Son, Entrée");
#else
    return QString::fromUtf8("les réglages du son du système, Entrée");
#endif
}
// la page des réglages du micro, ou une adresse vide s'il n'y en a pas (Linux)
inline QUrl page_reglages_micro() {
#if defined(Q_OS_MACOS)
    return QUrl("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone");
#elif defined(Q_OS_WIN)
    return QUrl("ms-settings:privacy-microphone");
#else
    return QUrl();
#endif
}
