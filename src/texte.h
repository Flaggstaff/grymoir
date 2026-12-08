/* GrymoiR : utilitaires de texte UTF-8 partagés (analyseur, outils). */
#ifndef GRYM_TEXTE_H
#define GRYM_TEXTE_H

/* GRYM_PAR_FIL (3.64) : une variable globale du cœur, à chaque fil. L'atelier analyse dans plusieurs fils à la fois
 * (l'éditeur dans celui de l'interface, chaque exécution dans le sien) ; l'état d'une analyse, partagé, se corrompait.
 * C99 n'a pas de mot pour cela : l'extension de chaque compilateur. Sans fils connus, une variable du processus. */
#if defined(_MSC_VER)
#define GRYM_PAR_FIL __declspec(thread)
#elif defined(__GNUC__) || defined(__clang__)
#define GRYM_PAR_FIL __thread
#else
#define GRYM_PAR_FIL
#endif

#include <stddef.h>

#include "langues.h"

typedef struct { char *d; size_t n, cap; } Chaine;

void chaine_ajouter(Chaine *c, const char *s);
char *chaine_rendre(Chaine *c);          /* jamais NULL ; la chaîne appartient à l'appelant */

void *grym_allouer(size_t taille);       /* quitte le programme si la mémoire manque */
char *grym_dupliquer(const char *s);
char *grym_formater(const char *fmt, ...);

/* Les sortes d'échec (grammaire, § 18.2) : la sorte se pose là où le motif s'écrit, jamais d'après ses mots. grym_echec
 * écrit le motif comme grym_formater et retient sa sorte (une constante : « lecture », « rang »…) ; une sorte NULL
 * n'en retient aucune. grym_echec_sorte la retrouve, pour ce motif-là, tel qu'il a été écrit : un motif recopié ou
 * changé n'a plus de sorte (NULL). Le registre ne garde que les derniers motifs : la machine lit la sorte à l'échec. */
char *grym_echec(const char *sorte, const char *fmt, ...);
char *grym_echec_poser(const char *sorte, char *motif);   /* un motif déjà écrit ; le rend tel quel */
const char *grym_echec_sorte(const char *motif);

/* Un motif traduit se reconnaît comme sa sorte : grym_dire le pose (grym_traduit_poser) quand la table a donné une
 * traduction ; la couche d'affichage lit grym_est_traduit et n'enveloppe (message_pour_affichage) que le non traduit. Le
 * motif lui-même ne porte jamais l'enveloppe : « le motif de l'échec » le rend tel quel. Un motif recopié n'est plus connu. */
char *grym_traduit_poser(char *motif);
int grym_est_traduit(const char *motif);

/* Les messages de la machine dans la langue de session (conception 7, § 4.4) : en français, exactement grym_formater et
 * grym_echec ; autrement, la traduction du fmt français exact dans la table de messages.c, remplie avec les arguments
 * (« {1} », « {2} » dans l'ordre du français), ou le français nu si le fmt n'y est pas (jamais enveloppé ici : voir grym_est_traduit). La sorte se pose comme
 * grym_echec_poser et ne dépend jamais de la langue. Définies dans messages.c. */
char *grym_dire(Langue langue, const char *fmt, ...);
char *grym_echec_dire(Langue langue, const char *sorte, const char *fmt, ...);

/* Les lignes d'un tableau CSV (grammaire, § 15.5), découpées comme la machine lit un tableau et comme le compilateur lit le
 * catalogue des traductions (3.133) : séparateur donné ; guillemets RFC 4180 (« "" » vaut un guillemet ; ce qui suit le
 * guillemet fermant s'ajoute à la cellule) ; fins de ligne LF, CRLF ou CR ; lignes vides sautées. La marque d'ordre est
 * à ôter avant. Les cellules sont rendues telles quelles, octet pour octet. Pour chaque ligne, rangee(ctx, cellules, nb,
 * premiere, derniere) : le numéro (à partir de 1) de la ligne du fichier où elle commence, et de celle où elle finit (une
 * cellule entre guillemets peut en couvrir plusieurs) ; les cellules sont libérées au retour. Une valeur non nulle arrête
 * la lecture et se rend. Rend -1 si un guillemet n'est pas refermé, 0 au bout. */
typedef int (*CsvRangee)(void *ctx, char **cellules, size_t nb, size_t premiere, size_t derniere);
int csv_lignes(const char *s, size_t taille, char sep, CsvRangee rangee, void *ctx);

/* Une cellule de tableau CSV, écrite comme l'export (§ 15.4) : entre guillemets si elle contient « ; », un guillemet, un
 * retour à la ligne ou une espace au bord, le guillemet doublé (RFC 4180). Partagée par l'export et « grym textes ». */
void csv_cellule(Chaine *c, const char *t);

/* Distance d'édition de Levenshtein, calculée sur les points de code. */
size_t distance_edition(const char *a, const char *b);
size_t longueur_utf8(const char *s);    /* en points de code */

/* Textes pour l'utilisateur (grammaire, § 4.5) : lettres latines accentuées du français et des langues voisines. */
char *texte_plier(const char *s);       /* sans accents ni casse : « Élodie » → « elodie » ; pour comparer */
char *texte_majuscules(const char *s);  /* « élodie » → « ÉLODIE » */
char *texte_minuscules(const char *s);  /* « ÉLODIE » → « élodie » */
/* 'c' contient, 'd' commence par, 'f' finit par, sans tenir compte des accents ni de la casse. */
int texte_contient(const char *texte, const char *partie, char sens);
/* La langue d'un texte, par ses mots outils (2.86) : « fr », « en », « de », « es », « it », « nl », « pt », ou NULL. */
const char *langue_reconnue(const char *texte);

/* Sigles (grammaire, § 2.4) : un mot écrit tout en capitales, deux lettres au moins, et jamais autrement (« numéro RCC »).
 * L'identité ne change pas, le registre retient le mot en minuscules ; l'affichage lui rend ses capitales. */
void sigle_retenir(const char *mot);       /* un mot écrit tout en capitales, donné en minuscules ; le lexeur l'appelle */
void sigle_dementir(const char *mot);      /* le même mot écrit autrement : ce n'est plus un sigle */
char *texte_avec_sigles(const char *nom);  /* « numéro rcc » → « numéro RCC » */
char *texte_sigles(void);                  /* les sigles retenus, en minuscules, séparés par une espace */
void sigles_oublier(void);                 /* l'analyse d'un programme repart de zéro ; un fil qui finit le libère */
/* 3.64 : le registre est à chaque fil (l'atelier analyse dans plusieurs fils à la fois). */

#endif
