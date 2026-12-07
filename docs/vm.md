# Machine virtuelle et bytecode de GrymoiR

Version 2.73 de la spécification, révisée le 6 décembre 2026.
Référence : Charte de GrymoiR v1.28, art. 2, 3, 7, 8, 10, 12 et 13 ; grammaire 1.36, § 3.3, § 4, § 5, § 9, § 10, § 13 à 19.
Toute modification passe par une révision numérotée.

Périmètre : la machine qui exécute le bytecode, le format du fichier `.grymb`, la base des entités, le ramasse-miettes et le journal d'annulation.

---

## 1. Principes

1. **Machine à pile.** Les opérandes s'empilent, les opérations les consomment. Le compilateur reste simple et le bytecode se lit dans l'ordre de la phrase. La vitesse d'une machine à registres ne justifie pas sa complexité (charte, art. 2 : performance au rang 4).
2. **Un bloc par formule, lié par son nom.** Chaque formule se compile en un bloc autonome. Les appels et les variables globales passent par une table de noms, résolue au chargement. Remplacer une formule revient à remplacer une entrée de la table (charte, art. 10 : développement vivant).
3. **Un fichier portable, sans ambiguïté.** Ordre des octets fixé, aucun pointeur, constantes numériques en texte (charte, art. 3 : un bytecode unique).
4. **Ramasse-miettes par traçage.** Marquage et balayage, sans déplacement. Il arrive avec les objets (v0.2), qui forment des cycles que le comptage de références ne libère pas.
5. **Journal d'annulation.** Chaque écriture note l'ancienne valeur. Un échec rejoue le journal à l'envers : l'exécution ratée ne laisse aucune trace. Le même mécanisme servira aux transactions de la v0.3 (charte, art. 7).

Règle de nommage : instructions, outils et messages s'écrivent en toutes lettres, sans abréviation.

---

## 2. Valeurs

| Type | Contenu |
|------|---------|
| nombre | décimal exact (grammaire, § 3.2) |
| texte | chaîne UTF-8 |
| booléen | vrai ou faux |
| objet | référence vers un objet du tas : sa classe et ses champs |
| date | jour du calendrier grégorien, du 01.01.0001 au 31.12.9999 (grammaire, § 14) |
| année | année du calendrier, de 1 à 9999 (grammaire, § 14.5) ; s'affiche sans séparateur |
| absent | valeur d'un champ facultatif sans valeur (grammaire, § 16.9) ; elle garde le nom du champ d'où elle vient, pour les messages |
| fichier | contenu d'un fichier, son nom d'origine et son format d'image s'il est reconnu (grammaire, § 15). Immuable, partagé entre les valeurs qui le désignent, libéré quand plus aucune ne le désigne |
| table | des clés et leurs valeurs, dans l'ordre d'arrivée des clés (grammaire, § 13.11) |

Copier une valeur objet copie la référence, jamais l'objet. L'absence de valeur s'ajoutera avec les constructions qui en ont besoin.

---

## 3. Instructions

Chaque instruction commence par un octet (son code). Un opérande, s'il existe, suit sur deux octets, poids faible d'abord ; la cible d'un saut suit sur quatre octets (décalage absolu dans le code).

| Code | Instruction | Opérande | Effet sur la pile |
|------|-------------|----------|-------------------|
| 1 | `CONSTANTE` | index de constante | empile la constante |
| 2 | `LIRE` | index de nom | empile la valeur du nom |
| 3 | `ÉCRIRE` | index de nom | dépile une valeur et l'attribue au nom |
| 4 | `NÉGATION` | aucun | remplace le nombre au sommet par son opposé |
| 5 | `ADDITION` | aucun | dépile b, puis a ; empile a + b |
| 6 | `SOUSTRACTION` | aucun | dépile b, puis a ; empile a − b |
| 7 | `MULTIPLICATION` | aucun | dépile b, puis a ; empile a × b |
| 8 | `DIVISION` | aucun | dépile b, puis a ; empile a ÷ b |
| 9 | `PUISSANCE` | aucun | dépile b, puis a ; empile a ^ b |
| 10 | `AFFICHER` | nombre d'éléments n | dépile n valeurs ; les écrit dans l'ordre, séparées par une espace, puis un saut de ligne |
| 11 | `RETOUR` | aucun | termine le bloc |
| 12 | `ÉGAL` | aucun | dépile b, puis a ; empile a = b |
| 13 | `DIFFÉRENT` | aucun | dépile b, puis a ; empile a ≠ b |
| 14 | `INFÉRIEUR` | aucun | dépile b, puis a ; empile a < b |
| 15 | `SUPÉRIEUR` | aucun | dépile b, puis a ; empile a > b |
| 16 | `INFÉRIEUR_OU_ÉGAL` | aucun | dépile b, puis a ; empile a ≤ b |
| 17 | `SUPÉRIEUR_OU_ÉGAL` | aucun | dépile b, puis a ; empile a ≥ b |
| 18 | `NON` | aucun | remplace le booléen au sommet par son contraire |
| 19 | `SAUTER` | cible (4 octets) | continue à la cible |
| 20 | `SAUTER_SI_FAUX` | cible (4 octets) | dépile un booléen ; s'il est faux, continue à la cible |
| 21 | `APPELER` | nom (2 octets), nombre d'arguments (1 octet), rend (1 octet : 1 pour un calcul) | dépile les arguments dans les premières cases locales de la formule appelée, puis l'exécute |
| 22 | `RENDRE` | aucun | termine un calcul ; la valeur au sommet devient le résultat de l'appel |
| 23 | `LIRE_LOCAL` | case locale | empile la valeur de la case |
| 24 | `ÉCRIRE_LOCAL` | case locale | dépile une valeur dans la case |
| 25 | `ÉCHOUER` | index d'une constante texte | arrête l'exécution avec ce message |
| 26 | `EXIGER_ENTIER_NATUREL` | aucun | vérifie que le sommet est un entier positif ou nul ; sinon, erreur |
| 27 | `NOUVEAU` | nom de classe | empile un nouvel objet, champs sans valeur |
| 28 | `INITIALISER_CHAMP` | nom de champ | dépile une valeur, la range dans l'objet au sommet (qui reste) |
| 29 | `LIRE_CHAMP` | nom de champ | remplace l'objet au sommet par la valeur de son champ ; d'un fichier : taille, format, nom de fichier ; d'une date : année ; d'un texte : longueur (grammaire, § 4.5) ; d'un nombre : valeur absolue, partie entière (§ 3.5) |
| 30 | `ÉCRIRE_CHAMP` | nom de champ | dépile une valeur, puis un objet ; range la valeur dans le champ |
| 31 | `AUJOURD'HUI` | aucun | empile la date du jour, lue une fois au début de l'exécution |
| 32 | `LIRE_FICHIER` | aucun | remplace le chemin au sommet par le fichier lu sur le disque |
| 33 | `ENREGISTRER` | aucun | dépile un chemin, puis un fichier ; prévoit leur écriture à la fin de l'exécution |
| 34 | `CONSERVER` | aucun | dépile un objet d'entité et le range dans la base |
| 35 | `SUPPRIMER` | aucun | dépile un objet conservé et le met dans la corbeille, avec ceux qui disparaissent avec lui |
| 36 | `CHERCHER` | constante de recherche | dépile les valeurs comparées ; empile une liste, un objet ou un nombre. Mode du descripteur : `0` liste, `1` un seul, `2` nombre, `3` à `5` les mêmes dans la corbeille ; puis par paires (conservés, corbeille) : `6` `7` somme, `8` `9` moyenne, `a` `b` plus grand, `c` `d` plus petit (le champ à la place du tri ; absents ignorés ; sauf la somme, erreur sur rien), `e` `f` l'objet au champ le plus grand (tri décroissant) ou le plus petit, parmi ceux où il est présent, le plus ancien à égalité (grammaire, § 16.4) |
| 37 | `TAILLE_LISTE` | aucun | remplace une liste par son nombre d'éléments |
| 38 | `ÉLÉMENT` | aucun | dépile un rang et une liste ; empile l'objet à ce rang |
| 39 | `ABSENT` | aucun | empile la valeur absente |
| 40 | `EST_ABSENT` | aucun | remplace la valeur au sommet par vrai si elle est absente, faux sinon |
| 41 | `SUPPRIMER_DÉFINITIVEMENT` | aucun | dépile un objet conservé et l'efface de la base, avec ceux qui disparaissent avec lui |
| 42 | `RÉTABLIR` | aucun | dépile un objet de la corbeille et le rétablit, avec ceux qui ont disparu avec lui |
| 43 | `GAGNER` | nom de champ | dépile une valeur, puis un objet conservé ; ajoute la valeur à l'ensemble du champ multiple |
| 44 | `PERDRE` | nom de champ | dépile une valeur, puis un objet conservé ; retire la valeur de l'ensemble du champ multiple |
| 45 | `DEMANDER` | nom du type | valide ce qui précède, dépile la question, empile la réponse lue (grammaire, § 17) |
| 46 | `CADRER` | sens (0 défaut, 1 gauche, 2 droite) | dépile une largeur, puis une valeur ; empile le texte cadré (§ 4.2) |
| 47 | `AFFICHER_SANS_LIGNE` | nombre d'éléments n | comme `AFFICHER`, sans le saut de ligne final |
| 48 | `STYLE` | style (0 suisse, 1 française, 2 sans séparateur) | fixe l'affichage des nombres (§ 4.1) |
| 49 | `EFFACER` | aucun | écrit `ESC[2J` puis `ESC[H` si la sortie est un terminal, rien sinon (§ 4.3) |
| 50 | `ESSAYER` | cible (4 octets) : début du bloc d'échec | ouvre un point de reprise (§ 6) ; en cas d'erreur, continue à la cible avec le motif au sommet |
| 51 | `FIN_ESSAI` | aucun | referme le point de reprise le plus récent, sans échec : ce qui a été fait est gardé |
| 52 | `SAISIR` | index d'une constante texte : champs initialisés dans le bloc, séparés par « , » | remplit l'objet neuf au sommet (qui reste) par une question par champ (grammaire, § 19) ; chaque lecture valide ce qui précède, rend le verrou, puis le reprend pour vérifier un lien ou une unicité par une recherche |
| 53 | `COLLER` | aucun | dépile b, puis a ; empile le texte de a suivi de celui de b, écrits comme `AFFICHER` les écrirait (grammaire, § 4.4) |
| 54 | `ÉLIDER` | 0 : `de`, 1 : `que` | remplace la valeur au sommet par son texte précédé de `de ` ou `d'` (`que ` ou `qu'`) selon sa première lettre |
| 55 | `RESAISIR` | aucun | dépile un objet d'entité et le soumet au formulaire de modification (grammaire, § 19) ; les réponses s'accumulent, puis les champs s'écrivent (journal et base) après la dernière |
| 56 | `FICHE` | aucun | dépile un objet et affiche sa fiche (grammaire, § 20.1) : par l'interface si elle sait la montrer, sinon en colonnes |
| 57 | `ÉCRAN_OUVRIR` | constante texte : la description de l'écran | montre l'écran (grammaire, § 22) |
| 58 | `ÉCRAN_LISTE` | élément | dépile une liste ; la montre dans l'écran ouvert, les colonnes par défaut |
| 59 | `ÉCRAN_ATTENDRE` | aucun | valide ce qui précède ; passe à l'interface le fichier de chaque zone (son) qui a changé depuis l'attente d'avant (`ecran_son`, 2.26) ; attend un événement ; empile l'objet choisi (ou absent), puis le code : 0 fermeture, k + 1 l'élément k |
| 60 | `ÉCRAN_ERREUR` | aucun | dépile le motif d'un événement raté, le montre dans l'écran, qui reste ouvert même si l'événement avait demandé sa fermeture |
| 61 | `ÉCRAN_FERMER` | aucun | ferme l'écran ouvert |
| 62 | `FERMER_ÉCRAN` | aucun | « Fermer l'écran. » : l'attente suivante rend la fermeture sans attendre |
| 63 | `ÉCRAN_OBJET` | aucun | empile l'objet de l'écran ouvert : « le pays de l'écran » (grammaire, § 22.2) |
| 64 | `FICHE_ÉCRAN` | aucun | dépile un objet et ouvre sa fiche, l'écran déduit de son entité (grammaire, § 22.3) : un texte par champ, un bouton par lien (la fiche du lien, par-dessus), « Modifier », « Fermer » ; chaque attente valide ce qui précède |
| 65 | `APPARENCE` | couleur + 1 (0 : non écrite) | dépile le logo (un fichier, qui doit être une image) ou la valeur absente ; transmet la couleur (0 bleue à 4 grise, ou −1) et le logo à l'interface, qui les applique aux écrans (grammaire, § 22.5) ; sans écrans, sans effet |
| 66 | `REFUSER` | nombre d'éléments n | dépile n valeurs, les écrit comme `AFFICHER` (séparées par une espace) et échoue avec ce message : une erreur comme une autre, que `ESSAYER` rattrape (grammaire, § 18.1) |
| 67 | `BASE_MODIFIÉE` | aucun | empile vrai si la transaction en cours a écrit dans la base (`sqlite3_total_changes` depuis son début) : les règles ne se revérifient que dans ce cas (grammaire, § 16.14) |
| 68 | `DÉCALER` | unité : 0 jours, 1 semaines, 2 mois, 3 années | dépile n, puis une date ; empile la date n unités plus tard (n négatif : plus tôt), ramenée au dernier jour du mois d'arrivée ; une année ne se décale que d'années (grammaire, § 14.2) |
| 69 | `ARRONDIR` | sens : 0 au plus proche (moitié loin de zéro), 1 vers le bas, 2 vers le haut, 3 au pair | dépile le pas, puis la valeur ; empile le multiple du pas qui l'arrondit, avec les décimales du pas ; erreur si l'une n'est pas un nombre ou si le pas n'est pas positif (grammaire, § 3.4) |
| 70 | `CONTIENT` | sens : 0 contient, 1 commence par, 2 finit par | dépile la partie, puis le texte ; empile vrai ou faux, sans tenir compte des accents ni de la casse ; erreur si l'un n'est pas un texte (grammaire, § 4.5) |
| 71 | `CONVERTIR` | cible : 0 majuscules, 1 minuscules, 2 nombre entier, 3 nombre, 4 date, 5 année, 6 vrai ou faux | remplace le texte au sommet par sa conversion, lue comme une réponse (grammaire, § 4.5, § 17) ; erreur si ce n'est pas un texte ou s'il ne se lit pas |
| 72 | `RESTE` | aucun | dépile le diviseur, puis le dividende ; empile le reste de la division entière, du signe du dividende ; erreur par zéro ou si l'un n'est pas un nombre (grammaire, § 3.5) |
| 73 | `EXPORTER` | constante texte : « entité ␛ colonnes » (colonnes comme une liste d'écran, ou vide : tous les champs simples) | dépile le chemin, puis la liste ; prépare le tableau CSV (UTF-8 avec marque d'ordre, `;`, CR LF, RFC 4180) et le range parmi les fichiers à écrire à la fin de l'exécution, comme `ENREGISTRER` (grammaire, § 15.4) |
| 74 | `TABLEAU` | aucun | remplace le fichier au sommet par le tableau CSV qu'il contient, une valeur interne « ligne de tableau » (titres, puis les lignes) ; `TAILLE_LISTE` en compte les lignes, `ÉLÉMENT` en rend une (grammaire, § 15.5) |
| 75 | `COLONNE` | aucun | dépile le titre, puis une ligne de tableau ; empile la cellule (un texte), ou absent si elle est vide (grammaire, § 15.5) |
| 76 | `ENSEMBLE` | nombre d'éléments n | dépile n valeurs, empile l'ensemble de ces valeurs, sans doublon, dans l'ordre ; erreur sur une valeur absente (grammaire, § 13.9) |
| 77 | `AJOUTER` | 0 gagner, 1 perdre | dépile la valeur, puis l'ensemble ; empile l'ensemble changé, copié d'abord s'il est partagé |
| 78 | `PARMI` | aucun | dépile l'ensemble, puis la valeur ; empile vrai si elle en fait partie |
| 79 | `TAILLE_ENSEMBLE` | aucun | remplace l'ensemble au sommet par son nombre d'éléments |
| 80 | `JOINDRE` | aucun | dépile le séparateur, puis l'ensemble ; empile ses éléments en texte, séparés |
| 81 | `EXEMPLE` | constante texte : l'exemple écrit, avec sa ligne | dépile l'attendu, puis l'obtenu ; écrit `✓` ou `✗` (et l'obtenu) ; compte les exemples (grammaire, § 9.6, `grym exemples` seulement) |
| 82 | `EXEMPLE_RATÉ` | la même | dépile le motif de l'erreur d'un exemple ; écrit `✗` et le motif |
| 83 | `ÉCART` | 0 jours, 1 semaines, 2 mois, 3 années | dépile d2, puis d1 ; empile le nombre d'unités entières de d1 à d2, négatif si d2 précède (grammaire, § 14.6) |
| 84 | `HASARD` | 0 : entre deux bornes ; 1 : parmi un ensemble | 0 : dépile la borne haute, puis la basse, empile un entier entre les deux, bornes comprises, sans biais ; 1 : dépile un ensemble, empile l'un de ses éléments ; xorshift64*, graine `GRYM_HASARD` ou l'horloge (grammaire, § 3.6) |
| 85 | `HEURE` | minutes depuis minuit (0 à 1439) | empile cette heure (grammaire, § 14.7) |
| 86 | `MAINTENANT` | aucun | empile l'heure locale, lue une fois au début de l'exécution |
| 87 | `RÈGLE_UTILE` | constante texte : la clé d'une règle | empile vrai si la règle doit se revérifier, et la base note alors ce qu'elle lit ; faux si rien de ce qu'elle a lu n'a changé (§ 3.3) |
| 88 | `RÈGLE_FAITE` | la même | la règle a tenu : ce qu'elle a lu vaudra quand la transaction sera validée |
| 89 | `ÉCRAN_ÉTAT` | élément × 2, + 1 pour « visible si » | dépile la condition (vrai ou faux, sinon erreur) et règle l'état de l'élément de l'écran ouvert jusqu'à la prochaine attente : bit 1 inactif, bit 2 caché ; `ÉCRAN_ATTENDRE` passe les états à l'interface (`ecran_etats`) et ignore un geste sur un élément inactif, caché, ou un changement d'une zone en lecture seule (grammaire, § 22.6) |
| 90 | `ÉCRAN_IMAGE` | élément × 2, + 1 pour ouvrir la source | `élément × 2 + 1` : la source d'une image calculée commence ; jusqu'à la suite, `LIRE_CHAMP` sur un objet absent laisse absent au lieu d'échouer. `élément × 2` : dépile une image (un fichier dont le format est reconnu) ou absent, sinon erreur ; l'écran la garde jusqu'à la prochaine attente, où `ÉCRAN_ATTENDRE` la passe à l'interface (`ecran_image`) (grammaire, § 22.8) |
| 93 | `SIGLES` | constante texte : les sigles du programme, en minuscules, séparés par une espace | les retient pour les libellés : `capitale()` écrit ces mots en capitales (« Numéro RCC ») ; émise en tête du bloc principal, seulement si le programme a des sigles ; un bytecode relu sans sa source les retrouve ainsi (grammaire, § 2.4) |
| 94 | `ÉCRAN_TEXTE` | élément | dépile une valeur, l'écrit comme `AFFICHER` et la donne pour texte à cet élément de l'écran ouvert ; avant chaque attente, `ÉCRAN_ATTENDRE` passe chaque texte calculé à l'interface (`ecran_texte`) (grammaire 2.24, § 22.1) |
| 95 | `DOCUMENT` | 0 le PDF, 1 l'aperçu, 2 un fichier (2.26) : dépilé, passé à `montrer_document` avec son nom | l'écran ouvert est un document (son nom commence par « document ») : `ÉCRAN_OUVRIR` ne l'a pas montré, ses listes ont gardé leurs cellules ; sa page HTML A4 est mise en page par `rendre_pdf`, l'écran se ferme ; 0 empile le fichier PDF, 1 le passe à `montrer_document` (grammaire 2.25, § 22.15) |
| 96 | `CODE_QR` | 1 suisse, 0 simple | dépile une valeur, l'écrit comme `AFFICHER` et empile l'image PNG de son code QR (`src/qr.c`, codage de vendor/qrcodegen) ; suisse : correction M, version 25 au plus, croix au centre (grammaire 2.27) ; suisse, le texte doit d'abord passer `qr_suisse_verifier` (2.29) |
| 97 | `SAUVEGARDER` | aucun | dépile un chemin ; copie la base telle que la transaction la voit (`base_copie`, `sqlite3_serialize`) et la planifie comme `ENREGISTRER`, sous un nom libre : « copie (2).grymd », « (3) »… ; sans base, erreur (grammaire 2.29, § 16.5) |
| 98 | `SAUVEGARDER_COFFRE` | aucun | dépile un mot de passe, puis un chemin : comme `SAUVEGARDER`, la copie chiffrée par `coffre_fermer` (`src/coffre.c`, grammaire 2.30) |
| 99 | `RESTAURER` | 1 avec un mot de passe, dépilé d'abord | dépile un chemin ou un fichier ; une copie chiffrée est ouverte par `coffre_ouvrir`, puis vérifiée par `base_verifier_copie` ; elle se planifie comme `ENREGISTRER` à `base.grymd.restaurer`, que `base_ouvrir` met à la place de la base, l'ancienne renommée (grammaire 2.30) |
| 100 | `CHANGER_MDP_BASE` | — | dépile le nouveau mot de passe, puis l'ancien ; `base_changer_mot_de_passe` refait l'enveloppe du fichier des clés (la clé de la base ne change pas), et la machine garde le nouveau en mémoire ; erreur si la base n'est pas chiffrée ou si l'ancien est faux (grammaire 2.37, § 16.18) |
| 101 à 125 | — | — | ajoutées de la grammaire 2.38 à 2.88 ; décrites dans `src/bytecode.h`, pas encore ici |
| 126 | `LISTE` | nombre d'éléments n | dépile n valeurs ; empile la liste de ces valeurs, dans l'ordre, doublons compris (grammaire, § 13.10) |
| 127 | `RANG` | 0 un rang, 1 le premier, 2 le dernier ; 3 les n premiers, 4 les n derniers, 5 de a à b | forme 0 : dépile le rang, puis la liste ou l'ensemble ; formes 1 et 2 : la liste seule ; empile l'élément (le rang 1 est le premier). Formes 3 et 4 (grammaire 3.48) : dépile le nombre, puis la liste ; forme 5 : dépile b, a, puis la liste ; empile une nouvelle liste |
| 128 | `EXTRAIRE` | la forme (0 à 10) | découpe un texte (grammaire, § 4.6) : dépile les valeurs de la tournure, dans l'ordre de la phrase (pour la position : le texte cherché, puis le texte) ; empile un texte, un nombre (forme 9) ou une liste (forme 10) |
| 129 | `TABLE` | nombre de paires n | dépile le nom de la table, puis n paires clé, valeur ; empile la table ; une clé en double est une erreur (grammaire, § 13.11) |
| 130 | `TABLE_LIRE` | aucun | dépile le nom, la table, puis la clé ; empile sa valeur ; une clé absente est une erreur |
| 131 | `TABLE_ECRIRE` | 0 vaut, 1 devient, 2 perdre | formes 0 et 1 : dépile le nom, la valeur, la clé, puis la table ; 0 exige une clé nouvelle, 1 une clé présente ; forme 2 : dépile la clé, puis la table, et retire la paire si elle y est ; empile la table changée |
| 132 | `TABLE_LISTE` | 0 les clés, 1 les valeurs | remplace la table par la liste de ses clés ou de ses valeurs, dans l'ordre d'arrivée des clés |
| 133 | `SORTE_ÉCHEC` | aucun | empile la sorte du dernier échec rattrapé, un texte (grammaire, § 18.2) : fixée par l'instruction qui a échoué (`ENVOI`, `COURRIEL` : réseau ; `PORTS`, `PORT_SERIE`, `WSJTX` : port ; `REFUSER` : refus ; `LIRE_FICHIER`, `ENREGISTRER` : fichier ; `COMMANDE` : commande ; `NATIF` : natif), sinon celle que le motif a reçue à sa naissance (`grym_echec`, grammaire 3.24), sinon `autre` |
| 134 | `RELANCER` | aucun | dépile la sorte, puis le motif : l'échec repart, rattrapable par l'essai englobant, avec la position d'origine du dernier échec rattrapé |
| 135 | `COURRIEL` | aucun | dépile le texte, la messagerie, l'objet, puis le destinataire ; vérifie la messagerie (ses quatre champs, la clé en secret) puis les valeurs, et envoie par la fonction d'interface `courriel` ; sans elle (console, navigateur), refuse ; tout refus est de sorte `réseau` (grammaire 2.94, § 22.27) |
| 136 | `MATH` | forme (3 bits) + nombre d'arguments × 8 | 0 la racine carrée (`dec_racine`, exacte si finie, sinon 28 chiffres) ; 1, 2 le plus grand, le plus petit de n arguments ; 3, 4 la somme, la moyenne d'une liste ; 5, 6 son plus grand, son plus petit élément (grammaire 2.95, § 3.7) |
| 137 | `TRIER` | 1 décroissant, 2 par un champ, 4 par des clés | dépile [le nom du champ ou la liste des clés, puis] la liste ou l'ensemble ; empile une nouvelle liste, triée par fusion, stable ; les textes par `base_comparer_textes`, l'ordre de la base (grammaire 2.96, § 13.12) ; forme 4 (2.97) : les clés, une par élément, rangées par une boucle que le compilateur écrit autour de l'appel du calcul |
| 138 | `PERMIS` | une constante texte « type␝valeurs » ou « ␜type␜nom » | la valeur au sommet, qui reste, doit être l'une des valeurs d'un type nommé (§ 16.16), ou du type simple dit (3.00 : texte, nombre, date, heure, vrai ou faux) ; un paramètre typé se vérifie en tête de sa formule par `LIRE_LOCAL`, `PERMIS`, `ECRIRE_LOCAL` |
| 139 | `LIGNES` | aucun | remplace un texte, ou un fichier en UTF-8 (marque BOM ôtée), par la liste de ses lignes ; `\r` de fin de ligne ôté, pas de ligne vide après un dernier retour (grammaire 3.02, § 15.9) |
| 140 | `JSON` | aucun | remplace une valeur par son texte JSON, récursivement : table en objet, liste ou ensemble en tableau, 64 niveaux au plus (§ 15.9) |
| 141 | `MINUTERIE` | secondes | l'intervalle de la minuterie de l'écran, pour l'`ÉCRAN_ATTENDRE` qui suit, qui l'annonce à l'interface (`ecran_minuterie`, en millisecondes ; 0 sans) et le remet à 0 ; une échéance (`EVENEMENT_MINUTERIE`) rend le code 30001, que le code compilé aiguille vers l'action. Une instruction à part : `ÉCRAN_ATTENDRE` n'a pas d'opérande, et lui en donner un changerait le format des programmes déjà compilés (grammaire 3.03, § 22.2) |
| 142 | `COMMANDE` | 1 avec des arguments | dépile [la liste des arguments, puis] le programme ; la fonction d'interface `commande` le lance sans shell, 30 s au plus ; empile sa sortie (texte UTF-8) ; un échec est de sorte `commande` (grammaire 3.04, § 15.10) |
| 146 | `NATIF` | une constante texte « n␟bibliothèque␟fonction » | dépile les n arguments (le premier le plus bas) ; charge `bibliothèques/<bibliothèque>/natif.<dylib, so ou dll>` au premier appel, vérifie `grym_natif_version`, appelle la fonction par le contrat de `src/grym_natif.h`, empile la valeur rendue ; un échec est de sorte `natif`. Les poignées se ferment avec la machine (grammaire 3.14, § 21.10) |
| 147 | `CONNEXION` | aucun | « Les utilisateurs se connectent. » : sautée dans un scénario ou si quelqu'un est déjà connecté ; sinon le nom et le mot de passe (formulaire de l'interface, champs « texte » et « mot de passe », avec la discipline d'une question ; ou les variables `GRYM_UTILISATEUR` et `GRYM_MOT_DE_PASSE_UTILISATEUR`), vérifiés par recherche dans l'entité `utilisateur` et `empreinte_verifier` ; sans utilisateur, le premier se crée. Connecté : la machine garde l'objet (une racine du ramasse-miettes) et signe le journal de son nom. Cinq échecs : erreur qu'aucun essai ne rattrape (grammaire 3.17, § 16.20) |
| 149 | `POSTES` | aucun | empile vrai si la variable d'environnement `GRYM_SESSION` est posée et non vide (une session de l'aiguilleur), faux sinon (grammaire 3.18) |
| 151 | `PREVUE` | 0 la date, 1 l'heure | empile l'occurrence de l'échéance jouée, « la date prévue » ou « l'heure prévue » ; hors d'une occurrence jouée (un scénario, `machine_executer_echeance`, grammaire 3.52), le moment de l'exécution, `aujourd'hui` ou `maintenant` (grammaire 3.50, § 23) |
| 152 | `ECHEANCE` | 1 à 6 | une occurrence d'échéance jouée (grammaire 3.52, § 23.6). 1 `SUIVANTE` : la prochaine occurrence que le geste du temps du scénario (`GESTE` 11 ou 12) a préparée et que la base n'a pas faite devient l'occurrence courante, l'horloge du scénario prend son moment ; empile vrai, ou faux s'il n'y en a plus. 2 `RANG` : empile le rang de son échéance (1 la première du programme). 3 `RATÉE` : dépile le motif d'un échec rattrapé par l'essai de l'occurrence ; l'échec et la marque s'écrivent (`grym_echec`, `grym_echeance`). 4 `FIN` : l'horloge au moment visé ; un échec qu'aucun « On voit l'échec » ne suit arrête le scénario. 5 `PRENDRE` : la marque « faite » de l'occurrence courante, dans la transaction (*(2.20)* pour un courriel reçu, grammaire 3.65, la marque « ce courriel est traité », `grym_courriel`) ; empile vrai, ou faux si la base avait déjà fait cette occurrence ou une plus récente. Le mode échéance du compilateur (bloc 0 : `ECHEANCE 5`, `SAUTER_SI_FAUX`, déclarations et état de départ, appel de `\x01échéance clé`, règles) n'emploie que la forme 5. *(2.18)* Pour un dossier surveillé (grammaire 3.54, § 23.8), l'arrivée jouée (`machine_executer_arrivee`, ou `GESTE` 15 dans un scénario) remplace l'occurrence : 5 `PRENDRE` prend la marque « ce fichier est traité » (`grym_arrivee`), 3 `RATÉE` note le fichier échoué et écrit l'échec (`grym_echec`, le nom du fichier à la place de l'occurrence) ; 6 `DÉPOSÉ` termine l'arrivée qu'« On dépose » a jouée (un échec qu'aucun « On voit l'échec » ne suit arrête le scénario), sans toucher à l'horloge du scénario. `GESTE` 15, constante « 15␟ligne␟v␟clé␟fichier » (« v » si « On voit l'échec » suit) : lit le fichier (relatif au dossier du programme), et en fait l'arrivée courante, identifiée par son nom, sa taille et sa date de modification ; le code qui suit est `ESSAYER`, `ECHEANCE 5`, `SAUTER_SI_FAUX`, l'appel de l'échéance, les règles, `FIN_ESSAI`, puis `ECHEANCE 3` pour l'échec et `ECHEANCE 6` |
| 153 | `ARRIVE` | aucun | empile le fichier arrivé de l'arrivée qui se joue, « le fichier arrivé » (grammaire 3.54, § 23.8) ; lu au premier usage, une fois par arrivée (la machine en garde une référence) ; une taille lue autre que celle que le veilleur a vue échoue, de sorte `fichier` (« Le fichier « a.wav » a changé depuis qu'il a été vu … ») ; hors d'une arrivée, échec |
| 154 | `COURRIEL_REÇU` | la partie, 0 à 6 | empile une partie du courriel reçu dont la relève se joue (grammaire 3.65, § 25.3) : 0 l'expéditeur annoncé (texte, absent sans adresse), 1 l'objet, 2 le texte (textes, vides s'ils manquent), 3 la date, 4 l'heure (dans le fuseau de l'ordinateur ; absentes sans `Date:`), 5 l'identifiant (absent sans `Message-ID`), 6 les pièces jointes (une liste de fichiers) ; le courriel est décodé avant de jouer (`machine_executer_courriel`) ; hors d'une relève, échec |
| 155 | `MESSAGERIE` | aucun | dépile la messagerie d'une relève, un objet (ses champs lus s'il vient d'être retrouvé) : retient son serveur de réception (sinon l'hôte de son serveur de courriel, sans le port), son compte et sa clé de courriel, que `machine_messagerie` rend à l'hôte qui relève ; un champ absent ou vide, ou une clé qui n'est pas un secret, échoue (grammaire 3.65). Le mode messagerie du compilateur (`compilateur_mode_messagerie`, avec `compilateur_mode_echeance`) : bloc 0, déclarations et état de départ, appel du calcul `\x01messagerie clé` (l'expression de l'en-tête, avec les cases locales de l'échéance), `MESSAGERIE` |
| 156 | `COPIER` | aucun | dépile un texte (un nombre, une date : son texte) et le donne à l'interface (`copier`), qui le met dans le presse-papiers de l'ordinateur ; absent échoue (`absence`) ; sans `copier` (console, navigateur) ou dans une échéance, échoue (grammaire 3.73) |
| 157 | `PRESSE_PAPIERS` | aucun | empile le dernier texte que `COPIER` a donné pendant le scénario, ou absent (grammaire 3.75, § 9.7). Seul un scénario l'emploie : l'analyse refuse `le presse-papiers` ailleurs |
| 158 | `ENREGISTRER_ICI` | aucun | comme `ENREGISTRER`, mais le fichier est écrit à l'instant et la valeur n'est pas retenue pour la fin : « , sur-le-champ » (grammaire 3.115, § 15.2). Il compte parmi les gestes qui ne se défont pas. |
| 159 | `FICHIER_EXISTE` | aucun | dépile un chemin, un texte ; empile vrai si ce fichier est sur le disque, au chemin de lecture ou au chemin d'écriture (grammaire 3.115, § 15.2). |
| 160 | `LANGUES` | constante texte : les codes des langues de l'application, séparés par une espace, dans l'ordre écrit (`« fr de »`) | les retient ; la langue de session devient la première, ou celle que nomme `GRYM_LANGUE` (nom ou code) si elle en est ; sinon la variable est ignorée. Émise en tête du bloc principal, après `SIGLES`, seulement si le programme dit « L'application parle … » ; sans elle, la langue de session reste le français (grammaire 3.128, § 26). |
| 161 | `PASSER_LANGUE` | 0 ou 1 | 0 : dépile un texte, le nom d'une langue, et en fait la langue de session ; une langue inconnue ou que l'application ne parle pas (sans `LANGUES`, elle ne parle que français) échoue, de sorte `langue` : « L'application ne parle pas italien : elle parle français et allemand. ». 1 : empile le nom de la langue de session (« la langue de l'application »). Un échec rattrapé ne défait pas le passage : la langue n'est pas un état de la base, `restaurer_photo` ne la touche pas. `LANGUES` et `PASSER_LANGUE` disent le code de la langue de session à l'interface par `Interface.langue` (si elle en a une ; le serveur en fait l'attribut `lang` de ses pages). `AFFICHER` écrit un booléen ou une valeur absente nu dans la langue de session (« wahr », « falsch », …) ; `CONCATENER`, l'interpolation, `SOIT`/`DEVIENT` et les clés gardent « vrai », « faux », « absent » (grammaire 3.128, § 26). |
| 162 | `CATALOGUE` | constante texte : le catalogue des traductions, une ligne par texte français, lignes séparées par ␞ (U+001E), champs par ␟ (U+001F) : `clé␟fr␟de␟it␟en` (la clé, le texte français tel qu'écrit ; puis une traduction par langue, dans l'ordre français, allemand, italien, anglais, vide si elle manque ; le champ `fr` reste vide) | retenu par la machine, trié par clé ; `TRADUIRE` et l'ouverture d'un écran y cherchent les textes du développeur dans la langue de session. Émise juste après `LANGUES`, seulement si le programme a au moins une traduction (`En allemand, « X » se dit « Y ».` ou le tableau de `Les traductions se lisent dans « … ».`, lu à la compilation) ; `grym desassembler` montre ␞ et ␟ (grammaire 3.133, § 26.1). |
| 163 | `TRADUIRE` | aucun | dépile un texte, empile sa traduction dans la langue de session telle quelle (le texte lui-même sans catalogue, sans entrée, en français ou avec une cellule vide) ; une autre valeur passe telle quelle. Émise juste après la constante d'un texte entre guillemets passé à `AFFICHER`, `REFUSER`, `SIGNALER`, et après chaque morceau entre guillemets d'un texte calculé d'écran ou de document (`ÉCRAN_TEXTE`, titre calculé compris), seulement si le programme a un catalogue ; jamais dans un `suivi de` hors écran (grammaire 3.133, § 26.1). |
| 148 | `CONNECTÉ` | aucun | empile l'utilisateur connecté, ou absent (grammaire 3.17) |
| 143 | `VÉRIFIER` | une constante texte, la condition écrite | dépile la condition : fausse, échec « Vérification fausse : … » ; n'existe que dans un scénario, que le compilateur ne compile qu'en mode scénario (`grym scenarios`), comme une action appelée par le programme principal (grammaire 3.05, § 9.7) |

### 3.1 Boucles et Selon

Aucune instruction dédiée : les boucles se compilent en sauts, dont un vers l'arrière.

```
Tant que c : corps.          T: c ; SAUTER_SI_FAUX S ; corps ; SAUTER T ; S:
Répéter n fois : corps.      n ; EXIGER_ENTIER_NATUREL ; ÉCRIRE_LOCAL r ;
                             T: r > 0 ? sinon S ; r ← r − 1 ; corps ; SAUTER T ; S:
Pour chaque i de a à b       a → i ; b → fin ; pas (écrit, ou ±1 selon a ≤ b) → pas ;
  par pas de p : corps.      pas = 0 ? ÉCHOUER « Pas nul… » ;
                             T: (pas > 0 ? i ≤ fin : i ≥ fin) sinon S ; corps ;
                             P: i ← i + pas ; SAUTER T ; S:
Pour chaque i de a à b       a → départ ; b → fin ; n → pas ; départ + pas unités → i (vérifie) ;
  par pas de n mois : corps. pas = 0 ? ÉCHOUER ; départ + 0 → i ; 0 → k ;
                             T: (pas > 0 ? i ≤ fin : i ≥ fin) sinon S ; corps ;
                             P: k ← k + pas ; i ← DÉCALER(départ, k) ; SAUTER T ; S:
```

`Sortir de la boucle` saute à `S`, `Passer au tour suivant` à `T` (ou à `P` pour `Pour chaque`). Un `Selon` range son sujet dans une case locale, puis teste chaque cas dans l'ordre et saute à la fin après le premier corps exécuté.

### 3.2 Formules et appels

- Un module réunit le programme (bloc 0) et un bloc par formule. Chaque bloc de formule porte son nom, sa sorte (calcul ou action), son nombre de paramètres et son nombre de cases locales (paramètres compris).
- `APPELER` désigne la formule par son nom, résolu au moment de l'appel dans la table des formules de la machine (§ 5). La machine vérifie que la formule existe, qu'elle est de la sorte attendue et qu'elle reçoit le bon nombre d'arguments ; sinon, erreur d'exécution.
- Méthodes : un bloc de formule peut porter une classe ou une aptitude. Plusieurs blocs partagent alors le même nom, chacun avec une classe ou une aptitude différente. À l'appel, la machine part de la classe réelle du premier argument ; pour chaque classe de la lignée, elle prend la version de la classe, sinon celle d'une de ses aptitudes, sinon elle passe à la classe parente (grammaire, § 13.6 et § 13.7). Deux aptitudes d'une même classe qui fournissent chacune une version sont une erreur d'exécution ; l'analyse l'interdit déjà.
- Chaque appel crée un cadre : ses cases locales, sa position. Un calcul se termine par `RENDRE`, une action par `RETOUR`, qui rend la main à l'appelant. `RETOUR` dans le programme termine l'exécution.
- Au-delà de 1000 cadres imbriqués : « Trop d'appels imbriqués : plus de 1000. »
- Le programme principal a lui aussi des cases locales : compteurs de boucle, bornes, sujets de `Selon`.
- Une variable locale s'adresse par son numéro de case, un nom global par son nom (`LIRE`, `ÉCRIRE`). Un calcul ne contient jamais `LIRE` ni `ÉCRIRE` d'une variable : l'analyse le garantit (grammaire, § 9.4).

- Une phrase `Afficher` à n éléments compile en `AFFICHER n`. Dans la boucle interactive, une expression seule compile en `AFFICHER 1`.
- La création et la modification compilent toutes deux en `ÉCRIRE` : la distinction entre `vaut` et `devient` se vérifie à la compilation (grammaire, § 2.1).
- `est positif`, `est négatif`, `est nul` compilent en une comparaison avec la constante 0 ; `est vrai`, `est faux` en `ÉGAL` avec une constante booléenne ; `n'est pas` ajoute `NON`.
- Les comparaisons d'ordre n'acceptent que deux nombres ou deux dates ; `ÉGAL` et `DIFFÉRENT` acceptent deux valeurs du même type. Sinon : erreur d'exécution.
- `ADDITION` accepte une année et un nombre entier d'années, dans les deux ordres ; `SOUSTRACTION`, une année moins des années (une année) ou deux années (un nombre). Les comparaisons acceptent une année et une année ou un nombre, par valeur ; jamais une date. `LIRE_CHAMP` « année » sur une date empile son année. `INITIALISER_CHAMP` et `ÉCRIRE_CHAMP` convertissent en année un nombre entier de 1 à 9999 rangé dans un champ `(année)`.
- `ADDITION` accepte une date et un nombre entier de jours, dans les deux ordres ; `SOUSTRACTION`, une date moins des jours (une date) ou deux dates (un nombre de jours). Un résultat hors du calendrier est une erreur.
- `SAUTER_SI_FAUX` exige un booléen : « Condition ni vraie ni fausse : la valeur est un nombre. »
- Les instructions de champ désignent la classe et le champ par leur nom, résolu à l'exécution : la machine vérifie que la valeur est un objet et que sa classe a ce champ. `ÉGAL` compare deux objets par identité.
- Typage strict (grammaire, § 16.2) : un champ d'entité ou d'aptitude porte un type. `INITIALISER_CHAMP` et `ÉCRIRE_CHAMP` vérifient la valeur avant de la ranger : texte, nombre, nombre entier, vrai ou faux, date, fichier, image (format reconnu), ou objet de l'entité liée ou d'une entité qui en hérite. Sinon, erreur d'exécution, et rien n'est écrit.
- Valeur absente : `LIRE_CHAMP` d'un champ facultatif sans valeur empile la valeur absente. Les opérations, les comparaisons, `LIRE_CHAMP` et `ÉCRIRE_CHAMP` sur elle, et le choix d'une version de méthode sur elle sont des erreurs d'exécution ; `AFFICHER` écrit `absent`. `INITIALISER_CHAMP` et `ÉCRIRE_CHAMP` ne rangent la valeur absente que dans un champ facultatif.
- Héritage et aptitudes : à l'enregistrement d'une classe, la machine place les champs hérités en tête, puis ceux des aptitudes dans l'ordre d'adoption, puis les champs propres, chacun avec son type. Un champ garde ainsi le même rang dans toute la lignée. La classe parente et les aptitudes doivent être connues (déclarées plus tôt dans le module, ou par un module précédent) ; aucun champ n'est fourni deux fois. Sinon, le module est refusé avant toute exécution.
- `et` et `ou` compilent en sauts (court-circuit). Chaque membre passe par `SAUTER_SI_FAUX`, qui vérifie qu'il s'agit d'un booléen :

```
a et b :  a ; SAUTER_SI_FAUX F ; b ; SAUTER_SI_FAUX F ; CONSTANTE vrai ; SAUTER Fin ; F: CONSTANTE faux ; Fin:
a ou b :  a ; SAUTER_SI_FAUX B ; CONSTANTE vrai ; SAUTER Fin ;
          B: b ; SAUTER_SI_FAUX F ; CONSTANTE vrai ; SAUTER Fin ; F: CONSTANTE faux ; Fin:
Si c, x.  Sinon, y.  :  c ; SAUTER_SI_FAUX S ; x ; SAUTER Fin ; S: y ; Fin:
```

---

### 3.3 Règles (grammaire, § 16.14)

Une règle se compile en calcul sans paramètre, au nom réservé `\x01règle k` (k : son rang dans le projet, fichiers utilisés compris), qui parcourt les objets concernés et exécute `REFUSER` au premier qui viole la condition ; il rend vrai sinon. Le compilateur insère avant chaque validation : `BASE_MODIFIÉE ; SAUTER_SI_FAUX fin`, puis pour chaque règle `RÈGLE_UTILE clé ; SAUTER_SI_FAUX suivante ; APPELER règle k (0 argument, rend) ; SAUTER_SI_FAUX suite ; RÈGLE_FAITE clé`. La clé est l'arbre de la règle décrit en texte (`noeud_decrire`), relevé avant que son calcul soit renommé : une même règle a la même clé d'un module à l'autre, deux règles différentes jamais. Points d'insertion : fin du programme, avant `DEMANDER`, `SAISIR`, `FICHE_ÉCRAN`, `ÉCRAN_OUVRIR`, et, dans l'essai d'un événement, juste avant `FIN_ESSAI`. Aucune section nouvelle du format : une règle voyage comme un calcul.

Règles ciblées : la base retient, pour chaque clé, les entités que la dernière vérification complète a lues, et, pour la transaction en cours, les entités écrites. `RÈGLE_UTILE` empile faux si la règle a déjà été vérifiée et qu'aucune entité qu'elle a lue n'a été écrite depuis : son résultat ne peut pas avoir changé, puisqu'une règle ne lit que la base. Sinon il empile vrai, et la base note ce que la règle lit : chaque requête qu'elle prépare (tables `"e X"` et `"m X.champ"`), et chaque champ qu'elle lit en mémoire sur un objet conservé (`LIRE_CHAMP`). Une entité compte avec ses parents, des deux côtés. Écrire : `CONSERVER`, `ÉCRIRE_CHAMP`, `GAGNER`, `PERDRE` notent la lignée de l'objet ; `SUPPRIMER`, `RÉTABLIR`, une migration et le passage au format 2 comptent pour toutes les entités. Ce qu'une règle a lu ne vaut qu'une fois la transaction validée ; une transaction annulée, ou ramenée à un point de reprise, l'oublie. Au début de chaque transaction, `PRAGMA data_version` dit si un autre programme a écrit : alors tout ce que les règles ont lu est oublié. La première validation d'une exécution vérifie donc toutes les règles (la préparation des entités compte comme une migration) ; un programme console qui ne pose pas de question ne gagne rien, une application à écrans ou à questions gagne à chaque événement qui n'écrit pas ce que ses règles lisent. Mesure du 13 octobre 2026, règle d'équilibre sur 50'000 écritures, en session : ajouter un compte coûtait 1,0 s par transaction, il coûte 0,001 s après la première ; ajouter une écriture coûte 0,5 s, contre 1,0 s (le cache des requêtes), car la règle lit les écritures. Ne revérifier que les objets touchés reste à faire.

## 4. Vérification avant exécution

Un fichier `.grymb` peut venir d'ailleurs. Avant toute exécution, la machine vérifie le bloc entier, en deux passes :

1. Décodage linéaire : chaque code d'instruction existe, son opérande est présent, chaque index de constante, de nom ou de case locale existe, `ÉCHOUER` désigne une constante texte, chaque cible de saut commence une instruction, et la dernière instruction est `RETOUR` (programme, action) ou `RENDRE` (calcul). `RENDRE` n'apparaît que dans un calcul, `RETOUR` jamais dans un calcul.
2. Parcours de tous les chemins d'exécution : la pile ne descend jamais sous zéro, chaque `AFFICHER n` et chaque `APPELER` trouvent leurs valeurs, deux chemins qui se rejoignent arrivent avec la même profondeur de pile, chaque `RETOUR` trouve la pile vide et chaque `RENDRE` exactement une valeur.
3. Pour le module : le bloc 0 est le programme, les autres des formules nommées. Deux blocs de même nom sont deux versions d'une méthode : chacun a une classe différente, et ils ont même sorte et même nombre de paramètres.

Limite connue : un saut vers l'arrière forme une boucle, que la vérification n'interdit pas (les boucles viendront avec `Tant que`). Un fichier fabriqué à la main peut donc tourner sans fin.

Un bloc qui échoue à la vérification ne s'exécute pas : « Fichier .grymb invalide : … ».

---

## 5. Liaison des noms

- Un bloc contient la liste des noms qu'il utilise. `LIRE 2` désigne le troisième nom de cette liste, pas une case mémoire.
- Au chargement, la machine associe chaque nom à une case de sa table globale, en la créant si besoin.
- Les valeurs vivent dans la machine, pas dans le bloc. Charger un nouveau bloc, ou recharger une formule modifiée, conserve donc les valeurs existantes.
- La machine tient une table des formules par nom. Exécuter un module y enregistre ses formules ; une formule du même nom est remplacée. C'est le mécanisme du développement vivant (charte, art. 10) : les appels suivants trouvent la nouvelle version.

---

## 6. Journal d'annulation

- Chaque `ÉCRIRE` range dans le journal le nom et son ancienne valeur (ou l'absence de valeur) ; chaque `ÉCRIRE_CHAMP`, l'objet, le champ et l'ancienne valeur. Les champs d'un objet créé pendant l'exécution n'entrent pas au journal : l'objet disparaît avec elle.
- Si l'exécution échoue (division par zéro, nombre trop grand), la machine rejoue le journal du plus récent au plus ancien, puis le vide. Aucun nom ne garde de valeur écrite pendant l'exécution ratée.
- Si l'exécution réussit, le journal se vide.
- La boucle interactive exécute chaque saisie comme une unité (grammaire, § 3.3).
- En cas d'échec, la table des formules revient aussi à son état d'avant : les formules ajoutées disparaissent, les formules remplacées retrouvent leur version précédente.
- Les cases locales ne passent pas par le journal : elles disparaissent avec leur cadre.
- Seule la première écriture d'un nom au cours d'une exécution entre au journal : c'est la valeur d'avant l'exécution qu'il faut pouvoir rendre. Une boucle qui modifie un nom un million de fois n'occupe qu'une entrée.
- Interruption : un gestionnaire de Ctrl+C lève un drapeau ; la machine le consulte à chaque saut vers l'arrière et à chaque appel, puis échoue avec « Interrompu (Ctrl+C). ». Le journal annule alors l'exécution.
- `DEMANDER` referme l'unité annulable : il écrit les fichiers en attente, valide la base, vide le journal, puis lit la réponse ; la transaction reprend ensuite (`BEGIN IMMEDIATE`). Une erreur postérieure n'annule que depuis la dernière question. Sans lecteur installé (`machine_lecteur`), la question est une erreur d'exécution.
- Sans `Essayer`, une erreur annule toute l'exécution ; une action qui échoue n'écrit donc rien (charte, art. 7).
- Point de reprise (`ESSAYER`, grammaire, § 18) : la machine note le cadre, la profondeur de pile, la marque du journal, les écritures sur le disque déjà prévues, et photographie les cases locales du cadre ; la base ouvre un `SAVEPOINT grym_essai_n` (n : rang de l'essai). Puis l'époque avance : un nom déjà écrit repasse au journal à sa prochaine écriture.
- Une erreur, s'il y a un point de reprise, remonte au plus récent : les cadres plus profonds disparaissent, la pile revient à sa profondeur, le journal est rejoué jusqu'à la marque, les écritures prévues depuis sont retirées, la base fait `ROLLBACK TO` puis `RELEASE`, les cases locales retrouvent leur photographie. Le motif (le message, sans position) est empilé, et l'exécution continue à la cible : le bloc d'échec commence par `ÉCRIRE_LOCAL` dans la case du motif. L'époque avance encore.
- `FIN_ESSAI` fait `RELEASE` ; les entrées du journal restent, pour un échec englobant. Le compilateur émet un `FIN_ESSAI` par essai traversé avant `RENDRE` et avant le saut de `Sortir de la boucle` ou `Passer au tour suivant`. `RETOUR` et `RENDRE` referment aussi les essais du cadre qui se termine.
- `DEMANDER` dans un essai : chaque point de reprise ouvert repart de la question (marques remises à zéro, nouvelle photographie, nouveaux `SAVEPOINT` après `BEGIN IMMEDIATE`). `DEMANDER` fait aussi avancer l'époque.
- `DEMANDER` et `SAISIR` : une ligne faite d'un point seul échoue avec « Saisie annulée. », après avoir repris le verrou de la base et les points de reprise : l'essai qui la rattrape retrouve une transaction ouverte.
- Jamais rattrapées : l'interruption, la fin de l'entrée ou l'absence de lecteur pendant `DEMANDER`, et l'échec d'une opération de transaction (`COMMIT`, `BEGIN`, `SAVEPOINT`, `ROLLBACK TO`, `RELEASE`).
- Racines du ramasse-miettes : s'y ajoutent les photographies des cases locales.

---

## 7. Fichiers

- `LIRE_FICHIER` lit tout le contenu, au plus 1 000 000 000 octets (`SQLITE_MAX_LENGTH`), et reconnaît le format d'image à sa signature : PNG (`89 50 4E 47 0D 0A 1A 0A`), JPEG (`FF D8 FF`), GIF (`GIF87a`, `GIF89a`), WebP (`RIFF`, 4 octets, `WEBP`).
- Un chemin relatif part du dossier donné à la machine (`machine_dossier`) : celui du programme pour `grym lancer`, le dossier courant sinon.
- `LIRE_CHAMP` accepte un fichier : `taille`, `format` (`inconnu` sans format d'image), `nom de fichier`. `ÉCRIRE_CHAMP` le refuse.
- `ENREGISTRER` refuse un chemin déjà existant, ou déjà prévu par l'exécution. À la fin d'une exécution réussie, la machine écrit les fichiers prévus, sans jamais en écraser un ; si une écriture échoue, elle retire celles déjà faites, et l'exécution échoue. Une exécution qui échoue n'écrit rien.

## 8. Base des entités

- `src/base.c` parle à SQLite ; la machine l'ouvre au premier besoin, quand une classe enregistrée est une entité, sur le fichier donné par `machine_base` (celui du programme : `factures.grymd`), ou en mémoire.
- Schéma : une table `"e <entité>"` par entité, avec ses champs propres et ceux de ses aptitudes, en colonnes `"c <champ>"` (plus `"n <champ>"`, le nom d'origine, pour un fichier ou une image). Sa colonne `id` désigne la ligne de la classe parente, ou de `grym_objet` pour une entité sans parent, avec `ON DELETE CASCADE`. Un objet conservé a donc une ligne dans chaque table de sa lignée.
- Chaque colonne de lien a son index, `"l <entité>.<champ>"` : relations inverses, sommes et règles (grammaire, § 16.10, § 16.14) y trouvent leurs objets sans parcourir la table ; une base plus ancienne le reçoit à la préparation de l'entité.
- *(2.08)* Chaque champ nombre unique a un index unique dans la collation des nombres, `"n <entité>.<champ>"` : une recherche `dont le numéro est …`, qui compare en `GRYM_NOMBRE`, y trouve son objet sans parcourir la table, et `1.0` y est un doublon de `1`, ce que la contrainte `UNIQUE` binaire de la colonne laissait passer. Si la base porte déjà de tels doublons, l'index est ordinaire, et l'aperçu des migrations le dit. Ces index partent avant une migration de leur table (SQLite ne retire pas une colonne indexée) et se refont à la préparation ; un index `n` qui n'est plus voulu (champ plus unique, entité renommée) part. Un nombre entier comparé à une valeur (`=`) compare la colonne au texte canonique, que SQLite convertit (« 2.0 » vaut 2, « 2.5 » aucun entier) : l'index de la colonne sert. Conséquence : une base qui a ces index ne s'écrit plus sans la collation `GRYM_NOMBRE`, que seul `grym` déclare ; un outil SQLite extérieur la lit, mais ne la modifie pas.
- Types SQL : texte, nombre (forme canonique, exacte), date (ISO 8601) en `TEXT` ; nombre entier en `INTEGER` ; vrai ou faux en `INTEGER` 0 ou 1 ; fichier et image : le numéro d'une ligne de `grym_fichier` en `INTEGER` (colonne déclarée `BLOB`, comme avant le format 2), le nom d'origine dans `"n <champ>"` ; lien en `INTEGER` qui référence la table de l'entité liée. Tous `NOT NULL` ; `, unique` en `UNIQUE`.
- `grym_objet` distribue les identifiants (`AUTOINCREMENT` : jamais réattribués) et note la classe réelle ; `grym_schema` garde la définition de chaque entité.
- Format de la base (charte, art. 13) : `PRAGMA user_version`, lu à l'ouverture avant toute écriture. `BASE_FORMAT` (`src/base.h`) vaut 2. Plus grand : la base est refusée, intacte. 0 (base neuve, ou d'avant ce numéro) ou 1 : elle reçoit ses colonnes manquantes, puis le format courant. Tout changement de la forme des tables communes (`grym_objet`, `grym_schema`, `grym_fichier`) augmente `BASE_FORMAT` et ajoute sa migration.
- Format 2, fichiers à part : `grym_fichier (id, taille, empreinte, debut, octets)`, une ligne par valeur rangée ; `empreinte` est un FNV-1a de 64 bits du contenu, `debut` ses 16 premiers octets, `octets` en dernier, pour qu'aucune lecture des autres colonnes ne traverse le contenu. Lire un objet ne lit que le numéro, le nom, la taille et le début (le format d'image) : le fichier « resté en base » n'a pas ses octets en mémoire, lus au premier besoin (affichage d'une image, égalité de deux contenus de tailles égales, écriture sur le disque, lecture d'un tableau). Deux valeurs qui désignent la même ligne sont égales sans rien lire. Ranger un fichier resté en base dans un autre champ copie la ligne en SQL. Une ligne appartient à un seul champ d'un seul objet : `ÉCRIRE_CHAMP` efface l'ancienne, la suppression définitive celles de l'objet ; avant, la machine lit les octets de la valeur qui s'en va, qu'une variable peut encore tenir. La corbeille garde tout.
- Un fichier `, unique` se vérifie par le contenu (taille, empreinte, puis octets) après l'écriture, puisque la colonne ne garde que des numéros, tous différents ; même message que pour une autre valeur unique, avec « ce fichier ».
- Passage au format 2 : à l'ouverture, une base plus ancienne dont une table d'entité garde des octets (`typeof` vaut `blob`) est notée ; la première transaction déménage ses fichiers un par un dans `grym_fichier`, puis écrit le format 2 ; `grym_fichier` elle-même se crée dans une transaction. Un essai de migration (`grym migration`) annule la sienne : il dit « Les fichiers conservés (n) quittent les tables de leurs entités pour grym_fichier : la base passe au format 2. » et ne change rien. Mesure du 13 octobre 2026, 200 fiches avec un fichier de 2 Mo : parcourir leurs noms prenait 0,32 s et 390 Mo, il prend moins de 0,01 s et 11 Mo.
- Un objet porte son identifiant en base, 0 s'il n'est pas conservé. `CONSERVER` et `SUPPRIMER` le changent au journal, qui le restaure si l'exécution échoue.
- `ÉCRIRE_CHAMP` sur un objet conservé écrit aussi la colonne en base.
- Recherche : une constante de type 5 décrit la recherche, « entité ␟ mode ␟ champ du tri ␟ décroissant ␟ condition », avec le séparateur U+001F. Mode 0 : liste (boucle), 1 : un seul objet, 2 : nombre ; 3, 4 et 5 : les mêmes, dans la corbeille ; 6 : la somme du champ écrit à la place du champ du tri, 7 : la même, dans la corbeille (grammaire, § 16.4). Mode `g` *(2.13)* : l'existence (grammaire 3.27), vrai ou faux, par `SELECT 1 … LIMIT 1`. La somme se fait en décimal exact, ligne par ligne, jamais par `SUM` de SQLite ; une colonne `NULL` ne compte pas. Toute recherche écarte (modes 0 à 2) ou ne retient (modes 3 à 5) que les objets dont `grym_objet.supprime` est rempli. La condition s'écrit en préfixe : `(I?k)` pour une relation inverse (le lien de l'entité qui peut désigner l'objet `?k`, choisi à l'exécution selon sa classe réelle ; aucun ou plusieurs : erreur), `(e A B)`, `(o A B)`, `(n A)`, `(op [champ] ?k)` (le champ peut être un chemin, `[écriture␜comptabilisation]`, U+001C entre les étapes : une sous-requête par lien) pour `=`, `!`, `<`, `>`, `l` (≤), `g` (≥), et `(P [champ])`, `N`, `0`, `V`, `F` pour les tournures ; `?k` désigne la k-ième valeur dépilée ; *(2.12)* *(2.14)* `(S?k)`, l'objet `?k` lui-même (`g.id = ?k`), conservé et de l'entité cherchée, pour `x est impayée` (grammaire 3.28) ; `(op [champ] [champ2])`, un second champ de l'objet à la place de `?k` (grammaire 3.26), comparé en SQL colonne contre colonne : des nombres dans la collation des nombres (un nombre entier passe en texte), des textes ordonnés dans celle des textes ; une colonne `NULL` rend la comparaison fausse. Un programme qui l'emploie ne se lit pas avec une machine plus ancienne : elle refuse sa recherche (« paramètre attendu »), le format de fichier, lui, ne change pas. La machine traduit en SQL, jointures de la lignée comprises.
- Requêtes préparées : la base garde jusqu'à 512 requêtes compilées, retrouvées par leur texte ; chargement d'un objet, recherche, écriture d'un champ ne compilent leur SQL qu'une fois par base ouverte. Une requête déjà en cours d'emploi se prépare à part et se jette. Mesure du 13 octobre 2026, base de 50'000 écritures et 100'000 lignes : une transaction qui ajoute un compte, règle d'équilibre comprise, passe de 1,19 s à 0,58 s ; parcourir les lignes en lisant un champ, de 1,22 s à 0,75 s (avec le ramassage du § 9).
- Écritures d'un autre programme : quand une attente (question, formulaire, écran) se termine et que `PRAGMA data_version` a changé, les objets conservés déjà lus redeviennent des coquilles et se relisent au prochain accès ; une attente au milieu d'un essai ne les touche pas.
- Collations enregistrées auprès de SQLite : `GRYM_NOMBRE` compare deux nombres canoniques en décimal exact ; `GRYM_TEXTE` compare sans accents ni casse, puis octet par octet.
- Liste : valeur interne, jamais visible du langage, figée au moment de la recherche (identifiants et classes).
- Carte d'identité : identifiant en base → objet en mémoire. Un objet retrouvé est une coquille de sa classe réelle ; `LIRE_CHAMP`, `ÉCRIRE_CHAMP` et `SUPPRIMER` lisent d'abord ses champs. Ses liens deviennent des coquilles à leur tour. Le ramasse-miettes retire de la carte les objets qu'il libère.
- Migrations : à la préparation d'une entité, la machine compare sa définition à celle de `grym_schema`. Colonne nouvelle : `ALTER TABLE … ADD COLUMN`, avec la valeur de départ en `DEFAULT` (un lien ajouté reste sans `NOT NULL` en base, la machine vérifie qu'il est rempli) ; unicité nouvelle : index `"u <entité>.<champ>"` ; nombre entier devenu nombre : colonne recopiée en texte canonique ; colonne retirée d'une table vide : `DROP COLUMN`. Tout autre changement est refusé, avant toute écriture, dans la transaction de l'exécution.
- Corbeille : `grym_objet` a deux colonnes, `supprime` (date ISO) et `supprime_avec` (identifiant de l'objet dont la suppression a entraîné celle-ci). Un nouveau lien vers un objet de la corbeille est refusé. La suppression définitive calcule l'ensemble des objets qui disparaissent avec l'objet, vérifie qu'aucun lien extérieur ne les désigne, puis les efface avec `PRAGMA defer_foreign_keys` ; ceux qui vivent en mémoire cessent d'être conservés (journalisé).
- Champ multiple (grammaire, § 16.13) : bit 3 du champ ; aucune colonne dans la table de l'entité, mais une table de liaison `"m <entité>.<champ>"`, colonnes `a` (l'objet qui porte le champ, `ON DELETE CASCADE`) et `b` (l'objet gagné), clé primaire `(a, b)`, index sur `b`. `GAGNER` écrit `INSERT OR IGNORE`, `PERDRE` écrit `DELETE`. `LIRE_CHAMP`, `ÉCRIRE_CHAMP` et `INITIALISER_CHAMP` le refusent. La suppression définitive compte les liaisons qui désignent l'objet comme les liens simples. Définition dans `grym_schema` : `:multiple`.
- Conditions des champs multiples : `(I?k)` retient aussi un champ multiple de l'entité (`g.id IN (SELECT a … WHERE b = ?)`) ou de l'objet `?k` (`g.id IN (SELECT b … WHERE a = ?)`) ; `(M?k[champ])` désigne le champ multiple nommé de l'objet `?k`, et revient à `(I?k)` si l'objet ne l'a pas ; `(p[champ]?k)` : l'objet examiné a gagné `?k` dans ce champ (`parmi`).
- `machine_annulation` dit, après une exécution ratée, ce qui a été annulé (grammaire, § 3.3).
- Transaction : `BEGIN IMMEDIATE` au début de chaque exécution qui connaît une entité ; à la fin, écritures sur le disque, puis `COMMIT` ; en cas d'échec ou d'interruption, `ROLLBACK`, et les fichiers déjà écrits par cette fin d'exécution sont retirés.
- *(2.19)* Lecture seule, pour la publication (grammaire 3.56, § 24) : `base_ouvrir_lecture` ouvre le fichier avec `SQLITE_OPEN_READONLY` (le système refuse toute écriture ; SQLite ne crée aucun journal pour une lecture). Rien de l'ouverture ordinaire ne se fait : ni restauration en attente, ni clés neuves, ni chiffrement sur place, ni tables communes, ni format écrit. Une base absente, d'un format plus ancien, sans ses tables communes à jour, avec une restauration en attente, ou chiffrée sans son mot de passe est refusée, avec ce qu'il faut faire. La préparation des tables (`base_renommer_entites`, `base_preparer`) est la même qu'au lancement : si elle voudrait écrire (une table, un champ, un renommage, un index), SQLite le refuse, et la machine dit « La base … n'est pas à jour pour ce programme : lance d'abord l'application une fois ». Les transactions y sont des lectures (`BEGIN` sans `IMMEDIATE`, rien n'est réservé) ; chaque fonction qui écrirait (conserver, écrire un champ, gagner, supprimer, rétablir, journal, échéances, mot de passe) rend « La base … est ouverte en lecture seule : la publication n'y écrit rien. ». Aucune copie avant mise à jour, aucun échec d'échéance montré.

## 9. Ramasse-miettes

- Tous les objets sont chaînés dans le tas de la machine. Le ramassage marque ce qui est atteignable depuis les racines, puis libère le reste.
- Racines : les cases globales, la pile, les cases locales de chaque cadre, les anciennes valeurs du journal et les objets qu'il mentionne.
- Le marquage suit les champs avec une pile explicite : une longue chaîne d'objets ne fait pas déborder la pile du C.
- Un ramassage a lieu à la fin de chaque exécution, et pendant l'exécution quand le nombre d'objets créés depuis le dernier dépasse un seuil (10'000, ou le double des objets vivants). Le seuil se vérifie avant `NOUVEAU`, avant l'ouverture d'un écran et avant chaque `ÉLÉMENT` : un parcours de la base, qui crée une coquille par objet retrouvé, ramasse en chemin. Mesure du 13 octobre 2026, 100'000 lignes parcourues en lisant un champ : 22 Mo au plus, au lieu de 105 Mo.
- Les cycles sont libérés comme le reste.

## 10. Positions

Le bloc garde, pour chaque instruction, la ligne et la colonne de la source. Pour une opération, c'est la position de l'opérateur. Une erreur d'exécution s'exprime ainsi comme une erreur de compilation (charte, art. 8) : `facture.grym:7:18 : erreur : Division par zéro.`

---

## 11. Format du fichier `.grymb`

Entiers non signés, poids faible d'abord (petit-boutiste). `u16` : deux octets ; `u32` : quatre octets.

```
en-tête       "GRYM" (4 octets ASCII), version du format : u16 = 62
blocs         nombre : u32, puis pour chacun :
                nom : longueur u32 et octets UTF-8 (vide pour le programme)
                classe du premier paramètre : longueur u32 et octets UTF-8 (vide sauf pour une méthode)
                fichier source : longueur u32 et octets UTF-8 (vide sauf pour une formule déclarée dans un
                  fichier utilisé, grammaire, § 21 : ses erreurs désignent ce fichier)
                sorte : u8 (0 = programme, 1 = calcul, 2 = action)
                paramètres : u16, cases locales : u16
                puis constantes, noms, code et positions :
constantes    nombre : u32, puis pour chacune :
                type : u8 (1 = nombre, 2 = texte, 3 = booléen, 4 = date, 5 = recherche), longueur : u32, octets UTF-8
noms          nombre : u32, puis pour chacun : longueur : u32, octets UTF-8
code          longueur : u32, puis les octets des instructions
positions     nombre : u32, puis pour chacune :
                décalage dans le code : u32, ligne : u32, colonne : u32
classes       nombre : u32, puis pour chacune :
                nom : longueur u32 et octets UTF-8, sorte : u8 (bit 0 féminin, bit 1 aptitude, bit 2 entité),
                classe parente : longueur u32 et octets UTF-8 (vide sans héritage),
                pluriel : longueur u32 et octets UTF-8 (vide sauf pluriel irrégulier),
                nom d'avant : longueur u32 et octets UTF-8 (vide sans renommage ; version 64),
                aptitudes adoptées : nombre u32, puis pour chacune : longueur u32 et octets UTF-8,
                champs : nombre u32, puis pour chacun : nom (longueur u32 et octets UTF-8),
                  type (longueur u32 et octets UTF-8, vide sans type), drapeaux : u8 (bit 0 unique, bit 1 facultatif,
                  bit 2 disparaît avec l'objet désigné, bit 3 multiple),
                  valeur de départ (longueur u32 et octets UTF-8, forme canonique, vide sans valeur),
                  nom d'avant (longueur u32 et octets UTF-8, vide sans renommage ; version 64)
```

- Un nombre s'écrit sous sa forme canonique : chiffres, point décimal, signe `-` éventuel (`12.50`, `-3`). Le texte évite tout format binaire propre à une machine et garde la valeur exacte. Un booléen s'écrit `vrai` ou `faux`, une date en ISO 8601 (`2026-09-21`).
- La version 2 ajoute les instructions 12 à 20 et les constantes booléennes ; la version 3, les modules à plusieurs blocs et les instructions 21 à 26 ; la version 4, les classes et les instructions 27 à 30 ; la version 5, la classe parente ; la version 6, la classe des méthodes ; la version 7, les aptitudes (déclarées parmi les classes, avec leur bit) et les aptitudes adoptées ; la version 8, les constantes date et l'instruction 31 ; la version 9, les instructions 32 et 33 ; la version 10, les entités (bit 2), le pluriel, le type et l'unicité des champs ; la version 11, les instructions 34 et 35 ; la version 12, les constantes de recherche et les instructions 36 à 38 ; la version 13, les valeurs de départ ; la version 14, les champs facultatifs (bit 1) et les instructions 39 et 40 ; la version 15, le bit 2 et les instructions 41 et 42 ; la version 16, le bit 3 et les instructions 43 et 44 ; la version 17, l'instruction 45 ; la version 18, les instructions 46 à 48 ; la version 19, l'instruction 49 ; la version 20, les instructions 50 et 51 ; la version 21, l'instruction 52 ; la version 22, les instructions 53 et 54 ; la version 23, l'instruction 55 ; la version 24, l'instruction 56 ; la version 25, le fichier source de chaque bloc ; la version 26, les instructions 57 à 64 ; la version 27, l'instruction 65 ; la version 28, l'instruction 66 ; la version 29, l'instruction 67 ; la version 30, l'instruction 68 ; la version 31, l'instruction 69 ; la version 32, les instructions 70 et 71 ; la version 33, les modes `8` à `f` des recherches ; la version 34, les valeurs permises d'un champ, écrites dans son type (`texte␞à faire␞fini`, séparées par U+001E) ; la version 35, l'instruction 72 ; la version 36, l'instruction 73 ; la version 37, les instructions 74 et 75 ; la version 38, les noms « formule ␞ classe » d'`APPELER` ; la version 39, les instructions 76 à 80 ; la version 40, les instructions 81 et 82 ; la version 41, les instructions 83 et 84 ; la version 42, les instructions 85 et 86 et les unités 4 (minutes) et 5 (heures) de `DÉCALER` et d'`ÉCART` ; la version 43, les instructions 87 et 88 ; la version 44, l'instruction 89 et les options `m` (plusieurs lignes) et `s` (lecture seule) d'une zone dans la description d'un écran (`Zremarque␞texte␞fm`) ; la version 45, le groupe titré dans la description d'un écran (`GAdresse`, fermé par `F`) et les valeurs permises des zones dans la classe de l'écran (`texte␞actif␞retiré`) ; la version 46, l'image d'un écran dans sa description (`Iplan.png`, lue à l'ouverture) ; la version 47, le bloc en position libre (`P`, fermé par `F`) et la place d'un élément, devant sa lettre (`␝96,16,240,0␝Bvalider` : gauche, haut, largeur, hauteur, en pixels, 0 pour une taille non dite) ; la version 48, l'instruction 90 et l'image calculée dans la description d'un écran (`J`, sans texte) ; la version 49, la place d'un bloc posé dans un bloc libre, devant sa lettre (`␝16,8,320,0␝GAdresse`) ; la version 50, les onglets (`O`) et un onglet (`QIdentité`), fermés par `F`. la version 51, le graphique dans la description d'un écran (`Rb+tâche`, `Rsn…` : barres ou secteurs, somme ou nombre, puis comme une liste). la version 52, le menu (`MMembres`, fermé par `F`). Les fichiers des versions 1 à 51 restent lisibles ; leur `SUPPRIMER` met désormais dans la corbeille.
- Une classe déjà connue de la machine est redéclarée par un nouveau module : la nouvelle déclaration sert aux objets créés ensuite, les objets existants gardent la leur.


---

## 12. Outils

| Commande | Rôle |
|----------|------|
| `grym compiler facture.grym` | produit `facture.grymb` |
| `grym lancer facture.grym` | compile puis exécute |
| `grym lancer facture.grymb` | exécute un bytecode déjà compilé |
| `grym desassembler facture.grymb` | affiche les instructions en clair |

Chaque ligne donne la ligne source (quand elle change), le décalage de l'instruction, puis l'instruction ; les cibles des sauts renvoient aux décalages. Un module à plusieurs blocs affiche le programme, puis chaque formule sous un titre (« Calcul « carré » : 1 paramètre, 1 case locale »).

```
   4  0018  LIRE              0     ; total
      0021  CONSTANTE         3     ; 100
      0024  SUPÉRIEUR
      0025  SAUTER_SI_FAUX    0051
   5  0030  CONSTANTE         4     ; 10
      0033  ÉCRIRE            2     ; rabais
   4  0046  SAUTER            0080
   7  0051  LIRE              0     ; total
```

## 13. Interface d'entrée et de sortie

Tout ce qui touche l'utilisateur passe par une interface (`src/interface.h`), que la console implémente (`src/console.c`) et que le navigateur implémentera (`docs/v2.md`). La machine ne connaît ni le clavier ni l'écran.

- **Affichage** : `AFFICHER` accumule dans une chaîne, que l'interface reçoit à chaque question. La console l'écrit ; une page la montrera au-dessus du formulaire.
- **Effacement** : `EFFACER` appelle l'interface. La console écrit sa séquence si la sortie est un terminal, rien sinon (grammaire, § 4.3).
- **Formulaire** : `DEMANDER`, `SAISIR` et `RESAISIR` décrivent des champs (libellé, type, valeur montrée, champ vidable ou non), et l'interface les remplit. `la réponse à` est un formulaire d'un seul champ.
- **Validation** : l'interface appelle la machine pour chaque réponse. La machine rend « acceptée », « refusée » avec le motif, ou « arrêt ». La console valide champ par champ et relance aussitôt ; une page validera après l'envoi, et redemandera seulement les champs refusés.
- **Issue** : tout répondu, annulé par l'utilisateur, plus rien à lire, ou arrêt demandé par la validation. Annuler se tape `.` en console et sera un bouton dans une page ; vider un champ se tape `-` en console et sera une case à cocher. Ces conventions appartiennent à l'interface, pas à la machine.
- **Discipline des questions** (grammaire, § 17) : avant le formulaire, la machine valide ce qui précède et rend le verrou ; chaque validation qui consulte la base (liens, unicité) reprend le verrou puis le rend ; après le formulaire, le verrou reprend, avec les points de reprise des essais (§ 6).
- **Annonce** : « Tape « . » seul pour annuler. », à la première relance, est une affaire de console.
- **Issue « interrompu »** : un Ctrl+C pendant l'attente arrête l'exécution, que nul essai ne rattrape (§ 6).
- **Interface riche** (docs/v2.md, § 10) : la machine décrit aussi si un champ est facultatif et, pour un lien, les clés des objets conservés en suggestions. L'interface peut rendre les octets d'un fichier au lieu d'un chemin tapé, et afficher une image à sa place dans le fil ; sinon, la machine écrit sa description.
- Deux implémentations : la console (`src/console.c`) et le navigateur (`src/serveur.c`, docs/v2.md, § 9 et § 10).
- `machine_interface` remplace la console ; `machine_lecteur` et `machine_terminal` règlent la console.
- *(2.19)* **La publication** (grammaire 3.56, § 24) : `compilateur_mode_publication(écran)` compile les déclarations (sans les créations de premier niveau), l'apparence des écrans, la marque de la base chiffrée, puis l'ouverture seule de l'écran : `ÉCRAN_FILTRE`, `ÉCRAN_OUVRIR`, ce qu'il relit (listes, titre, textes, images, états), `ÉCRAN_ATTENDRE`, deux `ÉCRIRE_LOCAL` (dans deux locaux réservés du bloc 0), `ÉCRAN_FERMER`. Ni « Quand on ouvre », ni boucle des événements, ni « Quand on ferme », ni vérification des règles. `machine_mode_publication` ouvre la base en lecture seule (§ 8) et refuse à leur ligne, sans rattrapage par un essai, `HASARD`, `MAINTENANT`, `DEMANDER`, `SAISIR`, `RESAISIR`, `CONNEXION`, `ENVOI_DEBUT`, `ENVOI`, `COURRIEL`, `COMMANDE`, `NATIF`, `PORTS`, `PORT_SERIE`, `WSJTX`, `ENREGISTRER`, `EXPORTER`, les trois `SAUVEGARDER`, `RESTAURER`, `CHANGER_MDP_BASE`, `CONSERVER`, `SUPPRIMER`, `SUPPRIMER_DEFINITIVEMENT`, `RETABLIR`, `GAGNER`, `PERDRE` (« … ne se fait pas à la publication »). `AUJOURDHUI` se lit. L'interface (`serveur_interface_publication`) rend l'attente aussitôt, sans événement, après avoir rendu la page fixe de l'écran. `machine_identifiants` donne, après chaque `ecran_lignes` d'une liste d'objets, l'identifiant et l'entité de chaque ligne : un rappel à part de l'`Interface` (`src/interface.h` ne change pas, l'atelier non plus). Aucune instruction nouvelle ; le format du `.grymb` ne change pas.

---

## Journal des révisions

| Version | Date | Changement |
|---------|------|------------|
| 1.0 | 2026-09-21 | Spécification initiale : machine à pile, onze instructions, liaison par nom, journal d'annulation, vérification, format `.grymb` |
| 1.1 | 2026-09-21 | Booléens, six comparaisons, `NON`, sauts (`SAUTER`, `SAUTER_SI_FAUX`, cible sur quatre octets), vérification de tous les chemins, constantes booléennes, format version 2, décalages au désassemblage |
| 1.2 | 2026-09-21 | Formules : modules à plusieurs blocs, `APPELER`, `RENDRE`, `LIRE_LOCAL`, `ÉCRIRE_LOCAL`, cadres d'appel limités à 1000, table des formules par nom avec remplacement et restauration, vérification par sorte de bloc, format version 3 |
| 1.3 | 2026-09-21 | Boucles et Selon : `ÉCHOUER`, `EXIGER_ENTIER_NATUREL`, cases locales du programme principal, schémas de compilation, journal limité à la première écriture de chaque nom, interruption par Ctrl+C |
| 1.4 | 2026-09-21 | Objets : valeur objet, `NOUVEAU`, `INITIALISER_CHAMP`, `LIRE_CHAMP`, `ÉCRIRE_CHAMP`, journal des champs, ramasse-miettes par marquage et balayage, classes dans le module, format version 4 |
| 1.5 | 2026-09-21 | Héritage : classe parente dans le module, champs hérités en tête, format version 5 |
| 1.6 | 2026-09-21 | Méthodes : classe du premier paramètre dans le bloc, choix de la version à l'appel selon la lignée, format version 6 |
| 1.7 | 2026-09-21 | Aptitudes : enregistrées comme des classes marquées, adoptées par les classes ; champs apportés ; choix de version classe, puis aptitudes, puis parent ; format version 7 |
| 1.8 | 2026-09-21 | Dates : valeur date, constante de type 4, `AUJOURD'HUI`, addition et soustraction de dates, comparaisons ; format version 8 |
| 1.9 | 2026-09-21 | Fichiers : valeur fichier partagée, `LIRE_FICHIER`, `ENREGISTRER`, champs des fichiers, écritures différées toutes ou aucune ; format version 9 ; renumérotation des § 7 à 11 |
| 1.10 | 2026-09-21 | Entités : type et unicité des champs, bit d'entité, pluriel ; vérification des types avant toute écriture de champ ; format version 10 |
| 1.11 | 2026-09-21 | Base des entités (§ 8) : schéma, types SQL, identifiants, transaction ; `CONSERVER`, `SUPPRIMER` ; format version 11 ; renumérotation des § 9 à 12 |
| 1.12 | 2026-09-21 | Recherche : constante de type 5, `CHERCHER`, `TAILLE_LISTE`, `ÉLÉMENT`, collations exactes, carte d'identité, chargement à la demande ; format version 12 |
| 1.13 | 2026-09-21 | Migrations de schéma, valeur de départ des champs, format version 13 ; `machine_annulation` |
| 1.14 | 2026-09-22 | Valeur absente, `ABSENT`, `EST_ABSENT`, champs facultatifs (colonnes sans `NOT NULL`, `IS NULL`, absents triés en dernier) ; format version 14 |
| 1.15 | 2026-09-22 | Condition `(I?k)` : relation inverse |
| 1.16 | 2026-09-22 | Corbeille et cascade : `SUPPRIMER` met dans la corbeille, `SUPPRIMER_DÉFINITIVEMENT`, `RÉTABLIR`, modes 3 à 5, bit 2 ; format version 15 |
| 1.17 | 2026-09-22 | Champs multiples : `GAGNER`, `PERDRE`, bit 3 des champs, tables de liaison, conditions `(M?k[champ])` et `(p[champ]?k)`, `(I?k)` étendue ; format version 16 ; `CHERCHER` sans paramètre ne calcule plus d'adresse sur une pile vide |
| 1.18 | 2026-09-22 | Valeur année : calculs, comparaisons, affichage, `LIRE_CHAMP` « année » d'une date, conversion à l'écriture d'un champ `(année)`, colonne `INTEGER` |
| 1.19 | 2026-09-22 | `DEMANDER` : la question valide fichiers, base et journal, puis lit la réponse ; lecteur installé par la machine ; format version 17 |
| 1.20 | 2026-09-22 | Mise en forme : `CADRER`, `AFFICHER_SANS_LIGNE`, `STYLE` ; format version 18 |
| 1.21 | 2026-09-22 | `EFFACER` : séquence ECMA-48, seulement sur un terminal ; `machine_terminal` ; format version 19 |
| 1.22 | 2026-09-22 | En-tête et périmètre remis à jour |
| 1.23 | 2026-09-23 | Reprise après erreur : `ESSAYER`, `FIN_ESSAI`, points de reprise (journal, pile, cadres, cases locales, fichiers, `SAVEPOINT`) ; l'époque avance à chaque question ; format version 20 |
| 1.24 | 2026-09-23 | `SAISIR` : formulaire d'un objet neuf ; format version 21 |
| 1.25 | 2026-09-23 | Annulation d'une question par un point seul, rattrapable |
| 1.26 | 2026-09-23 | `COLLER`, `ÉLIDER` : assembler des textes ; format version 22 |
| 1.27 | 2026-09-24 | `RESAISIR` : modifier par formulaire ; format version 23 |
| 1.28 | 2026-09-24 | § 8 : format de la base (`PRAGMA user_version`) |
| 1.29 | 2026-09-24 | § 13 : interface d'entrée et de sortie (affichage, effacement, formulaires, validation, issues), implémentée par la console |
| 1.30 | 2026-09-24 | § 13 : issue « interrompu », seconde implémentation (navigateur) |
| 1.31 | 2026-09-24 | § 13 : interface riche (champ facultatif, suggestions, fichier reçu, image affichée) |
| 1.32 | 2026-09-24 | `FICHE` ; interface : afficher une fiche ; format version 24 |
| 1.33 | 2026-09-24 | Fichier source de chaque bloc (grammaire, § 21) : une erreur dans une formule d'un fichier utilisé désigne ce fichier ; format version 25 |
| 1.34 | 2026-09-25 | Écrans (grammaire, § 22) : instructions 57 à 62 ; « Ouvrir » se compile en boucle d'événements (ÉCRAN_ATTENDRE, ESSAYER, APPELER des événements), chaque attente valide ce qui précède ; interface : ecran_ouvrir, ecran_lignes, ecran_attendre, ecran_erreur, ecran_fermer ; format version 26 |
| 1.35 | 2026-09-25 | Écrans, A3-b : `ÉCRAN_OBJET` ; un écran est un objet de la classe « écran X » (ses zones, la ligne choisie de chaque liste), racine du ramasse-miettes ; l'attente envoie les valeurs des zones (ecran_valeurs), l'événement rapporte la ligne choisie de chaque liste et le texte d'une zone validée, lu selon son type ; une zone refusée ne déclenche rien |
| 1.36 | 2026-09-25 | Écrans, A3-c : les écrans s'empilent (chacun garde celui qu'il recouvre ; ÉCRAN_FERMER rend la main à celui du dessous ; tous sont racines du ramasse-miettes) ; `FICHE_ÉCRAN` |
| 1.37 | 2026-09-25 | Écrans, A3-d : la description d'un écran porte les blocs (H côte à côte, V l'un sous l'autre, F fin) et les colonnes choisies d'une liste (U+001B, puis écrit U+001D chemin, champs séparés par U+001C) ; l'interface reçoit les blocs comme éléments ; un choix qui ne désigne plus rien ne déclenche aucun événement |
| 1.38 | 2026-09-26 | Apparence des écrans (grammaire, § 22.5) : instruction 65 `APPARENCE` ; interface : ecran_apparence ; format version 27 |
| 1.39 | 2026-09-27 | Instruction 66 `REFUSER` (grammaire, § 18.1) ; format version 28 |
| 1.40 | 2026-09-28 | Recherche : modes 6 et 7, la somme d'un champ (grammaire, § 16.4) |
| 1.41 | 2026-09-28 | Condition de recherche : un champ à travers des liens, `[lien␜…␜champ]` (grammaire, § 16.4) |
| 1.42 | 2026-09-28 | Règles (grammaire, § 16.14) : calculs au nom réservé, appelés avant chaque validation ; instruction 67 `BASE_MODIFIÉE` ; format version 29 |
| 1.43 | 2026-09-28 | Base : un index par colonne de lien |
| 1.44 | 2026-09-29 | Instruction 68 `DÉCALER` (mois, années, semaines, jours ; grammaire, § 14.2) ; boucle « par pas de n mois » recalculée depuis le départ ; format version 30 |
| 1.45 | 2026-10-12 | Instruction 69 `ARRONDIR` (grammaire, § 3.4) ; format version 31 |
| 1.46 | 2026-10-12 | Instructions 70 `CONTIENT` et 71 `CONVERTIR` (grammaire, § 4.5) ; `LIRE_CHAMP` lit la longueur d'un texte ; base : fonction SQL `grym_contient` pour les conditions `dont` ; format version 32 |
| 1.47 | 2026-10-12 | `CHERCHER` : modes `8` à `f` (moyenne, plus grand, plus petit, objet au champ extrême ; grammaire, § 16.4) ; format version 33 |
| 1.48 | 2026-10-12 | Valeurs permises (grammaire, § 16.15) : écrites dans le type du champ (`texte␞a␞b`), découpées au chargement ; vérifiées à chaque écriture, à la saisie (menu complet pour les interfaces riches) et à la préparation de la base ; format version 34 |
| 1.49 | 2026-10-12 | Instruction 72 `RESTE` ; `LIRE_CHAMP` lit la valeur absolue et la partie entière d'un nombre (grammaire, § 3.5) ; format version 35 |
| 1.50 | 2026-10-12 | Instruction 73 `EXPORTER` (grammaire, § 15.4) ; format version 36 |
| 1.51 | 2026-10-12 | Instructions 74 `TABLEAU` et 75 `COLONNE` ; `TAILLE_LISTE` et `ÉLÉMENT` parcourent un tableau lu (grammaire, § 15.5) ; format version 37 |
| 1.52 | 2026-10-12 | `APPELER` : un nom « formule ␞ classe » choisit la version en partant de cette classe, après avoir vérifié que le premier argument en est (grammaire, § 13.8) ; aucune instruction nouvelle ; format version 38, pour qu'un ancien `grym` refuse ce qu'il lirait de travers |
| 1.53 | 2026-10-12 | Ensembles (grammaire, § 13.9) : valeur partagée et comptée, copiée avant modification ; le ramasse-miettes suit les objets qu'ils contiennent ; instructions 76 à 80 ; `TAILLE_LISTE` et `ÉLÉMENT` les parcourent ; format version 39 |
| 1.54 | 2026-10-12 | Instructions 81 `EXEMPLE` et 82 `EXEMPLE_RATÉ` (grammaire, § 9.6) ; format version 40 |
| 1.55 | 2026-10-12 | Instructions 83 `ÉCART` et 84 `HASARD` (grammaire, § 14.6, § 3.6) ; format version 41 |
| 1.56 | 2026-10-12 | Heures (grammaire, § 14.7) : valeur d'heure (minutes depuis minuit), instructions 85 `HEURE` et 86 `MAINTENANT`, unités 4 et 5 de `DÉCALER` et `ÉCART`, cible 7 de `CONVERTIR` ; champ `(heure)` rangé en texte `HH:MM` ; format version 42 |
| 1.57 | 2026-10-13 | § 8 : requêtes préparées gardées par la base, compilées une fois par base ouverte ; format 2 des bases, fichiers dans `grym_fichier`, lus au premier besoin, unicité par le contenu, passage au format 2 dans la première transaction ; § 9 : `ÉLÉMENT` déclenche aussi le ramassage ; § 3.3 : règles ciblées, instructions 87 `RÈGLE_UTILE` et 88 `RÈGLE_FAITE`, format version 43 ; § 8 : objets relus après l'écriture d'un autre programme |
| 1.58 | 2026-10-14 | États des éléments d'écran (grammaire, § 22.6) : instruction 89 `ÉCRAN_ÉTAT` ; interface : `ecran_etats`, et `plusieurs_lignes`, `lecture_seule` dans `ElementEcran` ; format version 44 |
| 1.59 | 2026-10-14 | Écrans (grammaire, § 22.7) : groupe titré (`ELEMENT_GROUPE`, texte : le titre, fermé par `ELEMENT_FIN_DE_BLOC`) ; zone à valeurs permises, ses valeurs dans `choix` ; format version 45 |
| 1.60 | 2026-10-14 | Écrans (grammaire, § 22.8) : `ELEMENT_IMAGE`, et `octets`, `taille`, `format` dans `ElementEcran` ; l'image se lit à l'ouverture de l'écran, relative au dossier du programme ; format version 46 |
| 1.61 | 2026-10-14 | Écrans (grammaire, § 22.9) : `ELEMENT_LIBRE`, et `place`, `gauche`, `haut`, `largeur`, `hauteur` dans `ElementEcran` ; format version 47 |
| 1.62 | 2026-10-14 | Image calculée (grammaire, § 22.8) : instruction 90 `ÉCRAN_IMAGE`, `calculee` dans `ElementEcran`, rappel `ecran_image` ; format version 48 |
| 1.63 | 2026-10-14 | Écrans (grammaire, § 22.9, 1.81) : un bloc placé porte sa place dans `ElementEcran` (`place`, `gauche`, `haut`, `largeur`, `hauteur`) ; format version 49 |
| 1.64 | 2026-10-14 | Écrans (grammaire, § 22.10) : `ELEMENT_ONGLETS`, `ELEMENT_ONGLET` (texte : le titre) ; format version 50 |
| 1.65 | 2026-10-15 | Écrans (grammaire, § 22.11) : `ELEMENT_GRAPHIQUE`, `graphique` dans `ElementEcran` ; la machine regroupe les lignes et envoie libellé et valeur par groupe ; format version 51 |
| 1.66 | 2026-10-15 | Écrans (grammaire, § 22.12) : `ELEMENT_MENU` ; format version 52 |
| 1.67 | 2026-10-16 | Écrans : `multiple` dans `ElementEcran` (lettre `p` des options d'une zone) ; une recherche « parmi » sur un objet en mémoire (un écran) lit la liste de son champ au lieu de la base ; l'événement et ecran_valeurs portent les clés cochées, séparées par U+001E |
| 1.68 | 2026-10-16 | Écrans : la taille du titre, `␝g` ou `␝p` après le titre dans la description, et l'appel facultatif `ecran_taille_titre` juste avant `ecran_ouvrir` ; format version 53 |
| 1.69 | 2026-10-16 | Écrans : l'indication d'une zone, après `␝` à la fin de sa description, hors des lettres des options ; `indication` dans `ElementEcran` ; format version 54 |
| 1.70 | 2026-10-16 | Écrans : les bornes d'une zone, `␜ min ␛ max` entre les lettres des options et l'indication ; `borne_min`, `borne_max` dans `ElementEcran` ; la machine refuse une saisie hors bornes |
| 1.71 | 2026-10-16 | Types : `courriel`, `téléphone`, `adresse web`, rangés et comparés comme des textes (`types.h`), leur forme vérifiée à l'affectation |
| 1.72 | 2026-10-16 | Écrans : l'unité d'une zone, `␚<CHF` ou `␚>%` ; les morceaux d'une description de zone (bornes, unité, indication) lus par une seule fonction ; l'unité tapée avec la valeur est ôtée ; format version 55 |
| 1.73 | 2026-10-16 | Instruction `ÉCRAN_EXIGER` (constante : les zones qu'un événement lit), émise en tête de chaque événement ; appel facultatif `ecran_erreurs_zones` (un message par zone en faute), aussi pour une saisie refusée ; format version 56 |
| 1.74 | 2026-10-16 | Les couleurs des valeurs permises, `␝vr` après les valeurs dans le type d'un champ, une lettre par valeur ; `couleurs` dans `ClasseVM` ; une cellule de liste « ␝ lettre texte » est une étiquette ; format version 57 |
| 1.75 | 2026-10-16 | Instruction `CORRESPOND` ; un champ `(mot de passe)` se range en empreinte à l'écriture (`src/empreinte.c`) et ne se lit que juste avant `CORRESPOND` ; format version 58 |
| 1.76 | 2026-10-16 | `ÉCART` 6 : jours ouvrables ; `CONVERTIR` 8 : en toutes lettres ; une date a les champs `mois`, `jour`, `jour de la semaine` ; graphique : la période dans la deuxième lettre (`b s` sans, `c t` mois, `d u` semaine, `e v` année) ; format version 59 |
| 1.77 | 2026-10-16 | `EXPORTER` : « entité ␛ colonnes [␚ titre] [␙ totaux] », le format par l'extension ; appel facultatif `rendre_pdf` ; `machine_dossier_ecriture` ; format version 60 |
| 1.78 | 2026-10-16 | Type `son` (`types.h`, `type_fichier`) ; sa signature lue dans les octets à l'affectation ; `afficher_image` et la fiche reçoivent aussi le format d'un son ; format version 61 |
| 1.79 | 2026-10-17 | Type d'un champ transcrit : `texte␜mémo` ; appel facultatif `transcrire`, appelé après l'écriture d'un son, le texte écrit et conservé avec lui ; `machine_transcripteur` ; format version 62 |
| 1.80 | 2026-10-18 | Interface : `valeur_depuis`, `etiquette`, `lien` dans `ElementEcran` (les textes d'une fiche déduite), `etiquette` et `lien` dans `LigneFiche` ; `LIEN_COURRIEL`, `LIEN_WEB`. Rien ne change dans le bytecode : format version 62 |
| 1.81 | 2026-10-18 | Interface : dans une fiche déduite, le texte d'une image ou d'un son porte ses `octets`, `taille`, `format` (comme `ELEMENT_IMAGE`) ; format version 62 inchangé |
| 1.82 | 2026-10-19 | Instruction `SIGLES` (93), en tête du bloc principal quand le programme a des sigles (grammaire 2.21, § 2.4) ; `ÉCRAN_ERREUR` annule un « Fermer l'écran. » demandé par l'événement raté ; format version 63 |
| 1.83 | 2026-10-19 | Un programme qui a des règles porte une action de plus, `\x01règles` (`NOM_REGLES`, `src/bytecode.h`), sans paramètre : les vérifications de la fin d'un événement. La machine l'exécute dans l'exécution en cours (`imbrique`) quand une fiche déduite a écrit (« Modifier », « Nouvelle … ») : ni transaction, ni écrans, ni essais, ni journal, ni ramasse-miettes ne bougent ; refusée, la saisie s'annule (`base_annuler`, journal). Format version 63 inchangé : c'est une formule comme une autre |
| 1.84 | 2026-10-19 | Une classe porte son nom d'avant (chaîne après le pluriel, vide sans renommage) et chaque champ le sien (chaîne après la valeur de départ) : grammaire 2.23, § 16.7. `base_renommer_entites` passe avant toute migration ; `migrer` renomme les champs d'abord. Format version 64 |
| 1.85 | 2026-10-19 | Instruction `ÉCRAN_TEXTE` (94) ; interface : `ecran_texte`, en dernier champ ; format version 65 |
| 1.86 | 2026-10-19 | Instruction `DOCUMENT` (95) ; interface : `montrer_document`, en dernier champ ; format version 66 |
| 1.87 | 2026-10-19 | `DOCUMENT` 2 : montrer un fichier ; `montrer_document` reçoit le nom du fichier |
| 1.88 | 2026-10-20 | Instruction `CODE_QR` (96) ; `CONVERTIR` 9 : le format technique ; format version 67 |
| 1.89 | 2026-10-20 | Instruction `SAUVEGARDER` (97) ; `CONVERTIR` 10 : en IBAN ; `ÉCRAN_TEXTE` vérifie la section paiement, `CODE_QR` 1 son texte (`qr_suisse_verifier`) ; format version 68 |
| 1.90 | 2026-10-20 | Instructions `SAUVEGARDER_COFFRE` (98) et `RESTAURER` (99) ; `base_ouvrir` applique une restauration en attente ; format version 69 |
| 1.91 | 2026-10-20 | `ÉCRAN_TEXTE` 0xFFFF : le titre calculé de l'écran, passé à `ecran_texte` avec l'élément (size_t)−1 ; `APPARENCE` lit le format d'un logo pris en base (grammaire 2.33) |
| 1.92 | 2026-10-21 | Instruction `CHANGER_MDP_BASE` (100) ; la marque « base chiffrée » du module (`base_chiffree`), un octet à la fin du fichier (bit 1) ; `machine_mot_de_passe_base`, `machine_demande_mot_de_passe` ; `base_ouvrir_chiffree` ; `SAUVEGARDER` d'une base chiffrée : un coffre de format 2 ; format version 70 (grammaire 2.37) |
| 1.93 | 2026-11-06 | Instructions `LISTE` (126) et `RANG` (127) (grammaire 2.89, § 13.10) ; une `Liste` porte `doublons` : une liste garde ses doublons, `GAGNER` l'ajoute toujours à la fin ; l'égalité de deux listes suit l'ordre ; `ÉGAL` entre deux ensembles ne lit plus un texte absent ; format inchangé (71) |
| 1.94 | 2026-11-06 | Instruction `EXTRAIRE` (128) (grammaire 2.90, § 4.6) ; les caractères se comptent en UTF-8, un par caractère, comme `la longueur de` |
| 1.95 | 2026-11-06 | Type de valeur `table` (`V_TABLE`, § 2) : la liste d'un ensemble, clé, valeur, clé, valeur… ; instructions `TABLE` (129), `TABLE_LIRE` (130), `TABLE_ECRIRE` (131), `TABLE_LISTE` (132) (grammaire 2.91, § 13.11) ; le nom de la table, empilé par le compilateur, ne sert qu'aux messages |
| 1.96 | 2026-11-06 | Instructions `SORTE_ÉCHEC` (133) et `RELANCER` (134) (grammaire 2.92, § 18.2) ; un `Essayer` range le motif, puis la sorte, chacun dans sa case ; chaque bloc `En cas d'échec de …` compare la sorte, le premier qui convient s'exécute ; sans bloc qui convienne, `RELANCER` |
| 1.97 | 2026-11-06 | Instruction `COURRIEL` (135) ; fonction d'interface `courriel` (`src/interface.h`), dans l'atelier par `src/atelier/courriel.cpp` (SMTP sur TLS implicite, Qt Network) |
| 1.98 | 2026-11-06 | Instruction `MATH` (136) ; `dec_racine` dans `src/decimal.c` : Newton puis un ajustement par carrés exacts, comparée à Python sur 5 000 tirages |
| 1.99 | 2026-11-06 | Instruction `TRIER` (137) ; `base_comparer_textes` (`src/base.h`), la collation `GRYM_TEXTE` ouverte à la machine |
| 2.00 | 2026-11-06 | `TRIER` forme 4 : par des clés (grammaire 2.97, trier par un calcul) |
| 2.01 | 2026-11-06 | Instruction `PERMIS` (138) : la vérification d'une variable d'un type nommé, à chaque écriture |
| 2.02 | 2026-11-06 | `PERMIS` vérifie aussi un type simple (grammaire 3.00, annotations) |
| 2.03 | 2026-11-06 | Instructions `LIGNES` (139) et `JSON` (140) |
| 2.04 | 2026-11-06 | Instruction `MINUTERIE` (141) ; événement `EVENEMENT_MINUTERIE`, code 30001 |
| 2.05 | 2026-11-06 | Instruction `COMMANDE` (142) ; fonction d'interface `commande` |
| 2.06 | 2026-11-06 | Instruction `VÉRIFIER` (143) ; le mode scénario du compilateur |
| 2.07 | 2026-11-07 | Instruction `NATIF` (146) ; les bibliothèques natives chargées par le système (`src/natif.c`) |
| 2.08 | 2026-11-07 | Index `"n <entité>.<champ>"` des nombres uniques, en collation des nombres ; un nombre entier cherché par égalité passe par l'index de sa colonne |
| 2.09 | 2026-11-08 | Instructions `CONNEXION` (147) et `CONNECTÉ` (148) ; la marque « connexion » du module (bit 2 de l'octet des marques) ; format version 72 (grammaire 3.17) |
| 2.10 | 2026-11-08 | Instruction `POSTES` (149) (grammaire 3.18) |
| 2.11 | 2026-11-12 | `SORTE_ÉCHEC` : la sorte vient de l'instruction, sinon du motif qui l'a reçue à sa naissance, sinon `autre` ; la table `SORTES` est retirée (grammaire 3.24). Ni instruction ni format changés |
| 2.12 | 2026-11-12 | Recherche : `(op [champ] [champ2])`, deux champs de l'objet comparés (grammaire 3.26) |
| 2.13 | 2026-11-12 | Recherche de mode `g` : l'existence, vrai ou faux (grammaire 3.27) |
| 2.14 | 2026-11-12 | Recherche : `(S?k)`, l'objet lui-même (grammaire 3.28, adjectifs définis) |
| 2.15 | 2026-11-28 | `RANG` 3, 4, 5 : les tranches d'une liste (grammaire 3.48) ; `CADRER` écrit des croisillons pour un nombre trop large (3.45) |
| 2.16 | 2026-11-28 | Instruction `PREVUE` (151) ; l'action d'une échéance, `\x01échéance` suivi de sa clé, compilée et jamais appelée (grammaire 3.50) |
| 2.17 | 2026-11-28 | Instruction `ECHEANCE` (152) ; `GESTE` 11 (attendre), 12 (rallumer), 13 (voir l'échec), 14 (la date et l'heure du scénario) ; `PREVUE` dit l'occurrence jouée (grammaire 3.52) |
| 2.18 | 2026-11-28 | Instruction `ARRIVE` (153) ; `ECHEANCE` 6 (déposé), et les formes 3 et 5 pour une arrivée ; `GESTE` 15 (« On dépose le fichier … ») (grammaire 3.54). Un bytecode qui les emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas |
| 2.19 | 2026-11-28 | La publication (grammaire 3.56) : la base en lecture seule (§ 8), `compilateur_mode_publication`, `machine_mode_publication` et ses refus, `machine_identifiants` (§ 13). Aucune instruction nouvelle, `src/interface.h` inchangé |
| 2.20 | 2026-12-01 | Instructions `COURRIEL_REÇU` (154) et `MESSAGERIE` (155) ; `ECHEANCE` 5 prend la marque d'un courriel reçu ; le mode messagerie du compilateur ; `src/interface.h` : `relever` et `relever_message` (grammaire 3.65). Un bytecode qui les emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas. `COURRIEL` lit les champs d'une messagerie tout juste retrouvée dans la base (correctif) |
| 2.21 | 2026-12-01 | Annuler un geste (grammaire 3.67, § 22.30). Aucune instruction nouvelle ni format nouveau : la description d'un écran (`ÉCRAN_OUVRIR`) porte « ␝a » après son titre quand il permet d'annuler ; une machine plus ancienne l'ignore. `ÉCRAN_ATTENDRE` clôt le geste de l'écran après la validation, puis ouvre le suivant à l'événement reçu (une minuterie n'en est pas un). `src/interface.h` : `EVENEMENT_ANNULER`, `EVENEMENT_REFAIRE`, et `ecran_annulation(annuler, refaire)` avant chaque attente (-1 : l'écran ne le permet pas). `src/base.h` : `base_geste_commencer`, `_clore`, `_abandonner`, `_appliquer`, sur l'extension « session » de SQLite ; un geste se rejoue table par table, de la plus dépendante à la moins dépendante, et rien n'est fait si la base a changé d'une ligne de plus que le relevé. Un objet déjà lu se relit après un geste défait, sans conflit (§ 8) |
| 2.22 | 2026-12-01 | Le type `(vidéo)` (grammaire 3.68, § 15.11). Aucune valeur nouvelle, aucune instruction nouvelle : une vidéo est un texte, son chemin (`type_textuel`, `src/types.h`). `LIRE_CHAMP` sur un texte rend les parties d'une vidéo (`durée`, `largeur`, `hauteur`, `cadence`, `taille`, `format`, `nom de fichier`), lues dans l'en-tête du fichier par `src/video.c`, ou absent ; l'écriture d'un champ ou d'une zone `(vidéo)` refuse un fichier présent qui n'est pas une vidéo |
| 2.23 | 2026-12-01 | La ligne de temps (grammaire 3.69, § 22.31). Aucune instruction nouvelle. La description d'un écran porte « ␕t » sur une liste en ligne de temps (`ElementEcran.ligne_de_temps`, `src/interface.h`). `EVENEMENT_DEPLACEMENT` y porte « piste\|début » ; nouvel `EVENEMENT_RETAILLE`, « début\|durée » ; la machine range ces entiers dans `piste d'arrivée`, `début d'arrivée`, `durée d'arrivée` de l'écran, puis appelle l'événement (codes 10001 + k et 40001 + k). `GESTE` 18 (déplacer) et 19 (retailler) dépilent l'objet et deux entiers |
| 2.24 | 2026-12-02 | `CONVERTIR` 16 et 17 : un texte ou un fichier en JSON lu en table ou en liste (grammaire 3.70, § 13.11 bis), en profondeur. Aucune instruction nouvelle ni format nouveau |
| 2.25 | 2026-12-03 | Instruction `COPIER` (156) ; `src/interface.h` : `copier` (grammaire 3.73). Un bytecode qui l'emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas. L'en-tête de ce document disait encore 2.23 : remis à jour |
| 2.26 | 2026-12-03 | `src/interface.h` : `ecran_son` (atelier 1.32). `ÉCRAN_ATTENDRE`, après `ecran_valeurs`, donne à l'interface les octets du fichier de chaque zone (son) qui a changé depuis l'attente d'avant (un autre fichier, ou sa taille), lus dans la base au besoin ; absent : un appel sans octets. Un fichier inchangé n'est pas redonné. Aucune instruction nouvelle ni format nouveau ; une interface sans ce rappel (la console, le serveur) n'en reçoit rien |
| 2.27 | 2026-12-04 | Instruction `PRESSE_PAPIERS` (157) ; `COPIER`, dans un scénario, garde le texte donné (grammaire 3.75). Un bytecode qui l'emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas. L'en-tête de ce document garde le plus haut numéro publié |
| 2.28 | 2026-12-03 | L'aperçu (grammaire 3.76) : la description d'une liste d'écran reçoit le drapeau « ␕ p », suivi du nom de la zone de la tête ; `src/interface.h` : `ElementEcran` reçoit `apercu` et `tete` (le rang de cette zone). Une liste aperçu ne pose pas « … choisi ». Aucune instruction nouvelle ; le format du bytecode ne change pas. Le numéro 2.27 appartient à une autre session |
| 2.31 | 2026-12-03 | Scénarios : « On choisit un plan dans l'écran X » ne s'adresse plus à l'aperçu, qui montre les mêmes objets que la ligne de temps et peut désormais la précéder (grammaire 3.82) ; sans cela le choix se perdait. Aucune instruction nouvelle ; le format du bytecode ne change pas. Les numéros 2.29 et 2.30 appartiennent aux autres sessions |
| 2.34 | 2026-12-03 | `APPARENCE` : le drapeau 0x400, « Les écrans sont sombres. » (grammaire 3.85) ; `ecran_theme` reçoit alors 2 dans `clair_impose` (1 : clair imposé par un fond ; 0 : le système). La phrase seule émet `APPARENCE` avec quatre absents ; jointe à « Les écrans ont … », elle n'ajoute que le drapeau. Un grym plus ancien ignore le drapeau : ses écrans suivent le système. Aucune instruction nouvelle. Les numéros 2.32 et 2.33 appartiennent aux autres sessions |
| 2.37 | 2026-12-03 | `APPARENCE` avec le drapeau 0x400 (« Les écrans sont sombres. ») : les jetons d'une couleur libre se calculent sans la mesure sur le fond clair (`teinte_theme_mode`, grammaire 3.88) ; l'accent sombre est la couleur telle quelle si elle se lit sur le fond sombre, éclaircie sinon. Aucune instruction nouvelle, aucun format changé. Les numéros 2.35 et 2.36 appartiennent aux autres sessions. Essai : `tests/test_machine.c` |
| 2.40 | 2026-12-03 | La description d'un écran : une liste en ligne de temps dont les pistes sont nommées (grammaire 3.91) porte « ␕ tn » au lieu de « ␕ t » ; sa dernière colonne est le nom de la piste, et l'élément passé à l'interface a `ligne_de_temps` à 2. Une machine plus ancienne lit « ␕ tn » comme « ␕ t » et montre le nom comme une colonne de plus. Aucune instruction nouvelle. Les numéros 2.38 et 2.39 appartiennent aux autres sessions. Essais : `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 2.43 | 2026-12-03 | Le raccourci d'un bouton (« ␗ N », 2.68) peut être une touche seule (grammaire 3.94) : « , », « ; », « . », ou 0x7F pour Suppr ; l'interface la reçoit telle quelle dans `raccourci`, une lettre ou un chiffre restant Ctrl+lettre. Aucune instruction nouvelle. Les numéros 2.41 et 2.42 appartiennent aux autres sessions. Essais : `tests/test_atelier.cpp` |
| 2.46 | 2026-12-03 | La description d'un écran : « ␕ tc » et « ␕ tnc », une ligne de temps dont la toute dernière colonne colore les objets (grammaire 3.97). `ligne_de_temps` devient une somme de drapeaux : 1, plus 2 pour les pistes nommées (2.40 passait 2, jamais publié seul), plus 4 pour les couleurs. Aucune instruction nouvelle. Les numéros 2.44 et 2.45 appartiennent aux autres sessions. Essais : `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 2.49 | 2026-12-04 | La description d'un bouton : « ␖ S » (0x16 puis la lettre), sa touche seule (grammaire 3.103), après « ␗ N » ; `ElementEcran.touche` la porte à l'interface. Aucune instruction nouvelle |
| 2.52 | 2026-12-04 | La description d'une ligne de temps : « ␕ tnc ␖ Couper », le bouton que clique l'onglet de sa tête (grammaire 3.106) ; la machine le relie à son élément, porté par `ElementEcran.tete` (−1 sans coupe). Aucune instruction nouvelle |
| 2.55 | 2026-12-04 | La description d'un écran : « ␕ s », une liste qui porte les pistes de la ligne de temps qui la précède (grammaire 3.109) : le rang, puis le nom ; `ElementEcran.support`. L'analyseur l'ajoute à l'écran après sa ligne de temps ; c'est une liste comme une autre pour la machine. Aucune instruction nouvelle |
| 2.58 | 2026-12-05 | La description d'un bouton : « ␔ dépôt de fichiers » (0x14 puis le nom de la zone), en dernier : la zone qui reçoit les fichiers qu'il fait choisir (grammaire 3.112) ; la machine la relie à son élément, porté par `ElementEcran.tete` (−1 pour un bouton ordinaire). Aucune instruction nouvelle |
| 2.61 | 2026-12-05 | Instructions `ENREGISTRER_ICI` (158) et `FICHIER_EXISTE` (159) (grammaire 3.115) ; un bytecode qui les emploie est refusé par un grym plus ancien. `LIRE_CHAMP` sur un fichier connaît « durée » : le WAV lu par la machine, les autres formats par `Interface.duree_son`, dernier champ de l'interface, NULL en console et dans le navigateur. Un geste « choisir » dont la valeur est un fichier porte ses octets à l'écran simulé. La description d'un aperçu : « ␖ prise de voix » après le nom de sa tête, la zone (son) de sa voix ; `ElementEcran.voix`, 1 + l'élément de la zone, 0 sans voix. |
| 2.64 | 2026-12-05 | La description d'un bouton : la lettre « b » parmi ses options, quand le programme dit « Les boutons se déplacent. » (grammaire 3.118) ; `ElementEcran.mobile`. Aucune instruction : la phrase, un `P_APPARENCE` de forme 2, ne compile rien. |
| 2.67 | 2026-12-06 | Les poignées de fondu d'une ligne de temps (grammaire 3.124, § 22.31). Aucune instruction nouvelle ni format nouveau. La description d'une liste en ligne de temps porte, après « ␕t », « n » et « c », la lettre « f » (les deux dernières colonnes sont le fondu d'entrée et le fondu de sortie de chaque objet, en images) ou « ff » (les quatre dernières : deux paires, la seconde pour l'objet qui n'a rien dans la première) ; `ElementEcran.ligne_de_temps` y gagne les drapeaux 8 et 16 (`src/interface.h`). Nouvelle sorte d'événement, `EVENEMENT_FONDU`, la dernière de `SorteEvenement` : l'élément, la ligne, et le texte « entrée\|sortie », deux entiers ; la machine les range dans `fondu d'entrée d'arrivée` et `fondu de sortie d'arrivée` de l'écran, puis appelle « Quand on fond » (code 50001 + k), dans une transaction, annulable comme un déplacement. Sans les drapeaux, ou sans l'événement, rien ne s'exécute. `GESTE` 20 (« On fond … ») dépile l'objet et deux entiers ; l'écran simulé refuse une ligne de temps sans fondus. Une interface qui ne dessine pas la ligne de temps (console, navigateur) montre ces colonnes comme les autres. Essai : `tests/fondus-ligne-de-temps` (32). |
| 2.68 | 2026-12-06 | Instructions `LANGUES` (160) et `PASSER_LANGUE` (161) (grammaire 3.128, § 26) ; la machine garde la langue de session (`langue_session`, le français sans `LANGUES`) et les langues de l'application ; `GRYM_LANGUE`, lue à `LANGUES` (`grym servir --langue` la pose) ; « en toutes lettres » (`CONVERTIR` 8) écrit la date dans la langue de session ; `AFFICHER` d'une valeur nue écrit `vrai`, `faux` et absent dans cette langue ; `Interface.langue` (nouveau rappel, en dernier champ, NULL par défaut) dit le code de la langue au serveur, pour l'attribut `lang` de ses pages. Un bytecode qui les emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas. Un programme sans « L'application parle … » n'en reçoit aucune et compile à l'identique. Les numéros 2.65 à 2.67 appartiennent aux autres sessions |
| 2.73 | 2026-12-06 | Instruction `CATALOGUE` (162), émise juste après `LANGUES` quand le programme a des traductions (grammaire 3.133, § 26.1) : sa constante range le catalogue, `clé␟fr␟de␟it␟en` par texte, ␞ entre deux textes. La machine le retient et traduit : `TRADUIRE` (163), émise après la constante d'un texte entre guillemets d'`AFFICHER`, `REFUSER`, `SIGNALER` et des morceaux d'un texte calculé d'écran, et `ÉCRAN_OUVRIR`, qui traduit juste après la lecture de l'écran son titre, le texte de ses boutons, textes fixes, onglets, groupes et menus, les indications, les unités et les confirmations (question et mot à taper). L'identité d'un élément reste son rang ; le texte français d'un élément traduit passe à l'interface par `ElementEcran.source` (nouveau, dernier champ ; NULL sinon) et la fonction `element_nom` : les gestes d'un scénario (`GESTE`), `clic=` et `confirme=` du serveur, Échap et le rangement des boutons dans l'atelier cherchent un bouton par ce nom. `ÉCRAN_TEXTE` remet `source` à NULL. Le titre français de l'écran ouvert se lit par `machine_ecran_titre_source` (`src/vm.h`) : l'atelier en fait la clé du rangement des boutons (3.118), la même dans toutes les langues. Un bytecode qui l'emploie est refusé par un grym plus ancien (instruction inconnue) ; le format du `.grymb` ne change pas. Un programme sans traduction n'en reçoit aucune et compile à l'identique. La lecture d'un tableau (§ 15.5) passe par `csv_lignes` (`src/texte.c`), partagée avec le compilateur ; ce qu'elle rend ne change pas. Les numéros 2.69 à 2.72 appartiennent aux autres sessions |
| 2.76 | 2026-12-06 | Le dessin des plans d'une ligne de temps (grammaire 3.136, § 22.31). Aucune instruction nouvelle ni format nouveau. La description d'une liste en ligne de temps porte, après « f » ou « ff », la lettre « d » : les trois dernières colonnes sont le chemin, l'entrée et la vitesse de chaque objet ; l'interface le reçoit dans `ligne_de_temps` (32). Les numéros 2.72 à 2.75 appartiennent aux autres sessions. |
| 2.81 | 2026-12-06 | Le curseur d'une zone (grammaire 3.141, § 22.6). Aucune instruction nouvelle ni format nouveau. La description d'une zone porte la lettre « g » parmi ses options, et son pas dans le morceau des bornes : `␜ min ␛ max ␓ pas` ; `curseur` et `pas` dans `ElementEcran` (le pas en forme canonique, NULL sans lui). Les numéros 2.77 à 2.80 appartiennent aux autres sessions. |
| 2.86 | 2026-12-07 | La touche d'arrivée (grammaire 3.146, § 22.31) : l'événement d'un déplacement (« piste|début ») et d'une retaille (« début|durée ») peut porter un troisième morceau, « |Ctrl+Maj+Alt », que la machine écrit dans `touche d'arrivée` de l'écran ; sans lui, « ». Un écran qui échoue à s'ouvrir se referme avec l'essai qu'il fait échouer : l'essai retient le numéro de l'écran du dessus (`Essai.ecran`), et la reprise ferme ceux ouverts depuis (l'interface en est prévenue, un document non). Avant, une valeur illisible à la première relecture d'un écran (une formule qui échoue) laissait l'écran au sommet : l'écran d'où l'on venait relisait ses listes sur l'objet de l'autre (« Un écran de la source n'a pas de champ « projet ». »), et ses gestes partaient au mauvais écran. Aucune instruction nouvelle ni format changé. Essai : `tests/ecran-rate` |
| 2.91 | 2026-12-07 | Les images clés d'une ligne de temps (grammaire 3.151, § 22.31). Aucune instruction nouvelle. La description d'une ligne de temps porte la lettre « k » (« ␕ tdk ») : sa dernière colonne est le texte des images clés de chaque objet, et la ligne de temps reçoit le drapeau 64 (`interface.h`). L'événement `EVENEMENT_CLE` (« départ|arrivée », deux entiers) écrit `image clé de départ` et `image clé d'arrivée` dans l'objet de l'écran, et appelle le code 60001 + rang de la liste, que le compilateur aiguille vers `Quand on déplace une image clé d'un plan`. Le geste de scénario de forme 21 (« On déplace X de l'image clé D à l'image clé A ») : l'objet et deux entiers, comme celui des fondus. Les sauts d'une boucle d'écran ont la place de six événements par élément (trois ne suffisaient plus à une ligne de temps qui les dit tous). Essai : `tests/cles-ligne-de-temps` |
