# GrymoiR : mettre un site en ligne

Version 0.1, écrite le 29 novembre 2026.
Référence : charte 1.73, art. 11 ; grammaire 3.61, § 24 ; `docs/web.md`, § 4 et § 6 ; `docs/installation-multiposte.md`, § 7 ; plan `docs/conceptions/3-web-public.md`.
Toute modification passe par une révision numérotée.

---

## 1. La décision : deux programmes, deux endroits

Décidé le 29 novembre 2026 (question Q3 du plan, réponse C) :

- **Ce que tout le monde voit est un site publié** : un dossier de pages fixes, fait par `grym publier`, envoyé chez un hébergeur. Aucun processus ne tourne, aucune base n'est en ligne, personne ne se connecte.
- **L'application, avec ses comptes et ses données, ne se montre pas à internet.** Elle tourne sur le poste, ou sur le réseau du cabinet (`grym servir --reseau`). Depuis l'extérieur, on la rejoint par un VPN (`docs/installation-multiposte.md`, § 7).

Ce sont deux programmes, ou deux usages du même : l'un dit `Le site montre l'écran …` et se publie, l'autre se sert aux postes du cabinet. Un site public n'a donc pas de visiteur connecté, et l'application n'a pas de visiteur anonyme.

Ce que ce guide ne couvre pas, parce que la décision l'écarte : servir l'application à des visiteurs d'internet. La pièce technique existe (`grym servir --public`, grammaire § 24.11), elle n'écoute que sur la machine, et elle reste une préparation : voir § 5.

## 2. Publier le site

Sur le poste où vit la base :

```
grym verifier association.grym
grym publier association.grym
```

- `grym verifier` dit d'avance ce qu'une page fixe ne saurait pas montrer (grammaire § 24.3).
- `grym publier` lit la base sans rien y écrire et fait le dossier `association.site`, à côté du programme (`--dossier` pour un autre endroit, `--base` pour une autre base ; grammaire § 24.5). Tout refus se dit avant d'écrire quoi que ce soit.
- Publier de nouveau remplace le site en entier (grammaire § 24.10). Code de sortie : 0 publié, 1 rien n'est changé, 2 publié mais l'ancien dossier reste à effacer.

Avant d'envoyer, ouvre `association.site/index.html` dans un navigateur : c'est exactement ce que les visiteurs verront. Les liens sont relatifs : le site marche à la racine d'un domaine comme dans un sous-dossier.

## 3. Ce que le dossier contient, et ce qu'il ne contient pas

- Des pages HTML, une feuille `style.css`, les images et fichiers des objets publiés sous `fichiers/`, et la marque `.grym-site`. Aucun script, aucun formulaire, aucune adresse du poste.
- Seulement ce que les écrans publiés montrent. Un courriel, un téléphone, un fichier ne sortent que si le programme le dit (`Le site montre le courriel du membre.`) ; un mot de passe, jamais (grammaire § 24.6).
- La marque `.grym-site` est un petit fichier de texte sans date. Elle part avec le site ; c'est elle qui permet à `grym publier` de reconnaître son dossier.

Relis la liste des pages au moins une fois : ce qui est publié est public, et une page partie chez un hébergeur ou dans la mémoire d'un moteur de recherche ne se reprend pas.

## 4. Envoyer le dossier chez l'hébergeur

Le principe vaut pour tout hébergeur : le **contenu** de `association.site` va dans le dossier que l'hébergeur sert pour le domaine.

**Comparer les octets, jamais les dates.** Chaque publication réécrit tous les fichiers : leurs dates changent toutes, leurs octets presque jamais (grammaire § 24.10). Un outil qui compare les dates renverrait tout le site à chaque fois.

Avec `rsync`, par SSH :

```
rsync --recursive --checksum --delete association.site/ compte@serveur:chemin/du/site/
```

- `--checksum` compare les contenus ; `--delete` retire du serveur les pages qui n'existent plus (un objet supprimé, mis à la corbeille, ou qu'aucune liste ne montre plus).
- La barre oblique après `association.site/` compte : elle envoie le contenu du dossier, pas le dossier lui-même.
- `--delete` efface, dans le dossier de destination, tout ce qui ne vient pas du site. Le dossier de destination ne doit servir qu'à ce site. Un essai à blanc avant le premier envoi : la même commande avec `--dry-run`.
- **Non éprouvé** : cette commande n'a pas été jouée par les essais de GrymoiR (pas de `rsync` dans l'environnement où ce guide a été écrit). Elle suit le manuel de `rsync` ; joue-la d'abord avec `--dry-run`.

Sans `rsync`, un client SFTP fait l'affaire, en remplaçant tout le dossier à chaque fois : le site est petit.

### 4.1 Chez Infomaniak (lu le 29 novembre 2026)

Ce que disent ses pages d'aide :

- Un site sur un hébergement Apache / PHP (Hébergement Web ou Serveur Cloud) est joignable par FTP, SFTP et SSH ; SFTP passe par le port 22. Un utilisateur FTP / SSH est créé avec le site. (« Comprendre les protocoles FTP, SFTP et SSH pour un hébergement Web », mise à jour le 2 novembre 2026, https://faq.infomaniak.com/446 ; « Gérer les comptes FTP / SSH », https://faq.infomaniak.com/1982)
- L'adresse du serveur se lit dans le Manager, sous « FTP / SSH » ; le chemin absolu de l'hébergement, sous « Plus d'informations ». (« Transférer des fichiers par SCP », https://faq.infomaniak.com/2461)
- Un site ajouté à un hébergement reçoit par défaut un dossier `/sites/<domaine>`, ou l'emplacement choisi à la main. (Aide « Hébergement Web », ajout d'un site, https://www.infomaniak.com/fr/support/faq/admin2/hebergement-web)
- Sans rien installer : « Web FTP », dans le Manager, envoie des fichiers de moins de 50 Mo. (« Accéder rapidement au serveur (Web FTP) », mise à jour le 24 septembre 2026, https://faq.infomaniak.com/1130)

Ce que je ne sais pas, et qu'il faut regarder sur ton hébergement avant le premier envoi :

- si `rsync` est installé sur le serveur (la commande du § 4 en a besoin des deux côtés) ; les pages lues ne le disent pas ;
- les en-têtes que le serveur ajoute aux pages (cache, politique de contenu) ; le site n'a besoin que de ses propres fichiers ;
- si le dossier du domaine contient déjà autre chose : `--delete` l'effacerait.

## 5. L'application : jamais en ligne

- **Au cabinet** : `grym servir app.grym --reseau dossier`, en TLS, avec les certificats du cabinet (`docs/installation-multiposte.md`).
- **Hors du cabinet** : un VPN place le portable sur le réseau du cabinet ; il ouvre alors la même adresse (`docs/installation-multiposte.md`, § 7).
- **`grym servir --public`** (grammaire § 24.11) sait tourner derrière un serveur frontal, sur 127.0.0.1 seulement. Rien ne l'expose, et ce guide ne dit pas comment l'exposer : la charte (art. 11) ne le permet pas. Le jour où un besoin réel demandera une application ouverte à internet, cela passera d'abord par une révision de la charte.

Mesures du 29 novembre 2026 (`outils/mesure-sessions`, Linux x86_64, deux cœurs ; non rejouées sur un Mac) :

- Huit visiteurs qui écrivent en même temps, 200 réponses chacun, trois passes : aucune réponse en échec, délai médian 5 à 6 ms, 95e centile 82 à 83 ms, pire délai 0,7 à 1,4 s. Avec la même base mise en WAL : médiane 6 ms, 95e centile 38 à 40 ms, pire délai 0,4 à 0,8 s.
- **Le WAL n'est pas posé.** Il divise par deux les attentes rares, sans rien réparer : rien n'échoue sans lui à cette charge, qui dépasse de loin celle d'un cabinet. Il ajouterait deux fichiers à côté de la base, et ne fonctionne pas sur un système de fichiers réseau (SQLite, « Write-Ahead Logging », https://www.sqlite.org/wal.html). La question se rouvre si une mesure sur place montre des réponses en échec.
- Mémoire d'une session : 5 Mo pour un programme de quinze lignes, 17 Mo pour Praxis à son écran de bienvenue, sur une base vide. Trente-deux sessions de Praxis : de l'ordre de 550 Mo. Le plafond reste à 32. Avec une base remplie, non mesuré.

## Journal des révisions

| Version | Date | Changement |
|---------|------|------------|
| 0.1 | 2026-11-29 | Premier guide, après la décision Q3 = C : le site publié chez un hébergeur, l'application jamais en ligne ; l'envoi par comparaison d'octets ; ce que disent les pages d'Infomaniak ; les mesures des sessions et du WAL. |
