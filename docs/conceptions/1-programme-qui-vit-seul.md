# Le programme qui vit seul : échéances et dossier surveillé

Conception du 28 novembre 2026, sur la grammaire 3.49 et la charte 1.72. Rien n'est implémenté.
Les numéros de ligne cités ont été lus ce jour ; ils bougeront.

## 1. Thèse

Un programme GrymoiR agit aujourd'hui quand un humain clique. Ce chantier lui donne deux déclencheurs locaux : l'heure
(`Chaque jour à 7:00 :`) et l'arrivée d'un fichier (`Quand un fichier arrive dans « à traiter » :`). Pour qui : le
développeur seul qui livre une application de cabinet, et ses clients qui n'ouvrent pas l'application tous les jours.
Les projets du dépôt bricolent déjà ce manque : Praxis sauvegarde « une fois par jour, à l'ouverture » grâce au champ
`dernière sauvegarde` du cabinet, Écoutille envoie son résumé du jour depuis une minuterie de 5 secondes qui compare
`le jour de dernier résumé`, Drogman copie sa base de la même façon. Chacun réinvente « dernière exécution » ; le langage
doit la tenir lui-même, une seule fois, dans la base.

## 2. Ce qui existe déjà et qu'on réutilise

Vérifié dans le code :

- **La minuterie d'écran** (grammaire § 22.2, 3.03). `minuterie()` dans `src/analyseur.c` (l. 10899), appelée quand une
  phrase commence par `toutes les` (l. 12738). Elle exige `dans l'écran …` (l. 10920) : la forme sans écran est libre.
  Nœud `P_QUAND` de forme 10, nom interne `quand minuterie dans l'écran X`, une seule par écran.
- **Les règles commencent par `Chaque`** (`regle()`, appelée l. 12985) et exigent une entité conservée
  (`entite_conservee`, message « Après « Chaque », une entité conservée … »). `Chaque jour à 7:00` est donc refusé
  aujourd'hui : aucun programme accepté ne change de sens.
- **`Quand`** passe par `quand()` (l. 10969), qui refuse tout ce qui n'est ni `Quand on`, ni une écoute (« « Quand on … »
  attendu »). `Quand un fichier arrive` est donc libre.
- **Les rangs** `1er`, `3e` : jeton `J_ORDINAL` (`src/lexeur.c`, l. 508 à 520). `Le 1er de chaque mois` se lit sans
  toucher au lexeur.
- **Le mode scénario du compilateur** (`compilateur_mode_scenario`, `declaration_de_scenario`, `compiler()`,
  `src/compilateur.c` l. 2208 à 2268) : il garde les déclarations et les créations de premier niveau (l'état de départ,
  3.12), compile le scénario en action et l'appelle depuis le bloc 0. C'est le modèle exact d'une échéance.
- **Le code d'événement aiguillé par le code compilé** : `I_ECRAN_ATTENDRE` empile un code (30001 pour la minuterie,
  `src/vm.c` l. 7452 ; `src/compilateur.c` l. 2053), le bloc compilé choisit l'événement. Même mécanique ici.
- **Une exécution, une transaction** : `machine_executer` (`src/vm.c` l. 5346) ; `base_commencer` ouvre par
  `BEGIN IMMEDIATE` (`src/base.c` l. 1071), avec une attente de 2 s (`sqlite3_busy_timeout`, l. 992) et
  `PRAGMA data_version` pour savoir qu'un autre programme a écrit (l. 1093).
- **`aujourd'hui` et `maintenant`** sont lus une fois au début de `machine_executer` (`src/vm.c` l. 5624 à 5629) ;
  `m->jour_fixe` (l. 297) les remplace dans un scénario, posé par le geste forme 10 de `I_GESTE` (l. 8146, 3.21).
- **Le refus des écrans sans fenêtre** (`src/vm.c` l. 5359) et **`iface.disponible`** (l. 2859) : une question sans
  personne échoue déjà avec un message (« Aucune entrée : la question ne peut pas être posée ici. », § 9.7).
- **Les tables internes nées au premier besoin** : `grym_journal` (`base_journaliser`, `src/base.c` l. 3901),
  `CREATE TABLE IF NOT EXISTS` dans la transaction, sans changer `BASE_FORMAT` (2, `src/base.h` l. 73). Les tables des
  entités s'appellent `e X` (l. 444) : un préfixe `grym_` neuf ne les touche pas.
- **L'aiguilleur** (`src/aiguilleur.c`) : boucle `poll` d'une seconde dans `aiguilleur_servir` (l. 788), `veiller()`
  (l. 493) qui ramasse les sessions mortes, `lancer_session` par `fork`/`execvp` (l. 338) ou `CreateProcessW` (l. 260),
  le mot de passe de la base passé par `GRYM_MOT_DE_PASSE_BASE` (`src/grym.c` l. 1037, lu par `src/vm.c` l. 475).
- **Le démarrage automatique** : `demarrage()` dans `src/grym.c` (l. 657) écrit `--plist`, `--systemd`, `--tache` ;
  le mot `servir` y est écrit en dur (l. 683 et 705).
- **L'interface Qt** (`src/atelier/execution.cpp` l. 833 à 842) fournit l'envoi web, le courriel, la transcription et la
  commande ; la machine y tourne dans un fil (`Travail`). La console et le navigateur refusent l'envoi web et le courriel
  (§ 22.18, § 22.27) et n'ont pas de transcripteur (§ 15.8).
- **Docs** : grammaire § 9.7 (scénarios, `On est le`, `On voit l'erreur`), § 14.3, § 14.7, § 16.6, § 16.14, § 16.19,
  § 16.20, § 22.2, § 22.3, § 22.22 ; `docs/v2.md` § 11 et § 12.

Exemples réels relus : Praxis (`Pour archiver les données`, `Praxis.grym` l. 159 ; `Relire les réservations` à
l'ouverture, l. 2929 ; `Pour relancer une créance`, l. 1487, qui ouvre un document), Écoutille (`Toutes les 5 secondes
dans l'écran de veille`, `Écoutille.grym` l. 1643, et son commentaire : « un courriel refusé ne se retente pas toutes
les 5 secondes »), Drogman (`Pour archiver les données`, `Drogman.grym` l. 421).

## 3. Le langage

### 3.1 Exemple complet

```
Remarque : chaque matin de semaine, les factures échues depuis trente jours reçoivent leur rappel, prêt à imprimer.
Chaque jour ouvrable à 7:00 :
    La limite vaut la date prévue − 30.
    Pour chaque facture conservée dont l'état ≠ « réglée » et la date ≤ la limite :
        Préparer le rappel de la facture.

Toutes les 15 minutes :
    Relire les réservations.

Chaque jour à 20:00 :
    Archiver les données.

Le 1er de chaque mois à 6:00 :
    Facturer les abonnements du mois de la date prévue.

Quand un fichier arrive dans « ~/Documents/Drogman/à transcrire » :
    Le e vaut un nouvel entretien :
        Le titre vaut le nom de fichier du fichier arrivé.
        L'enregistrement vaut le fichier arrivé.
    Conserver le e.
```

Les phrases du corps existent déjà ; `Préparer le rappel`, `Facturer les abonnements` et l'entité `entretien` sont
schématiques. `Préparer le rappel` est `Relancer une créance` (Praxis l. 1487) sans sa dernière phrase : il fabrique
l'exemplaire du rappel (`L'exemplaire du r devient le document de rappel.`) sans l'ouvrir, puisque personne ne regarde.

### 3.2 Les tournures

Toutes au premier niveau, suivies de `:` et d'un bloc, comme un événement. Elles se lisent comme une action sans
paramètre (§ 9.2).

| Forme littéraire | Quand | Forme compacte |
|---|---|---|
| `Chaque jour à 7:00 :` | tous les jours à 7:00 | `_chaque_jour 7:00` |
| `Chaque jour ouvrable à 7:00 :` | du lundi au vendredi (§ 14.6 : fériés non retirés) | `_chaque_jour_ouvrable 7:00` |
| `Chaque lundi à 8:00 :` (de `lundi` à `dimanche`) | une fois par semaine | `_chaque_semaine lundi 8:00` |
| `Chaque heure :` | à chaque heure pile | `_chaque_heure` |
| `Toutes les 2 heures :` | 0:00, 2:00, 4:00… | `_toutes_les 2 _heures` |
| `Toutes les 15 minutes :` | 0:00, 0:15, 0:30… | `_toutes_les 15 _minutes` |
| `Le 1er de chaque mois à 6:00 :`, `Le 15 …` | une fois par mois | `_chaque_mois 1 6:00` |
| `Quand un fichier arrive dans « à traiter » :` | à l'arrivée d'un fichier | `_quand_arrive « à traiter »` |

Le bloc compact se ferme par `_fin`, comme une action. `_toutes_les` existe déjà pour la minuterie
(`src/compact.c` l. 2354) : sans `_dans`, c'est une échéance.

**Les intervalles tombent juste.** Un intervalle part de minuit, heure locale : `Toutes les 15 minutes` bat à 0:00,
0:15, 0:30. On n'accepte que ce qui divise l'heure ou le jour : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 ou 30 minutes ; 1, 2,
3, 4, 6, 8 ou 12 heures. Ainsi deux postes, ou un poste redémarré, comptent les mêmes occurrences. La minute est la
plus petite unité : une échéance n'est pas une minuterie.

**Le jour du mois.** De 1 à 31 ; le 29, le 30 et le 31 tombent le dernier jour d'un mois plus court, selon la règle du
§ 14.2 (le 31.01 + 1 mois donne le 28.02). `Le 31 de chaque mois` dit donc « le dernier jour ».

**Les heures d'été et d'hiver.** Heure locale de l'ordinateur. Une heure qui n'existe pas (2:30 le jour du passage à
l'heure d'été) se joue à la première minute qui existe ensuite ; une heure qui existe deux fois (2:30 en octobre) se
joue une fois, puisque l'occurrence porte le jour et l'heure locaux (§ 4.3 ci-dessous).

### 3.3 Ce que le corps voit

- **Comme un scénario** (§ 9.7) : les déclarations du programme, son état de départ (ses créations de premier niveau,
  exécutées avant le bloc), et ses formules. Jamais les variables d'une application ouverte : une échéance est une
  exécution à part, qui donne le même résultat qu'elle tourne dans le service ou à côté de l'application (charte,
  art. 13.3). Une variable du programme nommée dans le bloc : « « total » est une variable du programme : une échéance
  ne la voit pas. Crée-la dans le bloc, ou lis la base. »
- **`la date prévue`, `l'heure prévue`** : le jour et l'heure de l'occurrence jouée. Ils diffèrent d'`aujourd'hui` et de
  `maintenant` quand l'occurrence est rattrapée (§ 4.3). Seulement dans une échéance au temps : « « la date prévue » ne
  vaut que dans une échéance (« Chaque jour à 7:00 : »). » ; dans un dossier surveillé : « Un fichier arrivé n'a pas de
  date prévue : « aujourd'hui » suffit. » Un nom déclaré `date prévue` l'emporte (aucun mot réservé).
- **`le fichier arrivé`** : un `(fichier)` (§ 15.1), ses octets lus, son nom par `le nom de fichier de` (§ 15.3).
  Seulement dans `Quand un fichier arrive`.
- **`aujourd'hui` et `maintenant`** : l'horloge, lue une fois au début, comme toute exécution (§ 14.3, § 14.7).
- **`l'utilisateur connecté`** est absent (§ 16.20) ; le journal (§ 16.19) signe ses lignes « échéance « chaque jour à
  7:00 » », sauf `Signer le journal avec …`.
- **`Afficher` et `Signaler`** s'écrivent dans le journal du veilleur (§ 4.2), comme hors écran (§ 22.22). Pour prévenir
  l'utilisateur, le programme conserve un objet que son accueil montre.

### 3.4 Les refus, à l'analyse

- `Chaque jour :` : « Chaque jour à quelle heure ? « Chaque jour à 7:00 : ». »
- `Chaque heure à 7:00 :` : « « Chaque heure » bat à l'heure pile, sans « à » ; pour une heure fixe : « Chaque jour à
  7:00 : ». »
- `Toutes les 7 minutes :` : « 7 minutes ne tombent pas juste dans une heure : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 ou 30
  minutes. » (et la liste des heures pour `heures`).
- `Toutes les 10 secondes :` sans écran : « Une échéance se compte en minutes : « Toutes les 10 secondes » ne vaut que
  dans un écran ouvert (« Toutes les 10 secondes dans l'écran de veille : »). »
- `Le 32 de chaque mois à 6:00 :` : « Un jour du mois va de 1 à 31 ; le 29, le 30 et le 31 tombent le dernier jour des
  mois plus courts. » ; `Le 1 de …` s'accepte et la forme canonique écrit `Le 1er`.
- Deux fois la même échéance : « « Chaque jour à 7:00 » existe déjà (ligne 12) : réunis les deux blocs. » (comme « L'écran
  de veille a déjà sa minuterie », l. 10932).
- Le dossier par une expression : « Le dossier s'écrit entre guillemets, tel quel : « Quand un fichier arrive dans « à
  traiter » : ». » (il est la clé de l'échéance, il doit être connu à l'analyse).
- Dans le bloc, une question (`Demander`, `la réponse à`, `Saisir`) : « Une échéance ne pose pas de question : personne
  n'est devant l'écran. »
- Dans le bloc, `Ouvrir` un écran, une fiche ou un document : « Une échéance n'ouvre rien : personne ne le verrait.
  Fabrique le document et range-le : « L'exemplaire du r devient le document de rappel. » »
- `de l'écran` : le refus existant hors d'un événement.
- Hors du premier niveau : le refus de `premier_niveau()`.
- **Départage avec les règles** : `Chaque` suivi d'une entité conservée reste une règle. Une entité nommée `jour` ou
  `heure` garde sa règle (`Chaque jour conservé vérifie :`), car la règle exige `conservé` après le nom.

### 3.5 À l'exécution

Une action appelée par l'échéance qui ouvre un écran ou pose une question échoue à sa ligne : « Personne n'est devant
l'écran : « Ouvrir » ne se fait pas dans une échéance. » L'échec suit le § 4.4. Les règles (§ 16.14) se vérifient à la
fin de l'échéance, comme à la fin d'un programme.

### 3.6 Les scénarios

```
Scénario « le rappel part à 7:00 » :
    Préparer une facture échue.
    On est le 15.03.2027 à 6:00.
    On attend jusqu'au 15.03.2027 à 7:05.
    Vérifier que le nombre de rappels conservés = 1.
    On rallume l'ordinateur le 19.03.2027 à 9:00.
    Vérifier que le nombre de rappels conservés = 2.

Scénario « un entretien arrive » :
    On dépose le fichier « essais/court.wav » dans « ~/Documents/Drogman/à transcrire ».
    Vérifier que le nombre d'entretiens conservés = 1.
```

- **`On est le 15.03.2027 à 6:00.`** étend le 3.21 : `maintenant` est fixé aussi. Sans `à`, rien ne change (`maintenant`
  reste l'horloge). Ce moment est la naissance des échéances du scénario (§ 4.3).
- **`On attend jusqu'au 15.03.2027 à 7:05.`** : l'ordinateur reste allumé. Chaque occurrence entre le moment courant et
  celui-ci se joue à son heure, dans l'ordre, chacune dans sa transaction ; `aujourd'hui` et `maintenant` valent son
  moment. Au-delà de 1'000 occurrences : « Ce temps ferait jouer 35'040 occurrences : un scénario en joue 1'000 au
  plus. » Sans `On est le … à …` d'abord : « « On attend » part d'un moment connu : écris d'abord « On est le 15.03.2027
  à 6:00. ». »
- **`On rallume l'ordinateur le 19.03.2027 à 9:00.`** : il était éteint depuis le moment courant. Chaque échéance en
  retard se rattrape une fois, avec la dernière occurrence manquée pour `la date prévue` ; `aujourd'hui` vaut le
  19.03.2027, `maintenant` 9:00. C'est l'essai de la décision du mainteneur.
- **`On dépose le fichier « … » dans « … ».`** joue l'arrivée tout de suite, sans toucher au disque ; le dossier doit
  être celui d'une échéance déclarée, sinon : « Aucune échéance ne surveille « … ». »
- **`On voit l'échec « Calendly ne répond pas ».`**, juste après le geste qui doit échouer, comme `On voit l'erreur`
  (3.19) : l'échec écrit au journal doit contenir ce texte. Un échec sans ce geste arrête le scénario.
- Forme compacte : `_on_est 15.03.2027 ; 6:00`, `_on_attend 15.03.2027 ; 7:05`, `_on_rallume 19.03.2027 ; 9:00`,
  `_on_dépose x _dans « … »`, `_on_voit_échec « … »`.

## 4. L'architecture

### 4.1 Qui porte l'horloge : le veilleur

Une échéance ne se joue pas dans le programme ouvert, mais dans **le veilleur** : un processus à part, qui compile le
programme en mode échéance, regarde l'horloge et le dossier, et joue chaque occurrence comme une exécution complète.
Le même code (`src/echeances.c`) sert trois hôtes :

1. **L'application fabriquée ouverte** lance son propre exécutable avec `--veiller` (sans fenêtre,
   `QCoreApplication`, comme `--fabriquer`) et l'arrête à sa fermeture. Ce veilleur a l'interface Qt sans écran :
   envoi web, courriel, transcription, commande. C'est le cas courant : Praxis ouverte le matin rattrape le 7:00.
2. **`grym servir`**, avec ou sans `--sessions`, lance `grym veiller` (C pur) comme une session sans visiteur :
   `aiguilleur_servir` le démarre, `veiller()` le relance s'il meurt (5 s après). Installé par `--plist`, `--systemd` ou
   `--tache`, il vit sans personne.
3. **`grym veiller programme`** seul, avec `--base`, `--ecriture`, `--trousseau` et les trois options de démarrage, pour
   une application sans navigateur.

Pourquoi pas dans la machine de l'application : une échéance verrait alors les variables de l'écran ouvert, et
donnerait un autre résultat dans le service (art. 13.3). Et le cœur n'est pas vérifié réentrant (`src/compilateur.c`
garde un état statique, `mode_scenario`, l. 12) : deux machines dans un même processus ne sont pas sûres.

**Le veilleur C ne sait pas tout faire.** Une échéance dont le code accessible (son bloc et les formules qu'il appelle,
relevées par nom dans le bytecode) contient `I_ENVOI`, `I_COURRIEL` ou une transcription est laissée par `grym veiller`
à un veilleur Qt ; elle se rattrape quand l'application s'ouvre. `grym echeances` le dit : « attend l'application : elle
envoie un courriel ». Sans cela, elle échouerait chaque fois avec « Un courriel s'envoie dans l'atelier … ».

### 4.2 Le tour du veilleur

- Toutes les 30 secondes, et à chaque réveil de l'ordinateur (l'horloge a sauté), pour chaque échéance : sa dernière
  occurrence passée (`echeance_derniere`). Si la base ne l'a pas encore faite, il la joue.
- Toutes les 5 secondes, chaque dossier surveillé : un fichier ordinaire, non caché (ni `.` ni `~$` en tête), qui n'est
  ni un lien ni un dossier, dont la taille et la date de modification n'ont pas bougé depuis le tour précédent (un
  fichier en cours de copie attend), et que la base ne connaît pas (§ 4.5).
- Il relit le programme quand la date de modification de son fichier change (une mise à jour livrée) ; une base d'un
  format plus récent l'arrête, avec le message du § 16.5.
- Il écrit ce qu'il fait, une ligne par occurrence, sur sa sortie : le journal de l'aiguilleur, de launchd
  (`~/Library/Logs`) ou de systemd.
- **`GRYM_HORLOGE`** (`2027-03-15T06:59`), pour les essais seulement, comme `GRYM_UTILISATEUR` : l'heure de départ du
  veilleur, qui avance ensuite normalement.

### 4.3 Une occurrence se joue une fois

- **La clé** d'une échéance est sa forme canonique en minuscules, heure sur deux chiffres : `chaque jour à 07:00`,
  `quand un fichier arrive dans « à traiter »`. Changer le corps garde la clé ; changer l'heure en fait une nouvelle.
- **L'occurrence** est le jour et l'heure locaux, `2027-03-15T07:00`, sans fuseau.
- **Dans la transaction de l'échéance**, d'abord : lire `grym_echeance` pour la clé. Si `faite` ≥ l'occurrence, rien
  (un autre veilleur l'a jouée) ; sinon, `faite` devient l'occurrence, puis le bloc s'exécute. `BEGIN IMMEDIATE`
  (`base_commencer`) sérialise les veilleurs : le second voit la ligne du premier. Réussie, la marque et les écritures
  partent ensemble ; ratée, elles s'annulent ensemble.
- **Le rattrapage** (décision du mainteneur) : la dernière occurrence passée seulement. Trois matins manqués donnent
  une exécution, avec le dernier matin pour `la date prévue`.
- **La naissance** : une échéance que la base ne connaît pas encore commence maintenant, sans passé. On note sa
  dernière occurrence passée comme faite, sans la jouer : ajouter `Le 1er de chaque mois` un 28 novembre ne facture pas
  le 1er novembre.
- **La base occupée** (un autre programme garde le verrou plus de 2 s) n'est pas un essai : le veilleur réessaie au
  tour suivant. Après une heure : un échec au journal, « La base était occupée depuis une heure : l'échéance du
  15.03.2027 à 7:00 n'a pas pu commencer. »
- **L'horloge faussée** : une marque `faite` plus d'un jour dans le futur (quelqu'un a réglé l'ordinateur en 2030, puis
  corrigé) est tenue pour fausse : le veilleur l'écrit dans son journal et repart de la dernière occurrence passée.
  Sans cela, plus rien ne se jouerait avant 2030.

### 4.4 L'échec sans personne (décision du mainteneur)

1. La transaction de l'échéance est annulée (journal de la machine, puis SQLite), comme toute exécution (§ 16.6).
2. Une seconde transaction écrit l'échec dans `grym_echec` et la marque `faite`, **seulement si** `faite` est encore
   avant l'occurrence (`UPDATE … WHERE faite < ?`) : si un autre veilleur l'a réussie entre-temps, aucun échec n'est écrit.
   L'occurrence est consommée : elle ne se retente pas chaque minute. C'est la leçon d'Écoutille (l. 1641).
3. À la prochaine ouverture, au premier `ÉCRAN_ATTENDRE` (ou à la première sortie de la console), la machine lit les
   échecs non montrés, les passe à l'interface et les marque montrés, dans la transaction que cette attente valide. Le
   texte : « L'échéance « chaque jour à 7:00 » du 15.03.2027 a échoué : Calendly ne répond pas (actions.grym, ligne
   404). Rien n'a été écrit. » Dans l'application, une fenêtre une fois par échec, comme le journal des plantages
   (`docs/atelier.md` § 8) ; dans le navigateur, un paragraphe `role="alert"` sur la première page ; dans la console, des
   lignes avant la sortie. Avec plusieurs postes, le premier qui ouvre les voit.

### 4.5 Fichier par fichier

- **`src/arbre.h`, `src/arbre.c`** : nœud `P_ECHEANCE` : `texte` la clé, `forme` la sorte (jour, ouvrable, semaine,
  heure, intervalle, mois, arrivée), `entier` la minute du jour ou l'intervalle, `texte3` le dossier, enfants : paramètres
  (vides), corps.
- **`src/analyseur.c`** : `minuterie()` envoie vers `echeance()` quand `:` suit l'unité sans `dans` ; avant `regle()`,
  `chaque` suivi de `jour`, `heure`, `lundi`…`dimanche` ou `jour ouvrable` va vers `echeance()`, sauf entité conservée
  suivie de `conservé` ; `le` suivi d'un `J_ORDINAL` ou d'un nombre puis `de chaque mois` ; dans `quand()`, `un fichier
  arrive dans`. Un drapeau `a->echeance` (comme `a->evenement`) permet `la date prévue`, `l'heure prévue`, `le fichier
  arrivé`, et refuse questions et `Ouvrir`. Les suites attendues (§ 8) après `Chaque`.
- **`src/imprimeur.c`, `src/compact.c`** : les deux formes du § 3.2, `Le 1er` canonique.
- **`src/compilateur.c`** : `P_ECHEANCE` devient une action nommée `\x01échéance <clé>` ; en mode normal, rien au
  bloc 0 (le programme ne la joue pas). `compilateur_mode_echeance(1)` : bloc 0 = `ÉCHÉANCE`, puis, si le rang empilé
  n'est pas 0, l'état de départ (`declaration_de_scenario`), l'appel aiguillé par rang (comme le code 30001), puis
  `verifier_regles`. `P_ECHEANCE` s'ajoute à `declaration_de_scenario` (les scénarios les connaissent).
- **`src/bytecode.h`, `src/bytecode.c`** : `I_ECHEANCE` (prend la marque, empile le rang ou 0), `I_PREVUE` (opérande 0 :
  la date, 1 : l'heure), `I_ARRIVE` (empile le fichier). Aucune section nouvelle du `.grymb` : la liste des échéances se
  lit dans les noms des blocs, comme les règles (`docs/vm.md` § 3.3).
- **`src/vm.c`** : champs `echeance` (rang, clé, occurrence, fichier) et `minute_fixe` de `Machine` ;
  `machine_executer_echeance()` ; le refus de la l. 5359 levé en mode échéance, `ÉCRAN_OUVRIR`, `FICHE_ÉCRAN`,
  `DEMANDER`, `SAISIR` refusés à leur ligne ; `aujourdhui`, `maintenant` pris de l'horloge fixe quand elle est posée ;
  `I_GESTE` formes 11 à 14 (attendre, rallumer, déposer, voir l'échec), chaque occurrence jouée dans un essai, comme un
  événement simulé ; les échecs montrés au premier `ÉCRAN_ATTENDRE`.
- **`src/echeances.c`, `src/echeances.h`** (nouveaux, C99) : lire une clé, `echeance_derniere()` et
  `echeance_suivante()` (par `mktime` avec `tm_isdst = -1`), le tour du veilleur, la lecture d'un dossier (`opendir` ;
  `FindFirstFileW` sous Windows), la liste des échéances qui attendent Qt.
- **`src/base.c`, `src/base.h`** : `base_echeance_prendre`, `base_echeance_echec`, `base_echecs_a_montrer`,
  `base_echecs_montres`, `base_arrivee_connue`, `base_arrivee_noter`. Tables nées au premier besoin, dans la transaction :
  - `grym_echeance (cle TEXT PRIMARY KEY, faite TEXT NOT NULL, poste TEXT, issue TEXT)` ;
  - `grym_echec (id INTEGER PRIMARY KEY AUTOINCREMENT, moment TEXT NOT NULL, cle TEXT, prevue TEXT, motif TEXT,
    sorte TEXT, fichier TEXT, ligne INTEGER, montre INTEGER NOT NULL DEFAULT 0)` (moment UTC, comme `grym_journal`) ;
  - `grym_arrivee (cle TEXT, nom TEXT, taille INTEGER, modifie TEXT, moment TEXT, PRIMARY KEY (cle, nom, taille, modifie))`.
  `poste` est le nom de l'ordinateur, pour le diagnostic.
- **`src/grym.c`** : `grym veiller` et `grym echeances programme` (chaque échéance, sa prochaine occurrence, sa dernière
  faite, ses échecs non montrés) ; `demarrage()` reçoit la commande à écrire au lieu de `servir` en dur.
- **`src/aiguilleur.c`** : `lancer_veilleur()`, sur le modèle de `lancer_session` sans port ni jeton ; relancé par
  `veiller()`. `servir()` dans `src/grym.c` le lance aussi.
- **`src/interface.h`** : `ecran_echecs(contexte, sortie, lignes, n)` ; NULL : les lignes vont dans la sortie.
- **`src/console.c`, `src/serveur.c`, `src/atelier/execution.cpp`** : montrer les échecs ; `principal.cpp` : `--veiller`.

## 5. Sécurité et compatibilité

**Bases (art. 13.1).** Aucun changement de `BASE_FORMAT` : trois tables nouvelles, nées au premier besoin, comme
`grym_journal`. Une version plus ancienne ne lit que les tables `grym_` qu'elle connaît et les tables `e …` : elle les
ignore. Vérifié par lecture des requêtes sur `sqlite_master` (`src/base.c` l. 444, 1427, 3939), pas par un essai.
Restaurer une copie ancienne (`.coffre`) ramène d'anciennes marques : chaque échéance se rattrape une fois, ce que la
décision du mainteneur admet.

**Sources (art. 13.2).** Aucune phrase acceptée ne change : `Chaque jour à`, `Le 1er de chaque mois`, `Quand un fichier
arrive` sont refusés aujourd'hui ; `Toutes les … dans l'écran` et `Chaque écriture conservée vérifie` gardent leur sens.
`la date prévue`, `l'heure prévue`, `le fichier arrivé` ne comptent que dans une échéance, et un nom déclaré l'emporte.
`On est le 15.03.2027.` sans `à` garde le sens du 3.21.

**Comportement (art. 13.3).** Une échéance ne voit que les déclarations et l'état de départ : même résultat dans
l'application ou dans le service. `grym lancer` ignore les échéances (une ligne le dit : « Ce programme a 2 échéances :
« grym veiller » les fait vivre. »).

**Ce qui s'attaque.**
- *Le dossier surveillé est une porte* : quiconque y écrit fait agir le programme. Les fichiers sont des données ; ils
  passent par les décodeurs existants (son, image), jamais par un shell. Liens et sous-dossiers ignorés ; au-delà de
  1 Go (`SQLITE_MAX_LENGTH`, § 15.1), échec au journal. Le dossier est local ; aucune adresse réseau.
- *Le mot de passe d'une base chiffrée* : par `--trousseau` ou `GRYM_MOT_DE_PASSE_BASE`, comme l'aiguilleur
  aujourd'hui ; jamais écrit dans le `.plist`, l'unité ou la tâche.
- *Deux veilleurs* (l'application et le service, sur le poste principal) : la marque dans la transaction les départage.
  Une base ouverte depuis deux ordinateurs aux horloges différentes reste juste (la clé est l'occurrence), mais
  l'horloge la plus en avance joue la première.

**Le plus gros risque : le verrou.** `BEGIN IMMEDIATE` garde la base en écriture pendant toute l'échéance. `Relire les
réservations` attend le réseau ; dix secondes de Calendly, et chaque geste d'un poste qui écrit échoue après 2 s
(« La base … est utilisée par un autre programme. », § 16.6). Les événements font déjà cela, mais un humain les voit.
Mesure demandée avant l'étape 4 : la durée de chaque échéance dans le journal du veilleur, et un essai de charge sur
Praxis avec deux sessions et une échéance de 10 s. Ce chantier ne change pas le verrou.

**Ce qu'on refuse de faire.** Des échéances à la seconde hors des écrans ; jouer une échéance dans une session du
navigateur ; rattraper plusieurs occurrences ; déplacer ou effacer un fichier sans que le programme l'écrive ; un
dossier calculé ; ouvrir le réseau entrant.

## 6. Les étapes

1. **Les phrases, sans horloge.** Analyse, nœud, impression, forme compacte, aide à la saisie, refus du § 3.4 ;
   compilation en action nommée ; `grym lancer` les ignore ; `On est le … à 6:00.` fixe `maintenant`. Essais d'abord :
   `tests/test_analyseur.c` (chaque refus, son message), `tests/test_imprimeur.c` et `tests/test_compact.c` (aller et
   retour), `PROG` dans `tests/test_machine.c` (un programme à échéances s'exécute comme avant). Ne joue rien.
2. **Le calendrier.** `src/echeances.c` : dernière et prochaine occurrence, fin de mois, jours ouvrables, intervalles
   alignés, heures d'été (essais sous `TZ=Europe/Zurich`, les 29.03.2026 et 25.10.2026), horloge faussée ;
   `grym echeances` les liste. Essai : un binaire `test_echeances` et `tests/echeances-liste` (sh). Ne joue rien.
3. **Une occurrence jouée, une fois.** Tables, `I_ECHEANCE`, `I_PREVUE`, mode échéance, `machine_executer_echeance`,
   naissance, échec en seconde transaction, échecs montrés (console d'abord) ; gestes `On attend`, `On rallume`,
   `On voit l'échec`. Essais : scénarios dans `tests/test_machine.c` par `grym scenarios`, dont le rattrapage unique
   et l'échec annulé. Pas encore d'horloge réelle.
4. **Le veilleur.** `grym veiller`, son tour, `GRYM_HORLOGE`, la base occupée, la relecture du programme,
   `--plist`/`--systemd`/`--tache` ; l'aiguilleur et `grym servir` le lancent. Essais : `tests/veilleur` (sh) avec
   `GRYM_HORLOGE`, et deux veilleurs sur une base (une seule exécution par occurrence, sur 200 occurrences). Pas de
   dossier, pas de Qt ; les échéances qui veulent Qt attendent.
5. **Le dossier surveillé.** `Quand un fichier arrive`, stabilité, `grym_arrivee`, `I_ARRIVE`, `On dépose`. Essais :
   `tests/dossier-surveille` (sh, un dossier temporaire, un fichier copié en deux fois, deux veilleurs).
6. **L'application.** `--veiller` dans l'exécutable de l'atelier, lancé par l'application fabriquée ; la fenêtre des
   échecs ; le paragraphe du navigateur. Essais : `tests/test_serveur.c` (la page montre l'échec, une fois) ; la
   partie Qt éprouvée à la main sur Mac par le mainteneur, puis par `tests/plantages` pour le lancement sans fenêtre.
   Ne relit pas en direct un écran ouvert (§ 8).

## 7. Les questions qui changent la logique du langage

**Q1. Que voit une échéance ?**
(a) Les déclarations et l'état de départ, comme un scénario, partout.
(b) Dans l'application ouverte, ses variables et ses écrans ; dans le service, l'état de départ.
Recommandation : (a). Un même programme donne le même résultat où qu'il tourne (art. 13.3), et un scénario l'éprouve
tel quel. (b) ferait dépendre la relance du matin de l'écran resté ouvert la veille.

**Q2. Que devient le fichier arrivé ?**
(a) Il reste où il est ; la base se souvient de lui (nom, taille, date de modification), dans la transaction.
(b) Comme (a), et une clause l'écrit : `Quand un fichier arrive dans « à traiter », rangé ensuite dans « traités » :`,
le déplacement fait après la validation, comme les écritures différées (§ 15.2).
(c) La machine le déplace toujours, sans clause.
Recommandation : (a) à l'étape 5, (b) plus tard si le besoin se montre. (a) garantit « une fois » sans effet caché ;
(c) ferait sur le disque ce que le programme n'a pas écrit.

**Q3. Que vaut `aujourd'hui` dans une occurrence rattrapée ?**
(a) Le jour réel, comme partout ; `la date prévue` donne celui de l'occurrence.
(b) Le jour de l'occurrence, comme si l'ordinateur avait été allumé.
Recommandation : (a). Un rappel daté du jour où il est vraiment fait ne ment pas ; le programme qui veut le mois
facturé le lit dans `la date prévue`. (b) ferait dater des pièces d'un jour où rien ne s'est passé.

## 8. Hors du chantier

- **Recevoir du réseau** (courriel entrant, requête web) : un autre chantier. La porte reste ouverte : un déclencheur
  est un bloc `P_ECHEANCE` d'une sorte nouvelle, une clé, une marque dans `grym_arrivee` ou `grym_echeance`, joué par le
  veilleur dans sa transaction, avec le même journal d'échecs. `Quand un courriel arrive dans « … » :` y trouverait sa
  place sans toucher au reste.
- **Un calendrier plus riche** : jours fériés (ils changent par canton, § 14.6), « le dernier vendredi du mois »,
  « chaque année le 1er janvier ». Rien ne l'empêche ; aucun projet ne le demande encore.
- **Le service Qt toujours allumé** (un `.plist` pour `--veiller`) : utile pour le courriel de nuit ; à décider après
  l'étape 6, quand on saura le coût de Qt sans fenêtre.

*Étape 6 livrée en 3.64 (30 novembre 2026), avec ces écarts :* l'hôte est l'exécutable de l'atelier lui-même,
sans fenêtre (`grym-atelier veiller`), lancé par l'application fabriquée à sa première attente ; l'atelier ne le lance
pas pour un programme qu'on écrit ; les échecs se montrent aussi dans le navigateur et dans l'atelier. Trouvé en
chemin : une échéance qui échouait après un envoi ne s'écrivait pas en échec. Détail : grammaire § 23.9.
- **Relire en direct un écran ouvert** après une échéance (un événement « relire » rendu par l'interface, qui ne fait
  que relire les listes avant l'attente suivante) : les listes se relisent déjà au geste suivant et à chaque minuterie.
- **Le verrou plus court** (écrire seulement à la fin, ou attendre plus de 2 s) : il touche toutes les exécutions, pas
  seulement les échéances ; à concevoir à part si la mesure du § 5 le demande.
- **Une tâche Windows sans session ouverte** : `--tache` démarre à l'ouverture de session (`LogonTrigger`) ; rien
  n'est encore éprouvé sur un vrai Windows (`docs/v2.md` § 12).
