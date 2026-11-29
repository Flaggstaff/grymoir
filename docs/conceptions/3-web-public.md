# Conception 3 : le web public (W2 `grym publier`, puis servir en public)

Rédigée le 28 novembre 2026. Rien n'a été modifié dans le dépôt, rien n'a été construit ni lancé.
Lu en entier : `docs/web.md`, `docs/v2.md` § 11 et § 12, grammaire § 16.20 et § 22 (22.1 à 22.28), `src/grym.c` (commandes), `src/aiguilleur.c` (accueil, frein, sessions). Lu par morceaux : `src/serveur.c` (`page_ecran`, `liste`, `zone`, les fonctions `serveur_ecran_*`), `src/vm.c` (`ecran_montrer_liste`, `fiche_ecran`, `machine_mode_scenario`, `I_ECRAN_OUVRIR`, `I_ECRAN_ATTENDRE`), `src/compilateur.c` (cas `P_OUVRIR`, `relire_ecran`), `src/interface.h`, `src/base.c` (ouverture, tri). Pages d'Infomaniak lues le 28 novembre 2026 (§ 4.4).
Non vérifié, signalé là où il compte : le détail de `src/compact.c` pour la forme compacte proposée, le comportement de `ISSUE_FIN` dans une attente d'écran, la façon dont le compilateur traite les phrases de premier niveau qui ne sont pas des déclarations, la prise en charge des parties (`la partie « … »`) par la description d'écran.

---

## 1. Thèse

`grym publier` fait d'un programme à écrans et de sa base un dossier de pages fixes, qu'on dépose chez n'importe quel hébergeur, sans rien exécuter de ce que le programme fait ailleurs que lire.
Il ouvre le web aux sites d'une petite structure : une société de tir, une association, un club de musique. Le visiteur lit, ne saisit rien.
Exemple réel : les Amis du Tilleul (`projets/Amis du Tilleul/association.grym`) ont un écran des membres et une fiche par membre. Aujourd'hui, l'écran d'accueil de ce projet ne se publie pas (il ouvre un écran qui écrit), et c'est voulu : le programme écrira un écran public à côté, et `Le site montre l'écran … .` désignera lui seul.
Le constat qui change le plan : `docs/web.md` § 4 a été écrit pour un moteur qui n'existe pas encore. Les écrans ne sont pas des déclarations lues par un moteur de rendu, ce sont du code compilé qui se déroule. Publier demande donc de faire tourner la vraie machine, mais sur une base ouverte en lecture seule et sans jamais exécuter un événement.
Servir en public est un autre chantier, bien plus lourd, et contredit aujourd'hui la charte (art. 11). Il est découpé en deux patchs de préparation, sans ouvrir de port à internet avant décision.

---

## 2. Ce qui existe déjà et qu'on réutilise

| Chose | Où (vérifié) | Usage pour le chantier |
|---|---|---|
| Rendu HTML d'un écran, thème, feuille de style | `src/serveur.c` : `page_ecran(Serveur *s)`, `liste`, `cartes`, `agenda`, `zone`, `graphique`, `feuille_de_style`, `feuille_des_places`, `echapper`, `cellule`, `valeur_de_fiche` | Même rendu pour le site. Mais `page_ecran` lit l'état du serveur (`s->numero`, `e->serie`, `s->avis`, `s->nb_ecrans`) et écrit un formulaire : il faut le rendre paramétrable (patch 2). |
| Éléments d'écran et rappels de la machine vers l'interface | `src/interface.h` : `ElementEcran`, `Interface` (`ecran_ouvrir`, `ecran_lignes`, `ecran_etats`, `ecran_texte`, `ecran_image`, `ecran_apparence`, `ecran_theme`, `ecran_signature`, `ecran_attendre`) | Une interface « publication » reçoit tout ce qu'un écran montre. |
| Une machine qui ouvre des écrans sans navigateur | `src/vm.c` : `machine_mode_scenario`, interface `sim_*` (`sim_ouvrir`, `sim_lignes`, `sim_attendre`…) | Modèle direct de la machine de publication. |
| Un module fabriqué à la main puis exécuté | `src/vm.c` : `verifier_regles_machine` (`module_creer`, `bloc_emettre_appel`, `machine_executer` avec `m->imbrique++`) | Modèle de « la porte du site » (§ 4.1). |
| Les identifiants des lignes d'une liste | `src/vm.c` : `ecran_montrer_liste`, qui lit `l->liste->ids[r]` et `l->liste->classes[r]` | Les adresses stables. Aujourd'hui `ecran_lignes` ne transmet que des textes : les identifiants s'arrêtent là. |
| La fiche déduite | `src/vm.c` : `fiche_ecran(Machine *m, Objet *o, Chaine *sortie, Cadre *cadres, int *fatal, int profondeur)` | Une fiche par objet public. Elle mêle construction et attente : à scinder. |
| Les nœuds d'arbre à lire sans exécuter | `src/arbre.h` : `P_ECRAN`, `P_QUAND` (forme 1 clic, 2 choix, 3 changement, 4 ouverture, 5 fermeture, 10 minuterie), `P_OUVRIR` (forme 1 fiche, 2 document, 3 fichier, 4 « pour »), `P_FERMER`, `N_CHERCHER`, `N_SI_ECRAN` | L'analyse d'impubliabilité se fait sur l'arbre, avant toute exécution. |
| Ordre des listes déterministe | `src/base.c` ligne 3641 et suivantes : le tri se termine par `g.id` | Deux publications donnent les lignes dans le même ordre, même à clés égales. |
| Écriture de fichiers sans écraser | `src/chemins.c` : `grym_renommer`, `grym_supprimer`, `grym_fopen` (variantes Windows en caractères larges) | Republier. Il manque la création de dossier publique (`creer_dossier` est `static`) et la suppression d'un arbre. |
| Démarrage automatique | `src/grym.c` : `--plist`, `--systemd`, `--tache` ; `docs/installation-multiposte.md` § 6 | Réutilisé tel quel pour le service public (§ 4.4). |
| Sessions, TLS, comptes, frein | `src/aiguilleur.c` ; `docs/v2.md` § 11 et § 12 ; grammaire § 16.20 | Voir § 4.3 : ce qui est fait, ce qui manque. |
| Polices Atkinson | `vendor/atkinson/` (Next : Regular 65 Ko, Bold 67 Ko ; Mono) | Pas embarquées dans `grym` : `serveur.c` nomme la police sans `@font-face`. |

Ce qui n'existe pas (vérifié par recherche) : aucune commande `publier` dans `src/grym.c` ; aucune phrase `Le site montre` dans l'analyseur ; aucune ouverture de base en lecture seule (`base.c` ouvre en `SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE`, ligne 963) ; aucun `journal_mode` posé, donc pas de WAL ; aucun jeton contre les requêtes intersites (le mot « CSRF » n'apparaît que dans `docs/web.md`).

---

## 3. Le langage

### 3.1 Ce que `docs/web.md` § 4 dit encore juste, et ce que le code a rendu faux

| Affirmation de `web.md` § 4 | Verdict au 28 novembre 2026 |
|---|---|
| Une phrase `Le site montre l'écran … .` désigne l'accueil ; sans elle, refus avec proposition de la phrase ; une seule par programme | Juste. Et plus utile qu'en septembre : § 22 a grandi, un écran d'administration qui « ne fait que lire » est facile à écrire. |
| `grym` ouvre la base en lecture seule | Juste comme but, faux comme état : aucune ouverture en lecture seule n'existe. Une base à migrer doit être refusée, pas migrée (le mode `machine_essai_migration` sait déjà dire ce qui changerait). Une base chiffrée demande son mot de passe (`GRYM_MOT_DE_PASSE_BASE`). |
| « le programme ne s'exécute pas : seules ses déclarations servent » | **Faux dans la lettre.** Les listes, états (`visible si`), textes calculés, titres calculés, images calculées, la fiche déduite se calculent en exécutant du bytecode (`relire_ecran`, `fiche_ecran`). Juste dans l'esprit : aucune phrase de premier niveau, aucun événement, aucune action ne s'exécute. À réécrire (Q1). |
| Adresses stables par identifiant (`oeuvres/12.html`) | Juste. `ecran_lignes` ne donne pas les identifiants : à ajouter (§ 4.1). Le pluriel de l'entité ne se devine pas (cheval, travail) : l'adresse portera le nom de l'entité au singulier, `oeuvre/12.html`. |
| Sortie déterministe, octet pour octet | Juste pour l'ordre des lignes (tri par `g.id`). Faux pour la page telle que `page_ecran` l'écrit : numéro d'attente caché `q`, série `/ecran-image/série/k`, `/ecran-style/série`, adresses `/image/N`, champs de formulaire. Un chemin de rendu sans aucun de ces éléments est à écrire. |
| Refus de tout événement autre que « Ouvrir la fiche » ou « Ouvrir l'écran » | Juste, à compléter : `Fermer l'écran.` seul, `qui ferme l'écran` (3.22), `qui enregistre et ferme` (3.25), `Ouvrir l'écran … pour …` (3.25), `Ouvrir le document …` (2.25), minuterie (3.03), `Quand on ouvre/ferme l'écran`, les événements d'agenda (2.74), d'écoute (2.69) sont apparus depuis. Table du § 3.3. |
| Toute zone de saisie rend l'écran impubliable | Juste, et les zones ont beaucoup grandi (fichier, image, choix multiples, mot de passe, secret, recherche, bornes, interrupteur, courriel…) : toutes sont refusées. |
| Un `dont` qui lit une variable rend l'écran impubliable | Juste (grammaire § 16.4 : un `dont` compare à « une variable, une constante, un calcul »). **Incomplet** : il faut suivre les calculs appelés (un calcul peut lire une variable globale), `de l'écran` (une zone ou une ligne choisie n'existe pas sur une page fixe), `l'utilisateur connecté` (absent à la publication), les conditions `actif si` et `visible si`, les textes et titres calculés. |
| `aujourd'hui` fait exception, avec « Publié le … » en pied | Juste. Vaut aussi pour un texte calculé, un titre calculé, une condition. |
| Seuls les objets atteints par une liste publiée ont une page (§ 4.2) | Juste, et plus grave qu'il n'y paraît : la fiche déduite montre aussi, sous les champs, **un tableau par entité qui désigne l'objet** (« Séances », grammaire § 22.3, 2.10), des boutons « Modifier » et « Nouvelle … ». Publiés tels quels, ces tableaux mettraient en ligne des objets d'entités qu'aucune liste publiée ne montre. Ils sont omis du site. |
| La clé d'un objet non public reste visible ; masquer un champ demandera sa phrase | Juste, et c'est le vrai trou : la fiche montre **tous** les champs (courriel, téléphone, date de naissance). Q2. |
| Les images et fichiers des objets publiés sont copiés | Juste, et plus large : une fiche montre aussi des sons (§ 15.7), des images et fichiers de champs. Un mot de passe ou un secret s'affiche « •••••• » dans une fiche : sur le site, ces champs sont **omis**, pas masqués. |
| Republier par dossier neuf et marque `.grym-site` | Juste. `rename` ne remplace pas un dossier non vide : les trois temps du § 4.3 sont nécessaires. Les dates des fichiers changent tous : l'envoi par date téléverserait tout (§ 6, patch 6). |
| Polices à trancher avec W2 | Toujours ouvert. Voir § 8 : on ne les embarque pas dans W2. |
| § 3 : « Sans JavaScript nécessaire » | Juste, et suffisant : sans `/grym.js`, les onglets montrent tous leurs panneaux l'un sous l'autre (§ 22.10), les menus s'ouvrent par `<details>`. Le site n'envoie aucun script. |

### 3.2 La phrase

```
Le site montre l'écran des œuvres.
```

- Premier niveau, une fois, comme `Les écrans ont …` (§ 22.5). L'écran nommé doit exister : « L'écran « des œuvres » n'existe pas : le site ne peut pas le montrer. » (le message propose les écrans déclarés).
- Aucun mot réservé : `site` et `montre` ne comptent qu'ainsi placés, en début de phrase suivis de `montre l'écran`. Une entité ou une variable nommée `site` l'emporte pour toute autre phrase.
- Un document ne peut pas être l'accueil : « « le document de reçu » est un document : il ne se publie pas (il s'imprime). ».
- Une seconde phrase : « Le site montre déjà l'écran « des œuvres » (ligne 12). ».
- Sans la phrase, `grym publier` refuse : « Ce programme ne dit pas quel écran ouvre le site. Écris par exemple : « Le site montre l'écran des œuvres. » ». La phrase est sans effet pour `lancer`, `servir`, l'atelier : un programme qui la porte tourne comme avant (art. 13).
- Forme compacte proposée : `_site_montre des_œuvres`, comme `_écran de_recherche` (le nom sans article). À caler sur `compact.c` (le cas `comme_clic`, ligne 3817, montre le patron ; non vérifié plus loin).
- Forme canonique : une ligne, après les `Utiliser` et `Les écrans ont …`, avant les déclarations d'écrans (à décider avec `imprimeur.c`).

### 3.3 Chaque sorte d'élément : publiable en page fixe, ou refus

Règle commune : un élément est publiable s'il se calcule sans zone, sans `de l'écran`, sans variable, sans utilisateur connecté. Les messages suivent le style de `web.md` § 4.1 : l'écran, l'élément, la ligne, la raison, la forme juste.

| Élément (grammaire) | Page fixe ? | Rendu ou message de refus |
|---|---|---|
| Titre, titre en grand/petit | Oui | `<h1>`, sans la croix du titre (qui envoie un formulaire). |
| Titre calculé (2.33) | Oui si pur | Sinon : « Le titre de l'écran des œuvres (ligne 14) lit « l'écran » : une page fixe n'a pas de zone. » |
| `le texte « … »`, petites capitales | Oui | Paragraphe. |
| Texte calculé (2.24) | Oui si pur | Même refus que le titre calculé, avec « le texte » en tête. |
| Liste simple, colonnes, chemins, total (§ 22.1, 22.3) | Oui | Tableau sans radio ni bouton. Le lien vers l'objet remplace la première cellule si l'événement `Quand on choisit` est `Ouvrir la fiche`. Un `dont` impur est refusé (voir plus bas). |
| Liste en cartes (2.19) | Oui | Cartes liées ; sans événement, cartes inertes. |
| Liste en agenda (2.74) | **Non en W2** | « L'agenda de l'écran de rendez-vous (ligne 9) ne se publie pas encore : sa grille se déplace à la souris. » Publiable plus tard en lecture seule. |
| Le graphique (22.11) | Oui | SVG déjà sans script, avec son tableau pour les lecteurs d'écran. |
| `la liste … dont … est le … choisi de l'écran` | Non | « La liste de l'écran des tâches (ligne 8) dépend du projet choisi de l'écran : une page fixe n'a pas de choix. » |
| Un bouton dont l'événement est exactement `Ouvrir l'écran X.` | Oui | Lien vers la page de X, si X se publie. Si X ne se publie pas : l'accueil est refusé aussi (question de détail, § 7). |
| Un bouton dont l'événement est exactement `Fermer l'écran.`, ou `qui ferme l'écran` | Oui, par omission | Le bouton n'est pas écrit dans la page : le navigateur a son retour. À décider (question de détail, § 7). |
| Un bouton dont l'événement fait autre chose (conserver, modifier, supprimer, `Imprimer`, `Ouvrir le document`, `Afficher`, un appel d'action, `Refuser`…) | Non | « L'écran des œuvres ne se publie pas : l'événement « Supprimer » (ligne 14) modifie la base, ce qu'une page fixe ne sait pas faire. » Pour un autre effet : « … l'événement « Balance » (ligne 119) imprime, ce qu'une page fixe ne sait pas faire. » |
| Un bouton sans événement (`qui enregistre et ferme l'écran`, `qui ferme l'écran`) | Selon son effet | `qui enregistre et ferme l'écran` : refus « modifie la base ». |
| Bouton en tuile, principal, destructif, à côté du titre, au clavier | Oui sous les mêmes règles | Le style est celui de la feuille ; `à confirmer par` n'a pas de sens sans formulaire : il est ignoré pour un lien, et un bouton destructif dont l'événement est un lien est refusé comme inutile (rare, à garder). |
| Menu (22.12) | Oui | `<details>` sans script ; chaque bouton suit la règle des boutons. |
| `côte à côte`, `l'un sous l'autre`, groupe, groupe inversé, position libre, onglets (22.7, 22.9, 22.10) | Oui | Blocs déjà rendus sans script. La feuille `/ecran-style/série` devient un fichier `ecrans/<nom>.css`. Onglets : tous les panneaux visibles, l'un sous l'autre (§ 22.10, sans script). |
| `l'image « plan.png »` | Oui | Copiée dans `fichiers/`, nom fondé sur le contenu (empreinte), donc stable. |
| `l'image de …` calculée (22.8) | Oui si pure | `l'image du portrait du compositeur choisi de l'écran` : refus « dépend d'une ligne choisie ». |
| Toute zone de saisie : texte, nombre, date, case, interrupteur, fichier, image, choix multiples, recherche, masque, courriel, téléphone, adresse web, mot de passe, secret, dossier, plusieurs lignes, lecture seule | Non | « L'écran de saisie ne se publie pas : « une date (date) » (ligne 4) est une zone de saisie, qu'une page fixe ne peut pas recevoir. » Une seule fois par zone, toutes les zones citées. |
| `visible si`, `actif si` | Oui si pur | Évalué à la publication ; un élément non visible est absent de la page. Une condition qui lit une zone : refus « lit une zone ». |
| Écoute, écoutes d'une entité (22.20, 22.21) | Non | « … capte le son d'un poste : une page fixe n'écoute rien. » |
| `Toutes les 10 secondes dans l'écran …` (3.03) | Non | « … a une minuterie (ligne 22) : une page fixe ne bat pas. » |
| `Quand on ouvre l'écran …`, `Quand on ferme l'écran …` | Non | « … a un événement à l'ouverture (ligne 30) : il ne s'exécute pas à la publication. » (il pourrait écrire.) |
| `Quand on change`, `déplace`, `choisit un créneau` | Non | Même refus que les autres événements. |
| `la partie « … »` | Oui | Les éléments d'une partie suivent chacun leur règle ; l'erreur cite la ligne de la partie (non vérifié dans la description d'écran). |
| Écran d'un objet, `pour un salarié` (22.28) | Non | « … montre un objet « salarié » avec des zones liées : une page fixe ne modifie rien. » |
| Document (22.15) | Non | « Le document de reçu s'imprime : il ne se publie pas. » |
| Logo, signature, couleur, fond, police (22.5) | Oui | Copiés ; `logo (calculé)` lu dans la base. |
| `Ouvrir la fiche de c.` dans `Quand on choisit un c` | Oui | Page de l'objet : champs, liens vers les objets publics. Omis : tableaux d'objets liés, « Modifier », « Nouvelle … », mots de passe, secrets. |
| Autres formes de fiche (`Ouvrir la fiche du compositeur de l'œuvre.`) | Non en W2 | « … l'événement ouvre la fiche d'un autre objet que la ligne choisie : à venir. » |
| `Quand on choisit …` autre que `Ouvrir la fiche` | Non | Refus « modifie la base » ou « fait autre chose qu'ouvrir » selon son contenu. |

Messages de `dont` impur : « La liste de l'écran des impayés (ligne 93) lit « exercice », une variable du programme : sa valeur n'existe qu'en exécutant le programme, ce que la publication ne fait pas. » ; pour un calcul : « … appelle le calcul « solde », qui lit la variable « exercice » (ligne 41). ».

### 3.4 Exemple complet

`exemples/partotheque.grym` n'a **aucun écran** (vérifié : aucune ligne `montre :` dans `exemples/`). Son programme principal lit même une première ligne qui écrit : `Si le nombre d'œuvres conservées = 0, remplir.` : c'est exactement ce que la publication ne doit pas exécuter. Le plan crée donc `exemples/partotheque-site.grym` (nouveau, le premier reste intact, art. 13) qui reprend ses déclarations (par `Utiliser` d'un fichier de données, § 21, ou par copie) et ajoute :

```
Le site montre l'écran des œuvres.
Les écrans ont la couleur verte.

L'écran des œuvres, « Partothèque », montre :
    le texte « Œuvres du répertoire », en petites capitales,
    la liste des œuvres conservées, par titre, avec le catalogue, le titre, le nom du compositeur et l'année,
    le graphique des œuvres conservées, par compositeur,
    un bouton « Compositeurs ».

L'écran des compositeurs montre :
    la liste des compositeurs conservés, par nom, avec le nom et la naissance,
    un bouton « Retour aux œuvres ».

Quand on choisit une œuvre dans l'écran des œuvres :
    Ouvrir la fiche de l'œuvre.
Quand on clique sur « Compositeurs » dans l'écran des œuvres :
    Ouvrir l'écran des compositeurs.
Quand on choisit un compositeur dans l'écran des compositeurs :
    Ouvrir la fiche du compositeur.
Quand on clique sur « Retour aux œuvres » dans l'écran des compositeurs :
    Ouvrir l'écran des œuvres.
```

(Cette écriture suit les formes de `projets/Amis du Tilleul/association.grym` lignes 78 à 135 ; elle n'a pas été analysée. Le patch 1 la vérifie avec `grym verifier`.)

`grym publier exemples/partotheque-site.grym --base partotheque.grymd` produit (adresses : identifiants réels de la base, non connus ici) :

```
partotheque.site/
  .grym-site                 la marque (sans date)
  index.html                 l'écran des œuvres
  ecran/compositeurs.html
  oeuvre/<id>.html           une fiche par œuvre de la liste ; liens vers compositeur/<id>.html
  compositeur/<id>.html      seulement les compositeurs atteints par la liste des compositeurs
  style.css
```

Pour la fiche d'une œuvre : le bouton « Compositeur : Bach » de la fiche déduite devient un lien, puisque la liste des compositeurs est publiée. Les boutons des genres (« des genres », champ multiple) restent du texte : `genre` n'a pas de liste publiée. Une partition (`partition`) n'a aucune page, ni le tableau « Partitions » de la fiche de l'œuvre.

Sur un vrai projet, `projets/Amis du Tilleul` : l'écran d'accueil existant est refusé (message sur « Cotisations impayées », « Noter une écriture », « Balance », « Comptes annuels »). Le projet gagnerait un écran public `L'écran du site` (liste des membres sans catégorie, fiche), et la ligne `Le site montre l'écran du site.`. Que la fiche d'un membre publie sa date d'entrée et sa catégorie est une décision du mainteneur (Q2) : je ne sais pas si les membres d'une association en veulent la liste en ligne.

---

## 4. Architecture

### 4.1 W2, fichier par fichier

**Principe retenu (Q1) : la photographie.** Une machine tourne en mode publication, sur la base en lecture seule, avec une interface qui range ce qu'un écran montre au lieu de l'afficher, et dont l'attente rend la main sans événement. Rien d'autre ne s'exécute.

- `src/arbre.h`, `src/analyseur.c` : nœud `P_SITE` (texte : écran). Analyse des refus du § 3.3, **sur l'arbre**, fonction nouvelle `publiable_ecran(const Programme *, const Noeud *ecran, Chaine *refus)` : parcourt `P_ECRAN`, les `P_QUAND` de cet écran (par `texte3`), les `N_SI_ECRAN`, les `N_CHERCHER` (conditions `dont`), puis les calculs appelés (fermeture transitive, avec garde contre la récursion). Rend la liste des écrans atteints (par les `P_OUVRIR` forme 0 des événements de clic) et celle des refus. Aucun accès à la base.
- `src/compilateur.c` : une fonction `compiler_porte(const Programme *, const char *ecran)` produit un module qui contient les déclarations (classes, calculs, actions, règles), la phrase `Les écrans ont …`, puis le `P_OUVRIR` de l'écran demandé, et **aucune autre phrase de premier niveau**. À vérifier au patch 2 : où le compilateur parcourt `c->programme->phrases` au premier niveau, et si filtrer par type de nœud suffit (`P_OUVRIR`, `P_APPARENCE` sont des phrases à part ; les variables globales ne sont pas initialisées, ce qui est voulu : tout écran qui en lit une est déjà refusé).
- `src/vm.c` : `machine_mode_publication(Machine *m, int actif)` à côté de `machine_mode_scenario` (ligne 798). Interface de publication : `pub_ouvrir`, `pub_lignes`, `pub_etats`, `pub_texte`, `pub_image`, `pub_apparence`, `pub_theme`, `pub_signature` rangent dans une `PageSite` ; `pub_attendre` rend la main **sans événement et sans lancer `Quand on ferme`** (à vérifier : `ISSUE_FIN` ou une issue nouvelle ; `Quand on ferme l'écran` est dans la boucle compilée, `compilateur.c` ligne 2159, donc l'issue doit sortir avant). Nouveau rappel optionnel `ecran_identifiants(contexte, element, const long *ids, const char *const *entites, size_t n)`, appelé par `ecran_montrer_liste` après `ecran_lignes` (les autres interfaces, console, atelier, navigateur, le laissent à `NULL`, comme `ecran_erreurs_zones`). Un rappel équivalent pour les boutons de la fiche (`liens[n]` de `fiche_ecran` désigne déjà l'objet) : `ecran_cibles`.
- `src/vm.c`, `fiche_ecran` : scinder en `fiche_construire(Machine *, Objet *, ...)` (éléments, textes, boutons de lien) et la boucle d'attente. Le mode publication appelle `fiche_construire` directement pour un objet donné, sans tableaux (`tableau_montrer` non appelé), sans « Modifier », « Nouvelle … ». C'est la plus grosse modification de `vm.c` (une centaine de lignes déplacées, aucune ligne de comportement changée : `test_machine` et `test_serveur` le gardent).
- `src/base.c`, `src/base.h` : `base_ouvrir_lecture(const char *chemin, ..., char **erreur)` : `SQLITE_OPEN_READONLY`, jamais `CREATE`, pas de création de tables, pas de migration. Une base absente : « La base « x.grymd » n'existe pas : publie après avoir lancé l'application. ». Une base à migrer : « La base « x.grymd » n'est pas à jour : lance l'application une fois (`grym migration` montre ce qui changera). ». Une base chiffrée : même chemin que `base_ouvrir_chiffree`, mot de passe de `GRYM_MOT_DE_PASSE_BASE` ou question sans écho. Une base plus récente que `grym` : refus existant (art. 13).
- `src/serveur.c` : `page_ecran` est découpée en une fonction qui écrit dans une `Chaine` avec des options `OptionsPage` : `publie` (pas de formulaire, pas de `q`, pas de `grym.js`, pas de croix du titre, pas de boutons radio ni de « Valider les zones »), un rappel `adresse_cible(element, ligne)` pour les liens, `adresse_image(element)` pour les fichiers. Les fonctions `liste`, `cartes`, `zone` (inutile en publication), `graphique` reçoivent les mêmes options. `feuille_de_style` et `feuille_des_places` servent telles quelles. Les en-têtes de `repondre` (Content-Security-Policy) ne s'appliquent pas à un fichier : la politique du site est celle de l'hébergeur (§ 4.4).
- `src/site.c`, `src/site.h` (nouveaux) : parcours, adresses, écriture, republication. Fonctions : `site_publier(const char *programme, const char *base, const char *dossier, char **erreur)`, `site_adresse_ecran`, `site_adresse_objet`, `site_ecrire_fichier_atomique`, `site_remplacer`. `src/chemins.c` : `grym_creer_dossier` (public, `creer_dossier` est `static`, ligne 75), `grym_supprimer_arbre` (n'existe pas : ni `rmdir` ni `nftw` dans `src/`), toutes deux avec variante Windows en caractères larges comme `grym_supprimer`.
- `src/grym.c` : `publier(const char *chemin, const char *base, const char *dossier)`, branché dans `main` (`grym publier fichier.grym [--base f.grymd] [--dossier d]`) et dans l'usage affiché. Sortie par défaut : `fichier.site`, à côté du programme (comme la base, `situer`).
- `Makefile` : `site.c` dans `EXECUTION` ; `sh tests/publier` dans la cible `test`. `CMakeLists.txt` : idem (non lu en détail).
- `docs/web.md` § 4, `docs/grammaire.md` § 22.29 (nouvelle section : `Le site montre …`), `docs/charte-grymoir.md` art. 12 : mises à jour avec chaque patch.

### 4.2 Le parcours, les adresses, le déterminisme

- **Parcours de proche en proche.** File d'écrans, partie de l'accueil. Pour chaque écran : photographie ; chaque bouton qui est un lien ajoute son écran ; chaque ligne d'une liste dont `Quand on choisit` est `Ouvrir la fiche` ajoute l'objet `(entité, identifiant)` à l'ensemble public. Puis, pour chaque objet public : `fiche_construire`, dont les boutons de lien désignent d'autres objets : lien si l'objet est dans l'ensemble public **après le premier tour**, texte sinon. Deux tours obligatoires : la page d'une œuvre est écrite quand on sait si les compositeurs sont publics. Les objets de la corbeille sont déjà écartés des listes (grammaire § 16.12). Une fiche n'ajoute jamais d'objet à l'ensemble (pas de fuite par chaîne de liens).
- **Adresses.** Écran : `index.html` pour l'accueil, `ecran/<nom>.html` ensuite ; objet : `<entité>/<identifiant>.html`. Noms : minuscules, sans accent (`œ` devient `oe`, `é` devient `e`), espaces en tirets. Deux écrans ou deux entités qui donnent le même nom : refus avec les deux noms. Les liens sont relatifs (`../oeuvre/12.html`) : le site marche à la racine d'un domaine comme dans un sous-dossier. Un identifiant n'est jamais réattribué (grammaire § 16.3) : l'adresse d'une œuvre ne désignera jamais une autre œuvre.
- **Déterminisme.** Ce qui varie aujourd'hui dans une page du serveur (§ 3.1) n'existe pas dans le chemin de publication. Les fichiers sont écrits dans l'ordre des adresses (tri par chaîne d'octets), jamais dans l'ordre de découverte. La marque `.grym-site` ne porte pas de date. Seules les pages qui lisent `aujourd'hui` portent « Publié le 28.11.2026 ». Essai : deux publications de la même base dans deux dossiers, `diff -r` vide ; puis une publication après lecture seule de la base (hash de la base inchangé avant/après).
- **Fichiers et images.** Les octets d'un champ `(image)`, `(fichier)`, son (fiche, § 15.7) et ceux de `l'image « … »`, du logo, de la signature, de la police sont copiés dans `fichiers/<empreinte>.<extension>`, l'empreinte étant celle du contenu (SHA-256, déjà dans `vendor/mbedtls`) : stable, sans doublon, sans collision de noms (`Écoutille` : deux « photo.png » différents). L'extension vient du format reconnu (`type_image`). Un fichier absent à la publication : refus qui cite l'objet (l'écran refuse de s'ouvrir de même, § 22.8).
- **Republier** (`web.md` § 4.3, confirmé) : écrire dans `x.site.nouveau` ; si `x.site` existe sans `.grym-site` : refus ; renommer l'ancien en `x.site.ancien`, le nouveau en `x.site`, supprimer l'ancien ; toute étape qui échoue défait les précédentes et supprime le dossier neuf. Un `x.site.nouveau` laissé par un plantage est supprimé s'il porte la marque, sinon refus.

### 4.3 Servir en public : ce qui est fait, ce qui manque exactement

Fait (vérifié dans le code et les docs) :

| Besoin (`web.md` § 6) | État |
|---|---|
| Une machine par visiteur | Fait, sous forme d'un **processus** par visiteur (`aiguilleur.c`, `fork` à `accueillir`, `lancer_session`) : 32 au plus (`MAX_SESSIONS`, ligne 99). Mémoire par processus : non mesurée. |
| Inactivité | Fait : `--inactivite M`, 30 minutes par défaut pour tous. |
| Comptes | Fait : `Les utilisateurs se connectent.` (§ 16.20), mots de passe en PBKDF2-HMAC-SHA256, 600 000 itérations (grammaire § 22.14), cinq essais par session. |
| Cookie de session | Fait : `grym_aiguilleur`, `HttpOnly`, `SameSite=Strict`, `Secure` seulement si TLS (`aiguilleur.c` lignes 630 et 631). |
| Hôte et origine | Fait : `Host` et `Origin` vérifiés (lignes 607 et 608). |
| Frein | Fait : dix jetons faux ou dix nouveaux visiteurs par adresse IPv4 en dix minutes (`frein`, ligne 551). |
| TLS | Fait en local : Mbed TLS, `grym certificat`, `--reseau`. |
| Démarrage automatique | Fait : `--plist`, `--systemd`, `--tache`. |
| Taille des envois | Fait : 64 Mo au plus dans l'aiguilleur (`MAX_CORPS`), 50 Mo côté application. |

Manque, et pourquoi chaque ligne bloque une ouverture publique (chacune vérifiée) :

1. **L'accès par jeton.** Un visiteur sans cookie doit arriver par `/?jeton=…` (`aiguilleur.c` lignes 610 à 640) : sinon « Accès refusé ». Un site public n'a pas de jeton dans son adresse. Il faut un mode ouvert, explicite.
2. **Les noms attendus.** Sans `--reseau`, l'hôte attendu est `127.0.0.1:port` (lignes 759 et 760). Derrière un serveur frontal, `Host` porte le nom public : « Nom d'hôte inattendu. » Il faut déclarer le nom public et l'origine `https://…`.
3. **L'écoute.** Sans `--reseau`, 127.0.0.1 seulement ; avec, toutes les adresses mais **TLS seulement**, certificat du cabinet (ligne 744). Derrière un frontal, il faut du clair sur 127.0.0.1 (ou une adresse dite), sans certificat.
4. **Le frein par adresse.** Il compte l'adresse du pair (`uint32_t ip`). Derrière un frontal, tous les visiteurs ont la même adresse : dix visiteurs en dix minutes bloquent le site entier. Il faut lire l'adresse du visiteur dans un en-tête (`X-Forwarded-For`), **seulement si la requête vient de l'adresse du frontal déclaré**. IPv6 : non pris en charge (IPv4 seulement, `docs/v2.md` § 12).
5. **Le cookie `Secure`.** Posé seulement si l'aiguilleur fait lui-même le TLS : derrière un frontal, le cookie partirait en clair. Option explicite.
6. **Le premier compte.** « Tant qu'aucun utilisateur n'est conservé, la connexion crée le premier » (grammaire § 16.20). Sur internet, le premier venu serait administrateur. Refus en mode public tant qu'aucun utilisateur n'existe : le premier compte se crée en local.
7. **Anonyme et connecté.** `Les utilisateurs se connectent.` bloque le programme avant tout écran : aucun écran n'est ouvert à un visiteur sans compte, et aucune phrase ne dit quel écran est public. Les droits restent des `Refuser`. (Q3.)
8. **Le plafond et le « site plein ».** 32 processus, réponse texte 503 « Trop de sessions ouvertes » (ligne 626) ; pas de page du thème, pas de distinction entre anonyme (5 minutes prévues) et connecté. Un robot qui ouvre 10 visiteurs toutes les 10 minutes depuis une adresse reste sous le frein et occupe des processus : ce n'est qu'un frein par adresse, pas un plafond intelligent.
9. **Le coût d'une connexion.** Une vérification PBKDF2 prend environ 0,7 seconde (grammaire § 22.14) : sur internet, chaque tentative est un levier sur le processeur. Le frein ne compte que les mauvais jetons et les nouveaux visiteurs, pas les mots de passe faux dans une session. Il faut un frein sur les essais de connexion par adresse.
10. **Contre les requêtes intersites.** Aucun jeton par formulaire. Protections actuelles : `SameSite=Strict`, `Origin` vérifié sur POST, numéro d'attente `q`. `web.md` § 6.4 promettait un jeton : à trancher (probablement suffisant tel quel pour un site de petite taille, à tester par `tests/` d'attaque, comme § 5 de `docs/v2.md` l'exige).
11. **WAL.** Aucun `journal_mode` n'est posé : la base est en mode de journal par défaut de SQLite, un écrivain bloque les lecteurs ; seul `sqlite3_busy_timeout(…, 2000)` (ligne 992) attend. `web.md` § 6.2 suppose le WAL. À mesurer avant de le poser : un WAL ne marche pas sur un système de fichiers réseau (documentation SQLite citée par `web.md`), et ajoute deux fichiers à côté de la base (`restaurer_en_attente` en connaît déjà `-wal` et `-shm`, `base.c` lignes 608 à 613).
12. **Argon2id.** `web.md` § 6.4 est périmé : la décision du 16 octobre est PBKDF2.
13. **Journal d'accès.** Les sessions écrivent dans le terminal de l'aiguilleur, sans adresse de visiteur. Le frontal en tient un ; `grym` n'a pas besoin du sien en W2.
14. **La charte.** Art. 11 et `docs/v2.md` § 5 et § 12 : « jamais directement depuis internet », `docs/installation-multiposte.md` § 7 : « le service ne s'y montre pas, et ne doit pas s'y montrer ». Un serveur frontal devant `grym` ne contredit pas la lettre (grym n'écoute que sur la machine), mais l'esprit change. Une révision numérotée de la charte précède tout code du patch 7.

### 4.4 Le guide de déploiement (squelette, à écrire au patch 7)

Deux montages, du plus sûr au plus risqué.

**A. Le site publié (W2), sur un hébergement mutualisé : aucun processus à faire tourner.** On envoie le dossier `x.site` dans le dossier web. Rien à installer : c'est le montage que le guide recommande en premier. Ce que je ne sais pas : le mode d'envoi exact de l'hébergement de base d'Infomaniak (FTP, SFTP, SSH), si le dossier se déploie à la racine d'un domaine ou d'un sous-domaine, et la politique de contenu qu'il envoie par défaut (les pages n'ont besoin que de leurs propres fichiers, sans script ni style écrit).

**B. L'application servie (patch 7), sur un Serveur Cloud.** Ce que disent les pages d'Infomaniak lues le 28 novembre 2026 :
- *Rediriger le trafic web vers un port spécifique* (https://www.infomaniak.com/fr/support/faq/2171/rediriger-le-trafic-web-vers-un-port-specifique) : la page vise le **Serveur Cloud** (HAProxy installé par le Fast Installer, configuré dans le Manager). L'application doit écouter sur un port **de 4000 à 4009**, « sur toutes les interfaces (0.0.0.0) ». La configuration vaut pour le domaine principal de l'hébergement ; pour un alias ou un sous-domaine, une règle de proxy est ajoutée à la main dans le `.htaccess`. L'adresse du visiteur arrive dans `X-Forwarded-For`, que la page dit manipulable : à ne croire que si la requête vient d'un serveur de confiance, dont elle liste les adresses.
- *Understanding SSH script limitations* (https://www.infomaniak.com/fr/support/faq/2276/comprendre-les-limites-des-scripts-ssh) : une commande lancée en SSH s'arrête quand la session se ferme ; un processus qui dépasse la mémoire permise est tué ; sur un Serveur Cloud ces limites peuvent être ajustées, sur un hébergement mutualisé elles sont fixes.
- *Install and configure systemd on a Cloud Server* (https://www.infomaniak.com/fr/support/faq/2571/install-and-configure-systemd-on-a-cloud-server) : systemd s'utilise en mode utilisateur sur un Serveur Cloud, fichiers dans `~/.config/systemd/user/` en 0644, option `--user` à chaque commande, `Restart=always`, activation au démarrage du serveur. C'est exactement ce que produit `grym servir … --systemd` (grammaire § 16.20 pour la connexion, `docs/v2.md` § 12 pour l'unité).

Ce que je ne sais pas, et que le mainteneur doit vérifier sur son serveur avant d'écrire le guide, sans que je le suppose :
- L'hébergement mutualisé (Hébergement Web) permet-il un processus qui reste en vie ? Les pages lues ne le disent pas ; elles ne parlent de HAProxy et de systemd que pour le Serveur Cloud. Je ne le compte pas acquis.
- Le port de 4000 à 4009 écouté sur « toutes les interfaces » est-il joignable de l'extérieur sans passer par HAProxy ? Si oui, `grym` en clair y serait exposé : il faudrait vérifier si l'écoute sur 127.0.0.1 suffit à HAProxy, ou ajouter un filtre sur l'adresse du frontal (point 4).
- Qui fait le HTTPS devant HAProxy, avec quel certificat ? Non lu.
- `loginctl enable-linger` est-il permis (nécessaire pour qu'une unité utilisateur tourne sans session) ? La page lue ne le dit pas.
- Système, architecture, bibliothèque C de la machine : le binaire Linux de `paquet-linux` (compilé par `.github/workflows/publication.yml`, non lu) doit y tourner. Je ne sais pas ce que `paquet-linux` cible exactement.
- Le mainteneur développe sous macOS : le binaire du serveur n'est pas celui de son poste.
- Si le domaine concerné est le domaine principal (HAProxy) ou un sous-domaine (règle `.htaccess`) : je ne sais pas, ni pour `toucheatout.ch`, ni pour ses sous-domaines.

Étapes du guide, à écrire seulement après ces réponses : construire ou télécharger le binaire Linux ; créer le premier compte en local (point 6) ; copier le programme et la base ; écrire l'unité par `--systemd` ; régler le port ; configurer le frontal (en-têtes `Host`, `X-Forwarded-For`, HTTPS) ; essayer de l'extérieur ; sauvegarder la base (`.grymd`, plus le mot de passe de la base, `--trousseau` ou `GRYM_MOT_DE_PASSE_BASE`).

---

## 5. Sécurité et compatibilité (art. 13)

**Compatibilité.** Aucune base ne change : W2 ne fait que lire (et refuse si une migration serait nécessaire). Aucun programme accepté ne change de sens : `Le site montre …` était une erreur d'analyse, c'est maintenant une phrase ; une entité ou variable nommée `site` l'emporte, donc un programme qui s'en servait ne se casse que s'il écrivait précisément cette phrase, qui était refusée. `ecran_identifiants` et `ecran_cibles` sont des rappels facultatifs : console, atelier et navigateur n'ont rien à changer. Les patchs 1 à 5 ne modifient aucun test existant ; le patch 2 déplace du code sans changer de sortie, et `test_serveur` (qui compare la page à des fragments) le prouve.

**Ce qui peut casser.**
- La scission de `page_ecran` (patch 2) : tout `test_serveur` doit passer sans changement. Aucune sortie d'octets de la version servie ne doit bouger.
- La scission de `fiche_ecran` : `tests/ecran-objet` et les tests de fiches de `test_machine`.
- L'ajout d'un rappel à `Interface` : l'atelier (C++) se recompile ; à vérifier qu'il initialise ses `Interface` à zéro.

**Ce qui s'attaque (W2).**
- Une fuite de données : tableaux et boutons de la fiche (omis), champs sensibles (Q2), clé d'un objet non public (accepté, documenté).
- Du HTML injecté par une valeur : même `echapper` que le serveur (§ 2.1 de `web.md`), essai avec un titre qui contient `<script>`.
- Un chemin hors du dossier : les noms de fichiers sont fabriqués (nom nettoyé ou empreinte), jamais pris tels quels d'un champ ; essai avec une entité nommée `../x`. Un lien de dossier (`.site` qui est un lien symbolique) : refus.
- Un programme dont l'accueil lit une variable ou un utilisateur : refusé avant d'écrire.
- Une exécution de code non voulue : aucune phrase de premier niveau, aucun événement, aucune action appelée par un événement. Mais **un calcul appelé par un `dont` ou un texte calculé s'exécute**. Un calcul peut-il avoir un effet de bord ? Le § 15.2 le réserve aux actions (« jamais aux calculs »), et la base est en lecture seule : une écriture échoue. Un envoi web ou un courriel ne passe pas par un calcul. À confirmer par un essai qui appelle un `Conserver` depuis un calcul : il doit être refusé à l'analyse, ou échouer à la publication sans rien écrire.

**Ce qu'on refuse de faire.** Exécuter un événement à la publication ; créer ou migrer une base ; écrire dans un dossier qui n'a pas la marque ; publier tous les écrans publiables sans phrase ; masquer un champ par silence (un champ sensible refusé en clair, jamais supprimé en douce) ; ouvrir un port à internet avant révision de la charte.

---

## 6. Les étapes

Chaque étape se livre en un patch qui passe `make test`, ses essais écrits avant le code.

**Patch 1. La phrase et l'analyse des refus.** `P_SITE`, analyse, forme compacte, forme canonique, aide à la saisie, `grym verifier` qui signale en avertissement les écrans impubliables d'un programme qui porte la phrase (jamais d'erreur : `lancer` et `servir` ne changent pas). Essais : `tests/test_analyseur.c` (la phrase, ses refus : écran absent, document, deux phrases), `tests/test_imprimeur.c` et `tests/test_compact.c` (aller-retour), un script `tests/publier-refus` sur des écrans écrits exprès : un cas par ligne de la table du § 3.3, les messages mot pour mot, y compris sur `projets/Amis du Tilleul` (accueil refusé, avec ses quatre raisons). Ne fait pas encore : écrire quoi que ce soit, ouvrir la base.

**Patch 2. La photographie : base en lecture seule, machine de publication, rendu sans formulaire.** `base_ouvrir_lecture` (refus d'une base absente ou à migrer) ; `machine_mode_publication` et son interface ; `compiler_porte` ; `ecran_identifiants` ; `fiche_construire` ; `OptionsPage` dans `serveur.c`. Essais : `test_base.c` (lecture seule : une écriture échoue, une base absente n'est pas créée, une base à migrer est refusée) ; `test_serveur.c` : une page publiée du même écran que `servir`, sans `name="q"`, sans `<form`, sans `/grym.js`, sans radio ; un test qui compare l'ancien et le nouveau chemin de `page_ecran` pour tous les écrans des projets de `projets/` (octets identiques côté servi). Ne fait pas encore : écrire des fichiers, parcourir plusieurs écrans. C'est le patch qui décide le premier risque : si `compiler_porte` ne tient pas (§ 4.1), on s'arrête là et on rouvre Q1.

**Patch 3. `grym publier` : la commande, le parcours, les adresses.** `src/site.c`, `grym_creer_dossier`, `publier` dans `grym.c`, `--base`, `--dossier`. Écrit les pages, sans fichiers copiés et sans republier (refus si le dossier existe). Essais : `tests/publier` sur `exemples/partotheque-site.grym` : les adresses attendues, le contenu d'une page (« Bach » dans la liste, le lien `../compositeur/<id>.html` dans la fiche d'une œuvre, texte seul pour les genres), une œuvre à la corbeille absente, un compositeur non atteint par la liste absent, **deux publications dans deux dossiers : `diff -r` vide**, la base inchangée (empreinte avant et après). Ne fait pas encore : images, polices, republier.

**Patch 4. Fichiers, images, thème.** Copie par empreinte (champs image, fichier, son ; `l'image « … »` ; logo, signature, police), `style.css` et feuilles de position libre, « Publié le » pour `aujourd'hui`. Essais : `tests/publier` avec une image dans un champ (octets identiques à l'original), une image calculée, un écran en position libre, un écran `aujourd'hui` (la date dans le pied, et seulement là), refus d'un fichier absent, et de nouveau deux publications identiques. Ne fait pas encore : republier, polices embarquées (§ 8).
*Livré en 3.58 (29 novembre 2026), avec ces écarts au plan :* la feuille d'un écran en position libre s'écrit à côté de sa page, `index.css` ou `ecran/<nom>.css` (et non `ecrans/<nom>.css`, § 3.3), pour suivre l'adresse de la page ; un fichier qui n'est ni image ni son garde l'extension de son nom seulement si c'est celle d'un document courant, sinon aucune (un `.html` ou un `.svg` venu d'un champ ne doit jamais être servi comme une page) ; le site entier se fait en mémoire avant que le dossier provisoire ne naisse, pour qu'un refus n'écrive rien ; une image calculée relue de la base restait vide (défaut ancien, corrigé dans la machine, donc aussi pour `grym servir`). Détail : grammaire § 24.9.

**Patch 5. Republier.** `x.site.nouveau`, marque `.grym-site`, remplacement en trois temps, reprise après plantage, `grym_supprimer_arbre`. Essais : `tests/publier-republier` : republier sans changement (mêmes octets), refus d'un dossier sans marque (message mot pour mot), échec injecté à chaque étape (permission refusée sur le dossier parent) qui laisse l'ancien site intact et ne laisse aucun `.nouveau`, fichiers de dates : décision documentée (octets seuls comparés par `rsync --checksum` ou `git diff`, § 6 de `web.md` à ajuster). Ne fait pas encore : rien de public.
*Livré en 3.59 (29 novembre 2026), avec ces écarts au plan :* le dossier neuf garde le nom `x.site.provisoire` des 3.57 et 3.58 (et non `x.site.nouveau`) ; un `x.site.ancien` marqué sans `x.site` reprend sa place avant de commencer ; l'échec du seul retrait final de l'ancien laisse le nouveau site en place, avec un avertissement et le code de sortie 2 ; les échecs de renommage, que les permissions du dossier parent ne savent pas provoquer (elles empêchent déjà de créer le provisoire), sont injectés par `GRYM_PUBLIER_ECHEC` (essais seulement). Détail : grammaire § 24.10.

**Patch 6. Le service derrière un frontal (préparation, sans ouvrir de port).** `grym servir app.grym --sessions --public nom.exemple.ch [--frontal 127.0.0.1] [--cookie-secure]` : écoute en clair sur 127.0.0.1, hôte et origine déclarés, pas de jeton d'adresse, adresse du visiteur lue de `X-Forwarded-For` seulement du frontal déclaré, cookie `Secure` à la demande, refus de démarrer tant qu'aucun utilisateur n'existe, plafond et page « site plein » du thème, frein sur les essais de connexion. Essais : `tests/sessions-public` (sur le modèle de `tests/sessions-reseau`, client Python) : `Host` faux refusé, `X-Forwarded-For` venu d'ailleurs ignoré, dix visiteurs de dix adresses différentes ne se bloquent pas, premier compte refusé, essais de connexion freinés. Ne fait pas encore : exposer quoi que ce soit, ni WAL, ni anonyme.
*Livré en 3.60 (29 novembre 2026), avec ces écarts au plan :* `--public` entraîne `--sessions` et exige `Les utilisateurs se connectent.` (Q3 n'est pas tranchée : pas de visiteur sans compte) ; `--cookie-secure` fixe aussi l'origine attendue (`https://nom`, sinon `http://nom`), pour qu'un oubli refuse les envois au lieu de laisser partir le cookie en clair ; l'adresse du visiteur est la **dernière** du dernier `X-Forwarded-For`, et une adresse IPv6 se compte par réseau de 64 bits (le plan disait « IPv6 : non pris en charge ») ; le frein des connexions épargne les visiteurs déjà connectés de l'adresse ; la page « site plein » n'a pas le thème de l'application, que seule une session connaît, mais une feuille sobre à elle ; la table des freins passe de 64 à 1024 adresses ; l'écoute reste sur 127.0.0.1 seulement, `--frontal` ne servant qu'à dire qui croire. Le plafond reste à 32, à mesurer au patch 7. Détail : grammaire § 24.11.

**Patch 7. WAL mesuré et guide de déploiement.** Mesure du WAL sur la base de `Praxis` ou d'un projet de `projets/` avec des visiteurs simultanés (`tests/sessions-concurrentes`) avant de le poser ; plafond de processus fixé sur une mesure de mémoire par session ; `docs/deploiement-public.md` (montage A et B du § 4.4, écrits après les réponses du mainteneur) ; charte art. 11 révisée. Essai : le guide est lu par `test_guide` s'il contient des exemples exécutables ; sinon, un script `tests/public-local` qui monte l'ensemble sur 127.0.0.1 avec un petit frontal de test. Ne fait pas encore : visiteur anonyme avec écrans propres (Q3).
*Livré en 3.61 (29 novembre 2026), sans code, après la réponse C à Q3 :* le montage B (l'application servie derrière un frontal) sort du guide, qui ne décrit que le montage A et renvoie au VPN pour l'application ; la charte, art. 11, est révisée pour dire cette séparation (1.73), pas pour ouvrir un port ; le WAL est mesuré par `outils/mesure-sessions` et n'est pas posé (aucune réponse en échec sans lui à huit écrivains simultanés) ; le plafond reste à 32 (17 Mo par session de Praxis, base vide) ; pas d'essai du guide : `rsync` manquait là où il a été écrit, sa commande n'a pas été jouée ; pas de `tests/public-local` : `tests/sessions-public` joue déjà le frontal. Détail : grammaire § 24.12.

---

## 7. Les questions qui changent la logique du langage

**Q1. Comment le programme « tourne-t-il » à la publication ?**
- A. La vraie machine, base en lecture seule, interface de photographie, aucune phrase de premier niveau ni événement (ce plan).
- B. Un évaluateur statique à part, qui relit listes, conditions et textes sans machine. Il garantit « rien ne s'exécute », mais redit à la main la sémantique des recherches (§ 16.4), des chemins de colonnes, des calculs : deux sémantiques à tenir d'accord.
- C. Exécuter tout le programme sur une copie de la base. Écarté : les questions, les envois web et les courriels ne se copient pas.
Recommandation : A. Elle garde un seul langage (charte, art. 4) et reprend le patron de `machine_mode_scenario`. Elle oblige à réécrire la phrase de `web.md` (« le programme ne s'exécute pas » devient « seules les lectures s'exécutent »). Le patch 2 est le test de vérité.

**Q2. Que montre la page d'un objet ?**
- A. La fiche déduite complète, comme `web.md` § 4.2 (champs, liens), sans tableaux ni boutons. Un courriel, un téléphone, une date de naissance seraient en ligne.
- B. Seulement les colonnes de la liste qui y mène : sûr, mais deux listes de colonnes différentes pour un même objet n'ont pas de réponse claire.
- C. La fiche complète, avec une phrase pour cacher des champs : `Le site ne montre pas le courriel du membre.` (forme compacte `_site_cache membre.courriel`), et **refus** tant que l'entité a un champ courriel, téléphone ou fichier qu'aucune phrase ne cache : « Le membre a un courriel : écris « Le site ne montre pas le courriel du membre. » ou « Le site montre le courriel du membre. ». »
Recommandation : C, livrée avec le patch 3. Elle coûte une phrase de plus et deux messages, et elle tient le principe de `web.md` § 4 : rien ne sort par mégarde. Mots de passe et secrets sont omis sans phrase, jamais montrés.

**Q3. Un site public a-t-il des visiteurs anonymes ?**
- A. Non en W3 comme en W4 : public signifie connecté. Les pages anonymes sont celles de `grym publier` (statiques).
- B. Une phrase nouvelle, `Les visiteurs voient l'écran d'accueil sans se connecter.`, qui fait de la connexion un écran et non une barrière du programme.
- C. Deux programmes : le site public statique d'un côté, l'application dans un VPN de l'autre (état de `docs/installation-multiposte.md` § 7).
**Tranché le 29 novembre 2026 : C.** Recommandation : C pour ce chantier. Les trois lignes qui manquent (§ 4.3, points 7 à 9) montrent que B est un chantier de langage, de droits et de sécurité à part ; on ne l'ouvre qu'avec un besoin réel d'un client (formulaire d'inscription, annonce d'un match), et seulement après le patch 6.

Questions de détail, à trancher par le mainteneur au patch 1 : un accueil qui ouvre un écran impubliable est-il refusé (recommandé : oui, un lien mort tromperait) ? un bouton `Fermer l'écran.` est-il omis de la page (recommandé : oui) ? l'adresse d'entité est-elle au singulier (recommandé : oui, le pluriel ne se devine pas) ?

---

## 8. Ce qui reste hors du chantier

- **Embarquer les polices Atkinson** dans `grym` (130 Ko, `web.md` § 3.1). Le site publié emploie la police du système tant qu'on ne les embarque pas ; l'embarquement sert aussi `grym servir` et mérite son patch, avec la décision sur leur licence (OFL, à relire dans `vendor/atkinson/`, non relu ici).
- **L'agenda en lecture seule, les onglets avec un script minimal, les fiches d'un autre objet que la ligne choisie** : refus clairs en W2, extensions plus tard.
- **Un moteur de recherche dans le site, un flux RSS, une carte du site, un `robots.txt`** : le dossier se complète à la main.
- **Les noms de domaine, le HTTPS du site publié, le déploiement par `rsync` ou FTP** : propres à l'hébergeur ; le guide n'en dit que ce qui est sourcé.
- **Visiteurs anonymes avec écrans propres, rôles déclarés, `le visiteur`** : web.md § 6.3, chantier de grammaire distinct (Q3).
- **WAL au-delà de la mesure du patch 7, multi-processus, plusieurs machines** : un seul serveur, une seule base (charte, art. 1 : pas de site à fort trafic).
- **IPv6 dans l'aiguilleur** : seulement si un frontal l'impose.
- **Le texte de la charte** : art. 11 révisé au patch 7, jalons W2 à W4 mis à jour à chaque patch (`docs/charte-grymoir.md`, art. 12).
