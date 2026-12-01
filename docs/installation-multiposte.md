# Installer Praxis sur plusieurs postes d'un cabinet

Version 1.3, révisée le 1er décembre 2026 (§ 8 : depuis un téléphone). Pour un cabinet équipé de Mac, qui veut ouvrir Praxis sur plusieurs postes.

Par défaut, Praxis tourne sur **un seul poste** : on l'ouvre, on travaille, rien d'autre à régler. Ce guide ne sert que si le
cabinet choisit le **multiposte**. Ce choix active aussi la Direction et l'Équipe (deux mots de passe) et le Personnel
(les salaires).

Le principe : un Mac du cabinet, le **poste principal**, garde la base et la sert aux autres par le réseau du cabinet,
chiffrée. Les autres postes ouvrent simplement une adresse dans Safari. Personne d'autre que les postes du cabinet ne voit
quoi que ce soit, et rien ne passe en clair.

## Ce qu'il faut

- Le poste principal : le Mac où Praxis est déjà installée et où vit la base. Il reste allumé pendant les heures de travail.
- `grym`, construit sur ce Mac depuis le dépôt de GrymoiR (`make` dans `~/Downloads/grymoir`). Les commandes ci-dessous
  l'appellent `~/Downloads/grymoir/grym`.
- Les autres postes : des Mac (ou toute machine avec un navigateur récent), sur le même réseau que le poste principal.

## 1. Allumer le multiposte (poste principal, une fois)

1. Ouvrir Praxis, entrer en Direction.
2. Configuration, fiche du cabinet : allumer **Multiposte**.
3. Configuration, **Accès** : poser le mot de passe de la Direction, puis celui de l'Équipe.

Sans ces deux étapes, Praxis refuse d'être servie par le réseau, avec un message qui dit quoi faire.

## 2. Donner un nom au poste principal (une fois)

Les autres postes le trouveront par ce nom. Sur le poste principal : menu Pomme, Réglages Système, Général, Partage ; en
bas, « Nom d'hôte local », Modifier. Choisir un nom court, sans espace ni accent, par exemple `praxis` : le Mac s'appelle
alors `praxis.local` sur le réseau du cabinet.

Source : Apple, « Modifier le nom ou le nom d'hôte local de votre ordinateur sur Mac »,
https://support.apple.com/fr-afri/guide/mac-help/mchlp2322 (consulté le 8 novembre 2026). Apple y précise que le nom
d'hôte local se termine par `.local` et ne distingue pas les majuscules.

## 3. Créer les certificats du cabinet (une fois, puis tous les deux ans)

Dans le Terminal du poste principal :

```
~/Downloads/grymoir/grym certificat ~/Cabinet "Cabinet Seydoux" praxis.local
```

Quatre fichiers apparaissent dans `~/Cabinet` :

| Fichier | Ce que c'est | Où il va |
|---|---|---|
| `autorite.crt` | l'autorité du cabinet | sur **chaque poste**, comme autorité de confiance (étape 4) |
| `autorite.cle` | sa clé | **hors du poste principal**, sur une clé USB rangée au cabinet |
| `serveur.crt`, `serveur.cle` | le certificat du poste principal | restent dans `~/Cabinet` |

Le certificat du serveur vaut 800 jours. Avant son échéance, ou si le nom change : remettre `autorite.cle` dans
`~/Cabinet`, relancer la même commande (l'autorité ne change pas, les postes n'ont rien à refaire), puis ranger de nouveau
la clé.

## 4. Faire confiance à l'autorité, sur chaque poste (une fois par poste)

Copier `autorite.crt` sur le poste (clé USB, AirDrop), puis :

1. Double-cliquer le fichier : Trousseaux d'accès l'ajoute. Choisir le trousseau « Session ».
2. Dans Trousseaux d'accès, double-cliquer le certificat « Autorité GrymoiR de Cabinet Seydoux ».
3. Déplier « Se fier », puis choisir **Toujours approuver** pour « Lors de l'utilisation de ce certificat ».
4. Fermer la fenêtre ; macOS demande le mot de passe du Mac.

Sources : Apple, « Modifier les réglages de confiance d'un certificat dans Trousseaux d'accès sur Mac »,
https://support.apple.com/fr-afri/guide/keychain-access/kyca11871/mac ; « Modifier des politiques de confiance concernant
les certificats sur Mac », https://support.apple.com/fr-afri/guide/keychain-access/mchlp2824/mac (consultés le
8 novembre 2026).

Ne jamais accepter une alerte « Cette connexion n'est pas privée » en cliquant « Visiter quand même » : si elle apparaît,
c'est que l'étape 4 manque sur ce poste, ou que quelqu'un se fait passer pour le poste principal.

## 5. Ouvrir le service (poste principal, chaque matin)

Fermer d'abord l'application Praxis sur le poste principal, puis, dans le Terminal :

```
~/Downloads/grymoir/grym servir "/Applications/Praxis-N.app/Contents/Resources/Programme/Praxis.grym" \
    --reseau ~/Cabinet \
    --base "$HOME/Library/Application Support/Praxis-N/Praxis.grymd" \
    --ecriture "$HOME/Documents/Praxis-N"
```

(`Praxis-N` : le nom de l'application du cabinet, celui qu'affiche le Finder ; `Praxis-L` chez Lorianne.)

- `grym` demande **une fois** le mot de passe des données de Praxis, celui que l'application demande à chaque lancement.
  Les autres postes n'ont pas à le connaître.
- `--base` et `--ecriture` font servir **la base de l'application**, pas une copie : ce que les postes font se retrouve
  dans Praxis, et inversement.
- Le Terminal affiche l'adresse : `https://praxis.local:8443/?jeton=…`. C'est elle qu'on ouvre sur chaque poste, et on
  la garde en marque-page : elle reste la même d'un matin à l'autre. Si un poste est perdu ou volé, effacer le fichier
  `~/Cabinet/jeton` : la relance suivante donne une adresse neuve, et les anciens marque-pages ne mènent plus nulle part.
- Un poste qui se trompe trop souvent d'adresse, ou ouvre trop de sessions, attend dix minutes.
- macOS peut demander si `grym` accepte les connexions entrantes : répondre Autoriser.
- Le soir : Ctrl+C dans le Terminal arrête le service, et toutes les sessions avec lui.

Sur un poste, Safari ouvre l'adresse ; Praxis demande « Qui est là ? » : le mot de passe de la Direction ou celui de
l'Équipe. Si deux personnes changent le même champ du même patient en même temps, la seconde reçoit un message et
recommence ; rien ne s'écrase (grammaire, § 16.6).

## 6. Démarrer seul, à l'ouverture de session (une fois)

Le service peut démarrer tout seul quand le poste principal ouvre la session, et se relancer s'il s'arrête. Le mot de
passe des données vient alors du **trousseau** du Mac, où il est rangé chiffré ; jamais d'un fichier.

1. Ranger le mot de passe des données dans le trousseau, une fois (`security` le demande sans l'afficher) :

   ```
   security add-generic-password -a "$USER" -s "GrymoiR Praxis-N" -U -w
   ```

2. Faire écrire à `grym` le fichier de démarrage, avec la même commande qu'à l'étape 5, plus `--trousseau` et `--plist` :

   ```
   ~/Downloads/grymoir/grym servir "/Applications/Praxis-N.app/Contents/Resources/Programme/Praxis.grym" \
       --reseau ~/Cabinet \
       --base "$HOME/Library/Application Support/Praxis-N/Praxis.grymd" \
       --ecriture "$HOME/Documents/Praxis-N" \
       --trousseau "GrymoiR Praxis-N" --plist > ~/Library/LaunchAgents/ch.grymoir.Praxis.grym.plist
   launchctl load ~/Library/LaunchAgents/ch.grymoir.Praxis.grym.plist
   ```

3. La première fois, macOS demande si `security` peut lire ce mot de passe : « Toujours autoriser ».

Ce que fait le fichier : macOS lance le service à l'ouverture de session (`RunAtLoad`) et le relance s'il s'arrête
(`KeepAlive`) ; ses messages vont dans `~/Library/Logs/GrymoiR-Praxis.grym.log`. Pour l'arrêter :
`launchctl unload ~/Library/LaunchAgents/ch.grymoir.Praxis.grym.plist`.

Sources : Apple, « Creating Launch Daemons and Agents » (archive de la documentation, consultée le 8 novembre 2026),
https://developer.apple.com/library/archive/documentation/MacOSX/Conceptual/BPSystemStartup/Chapters/CreatingLaunchdJobs.html ;
l'aide de `security`, dont le code est publié par Apple : « Specify -w as the last option to be prompted », « -w Display
only the password on stdout » (https://opensource.apple.com/source/Security/Security-57740.51.3/SecurityTool/security.c.auto.html).
Non éprouvé sur un Mac au 8 novembre 2026 : à essayer avant de l'installer chez un cabinet.

**Sous Linux** (9 novembre 2026), `--systemd` à la place de `--plist`, le mot de passe rangé par `secret-tool` :

```
grym servir ~/Praxis/Praxis.grym --reseau ~/Cabinet --trousseau "GrymoiR Praxis-N" --systemd \
    > ~/.config/systemd/user/grymoir-praxis.service
systemctl --user daemon-reload
systemctl --user enable --now grymoir-praxis.service
loginctl enable-linger "$USER"
```

La dernière ligne garde le service même sans session ouverte (loginctl(1)). Ses messages : `journalctl --user -u grymoir-praxis`.

**Sous Windows** (9 novembre 2026), `--tache`, puis l'import dans le Planificateur de tâches :

```
grym.exe servir C:\Praxis\Praxis.grym --reseau C:\Cabinet --trousseau "GrymoiR Praxis-N" --tache > praxis.xml
schtasks /Create /TN "GrymoiR Praxis" /XML praxis.xml
```

Sources : systemd.service(5), systemd.unit(5), loginctl(1) (pages de manuel de systemd, freedesktop.org) ; Microsoft,
« Task Scheduler Schema » (https://learn.microsoft.com/windows/win32/taskschd/task-scheduler-schema) et « schtasks create »
(https://learn.microsoft.com/windows-server/administration/windows-commands/schtasks-create). Le fichier produit est vérifié
par `tests/demarrage` ; le démarrage réel n'a été éprouvé ni sous Linux ni sous Windows au 9 novembre 2026.

## 7. Depuis l'extérieur

Jamais directement par internet : le service ne s'y montre pas, et ne doit pas s'y montrer. Pour travailler hors du
cabinet, un VPN (WireGuard, Tailscale ou celui du routeur) place le portable sur le réseau du cabinet ; il ouvre alors la
même adresse. Le choix et le réglage du VPN dépendent du routeur du cabinet : ce guide ne les couvre pas encore.

Ce que le cabinet veut montrer à tous (ses horaires, ses soins) est un site publié, à part : des pages fixes faites par
`grym publier`, envoyées chez un hébergeur (`docs/deploiement-public.md`).

## 8. Depuis un téléphone *(grammaire 3.66, § 22.29)*

Le téléphone est un poste comme un autre : sur le réseau du cabinet (son Wi-Fi), ou par le VPN du § 7 ; il ouvre la même
adresse, et les écrans s'adaptent à sa largeur. **Rien de ce qui suit n'a encore été éprouvé sur un vrai téléphone.**

1. **Faire confiance à l'autorité** (une fois par téléphone), comme au § 4 :
   - **iPhone** : envoyer `autorite.crt` au téléphone (AirDrop, ou un courriel à soi-même), le toucher, puis installer le
     profil depuis Réglages (le chemin exact, de mémoire, n'est pas vérifié) ; puis Réglages > Général > Informations > Réglages
     des certificats, et activer la confiance totale pour « Autorité GrymoiR de … ». Source : Apple, « Approuver les
     profils de certificat installés manuellement sous iOS, iPadOS et visionOS », https://support.apple.com/fr-fr/ht204477
     (consulté le 1er décembre 2026). Apple n'y cite que des clés RSA ; l'autorité du cabinet a une clé à courbe
     elliptique (P-256) : qu'un iPhone l'accepte n'est pas vérifié.
   - **Android** : Paramètres > Sécurité > Chiffrement et identifiants > Installer un certificat > Certificat d'autorité
     de certification (de mémoire ; les libellés changent d'un fabricant à l'autre). Que Chrome pour Android s'y fie
     pour une page n'est pas vérifié.
2. **Ouvrir l'adresse affichée** par le poste principal (`https://praxis.local:8443/?jeton=…`, § 5), dans Safari ou Chrome.
   Qu'un téléphone Android trouve un nom en `.local` n'est pas vérifié non plus.
3. **La poser sur l'écran d'accueil** : dans Safari, Partager > Sur l'écran d'accueil ; dans Chrome pour Android, le menu,
   puis « Ajouter à l'écran d'accueil ». L'icône est le logo de l'application, s'il en a un ; elle rouvre l'application
   sans barre d'adresse.

Un téléphone perdu porte l'adresse à jeton sur son écran d'accueil : effacer `~/Cabinet/jeton` (§ 5) en donne un neuf au
prochain démarrage du service, et retire l'accès à tous les marque-pages et à toutes les icônes ; il faut alors redonner la nouvelle adresse à chaque poste. `Les utilisateurs se connectent.` (grammaire,
§ 16.20) reste la vraie défense.

## Ce qui n'est pas encore fait

- **Le poste principal comme poste de travail** pendant le service : par Safari, sur la même adresse, comme les autres.
  L'application et le service ouverts en même temps sur la même base n'ont pas encore été éprouvés sur un Mac.
- **Un poste principal sous Windows** : le service y tourne (`grym.exe`, mêmes commandes ; le mot de passe des données se
  range par `cmdkey /generic:"GrymoiR Praxis-N" /user:grymoir /pass` et se lit par `--trousseau`), mais il n'a été
  éprouvé que sous Wine ; son démarrage automatique passe par `--tache` (§ 6), non éprouvé. Un poste Windows se connecte par son navigateur, après avoir
  installé l'autorité (magasin de certificats de Windows).

Le détail technique : `docs/v2.md`, § 11 (les sessions) et § 12 (le réseau).
