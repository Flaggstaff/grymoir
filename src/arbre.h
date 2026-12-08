/* GrymoiR : arbre syntaxique, v0.1
 * Spécification : docs/grammaire.md (révision 1.37), § 6.
 * Chaque nœud garde sa position dans la source (debut, fin), pour les
 * messages d'erreur et, en v0.2, pour la traduction sans perte.
 */
#ifndef GRYM_ARBRE_H
#define GRYM_ARBRE_H

#include <stddef.h>

#include "langues.h"

/* N_NOM d'un champ d'entité : « , abandonné » (2.49), un bit de entier */
#define ABANDONNE (1 << 20)

typedef enum {
    /* expressions */
    N_NOMBRE,        /* texte : valeur canonique « 12.50 » ; forme 1 : écrit avec un séparateur de milliers */
    N_NOM,           /* texte : clé du nom « prix unitaire » ; article : voir ci-dessous */
    N_NEGATION,      /* enfants[0] */
    N_OPERATION,     /* op, enfants[0], enfants[1] */
    N_GROUPE,        /* parenthèses conservées pour la traduction : enfants[0] */
    N_TEXTE,         /* texte : contenu, seulement dans Afficher */
    N_BOOLEEN,       /* texte : « vrai » ou « faux » */
    N_COMPARAISON,   /* op : voir ci-dessous ; enfants[0] : sujet ; enfants[1] : terme comparé (absent pour
                        positif, négatif, nul, vrai, faux) ; negation : « n'est pas » ;
                        forme : 1 si écrite avec un symbole (<, ≤…), 0 avec des mots, 2 cas de Selon
                        réduit à une valeur, 3 « est valeur » dans une condition « dont » (§ 16.4) */
    N_LOGIQUE,       /* op : 'e' (et) ou 'o' (ou) ; enfants[0], enfants[1] */
    N_BLOC,          /* enfants : phrases d'un bloc indenté ou d'une forme courte */
    N_APPEL,         /* appel d'un calcul : texte : nom ; enfants : arguments */
    N_SUJET,         /* le sujet d'un Selon, rangé dans la case locale `local` */
    N_INTERVALLE,    /* cas « de a à b » : enfants[0], enfants[1] ; bornes dans un ordre quelconque */
    N_CAS,           /* enfants : conditions, puis le N_BLOC ; forme 1 : « Autrement » (sans condition) */
    N_DATE,          /* « 21.09.2026 » : texte : forme ISO « 2026-09-21 » (§ 14) */
    N_ABSENT,        /* « absent », « absente » : forme 2 si féminin (§ 16.9) */
    N_AUJOURDHUI,    /* « aujourd'hui » (§ 14.3) */
    N_DUREE,         /* « 3 mois », seulement à droite d'un « + » ou d'un « − », ou comme pas d'une boucle (§ 14.2) :
                        enfants[0] : le nombre ; op : unité, 'j' jours, 's' semaines, 'm' mois, 'a' années ;
                        texte : le mot écrit (« jour », « ans », « années »…), gardé pour la traduction */
    N_CONVERSION,    /* « le nom en majuscules », « le code en nombre » (§ 4.5) : enfants[0] la valeur ; texte2 : la cible
                        (« majuscules », « minuscules », « nombre entier », « nombre », « date », « année »,
                        « vrai ou faux ») ; entier : son rang, opérande de CONVERTIR */
    N_COLONNE,       /* « la colonne « Nom » de la ligne » (§ 15.5) : enfants[0] le titre, enfants[1] la ligne */
    N_ENSEMBLE,      /* « « rouge », « vert » et « bleu » », « un ensemble vide » (§ 13.9) : enfants : les éléments ;
                        forme 1 : une liste, qui garde ses doublons (« la liste … », « une liste vide », § 13.10) */
    N_AJOUT,         /* « les élus gagnent m » : enfants[0] l'ensemble, enfants[1] la valeur ; op 'g' gagner, 'p' perdre */
    N_TAILLE,        /* « le nombre de couleurs » : enfants[0] l'ensemble */
    N_JOINDRE,       /* « les couleurs jointes par « , » » : enfants[0] l'ensemble, enfants[1] le séparateur ; forme 1 : joints */
    N_REMPLACER,     /* « t en remplaçant « a » par « b » » (2.81) : enfants : le texte, ce qu'on cherche, ce qui le remplace */
    N_MOTS,          /* « les mots de t » (2.81) : enfant : le texte ; forme 1 : leur nombre (« le nombre de mots de t ») */
    N_PORTS,         /* « les ports série » (2.82) : sans enfant ; la liste des noms, dans une boucle « Pour chaque … parmi » */
    N_PORT_SERIE,    /* « la réponse du port p à q, à v bauds » (2.82) : enfants : le port, la question, la vitesse */
    N_SANS,          /* « le numéro AVS sans « . » » (2.64) : enfants[0] le texte, enfants[1] ce qui s'en retire, partout */
    N_HEURE,         /* « 14:30 » (§ 14.7) : texte « 14:30 » ; entier : les minutes depuis minuit */
    N_MAINTENANT,    /* « maintenant » : l'heure, lue une fois au début de l'exécution (§ 14.7) */
    N_ECART,         /* « le nombre de mois entre d1 et d2 » (§ 14.6) : enfants[0] d1, enfants[1] d2 ;
                        op : 'j' jours, 's' semaines, 'm' mois, 'a' années ; texte : l'unité écrite */
    N_HASARD,        /* « un nombre au hasard de 1 à 6 » : enfants[0], enfants[1] les bornes ; « un élément au hasard
                        parmi les invités » : forme 1, enfants[0] l'ensemble (§ 3.6) */
    N_RESTE,         /* « le reste de 17 par 5 » (§ 3.5) : enfants[0] le dividende, enfants[1] le diviseur */
    N_ARRONDI,       /* « l'arrondi de x à 0,05 vers le bas » (§ 3.4) : enfants[0] la valeur, enfants[1] le pas ;
                        op : 'p' au plus proche, 'b' vers le bas, 'h' vers le haut, 'e' au pair ;
                        forme 1 : article « l' » écrit */
    N_CADRE,         /* « le nom sur 20 à droite » (§ 4.2) : enfants[0] la valeur, enfants[1] la largeur ;
                        forme 0 : sens par défaut, 1 : à gauche, 2 : à droite */
    N_REPONSE,       /* « la réponse en nombre à « Âge ? » » (§ 17) : texte2 : type demandé ;
                        enfants[0] : la question */
    N_FICHIER,       /* « le fichier « photos/ana.jpg » » : enfants[0] : chemin (§ 15.2) */
    N_MOTIF,         /* « le motif de l'échec » (§ 18) : local : case du motif */
    N_SORTE,         /* « la sorte de l'échec » (§ 18.2) : local : case de la sorte */
    N_COLLAGE,       /* « a suivi de b » (§ 4.4) : enfants[0], enfants[1] ; texte collé, sans espace */
    N_ELISION,       /* « de x », « que x » dans un assemblage (§ 4.4) : op 'd' ou 'q' ; enfants[0] */
    N_ECRAN,         /* « l'écran », dans un événement ou une liste d'écran : l'écran en cours (§ 22.2) ; texte : sa classe */
    N_DISPOSITION,   /* élément d'écran : forme 1 « côte à côte : », 2 « l'un sous l'autre : », 3 « le groupe « T » : »
                        (texte : le titre, § 22.7), 4 « en position libre : » (§ 22.9), 5 « les onglets : », 6 « l'onglet « T » : »
                        (texte : le titre, § 22.10), 0 fin du bloc (§ 22.1) */
    N_BOUTON,        /* élément d'écran : « un bouton « Nouveau » » : texte : libellé (§ 22.1) */
    N_TEXTE_ECRAN,   /* élément d'écran : « le texte « Bienvenue » » : texte (§ 22.1) */
    N_IMAGE_ECRAN,   /* élément d'écran : « l'image « plan.png » » : texte : le chemin, tel qu'écrit (§ 22.8) */
    N_SI_ECRAN,      /* état d'un élément d'écran, dernier de ses enfants : forme 1 « actif si », 2 « visible si » ;
                        enfants[0] : la condition (§ 22.6) */
    N_CHAMP_DONT,    /* champ de l'objet examiné, dans une condition « dont » : texte : champ (§ 16.4) */
    N_CHERCHER,      /* objets conservés : texte : entité ; forme : 0 liste (boucle), 1 un seul, 2 nombre, 3 somme
                        du champ texte2 (§ 16.4) ;
                        enfants[0] : condition « dont » (facultative) ; texte2 : champ du tri ; entier : 1 si décroissant ;
                        op 'I' : relation inverse, l'objet en dernier enfant (§ 16.10) ; op 'M' : les éléments du
                        champ multiple texte3 de cet objet (§ 16.13) ; liste d'écran (§ 22.1) : texte3, les colonnes
                        choisies (« avec … »), séparées par U+001E, chacune « texte écrit U+001D champ U+001F champ… » */
    N_CHAMP,         /* « le solde du client » : texte : champ ; enfants[0] : objet ; article : devant le champ */
    N_NOUVEAU,       /* « un nouveau client » : texte : classe ; enfants : N_INIT ; forme 1 : bloc d'initialisation */
    N_INIT,          /* « Le nom vaut … » dans le bloc d'un nouvel objet : texte : champ ; enfants[0] : valeur */
    /* phrases */
    P_CREATION,      /* texte : nom ; enfants[0] : expression */
    P_MODIFICATION,  /* texte : nom ; enfants[0] : expression */
    P_AFFICHAGE,     /* enfants : éléments */
    P_REMARQUE,      /* texte : contenu */
    P_EXPRESSION,    /* boucle interactive : enfants[0] */
    P_SI,            /* enfants[0] : condition ; enfants[1] : N_BLOC alors ; enfants[2] : N_BLOC sinon (facultatif) ;
                        forme : bit 0 = bloc indenté (sinon forme courte), bit 1 = introduit par « Sinon si »,
                        bit 2 = « Sinon » en bloc */
    P_CALCUL,        /* texte : nom ; enfants[0] : N_BLOC des paramètres (N_NOM) ; enfants[1] : corps,
                        une valeur (forme 0, « vaut ») ou un N_BLOC (forme 1) ; entier : nombre de locaux */
    P_ACTION,        /* texte : nom ; enfants[0] : N_BLOC des paramètres ; enfants[1] : N_BLOC ; entier : locaux */
    P_RENDRE,        /* enfants[0] : valeur rendue par un calcul */
    P_APPEL,         /* appel d'une action : texte : nom ; enfants : arguments */
    P_TANT_QUE,      /* enfants[0] : condition ; enfants[1] : N_BLOC */
    P_REPETER,       /* enfants[0] : nombre de tours ; enfants[1] : N_BLOC ; entier : case du compte à rebours */
    P_POUR_CHAQUE,   /* texte : compteur (case `local`) ; enfants : début, fin, [pas], N_BLOC ;
                        forme 1 : pas écrit ; forme 2 et 4 : « du » et « au » écrits devant une valeur
                        sans article ; entier : case de la fin, entier + 1 : case du pas */
    P_SORTIR,        /* « Sortir de la boucle. » */
    P_PASSER,        /* « Passer au tour suivant. » */
    P_SELON,         /* enfants[0] : sujet ; puis les N_CAS ; entier : case du sujet */
    P_CLASSE,        /* « Un client a : » : texte : classe ; forme : 1 masculin, 2 féminin ; enfants : champs propres
                        (N_NOM, forme = genre) et aptitudes adoptées (N_TEXTE, forme féminine) ;
                        texte2 : classe parente (« Un membre est une personne. »), ou NULL ;
                        forme : bit 16 = déclarée par « est », bit 32 = entité (« conservé ») ;
                        un champ d'entité porte son type en texte2, op = 'U' s'il est unique, sa
                        valeur de départ en enfants[0] (§ 16.7), et entier = 1 s'il est facultatif (§ 16.9) ;
                        un champ multiple (§ 16.13) a forme 3, son type en texte2 et son singulier irrégulier
                        déclaré en texte3 (NULL s'il se déduit) */
    P_MODIF_CHAMP,   /* « Le solde du client devient … » : texte : champ ; enfants[0] : objet ; enfants[1] : valeur */
    P_POUR_CONSERVE, /* « Pour chaque client conservé dont … : » : texte : entité (nom du compteur, case `local`) ;
                        enfants[0] : N_CHERCHER ; enfants[1] : N_BLOC ; entier : case de la liste, entier + 1 : rang ;
                        forme : comme P_POUR_CHAQUE (bloc ou forme courte) */
    P_CONSERVER,     /* « Conserver le client. » : enfants[0] : l'objet (§ 16.3) */
    P_SUPPRIMER,     /* « Supprimer le client. » : enfants[0] : l'objet (§ 16.3) */
    P_ENREGISTRER,   /* « Enregistrer … dans « copie.jpg ». » : enfants[0] : fichier ; enfants[1] : chemin (§ 15.2) */
    P_APTITUDE,      /* « Une chose horodatée a : » : texte : forme féminine ; texte2 : forme masculine déclarée
                        entre parenthèses, ou NULL si elle se déduit ; enfants : champs (N_NOM) */
    P_EFFACER,       /* « Effacer l'écran. » (§ 4.3) */
    P_RESAISIR,      /* « Saisir à nouveau p. » (§ 19) : enfants[0] : l'objet */
    P_FICHE,         /* « Afficher la fiche de p. » (§ 20) : enfants[0] : l'objet */
    P_ESSAYER,       /* « Essayer : … En cas d'échec … » (§ 18) : enfants[0] : N_BLOC essayé ; enfants[1…] : les P_CAS_ECHEC, dans
                        l'ordre ; entier : case du motif ; local : case de la sorte (§ 18.2) */
    P_COURRIEL,      /* « Envoyer un courriel à a, avec l'objet o, depuis m, et le texte t. » (§ 22.27) : enfants : a, o, m, t */
    P_SCENARIO,      /* « Scénario « titre » : » et son bloc (§ 9.7) : texte : le titre ; enfants[0] : le bloc ; entier : locaux */
    P_VERIFIER,      /* « Vérifier que condition. » (§ 9.7) : enfants[0] : la condition */
    P_GESTE,         /* un geste d'un scénario (3.08) : forme 1 écrire, 2 choisir, 3 cliquer, 4 fermer ; texte : la zone ou le
                        bouton, ou NULL ; texte3 : l'écran ; article : celui de la zone ; enfants[0] : la valeur (écrire, choisir).
                        Forme 10 « On est le D [à H] » : enfants : la date, l'heure (3.52) ; 11 « On attend jusqu'au D à H »,
                        12 « On rallume l'ordinateur le D à H » : la date, l'heure ; 13 « On voit l'échec « … » » : texte (3.52) ;
                        14 « On dépose le fichier « f » dans « d » » : texte le fichier, texte3 le dossier normalisé (3.54) ;
                        22 « On choisit l'allemand dans le choix de langue de l'écran E » : texte, le nom de la langue (3.143) */
    P_CONTRAT,       /* « Une chose payable doit savoir : le montant dû d'une chose payable. » (§ 13.7 bis) : texte : la formule ;
                        texte2 : l'aptitude ; forme : 1 calcul, 2 action ; article : celui du calcul ; enfants[0] : les
                        paramètres (N_BLOC). Une version abstraite : aucun code */
    P_TYPE,          /* « Un état est « à faire », « en cours » ou « fini ». » (§ 16.16) : texte : le nom ; texte3 : les valeurs,
                        séparées par U+001E ; forme : 1 masculin, 2 féminin */
    P_CAS_ECHEC,     /* « En cas d'échec de réseau ou de fichier : » (§ 18.2) : texte : les sortes séparées par « | », NULL pour
                        « En cas d'échec » seul ; forme : celle de la branche (1 : forme courte) ; enfants[0] : N_BLOC */
    P_STYLE,         /* « Les nombres s'affichent à la française. » (§ 4.1) : entier 0 suisse, 1 française,
                        2 sans séparateur */
    P_ECRAN,         /* « L'écran des compositeurs montre : … » (§ 22) : texte : nom (« des compositeurs ») ; texte2 : titre
                        donné, ou NULL ; enfants : N_CHERCHER (liste), N_BOUTON, N_TEXTE_ECRAN, N_NOM (zone de saisie :
                        texte : nom, texte2 : type, forme : genre, entier 1 : facultatif, 2 : sur plusieurs lignes,
                        4 : en lecture seule ; enfants[0] : départ), dans l'ordre ; un bouton, un texte ou une zone finit
                        par ses N_SI_ECRAN (§ 22.6) */
    P_QUAND,         /* « Quand on clique sur « B » dans l'écran X : » (§ 22.2) : texte : nom interne de la formule ;
                        texte3 : écran ; forme : 1 clic, 2 choix, 3 changement, 4 ouverture, 5 fermeture ; entier : cases locales ; enfants[0] : paramètres
                        (N_BLOC), enfants[1] : corps, enfants[2] : N_TEXTE, le bouton (clic) ou l'entité (choix) */
    P_OUVRIR,        /* « Ouvrir l'écran X. » (§ 22.3) : texte : écran ; local : deux cases (événement, objet) ;
                        forme 1 : « Ouvrir la fiche de c. », enfants[0] : l'objet */
    P_FERMER,        /* « Fermer l'écran. » (§ 22.3) */
    P_UTILISER,      /* « Utiliser « données ». » (§ 21) : texte : chemin écrit, sans extension ; entier : rang du fichier
                        dans Programme.fichiers, 0 s'il était déjà lu ; enfants : ses déclarations ; forme 1 : « Utiliser la
                        bibliothèque « Suisse santé », version 2. » (2.61, § 21.9), texte : son nom, texte2 : la version */
    P_GAGNER,        /* « Les genres de o gagnent baroque. » : texte : champ multiple ; enfants[0] : objet ;
                        enfants[1] : valeur ; forme 1 : « perdent » (§ 16.13) */
    P_APPARENCE,     /* « Les écrans ont la couleur verte et le logo « logo.png ». » (§ 22.5) : entier : couleur, rang
                        dans la palette (0 bleue, 1 verte, 2 turquoise, 3 violette, 4 grise), −1 si non écrite ;
                        texte : chemin du logo tel qu'écrit, ou NULL */
    P_AMORCER,       /* « Amorcer la transcription avec t. » (2.80) : un enfant, le texte qui amorce le transcripteur ; forme 1 : « , en
                        toute langue » ; forme 2 : « , en toute langue parmi l » (3.42), enfants[1] : les codes des langues */
    P_SIGNER,        /* « Signer le journal avec t. » (2.87) : un enfant, l'auteur des lignes suivantes du journal */
    P_ECOUTER,       /* « Écouter x. », « Écouter x, de d à f. », « Arrêter l'écoute. » (3.41) : forme 0, un enfant (le son) ;
                        forme 1, trois (le son, le début et la fin, en secondes) ; forme 2, aucun (l'écoute s'arrête) */
    P_SIGNALER,      /* « Signaler « Séance payée. » puis x. » (§ 22.22, 2.71) : enfants comme P_REFUSER */
    P_COPIER,        /* « Copier t dans le presse-papiers. » (3.73) : un enfant, le texte */
    P_REFUSER,       /* « Refuser « Débits : » puis d. » (§ 18.1) : enfants : les éléments du message, comme
                        « Afficher » (reliés par « puis », séparés par une espace) */
    P_EXPORTER,      /* « Exporter les membres conservés …, avec le nom et la cotisation, dans « m.csv ». » (§ 15.4) :
                        enfants[0] : N_CHERCHER (liste ; texte3 : colonnes, comme une liste d'écran, ou NULL : tous les
                        champs) ; enfants[1] : le chemin */
    P_POUR_TABLEAU,  /* « Pour chaque ligne du tableau « f.csv » : » (§ 15.5) : texte : nom de la ligne ; local : sa case ;
                        entier : case du tableau (entier + 1 : rang) ; enfants[0] : chemin ; enfants[1] : corps */
    P_EXEMPLE,       /* « Exemple : le carré de 7 vaut 49. » (§ 9.6) : enfants[0] l'expression, enfants[1] le résultat attendu */
    P_REGLE,         /* « Chaque écriture conservée dont … vérifie : condition, sinon « … ». » (§ 16.14) : texte : entité ;
                        enfants[0] : P_CALCUL sans paramètre, qui parcourt les objets (P_POUR_CONSERVE) et refuse
                        au premier qui viole la condition (P_SI, dont la branche sinon est un P_REFUSER) */
    N_CODE_QR,       /* « le code QR de t », « le code QR suisse de t » (2.27) : une image PNG ; forme 1 : suisse ;
                        enfant : le texte */
    N_DOCUMENT,      /* « le document de quittance » (2.25) : le PDF qu'un document déclaré donne ; texte : son nom, tel
                        que l'écran le range (« document de quittance ») */
    P_SAUVEGARDER,   /* « Sauvegarder la base dans « copie.grymd » [avec le mot de passe m]. » (2.29, 2.30) : enfants[0] :
                        le chemin ; enfants[1] : le mot de passe, s'il y en a un (forme 1 : chiffrée, un coffre) */
    P_RESTAURER,     /* « Restaurer la base depuis f [avec le mot de passe m]. » (2.30) ; entier 1 : « Vérifier la sauvegarde
                        f [avec le mot de passe m]. » (2.85), sans rien remplacer ; enfants[0] : un chemin ou un
                        fichier ; enfants[1] : le mot de passe (forme 1) */
    P_CONNEXION,     /* « Les utilisateurs se connectent. » (3.17, § 16.20) : CONNEXION à sa place ; marque du module */
    P_BASE_CHIFFREE, /* « La base est chiffrée. » (2.37, § 16.18) : le module le note ; rien ne s'exécute */
    P_CHANGER_MDP,   /* « Changer le mot de passe de la base pour n, l'ancien étant a. » (2.37) : enfants[0] : le nouveau,
                        enfants[1] : l'ancien */
    N_ENVOI,         /* « l'envoi à « https://… » de : « clé » : valeur, … » (forme 0, POST JSON) ; « la lecture de
                        « https://… » avec : … » (forme 1, GET) (2.42) : enfants[0] : l'adresse, puis des paires, une
                        clé (N_TEXTE) et sa valeur */
    N_CHAMP_JSON,    /* « le champ « a.b » de r » (2.42) : texte : le chemin ; enfant : la réponse */
    N_JSON_LISTE,    /* la liste d'un champ JSON (2.60) : texte : le chemin ; enfant : la réponse ; forme 1 : son nombre
                        d'éléments ; forme 0 : la source d'un « Pour chaque … du champ « … » de … » */
    N_XML,           /* « le XML de facture » (2.46) : texte : l'action qui l'écrit (« xml de facture ») ; texte2 : la racine */
    P_XML,           /* un élément d'un XML déclaré (2.46) : op 'a' attribut (texte, enfant : la valeur), 'c' contenu (enfant),
                        'e' élément (texte, enfant facultatif : son contenu), 'b' élément à enfants (texte, enfant : N_BLOC) */
    P_BIBLIOTHEQUE,  /* « Cette bibliothèque est « Suisse santé », version 2. » (2.61, § 21.9) : texte : son nom ; texte2 : sa
                        version, un entier écrit en chiffres ; rien ne s'exécute */
    P_INTERNE,       /* « Ce fichier est interne à sa bibliothèque. » (2.62, § 21.9) : ses formules ne se voient que dans les
                        fichiers de sa bibliothèque ; rien ne s'exécute */
    N_ECOUTE,        /* élément d'écran : « une écoute « Stryker » » (2.69) : texte : son nom ; entier : le silence qui finit
                        un passage, en secondes, 0 s'il n'est pas dit (« , coupée après 3 secondes de silence ») */
    N_DERNIERE_SAUVEGARDE, /* « la dernière sauvegarde de « Sauvegardes/Praxis » » (2.85) : enfant : le préfixe ; le chemin de
                        la copie la plus récente de ce préfixe, ou absent */
    N_HISTORIQUE,    /* « l'historique de x » (2.85) : enfant : l'objet ; forme 1 « l'historique de la base », sans enfant :
                        le journal des entités journalisées, en texte, le plus récent d'abord */
    N_LANGUE,        /* « la langue reconnue de t » (2.86) : enfant : le texte ; son code ISO 639-1, ou absent */
    N_WSJTX,         /* « les décodages WSJT [du port p] » (2.88) : enfant facultatif : le port ; une liste de textes JSON */
    N_RANG,          /* « le 3e élément des étapes » (§ 13.10) : enfants[0] la liste ou l'ensemble, enfants[1] le rang (formes 0
                        et 1) ; forme 0 : en chiffres (« 3e »), 1 : « l'élément de rang k », 2 : « le premier », 3 : « le dernier » ;
                        les tranches (3.48), une liste : 4 « les n premiers éléments des l » (l, n), 5 « les n derniers » (l, n),
                        6 « les éléments a à b des l » (l, a, b) */
    N_DOCUMENTS_SORTIS,   /* « les documents sortis » (3.09), dans un scénario : une liste de titres */
    N_PRESSE_PAPIERS,     /* « le presse-papiers » (3.75), dans un scénario : le dernier texte copié, ou absent */
    N_COMMANDE,      /* « la sortie de la commande « rigctl » [avec les arguments] » (§ 15.10) : enfants : le programme [, la liste] */
    N_POSTES,        /* « le service à plusieurs postes » (3.18) : vrai dans une session de grym servir --sessions */
    N_CONNECTE,      /* « l'utilisateur connecté » (3.17, § 16.20) : l'objet, ou absent */
    N_NATIF,         /* « la fonction C « signal_niveau » » (3.14, § 21.10), tout le corps d'un calcul de bibliothèque : texte : la
                        fonction ; texte2 : la bibliothèque ; enfants : les paramètres du calcul (N_NOM, leur case locale) */
    N_LIGNES,        /* « les lignes de x » (§ 15.9) : enfants[0] : un texte ou un fichier ; une liste ; forme 1 : « les segments
                        de x » (3.39, § 15.8), x un son, la liste de ses segments transcrits, en textes JSON ; forme 2 : « les voix de x »,
                        « les 3 voix de x » (3.40), enfants[1] : le nombre de voix, s'il est donné */
    N_JSON_ECRIT,    /* « le JSON de x » (§ 15.9) : enfants[0] : la valeur ; un texte */
    N_TRI,           /* « les notes triées [par ordre décroissant] », « les inscrits triés par nom [décroissant] » (§ 13.12) :
                        enfants[0] : la liste ; texte : le champ, ou NULL ; forme : 1 décroissant, 2 « triées », 4 « par
                        ordre » écrit, 8 « croissant » écrit, 16 « par le calcul » (2.97) : texte, le calcul ; enfants[1],
                        son appel sur l'élément (N_LOCAL) ; entier : la première des quatre cases cachées (liste, clés,
                        rang, élément) */
    N_LOCAL,         /* la lecture d'une case cachée, que le compilateur remplit (2.97) : local : la case */
    N_MATH,          /* § 3.7 ; forme : 0 « la racine carrée de x » (x), 1 « le plus grand de a et de b » (a, b…), 2 « le plus
                        petit de … » (a, b…), 3 « la somme des notes », 4 « la moyenne des », 5 « le plus grand élément des »,
                        6 « le plus petit élément des » (la liste) */
    N_GABARIT,       /* « le texte suivant : » et son bloc (§ 4.7) : enfants, dans l'ordre : les morceaux de texte brut (N_TEXTE,
                        forme 1) et les expressions entre accolades */
    N_TABLE,         /* « la table où k vaut v et … », « une table vide » (§ 13.11) : enfants : clé, valeur, clé, valeur… ;
                        texte : le nom de la table, pour les messages */
    N_TABLE_LIRE,    /* « la valeur de k dans les t » (§ 13.11) : enfants[0] la clé, enfants[1] la table (N_NOM) */
    N_TABLE_ECRIRE,  /* « Dans les t, k vaut v. » (forme 0), « devient » (1), « Les t perdent k. » (2) : enfants : la table
                        (N_NOM), la clé, [la valeur] */
    N_TABLE_LISTE,   /* « les clés des t » (forme 0), « les valeurs des t » (1) : enfant : la table (N_NOM) ; une liste */
    N_EXTRAIRE,      /* découper un texte (§ 4.6) ; forme, et enfants : 0 « le 3e caractère de t » (t, k), 1 « le caractère de rang
                        k de t » (t, k), 2 « le premier caractère de t » (t), 3 « le dernier » (t), 4 « les n premiers caractères
                        de t » (t, n), 5 « les n derniers » (t, n), 6 « les caractères a à b de t » (t, a, b), 7 « t après x »
                        (t, x), 8 « t avant x » (t, x), 9 « la position de x dans t » (x, t), 10 « les morceaux de t séparés
                        par s » (t, s), une liste */
    N_ADJECTIF,      /* un adjectif défini (3.28) : texte : sa forme déclarée ; texte2 : l'entité ; forme 0 : dans une
                        recherche (« les factures conservées impayées »), sans enfant, entier 1 si écrit au pluriel ;
                        forme 1 : « f est impayée », enfants[0] : l'objet, negation : « n'est pas » */
    P_ADJECTIF,      /* « Une facture est impayée si le payé < le montant. » (3.28) : texte : l'entité ; texte2 : l'adjectif ;
                        forme 1 masculin, 2 féminin (l'article écrit) ; enfants[0] : la condition, comme dans « dont » */
    N_PREVUE,        /* « la date prévue » (forme 0), « l'heure prévue » (forme 1) (3.50, § 23) : l'occurrence jouée, seulement
                        dans une échéance au temps ; « le fichier arrivé » (forme 2, 3.54, § 23.8), un fichier, seulement dans
                        « Quand un fichier arrive dans « … » : » */
    P_ECHEANCE,      /* « Chaque jour à 7:00 : » et son bloc (3.50, § 23) : texte : la clé, la forme canonique en minuscules,
                        l'heure sur deux chiffres (« chaque jour à 07:00 ») ; forme : la sorte, 1 « Chaque jour à », 2 « Chaque
                        jour ouvrable à », 3 « Chaque lundi à », 4 « Chaque heure », 5 « Toutes les n minutes », 6 « Toutes
                        les n heures », 7 « Le 1er de chaque mois à », 8 « Quand un fichier arrive dans « … » » (3.54 : texte3,
                        le dossier, normalisé) ; temps[0] : la minute du jour, −1 sans heure (4, 5, 6, 8) ;
                        temps[1] : le jour de la semaine (3 : 1 lundi … 7 dimanche), l'intervalle (5, 6) ou le jour du mois (7) ;
                        entier : cases locales ; enfants[0] : paramètres (N_BLOC vide), enfants[1] : corps ;
                        9 « Quand un courriel arrive dans la messagerie du cabinet conservé » (3.65, § 25.3 : texte3, ce qui
                        suit « la messagerie », tel qu'écrit ; enfants[2] : l'expression de la messagerie, relue à chaque relève) */
    P_SITE,                     /* « Le site montre l'écran des œuvres. » (3.55, § 24) : texte : l'écran, tel que P_ECRAN le nomme (« des œuvres ») ;
                        une déclaration du premier niveau, que rien n'exécute ni ne compile ; src/site.c lit ce qu'elle désigne.
                        3.57, § 24.5 : forme 1 « Le site ne montre pas le courriel du membre. », forme 2 « Le site montre le
                        courriel du membre. » : texte : l'entité, texte2 : le champ, texte3 : « le courriel du membre », accordé */
    P_ANNULABLE,     /* « L'écran du montage permet d'annuler. » (3.67, § 22.30) : texte : l'écran, tel que P_ECRAN le nomme ;
                        une déclaration du premier niveau : rien ne s'exécute, la description de l'écran porte la marque */
    P_LANGUES,       /* « L'application parle anglais, français et allemand. » (conception 7) : langues[0 .. nb_langues - 1], dans
                        l'ordre écrit, la première étant la langue de départ ; une déclaration du premier niveau, une fois */
    P_PASSER_LANGUE, /* « Passer l'application en allemand. » (3.128) : langues[0], la langue, nb_langues = 1 ; demande
                        « L'application parle … » plus haut ; une langue que l'application ne parle pas échoue à l'exécution */
    N_LANGUE_APPLICATION, /* « la langue de l'application » (3.128) : son nom, « français » sans « L'application parle … » */
    P_TRADUCTION,    /* « En allemand, « Facture » se dit « Rechnung ». » (3.133) : langues[0], la langue, nb_langues = 1 ; texte : la
                        clé, le texte français tel qu'écrit ; texte2 : la traduction ; une déclaration du premier niveau, que le
                        compilateur range dans le catalogue (CATALOGUE) */
    P_CATALOGUE,     /* « Les traductions se lisent dans « traductions.csv ». » (3.133) : texte, le nom tel qu'écrit ; texte2, le
                        chemin, du dossier du programme ; le compilateur lit le tableau et le range dans le catalogue */
    N_COURRIEL_RECU, /* « l'objet du courriel reçu » (3.65, § 25.3), seulement dans « Quand un courriel arrive dans … » : forme, la
                        partie (COURRIEL_EXPEDITEUR … COURRIEL_PIECES) ; texte : son nom (« expéditeur annoncé ») */
    N_CHOIX_LANGUE,  /* élément d'écran « un choix de langue » (3.143, conception 7, § 9.2) : sans texte ; il propose les langues
                        de « L'application parle … » ; enfants : ses états (N_SI_ECRAN, « visible si ») ; sa place (§ 22.9) */
    N_PORTEE_LANGUE, /* « , en allemand », « , dans la langue de x » (3.158, conception 7, § 3.3) : une valeur (le document) ou une
                        phrase (« Ouvrir le document … », « Enregistrer le document … », « Envoyer un courriel … », « Exporter … »)
                        rendue dans une langue ; enfants[0] : la valeur ou la phrase ; forme 0 « en » : langues[0], la langue,
                        nb_langues = 1 ; forme 1 « dans la langue de » : enfants[1], un texte qui nomme une langue ou un objet
                        qui a un champ « langue » */
    N_TRADUCTION_DE  /* « la traduction de « , en {1}. » avec a et b » (3.163, conception 7, § 3.2) : un texte, le gabarit traduit
                        dans la langue de rendu, ses trous remplis ; texte : la clé, le texte entre guillemets tel qu'écrit (NFC),
                        trous compris ; enfants : les valeurs, dans l'ordre (aucune sans « avec ») ; entier : le nombre de trous,
                        égal au nombre de valeurs */
} TypeNoeud;

/* Les parties du courriel reçu (N_COURRIEL_RECU, I_COURRIEL_RECU), dans cet ordre (3.65). */
enum { COURRIEL_EXPEDITEUR = 0, COURRIEL_OBJET, COURRIEL_TEXTE, COURRIEL_DATE, COURRIEL_HEURE, COURRIEL_IDENTIFIANT,
       COURRIEL_PIECES, COURRIEL_PARTIES };

typedef enum { ART_AUCUN, ART_LE, ART_LA, ART_L, ART_IMPLICITE, ART_LES } Article;   /* ART_LES : un ensemble (§ 13.9) */

typedef struct Noeud {
    TypeNoeud type;
    char op;              /* N_OPERATION : '+', '-', '*', '/', '^'
                             N_COMPARAISON : '=', '!' (≠), '<', '>', 'l' (≤), 'g' (≥),
                                             'P' (positif), 'N' (négatif), '0' (nul), 'V' (vrai), 'F' (faux),
                                             'A' (absent), 'R' (présent), 'p' (parmi, § 16.13 : enfants[0] le
                                             champ multiple, enfants[1] la valeur cherchée),
                                             'c' (contient), 'd' (commence par), 'f' (finit par) (§ 4.5) */
    int negation;         /* N_COMPARAISON : « n'est pas » */
    int forme;            /* variante d'écriture, conservée pour la traduction sans perte */
    int crochets;         /* N_NOM, P_CREATION, P_MODIFICATION : nom écrit entre crochets */
    int local;            /* N_NOM, P_CREATION, P_MODIFICATION : case locale d'une formule, −1 si nom global */
    int entier;           /* P_CALCUL, P_ACTION : nombre de cases locales (paramètres compris) */
    int ligne_fin;        /* phrases : dernière ligne occupée (lignes vides conservées à l'impression) */
    Article article;      /* article écrit devant le nom (N_NOM, P_CREATION, P_MODIFICATION) */
    char *texte;
    char *texte2;         /* P_CLASSE : classe parente ; N_NOM d'un champ d'entité : son type (§ 16.1) */
    char *texte3;         /* P_CLASSE : pluriel irrégulier déclaré (« chevaux ») */
    char *indication;     /* zone d'écran : « , avec l'indication « … » », ou NULL (§ 22.6) */
    char *transcrit_de;   /* champ texte « , transcrite du mémo » : le champ (son) qu'il transcrit (§ 15.8), ou NULL */
    char *ancien;         /* « , anciennement « client » » : le nom d'avant d'un champ d'entité (N_NOM) ou d'une entité
                             (P_CLASSE, P_HERITAGE), qu'une migration renomme (§ 16.7) ; ou NULL */
    char *couleurs;       /* champ à valeurs permises : une lettre par valeur, sa couleur d'étiquette (§ 16.15), ou NULL */
    char *confirmation;   /* bouton : « , à confirmer par « … » » (2.65), ou NULL */
    char *confirmation_mot;   /* bouton : « … en tapant « effacer » » (2.65), ou NULL */
    int confirmation_si_modifie;   /* bouton : « … si l'écran est modifié » (2.67) : la question, seulement après une saisie */
    int destructif;       /* bouton : « , destructif » (2.72) : ce qui retire ou efface, dessiné en rouge */
    char touche;          /* bouton : « , à la touche « S » » (3.103) : S pressé seul, sans Ctrl ni Cmd ; 0 sinon */
    char raccourci;       /* bouton : « , au clavier « N » » (2.68) : Cmd+N sous macOS, Ctrl+N ailleurs ; 0 sinon */
    char *unite;          /* zone d'écran : « , avec l'unité « CHF » [devant] » (entier & 128 : devant), ou NULL */
    char *borne_min, *borne_max;   /* zone d'écran : « de 1 à 99 », « au moins », « au plus », en forme canonique ; pour
                                      un texte, en caractères (§ 22.6) ; NULL sans borne */
    char *pas;            /* zone d'écran « , en curseur, par 0,05 » (3.141) : le pas, en forme canonique ; NULL sinon */
    struct Noeud **enfants;
    size_t nb_enfants;
    int hauteur;          /* 0 pour une feuille, 1 + la plus haute des branches sinon ; tenue par noeud_ajouter */
    int ligne, colonne;   /* position du premier jeton */
    int op_ligne, op_colonne; /* position de l'opérateur (N_OPERATION), pour les erreurs d'exécution */
    size_t debut, fin;    /* en points de code dans la source normalisée */
    int place[4];         /* élément d'un bloc en position libre (§ 22.9) : gauche, haut, largeur, hauteur, en pixels */
    int place_dite;       /* ce qui en est écrit : 1 la place, 2 la largeur, 4 la hauteur ; 0 hors d'un bloc libre */
    int taille_titre;     /* P_ECRAN : −1 « en petit », 1 « en grand », 0 la taille du thème (§ 22.5) */
    int agenda;           /* N_CHERCHER d'un écran (2.74) : « , en agenda selon … », sa grille en enfant N_SI_ECRAN forme 5 */
    int pistes_nommees;   /* N_CHERCHER en ligne de temps (3.91) : « , les pistes nommées par … » ; sa dernière colonne
                             (texte3) nomme les pistes et n'est pas un texte de l'objet */
    int support;          /* N_CHERCHER (3.109) : la liste des pistes d'une ligne de temps, « , en ligne de temps sur les
                             pistes conservées dont … » ; elle suit sa ligne de temps dans l'écran et ne se montre pas */
    /* coupe sert aussi à un bouton (3.112) : « , qui choisit des fichiers pour le dépôt de fichiers » y laisse le nom de
       la zone tel qu'écrit, article compris (« le dépôt de fichiers ») ; NULL sinon */
    char *coupe;          /* N_CHERCHER en ligne de temps (3.106) : « , la coupe par « Couper » » : le bouton que clique
                             l'onglet de la tête de lecture ; NULL sinon */
    int couleurs_selon;   /* N_CHERCHER en ligne de temps (3.97) : « , les couleurs selon … » ; la toute dernière colonne
                             (texte3), à valeurs colorées, donne sa couleur à chaque objet ; après celle des pistes nommées */
    int cles;             /* N_CHERCHER en ligne de temps (3.151) : « , les images clés par le relevé des clés » ; 0 ou 1 : la
                             toute dernière colonne de fin (texte3), après celles du dessin : les images clés de chaque objet,
                             depuis son début, séparées par « ; » */
    int dessin;           /* N_CHERCHER en ligne de temps (3.136) : « , les plans dessinés d'après le chemin du média, l'entrée
                             et la vitesse » ; 0 ou 3 : le nombre de colonnes de fin (texte3), les toutes dernières, après
                             celles des fondus : le chemin du fichier, l'entrée (des images) et la vitesse de chaque objet */
    int fondus;           /* N_CHERCHER en ligne de temps (3.124) : « , les fondus par … et …, ou par … et … » ; 0, 2 ou 4 :
                             le nombre de colonnes de fin (texte3) qui donnent à chaque objet son fondu d'entrée et son
                             fondu de sortie, en images ; elles suivent celle des couleurs. 4 : la seconde paire sert aux
                             objets qui n'ont rien dans la première */
    int apercu;           /* N_CHERCHER d'un écran (3.76, § 22.32) : « l'aperçu de la ligne de temps, avec …, à la tête » ;
                             une copie de la ligne de temps (entité, filtre, tri), ses trois premières colonnes puis les
                             champs de l'aperçu ; indication : la zone de la tête, telle qu'écrite (« la tête de lecture ») */
    int ecoutes;          /* N_CHERCHER d'un écran (2.70) : « les écoutes des postes conservés » : 1 + le silence qui coupe
                             un passage, en secondes (1 : celui par défaut) ; 0 : une liste */
    int graphique;        /* N_CHERCHER d'un écran : 1 un graphique (§ 22.11), + 2 en secteurs, + 4 une somme (texte3 :
                             la clé, puis le champ additionné) */
    struct Noeud *titre_calcule;   /* P_ECRAN : « , (\"Bonjour \" suivi du prénom …) en grand, » (2.33) : le titre, une
                                      expression (N_GROUPE) relue avant chaque attente ; NULL pour un titre écrit */
    int genre_appel;      /* N_APPEL : le genre du calcul appelé, 1 masculin, 2 féminin, 0 inconnu : la forme compacte n'écrit
                             pas d'article, sa traduction le retrouve (« la longueur de … », « le premier jour de … ») */
    int article_a_deviner;   /* N_CHAMP, N_NOM venus de la forme compacte (`c.nom`), qui n'écrit pas d'article :
                                l'imprimeur littéral le retrouve par le genre (« le nom du c ») */
    Langue langues[4];    /* P_LANGUES : les langues de l'interface, dans l'ordre écrit (la première est celle de départ) */
    int nb_langues;       /* P_LANGUES : combien (1 à 4) */
    int temps[2];         /* P_ECHEANCE (3.50) : la minute du jour, puis le jour, l'intervalle ou le jour du mois (voir plus haut) */
} Noeud;

Noeud *noeud_creer(TypeNoeud type, int ligne, int colonne, size_t debut);
void noeud_ajouter(Noeud *parent, Noeud *enfant);
/* Une copie profonde (les valeurs de départ des paramètres facultatifs, 2.98) : tous les textes et les enfants, rien de
 * partagé ; ce que noeud_liberer libère, elle le duplique. */
Noeud *noeud_copier(const Noeud *n);
void noeud_liberer(Noeud *n);

/* La phrase d'une échéance (3.50, § 23), sans le deux-points : sa forme canonique (« Chaque jour à 7:00 », « Le 1er de
 * chaque mois à 6:00 ») ; ou, si cle, sa clé, en minuscules, l'heure sur deux chiffres (« chaque jour à 07:00 »). */
char *echeance_phrase(int forme, int minute, int valeur, int cle);
/* Le dossier surveillé (3.54, § 23.8) tel que la clé le garde : écrit tel quel, sans « ./ » en tête ni barre à la fin
 * (« ./à traiter/ » et « à traiter » sont le même dossier, donc la même échéance). À libérer. */
char *echeance_dossier_normal(const char *ecrit);
/* « Quand un fichier arrive dans « à traiter » » ; ou, si cle, sa clé « quand un fichier arrive dans « à traiter » ». Le
 * dossier, normalisé, y reste tel quel (sa casse aussi : un dossier n'est pas un mot). À libérer. */
char *echeance_phrase_arrivee(const char *dossier, int cle);
/* « quand un courriel arrive dans la messagerie du cabinet conservé » (cle 1) ou avec « Q » (3.65) : messagerie, ce qui suit
 * « la messagerie », tel qu'écrit. */
char *echeance_phrase_courriel(const char *messagerie, int cle);

/* Forme parenthésée, pour les tests et l'outil grym-arbre :
 * (créer [total] (× [prix] [quantité])) */
char *noeud_decrire(const Noeud *n);

/* P_APPARENCE de forme 1 (3.85) : « Les écrans sont sombres. », sans réglage ni enfant.
 * P_APPARENCE (§ 22.5) : un réglage porté par un enfant N_TEXTE, la police (forme 0, 2.13) ou la signature (forme 1,
 * 2.16) ; NULL s'il n'est pas écrit. */
static inline const char *apparence_reglage(const Noeud *n, int forme) {
    for (size_t k = 0; k < n->nb_enfants; k++)
        if (n->enfants[k]->type == N_TEXTE && n->enfants[k]->forme == forme) return n->enfants[k]->texte;
    return NULL;
}

/* P_APPARENCE (2.33) : le logo ('L') ou la signature ('S') donnés par une expression entre parenthèses, « le logo (le
 * logo du cabinet conservé) » : un enfant N_GROUPE dont op porte la lettre ; NULL s'il n'y en a pas. */
static inline const struct Noeud *apparence_expression(const Noeud *n, char quoi) {
    for (size_t k = 0; k < n->nb_enfants; k++)
        if (n->enfants[k]->type == N_GROUPE && n->enfants[k]->op == quoi) return n->enfants[k];
    return NULL;
}

#endif
