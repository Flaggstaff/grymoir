# Conceptions : huit chantiers (28 novembre 2026)

Huit plans de chantier pour GrymoiR, écrits le 28 novembre 2026 après la campagne d'essais du cœur (grammaires 3.44 à
3.49). Chacun suit le même plan : thèse, ce qui existe déjà, le langage, l'architecture, sécurité et compatibilité, les
étapes livrables, les questions de logique, ce qui reste hors du chantier.

**Ce sont des plans, pas des décisions.** Chaque fichier a été écrit par une IA qui a lu le code (le modèle est noté
ci-dessous) ; seule la partie « langage » du premier a été relue en entier. Ce qu'un plan affirme sur le code se
vérifie dans le dépôt, qui fait foi. La section 7 de chaque plan pose des questions de logique : aucune n'est tranchée
tant que le mainteneur n'a pas répondu, sauf celles du chantier 1, notées plus bas. Une décision prise passe dans la
charte et la grammaire par une révision numérotée ; elle ne vit pas ici.

| # | Fichier | Chantier | Écrit par | État |
|---|---------|----------|-----------|------|
| 1 | `1-programme-qui-vit-seul.md` | Les échéances (`Chaque jour à 7:00 :`) et le dossier surveillé | Claude Opus | fait (grammaire 3.50 à 3.54 et 3.64, § 23) |
| 2 | `2-recevoir-du-monde.md` | Une requête web entrante, le courriel entrant, l'agenda iCalendar | Claude Opus | fait sans les portes (décidé) : 3.62, 3.63, 3.65 (§ 25) |
| 3 | `3-web-public.md` | `grym publier` (jalon W2) et servir derrière un serveur frontal | Claude Sonnet | fait : 3.55 à 3.61 (§ 24) |
| 4 | `4-telephone.md` | Le navigateur du téléphone, puis la base emportée et rapportée | Claude Opus | voie A faite (3.66, § 22.29) ; voie B en attente |
| 5 | `5-ecole-blocs.md` | L'éditeur par blocs, vue du texte, et le mode classe | Claude Opus | plan |
| 6 | `6-donnees-des-autres.md` | Reprendre un ancien système ; l'entité extérieure | Claude Sonnet | plan |
| 7 | `7-plusieurs-langues.md` | L'interface et les documents d'une application en plusieurs langues | Claude Sonnet | plan |
| 8 | `8-catalogue.md` | Partager des bibliothèques et des modèles d'application | Claude Sonnet | plan |
| 9 | `9-hyperclap.md` | Le montage vidéo : `(vidéo)`, la ligne de temps, l'aperçu, l'annulation | Claude Fable | l'annulation (3.67, § 22.30), le type `(vidéo)` (3.68, § 15.11), le `.clap` version 2 (`docs/clap-2.md`), le cœur de la ligne de temps (3.69, § 22.31), le JSON lu en table (3.70, § 13.11 bis) et `projets/HyperClap` en application (entités, écran, règles de Le Clap, import et export d'un `.clap` sans perte, couper, dupliquer, enlever, détacher le son, les fondus, les repères, la médiathèque, 60 scénarios), l'aperçu (3.76, § 22.32), les fichiers du disque et le film en huit formats (`grym-film`, `docs/film.md`, atelier 1.37) faits ; l'éprouvette attend la machine du monteur |

Le neuvième plan s'est ajouté le 1er décembre 2026. Ses décisions de départ (Flaggstaff, le même jour) : moteur de
rendu libre, dans ce dépôt ; GES d'abord, derrière une interface, MLT en repli ; la logique de montage du Clap gardée ;
le format `.clap` gardé ; le plus possible en GrymoiR ; Windows d'abord, puis macOS et Linux.

## Décisions prises pour le chantier 1 (Flaggstaff, 28 novembre 2026)

- Une occurrence manquée (ordinateur éteint) se rattrape une fois au démarrage, même si plusieurs ont sauté.
- Un échec sans personne devant l'écran : la transaction est annulée, l'échec va dans un journal de la base, et
  l'application le montre à la prochaine ouverture.
- Le bloc d'une échéance voit les déclarations et la base, jamais les variables du programme.
- `aujourd'hui` reste le jour réel ; `la date prévue` et `l'heure prévue` donnent l'occurrence.
- Un fichier arrivé reste en place ; la base s'en souvient.

## Décisions prises pour le chantier 9 (Flaggstaff, 1er décembre 2026)

Les six questions du § 7 du plan sont tranchées :

- L'annulation se déclare par écran (`L'écran X permet d'annuler.`). Sans la phrase, rien ne change.
- Un geste annulé défait les écritures d'un événement dans la base, et rien d'autre. Un événement qui a envoyé,
  imprimé ou écrit un fichier ne s'annule pas, et on ne remonte pas au-delà.
- La pile d'annulation vit tant que l'écran est ouvert ; elle ne survit pas à sa fermeture.
- Le temps d'un montage se compte en images, en nombres entiers ; la cadence est un champ du projet. Pas de type
  « durée ».
- Pendant qu'on tire un plan, l'élément applique seul un aimant simple ; la règle écrite en GrymoiR s'applique au
  lâcher.
- L'aperçu rend la liste montrée en ligne de temps dans le même écran ; un aperçu sans ligne de temps est refusé.

La règle « ne touche à rien sous `projets/` ni `src/atelier/` » est levée pour ce chantier.

## Constats à vérifier d'abord, parce qu'ils touchent ce qui est déjà publié

Lus dans le code par les auteurs des plans, pas encore reproduits par un essai :

- plan 4, étape A1 : l'aiguilleur répond 403 à un marque-page rouvert avec un cookie encore valable, et ne libère
  jamais les places de visiteurs (503 au 33e jusqu'au redémarrage) ;
- plan 4, étape A2 : l'agenda et `large de N caractères` écrivent des attributs `style` que la politique de sécurité
  de la page (`style-src 'self'`) doit faire ignorer par le navigateur ;
- plan 3 : servi sur internet, le premier visiteur créerait le premier compte (grammaire, § 16.20) ;
- plan 3 : `docs/web.md`, § 6.4, cite encore Argon2id alors que la décision du 16 octobre 2026 est PBKDF2.
