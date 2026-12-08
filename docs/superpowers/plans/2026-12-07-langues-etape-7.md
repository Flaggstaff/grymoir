# Chantier 7, étape 7 : la langue d'un document, d'un courriel, d'un export, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** un document, un courriel ou un export s'écrit dans la langue de son **destinataire**, pas dans celle de l'employé qui clique : `, en allemand` ou `, dans la langue de x` après un document (valeur, `Ouvrir`, `Enregistrer`), un courriel, un export. La quittance de Praxis sort en allemand pour un patient germanophone, avec ses libellés, sa date, ses nombres et sa QR-facture.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, § 3.3 (3), § 3.4 (l'exemple de Praxis), § 4.2 (`LANGUE`, `LANGUE_FIN`, `langue_rendu`, règle de sûreté), § 4.5 (PDF, `rapport.cpp`, intitulés de la QR-facture), § 4.6.

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet.
- Numéros (reste 3 dans la division par 5) : grammaire **3.158**, machine **2.98**, atelier **1.143**. Renuméroter au rebase.
- Syntaxe (par position, aucun mot réservé) : `, en <langue>` et `, dans la langue de <expression>` à la fin d'un document comme valeur (`le document de quittance, en allemand`), de `Ouvrir le document …`, `Enregistrer le document … dans « ….pdf »`, `Envoyer un courriel …` (avant `et le texte suivant :` s'il y en a un), `Exporter … dans « ….csv »`. `x` est un texte qui nomme une langue (nom français ou code, `langue_par_nom`) ; à l'exécution, une langue que l'application ne parle pas échoue avec la sorte `langue` et le message de l'étape 1 (« L'application ne parle pas italien : elle parle français et allemand. ») ; une valeur absente échoue de même (« La langue de x est absente. » à mettre dans la table des messages). Forme compacte : `_en <langue>`, `_dans_langue <expression>` en fin de phrase ou de valeur.
- Machine : `LANGUE` (dépile un texte, vérifie, pose `langue_rendu` et garde l'ancienne sur une petite pile) et `LANGUE_FIN` (la rend). Au point d'échec rattrapé (là où `restaurer_photo` rend l'état), au début de chaque événement et à la fin d'une exécution : `langue_rendu = langue_session`, pile vidée. **Tout ce qui traduit** (catalogue, libellés, valeurs permises, mots livrés, chrome des documents, messages) lit désormais `langue_rendu`, qui vaut `langue_session` hors d'une portée.
- Règle de sûreté (§ 4.2) : `suivi de`, `{…}`, `vaut`, `devient`, les clés et la base ne changent jamais avec la langue de **session** ; à l'intérieur d'une portée explicite, le texte rendu du document, du courriel ou de l'export suit la langue de rendu, y compris le style de nombres et de dates.
- Style des nombres dans une portée explicite (source : CLDR 47, lu par Babel 2.18 le 7 décembre 2026 ; fr_CH : regroupement U+202F, virgule ; de_CH et it_CH : regroupement U+2019, point ; en_CH : U+2019, point). GrymoiR garde **son apostrophe droite** pour regrouper (choix du 27 septembre 2026, « 1'234,50 ») ; seule la marque décimale change : français `1'234,50`, allemand et italien `1'234.50`, anglais `1'234.50`. La règle des quatre chiffres (pas de séparateur jusqu'à 9999 sans décimales) vaut dans toutes les langues. Dates : `jour.mois.année` dans les quatre langues (choix de la conception, non vérifié pour l'anglais : à noter tel quel dans la grammaire) ; `en toutes lettres` suit `langue_rendu`.
- Le document : `document_html` et l'export HTML écrivent `lang` de la langue de rendu ; « Édité le » (vm.c ~5825) par le chrome ; `rapport.cpp` lit `lang` dans `page_html` (sans changer la signature de `rendre_pdf`) pour le pied de page (« page %1 / %2 ») et les intitulés de la QR-facture.
- Intitulés de la QR-facture (source : SIX, *Swiss Implementation Guidelines for the QR-bill*, version 2.3 du 20.11.2023, en vigueur depuis le 21.11.2025, annexe C, tableau 23 « Multilingual headings », p. 63 ; pour l'italien « Valuta », le *Style Guide QR-fattura* de SIX, la case du tableau 23 n'ayant pas pu être lue) :
  | français (actuel) | allemand | italien | anglais |
  |---|---|---|---|
  | Récépissé | Empfangsschein | Ricevuta | Receipt |
  | Section paiement | Zahlteil | Sezione pagamento | Payment part |
  | Compte / Payable à | Konto / Zahlbar an | Conto / Pagabile a | Account / Payable to |
  | Référence | Referenz | Riferimento | Reference |
  | Informations supplémentaires | Zusätzliche Informationen | Informazioni supplementari | Additional information |
  | Payable par | Zahlbar durch | Pagabile da | Payable by |
  | Payable par (nom/adresse) | Zahlbar durch (Name/Adresse) | Pagabile da (nome/indirizzo) | Payable by (name/address) |
  | Monnaie | Währung | Valuta | Currency |
  | Montant | Betrag | Importo | Amount |
  | Point de dépôt | Annahmestelle | Punto di accettazione | Acceptance point |
  | En faveur de | Zugunsten | A favore di | In favour of |
  | A détacher avant le versement | Vor der Einzahlung abzutrennen (SIX, *Style Guide QR-Rechnung*) | **pas de texte trouvé dans une source officielle : le symbole des ciseaux seul** (la norme permet le symbole ou la mention) | Separate before paying in |
  Vérifier dans `rapport.cpp` que les textes français actuels sont bien ceux de la colonne de gauche avant de les remplacer ; si l'un diffère, garder le texte actuel et le signaler. Si `rapport.cpp` ne dessine pas encore le symbole des ciseaux, le dessiner pour l'italien (glyphe ✂ U+2702 de la police embarquée, à vérifier, ou un tracé).
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention

1. Un `Essayer` qui échoue au milieu d'un document allemand : la suite est en langue de session (pile vidée), y compris l'écran affiché ensuite.
2. Un document allemand ouvert depuis un écran français : l'écran reste français à la fermeture de l'aperçu.
3. Un courriel en allemand puis un autre sans portée dans la même action : le second en langue de session.
4. Une langue de rendu non parlée : échec de sorte `langue`, rien d'envoyé, rien d'écrit.
5. L'exemplaire (`(fichier)`) d'une quittance déjà remise n'est jamais refait dans une autre langue sans demande explicite (§ 4.6).

---

### Task 1 : la portée de langue (langage et machine)

**Fichiers :** `src/arbre.h`, `src/analyseur.c`, `src/imprimeur.c`, `src/compact.c`, `src/compilateur.c` (émettre `LANGUE` … `LANGUE_FIN` autour du document, du courriel, de l'export), `src/bytecode.h/.c` (`I_LANGUE`, `I_LANGUE_FIN`), `src/vm.c` (`langue_rendu`, sa pile, sa remise à zéro ; tous les lecteurs de `langue_session` qui traduisent passent à `langue_rendu` ; le style de nombres et de dates dans une portée), `src/messages.c` (« La langue de … est absente. »), docs (grammaire § 26, journal 3.158, entrées de documents, courriels et exports ; vm 2.98).
**Essais :** `test_analyseur`, `test_imprimeur`, `test_compact`, `test_machine` (points 1, 3, 4 ; nombre `1'234.50` dans un document allemand, `1'234,50` hors portée ; date en toutes lettres allemande dans la portée), `tests/langues` ; courriel en allemand avec `tests/faux_smtp.py` (déjà dans `tests/`) ; export CSV en allemand (en-têtes traduits, valeurs permises traduites, nombres au style allemand) ; sans déclaration : bytecode identique.
- [ ] **Étapes 1 à 5** ; commit `Grammaire 3.158 : la langue d'un document, d'un courriel, d'un export (vm 2.98)`.

### Task 2 : le document rendu (HTML, PDF, QR-facture) et Praxis

**Fichiers :** `src/vm.c` (`document_html`, export HTML : `lang` ; « Édité le » par le chrome), `src/chrome.c`, `src/atelier/rapport.cpp` (lire `lang` ; pied de page ; intitulés de la QR-facture du tableau ci-dessus ; les ciseaux en italien), `projets/Praxis/Praxis` **seulement dans un essai** (un scénario de plus dans `tests/praxis*` qui rend la quittance d'un patient germanophone : la langue du patient vient d'un champ ajouté dans la copie d'essai, jamais dans le projet livré à Nicolas), docs (grammaire, `docs/atelier.md` 1.143).
**Essais :** `test_atelier` (PDF d'une QR-facture allemande : les intitulés du tableau ; italienne : « Valuta », ciseaux sans texte ; française : identique octet pour octet au rendu d'avant, comparé sur le HTML et sur le texte extrait du PDF), `test_machine` (`lang="de"` du document), le scénario Praxis.
- [ ] **Étapes 1 à 5** ; commit `Atelier 1.143 : les documents et la QR-facture dans la langue du destinataire`.
