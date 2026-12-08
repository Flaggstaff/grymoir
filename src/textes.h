/* GrymoiR : les textes que la machine cherche dans le catalogue des traductions (grammaire 3.133, conception 7, étape 2).
 * « grym textes » les écrit en tableau ; « grym verifier » dit ceux qui n'ont pas de traduction. */
#ifndef GRYM_TEXTES_H
#define GRYM_TEXTES_H

#include <stddef.h>

#include "analyseur.h"
#include "arbre.h"
#include "bytecode.h"
#include "langues.h"

/* Ce que la machine traduit (règle de sûreté, conception 7, § 4.2), décidé ici et nulle part ailleurs : le compilateur
 * (TRADUIRE) et l'extraction ci-dessous lisent ces deux prédicats. Seule une constante littérale entre guillemets se traduit ;
 * dans un texte ou un titre calculé d'écran, un assemblage (« a suivi de b ») se défait et chaque morceau littéral se traduit,
 * la valeur jointe non. Hors d'un écran, un assemblage ne se traduit jamais. Une exception, sans effet visible : sous
 * « grym scenarios », le compilateur met aussi TRADUIRE dans un scénario, que l'extraction saute (un scénario ne s'affiche pas
 * à l'utilisateur final). */
int textes_litteral(const Noeud *n);               /* un texte entre guillemets : sa constante se traduit */
int textes_assemblage_d_ecran(const Noeud *n);     /* un assemblage dont chaque morceau se regarde à part, dans un écran */

/* 3.163 : le texte suivant d'un courriel (N_GABARIT), quand l'application déclare ses langues, se traduit d'un seul tenant :
 * sa clé est son texte brut, chaque « {expression} » devenu « {1} », « {2} »… dans l'ordre. Alloué ; NULL si le texte brut
 * écrit lui-même un trou (« {{1}} » s'y lit « {1} ») : la clé serait ambiguë, le compilateur le refuse. */
char *textes_cle_gabarit(const Noeud *gabarit);

typedef struct {
    char *francais;   /* la clé : le texte tel qu'écrit entre les guillemets, en NFC ; un libellé déduit tel qu'il s'affiche */
    char *ou;         /* « fichier.grym:ligne » : la première fois qu'il paraît ; pour ce que GrymoiR déduit (3.138),
                         « libellé du champ « nom » », « titre de fiche de « client » », « titre de liste de « séance » »,
                         « bouton de création de « séance » », « valeur permise de « genre » » */
    int livre;        /* 3.138 : chaque fois que la machine le cherche, la table livrée (libelle_livre) vient après le
                         catalogue : « Fermer » en bouton se dit « Schließen » sans traduction du développeur */
} TexteVisible;

/* Les textes que la machine cherche dans le catalogue, dans l'ordre d'apparition, sans doublon de clé (le premier Où gagne) :
 * les textes littéraux d'Afficher, Refuser et Signaler, ceux d'un texte ou d'un titre calculé d'écran, et ce que
 * ÉCRAN_OUVRIR traduit : titre (écrit, ou déduit du nom), boutons, textes fixes, onglets, groupes, menus, indications, unités,
 * question et mot à taper d'une confirmation. Puis (3.138) ce que GrymoiR déduit des noms, famille après famille : le
 * libellé de chaque zone d'écran, de chaque colonne choisie d'une liste et de chaque champ d'entité, de classe ou
 * d'aptitude (une fiche, un formulaire, une liste les montrent tous) ; le nom de chaque entité quand le programme affiche
 * une fiche (« Afficher la fiche de p », son titre) ; le pluriel et le bouton de création de chaque entité conservée qui en
 * désigne une autre (« Séances », « Nouvelle séance », dans la fiche de l'entité désignée) ; enfin chaque valeur permise
 * d'un champ ou d'une zone. `chemin` nomme le fichier du programme dans les Où. Le programme n'est pas modifié. À libérer
 * par textes_liberer (*sortie vaut NULL et *n zéro si le programme n'a aucun texte). Les mots que GrymoiR écrit lui-même
 * (« Total », « Modifier », « … : aucun ») n'y sont pas : la table livrée les traduit. */
void textes_extraire(const Programme *programme, const char *chemin, TexteVisible **sortie, size_t *n);
void textes_liberer(TexteVisible *t, size_t n);

/* Le sens d'un titre de colonne du catalogue (3.133), tel que le compilateur et l'atelier le lisent : sans égard à la casse
 * ni aux espaces autour, le nom d'une langue (pas son code) rend cette langue (LANGUE_FRANCAIS … LANGUE_ANGLAIS), « Où » rend
 * TEXTES_COLONNE_OU, tout autre titre (vide, « Remarques ») rend -1 : une colonne gardée, que le compilateur ignore. */
#define TEXTES_COLONNE_OU (-2)
int textes_colonne(const char *titre);

/* Les langues déclarées par « L'application parle … », le français exclu, dans l'ordre écrit ; rend leur nombre (0 à 3). */
int textes_langues(const Programme *programme, Langue langues[4]);

/* Le catalogue d'un module compilé (l'opérande de CATALOGUE), ou NULL s'il n'y en a pas. */
typedef struct CatalogueLu CatalogueLu;
CatalogueLu *textes_catalogue_lire(const Module *m);
void textes_catalogue_liberer(CatalogueLu *k);
/* La traduction de la clé en langue l, ou NULL (absente, ou cellule vide). */
const char *textes_traduction(const CatalogueLu *k, const char *cle, Langue l);

/* Le texte t a-t-il une traduction en langue l : dans le catalogue, ou, s'il est livre, dans la table livrée (3.138) ?
 * « grym verifier » ne compte que les autres. */
int textes_traduit(const CatalogueLu *k, const TexteVisible *t, Langue l);

/* Le tableau de « grym textes » : « Français;Allemand;…;Où », un texte par ligne, puis les lignes du catalogue qu'aucun texte
 * du programme n'appelle plus, avec « périmé » ; cellules écrites comme un export (§ 15.4). Alloué ; NULL (et *probleme, alloué)
 * si le programme ne parle qu'une langue. */
char *textes_tableau(const Programme *programme, const char *chemin, const Module *m, char **probleme);

#endif
