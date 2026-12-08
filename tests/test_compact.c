/* Tests de la forme compacte : lecture, exécution, erreurs, allers-retours (grammaire, § 11 et § 12). */
#include "analyseur.h"
#include "bytecode.h"
#include "compilateur.h"
#include "imprimeur.h"
#include "texte.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static int total = 0, echecs = 0;

static void signaler(int l, const char *src, const char *attendu, const char *obtenu) {
    echecs++;
    printf("ÉCHEC (test ligne %d)\n  source  :\n%s\n  attendu :\n%s\n  obtenu  :\n%s\n", l, src, attendu, obtenu);
}

/* Lit une source (compacte ou littéraire) ; NULL et un message « ERREUR l:c … » sinon. */
static int lire(const char *src, int compact, Programme *p, char **erreur) {
    Portee *portee = portee_creer();
    Diagnostic d;
    int ok = compact ? analyser_compact(src, strlen(src), portee, p, &d)
                     : analyser(src, strlen(src), portee, 0, p, &d);
    portee_detruire(portee);
    if (!ok) {
        *erreur = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
    }
    return ok;
}

static char *executer(const char *src) {
    Programme p;
    char *err = NULL;
    if (!lire(src, 1, &p, &err)) return err;
    Diagnostic d;
    Module *m = compiler(&p, &d);
    programme_liberer(&p);
    Machine *mach = machine_creer();
    Chaine s = {0};
    int ok = m && machine_executer(mach, m, &s, &d);
    module_detruire(m);
    machine_detruire(mach);
    char *r = chaine_rendre(&s);
    if (!ok) {
        free(r);
        r = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
    }
    return r;
}

static void verifier_execution(int l, const char *src, const char *attendu) {
    total++;
    char *r = executer(src);
    if (strcmp(r, attendu) != 0) signaler(l, src, attendu, r);
    free(r);
}

static void verifier_erreur(int l, const char *src, int ligne, int colonne, const char *fragment) {
    total++;
    Programme p;
    char *err = NULL;
    if (lire(src, 1, &p, &err)) {
        programme_liberer(&p);
        signaler(l, src, fragment, "(accepté)");
        return;
    }
    char prefixe[64];
    snprintf(prefixe, sizeof prefixe, "ERREUR %d:%d ", ligne, colonne);
    if (strncmp(err, prefixe, strlen(prefixe)) != 0 || !strstr(err, fragment)) {
        char *att = grym_formater("%s… %s …", prefixe, fragment);
        signaler(l, src, att, err);
        free(att);
    }
    free(err);
}

/* Garantie 1 (§ 12) : compacte → littéraire → compacte redonne le texte compact canonique. */
static void verifier_aller_retour(int l, const char *compact, const char *litteraire_attendu) {
    total++;
    Programme p;
    char *err = NULL;
    if (!lire(compact, 1, &p, &err)) { signaler(l, compact, "lecture", err); free(err); return; }
    char *c1 = imprimer_compact(&p);
    char *lit = imprimer_litteraire(&p);
    programme_liberer(&p);
    if (strcmp(c1, compact) != 0) signaler(l, compact, compact, c1);
    else if (litteraire_attendu && strcmp(lit, litteraire_attendu) != 0) signaler(l, compact, litteraire_attendu, lit);
    else {
        Programme q;
        if (!lire(lit, 0, &q, &err)) { signaler(l, lit, "relecture littéraire", err); free(err); }
        else {
            char *c2 = imprimer_compact(&q);
            if (strcmp(c2, compact) != 0) signaler(l, lit, compact, c2);
            free(c2);
            programme_liberer(&q);
        }
    }
    free(c1);
    free(lit);
}

#define EXEC(src, att)            verifier_execution(__LINE__, src, att)
#define ERR(src, li, co, frag)    verifier_erreur(__LINE__, src, li, co, frag)
#define ALLER_RETOUR(c, l)        verifier_aller_retour(__LINE__, c, l)

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    /* --- Lecture et exécution --- */
    EXEC("_le prix_unitaire << 12,50\n_la quantité << 3\n_afficher « Total : » ; prix_unitaire × quantité\n",
         "Total : 37,50\n");
    EXEC("_le x << 3\n_tant_que x > 0\n    _afficher x\n    x << x − 1\n_fin\n", "3\n2\n1\n");
    EXEC("  _le x << 1\n_si x _positif _alors\n_afficher « oui »\n     _sinon\n _afficher « non »\n_fin\n", "oui\n");
    EXEC("_calcul _le carré(_un nombre) << nombre × nombre\n_afficher carré(3 + 1) ; carré(2) + 1\n", "16 5\n");
    EXEC("_calcul _la moyenne(_un a ; _un b) << (a + b) ÷ 2\n_afficher moyenne(4 ; 6)\n", "5\n");
    EXEC("_le total << 0\n_action ajouter(_un montant)\n    total << total + montant\n_fin\najouter(5)\najouter(2,5)\n"
         "_afficher total\n", "7,5\n");
    EXEC("_la quantité << 0\n_si _non (quantité _nul) _alors\n    _afficher 1\n_sinon\n    _afficher 2\n_fin\n", "2\n");
    EXEC("_la quantité << 2\n_afficher quantité _positif ; quantité ≥ 2 _et _vrai\n", "vrai vrai\n");
    EXEC("_pour_chaque i _de 1 _à 9 _pas 4\n    _afficher i\n_fin\n", "1\n5\n9\n");
    EXEC("_le x << 7\n_selon x\n    _cas 1 _ou 2\n        _afficher « a »\n    _cas _de 3 _à 9 _ou _négatif\n"
         "        _afficher « b »\n    _autrement\n        _afficher « c »\n_fin\n", "b\n");
    EXEC("_le x << 12\n_selon x\n    _cas > 10\n        _afficher « grand »\n_fin\n", "grand\n");
    EXEC("# une remarque\n_le frais_de_port_et_d'emballage << 7\n_afficher frais_de_port_et_d'emballage\n", "7\n");
    EXEC("_l'addition << 5\naddition << addition + 1\n_afficher addition\n", "6\n");
    EXEC("_le t << _vrai\n_si t _alors\n    _afficher t _faux\n_fin\n", "faux\n");
    EXEC("_le total << 1 +\n    2\n_afficher total\n", "ERREUR 1:16 Expression incomplète : il manque un nombre, un nom ou une parenthèse.");
    EXEC("_le total << (1 +\n    2)\n_afficher total\n", "3\n");
    EXEC("_répéter 2 _fois\n    _afficher 1\n    _sortir\n_fin\n", "1\n");
    EXEC("_le x << 5\n_afficher x ÷ 0\n", "ERREUR 2:13 Division par zéro.");

    EXEC("_classe _un client\n    _un nom\n    _un solde\n_fin\n_le c << _nouveau client _avec\n    nom << « Dupont »\n"
         "    solde << 10\n_fin\nc.solde << c.solde + 5\n_afficher c.nom ; c.solde ; c\n", "Dupont 15 un client\n");
    EXEC("_classe _un nœud\n    _un suivant\n    _une valeur\n_fin\n_le a << _nouveau nœud _avec\n    valeur << 1\n_fin\n"
         "a.suivant << _nouveau nœud _avec\n    valeur << 2\n_fin\n_afficher a.suivant.valeur\n", "2\n");

    EXEC("_classe _une personne\n    _un nom\n_fin\n_classe _un membre _est _une personne\n    _une licence\n_fin\n"
         "_classe _un invité _est _une personne\n_fin\n_le m << _nouveau membre _avec\n    nom << « Ana »\n"
         "    licence << 1\n_fin\n_afficher m.nom ; m.licence ; m\n", "Ana 1 un membre\n");
    ERR("_classe _un membre _est _une personne\n_fin\n", 1, 30, "Classe « personne » inconnue");

    EXEC("_classe _une personne\n    _un nom\n_fin\n_classe _un membre _est _une personne\n_fin\n"
         "_action saluer(_une personne)\n    _afficher 1\n_fin\n_action saluer(_un membre)\n    _afficher 2\n_fin\n"
         "_le p << _nouveau personne\n_le m << _nouveau membre\nsaluer(p)\nsaluer(m)\n", "1\n2\n");

    EXEC("_aptitude horodatée\n    _une date\n_fin\n_classe _un document _est _une chose _adopte horodatée\n_fin\n"
         "_action dater(_une chose_horodatée)\n    chose.date << 5\n_fin\n_le d << _nouveau document\ndater(d)\n"
         "_afficher d.date\n", "5\n");
    /* La section paiement (2.28) */
    ALLER_RETOUR("_le t << « a b »\n_afficher t _remplaçant « a » _par « c »\n_afficher _nombre_mots t\n_pour_chaque m _parmi _mots t\n    _afficher m\n_fin\n",
                 "Le t vaut « a b ».\nAfficher le t en remplaçant « a » par « c ».\nAfficher le nombre de mots du t.\nPour chaque m parmi les mots du t :\n    Afficher m.\n");   /* 2.81 */
    ALLER_RETOUR("_le port << « COM3 »\n_afficher _réponse_port port _question « FA; » _vitesse 38400 _bauds\n_pour_chaque p _parmi _ports_série\n    _afficher p\n_fin\n",
                 "Le port vaut « COM3 ».\nAfficher la réponse du port à « FA; », à 38400 bauds.\nPour chaque p parmi les ports série :\n    Afficher p.\n");   /* 2.82 */
    ALLER_RETOUR("_amorcer « QSO, QTH »\n", "Amorcer la transcription avec « QSO, QTH ».\n");   /* 2.80 */
    ALLER_RETOUR("_copier « Bonjour »\n", "Copier « Bonjour » dans le presse-papiers.\n");   /* 3.73 */
    ALLER_RETOUR("_scénario « a »\n    _vérifier _presse_papiers = « a »\n_fin\n", "Scénario « a » :\n    Vérifier que le presse-papiers = « a ».\n");   /* 3.75 */
    ALLER_RETOUR("_scénario « a »\n    _vérifier _presse_papiers _absent\n_fin\n", "Scénario « a » :\n    Vérifier que le presse-papiers est absent.\n");
    ALLER_RETOUR("_la charge << « SPC »\n_document de_rappel\n    _section_paiement charge\n_fin\n",
                 "La charge vaut « SPC ».\nLe document de rappel montre :\n    la section paiement de la charge.\n");
    /* Le code QR, le saut de ligne, le format technique (2.27) */
    ALLER_RETOUR("_le c << « SPC » _suivi _saut_de_ligne\n_le q << _code_qr_suisse c\n_afficher 3 _en_format_technique\n",
                 "Le c vaut « SPC » suivi d'un saut de ligne.\nLe q vaut le code QR suisse du c.\nAfficher 3 en format technique.\n");
    /* L'envoi à un service web : adresse, objet, tableau, lecture, champ JSON (2.42, 2.43) */
    ALLER_RETOUR("_la r << _envoi « https://x.ch/a » _avec\n    « k » : « u »\n    « p » : 2\n_et_du_tableau\n    « 1 »\n    « 2 »\n_fin\n"
                 "_la s << _envoi « https://x.ch » _de\n    « a » : 1\n_fin\n"
                 "_la l << _lecture « https://x.ch/l » _avec\n    « ref » : « a b »\n_fin\n"
                 "_afficher _champ « a.b » l\n",
                 "La r vaut l'envoi à « https://x.ch/a » avec :\n    « k » : « u »,\n    « p » : 2,\net du tableau :\n    « 1 »,\n    « 2 ».\n"
                 "La s vaut l'envoi à « https://x.ch » de :\n    « a » : 1.\n"
                 "La l vaut la lecture de « https://x.ch/l » avec :\n    « ref » : « a b ».\n"
                 "Afficher le champ « a.b » de la l.\n");
    /* Le XML déclaré (2.46) et le filtre des choix d'une zone (2.48) */
    ALLER_RETOUR("_xml facture « r:req »\n    _attribut « lang » « fr »\n    _élément « r:corps » _enfants\n        _élément « vide »\n"
                 "        _élément « x » 3\n        _contenu « t »\n    _fin\n_fin\n_le f << _xml facture\n",
                 "Le XML de facture, « r:req », montre :\n    l'attribut « lang » : « fr »,\n    l'élément « r:corps » :\n"
                 "        l'élément « vide »,\n        l'élément « x » : 3,\n        le contenu : « t ».\nLe f vaut le XML de facture.\n");
    /* 2.51 : le balayage de tous les programmes des essais par la forme compacte ; chaque défaut trouvé, un aller-retour */
    ALLER_RETOUR("_afficher _écart_ans(01.01.2000 ; 01.01.2026)\n", "Afficher le nombre d'ans entre 01.01.2000 et 01.01.2026.\n");
    /* « Ouvrir » un fichier (2.26) */
    ALLER_RETOUR("_ouvrir_fichier _fichier « x.pdf »\n", "Ouvrir le fichier « x.pdf ».\n");
    /* Documents (2.25) */
    ALLER_RETOUR("_classe _un r _conservé\n    _un logo (image) _facultatif\n_fin\n_écrans _couleur _verte _logo ((_le r _conservé).logo)\n"
                 "_écran x _titre (« A » _suivi (_le r _conservé).logo) _en_grand\n    _texte « OK »\n_fin\n(_le r _conservé).logo << _absent\n",
                 "Un r, conservé, a :\n    un logo (image), facultatif.\nLes écrans ont la couleur verte et le logo (le logo du r conservé).\n"
                 "L'écran x, (« A » suivi du logo du r conservé) en grand, montre :\n    le texte « OK ».\nLe logo du r conservé devient absent.\n");   /* 2.33 */
    /* 2.34 : le « dont » d'un membre gauche garde ses parenthèses ; un appel entre deux arguments aussi ; les articles des
       calculs et des propriétés ; « l'heure » */
    ALLER_RETOUR("_classe _une note _conservé\n    _un prix (nombre)\n    _une heure (heure)\n_fin\n"
                 "_afficher _arrondi((_somme_de prix _de note _conservé _dont prix > 1) − (_somme_de prix _de note _conservé) ; 0,01)\n",
                 "Une note, conservée, a :\n    un prix (nombre),\n    une heure (heure).\n"
                 "Afficher l'arrondi de (la somme des prix des notes conservées dont le prix > 1) − (la somme des prix des notes conservées) à 0,01.\n");
    ALLER_RETOUR("_calcul _le double(_un nombre) << nombre × 2\n_calcul _la somme_de_deux(_un a ; _un b) << a + b\n"
                 "_afficher somme_de_deux(double(3) ; 4)\n_le t << « abc »\n_afficher t.longueur\n",
                 "Le double d'un nombre vaut nombre × 2.\nLa somme de deux d'un a et d'un b vaut a + b.\n"
                 "Afficher la somme de deux de (le double de 3) et de 4.\nLe t vaut « abc ».\nAfficher la longueur du t.\n");
    ALLER_RETOUR("_écran x\n    _un code (texte) _masqué _largeur_caractères 12\n_fin\n",
                 "L'écran x montre :\n    un code (texte), masqué, large de 12 caractères.\n");
    ALLER_RETOUR("_écran x\n    _un dossier (texte) _facultatif _choix_dossier\n_fin\n",
                 "L'écran x montre :\n    un dossier (texte), facultatif, avec le choix d'un dossier.\n");   /* 2.32 */
    ALLER_RETOUR("_sauvegarder _dans « c.coffre » _mot_de_passe « m »\n_restaurer _depuis « c.coffre » _mot_de_passe « m »\n",
                 "Sauvegarder la base dans « c.coffre » avec le mot de passe « m ».\nRestaurer la base depuis « c.coffre » avec le mot de passe « m ».\n");   /* 2.30 */
    ALLER_RETOUR("_sauvegarder _dans « copie.grymd »\n_afficher « CH52 » _en_IBAN\n",
                 "Sauvegarder la base dans « copie.grymd ».\nAfficher « CH52 » en IBAN.\n");   /* 2.29 */
    ALLER_RETOUR("_langues anglais français allemand\n_afficher 1\n",
                 "L'application parle anglais, français et allemand.\nAfficher 1.\n");   /* conception 7 */
    ALLER_RETOUR("_langues français\n", "L'application parle français.\n");
    ALLER_RETOUR("_langues français allemand\n", "L'application parle français et allemand.\n");
    ERR("_langues français roumain\n", 1, 19, "attend des langues connues");
    ERR("_langues\n", 1, 1, "Forme attendue : « _langues anglais français allemand »");
    EXEC("_langues français allemand\n_afficher 1\n", "1\n");
    ALLER_RETOUR("_langues français allemand\n_passer_langue allemand\n_afficher _langue_de_application\n",
                 "L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher la langue de l'application.\n");   /* 3.128 */
    ALLER_RETOUR("_langues français\n_si _langue_de_application = « français » _alors\n    _afficher 1\n_fin\n", NULL);
    ERR("_langues français\n_passer_langue\n", 2, 1, "Forme attendue : « _passer_langue allemand »");
    ERR("_langues français\n_passer_langue allemand italien\n", 2, 1, "Forme attendue : « _passer_langue allemand »");
    EXEC("_langues français allemand\n_passer_langue allemand\n_afficher _langue_de_application\n", "allemand\n");
    /* 3.163 : _traduction « … » _avec a ; b ; c, entre parenthèses (synthétiques) quand il y a des valeurs : sans elles, « ; »
     * serait celui de « _afficher a ; b » */
    ALLER_RETOUR("_langues français allemand\n_le m << « espèces »\n_afficher _traduction « Bonjour »\n"
                 "_afficher (_traduction « , en {1}. » _avec m)\n_afficher (_traduction « {1} {2} » _avec 1 ; m) ; « fin »\n"
                 "_afficher (_traduction « {1}{2}{3} » _avec 1 + 2 ; m.longueur ; « x »)\n"
                 "_afficher (_traduction « {1} » _avec 1) _suivi « ! »\n"
                 "_si (_traduction « {1} » _avec 1) = « 1 » _alors\n    _afficher 2\n_fin\n",
                 "L'application parle français et allemand.\nLe m vaut « espèces ».\nAfficher la traduction de « Bonjour ».\n"
                 "Afficher la traduction de « , en {1}. » avec le m.\nAfficher la traduction de « {1} {2} » avec 1 et le m puis « fin ».\n"
                 "Afficher la traduction de « {1}{2}{3} » avec 1 + 2, la longueur du m et « x ».\n"
                 "Afficher la traduction de « {1} » avec 1 suivi de « ! ».\n"
                 "Si la traduction de « {1} » avec 1 = « 1 », afficher 2.\n");
    /* revue, fix 2 : un gabarit à valeurs, valeur non dernière d'un autre : entre parenthèses en forme littéraire aussi */
    ALLER_RETOUR("_langues français allemand\n_le x << 1\n_le y << 2\n"
                 "_afficher (_traduction « {1} {2} » _avec (_traduction « <{1}> » _avec x) ; y)\n",
                 "L'application parle français et allemand.\nLe x vaut 1.\nLe y vaut 2.\n"
                 "Afficher la traduction de « {1} {2} » avec (la traduction de « <{1}> » avec le x) et l'y.\n");
    EXEC("_langues français allemand\n_le x << 1\n_le y << 2\n"
         "_afficher (_traduction « {1} {2} » _avec (_traduction « <{1}> » _avec x) ; y)\n", "<1> 2\n");
    ERR("_langues français allemand\n_le m << « x »\n_afficher _traduction m\n", 3, 11, "Forme attendue : « _traduction « , en {1}. » _avec moyen »");
    ERR("_langues français allemand\n_afficher _traduction « {1} » _avec\n", 2, 31, "une valeur après « _avec »");
    /* sans parenthèses, la liste va jusqu'à « _suivi », une comparaison, ou la fin */
    EXEC("_langues français allemand\n_afficher _traduction « {1} » _avec 1 _suivi « ! »\n"
         "_si _traduction « {1} » _avec 1 = « 1 » _alors\n    _afficher 2\n_fin\n", "1!\n2\n");
    EXEC("_langues français allemand\n_en_allemand « {1} a {2} » « {2} hat {1} »\n_passer_langue allemand\n"
         "_afficher (_traduction « {1} a {2} » _avec « Ana » ; 3)\n", "3 hat Ana\n");
    /* 3.163 : _langue_de x … _fin → Dans la langue de x : (le bloc) */
    ALLER_RETOUR("_langues français allemand\n_classe _un patient\n    _une langue\n_fin\n_le p << _nouveau patient\n"
                 "_langue_de p\n    _afficher 1\n    _langue_de « allemand »\n        _afficher 2\n    _fin\n_fin\n_afficher 3\n",
                 "L'application parle français et allemand.\nUn patient a :\n    une langue.\nLe p vaut un nouveau patient.\n"
                 "Dans la langue du p :\n    Afficher 1.\n    Dans la langue de « allemand » :\n        Afficher 2.\nAfficher 3.\n");
    EXEC("_langues français allemand\n_en_allemand « Merci » « Danke »\n_langue_de « allemand »\n    _afficher « Merci »\n_fin\n"
         "_afficher « Merci »\n", "Danke\nMerci\n");
    ERR("_langues français allemand\n_langue_de\n    _afficher 1\n_fin\n", 2, 1,
        "Forme attendue : « _langue_de patient », puis le bloc et « _fin »");
    /* 3.158 : _en allemand, _dans_langue x, à la fin d'un document, d'un courriel, d'un export */
    ALLER_RETOUR("_langues français allemand\n_document de_reçu\n    _texte « Merci »\n_fin\n_le x << « de »\n"
                 "_ouvrir _document de_reçu _en allemand\n_le d << _document de_reçu _dans_langue x\n"
                 "_enregistrer _document de_reçu _dans « r.pdf » _en allemand\n",
                 "L'application parle français et allemand.\nLe document de reçu montre :\n    le texte « Merci ».\nLe x vaut « de ».\n"
                 "Ouvrir le document de reçu, en allemand.\nLe d vaut le document de reçu, dans la langue du x.\n"
                 "Enregistrer le document de reçu dans « r.pdf », en allemand.\n");
    ALLER_RETOUR("_langues français allemand\n_classe _un patient _conservé\n    _un nom (texte)\n    _une langue (texte)\n_fin\n"
                 "_le m << 1\n_le p << _nouveau patient\n"
                 "_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _texte « t » _en allemand\n"
                 "_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _dans_langue p _texte_suivant\n    Bonjour.\n"
                 "_exporter patient _conservé _dans « p.csv » _dans_langue p.langue\n",
                 "L'application parle français et allemand.\nUn patient, conservé, a :\n    un nom (texte),\n    une langue (texte).\n"
                 "Le m vaut 1.\nLe p vaut un nouveau patient.\n"
                 "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t », en allemand.\n"
                 "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, dans la langue du p, et le texte suivant :\n    Bonjour.\n"
                 "Exporter les patients conservés dans « p.csv », dans la langue de la langue du p.\n");
    ALLER_RETOUR("_langues français allemand\n_document de_reçu\n    _texte « Merci »\n_fin\n"
                 "_enregistrer _document de_reçu _dans « r.pdf » _sur_le_champ _en allemand\n",
                 "L'application parle français et allemand.\nLe document de reçu montre :\n    le texte « Merci ».\n"
                 "Enregistrer le document de reçu dans « r.pdf », sur-le-champ, en allemand.\n");
    ERR("_langues français allemand\n_document de_reçu\n    _texte « Merci »\n_fin\n_ouvrir _document de_reçu _en\n", 5, 27,
        "Forme attendue : « _en allemand »");
    ALLER_RETOUR("_langues français allemand\n_en_allemand « Facture » « Rechnung »\n_traductions « traductions.csv »\n",
                 "L'application parle français et allemand.\nEn allemand, « Facture » se dit « Rechnung ».\n"
                 "Les traductions se lisent dans « traductions.csv ».\n");   /* 3.133 */
    ALLER_RETOUR("_langues français anglais\n_en_anglais « à payer » « to pay »\n", NULL);
    ERR("_langues français allemand\n_en_allemand « Facture »\n", 2, 1,
        "Forme attendue : « _en_allemand « Facture » « Rechnung » »");
    ERR("_langues français allemand\n_traductions\n", 2, 1, "Forme attendue : « _traductions « traductions.csv » »");
    ERR("_langues français allemand\n_en_italien « Facture » « Fattura »\n", 2, 1,
        "L'application ne parle pas italien : elle parle français et allemand.");
    EXEC("_langues français allemand\n_en_allemand « Facture » « Rechnung »\n_afficher 1\n", "1\n");
    /* 3.143 : « un choix de langue » ; le geste d'un scénario */
    ALLER_RETOUR("_langues français allemand\n_écran x\n    _choix_langue\n    _menu « Réglages »\n        _choix_langue\n"
                 "    _fin\n_fin\n",
                 "L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue,\n"
                 "    le menu « Réglages » :\n        un choix de langue.\n");
    ALLER_RETOUR("_langues français allemand\n_écran x\n    _choix_langue _visible_si _vrai\n_fin\n",
                 "L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue, visible si vrai.\n");
    ALLER_RETOUR("_langues français allemand\n_écran x\n    _choix_langue\n_fin\n_scénario « s »\n"
                 "    _on_choisit_langue allemand _écran x\n_fin\n", NULL);
    ERR("_écran x\n    _choix_langue\n_fin\n", 2, 5, "« un choix de langue » demande « L'application parle … » en tête du programme.");
    ERR("_langues français allemand\n_écran x\n    _choix_langue\n_fin\n_scénario « s »\n    _on_choisit_langue _écran x\n_fin\n",
        6, 5, "Forme attendue : « _on_choisit_langue allemand _écran d'accueil »");
    ALLER_RETOUR("_base_chiffrée\n_le m << « x »\n_changer_mot_de_passe « nouveau » _ancien m\n",
                 "La base est chiffrée.\nLe m vaut « x ».\nChanger le mot de passe de la base pour « nouveau », l'ancien étant le m.\n");   /* 2.37 */
    ALLER_RETOUR("_document de_reçu « Reçu »\n    _texte « Cabinet »\n_fin\n_ouvrir _document de_reçu\n_le d << _document de_reçu\n",
                 "Le document de reçu, « Reçu », montre :\n    le texte « Cabinet ».\nOuvrir le document de reçu.\n"
                 "Le d vaut le document de reçu.\n");
    /* Texte calculé (2.24) */
    ALLER_RETOUR("_écran x\n    _une ville (texte) _facultatif\n    _texte_calculé « V : » _suivi _écran.ville _capitales\n_fin\n_ouvrir x\n",
                 "L'écran x montre :\n    une ville (texte), facultative,\n    le texte « V : » suivi de la ville de l'écran, en petites capitales.\n"
                 "Ouvrir l'écran x.\n");
    /* Renommages (2.23, § 16.7) */
    ALLER_RETOUR("_classe _un patient _conservé _anciennement « client »\n    _un nom (texte) _anciennement « titre »\n"
                 "    _des humeurs (patient) _anciennement « genres »\n_fin\n",
                 "Un patient, conservé, anciennement « client », a :\n    un nom (texte), anciennement « titre »,\n"
                 "    des humeurs (patient), anciennement « genres ».\n");
    /* Sigles (2.21, § 2.4) : « numéro_RCC » garde ses capitales dans les deux formes */
    ALLER_RETOUR("_le numéro_RCC << 1\n_afficher numéro_RCC\n", "Le numéro RCC vaut 1.\nAfficher le numéro RCC.\n");
    ALLER_RETOUR("_aptitude active (actif)\n    _un état\n_fin\n_classe _une personne\n    _un nom\n_fin\n"
                 "_classe _un employé _est _une personne\n_fin\n_classe _un cadre _est _un employé _adopte active\n_fin\n",
                 "Une chose active (actif) a :\n    un état.\nUne personne a :\n    un nom.\n"
                 "Un employé est une personne.\nUn cadre est un employé actif.\n");

    EXEC("_la f << 21.09.2026\n_afficher f + 30 ; _aujourd'hui = _aujourd'hui ; 01.01.2027 − f\n",
         "21.10.2026 vrai 102\n");
    ALLER_RETOUR("_le jour << 31.01.2026 + 1 _mois − 2 _ans\n_afficher jour + 3 _semaines ; jour − 1 _jour\n",
                 "Le jour vaut 31.01.2026 + 1 mois − 2 ans.\nAfficher le jour + 3 semaines puis le jour − 1 jour.\n");
    ALLER_RETOUR("_pour_chaque e _de 31.01.2026 _à 31.12.2026 _pas 1 _mois\n    _afficher e\n_fin\n", NULL);
    EXEC("_afficher 31.01.2026 + 1 _mois ; 29.02.2028 + 1 _année\n", "28.02.2026 28.02.2029\n");
    /* Arrondi (§ 3.4) */
    ALLER_RETOUR("_le r << _arrondi(2,5 × 3 ; 0,05) + _arrondi_bas(1 ; 1)\n_afficher _arrondi_haut(r ; 1) ; _arrondi_pair(r ; 1)\n",
                 "Le r vaut l'arrondi de 2,5 × 3 à 0,05 + l'arrondi de 1 à 1 vers le bas.\n"
                 "Afficher l'arrondi du r à 1 vers le haut puis l'arrondi du r à 1 au pair.\n");
    EXEC("_afficher _arrondi(2,5 ; 1) ; _arrondi_pair(2,5 ; 1) ; _arrondi((1 + 1) × 3 ; 4)\n", "3 2 8\n");
    ERR("_afficher _arrondi(2,5)\n", 1, 11, "« _arrondi » prend deux arguments, la valeur et le pas : _arrondi(x ; 0,05).");
    ALLER_RETOUR("_le n << 10\n_afficher _reste(n × 2 ; 3) ; (n − 20).valeur_absolue ; (−2,7).partie_entière\n",
                 "Le n vaut 10.\nAfficher le reste du n × 2 par 3 puis la valeur absolue de (le n − 20) puis la partie entière de (−2,7).\n");
    EXEC("_afficher _reste(−7 ; 3) ; _reste((1 + 9) ; 4)\n", "−1 2\n");
    ERR("_afficher _reste(7)\n", 1, 11, "« _reste » prend deux arguments, le dividende et le diviseur : _reste(17 ; 5).");
    ALLER_RETOUR("_le h << 8:05 + 15 _minutes\n_afficher _écart_heures(h ; 19:30) ; _maintenant ; « 7:45 » _en_heure\n", NULL);
    ALLER_RETOUR("_afficher _écart_mois(31.01.2026 ; 28.02.2026) ; _écart_années(21.09.1990 ; _aujourd'hui)\n"
                 "_le n << _hasard(1 ; 6)\n_les faces << « a » ; « b »\n_afficher _hasard_parmi(faces)\n", NULL);
    ALLER_RETOUR("_calcul _le carré(_un nombre) << nombre × nombre\n_exemple carré(7) << 49\n",
                 "Le carré d'un nombre vaut nombre × nombre.\nExemple : le carré de 7 vaut 49.\n");
    ALLER_RETOUR("_les couleurs << « a » ; « b »\n_les couleurs _gagnent « c »\n_les vides << _ensemble_vide\n"
                 "_afficher _nombre_de couleurs ; couleurs _jointes « , »\n_pour_chaque c _parmi couleurs\n    _afficher c\n_fin\n"
                 "_si couleurs _contient « a » _alors\n    _les vides _deviennent couleurs\n_fin\n", NULL);
    ALLER_RETOUR("_les étapes << _liste « a » ; « b » ; « a »\n_les v << _liste_vide\n_les étapes _deviennent _liste 1 ; 1\n"
                 "_les m << _mots « a b »\n_afficher _élément(étapes ; 3) ; _élément(étapes ; 1) ; _premier(m) ; _dernier(m)\n"
                 "_afficher _élément(étapes ; 1 + 1)\n",
                 "Les étapes valent la liste « a », « b » et « a ».\nLes v valent une liste vide.\n"
                 "Les étapes deviennent la liste 1 et 1.\nLes m valent les mots de « a b ».\n"
                 "Afficher le 3e élément des étapes puis le 1er élément des étapes puis le premier élément des m "
                 "puis le dernier élément des m.\nAfficher l'élément de rang 1 + 1 des étapes.\n");
    ALLER_RETOUR("_la r << « FA014074000; »\n_afficher r _après « FA » _avant « ; »\n"
                 "_afficher _caractère(r ; 3) ; _caractère(r ; 1 + 1) ; _premier_caractère(r) ; _dernier_caractère(r)\n"
                 "_afficher _premiers_caractères(r ; 2) ; _derniers_caractères(r ; 3) ; _caractères(r ; 3 ; 11)\n"
                 "_afficher _position(« 4 » ; r)\n_les c << _morceaux(r ; « 0 »)\n", NULL);
    ERR("_afficher _caractère(« a »)\n", 1, 11, "« _caractère » s'écrit ainsi : _caractère(t ; 3).");
    ERR("_afficher _morceaux(« a » ; ; « b »)\n", 1, 11, "« _morceaux » s'écrit ainsi : _morceaux(t ; « ; »).");
    ALLER_RETOUR("_les t << _table « a » _vaut 1 ; « b » _vaut 2\n_les v << _table_vide\n_dans v « x » _vaut 0\n"
                 "_dans v « x » _devient _valeur(« x » ; v) + 1\n_afficher _clés(t) ; _valeurs(t)\n"
                 "_pour_chaque k _parmi _clés(t)\n    _afficher k\n_fin\n_si _clés(t) _contient « a » _alors\n    _afficher 1\n_fin\n"
                 "_les t _perdent « a »\n", NULL);
    ERR("_les t << _table_vide\n_afficher _valeur(« a »)\n", 2, 11, "« _valeur » s'écrit ainsi : _valeur(« clé » ; tarifs).");
    ERR("_les t << _table « a » 1\n", 1, 18, "Paire attendue : « « a » _vaut 1 ».");
    ALLER_RETOUR("_essayer\n    _afficher 1 ÷ 0\n_échec_de division _ou nombre\n    _afficher _sorte\n_échec_de absence\n    _afficher 2\n"
                 "_échec\n    _afficher _motif\n_fin\n", NULL);
    ERR("_échec_de réseau\n", 1, 1, "« _échec_de » hors d'un « _essayer ».");
    ALLER_RETOUR("_le n << 2\n_le x << _texte_suivant\n    a : {_nu n + 1}, {{b}}\n\n      c\n_si _nu n > 1 _alors\n"
                 "    _afficher _texte_suivant\n        {_nu x} fin\n_fin\n_afficher _nu n\n", NULL);
    ALLER_RETOUR("_le m << 1\n_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _texte_suivant\n    Bonjour {_nu m}.\n"
                 "_afficher _nu m\n", NULL);
    ERR("_le m << 1\n_envoyer_courriel _à « a@b.ch » _depuis _nu m _texte « t »\n", 2, 1,
        "Forme attendue : « _envoyer_courriel _à a _objet o _depuis m _texte t ».");
    /* 3.48 : les tranches d'une liste */
    ALLER_RETOUR("_les n << _liste 5 ; 6 ; 7\n_le k << 1\n_afficher _premiers(n ; 2) ; _derniers(n ; _nu k + 1)\n_les d << _éléments(n ; _nu k ; _nu k + 1)\n",
                 "Les n valent la liste 5, 6 et 7.\nLe k vaut 1.\nAfficher les 2 premiers éléments des n puis les k + 1 derniers éléments des n.\n"
                 "Les d valent les éléments k à k + 1 des n.\n");
    ALLER_RETOUR("_les n << _liste 5 ; 6 ; 7\n_pour_chaque e _parmi _éléments(n ; 1 ; 2)\n    _afficher e\n_fin\n"
                 "_pour_chaque e _parmi _derniers(n ; 2)\n    _afficher e\n_fin\n",
                 "Les n valent la liste 5, 6 et 7.\nPour chaque e parmi les éléments 1 à 2 des n :\n    Afficher e.\n"
                 "Pour chaque e parmi les 2 derniers éléments des n :\n    Afficher e.\n");
    /* 3.44, 3.46 : un argument négatif, une puissance dans l'argument ; avant, la forme littéraire rendue était refusée */
    ALLER_RETOUR("_afficher _plus_grand(−1 ; 2 ^ 2) ; _racine((−4 + 8)) ; (_plus_petit(1 ; 2)) ^ 2\n",
                 "Afficher le plus grand de −1 et de 2 ^ 2 puis la racine carrée de (−4 + 8) puis (le plus petit de 1 et de 2) ^ 2.\n");
    ALLER_RETOUR("_le x << 9\n_les n << _liste 1 ; 2\n_afficher _racine(_nu x) ; _plus_grand((_nu x + 1) ; 2 ; 3)\n"
                 "_afficher _somme(n) ; _moyenne(n) ; _plus_grand_élément(n) ; _plus_petit_élément(n)\n", NULL);
    ERR("_afficher _plus_grand(1)\n", 1, 11, "« _plus_grand » s'écrit ainsi : _plus_grand(a ; b).");
    ALLER_RETOUR("_les notes << _liste 2 ; 1\n_afficher _trier(notes) ; _trier(notes ; _décroissant) ; _trier(notes ; nom)\n"
                 "_pour_chaque x _parmi _trier(notes ; nom ; _décroissant)\n    _afficher x\n_fin\n", NULL);
    ERR("_afficher _trier(notes ; _croissant ; nom)\n", 1, 11, "« _trier » s'écrit ainsi : _trier(notes), _trier(inscrits ; nom ; _décroissant), _trier(mots ; _calcul poids).");
    ALLER_RETOUR("_calcul _le poids(_un m)\n    _rendre m\n_fin\n_les n << _liste 2 ; 1\n_afficher _trier(n ; _calcul poids) ; _trier(n ; _calcul poids ; _décroissant)\n", NULL);
    ALLER_RETOUR("_action relancer(_un c ; _un délai << 30 ; _une remise << « x »)\n    _afficher délai ; remise\n_fin\n\n"
                 "relancer(1)\nrelancer(1 ; remise << « y »)\nrelancer(1 ; délai << 2 ; remise << « z »)\n", NULL);
    ERR("_action relancer(_un c ; _un délai << 30)\n    _afficher délai\n_fin\nrelancer(délai << 2 ; 1)\n", 4, 23,
        "Les facultatifs viennent après les arguments : « relancer(c ; délai << 10) ».");
    ALLER_RETOUR("_type _une couleur « rouge » ; « bleu »\n\n_classe _une pièce _conservé\n    _une teinte (couleur)\n_fin\n\n"
                 "_la c (couleur) << « bleu »\nc << « rouge »\n", NULL);
    ALLER_RETOUR("_le ok (vrai_ou_faux) << 1 > 2\n_action relancer(_un client ; _un délai (nombre))\n    _afficher délai\n_fin\n\n"
                 "relancer(1 ; 2)\n", NULL);
    ALLER_RETOUR("_aptitude payable\n    _un montant\n_fin\n\n_contrat payable _calcul _la remise(_une chose_payable ; _un taux)\n"
                 "_contrat payable _action encaisser(_une chose_payable ; _un mode)\n", NULL);
    ERR("_aptitude payable\n    _un montant\n_fin\n_contrat payable _calcul montant(_une chose_payable)\n", 4, 1,
        "Forme attendue : « _contrat payable _calcul _le montant_dû(_une chose_payable) »");
    ALLER_RETOUR("_le x << « a »\n_afficher _json(_nu x) ; _json(_nu x _suivi « b »)\n_les l << _lignes _nu x\n"
                 "_pour_chaque ligne _parmi _lignes _nu x\n    _afficher ligne\n_fin\n", NULL);
    ALLER_RETOUR("_le x << _fichier « a.wav »\n_les l << _segments x\n"
                 "_pour_chaque s _parmi _segments x\n    _afficher _champ « texte » s\n_fin\n", NULL);   /* 3.39 */
    ALLER_RETOUR("_le x << _fichier « a.wav »\n_le n << 2\n_les a << _voix x\n_les b << _n_voix(n + 1) x\n"
                 "_pour_chaque p _parmi _voix x\n    _afficher _champ « voix » p\n_fin\n", NULL);   /* 3.40 */
    ALLER_RETOUR("_le x << _fichier « a.wav »\n_le y << x _en_MP3\n", NULL);   /* 3.43 */
    /* 3.62 : un adjectif après une conversion (« … en nombre est absent ») : la forme compacte que grym traduire écrit ne
       se relisait pas (« absent » inattendu) ; trouvé par le balayage, sur un essai du calendrier */
    EXEC("_afficher « 3 » _en_nombre _absent ; « 3 » _en_nombre _positif ; « 20261224 » _en_heure_locale _absent\n", "faux vrai vrai\n");
    ALLER_RETOUR("_afficher « 3 » _en_nombre _absent\n_si « 3 » _en_nombre_entier _positif _alors\n    _afficher 1\n_fin\n", NULL);
    /* 3.63 : le calendrier déclaré */
    ALLER_RETOUR("_calendrier des_séances « Praxis »\n    _événement\n        _identifiant « a »\n        _début 24.12.2026 _à 14:00\n"
                 "        _durée 60\n        _titre « T »\n        _lieu « L »\n        _description « D »\n    _fin\n    _événement\n"
                 "        _identifiant « b »\n        _début 24.12.2026\n        _fin_à 26.12.2026\n    _fin\n_fin\n_le f << _calendrier des_séances\n",
                 "Le calendrier des séances, « Praxis », montre :\n    l'événement :\n        l'identifiant : « a »,\n"
                 "        le début : 24.12.2026 à 14:00,\n        la durée : 60,\n        le titre : « T »,\n        le lieu : « L »,\n"
                 "        la description : « D »,\n    l'événement :\n        l'identifiant : « b »,\n        le début : 24.12.2026,\n"
                 "        la fin : 26.12.2026.\nLe f vaut le calendrier des séances.\n");
    ALLER_RETOUR("_calendrier d_agenda « A »\n    _événement\n        _identifiant « a »\n        _début 24.12.2026\n    _fin\n_fin\n",
                 "Le calendrier d'agenda, « A », montre :\n    l'événement :\n        l'identifiant : « a »,\n        le début : 24.12.2026.\n");
    ALLER_RETOUR("_amorcer « Bulle » _toute_langue _parmi_langues « fr, tr »\n", NULL);   /* 3.42 */
    ALLER_RETOUR("_le x << _fichier « a.wav »\n_écouter x\n_écouter x _dès 1 + 0,5 _jusqu 3\n_arrêter_écoute\n", NULL);   /* 3.41 */
    ALLER_RETOUR("_les arguments << _liste « -n » ; « a »\n_afficher _commande(« echo » ; arguments)\n_le x << _commande(« date »)\n", NULL);
    ERR("_afficher _commande(« echo » ; 3)\n", 1, 11, "« _commande » s'écrit ainsi : _commande(« rigctl »), _commande(« rigctl » ; arguments).");
    ALLER_RETOUR("_scénario « a »\n    _le x << 1\n    _vérifier x = 1\n_fin\n", NULL);
    ALLER_RETOUR("_les l << _liste _vrai ; _faux ; _vrai\n_afficher l\n", NULL);
    /* les échéances (3.50, § 23) : les deux sens, et les formes mal écrites */
    ALLER_RETOUR("_chaque_jour 7:00\n    _afficher _date_prévue ; _heure_prévue\n_fin\n",
                 "Chaque jour à 7:00 :\n    Afficher la date prévue puis l'heure prévue.\n");
    ALLER_RETOUR("_chaque_jour_ouvrable 18:30\n    _afficher 1\n_fin\n", "Chaque jour ouvrable à 18:30 :\n    Afficher 1.\n");
    ALLER_RETOUR("_chaque_semaine vendredi 17:45\n    _afficher 1\n_fin\n", "Chaque vendredi à 17:45 :\n    Afficher 1.\n");
    ALLER_RETOUR("_chaque_heure\n    _afficher 1\n_fin\n", "Chaque heure :\n    Afficher 1.\n");
    ALLER_RETOUR("_toutes_les 3 _heures\n    _afficher 1\n_fin\n", "Toutes les 3 heures :\n    Afficher 1.\n");
    ALLER_RETOUR("_toutes_les 20 _minutes\n    _afficher 1\n_fin\n", "Toutes les 20 minutes :\n    Afficher 1.\n");
    ALLER_RETOUR("_toutes_les _minutes\n    _afficher 1\n_fin\n", "Toutes les minutes :\n    Afficher 1.\n");
    ALLER_RETOUR("_chaque_mois 1 6:00\n    _afficher 1\n_fin\n", "Le 1er de chaque mois à 6:00 :\n    Afficher 1.\n");
    ALLER_RETOUR("_chaque_mois 28 23:00\n    _afficher 1\n_fin\n", "Le 28 de chaque mois à 23:00 :\n    Afficher 1.\n");
    ERR("_chaque_jour\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _chaque_jour 7:00 »");
    ERR("_chaque_semaine 8:00\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _chaque_semaine lundi 8:00 »");
    ERR("_chaque_heure 8:00\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _chaque_heure »");
    ERR("_chaque_mois 6:00\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _chaque_mois 1 6:00 »");
    ERR("_toutes_les 7 _minutes\n    _afficher 1\n_fin\n", 1, 13, "7 minutes ne tombent pas juste dans une heure");
    ERR("_toutes_les 10 _secondes\n    _afficher 1\n_fin\n", 1, 16, "Une échéance se compte en minutes");
    /* les gestes du temps (3.52, § 23.6) */
    ALLER_RETOUR("_scénario « a »\n    _on_est 15.03.2027 ; 6:00\n    _on_attend 15.03.2027 ; 7:05\n"
                 "    _on_rallume 19.03.2027 ; 9:00\n    _on_voit_échec « zéro »\n_fin\n",
                 "Scénario « a » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
                 "    On rallume l'ordinateur le 19.03.2027 à 9:00.\n    On voit l'échec « zéro ».\n");
    ERR("_scénario « a »\n    _on_attend 15.03.2027\n_fin\n", 2, 5, "Forme attendue : « _on_attend 15.03.2027 ; 7:05 »");
    ERR("_scénario « a »\n    _on_rallume 15.03.2027\n_fin\n", 2, 5, "Forme attendue : « _on_rallume 19.03.2027 ; 9:00 »");
    ERR("_scénario « a »\n    _on_voit_échec\n_fin\n", 2, 5, "Forme attendue : « _on_voit_échec « Calendly ne répond pas » »");
    /* le dossier surveillé (3.54, § 23.8) */
    /* la ligne de temps (3.69, § 22.31) : la présentation, l'événement « retaille » */
    ALLER_RETOUR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps\n_fin\n"
                 "_quand _retaille _un plan _dans du_montage\n    _afficher _écran.durée_d'arrivée\n_fin\n",
                 "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier).\n"
                 "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps.\n"
                 "Quand on retaille un plan dans l'écran du montage :\n    Afficher la durée d'arrivée de l'écran.\n");
    /* la touche tenue pendant le geste (3.146) : une valeur d'arrivée de plus, un texte */
    ALLER_RETOUR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps\n_fin\n"
                 "_quand _retaille _un plan _dans du_montage\n    _afficher _écran.touche_d'arrivée\n_fin\n",
                 "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier).\n"
                 "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps.\n"
                 "Quand on retaille un plan dans l'écran du montage :\n    Afficher la touche d'arrivée de l'écran.\n");
    ERR("_on_place plan ; 2 _écran du_montage\n", 1, 1, "Forme attendue : « _on_place plan ; 120 ; 2 _écran du_montage »");
    ERR("_on_retaille plan _écran du_montage\n", 1, 1, "Forme attendue : « _on_retaille plan ; 10 ; 50 _écran du_montage »");
    /* les plans dessinés (3.136, § 22.31) : « _dessin chemin ; entrée ; vitesse », après les fondus, avant la coupe */
    ALLER_RETOUR("_classe _un média _conservé\n    _un chemin (texte)\n_fin\n_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n    _un média (média) _facultatif\n    _une entrée (nombre_entier)\n    _une vitesse (nombre)\n    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n_fin\n_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _dessin média.chemin ; entrée ; vitesse\n_fin\n",
                 "Un média, conservé, a :\n    un chemin (texte).\nUn plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative.\nL'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n");
    ERR("_classe _un média _conservé\n    _un chemin (texte)\n_fin\n_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n    _un média (média) _facultatif\n    _une entrée (nombre_entier)\n    _une vitesse (nombre)\n    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n_fin\n_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _dessin média.chemin ; entrée\n_fin\n", 15, 71,
        "« _dessin » attend trois champs : « _dessin média.chemin ; entrée ; vitesse »");
    ERR("_classe _un média _conservé\n    _un chemin (texte)\n_fin\n_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n    _un média (média) _facultatif\n    _une entrée (nombre_entier)\n    _une vitesse (nombre)\n    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n_fin\n_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _dessin média.chemin ; entrée ; vitesse _fondus ouverture_au_noir ; fermeture_au_noir\n_fin\n", 15, 111,
        "Après « _ligne_de_temps », seulement");
    /* les poignées de fondu (3.124, § 22.31) : la clause (une paire, deux paires), l'événement « fond », le geste */
    ALLER_RETOUR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
                 "    _une ouverture (nombre_entier) _facultatif\n    _une fermeture (nombre_entier) _facultatif\n"
                 "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture ; fermeture\n_fin\n"
                 "_quand _fond _un plan _dans du_montage\n    _afficher _écran.fondu_d'entrée_d'arrivée\n    _afficher _écran.fondu_de_sortie_d'arrivée\n_fin\n",
                 "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
                 "    une ouverture (nombre entier), facultative,\n    une fermeture (nombre entier), facultative,\n"
                 "    un fondu entrant (nombre entier), facultatif,\n    un fondu sortant (nombre entier), facultatif.\n"
                 "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture et la fermeture.\n"
                 "Quand on fond un plan dans l'écran du montage :\n    Afficher le fondu d'entrée d'arrivée de l'écran.\n"
                 "    Afficher le fondu de sortie d'arrivée de l'écran.\n");
    ALLER_RETOUR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
                 "    _une ouverture (nombre_entier) _facultatif\n    _une fermeture (nombre_entier) _facultatif\n"
                 "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture ; fermeture _ou fondu_entrant ; fondu_sortant\n_fin\n"
                 "_scénario « a »\n    _on_fond _le plan _conservé _dont début _est 0 ; 30 ; 0 _écran du_montage\n_fin\n",
                 "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
                 "    une ouverture (nombre entier), facultative,\n    une fermeture (nombre entier), facultative,\n"
                 "    un fondu entrant (nombre entier), facultatif,\n    un fondu sortant (nombre entier), facultatif.\n"
                 "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture et la fermeture, ou par le fondu entrant et le fondu sortant.\n"
                 "Scénario « a » :\n    On fond le plan conservé dont le début est 0 de 30 images en entrée et de 0 en sortie dans l'écran du montage.\n");
    ERR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
                 "    _une ouverture (nombre_entier) _facultatif\n    _une fermeture (nombre_entier) _facultatif\n"
                 "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture\n_fin\n", 11, 71, "« _fondus » attend deux champs : « _fondus ouverture_au_noir ; fermeture_au_noir »");
    ERR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
                 "    _une ouverture (nombre_entier) _facultatif\n    _une fermeture (nombre_entier) _facultatif\n"
                 "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture ; fermeture _ou fondu_entrant\n_fin\n", 11, 101, "« _ou » attend deux champs : « _ou fondu_entrant ; fondu_sortant »");
    ERR("_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
                 "    _une ouverture (nombre_entier) _facultatif\n    _une fermeture (nombre_entier) _facultatif\n"
                 "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n_fin\n"
                 "_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture ; fermeture _couleurs nature\n_fin\n", 11, 101, "Après « _ligne_de_temps », seulement");
    ERR("_on_fond plan ; 30 _écran du_montage\n", 1, 1, "Forme attendue : « _on_fond plan ; 30 ; 0 _écran du_montage »");
    /* annuler un geste (3.67, § 22.30) : _annulable du_montage → L'écran du montage permet d'annuler. */
    ALLER_RETOUR("_écran du_montage\n    _texte « a »\n_fin\n_annulable du_montage\n",
                 "L'écran du montage montre :\n    le texte « a ».\nL'écran du montage permet d'annuler.\n");
    EXEC("_écran du_montage\n    _texte « a »\n_fin\n_annulable du_montage\n_afficher 1\n", "1\n");   /* rien ne s'exécute */
    ERR("_annulable\n", 1, 1, "Forme attendue : « _annulable du_montage »");
    ERR("_annulable du_néant\n", 1, 12, "n'est pas un écran");
    ERR("_on_annule\n", 1, 1, "Forme attendue : « _on_annule _écran du_montage »");
    ERR("_on_refait du_montage\n", 1, 1, "Forme attendue : « _on_annule _écran du_montage »");
    /* le site (3.55, § 24) : _site_montre des_œuvres → Le site montre l'écran des œuvres. */
    ALLER_RETOUR("_écran des_œuvres\n    _texte « a »\n_fin\n_site_montre des_œuvres\n",
                 "L'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\n");
    ALLER_RETOUR("_site_montre d'accueil\n_écran d'accueil\n    _texte « a »\n_fin\n",
                 "Le site montre l'écran d'accueil.\nL'écran d'accueil montre :\n    le texte « a ».\n");
    ALLER_RETOUR("_le site << « a »\n_afficher site\n", "Le site vaut « a ».\nAfficher le site.\n");   /* un nom reste un nom */
    EXEC("_écran des_œuvres\n    _texte « a »\n_fin\n_site_montre des_œuvres\n_afficher 1\n", "1\n");   /* rien ne s'exécute */
    ERR("_site_montre\n", 1, 1, "Forme attendue : « _site_montre des_œuvres »");
    ERR("_site_montre des_œuvres\n", 1, 14, "L'écran « des œuvres » n'existe pas");
    ERR("_site_montre des_œuvres\n_site_montre des_œuvres\n_écran des_œuvres\n    _texte « a »\n_fin\n", 2, 1, "Le site montre déjà l'écran « des œuvres » (ligne 1)");
    /* 3.57 : _site_cache membre.courriel → Le site ne montre pas le courriel du membre. ; _site_publie : Le site montre … */
    {
        const char *decl = "_classe _un membre _conservé\n    _un nom (texte) _unique\n    _un courriel (courriel)\n_fin\n"
                           "_classe _une ligne_de_commande _conservé\n    _un numéro_de_suivi (texte)\n_fin\n"
                           "_écran des_membres\n    _texte « a »\n_fin\n_site_montre des_membres\n";
        const char *litt = "Un membre, conservé, a :\n    un nom (texte), unique,\n    un courriel (courriel).\n"
                           "Une ligne de commande, conservée, a :\n    un numéro de suivi (texte).\n"
                           "L'écran des membres montre :\n    le texte « a ».\nLe site montre l'écran des membres.\n";
        char *c = grym_formater("%s_site_cache membre.courriel\n_site_publie membre.nom\n_site_cache ligne_de_commande.numéro_de_suivi\n", decl);
        char *l = grym_formater("%sLe site ne montre pas le courriel du membre.\nLe site montre le nom du membre.\n"
                                "Le site ne montre pas le numéro de suivi de la ligne de commande.\n", litt);
        ALLER_RETOUR(c, l);
        free(c);
        free(l);
        c = grym_formater("%s_site_cache membre.courriel\n_afficher 1\n", decl);
        EXEC(c, "1\n");   /* rien ne s'exécute */
        free(c);
        c = grym_formater("%s_site_cache membre.fax\n", decl);
        ERR(c, 12, 13, "Le membre n'a pas de champ « fax ».");
        free(c);
        ERR("_site_cache\n", 1, 1, "Forme attendue : « _site_cache membre.courriel »");
        ERR("_site_publie membre\n", 1, 1, "Forme attendue : « _site_publie membre.courriel »");
    }
    ALLER_RETOUR("_quand_arrive « à traiter »\n    _afficher (_fichier_arrivé).nom_de_fichier\n_fin\n",
                 "Quand un fichier arrive dans « à traiter » :\n    Afficher le nom de fichier du fichier arrivé.\n");
    ALLER_RETOUR("_quand_arrive « ~/Documents/entrée »\n    _le x << _fichier_arrivé\n    _afficher (_fichier_arrivé).taille\n_fin\n",
                 "Quand un fichier arrive dans « ~/Documents/entrée » :\n    Le x vaut le fichier arrivé.\n"
                 "    Afficher la taille du fichier arrivé.\n");
    /* 3.121 : « la taille du fichier « x » » revient de la forme compacte telle qu'elle y est entrée, sans parenthèses */
    ALLER_RETOUR("_afficher (_fichier « b.png »).taille\n", "Afficher la taille du fichier « b.png ».\n");
    ALLER_RETOUR("_le f << « b.png »\n_afficher (_fichier (_nu f)).nom_de_fichier\n",
                 "Le f vaut « b.png ».\nAfficher le nom de fichier du fichier (f).\n");
    ALLER_RETOUR("_la d << « sons »\n_afficher (_fichier (_nu d _suivi « /a.wav »)).taille\n",
                 "La d vaut « sons ».\nAfficher la taille du fichier (d suivi de « /a.wav »).\n");
    ERR("_quand_arrive\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _quand_arrive « à traiter » »");
    ERR("_quand_arrive x\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _quand_arrive « à traiter » »");
    ALLER_RETOUR("_quand_arrive « a »\n    _afficher 1\n_fin\n_scénario « s »\n    _on_dépose « essais/a.wav » _dans « a »\n_fin\n",
                 "Quand un fichier arrive dans « a » :\n    Afficher 1.\nScénario « s » :\n"
                 "    On dépose le fichier « essais/a.wav » dans « a ».\n");
    /* la relève (3.65, § 25.3) */
    {
        const char *decl_c = "_base_chiffrée\n_classe _un cabinet _conservé\n    _un nom (texte)\n    _un serveur_de_courriel (texte)\n"
                             "    _un compte_de_courriel (texte)\n    _une clé_de_courriel (secret)\n_fin\n";
        const char *decl_l = "La base est chiffrée.\nUn cabinet, conservé, a :\n    un nom (texte),\n    un serveur de courriel (texte),\n"
                             "    un compte de courriel (texte),\n    une clé de courriel (secret).\n";
        char *c = grym_formater("%s_quand_courriel (_le cabinet _conservé)\n    _afficher (_courriel_reçu).objet\n"
                                "    _afficher (_courriel_reçu).date ; (_courriel_reçu).heure\n    _afficher _nombre_de (_courriel_reçu).pièces_jointes\n"
                                "_fin\n", decl_c);
        char *l = grym_formater("%sQuand un courriel arrive dans la messagerie du cabinet conservé :\n    Afficher l'objet du courriel reçu.\n"
                                "    Afficher la date du courriel reçu puis l'heure du courriel reçu.\n"
                                "    Afficher le nombre de pièces jointes du courriel reçu.\n", decl_l);
        ALLER_RETOUR(c, l);
        free(c);
        free(l);
        ERR("_quand_courriel\n    _afficher 1\n_fin\n", 1, 1, "Forme attendue : « _quand_courriel (_le cabinet _conservé) »");
        /* une entité au féminin : la forme compacte n'accorde pas, la clé si */
        ALLER_RETOUR("_base_chiffrée\n_classe _une clinique _conservé\n    _un serveur_de_courriel (texte)\n    _un compte_de_courriel (texte)\n"
                     "    _une clé_de_courriel (secret)\n_fin\n_quand_courriel (_la clinique _conservé)\n    _afficher 1\n_fin\n",
                     "La base est chiffrée.\nUne clinique, conservée, a :\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n"
                     "    une clé de courriel (secret).\nQuand un courriel arrive dans la messagerie de la clinique conservée :\n    Afficher 1.\n");
    }
    ERR("_scénario « s »\n    _on_dépose « a.wav »\n_fin\n", 2, 5,
        "Forme attendue : « _on_dépose « essais/court.wav » _dans « à traiter » »");
    /* un nom déclaré « fichier arrivé » reste un nom */
    ALLER_RETOUR("_le fichier_arrivé << 3\n_afficher fichier_arrivé\n", "Le fichier arrivé vaut 3.\nAfficher le fichier arrivé.\n");
    ALLER_RETOUR("_scénario « a »\n    _on_confirme\n    _on_renonce\n    _les d << _documents_sortis\n_fin\n", NULL);
    ERR("_les l << _liste 1 ; 2\n_afficher _élément(l)\n", 2, 11, "« _élément » prend la liste et le rang : _élément(étapes ; 3).");
    ERR("_les l << _liste 1 ; 2\n_afficher _premier(l ; 2)\n", 2, 11, "« _premier » prend la liste seule : _premier(étapes).");
    ALLER_RETOUR("_classe _une personne\n    _un nom\n_fin\n_action saluer(_une personne)\n    _afficher personne.nom\n_fin\n"
                 "_calcul _le titre(_une personne) << personne.nom\n_le p << _nouveau personne _avec\n    nom << « a »\n_fin\n"
                 "saluer(p) _comme personne\n_afficher titre(p) _comme personne\n", NULL);
    ALLER_RETOUR("_pour_chaque l _tableau « m.csv »\n    _afficher _colonne(« Nom » ; l)\n_fin\n",
                 "Pour chaque l du tableau « m.csv » :\n    Afficher la colonne « Nom » de l.\n");
    ALLER_RETOUR("_classe _un membre _conservé\n    _un nom (texte)\n_fin\n"
                 "_exporter membre _conservé _dont nom = « a » _par nom _avec nom _dans « m.csv »\n", NULL);
    /* Textes (§ 4.5) */
    ALLER_RETOUR("_le n << « Élodie »\n_afficher n.longueur ; n _en_majuscules ; « 3 » _en_nombre_entier + 1\n"
                 "_si n _inclut « lo » _et _non (n _commence « x ») _alors\n    _afficher n _finit « ie »\n_fin\n",
                 "Le n vaut « Élodie ».\nAfficher la longueur du n puis le n en majuscules puis « 3 » en nombre entier + 1.\n"
                 "Si le n contient « lo » et le n ne commence pas par « x », afficher le n finit par « ie ».\n");
    EXEC("_afficher « éa » _en_majuscules ; « ab » _inclut « B » ; _non (« ab » _finit « b »)\n", "ÉA vrai faux\n");
    ALLER_RETOUR("_le n << « 7.5.6 »\n_afficher n _sans « . »\n", "Le n vaut « 7.5.6 ».\nAfficher le n sans « . ».\n");   /* 2.64 */
    EXEC("_le n << « 7.5.6 »\n_afficher n _sans « . »\n", "756\n");
    ERR("_afficher « a » _en_rouge\n", 1, 17, "« _en_rouge » inconnu");
    ALLER_RETOUR("_classe _une tâche _conservé\n    _un état (« à faire » ; « fini ») _départ « fini »\n_fin\n", NULL);
    ALLER_RETOUR("_écran x\n    _bouton « B » _principal _côté_titre\n_fin\n_quand _clique « B » _dans x\n    _fermer\n_fin\n", NULL);   /* 2.17 */
    ALLER_RETOUR("_écran x\n    _groupe « Prix » _inversé\n        _texte « 70 »\n    _fin\n_fin\n", NULL);   /* 2.18 */
    ALLER_RETOUR("_classe _une séance _conservé\n    _une heure (heure)\n_fin\n_écran x\n    _liste séance _conservé _par heure _avec heure _cartes\n_fin\n", NULL);   /* 2.19 */
    ALLER_RETOUR("_écran x\n    _texte « Aujourd'hui » _capitales\n_fin\n", NULL);   /* 2.20 */
    /* 2.15 : une tuile */
    ALLER_RETOUR("_écran x\n    _bouton « B » _tuile _description « d » _image « vendor/lucide/check.svg »\n_fin\n"
                 "_quand _clique « B » _dans x\n    _fermer\n_fin\n", NULL);
    /* 2.14 : un bouton principal */
    ALLER_RETOUR("_écran x\n    _bouton « B » _principal\n_fin\n_quand _clique « B » _dans x\n    _fermer\n_fin\n", NULL);
    /* l'écran d'un objet (3.25) */
    ALLER_RETOUR("_classe _une note _conservé\n    _une date (date)\n    _une remarque (texte) _facultatif\n_fin\n"
                 "_écran de_la_note « Note » _pour _une note\n    _une date (date)\n    _une remarque (texte) _facultatif _non_lié\n"
                 "    _bouton « OK » _enregistre_ferme\n    _bouton « Garder »\n_fin\n"
                 "_quand _clique « Garder » _dans de_la_note\n    _enregistrer _écran.note\n_fin\n"
                 "_écran x\n    _liste note _conservé\n_fin\n_quand _choisit _une note _dans x\n    _ouvrir de_la_note _pour _écran.note_choisie\n_fin\n", NULL);
    ERR("_écran x _pour\n_fin\n", 1, 10, "Forme attendue : « _écran du_salarié _pour _un salarié ».");
    /* les adjectifs définis (3.28) */
    ALLER_RETOUR("_classe _une note _conservé\n    _un rang (nombre)\n    _une remarque (texte) _facultatif\n_fin\n"
                 "_adjectif _une note haute _si rang > 2\n_adjectif _une note sans_remarque _si remarque _absent\n"
                 "_afficher _nombre_de note _conservé hautes\n_pour_chaque note _conservé sans_remarque _dont rang < 9 _par rang\n"
                 "    _si note _est haute _alors\n        _afficher 1\n    _sinon_si note _n_est_pas sans_remarque _alors\n        _afficher 2\n    _fin\n_fin\n", NULL);
    /* l'existence (3.27) */
    ALLER_RETOUR("_classe _une note _conservé\n    _un rang (nombre)\n_fin\n_si _existe _une note _conservé _dont rang > 2 _alors\n"
                 "    _afficher 1\n_sinon_si _aucune note _conservé _alors\n    _afficher 2\n_fin\n", NULL);
    /* § 22.5 (2.13) : la couleur libre, le fond, la police, le logo SVG */
    ALLER_RETOUR("_écrans _couleur « #46433B » _fond « #E8E2D6 » _police "
                 "« vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf » _logo « vendor/lucide/check.svg »\n", NULL);
    ALLER_RETOUR("_écrans _couleur _verte _fond « #E8E2D6 »\n", NULL);
    ALLER_RETOUR("_écrans _logo « exemples/pixel.png » _signature « vendor/lucide/check.svg »\n", NULL);   /* 2.16 */
    /* § 22.3 : une entité hors des fiches, déclarée ou héritière */
    ALLER_RETOUR("_classe _une note _conservé _hors_des_fiches\n    _un texte (texte)\n_fin\n", NULL);
    ALLER_RETOUR("_classe _une personne _conservé\n    _un nom (texte)\n_fin\n"
                 "_classe _une cliente _conservé _hors_des_fiches _est _une personne\n    _un code (texte)\n_fin\n", NULL);
    ALLER_RETOUR("_classe _un membre _conservé\n    _un nom (texte)\n    _une cotisation (nombre)\n_fin\n"
                 "_afficher _moyenne_de cotisation _de membre _conservé ; _plus_petit_de cotisation _de membre _conservé\n"
                 "_afficher (_le membre _conservé _au_plus_grand cotisation _dont nom = « a »).nom\n", NULL);
    ALLER_RETOUR("_le jour << 01.03.2026\n_si _aujourd'hui > jour _alors\n    _afficher jour − 01.01.2026\n_fin\n",
                 "Le jour vaut 01.03.2026.\nSi aujourd'hui > le jour, afficher le jour − 01.01.2026.\n");

    ALLER_RETOUR("_la photo << _fichier « a.jpg »\n_afficher (_fichier « b.png »).taille ; photo.format\n"
                 "_enregistrer photo _dans « c.jpg »\n",
                 "La photo vaut le fichier « a.jpg ».\nAfficher la taille du fichier « b.png » puis le format de la photo.\n"
                 "Enregistrer la photo dans « c.jpg ».\n");
    ERR("_enregistrer photo\n", 1, 1, "Forme attendue : « _enregistrer photo _dans « copie.jpg » »");

    ALLER_RETOUR("_aptitude datée\n    _une date (date)\n_fin\n_classe _une facture (factures) _conservé\n"
                 "    _un montant (nombre)\n    _un payé (vrai_ou_faux)\n    _un numéro (nombre_entier) _unique\n_fin\n"
                 "_classe _un avoir _conservé _est _une facture _adopte datée\n    _un motif (texte)\n_fin\n",
                 "Une chose datée a :\n    une date (date).\nUne facture (factures), conservée, a :\n    un montant (nombre),\n"
                 "    un payé (vrai ou faux),\n    un numéro (nombre entier), unique.\n"
                 "Un avoir, conservé, est une facture datée.\nUn avoir a :\n    un motif (texte).\n");
    EXEC("_classe _un client _conservé\n    _un âge (nombre_entier)\n_fin\n_le c << _nouveau client _avec\n"
         "    âge << 2,5\n_fin\n", "ERREUR 5:12 Le champ « âge » attend un nombre entier, pas un nombre à virgule.");

    EXEC("_classe _un client _conservé\n    _un nom (texte) _unique\n_fin\n_le a << _nouveau client _avec\n"
         "    nom << « Ana »\n_fin\n_conserver a\n_le b << _nouveau client _avec\n    nom << « Ana »\n_fin\n_conserver b\n",
         "ERREUR 11:1 « nom » est unique : un autre client conservé a déjà « Ana ».");
    ERR("_conserver\n", 1, 1, "Forme attendue : « _conserver client »");

    EXEC("_classe _un client _conservé\n    _un nom (texte)\n    _un solde (nombre)\n_fin\n"
         "_action créer(_un nom ; _un solde)\n    _le c << _nouveau client _avec\n        nom << nom\n"
         "        solde << solde\n    _fin\n    _conserver c\n_fin\ncréer(« B » ; 10)\ncréer(« a » ; 9)\ncréer(« C » ; −1)\n"
         "_pour_chaque client _conservé _dont solde _positif _par nom _décroissant\n    _afficher client.nom\n_fin\n"
         "_afficher _nombre_de client _conservé _dont solde > 9 ; (_le client _conservé _dont nom = « a »).solde\n",
         "B\na\n1 9\n");
    /* écrans (§ 22) : compact → littéraire → compact à l'identique ; les erreurs propres à la forme compacte */
    ALLER_RETOUR("_classe _un compositeur _conservé\n    _un nom (texte) _unique\n_fin\n"
                 "_écran des_compositeurs « Nos compositeurs »\n    _texte « Bonjour »\n"
                 "    _liste compositeur _conservé _dont nom ≠ « X » _par nom _décroissant\n    _bouton « Nouveau »\n"
                 "    _bouton « Fermer »\n_fin\n"
                 "_quand _choisit _un compositeur _dans des_compositeurs\n    _afficher compositeur.nom\n_fin\n"
                 "_quand _clique « Nouveau » _dans des_compositeurs\n    _le c << _nouveau compositeur _saisi\n"
                 "    _conserver c\n_fin\n"
                 "_quand _clique « Fermer » _dans des_compositeurs\n    _fermer\n_fin\n"
                 "_ouvrir des_compositeurs\n",
                 "Un compositeur, conservé, a :\n    un nom (texte), unique.\n"
                 "L'écran des compositeurs, « Nos compositeurs », montre :\n    le texte « Bonjour »,\n"
                 "    la liste des compositeurs conservés dont le nom ≠ « X », par nom décroissant,\n"
                 "    un bouton « Nouveau »,\n    un bouton « Fermer ».\n"
                 "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Afficher le nom du compositeur.\n"
                 "Quand on clique sur « Nouveau » dans l'écran des compositeurs :\n    Le c vaut un nouveau compositeur saisi.\n"
                 "    Conserver le c.\n"
                 "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
                 "Ouvrir l'écran des compositeurs.\n");
    ALLER_RETOUR("_écran d'accueil\n    _bouton « OK »\n_fin\n_quand _clique « OK » _dans d'accueil\n    _fermer\n_fin\n"
                 "_ouvrir d'accueil\n", NULL);
    ALLER_RETOUR("_classe _un compositeur _conservé\n    _un nom (texte) _unique\n    _un pays (texte)\n_fin\n"
                 "_écran de_recherche\n    _un pays (texte) _départ « Suisse »\n    _une ville (texte) _facultatif\n"
                 "    _liste compositeur _conservé _dont pays = _écran.pays _par nom\n    _bouton « Supprimer »\n_fin\n"
                 "_quand _ouvre de_recherche\n    _écran.pays << « France »\n_fin\n"
                 "_quand _change ville _dans de_recherche\n    _afficher _écran.ville\n_fin\n"
                 "_quand _clique « Supprimer » _dans de_recherche\n    _si _écran.compositeur_choisi _présent _alors\n"
                 "        _supprimer _écran.compositeur_choisi\n    _fin\n_fin\n"
                 "_quand _ferme de_recherche\n    _afficher « fermé »\n_fin\n_ouvrir de_recherche\n", NULL);
    ERR("_écran d'accueil\n    _un pays (texte) _parfois\n    _bouton « OK »\n_fin\n", 2, 22, "_départ");    ALLER_RETOUR("_classe _un compositeur _conservé\n    _un nom (texte) _unique\n    _une date_de_naissance (date) _facultatif\n_fin\n"
                 "_classe _une œuvre _conservé\n    _un titre (texte) _unique\n    _un compositeur (compositeur)\n_fin\n"
                 "_écran des_œuvres « Catalogue »\n    _côte_à_côte\n        _liste compositeur _conservé _par nom\n"
                 "        _l'un_sous_l'autre\n"
                 "            _liste œuvre _conservé _par titre _avec titre ; compositeur.date_de_naissance\n"
                 "            _texte « Double-clic : la fiche »\n        _fin\n    _fin\n    _bouton « Fermer »\n_fin\n"
                 "_quand _clique « Fermer » _dans des_œuvres\n    _fermer\n_fin\n_ouvrir des_œuvres\n", NULL);

    ERR("_écran\n    _bouton « OK »\n_fin\n", 1, 1, "_écran des_compositeurs");
    ERR("_écran d'accueil\n    _image\n_fin\n", 2, 5, "Élément d'écran attendu");
    ERR("_écran d'accueil\n    _position_libre\n        _bouton « OK » _place 3\n    _fin\n_fin\n", 3, 24, "_place 96 16");
    ERR("_écran d'accueil\n    _position_libre\n        _bouton « OK » _place 3 4 _hauteur\n    _fin\n_fin\n", 3, 35, "_hauteur 80");
    ERR("_écran d'accueil\n    _bouton « OK »\n_fin\n_quand _tape « OK » _dans d'accueil\n    _fermer\n_fin\n", 4, 1,
        "_quand _clique");

    ALLER_RETOUR("_classe _une facture _conservé\n    _un montant (nombre)\n_fin\n"
                 "_pour_chaque facture _conservé _dont _non (montant _nul) _par montant _décroissant\n    _afficher facture\n_fin\n"
                 "_la f << _la facture _conservé _dont montant = 3\n_afficher _nombre_de facture _conservé\n",
                 "Une facture, conservée, a :\n    un montant (nombre).\n"
                 "Pour chaque facture conservée dont le montant n'est pas nul, par montant décroissant :\n    Afficher facture.\n"
                 "La f vaut la facture conservée dont le montant = 3.\nAfficher le nombre de factures conservées.\n");

    ALLER_RETOUR("_classe _une p _conservé\n    _une date (date) _facultatif\n_fin\n_la x << _nouveau p _avec\n"
                 "    date << _absente\n_fin\n_si x.date _présent _alors\n    _afficher 1\n_fin\n",
                 "Une p, conservée, a :\n    une date (date), facultative.\nLa x vaut une nouvelle p :\n    La date vaut absente.\n"
                 "Si la date de la x est présente, afficher 1.\n");

    /* une remarque qui suit un bloc « _sinon … _fin » reste hors du bloc (défaut corrigé) */
    ALLER_RETOUR("_le x << 1\n_si x > 0 _alors\n    _si x = 1 _alors\n        _afficher 1\n    _sinon\n        _afficher 2\n"
                 "    _fin\n    # avant la boucle.\n    _afficher 3\n_fin\n",
                 "Le x vaut 1.\nSi le x > 0 :\n    Si le x = 1, afficher 1.\n    Sinon, afficher 2.\n"
                 "    Remarque : avant la boucle.\n    Afficher 3.\n");

    ALLER_RETOUR("_classe _une partition _conservé\n    _un titre (texte)\n_fin\n_classe _un pupitre _conservé\n"
                 "    _une partition (partition) _disparaît_avec\n_fin\n_pour_chaque partition _supprimé\n"
                 "    _rétablir partition\n_fin\n",
                 "Une partition, conservée, a :\n    un titre (texte).\nUn pupitre, conservé, a :\n"
                 "    une partition (partition), et disparaît avec elle.\nPour chaque partition supprimée :\n"
                 "    Rétablir partition.\n");

    /* --- Plusieurs vers plusieurs (§ 16.13) --- */
    ALLER_RETOUR("_classe _une personne _conservé\n    _un nom (texte)\n    _des amis (personne)\n"
                 "    _des travaux (travail) (personne)\n_fin\n_la p << _la personne _conservé _dont nom = « a »\n"
                 "p.amis _gagne p\np.travaux _perd p\n"
                 "_pour_chaque ami _de p _dont _non (travaux _contient p) _et nom = « b » _par nom\n"
                 "    _afficher _nombre_de travail _de ami\n_fin\n", NULL);
    ERR("_classe _une p _conservé\n    _des amis\n_fin\n", 2, 5, "Champ multiple attendu");

    /* le séparateur de milliers passe d'une forme à l'autre (§ 12) */
    ALLER_RETOUR("_le x << 1747 + 1'000\n_afficher x\n", "Le x vaut 1747 + 1'000.\nAfficher le x.\n");

    ALLER_RETOUR("_le nom << _réponse « Nom ? »\n_le x << _réponse (nombre) « Combien ? »\n"
                 "_le q << « ? »\n_le d << _réponse (date) (q)\n", NULL);

    ALLER_RETOUR("_style _française\n_le x << 1\n_afficher « a » _sur 4 _droite ; x _sur 2 _sans_ligne\n", NULL);

    ALLER_RETOUR("_effacer\n_afficher « a »\n", "Effacer l'écran.\nAfficher « a ».\n");
    ALLER_RETOUR("_classe _un point\n    _un x\n_fin\n_le p << _nouveau point\n_fiche p\n",
                 "Un point a :\n    un x.\nLe p vaut un nouveau point.\nAfficher la fiche du p.\n");
    ALLER_RETOUR("_l'année << 1\n_le nom << « a »\n_afficher « ( » _suivi année _suivi « ) » ; _de _nu nom ; _que nom\n",
                 "L'année vaut 1.\nLe nom vaut « a ».\nAfficher « ( » suivi de l'année suivi de « ) » puis de nom puis que le nom.\n");
    ALLER_RETOUR("_classe _une fiche _conservé\n    _un nom (texte)\n_fin\n_action f(_une fiche)\n    _saisir fiche\n_fin\n",
                 "Une fiche, conservée, a :\n    un nom (texte).\nPour f une fiche :\n    Saisir à nouveau fiche.\n");
    ALLER_RETOUR("_essayer\n    _afficher 1 ÷ 0\n_échec\n    _afficher « x » ; _motif\n_fin\n",
                 "Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec :\n    Afficher « x » puis le motif de l'échec.\n");
    ALLER_RETOUR("_essayer\n    _essayer\n        _afficher 1\n    _échec\n        _afficher _motif\n    _fin\n_échec\n"
                 "    _afficher _motif\n_fin\n", NULL);
    ALLER_RETOUR("_classe _une fiche _conservé\n    _un nom (texte)\n_fin\n_action f()\n    _le a << _nouveau fiche _saisi\n"
                 "    _le b << _nouveau fiche _saisi _avec\n        nom << « x »\n    _fin\n_fin\n",
                 "Une fiche, conservée, a :\n    un nom (texte).\nPour f :\n    Le a vaut une nouvelle fiche saisie.\n"
                 "    Le b vaut une nouvelle fiche saisie :\n        Le nom vaut « x ».\n");

    /* --- Erreurs, aux positions du fichier compact --- */
    ERR("_le x << 1\n_afficher y\n", 2, 11, "« y » inconnu.");
    ERR("_si 1 > 0 _alors\n    _afficher 1\n", 1, 1, "« _fin » manquant : « _si », ligne 1, n'est pas fermé.");
    ERR("_afficher 1\n_fin\n", 2, 1, "« _fin » sans construction ouverte.");
    ERR("_sinon\n", 1, 1, "« _sinon » hors d'un « _si ».");
    ERR("_cas 1\n", 1, 1, "« _cas » hors d'un « _selon ».");
    ERR("_selon 1\n    _afficher 1\n_fin\n", 2, 5, "« _cas » ou « _autrement » attendu");
    ERR("_le x << 1 # note\n", 1, 12, "Une remarque commence une ligne");
    ERR("_le [x] << 1\n", 1, 5, "Pas de crochets en forme compacte");
    ERR("_si x > 0\n    _afficher 1\n_fin\n", 1, 1, "« _alors » attendu");
    ERR("_bidule\n", 1, 1, "« _bidule » ne commence pas une instruction.");
    ERR("_calcul carré(_un n) << n\n", 1, 9, "Article attendu");
    ERR("_le x << 1\nx << x _et 2\n", 2, 8, "relie deux conditions");
    ERR("_calcul _le f(_un x) << y\n", 1, 25, "« y » inconnu.");

    /* --- Allers-retours (§ 12) --- */
    ALLER_RETOUR("# exemple\n_le prix_unitaire << 12,50\n_la quantité << 3\n_l'addition << 0\n"
                 "addition << prix_unitaire × quantité\n_afficher « Total : » ; addition\n",
                 "Remarque : exemple\nLe prix unitaire vaut 12,50.\nLa quantité vaut 3.\nL'addition vaut 0.\n"
                 "L'addition devient le prix unitaire × la quantité.\nAfficher « Total : » puis l'addition.\n");
    ALLER_RETOUR("_la quantité << 3\n_si quantité _positif _et _non (quantité > 10) _alors\n    _afficher « ok »\n_fin\n",
                 "La quantité vaut 3.\nSi la quantité est positive et la quantité n'est pas supérieure à 10, afficher « ok ».\n");
    ALLER_RETOUR("_calcul _la valeur_absolue(_un nombre)\n    _si nombre _négatif _alors\n        _rendre −nombre\n"
                 "    _fin\n    _rendre nombre\n_fin\n_afficher valeur_absolue(−3)\n", NULL);
    ALLER_RETOUR("_le total << 0\n_action ajouter(_un montant ; _une remise)\n    total << total + montant − remise\n"
                 "_fin\n\najouter(5 ; 1)\n_action saluer()\n    _afficher 1\n_fin\nsaluer()\n",
                 "Le total vaut 0.\nPour ajouter un montant et une remise :\n    Le total devient le total + montant − remise.\n"
                 "\nAjouter 5 et 1.\nPour saluer :\n    Afficher 1.\nSaluer.\n");
    ALLER_RETOUR("_le x << 1\n_selon x\n    _cas 1 _ou _de 2 _à 3\n        _afficher 1\n    _cas ≥ 10 _ou _négatif\n"
                 "        _afficher 2\n    _autrement\n        _afficher 3\n_fin\n", NULL);
    ALLER_RETOUR("_pour_chaque t _de 0 _à 1 _pas 0,25\n    _si t = 0,5 _alors\n        _passer\n    _fin\n"
                 "    _afficher t\n_fin\n_répéter 3 _fois\n    _sortir\n_fin\n", NULL);
    ALLER_RETOUR("_calcul _le carré(_un nombre) << nombre × nombre\n_afficher carré(3 + 1) ; carré(2) + 1 ; carré(carré(2))\n",
                 "Le carré d'un nombre vaut nombre × nombre.\n"
                 "Afficher le carré de (3 + 1) puis le carré de 2 + 1 puis le carré du carré de 2.\n");

    ALLER_RETOUR("_classe _une facture\n    _un montant\n_fin\n_la f << _nouveau facture _avec\n    montant << 3\n_fin\n"
                 "f.montant << f.montant × 2\n_afficher f.montant\n",
                 "Une facture a :\n    un montant.\nLa f vaut une nouvelle facture :\n    Le montant vaut 3.\n"
                 "Le montant de la f devient le montant de la f × 2.\nAfficher le montant de la f.\n");
    /* Les articles que la forme compacte n'écrit pas, retrouvés par le genre des champs et des variables : une
     * colonne, une condition, une image calculée ; un champ au genre inconnu reste sans article (« longueur de n ») */
    ALLER_RETOUR("_classe _un compositeur _conservé\n    _un nom (texte)\n    _une date_de_naissance (date) _facultatif\n"
                 "    _un portrait (image) _facultatif\n_fin\n"
                 "_classe _une œuvre _conservé\n    _un titre (texte)\n    _un compositeur (compositeur)\n_fin\n"
                 "_écran x\n    _liste œuvre _conservé _avec titre ; compositeur.date_de_naissance\n"
                 "    _image_de _écran.œuvre_choisie.compositeur.portrait _visible_si _écran.œuvre_choisie _présent\n_fin\n",
                 "Un compositeur, conservé, a :\n    un nom (texte),\n    une date de naissance (date), facultative,\n"
                 "    un portrait (image), facultatif.\n"
                 "Une œuvre, conservée, a :\n    un titre (texte),\n    un compositeur (compositeur).\n"
                 "L'écran x montre :\n    la liste des œuvres conservées, avec le titre et la date de naissance du compositeur,\n"
                 "    l'image du portrait du compositeur de l'œuvre choisie de l'écran, visible si l'œuvre choisie de l'écran est présente.\n");
    ERR("_classe _un client\n    _un nom\n", 1, 1, "« _fin » manquant");
    ALLER_RETOUR("_classe _une personne\n    _un nom\n_fin\n_classe _un membre _est _une personne\n    _une licence\n_fin\n"
                 "_classe _un invité _est _une personne\n_fin\n",
                 "Une personne a :\n    un nom.\nUn membre est une personne.\nUn membre a :\n    une licence.\n"
                 "Un invité est une personne.\n");
    ERR("_classe _un client\n_fin\n", 2, 1, "au moins un champ");

    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
