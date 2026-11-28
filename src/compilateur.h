/* GrymoiR : compilateur de l'arbre vers le bytecode, v0.2
 * Spécification : docs/vm.md (révision 1.32), § 3.
 */
#ifndef GRYM_COMPILATEUR_H
#define GRYM_COMPILATEUR_H

#include "analyseur.h"
#include "bytecode.h"

/* Compile un programme analysé en un module : le programme (bloc 0, terminé par
 * RETOUR), puis un bloc par formule. Renvoie NULL si le programme dépasse les
 * limites du format (65'536 constantes ou noms, 255 arguments). */
Module *compiler(const Programme *p, Diagnostic *diag);
/* Mode exemples (grym exemples, grammaire § 9.6) : le programme ne compile que ses déclarations et ses exemples. */
void compilateur_mode_exemples(int actif);
/* grym scenarios (§ 9.7) : rang (à partir de 1) du scénario à jouer, seul, après les déclarations ; 0 : mode ordinaire. Après
 * une compilation, compilateur_nb_scenarios dit combien le programme en a. */
void compilateur_mode_scenario(int rang);   /* -1 : libère le titre retenu */
int compilateur_nb_scenarios(void);
const char *compilateur_titre_scenario(void);   /* celui du scénario compilé ; valable jusqu'à la compilation suivante */
/* Mode échéance (3.52, grammaire § 23.6) : le module d'UNE échéance, que machine_executer_echeance joue : bloc 0 = la marque
 * « faite » prise dans la transaction (ÉCHÉANCE 5), puis, si elle l'est, les déclarations et l'état de départ du
 * programme, l'appel du bloc de l'échéance, les règles. cle : sa clé (« chaque jour à 07:00 ») ; NULL : mode ordinaire.
 * Une clé qui n'est pas une échéance du programme est une erreur de compilation. */
void compilateur_mode_echeance(const char *cle);

#endif
