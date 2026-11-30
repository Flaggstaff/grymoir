/* GrymoiR : le veilleur (3.53, grammaire § 23.7).
 *
 * « grym veiller programme » : un processus qui dure et joue les échéances du programme à leur heure, chacune dans sa
 * transaction, une fois (machine_executer_echeance). Les hôtes (grym servir, l'aiguilleur) le lancent comme un
 * processus fils quand leur programme a des échéances, et l'arrêtent en s'arrêtant. */
#ifndef GRYM_VEILLEUR_H
#define GRYM_VEILLEUR_H

#include "interface.h"

/* Fait vivre les échéances de programme (une source, .grym ou .grymc ; le programme a au moins une échéance, l'appelant
 * l'a vérifié). base, ecriture : imposées (--base, --ecriture) ou NULL ; un_tour : un seul tour, puis l'arrêt (un
 * planificateur extérieur, les essais). Le mot de passe d'une base chiffrée, s'il en faut un, est déjà dans
 * GRYM_MOT_DE_PASSE_BASE. Écrit son journal sur la sortie standard ; s'arrête sur SIGINT, SIGTERM (Windows : Ctrl+C, la
 * fermeture de la console, la demande de son hôte), l'occurrence en cours finie d'abord. Rend le code de sortie. */
int veilleur_veiller(const char *programme, const char *base, const char *ecriture, int un_tour);

/* L'interface de l'hôte (3.64, grammaire § 23.9) : à poser avant veilleur_veiller. L'application de l'atelier donne la
 * sienne, sans écran : elle envoie sur internet, envoie un courriel, transcrit ; ses échéances ne sont plus « laissées à
 * l'application », elles se jouent. NULL (grym veiller) : l'interface de la console. *interface doit vivre autant que le
 * veilleur. */
void veilleur_hote(const Interface *interface);

/* Le veilleur, fils d'un hôte : « grym veiller programme [--base b] [--ecriture e] », lancé par grym (le chemin de
 * l'exécutable, ou son nom cherché dans le PATH), sa sortie mêlée à celle de l'hôte. Il s'arrête de lui-même si l'hôte
 * disparaît sans l'arrêter. */
typedef struct {
#ifdef _WIN32
    void *processus;   /* HANDLE du processus ; NULL : aucun */
    void *arret;       /* HANDLE de l'événement qui lui demande de s'arrêter */
#else
    long pid;          /* 0 : aucun */
#endif
} VeilleurFils;

/* 1 s'il est parti ; 0 sinon (un message sur la sortie d'erreur). */
int veilleur_fils_lancer(VeilleurFils *v, const char *grym, const char *programme, const char *base, const char *ecriture);
/* Sans attendre : 1 s'il s'est terminé (*code : son code de sortie, −1 inconnu), ramassé ; 0 s'il tourne ou s'il n'y en a
 * pas. */
int veilleur_fils_termine(VeilleurFils *v, int *code);
/* Lui demande de s'arrêter (SIGTERM ; sous Windows, son événement), attend qu'il finisse l'occurrence en cours, 30 s au
 * plus, puis l'arrête net (la transaction inachevée s'annule : SQLite la défait à la prochaine ouverture, et
 * l'occurrence reste à jouer). */
void veilleur_fils_arreter(VeilleurFils *v);

#endif
