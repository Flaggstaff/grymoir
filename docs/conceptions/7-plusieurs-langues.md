# Chantier 7 : une application en plusieurs langues

Conception du 28 novembre 2026. Rien n'a été modifié dans le dépôt : tout ce qui suit vient de la lecture de `docs/` et de `src/` (grep et lecture, aucun `make`). Ce qui n'a pas été vérifié est écrit « non vérifié ». Les mots allemands et italiens des exemples sont des exemples d'écriture, jamais relus par un germanophone ni un italophone.

## 1. Thèse

GrymoiR reste écrit en français (charte, art. 1 et 4). Ses applications, elles, apprennent à parler allemand, italien, anglais : même programme, même base, même code.
Le développeur écrit son français ; un traducteur remplit un tableau (un fichier CSV qu'ouvre n'importe quel tableur) sans toucher au code.
La langue se choisit par l'application, par l'utilisateur connecté, ou par document : « la quittance dans la langue du patient ».
Pour qui : un cabinet de Fribourg ou de Bienne dont des patients lisent l'allemand. Exemple : Praxis (`projets/Praxis/Praxis/Praxis.grym`, ligne 832, `Le document de quittance`) sort sa quittance et sa facture en allemand, sans qu'une phrase du document change.
Ce qu'on ne fait pas : traduire le langage, ni promettre des phrases allemandes grammaticalement parfaites quand la machine en assemble (§ 5.4).

## 2. Ce qui existe déjà et qu'on réutilise

### 2.1 Les points de passage (vérifiés)

- `src/interface.h` : la machine donne déjà à l'interface des textes tout faits (`ElementEcran.texte`, `.colonnes`, `.confirmation`, `.confirmation_mot`, `Champ.libelle`, `LigneFiche.libelle`, `ecran_erreur(message)`, `ecran_signaler`, `rendre_pdf(html)`, `courriel(objet, texte)`). Traduire dans la machine, avant le passage, ne change aucune signature de l'interface pour ces textes.
- `src/vm.c`, `texte_valeur` (vrai/faux à la ligne 1642, `date_suisse`, heure) et `nombre_au_style` (style de `m->style`, posé à la ligne 5899) : toutes les conversions valeur vers texte de `Afficher`, de `suivi de` et des `{...}`.
- `src/vm.c`, `capitale` (2772, applique la règle des sigles par `texte_avec_sigles`, § 2.4), `pluriel_classe` (4917), `libelle_nouveau` (4926 : « Nouvelle », « Nouvel », « Nouveau » selon `c->feminin` et la voyelle), `tableaux_fiche` (4970), « Total » (4283), le formulaire (3256), la fiche (3389 à 3432), « X : aucun » (5162).
- `src/vm.c`, `I_ECRAN_TEXTE` (7093) : le point où chaque texte calculé d'un écran ou d'un document est évalué, relu à chaque tour. Le compilateur l'émet dans `relire_ecran` (`src/compilateur.c`, 1083 à 1110).
- `src/vm.c`, `I_SIGLES` (6726) et `texte_sigles` (`compilateur.c`, 2229) : le précédent d'une donnée de module que le compilateur range dans le bytecode et que la machine relit sans la source. Le catalogue des traductions suit le même chemin.
- `src/texte.h` : `grym_echec(sorte, fmt, ...)`, `grym_echec_poser`, `grym_echec_sorte` (la sorte est posée là où le motif s'écrit, jamais lue dans ses mots, § 18.2). `vm.c` 9839 retient la sorte du motif quand un `Essayer` rattrape.
- `src/vm.c` 8265 (lecture d'un tableau CSV, marque d'ordre ignorée, § 15.5) et 4200 (écriture d'un CSV, marque d'ordre posée, § 15.4) : le lecteur et l'écrivain du catalogue existent.
- `src/vm.c` 7727 (`op == 8`, `en toutes lettres`), `JOURS_SEMAINE` (4683), trois tables `MOIS` (`src/date.c` 49, `vm.c` 4844, `vm.c` 7736) : à regrouper.
- `src/vm.c` 2908 et 2925 à 2927 : la connexion (§ 16.20), ses questions « Nom d'utilisateur ? », « Mot de passe ? », et les variables `GRYM_UTILISATEUR`, `GRYM_SESSION` (8111) comme précédents d'entrées d'environnement.
- Une session de `grym servir --sessions` est un processus à part (`src/aiguilleur.c`, `lancer_session`) : un processus, une langue de session. Dans l'atelier, `execution.cpp` crée une machine par exécution (`machine_creer`, 831) ; qu'il n'y en ait jamais deux à la fois dans le processus n'est pas vérifié.
- `grym verifier` (grammaire § 11.3, `src/grym.c` 993) et ses avertissements : le lieu de la liste des textes sans traduction.
- Le texte suivant et ses `{expression}` (§ 4.7) : déjà une suite de `suivi de` compilée sans instruction neuve ; il sert de gabarit à trous.
- Les valeurs permises (§ 16.15, `ClasseVM.valeurs`) : la liste fermée des valeurs d'un champ, déjà connue de la machine.

### 2.2 L'inventaire de ce qui s'affiche à l'utilisateur final (1)

Comptages faits par grep le 28 novembre 2026 (des lignes qui contiennent le motif, pas des messages distincts) :
`vm.c` : 128 lignes `grym_echec`, 159 `echouer(diag`, 250 `grym_formater`. `base.c` : 16 `grym_echec`, 129 affectations `*erreur =` ou `r->erreur =`, 169 `grym_formater`. `analyseur.c` : 401 `grym_formater`, 631 appels d'erreur. `serveur.c` : 61 `grym_formater`.
Les `grym_echec` de `vm.c` à sorte écrite en clair : `rang` 11, `absence` 7, `lecture` 6, `nombre` 5, `fichier` 4, `clé` 4, `texte`, `saisie`, `division` 1 chacun ; les autres passent par la macro `ABSENCE(...)`.

| Sorte de texte | D'où il vient | Traduction |
|---|---|---|
| Libellé d'une zone, d'une colonne, d'une fiche | Nom du champ passé par `capitale` (`vm.c` 2772), sigles compris : « Numéro RCC » | Entrée du catalogue, clé = le libellé français tel qu'affiché |
| Titre de liste de fiche, bouton de création | `pluriel_classe`, `libelle_nouveau` : « Séances », « Nouvelle séance » | Entrée du catalogue, **phrase entière** (le genre se lit dans la phrase du traducteur, pas dans un calcul) |
| « Total », « X : aucun », titre « Document », « Affichage » | `vm.c` 4283, 5162, 3610 ; `serveur.c` 1739 | Entrées livrées avec GrymoiR |
| Texte du développeur | Entre guillemets : `un bouton « Facturer »`, `le texte « Séances »`, `, avec l'indication « … »`, `, avec l'unité « … »`, titres d'écran et de document, onglets, menus, groupes, `à confirmer par « … » en tapant « … »`, `Refuser « … »`, `Signaler « … »`, `Afficher « … »`, objet et texte d'un courriel | Entrées du catalogue, clé = le texte français |
| Texte du développeur écrit dans un calcul | `Rendre ", en " suivi du moyen …` (Praxis : `La mention du moyen d'une pièce`, `actions.grym` 468 ; `L'invite twint d'un cabinet et d'un montant`, même fichier : des calculs qui rendent du texte à lire) | **Non reconnaissable par sa position** : le développeur le marque (§ 3.2) |
| Valeurs permises affichées | `« à payer »`, `« espèces »`, étiquettes colorées (`ecran_lignes`, § 16.15) | Entrée du catalogue ; la base garde la valeur française |
| Dates | `date_suisse` (`21.09.2026`) ; `en toutes lettres` (§ 14.8) : jours (`JOURS_SEMAINE`), mois (3 tables), « 1er » | Table par langue (§ 4) |
| Nombres | `nombre_au_style` (§ 4.1) : suisse, française, sans séparateur | Style associé à la langue pour un rendu explicite |
| `vrai`, `faux`, `absent`, « oui »/« non » à la saisie | `vm.c` 1642 ; 1708 ; `serveur.c` 751 | Mots par langue, à l'affichage seulement |
| Accords | « est fausse », « incomplète » (`base.c` 2370), « supprimé%s » (2343), « un autre/une autre » (2346) | Pas de calcul : phrase neutre (§ 5.4) |
| Messages de la machine qui atteignent l'utilisateur | liste en 4.4 | Catalogue livré, fonction `grym_dire` |
| Chrome des interfaces | Navigateur (`serveur.c`), console (`console.c`), Qt (`atelier/vue_ecran.cpp`, `rapport.cpp`) | Table par identifiant (§ 4.5) |

Chrome repéré (liste partielle, par grep) : `serveur.c` : « Envoyer » et « Annuler » (904, 905, 1323, 1550), « Valider » (1493), « Valider les zones » (1736), « Fermer l'écran » (1508), « Obligatoire » (1027), « Déplacer » (1382), « Sélectionner la ligne » (1415), « (choisir) » (1428), « Ce qui suit ne se rattrape pas. Pour confirmer, tape … » (1545), « Le mot tapé ne correspond pas. » (1544), « Rien pour l'instant. » (1241), « Aucune ligne. » (1438), « Aucune donnée. » (2529), « Application terminée. » (923), « Au moins huit caractères. » (2264), « Image introuvable. » (2075), « Trop de sessions ouvertes » (`aiguilleur.c` 626), `<html lang="fr">` (699, 732, 1449). `vue_ecran.cpp` : « Aucune valeur » (586), « Tape pour chercher… » (609), « Obligatoire » (637), « Choisir un dossier » (959), « Choisir dans le calendrier » (977), « Écrire à » et « Ouvrir » (531), calendrier et collation en `fr_CH` (934, 988). `rapport.cpp` : « Récépissé », « Payable par », « Point de dépôt », « Section paiement » (179 à 233), « page %1 / %2 » (304). `vm.c` : « Édité le » (4298), `document_html` écrit `lang="fr"` (3607) comme l'export (4207).
Aucun `QTranslator` dans `src/atelier` (grep) : les boutons standard de Qt (Oui/Non) ne suivent pas la langue de l'application. Non vérifié : ce que Qt affiche selon la langue du système.

Pour Praxis (concaténation de `Praxis.grym`, `actions.grym`, `données.grym`, `bibliothèques/`, 5 976 lignes, grep) : 225 lignes `un bouton «` (127 libellés distincts), 103 `Refuser «` distincts, 109 `l'indication «`, 43 `à confirmer par «`, 108 `le texte «` ou `le texte "`, 12 `en toutes lettres`, 16 `le motif de l'échec`. Ordre de grandeur de la tâche du traducteur : 400 à 500 textes, plus les libellés déduits.
Pour Drogman (`projets/Drogman`) : 41 boutons, 11 `Refuser`. Drogman traite le turc comme **donnée** (`une langue étrangère`, `Amorcer … en toute langue parmi « fr, tr »`, § 15.8), pas comme langue d'interface : son utilisateur lit le français. Ce chantier ne le concerne pas, sauf pour ses listes (`« allemand »`, `« anglais »`, `« italien »` y sont déjà des valeurs permises, compatibles avec les noms de langue de § 3.1).

## 3. Le langage

### 3.1 Déclarer les langues, choisir la langue de départ

```
L'application parle français, allemand et italien.
```

- Au premier niveau, une fois, avant la première phrase qui s'affiche. La **première** nommée est la langue de départ. Les noms acceptés : `français`, `allemand`, `italien`, `anglais` (codes `fr`, `de`, `it`, `en`). Le romanche n'est pas offert : je ne sais pas écrire ses mois et ses jours avec certitude, et rien n'a été vérifié.
- Le programme reste en français : cette phrase ne change ni un nom, ni une comparaison, ni une clé de la base.
- `la langue de l'application` est un texte (« allemand ») : la langue en cours. Lisible partout, dans un calcul aussi (elle ne dépend pas du jour). Un nom déclaré `langue de l'application` l'emporte.
- `Passer l'application en allemand.` et `Passer l'application dans la langue de l'utilisateur connecté.` changent la langue de la session, à la prochaine ouverture d'écran (un écran ouvert garde sa langue jusqu'à sa fermeture). Une langue non nommée : échec de sorte `langue` (nouvelle sorte, art. 13.4), « L'application ne parle pas italien : elle parle français et allemand. »
- Hors de la phrase `L'application parle …`, rien ne change nulle part : un programme qui ne la contient pas est servi, affiché et testé comme avant, octet pour octet (§ 5).

### 3.2 Traduire : dans le programme, ou dans un fichier à côté

Dans le programme, pour quelques textes :

```
En allemand, « Facture » se dit « Rechnung ».
En allemand, « à payer » se dit « zu bezahlen ».
```

Dans un fichier à côté, pour tout le reste :

```
Les traductions se lisent dans « traductions.csv ».
```

- Le fichier est un tableau (§ 15.5) : UTF-8, `;`, première ligne = les titres `Français;Allemand;Italien;Anglais` ; une colonne `Où` facultative (fichier et ligne du texte français, pour le contexte) est ignorée à la lecture. Un tableur l'ouvre directement ; le traducteur n'a pas besoin de GrymoiR.
- La clé est le **texte français tel qu'il s'affiche** (NFC). Un même texte français a une seule traduction par langue dans une application : pour distinguer « Fermer » (bouton) de « Fermer » (verbe), le développeur écrit deux textes français différents. Choix à débattre en § 7, question 2.
- Le fichier est lu **à la compilation** et rangé dans le bytecode (comme les sigles) : une application fabriquée n'est pas modifiable (§ 15.6), un fichier lu à l'exécution serait ou introuvable ou remplaçable. Le traducteur rend son fichier, le développeur recompile ou fabrique de nouveau.
- Deux sources pour une même clé et une même langue : refus, avec les deux emplacements (« « Facture » est traduite deux fois en allemand : ligne 12 du programme, ligne 40 de traductions.csv. »).
- Une traduction s'affiche **telle quelle** : aucune capitale, aucune règle des sigles, aucune élision n'y est appliquée. Le traducteur écrit « AHV », « Name der Behandlung ».
- Une cellule vide = pas de traduction : le français s'affiche (repli toujours lisible), et `grym verifier` le dit (§ 4.3).
- Quels textes du développeur sont extraits sans qu'il les marque ? Ceux dont la **position** dit qu'ils se lisent : la liste du tableau du § 2.2, et les morceaux littéraux d'une chaîne `suivi de` placée dans un élément d'écran ou de document. Un morceau est une unité : `"Payable jusqu'au " suivi de la date suivi de « , en espèces. »` donne deux entrées, et l'ordre des morceaux reste celui du code.
- Les textes écrits dans un calcul qui rend du texte à lire se marquent :

```
La mention du moyen d'une pièce :
    Si le moyen de la pièce = « plusieurs », rendre « . ».
    Rendre la traduction de « , en {1}. » avec le moyen de la pièce.
```

  `la traduction de « … »` ne prend qu'un texte entre guillemets (un texte calculé ne s'extrait pas : « « la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur. »). `{1}`, `{2}` y sont des trous, remplis dans l'ordre par `avec a et b`, écrits comme `suivi de` les écrirait (§ 4.4). Le traducteur peut les **déplacer** : « , Zahlung: {1}. ». C'est le seul moyen de changer l'ordre des mots ; sans lui, l'ordre est celui du code. Une traduction qui oublie un trou, en invente un, ou en écrit un trop grand : refus à la compilation (« « , en {1}. » a 1 trou : la traduction allemande en a 2. »).
- Le texte suivant (§ 4.7) lu par un courriel (§ 22.27) est un gabarit du même genre : ses `{prénom du patient}` deviennent `{1}` dans la clé, et la colonne `Où` dit « 1 = prénom du patient ».
- Les valeurs permises s'y traduisent comme n'importe quel texte français (`à payer`, `espèces`). La base garde la valeur française ; `Si le paiement = « à payer »` ne change pas. Une saisie par menu affiche la traduction et rend à la machine la valeur française ; deux valeurs d'un même champ qui auraient la même traduction : refus.

### 3.3 Choisir la langue

1. **Par l'application** : la langue de départ (3.1) ; ou, pour un essai ou un script, la variable d'environnement `GRYM_LANGUE` et l'option `--langue allemand` de `grym servir`, `grym lancer` : prises **seulement** si l'application la nomme.
2. **Par l'utilisateur connecté** (§ 16.20) : un champ reconnu **par son nom**, comme les quatre champs de la messagerie (§ 22.27) :

```
Un utilisateur, conservé, a :
    un nom (texte), unique,
    un mot de passe (mot de passe),
    une langue (« français », « allemand » ou « italien »), facultative.
```

   *(Amendement de l'étape 6, grammaire 3.153 : les autres champs d'un utilisateur sont facultatifs (§ 16.20), une valeur de départ y est refusée ; un utilisateur sans langue a la langue de départ.)*

   Après la connexion, la langue de session est celle de `la langue de l'utilisateur connecté`, si l'application la parle ; sinon, la langue de départ, sans refuser la connexion (se faire refuser l'entrée pour une langue serait pire que le français). Les questions de la connexion elle-même (« Nom d'utilisateur ? ») se posent dans la langue de départ : on ne connaît pas encore l'utilisateur.
3. **Par document** : la langue du **destinataire**, pas celle de l'employé qui clique.

```
Ouvrir le document de quittance, dans la langue du patient de la q.
L'exemplaire de la q devient le document de quittance, en allemand.
Envoyer un courriel à l'adresse du patient, avec l'objet « Votre séance », depuis le cabinet conservé,
    dans la langue du patient, et le texte suivant :
        Bonjour {prénom du patient}, …
Exporter les séances conservées dans « seances.csv », dans la langue du patient.
```

   `, en allemand` et `, dans la langue de x` s'écrivent après un document (valeur ou `Ouvrir`/`Enregistrer`), un courriel, un export. `x` est un texte qui nomme une langue de l'application (un champ `une langue (…)` du patient). Sans l'une ou l'autre : la langue de session.
   Bloc, pour tout le reste (étape 7) : `Dans la langue du patient de la q :` puis des phrases en retrait ; la langue revient à celle de la session à la sortie du bloc, et à chaque échec rattrapé.

### 3.4 Un exemple complet : la quittance de Praxis en allemand

Ce qui change dans `projets/Praxis/Praxis` (le document de quittance, ligne 832, ne change pas) :

```
L'application parle français, allemand et italien.
Les traductions se lisent dans « traductions.csv ».
```
`données.grym`, entité du patient (champ nouveau : « donne-lui une valeur de départ », § 16.7) :
```
    une langue (« français », « allemand » ou « italien »), « français » au départ,
```
`Praxis.grym`, `Pour quittancer une séance` (ligne 1469 ; les deux `devient le document de quittance` et `Ouvrir le document de quittance`, vers 1473 à 1486) :
```
        L'exemplaire de la q devient le document de quittance, dans la langue du patient de la séance.
        Ouvrir le document de quittance, dans la langue du patient de la séance.
```
`actions.grym` 468, la mention du moyen :
```
    Rendre la traduction de « , en {1}. » avec le moyen de la pièce.
```
`traductions.csv`, extrait (généré par `grym textes`, rempli par le traducteur ; l'italien reste à faire) :
```
Français;Allemand;Italien;Où
Quittance;Quittung;;Praxis.grym:832
Reçu de;Erhalten von;;Praxis.grym:836
N° ;Nr. ;;Praxis.grym:841
Séances;Behandlungen;;Praxis.grym:842
Nom du soin;Name der Behandlung;;libellé du champ « nom du soin »
Code tarifaire du soin;Tarifcode;;libellé du champ « code tarifaire du soin »
Montant reçu : CHF ;Erhaltener Betrag: CHF ;;Praxis.grym:844
, en {1}. ;, Zahlung: {1}.;;actions.grym:468 (1 = le moyen de la pièce)
espèces;bar;;valeur permise de « moyen »
Pour acquit, ;Zur Quittung, ;;Praxis.grym:845
```
Ce que l'on obtient pour un patient germanophone : « Quittung » en titre, « Erhalten von » avant son adresse, « Nr. … » et la date en allemand par `en toutes lettres` (« Freitag, 16. Oktober 2026 », forme à valider par un germanophone), les titres de colonnes traduits, le montant au style de la langue (§ 4.1 étendu), « , Zahlung: bar. ». Les noms, adresses, soins, prix viennent de la base et ne bougent pas. Le titre « Séances » du journal (ligne 872) est le même texte français : une seule traduction pour les deux. Une cellule restée vide (l'italien ici) s'affiche en français, et `grym verifier` la liste.
La QR-facture (`la section paiement de la charge QR`, § 22.15, dessinée par `atelier/rapport.cpp` 179 à 233) change de langue elle aussi : ses intitulés viennent de SIX (le commentaire de `rapport.cpp` cite l'annexe C pour les intitulés français ; les versions allemande, italienne et anglaise ne sont pas lues ici). Ils ne passent pas par le catalogue du développeur : ils sont dans la table livrée (§ 4.5).

### 3.5 Forme compacte (art. 4)

`_langues français allemand italien`, `_traductions « traductions.csv »`, `_en_allemand « Facture » « Rechnung »`, `_passer_langue allemand`, `_passer_langue utilisateur.langue`, `_langue_de_application`, `_traduction « , en {1}. » _avec moyen`, `_document de_quittance _langue utilisateur.langue` (après le document), `_langue_de patient.langue` (bloc, avec `_fin`). Forme canonique : l'imprimeur écrit toujours `dans la langue de` et `en allemand`, jamais d'autre tournure ; les noms de langue sont des mots de l'imprimeur et de la coloration, pas des mots réservés.

### 3.6 Refus et messages

- « `L'application parle` : une langue connue est attendue, « allemand » : français, allemand, italien ou anglais. »
- « `L'application parle` s'écrit une fois, au premier niveau, avant tout affichage. »
- « Le catalogue « traductions.csv » n'a pas de colonne « Allemand » : Français, Italien. »
- « « traductions.csv » ligne 14 : 3 cellules pour 4 colonnes. » (comme § 15.5)
- « « traductions.csv » ligne 9 : un caractère de commande (U+001E) ne se met pas dans un texte affiché. » (§ 5)
- « « Facture » est traduite deux fois en allemand : … » ; « « , en {1}. » a 1 trou : la traduction allemande en a 2. »
- « Une langue (« français », « allemand ») ne se dit pas « roumain » : l'application parle français, allemand et italien. » (valeur d'un champ hors des langues offertes, à la saisie)
- Sans `L'application parle` : « `, en allemand` demande `L'application parle …` en tête du programme. »

## 4. L'architecture

### 4.1 Le noyau de la langue : `src/langues.c`, `src/langues.h` (nouveaux)

- Table des quatre langues : nom, code, `mois[12]`, `jours[7]`, ordre et ponctuation de `en toutes lettres` (français « vendredi 16 octobre 2026 », « 1er » ; allemand « Freitag, 16. Oktober 2026 » ; italien « venerdì 16 ottobre 2026 » ; anglais « Friday 16 October 2026 », ordinaux anglais à part), mots `vrai`, `faux`, `absent`, `oui`, `non`, style de nombres. Remplace les trois tables `MOIS` et `JOURS_SEMAINE`. Les formes allemande, italienne et anglaise sont de ma main, **non vérifiées** : à faire relire avant livraison.
- Nombres : l'usage suisse n'est pas le même d'une langue à l'autre (le style actuel : apostrophe et virgule). Source à lire avant de coder : CLDR, données `de_CH`, `fr_CH`, `it_CH` (cldr.unicode.org) et les directives de rédaction de la Confédération ; **non lues ici**. Hypothèse à confirmer : l'allemand de Suisse écrit `1'234.50`. Si oui, un style de plus (`Les nombres s'affichent à la suisse allemande.`, `_style _suisse_allemande`), ajouté à `vm.c` 5899 et à `docs/grammaire.md` § 4.1.
- `langue_session`, `langue_rendu` : deux entiers dans `Machine`. `langue_rendu` vaut `langue_session` sauf dans une portée explicite (§ 4.2). Les fonctions de formatage reçoivent la langue en paramètre : aucun état caché. Seule exception : `grym_dire` (§ 4.4) lit une variable globale `langue_messages`, posée par la machine à chaque changement de langue (un processus, une machine à la fois, § 2.1).
- `src/libelles.c` (nouveau) : `capitale`, `pluriel_classe`, `libelle_nouveau` sortent de `vm.c` et prennent des paramètres simples (nom, féminin, pluriel déclaré), pour que `grym textes` (hors machine) refasse les **mêmes** libellés que la machine. Non vérifié : si les `ClasseVM` naissent avant la première phrase exécutée (sinon, l'extraction passe par l'arbre, `arbre.h`).

### 4.2 Bytecode et machine

- Instructions nouvelles, au registre de `bytecode.h` / `bytecode.c` (nom, vérification, table des fonctionnalités de `bytecode.c` 645 qui compte 68 entrées « sans … » : on ajoute `(69) sans langues`, pour qu'une machine ancienne refuse le bytecode neuf avec un message plutôt que de l'exécuter de travers ; `VERSION_FORMAT` monte) :
  - `LANGUES` (opérande : constante texte, noms séparés comme `SIGLES`) : les langues de l'application. Posée au démarrage.
  - `CATALOGUE` (opérande : constante texte, le tableau compilé : clé U+001F traductions par langue, U+001E entre lignes). Les séparateurs sont déjà ceux de la machine ; le chargeur interdit tout caractère de commande dans une traduction (§ 5).
  - `TRADUIRE` : dépile un texte, empile sa traduction dans `langue_rendu` (le texte lui-même sans entrée ou en français). Le compilateur l'émet après chaque constante littérale d'une position « visible » (§ 2.2, tableau) et pour `la traduction de`.
  - `GABARIT` (opérande : nombre de trous) : dépile les valeurs, la clé, remplit les `{n}` de la traduction.
  - `LANGUE` (dépile un texte, vérifie qu'il nomme une langue offerte, sorte `langue`, pose `langue_rendu` et son ancienne valeur sur une petite pile) et `LANGUE_FIN` (la rend). Au point d'échec rattrapé (`vm.c` 9839, où `restaurer_photo` rend l'état) et au début de chaque événement : `langue_rendu = langue_session`. Même chemin pour une action qui échoue : rien ne reste en mode allemand.
  - `PASSER_LANGUE` : pose `langue_session`.
- `I_ECRAN_OUVRIR` (`vm.c`) : chaque `texte` d'élément, titre, indication, unité, confirmation, confirmation_mot passe par la même fonction `traduire(m, clé)` en construisant l'`EcranVM`. **L'identité d'un élément reste son rang** (les événements arrivent avec `ev.element`, vérifié aux lignes 5266 et suivantes) et son texte français d'origine est gardé à côté (`textes_source`) pour que les gestes d'un scénario (`I_GESTE`, § 9.7) et les crochets d'essai (`clic=Enregistrer`, `serveur.c` 1929 ; `execution.cpp` 2077 et 2260) trouvent le bouton par son nom français quelle que soit la langue affichée.
- `I_ECRAN_TEXTE` (7093) : le texte calculé est déjà une chaîne `suivi de` ; ses morceaux littéraux ont été traduits à leur évaluation.
- `texte_valeur` ne change pas. Une fonction nouvelle, `texte_a_lire(m, v)`, sert aux **frontières** : cellules de listes (`ecran_lignes`, `vm.c` 4862, 4880, 5060), valeurs de zones (`ecran_valeurs`), fiche, `Afficher`. Elle écrit `vrai`/`faux`/`absent` et les valeurs permises dans la langue de rendu, et la date en `jour.mois.année` (les trois langues suisses l'écrivent ainsi, non vérifié pour l'anglais). **Règle de sûreté** : `suivi de`, `{...}`, `vaut`, `devient` et les clés ne changent jamais avec la langue de **session** ; leur style de nombres ne suit la langue qu'à l'intérieur d'une portée explicite (`, en allemand`, `, dans la langue de …`, `Dans la langue de …`). Cause : le texte d'un `suivi de` se range en base comme clé (§ 4.4, « le texte obtenu est celui qu'un lecteur voit, aussi dans une clé rangée en base ») ; un employé qui change de langue ne doit pas changer une clé. La seule tournure de valeur sensible à la langue de session est `en toutes lettres` ; elle est explicite dans le source, le développeur sait ce qu'il fait ; un avertissement de `grym verifier` quand elle se range dans un champ conservé est un suivi possible.

### 4.3 Analyse, compilation, outils

- `analyseur.c` : `phrase()` reconnaît `L'application parle …`, `En <langue>, « … » se dit « … »`, `Les traductions se lisent dans « … »`, `Passer l'application …`, `la traduction de « … » [avec …]`, `, en <langue>` / `, dans la langue de x` après un document, un courriel, un export ; `la langue de l'application`. Tout par position : aucun mot réservé (art. 13.2).
- Liste de contrôle du mainteneur (`docs/mainteneur.md`, § 4.10) : `arbre.h/.c`, `analyseur.c`, `imprimeur.c` (forme canonique), `compact.c`, `compilateur.c`, `bytecode.h/.c`, `vm.c`, `docs/vm.md`, coloration (`coloration.cpp`, VS Code).
- `compilateur.c` : lit `traductions.csv` (chemin résolu comme `Utiliser`, § 21.3 : dans le projet, jamais ailleurs), range le catalogue (`CATALOGUE`), repère les positions visibles et émet `TRADUIRE`. Compare les trous des gabarits.
- `grym.c` : nouvelle commande `grym textes app.grym [--langue allemand] [--manquants]` : écrit sur la sortie standard le tableau (clés, traductions déjà connues, colonne `Où`) ; jamais par-dessus un fichier (« jamais écrasé », § 15.2). Une clé du fichier qui n'est plus dans le programme est écrite en dernier, marquée `périmé` : le traducteur et le développeur décident, rien n'est deviné (pas de rapprochement flou : art. 4, déterminisme).
- `grym verifier` : avertissements « 37 textes sans traduction en allemand (liste) » ; sort 0 avec des avertissements (comportement actuel du § 11.3) ; option `--langues-completes` pour la livraison et l'intégration continue : erreur s'il en manque. Avertit aussi : une traduction identique au français (parfois voulue : « Twint »), une traduction plus de deux fois plus longue que le français (le seuil est un choix, pas une mesure) : un bouton déborde.
- Atelier : un panneau « Traductions » (nouveau fichier `src/atelier/traductions.cpp`) : tous les textes, une colonne par langue, filtre « sans traduction », compteur par langue dans la barre d'état, double-clic = saute à la ligne du source, édition en place qui écrit le CSV, signalement des trous manquants. C'est le même calcul que `grym textes`.

### 4.4 Les messages de la machine (4)

Lesquels atteignent l'utilisateur final : ceux d'un **geste de saisie ou d'enregistrement**, de la **connexion**, et ceux que le développeur laisse passer par `le motif de l'échec` (Praxis : 16 emplois, Drogman : 4, Écoutille : 8, grep). Famille par famille, vérifiés dans le code :
- saisie d'une zone : `lire_reponse` (`vm.c` 1691 : nombre entier, date, heure, année, oui/non), `verifier_type_champ` (2476, 2483 : valeur permise), `hors_bornes` (4722 : quatre gabarits « a de … à … caractères »), 8317 ;
- zones obligatoires : « Remplis « %s » : cette zone est obligatoire. » (6753, 9674), « Remplis les zones obligatoires : … » (6765) ;
- enregistrement : champ sans valeur (`base.c` 2369), unicité (2343, 2346, 2459, 2462), suppression refusée par un lien (2753, 2755), objet déjà conservé (`vm.c` 6580), champ vide (`vm.c` 5712, 9679) ;
- connexion : « Nom ou mot de passe faux. », « Cinq essais sans connexion : le programme s'arrête. », « Au moins huit caractères. » (`serveur.c` 2264) ;
- échecs d'entrée-sortie rattrapés puis montrés : fichier, réseau, commande (`Fichier « %s » introuvable ou illisible.`, `vm.c` 1515 ; réponses de serveurs étrangers, intraduisibles).
Je compte une trentaine de familles : estimation de lecture, pas un compte. L'étape 4 la rend exacte par un essai.
Lesquels ne concernent que le développeur : tout `analyseur.c` (401 `grym_formater`, 631 erreurs), `compilateur.c`, `lsp.c`, `grym.c`, les messages de migration (`base.c` 1857, 2019), les avertissements. Ils restent en français, la langue du développeur (charte, art. 8 : au tutoiement, à la position du fichier). Les erreurs de programmation qui arrivent quand même à l'utilisateur (« Division par zéro. », `vm.c` 1272) restent en français, **enveloppées** quand la langue n'est pas le français : « Fehler im Programm (Meldung für den Entwickler) : Division par zéro. ». On n'invente pas 250 traductions que personne ne lira, et on ne cache rien.
Mécanisme : `grym_dire(fmt, ...)` et `grym_echec_dire(sorte, fmt, ...)` (dans `texte.c`) remplacent `grym_formater` / `grym_echec` sur ces sites seulement. En français : identiques, octet pour octet (aucun essai existant ne bouge). Autrement : cherche `fmt` dans une table livrée (`src/messages.c`), formate d'abord chaque argument selon les conversions du `fmt` français (`%s %d %ld %lu %c %.*s`, vérifiées par grep sur ces sites avant de figer la liste), puis remplit la traduction où `{1}`, `{2}` désignent les arguments, dans l'ordre du français ; un `{n}` peut manquer ou se répéter (les arguments d'accord, comme « e » ou « une autre », s'ignorent). La sorte reste posée par `grym_echec_poser` : **la sorte ne change pas d'une langue à l'autre**, c'est elle qui décide (art. 13.4). Un argument qui nomme une entité ou un champ passe par `grym_nom` : le libellé traduit du catalogue, tel quel, jamais décliné.

### 4.5 Le chrome des interfaces

`src/chrome.c` (nouveau) : une table `chrome[ID][langue]` à identifiants (`CH_ANNULER`, `CH_ENVOYER`, `CH_OBLIGATOIRE`, `CH_SECTION_PAIEMENT` …), pas à clés françaises : ces textes ne sont pas dans le programme. `serveur.c`, `console.c`, `aiguilleur.c` et le C++ de l'atelier (`vue_ecran.cpp`, `rapport.cpp`, `execution.cpp`) l'appellent ; l'atelier et l'application fabriquée lient déjà le cœur C. Dans `serveur.c`, `lang="…"` des trois pages (699, 732, 1449) et le sens des champs de date. Dans `vue_ecran.cpp` : `QLocale(French, Switzerland)` des lignes 934 et 988 prend la langue de session (tri et calendrier). Pour les PDF, `document_html` (3605) écrit `lang` et `rapport.cpp` (253, 262) le lit dans `page_html`, sans changer la signature de `rendre_pdf` : la machine donne une page HTML, l'interface en lit la langue. Intitulés de la QR-facture : voir 3.4, à copier de l'annexe C de SIX dans les quatre langues, **à lire** (non lue ici pour de, it, en).

### 4.6 Ce que la base range

Rien de nouveau. Le champ `une langue` d'un patient ou d'un utilisateur est un champ ordinaire (valeurs permises, § 16.15, ou texte) ; son ajout à une entité déjà peuplée suit la migration du § 16.7 (valeur de départ obligatoire). Le catalogue est dans le bytecode, pas dans la base. L'exemplaire (`(fichier)`) d'une quittance déjà remise reste tel qu'il a été remis, dans sa langue ; pour le refaire dans une autre, le développeur garde la langue de remise dans la pièce (un champ de plus, à lui).

## 5. Sécurité et compatibilité (art. 13)

**Compatibilité.**
- Sources : aucun mot réservé. `L'application parle`, `se dit`, `se lisent dans`, `Passer l'application`, `la traduction de`, `dans la langue de`, `en allemand` ne comptent qu'ainsi placés ; un nom déclaré (`application`, `traduction`, `langue`) l'emporte. À éprouver par essais sur tous les programmes de `projets/` : aucun ne doit changer de lecture (Drogman utilise `la langue` et `langue` comme noms).
- Comportement : sans `L'application parle`, `GRYM_LANGUE` et `--langue` sont ignorés ; l'essai propre à ce chantier lance toute la suite de tests avec `GRYM_LANGUE=allemand` et exige zéro différence.
- Bytecode : hors promesse (art. 13.5) ; la table des fonctionnalités le fait refuser par une machine ancienne.
- Base : aucune écriture nouvelle ; une valeur permise n'est jamais traduite en base.
- Sorte d'échec `langue` : une sorte qui s'ajoute (art. 13.4). Les messages sont hors promesse (art. 13.5) : réécrire une phrase de la machine orpheline sa traduction ; c'est pourquoi le catalogue de la machine vit dans le dépôt, avec un essai qui échoue si un `grym_dire` n'a pas ses entrées.
- Une exécution = une transaction : la langue n'est pas de l'état de base ; elle revient à celle de la session au point d'échec rattrapé (§ 4.2), donc un `Essayer` ne laisse pas un document en allemand dans la suite du français.

**Ce qui s'attaque.**
- Le catalogue est une entrée non fiable : un traducteur, un fichier reçu par courriel. Le chargeur refuse tout caractère de commande (U+0000 à U+001F) et les caractères d'inversion bidirectionnelle (U+202A à U+202E, U+2066 à U+2069) : les séparateurs U+001C à U+001F structurent les cellules, les étiquettes et les requêtes de la machine (`interface.h`, commentaires de `ecran_lignes` ; `base_chercher`), et une traduction ne doit pas pouvoir les forger. Longueur d'une traduction bornée (4 000 caractères, un choix, pas une mesure).
- Une traduction s'insère dans du HTML (`serveur.c`) et dans le HTML des PDF (`document_html`) comme le texte d'un développeur : par les fonctions d'échappement existantes (`html_echapper`, `echapper`). Non ré-audité ici fonction par fonction : l'essai de l'étape 2 met `<script>` et `&` dans une traduction.
- Les gabarits ne contiennent que des numéros de trous : une traduction n'exécute rien.
- Le chemin de `traductions.csv` suit `Utiliser` (§ 21.3) : pas de `..`, pas de chemin absolu.
- Les noms de langue d'un champ sont comparés à la liste de l'application : une valeur inconnue ne choisit jamais un fichier ni une table.
- Les mots à taper pour confirmer (`en tapant « effacer »`) sont traduits avec la question : ce que la machine compare est le mot affiché dans la langue du moment (`confirmation_mot`) ; un essai le vérifie en allemand.

**Ce qu'on refuse de faire.** Traduire à la volée par un service extérieur ; deviner la langue d'un patient (la fonction `la langue reconnue de t`, § 15.8, est une estimation et ne choisit pas la langue d'un document) ; suivre en silence la langue du système ou du navigateur (question 3) ; traduire un nom d'entité ou de champ dans le source ; garder des traductions orphelines par rapprochement flou.

### 5.4 Ce qui ne se traduit pas mécaniquement, et ce qu'on ne promet pas

- **Pluriels et genres.** `pluriel_classe` (4917) ne sait que le français (un s au premier mot) ; `libelle_nouveau` (4926) ne sait que « Nouveau/Nouvelle/Nouvel ». Aucun calcul pour les autres langues : le traducteur écrit la phrase entière (« Neue Behandlung »). Les messages à accord (« supprimé%s », « incomplète », « une autre », `base.c` 2343 à 2370) n'ont pas de traduction par pièces : la version allemande est une phrase **neutre** (« « Name » ist eindeutig : « Müller » gibt es schon. »), qui nomme l'entité par son libellé traduit sans article. On promet un message exact sur le fond, pas une phrase élégante.
- **Élisions.** `de x` / `d'x`, `que x` / `qu'x` (§ 4.4) restent des règles du français, sur le texte français. Une langue ne les a pas : le morceau traduit s'écrit sans ; si la valeur est insérée dans une phrase, on passe par un gabarit.
- **Ordre des mots** : celui du code, sauf par un gabarit `{n}`. Un morceau de `suivi de` est une unité (limite connue de toute traduction par fragments).
- **Tutoiement.** L'interface du projet tutoie (« tape », « réessaie »). En allemand : « du » ou « Sie » ? Décision par application, pas par la machine ; le chrome livré choisit « Sie » pour les documents et la saisie (à faire valider), le développeur écrit le reste.
- **Typographie.** « Montant : » prend une espace avant `:` en français et pas en allemand ; guillemets « » ou „ “ ; apostrophe `'` et `’` : à la charge du traducteur dans ses propres textes ; les messages livrés les respectent par langue.
- **Orthographe suisse.** Pas de `ß` en Suisse (« Grüsse ») : le traducteur le sait ; la machine n'y touche pas.
- **Tri, majuscules.** Le tri des listes vient de SQLite et du collateur de Qt (`fr_CH`, 934) ; `en majuscules` (§ 4.5) est écrit pour le français et ses voisines : le turc (« i » pointé) n'est **pas vérifié**. L'ordre alphabétique allemand (« ä » avec « a ») n'est pas vérifié non plus.
- **Écritures de droite à gauche** (arabe, persan, pachto, dans les valeurs de Drogman) : jamais l'interface en miroir. Les textes de données s'affichent comme Qt et le navigateur savent les afficher, non vérifié.
- **Langues non relues.** L'anglais : le mainteneur ne le lit pas ; l'anglais livré avec GrymoiR est marqué « non relu » tant qu'une personne qui le lit ne l'a pas validé. Priorité : allemand (clients réels), puis italien, puis anglais.
- **Le calendrier Qt** et les noms de mois du sélecteur de date du navigateur viennent du système ou du navigateur : dans le navigateur, on ne les commande pas.

## 6. Les étapes

Chaque étape : essais écrits avant le code (`tests/test_machine.c`, `PROG(source, sortie)` ; scripts sh dans un nouveau `tests/langues/`), un patch qui passe `make test`.

1. **Les langues et les dates.** `src/langues.c` (tables, remplace les trois `MOIS` et `JOURS_SEMAINE`), `L'application parle …`, `la langue de l'application`, `Passer l'application en …`, `GRYM_LANGUE`, `LANGUES`, `PASSER_LANGUE`, `en toutes lettres` et `texte_a_lire` (vrai/faux/absent) par langue, `lang` des pages de `serveur.c`. Essais : `PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher 16.10.2026 en toutes lettres.", "Freitag, 16. Oktober 2026")` ; le même sans la phrase : inchangé ; `GRYM_LANGUE` sans déclaration : sans effet (toute la suite relancée) ; langue non offerte : refus de sorte `langue`. Ne fait pas encore : aucun texte traduit, aucun catalogue.
2. **Le catalogue et les textes du développeur.** `En allemand, « X » se dit « Y ».`, `Les traductions se lisent dans « f.csv »`, `CATALOGUE`, `TRADUIRE`, traduction des éléments à `I_ECRAN_OUVRIR`, `Refuser`, `Signaler`, `Afficher`, repli français, `textes_source`, refus de doublons, de caractères de commande ; `grym textes`, `grym verifier` (textes manquants, `--langues-completes`) ; panneau « Traductions » de l'atelier (liste des textes sans traduction). Essais : un écran à trois boutons rendu en allemand ; un bouton cliqué par son nom français (`clic=Enregistrer`) en allemand ; `<script>` dans une traduction échappé ; CSV à cellule vide : repli. Ne fait pas encore : libellés déduits, valeurs permises, messages.
3. **Les libellés déduits et les valeurs permises.** `src/libelles.c`, traduction des libellés de zones, colonnes, fiches, « Nouveau X », « Total », « X : aucun », des valeurs permises à l'affichage et leur retour à la valeur française à la saisie ; `grym textes` les liste. Essais : fiche d'un patient en allemand ; `Si le paiement = « à payer »` toujours vrai pendant que la liste montre « zu bezahlen » ; deux valeurs de même traduction : refus. Ne fait pas encore : messages de la machine, documents par langue.
4. **Les messages de la machine.** `grym_dire`, `grym_echec_dire`, `src/messages.c` pour les familles du § 4.4 (allemand et italien d'abord, anglais marqué non relu), `grym_nom`, enveloppe des erreurs de programmation, chrome `src/chrome.c` pour `serveur.c`, `console.c`, `aiguilleur.c`. Essais : « Remplis « Nom » : cette zone est obligatoire. » en allemand à la saisie d'un écran ; l'unicité de `base.c` en allemand (neutre) ; sorte identique dans les deux langues (`Essayer … En cas d'échec de lecture`) ; un script `tests/langues/inventaire.sh` qui échoue si un `grym_dire` n'a pas ses quatre colonnes ou si un `grym_echec(` de `vm.c` écrit une sorte `lecture`, `saisie`, `absence` sans être classé. Ne fait pas encore : Qt, PDF.
5. **La langue de l'utilisateur et le chrome Qt.** Champ `une langue` d'un `utilisateur` reconnu, langue de session après `CONNEXION` (`vm.c` 2908), repli sans refus ; `vue_ecran.cpp` (calendrier et collateur, « Aucune valeur », « Obligatoire »…), `fenetre`/`execution` pour l'application fabriquée. Essais : `tests/connexion` étendu : deux utilisateurs, deux langues, une même session ; langue inconnue : départ ; non vérifié automatiquement : l'affichage Qt (essai manuel sur Mac, noté dans `docs/essais-sur-place.md`).
6. **La langue par document, par courriel, par export.** `, en allemand` et `, dans la langue de x` ; `LANGUE`, `LANGUE_FIN`, retour à la langue de session à l'échec ; `document_html` et l'export HTML écrivent `lang` ; `rapport.cpp` lit `lang` (pied « page 1 / 2 », « Édité le », intitulés de la section paiement, annexe C de SIX) ; le style de nombres de la langue de rendu. Essais : la quittance de Praxis (`tests/praxis`, un scénario de plus) rendue en allemand, avec ses libellés et sa date ; `Essayer` qui échoue au milieu d'un document allemand, suite en français ; courriel en allemand avec `faux_smtp.py` (déjà dans `tests/`).
7. **Les gabarits et le bloc.** `la traduction de « … {1} … » avec …`, le texte suivant d'un courriel traduit en gabarit, `Dans la langue de x :` (bloc), compte des trous, déplacement des trous. Essais : « , en {1}. » traduit « , Zahlung: {1}. » ; trou oublié : refus ; bloc, sortie, échec : langue rendue. Ne fait pas : les langues à ordre imprévu au-delà des trous.

## 7. Les questions qui changent la logique du langage

1. **Quelle langue pour un document ou un courriel sans choix explicite ?**
   (a) La langue de session de la personne qui agit. (b) La langue de départ de l'application. (c) Un refus : le développeur doit dire la langue (`, en français`).
   Recommandation : (a). Ce que l'employé voit à l'écran, il l'imprime. Praxis écrit `, dans la langue du patient` là où cela compte ; (c) est le plus sûr mais casse le confort de l'application unilingue.
2. **Quelle est la clé du catalogue ?**
   (a) Le texte français tel qu'écrit, une traduction par langue (lisible, concis, principe 3). (b) Un identifiant que le développeur écrit à chaque texte (`[bouton enregistrer]`) : stable quand on corrige une faute, mais pèse sur chaque bouton. (c) Texte français et contexte facultatif.
   Recommandation : (a) maintenant ; (c) plus tard si deux « Fermer » le réclament. Corriger une faute dans le français orphelinera la traduction : `grym textes` marque l'ancienne `périmé` à côté de la nouvelle, un humain recopie. Rien de flou.
3. **L'application suit-elle d'elle-même la langue du système ou du navigateur ?**
   (a) Non : langue de départ déclarée, puis langue de l'utilisateur. (b) Oui, par une phrase (`L'application parle … selon l'ordinateur.`). (c) Oui toujours.
   Recommandation : (a). « Même programme, même base, mêmes réponses » (art. 13.3) : une entrée cachée (la langue du Mac d'un client) casserait la reproduction d'un défaut. (b) viendra si un client le réclame.

## 8. Ce qui reste hors du chantier

- **Traduire le langage, sa documentation, l'atelier, `grym`** et les messages du développeur : charte, art. 1 et 4.
- **Le romanche.** Non vérifié (mois, jours, usage), et aucun client.
- **Les langues à écriture de droite à gauche** et la mise en page en miroir.
- **Le changement de langue d'un écran déjà ouvert** (il se refait à la fermeture) ; une bascule en direct demande de reconstruire l'écran, `EcranVM` et l'interface.
- **La traduction des données saisies** (adresses, anamnèses, soins) : ce sont des données ; Drogman, qui traduit des entretiens turcs par DeepL, est une application à lui, pas une fonction du langage.
- **Les formes grammaticales calculées** (pluriel allemand, genre, déclinaison) : jamais promises (§ 5.4).
- **Le choix automatique de la langue du système**, tant que la question 3 ne le demande pas.
- **Les pluriels de ICU et leur syntaxe** (« 1 patient, 2 patients ») dans les messages à compteur : un seul gabarit neutre, sans pluriel, jusqu'à preuve d'un besoin ; source à lire avant d'aller plus loin : les règles de pluriel du CLDR, non lues ici.
- **Les intitulés des autres formats officiels** (justificatif de remboursement, facture électronique generalInvoice 5.0 dans `projets/Praxis`) : leur langue est fixée par leur spécification, non lue ici ; à examiner avant de promettre une facture électronique allemande.

## 9. Amendement du 6 décembre 2026

Décisions de Flaggstaff du 6 décembre 2026, puis choix de Claude marqués « choix de Claude ». Ce qui suit l'emporte sur les §§ 1 à 8 en cas d'écart.

### 9.1 Ce qui est voulu

- Traduire **l'interface** d'une application : boutons, libellés, titres, valeurs permises, dates, messages. Pas le contenu saisi : un nom, une remarque, une anamnèse restent tels que l'utilisateur les a tapés (choix « A » de Flaggstaff ; la traduction de données reste hors du chantier, § 8).
- Exemples donnés : L'HyperClap en anglais, Praxis en allemand.
- **Traduire facilement** : élément par élément, là où on le voit, dans l'atelier ; le tableur reste une voie possible, pas la seule.
- **Un bouton qui choisit la langue affichée**, dans l'application elle-même.
- Approche retenue (« go ») : traductions lues à la compilation et rangées dans le bytecode (§ 3.2, § 4.2). Écartées : les traductions rangées dans la base de l'application (chaque installation afficherait autre chose, un défaut ne se reproduit plus) ; `QTranslator` et les fichiers `.ts` (ne couvre ni `grym servir` ni la console, et l'atelier n'écrit que du GrymoiR).
- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet, à l'écran, en base, dans ses essais.

### 9.2 Le choix de langue dans l'application

```
L'écran d'accueil montre :
    un choix de langue,
    …
```

- Un élément d'écran nouveau, `un choix de langue` (forme compacte `_choix_langue`), sans texte entre guillemets : il propose les langues de `L'application parle …`, chacune écrite **dans sa propre langue** (« Français », « Deutsch », « Italiano », « English ») pour qu'on retrouve la sienne sans la lire dans une autre (choix de Claude). Il se place, se positionne et se range comme un bouton (§ 22.9, § 22.12 : aussi dans un menu).
- Sans `L'application parle …` : refus, « `un choix de langue` demande `L'application parle …` en tête du programme. » Avec une seule langue : refus, rien à choisir.
- Le geste **change la langue de la session et redessine sur-le-champ** tous les écrans ouverts, empilés compris. Ceci remplace l'exclusion du § 8 (« le changement de langue d'un écran déjà ouvert »). L'identité des éléments reste leur rang : un événement en cours ne voit rien changer. Point d'appui vérifié le 6 décembre : `ecran_texte(contexte, element, texte)` (`src/interface.h` 258) remplace déjà le texte d'un élément d'un écran ouvert. Non vérifié : le titre, les indications, les unités, les en-têtes de colonnes et les cellules (valeurs permises, dates) ; il faudra soit une entrée d'interface `ecran_retraduire`, soit fermer et rouvrir l'écran à l'identique (valeurs saisies gardées). À lire avant l'étape 4.
- Le geste ne passe par aucune transaction du programme et ne s'annule pas par Ctrl+Z (§ 22.30) : ce n'est pas une écriture du programme (choix de Claude).
- Dans un scénario (§ 9.7) : `On choisit l'allemand dans le choix de langue de l'écran d'accueil.` ; un essai lit l'écran dans la langue choisie, mais clique toujours un bouton par son nom français (§ 4.2, `textes_source`).

### 9.3 La mémoire du choix

- La machine range la langue choisie dans une table à elle, `grym_reglage (cle TEXT PRIMARY KEY, valeur TEXT NOT NULL)`, clé `langue`, comme `grym_echeance` ou `grym_courriel` (`src/base.c`). Le développeur n'écrit rien.
- Au lancement : langue rangée si l'application la parle encore, sinon langue de départ. Une langue rangée puis retirée de `L'application parle …` : départ, sans refus.
- Avec une connexion et un champ `une langue` sur l'utilisateur (§ 3.3, 2) : le choix écrit **ce champ**, et c'est lui qui compte à la connexion suivante (choix de Claude : la langue suit la personne, pas le poste).
- `grym servir --sessions` sans champ `langue` sur l'utilisateur : le choix vaut pour la session seulement et ne se range pas, la base étant partagée par tous les postes (choix de Claude).
- La langue vient de la base : même programme, même base, mêmes réponses (art. 13.3) tient toujours.
- `Passer l'application en allemand.` (§ 3.1) range aussi son choix ; la langue du système n'est **jamais** lue (question 3 du § 7, réponse a).

### 9.4 Traduire dans l'atelier

- Clic droit sur un élément dans l'aperçu de l'onglet Écrans, sur une valeur permise ou un champ dans l'éditeur de données : « Traduire… ». Un volet montre le texte français (lecture seule, tel qu'il s'affiche, libellé déduit compris) et une ligne par langue déclarée ; la place du texte (fichier et ligne) va dans la colonne `Où`.
- Le volet écrit dans `traductions.csv`, la **seule** source pour l'atelier (choix de Claude : un tableur et l'atelier lisent le même fichier, un traducteur extérieur n'est pas exclu). S'il n'existe pas, l'atelier le crée et ajoute la phrase `Les traductions se lisent dans « traductions.csv ».` en tête du programme. Les phrases `En allemand, « … » se dit « … ».` restent lisibles ; une même clé traduite aux deux endroits est refusée (§ 3.2).
- Le panneau « Traductions » du § 4.3 reste : tous les textes, une colonne par langue, filtre « sans traduction ».
- L'aperçu de l'onglet Écrans a son propre choix de langue (choix de Claude) : voir l'écran en allemand avant de fabriquer, pour qu'un bouton qui déborde se voie à l'œil.

### 9.5 Les questions du § 7, tranchées

1. Document ou courriel sans langue dite : (a), la langue de session (choix de Claude, d'après la recommandation ; à reprendre si Praxis le contredit).
2. Clé du catalogue : (a), le texte français tel qu'il s'affiche.
3. Langue du système : (a), jamais lue ; le choix se fait par l'application, l'utilisateur, ou le choix de langue (§ 9.2), et se garde (§ 9.3).

### 9.6 Les étapes, réordonnées

Premier résultat visible pour Flaggstaff à la fin de l'étape 4 : un écran de L'HyperClap en anglais et un de Praxis en allemand, basculés par le choix de langue.

1. Les langues et les dates (§ 6, 1).
2. Le catalogue et les textes du développeur (§ 6, 2), **plus** le volet « Traduire… » de l'atelier (§ 9.4).
3. Les libellés déduits et les valeurs permises (§ 6, 3).
4. **Le choix de langue, sa mémoire, la bascule sur-le-champ** (§§ 9.2, 9.3), **et le chrome** de Qt et du navigateur (§ 4.5, avancé depuis l'étape 5 : L'HyperClap est une application Qt, Jérémy verrait sinon « Aucune valeur » et le calendrier en français).
5. Les messages de la machine (§ 6, 4).
6. La langue de l'utilisateur connecté (§ 6, 5, sans le chrome).
7. La langue par document, courriel, export (§ 6, 6).
8. Les gabarits et le bloc (§ 6, 7).

### 9.7 Ce qui reste ouvert

- Les numéros de grammaire, d'atelier et de machine de cette session : trois sessions publient déjà, avec les restes 0, 1 et 2 de la division par 3 ; à fixer par Flaggstaff avant le premier patch.
- Les tables livrées (mois, jours, `vrai`/`faux`, chrome, messages) en allemand, italien, anglais : écrites par Claude, **non relues** par un locuteur. À faire relire avant de livrer à un client.
- Le style des nombres de chaque langue suisse (CLDR `de_CH`, `it_CH`) : non lu, toujours (§ 4.1).
