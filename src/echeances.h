/* GrymoiR : le calendrier des échéances (3.51, grammaire § 23)
 *
 * Du calcul pur : pour une échéance (sa sorte et ses paramètres, tels que l'analyseur les range dans P_ECHEANCE) et un
 * instant, la DERNIÈRE occurrence due (au plus tard à cet instant) et la PROCHAINE (strictement après). Ni base, ni
 * machine : rien ne se joue ici.
 *
 * Deux étages, nettement séparés :
 * - l'heure murale (echeance_derniere_murale, echeance_prochaine_murale) : le jour et la minute tels qu'une horloge
 *   murale les montre, sans fuseau ni changement d'heure ; du calcul sur des entiers, le même partout ;
 * - l'horloge du système (echeance_derniere, echeance_prochaine) : un instant time_t, converti en heure locale par
 *   localtime() seulement (ni mktime, ni localtime_r, absent sous Windows), selon la variable TZ ou le réglage du système.
 *   Une heure locale qui n'existe pas (2:30 le jour du passage à l'heure d'été) se joue à la première minute qui existe
 *   ensuite ; une heure qui existe deux fois (2:30 le jour du retour à l'heure d'hiver) se joue une fois, au premier
 *   passage (conception du chantier, § 3.2).
 *
 * localtime() n'est pas sûre entre fils d'exécution : ce module s'appelle depuis un seul fil.
 */
#ifndef GRYM_ECHEANCES_H
#define GRYM_ECHEANCES_H

#include <time.h>

/* Les sortes : les formes de P_ECHEANCE (src/arbre.h). */
enum {
    ECHEANCE_JOUR = 1,        /* « Chaque jour à 7:00 » : minute */
    ECHEANCE_OUVRABLE = 2,    /* « Chaque jour ouvrable à 7:00 » : minute ; du lundi au vendredi, fériés non retirés */
    ECHEANCE_SEMAINE = 3,     /* « Chaque lundi à 8:00 » : minute, valeur 1 lundi … 7 dimanche */
    ECHEANCE_HEURE = 4,       /* « Chaque heure » */
    ECHEANCE_MINUTES = 5,     /* « Toutes les 15 minutes » : valeur, qui divise 60 */
    ECHEANCE_HEURES = 6,      /* « Toutes les 2 heures » : valeur, qui divise 24 */
    ECHEANCE_MOIS = 7,        /* « Le 31 de chaque mois à 6:00 » : minute, valeur 1 à 31 */
    ECHEANCE_ARRIVEE = 8,     /* « Quand un fichier arrive dans « à traiter » » (3.54) : pas de calendrier ; le dossier est
                                 dans la clé (echeance_dossier_de_cle) */
    ECHEANCE_COURRIEL = 9     /* « Quand un courriel arrive dans la messagerie du cabinet conservé » (3.65) : pas de
                                 calendrier ; la messagerie, telle qu'écrite, est dans la clé (echeance_messagerie_de_cle) */
};

typedef struct {
    int sorte;     /* ECHEANCE_… */
    int minute;    /* la minute du jour (0 à 1439) ; −1 pour les sortes sans heure (4, 5, 6) : temps[0] de P_ECHEANCE */
    int valeur;    /* le jour de la semaine, l'intervalle ou le jour du mois ; 0 sinon : temps[1] de P_ECHEANCE */
} Echeance;

/* Un moment en heure murale : le jour (jours depuis le 1er janvier 1970, comme src/date.h) et la minute du jour. */
typedef struct {
    long jour;
    int minute;
} Moment;

/* 1 si les paramètres disent une échéance que l'analyseur accepte. */
int echeance_valide(const Echeance *e);

/* La clé (« chaque jour à 07:00 », celle que le compilateur met après « \x01échéance ») : 1 et *e ; 0 si ce n'est pas une
 * clé d'échéance. La clé relue redonne exactement le même texte. Une clé de dossier surveillé (« quand un fichier arrive
 * dans « à traiter » ») donne la sorte ECHEANCE_ARRIVEE, sans minute ni valeur : le calendrier n'en a aucune occurrence
 * (echeance_valide la refuse, et les fonctions du calendrier rendent 0). */
int echeance_lire_cle(const char *cle, Echeance *e);

/* -1, 0, 1 selon que a est avant, égal ou après b. */
int moment_comparer(Moment a, Moment b);

/* En heure murale : la dernière occurrence au plus tard à t, la prochaine strictement après t. 1 et *r ; 0 si l'échéance
 * n'est pas valide ou si le résultat sort du calendrier (années 1 à 9999). */
int echeance_derniere_murale(const Echeance *e, Moment t, Moment *r);
int echeance_prochaine_murale(const Echeance *e, Moment t, Moment *r);

/* L'heure locale d'un instant (à la minute, les secondes tombent) : 1 et *m ; 0 si le système ne sait pas le dire. */
int moment_local(time_t t, Moment *m);

/* L'instant où se joue un moment local : le premier passage si l'heure existe deux fois ; la première minute qui existe
 * ensuite si elle n'existe pas. 1 et *t ; 0 hors de ce que le système sait convertir. */
int moment_instant(Moment m, time_t *t);

/* Selon l'horloge du système : l'occurrence (en heure murale, celle que « la date prévue » et « l'heure prévue » diront)
 * dont l'instant joué est au plus tard à t, ou le premier strictement après t ; *joue (si non NULL) : cet instant. Des
 * occurrences qui tombent dans la même heure absente se jouent ensemble : la prochaine est la dernière d'entre elles. */
int echeance_derniere(const Echeance *e, time_t t, Moment *occurrence, time_t *joue);
int echeance_prochaine(const Echeance *e, time_t t, Moment *occurrence, time_t *joue);

/* « 2027-03-15T06:59 » : un moment local ; 1 et *m, 0 si le texte n'a pas cette forme ou si la date n'existe pas. */
int moment_lire(const char *texte, Moment *m);

/* « Maintenant » pour les échéances : l'horloge du système ; ou, si la variable GRYM_HORLOGE est posée (pour les
 * essais : « 2027-03-15T06:59 », heure locale), ce moment au premier appel, qui avance ensuite avec l'horloge. 1 et *t ;
 * 0 et *erreur (à libérer) si GRYM_HORLOGE est mal écrite. */
int echeances_maintenant(time_t *t, char **erreur);

/* « 2027-03-15T07:00 » : le texte d'un moment, tel que la base range une occurrence (grym_echeance, grym_echec). Les
 * textes se comparent comme les moments (années 1000 à 9999). */
void moment_iso(Moment m, char texte[17]);

/* Le rattrapage (3.52, § 23.6) : à l'instant `maintenant`, sachant la dernière occurrence faite (`faite`, NULL si la base
 * ne connaît pas encore l'échéance), ce qu'il y a à faire, et *occurrence :
 * - ECHEANCE_A_JOUER : la dernière occurrence due, plus récente que `faite` ; une seule, même si dix ont sauté ;
 * - ECHEANCE_NAISSANCE : l'échéance est neuve ; sa dernière occurrence passée se note faite, sans être jouée ;
 * - ECHEANCE_FAUSSEE : `faite` est plus d'un jour dans l'avenir (une horloge réglée trop loin, puis corrigée) ; on
 *   repart de la dernière occurrence passée, notée faite sans être jouée ;
 * - ECHEANCE_RIEN : rien de dû (ou le calendrier ne sait pas dire). */
enum { ECHEANCE_RIEN = 0, ECHEANCE_A_JOUER = 1, ECHEANCE_NAISSANCE = 2, ECHEANCE_FAUSSEE = 3 };
int echeance_a_jouer(const Echeance *e, time_t maintenant, const Moment *faite, Moment *occurrence);

/* Le texte d'un échec, tel que la console le montre et qu'un scénario le dit : « L'échéance « chaque jour à 7:00 » du
 * 15.03.2027 à 7:00 a échoué : Division par zéro (actions.grym, ligne 4). Rien n'a été écrit. » cle : la clé de
 * l'échéance ; prevue : l'occurrence (« 2027-03-15T07:00 ») ; fichier NULL pour le programme principal ; ligne 0 si elle
 * n'est pas connue. À libérer. */
char *echeance_texte_echec(const char *cle, const char *prevue, const char *motif, const char *fichier, long ligne);

/* La phrase d'une clé, telle qu'un message la cite : « chaque jour à 7:00 » pour « chaque jour à 07:00 » ; la clé
 * elle-même si elle ne se lit pas. À libérer. */
char *echeance_phrase_de_cle(const char *cle);

/* « 15.03.2027 à 7:00 » : un moment, tel qu'un message le dit. À libérer. */
char *moment_en_clair(Moment m);

/* ---- Le dossier surveillé (3.54, grammaire § 23.8) ---- */

/* echeance_dossier_normal et echeance_phrase_arrivee : dans src/arbre.h, avec echeance_phrase. */

/* Le dossier d'une clé de dossier surveillé (« à traiter »), ou NULL si ce n'en est pas une. À libérer. */
char *echeance_dossier_de_cle(const char *cle);

/* ---- La relève d'une messagerie (3.65, grammaire § 25.3) ---- */

/* Ce qui suit « la messagerie » dans une clé de relève (« du cabinet conservé »), ou NULL si ce n'en est pas une. À libérer. */
char *echeance_messagerie_de_cle(const char *cle);

/* Un fichier que le veilleur ne regarde pas, d'après son nom : caché (« . » en tête, « .DS_Store »), un brouillon de
 * traitement de texte (« ~$ » en tête), un téléchargement en cours (« .part », « .crdownload », « .download »), un
 * fichier temporaire (« .tmp »), les vignettes et réglages de Windows (« Thumbs.db », « desktop.ini »). */
int arrivee_nom_ignore(const char *nom);

/* « 2027-03-15T06:00:12Z » : une date de modification (secondes depuis 1970, UTC), telle que grym_arrivee la range ; la
 * même quel que soit le fuseau ou l'heure d'été de l'ordinateur. */
void instant_iso_utc(long long secondes, char texte[21]);

#endif
