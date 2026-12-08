/* grym : programme principal de GrymoiR
 *
 *   grym                                boucle interactive (grammaire, § 3.3)
 *   grym lancer fichier.grym            compile puis exécute
 *   grym lancer fichier.grymb           exécute un bytecode compilé
 *   grym servir fichier.grym            l'application dans le navigateur (docs/v2.md)
 *   grym veiller fichier.grym           le veilleur : les échéances jouées à leur heure (grammaire § 23.7)
 *   grym publier fichier.grym           le site : un dossier de pages fixes (grammaire § 24.5)
 *   grym compiler fichier.grym          produit fichier.grymb
 *   grym desassembler fichier.grym(b)   affiche les instructions (docs/vm.md, § 12)
 */
#ifndef _WIN32
#define _XOPEN_SOURCE 700   /* fileno, isatty ; realpath (--plist) */
#endif

#include "base.h"
#include "chemins.h"
#include "analyseur.h"
#include "lexeur.h"
#include "bytecode.h"
#include "compilateur.h"
#include "imprimeur.h"
#include "site.h"
#include "publier.h"
#include "vm.h"
#include "serveur.h"
#include "aiguilleur.h"
#include "veilleur.h"
#include "tls.h"
#include "lsp.h"
#include "texte.h"
#include "echeances.h"
#include "textes.h"
#include "arbre.h"
#include "date.h"

#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define terminal() _isatty(_fileno(stdin))
#else
#include <termios.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#define terminal() isatty(fileno(stdin))
#endif

#define VERSION "3.3.0"   /* la version publiée (charte, art. 12) : 3.0 le 8 novembre 2026, 3.0.1 le même soir, 3.1 le 10, 3.1.1, 3.1.2 et 3.2 le même jour, 3.3 le 15, republiée le 18 sous le même numéro (grammaire 3.43) */

static char *lire_fichier(FILE *f, size_t *taille) {
    size_t cap = 4096, n = 0;
    char *d = grym_allouer(cap);
    for (;;) {
        if (n == cap) {
            char *e = realloc(d, cap *= 2);
            if (!e) { free(d); return NULL; }
            d = e;
        }
        size_t lu = fread(d + n, 1, cap - n, f);
        n += lu;
        if (lu == 0) break;
    }
    *taille = n;
    return d;
}

/* Une ligne de l'entrée standard, sans le saut de ligne ; NULL en fin d'entrée. */
static char *lire_ligne(void) {
    size_t cap = 256, n = 0;
    char *l = grym_allouer(cap);
    int c;
    while ((c = getchar()) != EOF && c != '\n') {
        if (n + 1 >= cap) {
            char *e = realloc(l, cap *= 2);
            if (!e) { free(l); return NULL; }
            l = e;
        }
        l[n++] = (char)c;
    }
    if (c == EOF && n == 0) { free(l); return NULL; }
    if (n && l[n - 1] == '\r') n--;
    l[n] = '\0';
    return l;
}

/* Lecteur des réponses (grammaire, § 17) : ce qui attend s'affiche, puis la question, puis on lit. */
static char *lire_pour_la_machine(void *contexte, Chaine *sortie, const char *question) {
    (void)contexte;
    if (sortie->d) {
        fputs(sortie->d, stdout);
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
    fputs(question, stdout);
    fputc(' ', stdout);
    fflush(stdout);
    return lire_ligne();
}

/* Une ligne tapée sans écho (le mot de passe de la base, 2.37) ; hors d'un terminal, une ligne ordinaire. */
static char *lire_masque(const char *invite) {
    fputs(invite, stderr);
    fflush(stderr);
    if (!terminal()) return lire_ligne();
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    const int regle = GetConsoleMode(h, &mode) && SetConsoleMode(h, mode & ~(DWORD)ENABLE_ECHO_INPUT);
    char *l = lire_ligne();
    if (regle) SetConsoleMode(h, mode);
#else
    struct termios avant, sans;
    const int regle = tcgetattr(fileno(stdin), &avant) == 0;
    if (regle) {
        sans = avant;
        sans.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(fileno(stdin), TCSAFLUSH, &sans);
    }
    char *l = lire_ligne();
    if (regle) tcsetattr(fileno(stdin), TCSAFLUSH, &avant);
#endif
    fputc('\n', stderr);
    return l;
}

/* Un champ « mot de passe » d'un formulaire (la connexion, 3.17) : ce qui attend s'affiche, puis la saisie sans écho. */
static char *lire_masque_pour_la_machine(void *contexte, Chaine *sortie, const char *question) {
    (void)contexte;
    if (sortie->d) {
        fputs(sortie->d, stdout);
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
    fflush(stdout);
    char *invite = grym_formater("%s ", question);
    char *l = lire_masque(invite);
    free(invite);
    return l;
}

/* « La base est chiffrée. » (2.37) : le mot de passe, demandé à la console ; nouveau, choisi puis confirmé. */
static char *demander_mdp_console(void *contexte, int nouveau) {
    (void)contexte;
    if (!nouveau) return lire_masque("Mot de passe de la base : ");
    fputs("La base est chiffrée : choisis son mot de passe. Sans lui, rien ne l'ouvrira.\n", stderr);
    for (int essai = 0; essai < 3; essai++) {
        char *a = lire_masque("Mot de passe : ");
        if (!a) return NULL;
        char *b = lire_masque("Le même, encore : ");
        if (!b) { free(a); return NULL; }
        const int vide = !*a, pareil = strcmp(a, b) == 0 && !vide;
        memset(b, 0, strlen(b));
        free(b);
        if (pareil) return a;
        memset(a, 0, strlen(a));
        free(a);
        fputs(vide ? "Le mot de passe est vide.\n" : "Les deux saisies diffèrent.\n", stderr);
    }
    return NULL;
}

/* La sortie standard est-elle un terminal ? Sous Windows, le mode virtuel est activé au passage :
 * sans lui, les séquences ECMA-48 s'afficheraient en clair (§ 4.3). */
static int sortie_terminal(void) {
#ifdef _WIN32
    if (!_isatty(_fileno(stdout))) return 0;
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(stdout));
    DWORD mode = 0;
    if (h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return 0;
    return SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    return isatty(fileno(stdout));
#endif
}

/* Ctrl+C : la machine s'arrête proprement au prochain saut arrière ou appel (docs/vm.md, § 6). */
static void sur_interruption(int signal_recu) {
    (void)signal_recu;
    grym_interruption = 1;
    signal(SIGINT, sur_interruption);   /* certains systèmes réinstallent le gestionnaire par défaut */
}

static void signaler_motif(const char *fichier, const Diagnostic *d, const char *motif) {
    if (d->fichier) fichier = d->fichier;   /* l'erreur est dans un fichier utilisé (grammaire, § 21) */
    if (d->ligne) fprintf(stderr, "%s:%d:%d : erreur : %s\n", fichier, d->ligne, d->colonne, motif);
    else          fprintf(stderr, "%s : erreur : %s\n", fichier, motif);
}

static void signaler(const char *fichier, const Diagnostic *d) { signaler_motif(fichier, d, d->message); }

/* L'échec qui arrête une application lancée (grym lancer) : son motif tel que la personne le voit (3.148), enveloppé
 * hors du français s'il n'est pas un message de la machine traduit. */
static void signaler_execution(const char *fichier, const Machine *m, const Diagnostic *d) {
    char *motif = machine_motif_affiche(m, d->message);
    signaler_motif(fichier, d, motif);
    free(motif);
}

static int est_compact(const char *chemin) {
    size_t l = strlen(chemin);
    return l > 6 && strcmp(chemin + l - 6, ".grymc") == 0;
}

static size_t avertissements_dits = 0;   /* leur nombre, pour le bilan de « grym verifier » */
static int dire_le_site = 0;             /* 3.55 : seul « grym verifier » dit ce qu'une page fixe ne montrerait pas */

/* Les avertissements d'une source (grammaire 3.20) : sur la sortie d'erreur, sans rien arrêter. */
static void avertir_source(const char *chemin, const char *source, size_t taille) {
    Avertissement *a = NULL;
    const size_t n = avertissements_source(source, taille, &a);
    avertissements_dits += n;
    for (size_t k = 0; k < n; k++)
        fprintf(stderr, "%s:%d:%d : avertissement : %s\n", chemin, a[k].ligne, a[k].colonne, a[k].message);
    avertissements_liberer(a, n);
}

/* Le programme et chacun des fichiers qu'il utilise, une seule fois par commande (« grym scenarios » charge le
 * programme une fois par scénario). La forme compacte n'en a pas. */
static void avertir_programme(const char *chemin, const char *source, size_t taille, const Programme *p) {
    static int dits = 0;
    if (dits) return;
    dits = 1;
    if (!est_compact(chemin)) avertir_source(chemin, source, taille);
    {   /* 3.33 : ce que l'analyse déduit des types, sans rien refuser */
        const Avertissement *a = NULL;
        const size_t n = analyse_avertissements(&a);
        avertissements_dits += n;
        for (size_t k = 0; k < n; k++) fprintf(stderr, "%s:%d:%d : avertissement : %s\n", chemin, a[k].ligne, a[k].colonne, a[k].message);
    }
    for (size_t k = 0; k < p->nb_fichiers; k++) {
        if (!p->fichiers[k] || est_compact(p->fichiers[k])) continue;
        FILE *f = grym_fopen(p->fichiers[k], "rb");
        if (!f) continue;
        size_t t = 0;
        char *d = lire_fichier(f, &t);
        fclose(f);
        if (d) avertir_source(p->fichiers[k], d, t);
        free(d);
    }
    if (dire_le_site) {   /* 3.55, § 24 : « Le site montre l'écran … » ; des avertissements, jamais des erreurs */
        AvertissementSite *w = NULL;
        const size_t n = site_impubliable(p, &w);
        avertissements_dits += n;
        for (size_t k = 0; k < n; k++)
            fprintf(stderr, "%s:%d:%d : avertissement : %s\n", w[k].fichier ? w[k].fichier : chemin, w[k].ligne, w[k].colonne,
                    w[k].message);
        site_liberer(w, n);
    }
}

/* Charge un fichier : bytecode s'il commence par « GRYM », source sinon (compilée). */

/* « grym textes a.grym > traductions.csv » quand le programme lit traductions.csv : le shell a vidé le tableau avant que grym
 * ne démarre, et la compilation le lirait vide. Rend le nom écrit du catalogue si la sortie standard est ce fichier même (même
 * périphérique, même inode), NULL sinon. Sous Windows, rien ne se vérifie (3.133). */
static const char *sortie_est_le_catalogue(const Programme *p) {
#ifdef _WIN32
    (void)p;
    return NULL;
#else
    struct stat sortie, tableau;
    if (fstat(fileno(stdout), &sortie) != 0 || !S_ISREG(sortie.st_mode)) return NULL;
    for (size_t q = 0; q < p->nb; q++) {
        const Noeud *ph = p->phrases[q];
        if (ph->type == P_CATALOGUE && ph->texte2 && stat(ph->texte2, &tableau) == 0 && tableau.st_dev == sortie.st_dev
            && tableau.st_ino == sortie.st_ino) return ph->texte;
    }
    return NULL;
#endif
}

/* garde : si non NULL, reçoit le programme analysé (à libérer par programme_liberer) quand le fichier est une source ; *garde est
 * mis à zéro sinon. « grym textes » et « grym verifier » en ont besoin (3.133). sortie_libre : refuser, avant de compiler, une
 * sortie standard qui est le catalogue que le programme lit (« grym textes », 3.133). */
static Module *charger_et_garder(const char *chemin, Programme *garde, int *a_garde, int sortie_libre) {
    if (a_garde) *a_garde = 0;
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) {
        fprintf(stderr, "Impossible d'ouvrir « %s ».\n", chemin);
        return NULL;
    }
    size_t taille = 0;
    char *donnees = lire_fichier(f, &taille);
    fclose(f);
    if (!donnees) return NULL;

    Module *b = NULL;
    if (est_fichier_bytecode((const unsigned char *)donnees, taille)) {
        char *erreur = NULL;
        b = module_lire((const unsigned char *)donnees, taille, &erreur);
        if (!b) {
            fprintf(stderr, "%s : erreur : %s\n", chemin, erreur);
            free(erreur);
        }
    } else {
        Portee *portee = portee_creer();
        portee_fichier(portee, chemin);
        Programme p;
        Diagnostic d;
        int lu = est_compact(chemin) ? analyser_compact(donnees, taille, portee, &p, &d)
                                     : analyser(donnees, taille, portee, 0, &p, &d);
        const char *tableau = lu && sortie_libre ? sortie_est_le_catalogue(&p) : NULL;
        if (!lu) {
            signaler(chemin, &d);
            diagnostic_liberer(&d);
        } else if (tableau) {
            fprintf(stderr, "« %s » est le tableau que lit le programme : écris dans un autre fichier, puis remplace-le.\n", tableau);
            programme_liberer(&p);
        } else {
            avertir_programme(chemin, donnees, taille, &p);
            b = compiler(&p, &d);
            if (!b) {
                signaler(chemin, &d);
                diagnostic_liberer(&d);
            }
            if (b && garde) { *garde = p; *a_garde = 1; }
            else programme_liberer(&p);
        }
        portee_detruire(portee);
    }
    free(donnees);
    return b;
}

static Module *charger(const char *chemin) { return charger_et_garder(chemin, NULL, NULL, 0); }

/* Dossier du programme et base à côté de lui (§ 15.2, § 16.5). */
static void situer(Machine *m, const char *chemin) {
    const char *barre = strrchr(chemin, '/');
    if (barre) {   /* les chemins de fichiers du programme partent de son dossier (§ 15.2) */
        char *dossier = grym_formater("%.*s", (int)(barre - chemin), chemin);
        machine_dossier(m, *dossier ? dossier : "/");
        free(dossier);
    }
    /* factures.grym, .grymc ou .grymb : base factures.grymd, à côté (§ 16.5) */
    size_t l = strlen(chemin);
    size_t coupe = l > 6 && (strcmp(chemin + l - 6, ".grymc") == 0 || strcmp(chemin + l - 6, ".grymb") == 0) ? l - 6
                 : l > 5 && strcmp(chemin + l - 5, ".grym") == 0 ? l - 5 : l;
    char *base = grym_formater("%.*s.grymd", (int)coupe, chemin);
    machine_base(m, base);
    free(base);
}

/* Un échec d'échéance pas encore montré (3.52) : sur la sortie d'erreur, avant ce que le programme affiche. */
static void montrer_echec(void *contexte, const char *texte) {
    (void)contexte;
    fprintf(stderr, "%s\n", texte);
    fflush(stderr);
}

static int lancer(const char *chemin) {
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    Machine *m = machine_creer();
    machine_montrer_echecs(m, montrer_echec, NULL);
    machine_lecteur(m, lire_pour_la_machine, NULL);
    machine_lecteur_masque(m, lire_masque_pour_la_machine);
    machine_terminal(m, sortie_terminal());
    machine_demande_mot_de_passe(m, demander_mdp_console, NULL);
    situer(m, chemin);
    Chaine sortie = {0};
    Diagnostic d;
    grym_interruption = 0;
    int ok = machine_executer(m, b, &sortie, &d);
    if (sortie.d) fputs(sortie.d, stdout);
    free(sortie.d);
    if (!ok) {
        fflush(stdout);
        signaler_execution(chemin, m, &d);
        diagnostic_liberer(&d);
        /* ce qui s'est affiché reste, mais rien de ce qui a été écrit (§ 3.3, § 16.6) */
        char *annule = machine_annulation(m, 0);
        if (annule) fprintf(stderr, "%s\n", annule);
        free(annule);
    }
    machine_detruire(m);
    module_detruire(b);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* grym verifier (28 novembre 2026) : analyse et compile le programme et les fichiers qu'il utilise, puis s'arrête. Rien ne
 * s'exécute, rien ne s'écrit : ni base, ni bytecode, ni fichier. Les erreurs et les avertissements sortent comme pour
 * « lancer » ; le code de sortie dit s'il y a une erreur, pour un éditeur, un script ou l'intégration continue. Ce que
 * seule l'exécution révèle (une division par zéro, une clé absente) lui échappe : c'est le rôle des exemples et des
 * scénarios. */
static int verifier(const char *chemin, int langues_completes) {
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : un programme se vérifie dans la source (.grym ou .grymc), pas dans le bytecode.\n", chemin);
        return EXIT_FAILURE;
    }
    dire_le_site = 1;
    Programme p;
    int a_programme = 0;
    Module *b = charger_et_garder(chemin, &p, &a_programme, 0);
    if (!b) return EXIT_FAILURE;
    size_t manquants = 0;
    if (a_programme) {   /* 3.133 : les textes que la machine cherche dans le catalogue, et que la langue déclarée n'a pas */
        Langue langues[4];
        const int nl = textes_langues(&p, langues);
        if (nl) {
            TexteVisible *t;
            size_t n;
            const char *barre = strrchr(chemin, '/');   /* le Où : le nom dans le dossier du programme, comme l'atelier */
            textes_extraire(&p, barre ? barre + 1 : chemin, &t, &n);
            CatalogueLu *k = textes_catalogue_lire(b);
            fflush(stdout);
            for (int i = 0; i < nl; i++) {
                size_t sans = 0;
                for (size_t r = 0; r < n; r++) sans += !textes_traduit(k, &t[r], langues[i]);   /* 3.138 : la table livrée aussi */
                if (!sans) continue;
                fprintf(stderr, "« %s » : %lu texte%s sans traduction en %s.\n", chemin, (unsigned long)sans, sans > 1 ? "s" : "",
                        langue_nom(langues[i]));
                for (size_t r = 0; r < n; r++)
                    if (!textes_traduit(k, &t[r], langues[i])) fprintf(stderr, "  « %s » (%s)\n", t[r].francais, t[r].ou);
                manquants += sans;
                avertissements_dits++;
            }
            textes_catalogue_liberer(k);
            textes_liberer(t, n);
        }
        programme_liberer(&p);
    }
    module_detruire(b);
    fflush(stderr);
    if (langues_completes && manquants) {
        printf("« %s » : des textes n'ont pas de traduction.\n", chemin);
        return EXIT_FAILURE;
    }
    if (avertissements_dits)
        printf("« %s » : %lu avertissement%s, aucune erreur.\n", chemin, (unsigned long)avertissements_dits,
               avertissements_dits > 1 ? "s" : "");
    else printf("« %s » : rien à signaler.\n", chemin);
    return EXIT_SUCCESS;
}

/* grym textes (3.133, conception 7) : le tableau des textes que la machine cherche dans le catalogue des traductions, sur la
 * sortie standard, jamais dans un fichier : « Français;Allemand;Où », un texte par ligne, avec ce que le catalogue en dit déjà.
 * Les lignes du catalogue que le programme n'appelle plus viennent en dernier, « périmé ». Rediriger vers un nouveau fichier,
 * puis le renommer, donne celui que « Les traductions se lisent dans … » relit ; jamais vers le tableau lu (refusé : le shell
 * l'a déjà vidé). Rien ne s'exécute, rien ne s'écrit. */
static int textes(const char *chemin) {
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : les textes se lisent dans la source (.grym ou .grymc), pas dans le bytecode.\n", chemin);
        return EXIT_FAILURE;
    }
    Programme p;
    int a_programme = 0;
    Module *b = charger_et_garder(chemin, &p, &a_programme, 1);
    if (!b) return EXIT_FAILURE;
    char *probleme = NULL;
    const char *barre = strrchr(chemin, '/');   /* le Où : le nom dans le dossier du programme, comme l'atelier */
    char *tableau = a_programme ? textes_tableau(&p, barre ? barre + 1 : chemin, b, &probleme) : NULL;
    if (a_programme) programme_liberer(&p);
    module_detruire(b);
    if (!tableau) {
        fflush(stderr);
        fprintf(stderr, "%s\n", probleme ? probleme : "Les textes ne se lisent que dans une source.");
        free(probleme);
        return EXIT_FAILURE;
    }
    fputs(tableau, stdout);
    free(tableau);
    return EXIT_SUCCESS;
}

/* « le 15.03.2027 à 07:00 », dans buf */
static void ecrire_moment(Moment m, char *buf, size_t n) {
    char *d = date_suisse(m.jour);
    snprintf(buf, n, "le %s à %02d:%02d", d, m.minute / 60, m.minute % 60);
    free(d);
}

/* grym echeances (3.51, grammaire § 23) : analyse et compile le programme sans l'exécuter, comme « grym verifier », puis
 * liste ses échéances dans l'ordre du programme : la phrase canonique, la dernière occurrence due et la prochaine, à
 * l'heure locale (ou à celle de GRYM_HORLOGE, pour les essais). Les échéances se lisent dans les noms des actions que le
 * compilateur en fait (« \x01échéance » suivi de la clé) : rien de nouveau dans le bytecode, et un .grymb se liste aussi.
 * Rien ne se joue : c'est un calendrier. */
static int echeances(const char *chemin) {
    time_t t;
    char *erreur = NULL;
    if (!echeances_maintenant(&t, &erreur)) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        return EXIT_FAILURE;
    }
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    fflush(stderr);
    static const char PREFIXE[] = "\x01échéance ";
    size_t n = 0;
    for (size_t k = 0; k < b->nb; k++)
        if (b->blocs[k] && b->blocs[k]->nom && strncmp(b->blocs[k]->nom, PREFIXE, sizeof PREFIXE - 1) == 0) n++;
    Moment maintenant;
    char quand[64], derniere[64], prochaine[192];
    if (!n) {
        printf("« %s » n'a aucune échéance.\n", chemin);
        module_detruire(b);
        return EXIT_SUCCESS;
    }
    if (moment_local(t, &maintenant)) ecrire_moment(maintenant, quand, sizeof quand);
    else snprintf(quand, sizeof quand, "à une heure que le système ne sait pas dire");
    printf("« %s » : %lu échéance%s, %s.\n", chemin, (unsigned long)n, n > 1 ? "s" : "", quand);
    Machine *console = machine_creer();   /* l'interface de la console, celle de « grym veiller » */
    for (size_t k = 0; k < b->nb; k++) {
        const Bloc *bloc = b->blocs[k];
        if (!bloc || !bloc->nom || strncmp(bloc->nom, PREFIXE, sizeof PREFIXE - 1) != 0) continue;
        Echeance e;
        if (!echeance_lire_cle(bloc->nom + sizeof PREFIXE - 1, &e)) {   /* une sorte qu'une version plus récente connaît */
            printf("« %s » : une sorte d'échéance que cette version ne sait pas compter.\n", bloc->nom + sizeof PREFIXE - 1);
            continue;
        }
        if (e.sorte == ECHEANCE_COURRIEL) {   /* une relève (3.65) : pas de calendrier ; la console ne relève pas */
            char *mess = echeance_messagerie_de_cle(bloc->nom + sizeof PREFIXE - 1);
            printf("Quand un courriel arrive dans la messagerie %s : relève la boîte de réception de la messagerie. Elle attend "
                   "l'application : elle relève une messagerie.\n", mess ? mess : "");
            free(mess);
            continue;
        }
        if (e.sorte == ECHEANCE_ARRIVEE) {   /* un dossier surveillé (3.54) : pas de calendrier, le dossier et s'il existe */
            char *dossier = echeance_dossier_de_cle(bloc->nom + sizeof PREFIXE - 1);
            const char *barre = strrchr(chemin, '/');
            char *reel = dossier[0] == '~' && dossier[1] == '/' ? grym_chemin_utilisateur(dossier)
                       : dossier[0] == '/' || dossier[0] == '\\' || (dossier[0] && dossier[1] == ':') || !barre ? grym_dupliquer(dossier)
                       : grym_formater("%.*s/%s", (int)(barre - chemin), chemin, dossier);
            EntreeDossier *l = NULL;
            size_t nl = 0;
            const int existe = grym_lister_dossier(reel, &l, &nl);
            grym_liberer_dossier(l, nl);
            const char *manque = machine_echeance_manque(console, b, k);
            printf("Quand un fichier arrive dans « %s » : surveille le dossier « %s »%s.", dossier, reel,
                   existe ? "" : ", qui n'existe pas encore");
            if (manque) printf(" Elle attend l'application : %s.", manque);
            putchar('\n');
            free(reel);
            free(dossier);
            continue;
        }
        Moment od, op, lp;
        time_t jp;
        if (echeance_derniere(&e, t, &od, NULL)) ecrire_moment(od, derniere, sizeof derniere);
        else snprintf(derniere, sizeof derniere, "aucune");
        if (echeance_prochaine(&e, t, &op, &jp)) {
            ecrire_moment(op, prochaine, sizeof prochaine);
            if (moment_local(jp, &lp) && moment_comparer(lp, op) != 0) {   /* une heure qui n'existe pas ce jour-là */
                char joue[64];
                if (lp.jour == op.jour) snprintf(joue, sizeof joue, "à %02d:%02d", lp.minute / 60, lp.minute % 60);
                else ecrire_moment(lp, joue, sizeof joue);
                const size_t l = strlen(prochaine);
                snprintf(prochaine + l, sizeof prochaine - l, ", jouée %s (cette heure n'existe pas ce jour-là)", joue);
            }
        } else snprintf(prochaine, sizeof prochaine, "aucune");
        char *phrase = echeance_phrase(e.sorte, e.minute, e.valeur, 0);
        /* 3.53 : ce que le veilleur de la console ne sait pas faire, l'application le fera à son ouverture */
        const char *manque = machine_echeance_manque(console, b, k);
        printf("%s : dernière %s, prochaine %s.", phrase, derniere, prochaine);
        if (manque) printf(" Elle attend l'application : %s.", manque);
        putchar('\n');
        free(phrase);
    }
    machine_detruire(console);
    module_detruire(b);
    return EXIT_SUCCESS;
}

/* grym veiller (3.53, grammaire § 23.7) : le veilleur. Le programme doit se compiler et avoir des échéances ; sans
 * échéance, une phrase, et le succès. Le mot de passe d'une base chiffrée : dans le trousseau (--trousseau), dans
 * GRYM_MOT_DE_PASSE_BASE, ou tapé une fois si quelqu'un est au clavier ; sans personne et sans lui, refusé. */
static int veiller(const char *chemin, const char *base, const char *ecriture, const char *trousseau, int un_tour);

/* grym exemples : vérifie les « Exemple : … vaut … » du programme, sans exécuter le reste (grammaire, § 9.6). La base
 * est une base vide, en mémoire : un exemple ne dépend pas des données du jour. */
static int exemples(const char *chemin) {
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : les exemples se lisent dans la source (.grym ou .grymc), pas dans le bytecode.\n", chemin);
        return EXIT_FAILURE;
    }
    compilateur_mode_exemples(1);
    Module *b = charger(chemin);
    compilateur_mode_exemples(0);
    if (!b) return EXIT_FAILURE;
    Machine *m = machine_creer();
    situer(m, chemin);
    machine_base(m, ":memory:");
    Chaine sortie = {0};
    Diagnostic d;
    int ok = machine_executer(m, b, &sortie, &d);
    if (sortie.d) fputs(sortie.d, stdout);
    free(sortie.d);
    size_t rates = 0, n = machine_exemples(m, &rates);
    if (!ok) {
        fflush(stdout);
        signaler(chemin, &d);
        diagnostic_liberer(&d);
    } else if (!n) {
        printf("Aucun exemple dans « %s » : « Exemple : le carré de 7 vaut 49. »\n", chemin);
    } else {
        printf("%lu exemple%s, %lu juste%s%s.\n", (unsigned long)n, n > 1 ? "s" : "", (unsigned long)(n - rates),
               n - rates > 1 ? "s" : "", rates ? "" : " : tout est juste");
    }
    machine_detruire(m);
    module_detruire(b);
    return ok && !rates ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* grym scenarios : joue chaque « Scénario « … » : » du programme, seul, sur une base neuve en mémoire, sans exécuter le
 * reste du programme (grammaire, § 9.7). Réussit si tous réussissent. */
static int scenarios(const char *chemin) {
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : les scénarios se lisent dans la source (.grym ou .grymc), pas dans le bytecode.\n", chemin);
        return EXIT_FAILURE;
    }
    int total = 0, justes = 0;
    for (int rang = 1;; rang++) {
        compilateur_mode_scenario(rang);
        Module *b = charger(chemin);
        compilateur_mode_scenario(0);
        if (!b) return EXIT_FAILURE;
        const int nb = compilateur_nb_scenarios();
        if (rang > nb) {
            module_detruire(b);
            break;
        }
        total++;
        Machine *m = machine_creer();
        situer(m, chemin);
        machine_base(m, ":memory:");
        machine_mode_scenario(m, 1);   /* l'interface simulée : console, écrans joués par les gestes (3.08) */
        Chaine sortie = {0};
        Diagnostic d;
        int ok = machine_executer(m, b, &sortie, &d);
        char *reste = NULL;
        if (ok && machine_gestes_restants(m, &reste)) {   /* un geste préparé que nul écran n'a reçu : le scénario échoue */
            ok = 0;
            memset(&d, 0, sizeof d);
            d.message = reste;
        }
        if (sortie.d && *sortie.d) fputs(sortie.d, stdout);
        free(sortie.d);
        const char *titre = compilateur_titre_scenario() ? compilateur_titre_scenario() : "";
        if (ok) { justes++; printf("✓ « %s »\n", titre); }
        else {   /* sur la sortie ordinaire, à sa place dans le bilan : où, et pourquoi */
            const char *f = d.fichier ? d.fichier : chemin;
            if (d.ligne) printf("✗ « %s » : %s:%d:%d : %s\n", titre, f, d.ligne, d.colonne, d.message);
            else printf("✗ « %s » : %s : %s\n", titre, f, d.message);
            diagnostic_liberer(&d);
        }
        machine_detruire(m);
        module_detruire(b);
    }
    compilateur_mode_scenario(-1);
    if (!total) printf("Aucun scénario dans « %s » : « Scénario « une relance se crée » : ».\n", chemin);
    else printf("%d scénario%s, %d réussi%s%s.\n", total, total > 1 ? "s" : "", justes, justes > 1 ? "s" : "",
                justes == total ? " : tout est juste" : "");
    return total && justes == total ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* grym migration : ce que le prochain lancement fera à la base, sans rien changer (docs/atelier.md, A2-c). */
static int migration(const char *chemin) {
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    Machine *m = machine_creer();
    situer(m, chemin);
    Chaine rapport = {0};
    machine_essai_migration(m, &rapport);
    Chaine sortie = {0};
    Diagnostic d;
    int ok = machine_executer(m, b, &sortie, &d);
    free(sortie.d);
    if (rapport.d) fputs(rapport.d, stdout);
    free(rapport.d);
    if (!ok) {
        fprintf(stderr, "Le prochain lancement sera refusé, et la base restera telle quelle :\n");
        signaler(chemin, &d);
        diagnostic_liberer(&d);
    }
    machine_detruire(m);
    module_detruire(b);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* Ouvre l'adresse dans le navigateur de la machine. Elle ne contient que des chiffres, de l'hexadécimal
 * et des signes fixes : rien ne peut s'y glisser vers le shell. */
static void ouvrir_navigateur(const char *adresse) {
    for (const char *p = adresse; *p; p++)
        if (!strchr("abcdefghijklmnopqrstuvwxyz0123456789:/.?=", *p)) return;
#ifdef _WIN32
    char *commande = grym_formater("start \"\" \"%s\"", adresse);
#elif defined(__APPLE__)
    char *commande = grym_formater("open '%s'", adresse);
#else
    char *commande = grym_formater("xdg-open '%s' >/dev/null 2>&1 &", adresse);
#endif
    if (system(commande) != 0) fprintf(stderr, "Ouvre toi-même l'adresse ci-dessus dans un navigateur.\n");
    free(commande);
}

/* grym certificat dossier cabinet nom… : l'autorité du cabinet (une fois) et le certificat du serveur (docs/v2.md, § 12). */
static int certificat(const char *dossier, const char *cabinet, const char *const *noms, size_t nb) {
    char *erreur = NULL;
    if (!tls_preparer_certificats(dossier, cabinet, noms, nb, &erreur)) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        return EXIT_FAILURE;
    }
    printf("Dans « %s » :\n"
           "  autorite.crt  l'autorité du cabinet : à installer une fois sur chaque poste, comme autorité de confiance\n"
           "  autorite.cle  sa clé : à garder hors du serveur, en lieu sûr ; elle signe les certificats suivants\n"
           "  serveur.crt   le certificat du serveur, pour ", dossier);
    for (size_t k = 0; k < nb; k++) printf("%s%s", k ? ", " : "", noms[k]);
    printf(" (800 jours)\n  serveur.cle   sa clé, lue par « grym servir --reseau »\n");
    return EXIT_SUCCESS;
}

#ifdef _WIN32
#include <wincred.h>
/* Windows : le Gestionnaire d'identification (8 novembre 2026), une identification générique de ce nom, rangée par
 * « cmdkey /generic:nom /user:grymoir /pass » (cmdkey demande le mot de passe) ; son secret, en UTF-16, devient de
 * l'UTF-8. */
static char *lire_trousseau(const char *nom, char **erreur) {
    int n = MultiByteToWideChar(CP_UTF8, 0, nom, -1, NULL, 0);
    wchar_t *w = grym_allouer((size_t)(n > 0 ? n : 1) * sizeof *w);
    if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, nom, -1, w, n)) w[0] = 0;
    PCREDENTIALW c = NULL;
    const BOOL ok = CredReadW(w, CRED_TYPE_GENERIC, 0, &c);
    free(w);
    char *mdp = NULL;
    if (ok && c && c->CredentialBlobSize >= 2) {
        const int nc = (int)(c->CredentialBlobSize / 2);
        const wchar_t *s = (const wchar_t *)c->CredentialBlob;
        int l = WideCharToMultiByte(CP_UTF8, 0, s, nc, NULL, 0, NULL, NULL);
        if (l > 0) {
            mdp = grym_allouer((size_t)l + 1);
            WideCharToMultiByte(CP_UTF8, 0, s, nc, mdp, l, NULL, NULL);
            mdp[l] = 0;
        }
        SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    }
    if (c) CredFree(c);
    if (!mdp || !*mdp) {
        free(mdp);
        *erreur = grym_formater("Le Gestionnaire d'identification n'a pas de mot de passe « %s ». Range-le une fois : "
                                "cmdkey /generic:\"%s\" /user:grymoir /pass", nom, nom);
        return NULL;
    }
    return mdp;
}
#else
/* Le mot de passe de la base, rangé dans le trousseau du système sous ce nom (8 novembre 2026, docs/v2.md, § 11) :
 * macOS, « security find-generic-password -a $USER -s nom -w » ; ailleurs, « secret-tool lookup service nom »
 * (libsecret). Sans shell, sans écho ; rien ne s'écrit sur le disque. NULL et *erreur (à libérer) sinon. */
static char *lire_trousseau(const char *nom, char **erreur) {
    int t[2];
    if (pipe(t) != 0) { *erreur = grym_dupliquer("Le trousseau ne se lit pas : plus de tuyau disponible."); return NULL; }
    const char *compte = getenv("USER") ? getenv("USER") : "";
    pid_t p = fork();
    if (p == 0) {
        dup2(t[1], STDOUT_FILENO);
        close(t[0]);
        close(t[1]);
#ifdef __APPLE__
        execl("/usr/bin/security", "security", "find-generic-password", "-a", compte, "-s", nom, "-w", (char *)NULL);
#else
        (void)compte;
        execlp("secret-tool", "secret-tool", "lookup", "service", nom, (char *)NULL);
#endif

        _exit(127);
    }
    close(t[1]);
    Chaine c = {0};
    char b[512];
    for (ssize_t n; p > 0 && (n = read(t[0], b, sizeof b - 1)) > 0;) {
        b[n] = 0;
        chaine_ajouter(&c, b);
    }
    close(t[0]);
    int etat = 1;
    if (p > 0) waitpid(p, &etat, 0);
    char *mdp = c.d ? c.d : grym_dupliquer("");
    size_t l = strlen(mdp);
    while (l && (mdp[l - 1] == '\n' || mdp[l - 1] == '\r')) mdp[--l] = 0;
    if (p < 0 || !WIFEXITED(etat) || WEXITSTATUS(etat) != 0 || !l) {
        memset(mdp, 0, l);
        free(mdp);
#ifdef __APPLE__
        *erreur = grym_formater("Le trousseau n'a pas de mot de passe « %s » pour ce compte. Range-le une fois : "
                                "security add-generic-password -a \"$USER\" -s \"%s\" -U -w", nom, nom);
#else
        *erreur = grym_formater("Le trousseau n'a pas de mot de passe « %s » (secret-tool, libsecret). Range-le une fois : "
                                "secret-tool store --label=\"%s\" service \"%s\"", nom, nom, nom);
#endif
        return NULL;
    }
    return mdp;
}
#endif

/* Une variable d'environnement pour les sessions, sur chaque système. */
static void poser_env(const char *nom, const char *valeur) {
#ifdef _WIN32
    _putenv_s(nom, valeur);
#else
    setenv(nom, valeur, 1);
#endif
}

/* Le démarrage automatique (8 novembre et 9 novembre 2026, docs/v2.md, § 11) : « --plist » écrit l'agent launchd de macOS,
 * « --systemd » l'unité utilisateur de systemd (Linux), « --tache » la tâche planifiée de Windows. Chacun relance la même
 * commande à l'ouverture de session et la garde en vie. Les chemins deviennent absolus : aucun des trois ne part du
 * dossier courant. Sources : Apple, « Creating Launch Daemons and Agents » ; systemd.service(5), systemd.unit(5) et
 * loginctl(1) ; Microsoft, « Task Scheduler Schema » (learn.microsoft.com/windows/win32/taskschd/task-scheduler-schema). */
static void xml(const char *s) {
    for (; *s; s++) {
        if (*s == '&') fputs("&amp;", stdout);
        else if (*s == '<') fputs("&lt;", stdout);
        else if (*s == '>') fputs("&gt;", stdout);
        else if (*s == '"') fputs("&quot;", stdout);
        else putchar(*s);
    }
}

/* Le chemin absolu de grym lui-même, ou NULL. */
static char *chemin_de_grym(const char *argv0) {
#ifdef _WIN32
    char tampon[MAX_PATH];
    const DWORD n = GetModuleFileNameA(NULL, tampon, MAX_PATH);
    (void)argv0;
    return n > 0 && n < MAX_PATH ? grym_dupliquer(tampon) : NULL;
#else
    return realpath(argv0, NULL);
#endif
}

/* La valeur de l'option k est-elle un chemin (rendu absolu dans le fichier de démarrage) ? */
static int option_de_chemin(char **argv, int k) {
    return k > 3 && (strcmp(argv[k - 1], "--reseau") == 0 || strcmp(argv[k - 1], "--base") == 0
                     || strcmp(argv[k - 1], "--ecriture") == 0);
}

/* Les options de la commande à relancer, l'option de démarrage retirée, les chemins absolus : dans le tableau donné,
 * à libérer par l'appelant ; rend leur nombre. « servir » reçoit « --sans-navigateur » ; « veiller » (3.53), rien. */
static int options_de_demarrage(int argc, char **argv, const char *forme, char **options) {
    const int servir = strcmp(argv[1], "servir") == 0;
    int n = 0;
    for (int k = 3; k < argc; k++) {
        if (strcmp(argv[k], forme) == 0) continue;
        char *absolu = option_de_chemin(argv, k) ? chemin_absolu(argv[k]) : NULL;
        options[n++] = absolu ? absolu : grym_dupliquer(argv[k]);
    }
    if (servir) options[n++] = grym_dupliquer("--sans-navigateur");
    return n;
}

/* « ch.grymoir.Praxis.grym » : l'étiquette du service, en lettres, chiffres et points. */
static char *etiquette_de(const char *nom) {
    char *etiquette = grym_formater("ch.grymoir.%s", nom);
    for (char *p = etiquette; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '.')) *p = '-';
    return etiquette;
}

/* Un argument d'une ligne de commande systemd : entre guillemets doubles, « \ » et « " » protégés (systemd.service(5),
 * « Command lines »). */
static void argument_systemd(const char *s) {
    putchar('"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') putchar('\\');
        putchar(*s);
    }
    putchar('"');
}

/* Un argument d'une ligne de commande Windows, ajouté à la chaîne : entre guillemets doubles s'il contient un espace, les
 * guillemets intérieurs précédés d'une barre oblique inverse (Microsoft, « Parsing C command-line arguments »). */
static void argument_windows(Chaine *c, const char *s) {
    const int citer = strchr(s, ' ') != NULL || !*s;
    if (citer) chaine_ajouter(c, "\"");
    for (; *s; s++) {
        if (*s == '"') chaine_ajouter(c, "\\");
        { char u[2] = { *s, 0 }; chaine_ajouter(c, u); }
    }
    if (citer) chaine_ajouter(c, "\"");
}

static int demarrage(int argc, char **argv, const char *forme) {
    const char *commande = argv[1];   /* « servir », ou « veiller » (3.53) : la commande relancée */
    char *grym = chemin_de_grym(argv[0]), *prog = chemin_absolu(argv[2]);
    if (!grym || !prog) {
        fprintf(stderr, "%s : le chemin de grym ou du programme ne se résout pas.\n", forme);
        free(grym);
        free(prog);
        return EXIT_FAILURE;
    }
    const char *nom = prog;
    for (const char *p = prog; *p; p++) if (*p == '/' || *p == '\\') nom = p + 1;
    /* le veilleur a son étiquette et son journal à lui : il peut s'installer à côté du service du même programme */
    const char *genre = strcmp(commande, "veiller") == 0 ? "veilleur-" : "";
    char *nom_service = grym_formater("%s%s", genre, nom);
    char *etiquette = etiquette_de(nom_service);
    char *options[64];
    const int n = argc - 3 + 1 <= 64 ? options_de_demarrage(argc, argv, forme, options) : -1;
    if (n < 0) {
        fprintf(stderr, "%s : trop d'options.\n", forme);
        free(etiquette); free(nom_service); free(grym); free(prog);
        return EXIT_FAILURE;
    }
    const char *home = getenv("HOME") ? getenv("HOME") : "/tmp";
    if (strcmp(forme, "--plist") == 0) {
        printf("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
               "<plist version=\"1.0\">\n<dict>\n    <key>Label</key>\n    <string>");
        xml(etiquette);
        printf("</string>\n    <key>ProgramArguments</key>\n    <array>\n        <string>");
        xml(grym);
        printf("</string>\n        <string>%s</string>\n        <string>", commande);
        xml(prog);
        printf("</string>\n");
        for (int k = 0; k < n; k++) {
            printf("        <string>");
            xml(options[k]);
            printf("</string>\n");
        }
        printf("    </array>\n    <key>RunAtLoad</key>\n    <true/>\n    <key>KeepAlive</key>\n    <true/>\n"
               "    <key>StandardOutPath</key>\n    <string>");
        xml(home);
        printf("/Library/Logs/GrymoiR-");
        xml(nom_service);
        printf(".log</string>\n    <key>StandardErrorPath</key>\n    <string>");
        xml(home);
        printf("/Library/Logs/GrymoiR-");
        xml(nom_service);
        printf(".log</string>\n</dict>\n</plist>\n");
    } else if (strcmp(forme, "--systemd") == 0) {
        /* une unité de l'utilisateur (~/.config/systemd/user/), relancée toujours ; le journal, par journalctl --user */
        printf("[Unit]\nDescription=GrymoiR, %s %s\nAfter=network.target\n\n[Service]\nType=simple\nExecStart=",
               *genre ? "le veilleur de" : "le service", nom);
        argument_systemd(grym);
        printf(" %s ", commande);
        argument_systemd(prog);
        for (int k = 0; k < n; k++) { putchar(' '); argument_systemd(options[k]); }
        printf("\nRestart=always\nRestartSec=5\n\n[Install]\nWantedBy=default.target\n");
    } else {
        /* une tâche planifiée, à importer par « schtasks /Create /TN nom /XML fichier » ; déclenchée à l'ouverture de
         * session, relancée sur échec (RestartOnFailure), sans limite de durée (PT0S) */
        printf("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\n"
               "  <RegistrationInfo>\n    <Description>GrymoiR, ");
        fputs(*genre ? "le veilleur de " : "le service ", stdout);
        xml(nom);
        printf("</Description>\n  </RegistrationInfo>\n  <Triggers>\n    <LogonTrigger>\n      <Enabled>true</Enabled>\n"
               "    </LogonTrigger>\n  </Triggers>\n  <Settings>\n    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\n"
               "    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\n"
               "    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\n"
               "    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>\n    <StartWhenAvailable>true</StartWhenAvailable>\n"
               "    <RestartOnFailure>\n      <Interval>PT1M</Interval>\n      <Count>999</Count>\n    </RestartOnFailure>\n"
               "  </Settings>\n  <Actions Context=\"Author\">\n    <Exec>\n      <Command>");
        xml(grym);
        printf("</Command>\n      <Arguments>%s ", commande);
        {   /* la ligne d'arguments, citée pour Windows, puis protégée pour le XML */
            Chaine c = {0};
            argument_windows(&c, prog);
            for (int k = 0; k < n; k++) { chaine_ajouter(&c, " "); argument_windows(&c, options[k]); }
            char *ligne = chaine_rendre(&c);
            xml(ligne);
            free(ligne);
        }
        printf("</Arguments>\n    </Exec>\n  </Actions>\n</Task>\n");
    }
    for (int k = 0; k < n; k++) free(options[k]);
    free(nom_service);
    free(etiquette);
    free(grym);
    free(prog);
    return EXIT_SUCCESS;
}

/* Le nombre d'échéances d'un module : les actions que le compilateur en fait (« \x01échéance » suivi de la clé). */
static size_t nombre_d_echeances(const Module *b) {
    static const char PREFIXE[] = "\x01" "échéance ";
    size_t n = 0;
    for (size_t k = 0; k < b->nb; k++)
        if (b->blocs[k] && b->blocs[k]->nom && strncmp(b->blocs[k]->nom, PREFIXE, sizeof PREFIXE - 1) == 0) n++;
    return n;
}

/* L'hôte d'un programme à échéances lance-t-il son veilleur (3.53) ? Pas une session de l'aiguilleur (l'aiguilleur a le
 * sien), pas un bytecode (le veilleur compile chaque échéance depuis la source), pas une base chiffrée sans son mot de
 * passe en main : une ligne le dit alors. */
static int veilleur_utile(const char *chemin, const Module *b) {
    const size_t n = nombre_d_echeances(b);
    if (!n || getenv("GRYM_SESSION")) return 0;
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        printf("« %s » a %lu échéance%s : le veilleur les joue depuis la source (« grym veiller fichier.grym »), pas "
               "depuis le bytecode.\n", chemin, (unsigned long)n, n > 1 ? "s" : "");
        return 0;
    }
    if (b->base_chiffree && !getenv("GRYM_MOT_DE_PASSE_BASE")) {
        printf("« %s » a %lu échéance%s, mais sa base est chiffrée : sans son mot de passe, le veilleur ne la lit pas. "
               "Sers-le avec « --sessions --trousseau nom », ou lance « grym veiller %s --trousseau nom ».\n", chemin,
               (unsigned long)n, n > 1 ? "s" : "", chemin);
        return 0;
    }
    return 1;
}

/* SIGTERM pour grym servir quand il a lancé un veilleur : comme Ctrl+C, l'arrêt propre, qui arrête aussi le veilleur. */
static void sur_arret(int signal_recu) {
    (void)signal_recu;
    grym_interruption = 1;
}

/* grym servir : l'application dans le navigateur (docs/v2.md). */
/* Le journal de grym servir (3.143) : le terminal, comme ses autres messages. */
static void noter_au_terminal(void *contexte, const char *texte) {
    (void)contexte;
    fprintf(stderr, "%s\n", texte);
}

static int servir(const char *grym, const char *chemin, int port, int navigateur, const char *base, const char *ecriture) {
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    VeilleurFils veilleur;
    memset(&veilleur, 0, sizeof veilleur);
    const int avec_veilleur = veilleur_utile(chemin, b);
    const char *nom = strrchr(chemin, '/');
    char *erreur = NULL;
    Serveur *s = serveur_ouvrir(port, nom ? nom + 1 : chemin, &erreur);
    if (!s) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        module_detruire(b);
        return EXIT_FAILURE;
    }
    printf("« %s » est servi à l'adresse :\n  %s\nCtrl+C pour arrêter.\n", chemin, serveur_adresse(s));
    fflush(stdout);
    if (avec_veilleur && veilleur_fils_lancer(&veilleur, grym, chemin, base, ecriture)) {
#ifndef _WIN32
        signal(SIGTERM, sur_arret);
#else
        (void)sur_arret;
#endif
    }
    if (navigateur) ouvrir_navigateur(serveur_adresse(s));
    Machine *m = machine_creer();
    Interface i = serveur_interface(s);
    machine_interface(m, &i);
    serveur_machine(s, m);   /* 3.138 : « Affichage » par le catalogue du développeur */
    machine_demande_mot_de_passe(m, serveur_demander_mot_de_passe, s);   /* une base chiffrée (2.37) */
    machine_montrer_echecs(m, serveur_montrer_echec, s);   /* 3.64 : les échecs d'échéances, sur la première page */
    machine_journal(m, noter_au_terminal, NULL);   /* 3.143 : un choix de langue qui ne se range pas */
    situer(m, chemin);
    /* --base, --ecriture (8 novembre 2026) : la base et le dossier d'une application fabriquée, pour la servir à
     * plusieurs postes sans la déplacer (docs/v2.md, § 11) */
    if (base) machine_base(m, base);
    if (ecriture) machine_dossier_ecriture(m, ecriture);
    Chaine sortie = {0};
    Diagnostic d;
    grym_interruption = 0;
    int ok = machine_executer(m, b, &sortie, &d);
    char *message = NULL, *annule = NULL;
    int interrompu = !ok && strcmp(d.message, "Interrompu (Ctrl+C).") == 0;
    if (!ok) {
        signaler(chemin, &d);   /* le terminal du développeur : le motif tel quel */
        char *motif = machine_motif_affiche(m, d.message);   /* la page : tel que la personne le voit (3.148) */
        message = d.ligne ? grym_formater("Erreur, ligne %d : %s", d.ligne, motif) : grym_formater("Erreur : %s", motif);
        free(motif);
        annule = machine_annulation(m, 0);
        if (annule) fprintf(stderr, "%s\n", annule);
        diagnostic_liberer(&d);
    }
    grym_interruption = 0;
    if (!interrompu) serveur_terminer(s, &sortie, message, annule);   /* Ctrl+C : on s'arrête tout de suite */
    veilleur_fils_arreter(&veilleur);
    free(message);
    free(annule);
    free(sortie.d);
    serveur_fermer(s);
    machine_detruire(m);
    module_detruire(b);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int compiler_fichier(const char *chemin) {
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    size_t l = strlen(chemin);
    char *cible = (l > 5 && strcmp(chemin + l - 5, ".grym") == 0)
                ? grym_formater("%sb", chemin)
                : grym_formater("%s.grymb", chemin);
    size_t taille = 0;
    unsigned char *octets = module_serialiser(b, &taille);
    FILE *f = grym_fopen(cible, "wb");
    int ok = f && fwrite(octets, 1, taille, f) == taille;
    if (f && fclose(f) != 0) ok = 0;
    if (ok) printf("%s : %lu octets\n", cible, (unsigned long)taille);
    else fprintf(stderr, "Impossible d'écrire « %s ».\n", cible);
    free(octets);
    free(cible);
    module_detruire(b);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* Analyse un fichier source littéraire ; NULL et un message en cas d'erreur. */
static int analyser_fichier(const char *chemin, Programme *p) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) {
        fprintf(stderr, "Impossible d'ouvrir « %s ».\n", chemin);
        return 0;
    }
    size_t taille = 0;
    char *source = lire_fichier(f, &taille);
    fclose(f);
    if (!source) return 0;
    Portee *portee = portee_creer();
    portee_fichier(portee, chemin);
    Diagnostic d;
    int ok = est_compact(chemin) ? analyser_compact(source, taille, portee, p, &d)
                                 : analyser(source, taille, portee, 0, p, &d);
    if (!ok) {
        signaler(chemin, &d);
        diagnostic_liberer(&d);
    }
    portee_detruire(portee);
    free(source);
    return ok;
}

/* grym formater : forme canonique sur la sortie standard (§ 12), dans la forme du fichier. */
static int formater(const char *chemin) {
    Programme p;
    if (!analyser_fichier(chemin, &p)) return EXIT_FAILURE;
    char *t = est_compact(chemin) ? imprimer_compact(&p) : imprimer_litteraire(&p);
    fputs(t, stdout);
    free(t);
    programme_liberer(&p);
    return EXIT_SUCCESS;
}

/* grym traduire : .grym → .grymc, ou .grymc → .grym (§ 11). Le fichier produit ne doit pas exister :
 * écraser un fichier source en silence ferait perdre du travail. */
static int traduire(const char *chemin) {
    size_t l = strlen(chemin);
    int compact = est_compact(chemin);
    Programme p;
    if (!analyser_fichier(chemin, &p)) return EXIT_FAILURE;
    char *t = compact ? imprimer_litteraire(&p) : imprimer_compact(&p);
    programme_liberer(&p);
    char *cible;
    if (compact) cible = grym_formater("%.*s", (int)(l - 1), chemin);                 /* .grymc → .grym */
    else if (l > 5 && strcmp(chemin + l - 5, ".grym") == 0) cible = grym_formater("%sc", chemin);
    else cible = grym_formater("%s.grymc", chemin);
    FILE *existe = grym_fopen(cible, "rb");
    if (existe) {
        fclose(existe);
        fprintf(stderr, "« %s » existe déjà : supprime-le ou renomme-le avant de traduire.\n", cible);
        free(cible);
        free(t);
        return EXIT_FAILURE;
    }
    FILE *f = grym_fopen(cible, "wb");
    int ok = f && fputs(t, f) >= 0;
    if (f && fclose(f) != 0) ok = 0;
    if (ok) {
        printf("%s\n", cible);
        /* Les deux formes côte à côte : « Utiliser » refuse ce nom tant qu'elles coexistent (§ 21). */
        fprintf(stderr, "Remarque : « %s » et « %s » sont maintenant côte à côte. Un fichier qui les utilise "
                        "(« Utiliser … ») refusera tant que les deux formes existent : garde celle que tu travailles.\n",
                chemin, cible);
    }
    else fprintf(stderr, "Impossible d'écrire « %s ».\n", cible);
    free(cible);
    free(t);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int desassembler(const char *chemin) {
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    char *texte = module_desassembler(b);
    fputs(texte, stdout);
    free(texte);
    module_detruire(b);
    return EXIT_SUCCESS;
}

static int est_quitter(const char *l) {
    while (*l == ' ' || *l == '\t') l++;
    const char *mot = "quitter";
    size_t k = 0;
    while (mot[k] && tolower((unsigned char)l[k]) == mot[k]) k++;
    if (mot[k]) return 0;
    l += k;
    while (*l == ' ' || *l == '\t' || *l == '.') l++;
    return *l == '\0';
}

static int termine_par_deux_points(const char *l) {
    size_t n = strlen(l);
    while (n && (l[n - 1] == ' ' || l[n - 1] == '\t')) n--;
    return n && l[n - 1] == ':';
}

/* Boucle interactive : une saisie ratée n'a aucun effet (grammaire, § 3.3).
 * La machine annule ses propres écritures (journal) ; la portée de l'analyseur,
 * qui a déjà enregistré les noms de la saisie, est restaurée à part. */
static int boucle(const char *base) {
    int tty = terminal();
    if (tty) printf("GrymoiR %s, boucle interactive. Tape « quitter » pour sortir.\n", VERSION);
    Portee *portee = portee_creer();
    Machine *m = machine_creer();
    machine_base(m, base);   /* NULL : base en mémoire, perdue à la sortie (§ 16.5) */
    for (;;) {
        if (tty) { fputs("> ", stdout); fflush(stdout); }
        char *ligne = lire_ligne();
        if (!ligne) break;
        if (est_quitter(ligne)) { free(ligne); break; }

        /* Une ligne terminée par « : » ouvre un bloc : on lit la suite jusqu'à une ligne vide. */
        if (termine_par_deux_points(ligne)) {
            Chaine saisie = {0};
            chaine_ajouter(&saisie, ligne);
            free(ligne);
            for (;;) {
                if (tty) { fputs("… ", stdout); fflush(stdout); }
                char *suite = lire_ligne();
                if (!suite || suite[strspn(suite, " ")] == '\0') { free(suite); break; }
                chaine_ajouter(&saisie, "\n");
                chaine_ajouter(&saisie, suite);
                free(suite);
            }
            ligne = chaine_rendre(&saisie);
        }

        Portee *sauve = portee_cloner(portee);
        Programme p;
        Diagnostic d;
        Chaine sortie = {0};
        int ok = analyser(ligne, strlen(ligne), portee, 1, &p, &d);
        int execute = 0;
        if (ok) {
            Module *b = compiler(&p, &d);
            ok = b != NULL;
            grym_interruption = 0;   /* un Ctrl+C tapé à l'invite ne compte pas */
            if (ok) { execute = 1; ok = machine_executer(m, b, &sortie, &d); }
            module_detruire(b);
            programme_liberer(&p);
        }
        if (ok) {
            if (sortie.d) fputs(sortie.d, stdout);
            portee_detruire(sauve);
        } else {
            if (tty && d.ligne == 1 && d.colonne > 0 && !strchr(ligne, '\n'))
                printf("%*s^\n", d.colonne + 1, "");   /* curseur sous la colonne fautive */
            if (execute && sortie.d) fputs(sortie.d, stdout);   /* ce qui s'est affiché avant l'erreur */
            printf("Erreur : %s\n", d.message);
            diagnostic_liberer(&d);
            if (execute) {
                char *annule = machine_annulation(m, 1);
                if (annule) printf("%s\n", annule);
                free(annule);
            }
            portee_detruire(portee);
            portee = sauve;
        }
        free(sortie.d);
        free(ligne);
        fflush(stdout);
    }
    if (tty) putchar('\n');
    machine_detruire(m);
    portee_detruire(portee);
    return EXIT_SUCCESS;
}

/* « essai.grym » → « essai<suffixe> », à côté : la base (« .grymd ») ou le dossier du site (« .site »). À libérer. */
static char *a_cote(const char *chemin, const char *suffixe) {
    const size_t l = strlen(chemin);
    const size_t coupe = l > 6 && (strcmp(chemin + l - 6, ".grymc") == 0 || strcmp(chemin + l - 6, ".grymb") == 0) ? l - 6
                       : l > 5 && strcmp(chemin + l - 5, ".grym") == 0 ? l - 5 : l;
    return grym_formater("%.*s%s", (int)coupe, chemin, suffixe);
}

/* grym publier (3.57, grammaire § 24.5 à 24.8) : le site, un dossier de pages fixes. Tout ce qui empêche la publication se
 * dit d'abord, avant d'écrire quoi que ce soit : l'écran du site absent, un écran atteint qui ne se publie pas (les messages
 * de « grym verifier », ici des erreurs), un champ sensible sans sa phrase, deux adresses pareilles. La base s'ouvre en
 * lecture seule ; le dossier doit être neuf, vide, ou un site déjà publié par grym, qui est alors remplacé (3.59, § 24.10).
 * Code de sortie : 0 publié ou republié ; 1 rien n'est changé ; 2 republié, mais l'ancien site (« dossier.ancien ») ne s'est
 * pas supprimé : le nouveau est en place, l'ancien est à effacer à la main. */
static int publier(const char *chemin, const char *base, const char *dossier) {
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : un site se publie depuis la source (.grym ou .grymc), pas depuis le bytecode.\n", chemin);
        return EXIT_FAILURE;
    }
    Programme p;
    if (!analyser_fichier(chemin, &p)) return EXIT_FAILURE;
    Diagnostic d;
    Module *b = compiler(&p, &d);
    if (!b) {
        signaler(chemin, &d);
        diagnostic_liberer(&d);
        programme_liberer(&p);
        return EXIT_FAILURE;
    }
    const int chiffree = b->base_chiffree;
    module_detruire(b);
    if (!site_ecran(&p)) {
        fprintf(stderr, "%s : erreur : Ce programme ne dit pas quel écran ouvre le site. Écris par exemple : « Le site montre "
                        "l'écran des œuvres. »\n", chemin);
        programme_liberer(&p);
        return EXIT_FAILURE;
    }
    size_t raisons = 0;
    for (int sorte = 0; sorte < 3; sorte++) {
        AvertissementSite *w = NULL;
        const size_t n = sorte == 0 ? site_impubliable(&p, &w) : sorte == 1 ? site_champs_sans_phrase(&p, &w) : site_collisions(&p, &w);
        for (size_t k = 0; k < n; k++)
            fprintf(stderr, "%s:%d:%d : erreur : %s\n", w[k].fichier ? w[k].fichier : chemin, w[k].ligne, w[k].colonne, w[k].message);
        site_liberer(w, n);
        raisons += n;
    }
    if (raisons) {
        fprintf(stderr, "« %s » ne se publie pas : %lu raison%s, rien n'est écrit.\n", chemin, (unsigned long)raisons,
                raisons > 1 ? "s" : "");
        programme_liberer(&p);
        return EXIT_FAILURE;
    }
    char *base_vue = base ? grym_dupliquer(base) : a_cote(chemin, ".grymd");
    char *dossier_vu = dossier ? grym_dupliquer(dossier) : a_cote(chemin, ".site");
    char *mdp = NULL;
    if (chiffree && getenv("GRYM_MOT_DE_PASSE_BASE")) mdp = grym_dupliquer(getenv("GRYM_MOT_DE_PASSE_BASE"));
    else if (chiffree && terminal()) mdp = lire_masque("Mot de passe de la base : ");
    char *erreur = NULL, *avis = NULL;
    size_t pages = 0;
    const int r = publier_site(&p, chemin, base_vue, dossier_vu, mdp, &pages, &avis, &erreur);
    if (avis) fputs(avis, stderr);
    if (r == PUBLIER_NEUF)
        printf("« %s » est publié dans « %s » : %lu page%s.\n", chemin, dossier_vu, (unsigned long)pages, pages > 1 ? "s" : "");
    else if (r != PUBLIER_ECHEC)
        printf("« %s » est republié dans « %s » : %lu page%s, à la place du site précédent.\n", chemin, dossier_vu,
               (unsigned long)pages, pages > 1 ? "s" : "");
    fflush(stdout);
    if (erreur) fprintf(stderr, "%s\n", erreur);
    if (mdp) { memset(mdp, 0, strlen(mdp)); free(mdp); }
    free(erreur);
    free(avis);
    free(base_vue);
    free(dossier_vu);
    programme_liberer(&p);
    return r == PUBLIER_ECHEC ? EXIT_FAILURE : r == PUBLIER_REPUBLIE_RESTE ? 2 : EXIT_SUCCESS;
}

/* « nom.exemple.ch » (3.60) : des lettres minuscules, des chiffres, des tirets, des points ; ni adresse entière, ni port,
 * ni espace. C'est mot pour mot ce que le navigateur envoie dans « Host ». */
static int nom_de_domaine(const char *s) {
    const size_t n = strlen(s);
    if (!n || n > 253 || s[0] == '.' || s[0] == '-' || s[n - 1] == '.' || s[n - 1] == '-') return 0;
    for (size_t k = 0; k < n; k++) {
        const char c = s[k];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.')) return 0;
        if (c == '.' && s[k + 1] == '.') return 0;
    }
    return 1;
}

/* « grym servir --public » (3.60) : tant qu'aucun utilisateur n'est conservé, la connexion créerait le premier compte
 * (§ 16.20), et sur internet le premier venu l'aurait. La base est lue sans rien y écrire ; absente, elle n'est pas créée.
 * Rend 0 s'il y a un utilisateur ; sinon 1, le refus dit. */
static int public_sans_utilisateur(const char *chemin, const char *base, int chiffree) {
    char *base_vue = base ? grym_dupliquer(base) : a_cote(chemin, ".grymd");
    long n = 0;
    int illisible = 0;
    FILE *f = grym_fopen(base_vue, "rb");
    if (f) {
        fclose(f);
        char *erreur = NULL;
        Base *b = base_ouvrir_lecture(base_vue, chiffree ? getenv("GRYM_MOT_DE_PASSE_BASE") : NULL, &erreur);
        if (b) {
            n = base_nombre_conserves(b, "utilisateur");
            base_fermer(b);
        } else {
            fprintf(stderr, "%s\n", erreur);
            illisible = 1;
        }
        free(erreur);
    }
    free(base_vue);
    if (illisible) return 1;
    if (n > 0) return 0;
    fprintf(stderr, "« %s » n'a encore aucun utilisateur : crée le premier compte sur ce poste (« grym lancer %s »), puis "
                    "sers-le en public. Sur internet, le premier venu deviendrait le premier compte.\n", chemin, chemin);
    return 1;
}

static int veiller(const char *chemin, const char *base, const char *ecriture, const char *trousseau, int un_tour) {
    time_t t;
    char *erreur = NULL;
    if (!echeances_maintenant(&t, &erreur)) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        return EXIT_FAILURE;
    }
    const char *point = strrchr(chemin, '.');
    if (point && strcmp(point, ".grymb") == 0) {
        fprintf(stderr, "%s : erreur : le veilleur lit la source (.grym ou .grymc) : il compile chaque échéance à part.\n", chemin);
        return EXIT_FAILURE;
    }
    Module *b = charger(chemin);
    if (!b) return EXIT_FAILURE;
    const size_t n = nombre_d_echeances(b);
    const int chiffree = b->base_chiffree;
    module_detruire(b);
    fflush(stderr);
    if (!n) {
        printf("« %s » n'a aucune échéance : rien à veiller.\n", chemin);
        return EXIT_SUCCESS;
    }
    if (chiffree && trousseau) {
        char *pb = NULL, *mdp = lire_trousseau(trousseau, &pb);
        if (!mdp) {
            fprintf(stderr, "%s\n", pb);
            free(pb);
            return EXIT_FAILURE;
        }
        poser_env("GRYM_MOT_DE_PASSE_BASE", mdp);
        memset(mdp, 0, strlen(mdp));
        free(mdp);
    }
    if (chiffree && !getenv("GRYM_MOT_DE_PASSE_BASE")) {
        if (!terminal()) {
            fprintf(stderr, "La base de « %s » est chiffrée : sans personne au clavier, le veilleur prend son mot de passe dans "
                            "le trousseau du système (--trousseau nom) ou dans GRYM_MOT_DE_PASSE_BASE.\n", chemin);
            return EXIT_FAILURE;
        }
        char *mdp = lire_masque("Mot de passe de la base, pour le veilleur : ");
        if (!mdp || !*mdp) {
            fputs("Sans le mot de passe de la base, rien ne s'ouvre.\n", stderr);
            free(mdp);
            return EXIT_FAILURE;
        }
        poser_env("GRYM_MOT_DE_PASSE_BASE", mdp);
        memset(mdp, 0, strlen(mdp));
        free(mdp);
    }
    return veilleur_veiller(chemin, base, ecriture, un_tour);
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    signal(SIGINT, sur_interruption);
    if (argc == 1) return boucle(NULL);
    if (argc == 3 && strcmp(argv[1], "--base") == 0) return boucle(argv[2]);
    if (argc == 2 && strcmp(argv[1], "lsp") == 0) { lsp_version(VERSION); return lsp_servir(stdin, stdout); }   /* docs/lsp.md */
    if (argc == 3 && strcmp(argv[1], "lancer") == 0) return lancer(argv[2]);
    if (argc == 3 && strcmp(argv[1], "verifier") == 0) return verifier(argv[2], 0);
    if (argc == 4 && strcmp(argv[1], "verifier") == 0 && strcmp(argv[2], "--langues-completes") == 0) return verifier(argv[3], 1);   /* 3.133 */
    if (argc == 3 && strcmp(argv[1], "textes") == 0) return textes(argv[2]);   /* 3.133 */
    if (argc == 3 && (strcmp(argv[1], "echeances") == 0 || strcmp(argv[1], "échéances") == 0)) return echeances(argv[2]);   /* § 23 */
    if (argc == 3 && strcmp(argv[1], "exemples") == 0) return exemples(argv[2]);
    if (argc == 3 && strcmp(argv[1], "scenarios") == 0) return scenarios(argv[2]);   /* § 9.7 */
    if (argc >= 3 && strcmp(argv[1], "servir") == 0) {   /* grym servir app.grym [--port N] [--sans-navigateur] */
        for (int k = 3; k < argc; k++)
            if (strcmp(argv[k], "--plist") == 0 || strcmp(argv[k], "--systemd") == 0 || strcmp(argv[k], "--tache") == 0)
                return demarrage(argc, argv, argv[k]);   /* le démarrage automatique (docs/v2.md, § 11) */
        int port = 0, navigateur = 1, bon = 1, sessions = 0, inactivite = 30;
        const char *reseau = NULL;   /* le dossier des certificats : sur le réseau local, en TLS (docs/v2.md, § 12) */
        const char *base = NULL, *ecriture = NULL;   /* la base, le dossier d'écriture imposés (docs/v2.md, § 11) */
        const char *trousseau = NULL;   /* le nom du mot de passe de la base dans le trousseau (démarrage automatique) */
        /* 3.60 (grammaire § 24.11) : derrière un frontal, sous un nom public */
        const char *nom_public = NULL, *frontal = NULL;
        int cookie_secure = 0;
        for (int k = 3; k < argc && bon; k++) {
            if (strcmp(argv[k], "--sans-navigateur") == 0) navigateur = 0;
            else if (strcmp(argv[k], "--public") == 0 && k + 1 < argc) { nom_public = argv[++k]; sessions = 1; }
            else if (strcmp(argv[k], "--frontal") == 0 && k + 1 < argc) frontal = argv[++k];
            else if (strcmp(argv[k], "--cookie-secure") == 0) cookie_secure = 1;
            else if (strcmp(argv[k], "--sessions") == 0) sessions = 1;   /* 3.18 : une session par navigateur */
            else if (strcmp(argv[k], "--reseau") == 0 && k + 1 < argc) { reseau = argv[++k]; sessions = 1; }   /* § 12 */
            else if (strcmp(argv[k], "--base") == 0 && k + 1 < argc) base = argv[++k];
            else if (strcmp(argv[k], "--ecriture") == 0 && k + 1 < argc) ecriture = argv[++k];
            else if (strcmp(argv[k], "--langue") == 0 && k + 1 < argc) poser_env("GRYM_LANGUE", argv[++k]);   /* 3.128 : la langue de départ */
            else if (strcmp(argv[k], "--trousseau") == 0 && k + 1 < argc) { trousseau = argv[++k]; sessions = 1; }
            else if (strcmp(argv[k], "--inactivite") == 0 && k + 1 < argc) {
                char *e = NULL;
                long n = strtol(argv[++k], &e, 10);
                bon = *e == '\0' && n > 0 && n <= 24 * 60;
                inactivite = (int)n;
            }
            else if (strcmp(argv[k], "--port") == 0 && k + 1 < argc) {
                char *e = NULL;
                long p = strtol(argv[++k], &e, 10);
                bon = *e == '\0' && p > 0 && p < 65536;
                port = (int)p;
            } else bon = 0;
        }
        AiguilleurPublic en_public = { NULL, 0x7F000001UL, 0 };
        if (bon && !nom_public && (frontal || cookie_secure)) {
            fputs("--frontal et --cookie-secure n'ont de sens qu'avec --public.\n", stderr);
            return EXIT_FAILURE;
        }
        if (bon && nom_public) {
            if (reseau) {
                fputs("--public et --reseau ne vont pas ensemble : derrière un frontal, c'est lui qui chiffre.\n", stderr);
                return EXIT_FAILURE;
            }
            if (!nom_de_domaine(nom_public)) {
                fprintf(stderr, "--public attend un nom de domaine, comme « nom.exemple.ch » : « %s » n'en est pas un.\n", nom_public);
                return EXIT_FAILURE;
            }
            if (frontal && !aiguilleur_ipv4(frontal, strlen(frontal), &en_public.frontal)) {
                fprintf(stderr, "--frontal attend une adresse IPv4, comme « 127.0.0.1 » : « %s » n'en est pas une.\n", frontal);
                return EXIT_FAILURE;
            }
            en_public.nom = nom_public;
            en_public.cookie_secure = cookie_secure;
        }
        if (bon && sessions) {
            /* le programme doit se compiler avant qu'aucune session ne parte : l'erreur se voit ici, une fois */
            Module *b = charger(argv[2]);
            if (!b) return EXIT_FAILURE;
            const int chiffree = b->base_chiffree;
            if (nom_public && !b->connexion) {   /* 3.60 : pas de visiteur sans compte (plan du chantier 3, Q3) */
                fprintf(stderr, "« %s » ne dit pas « Les utilisateurs se connectent. » : en public, chaque visiteur se "
                                "connecte.\n", argv[2]);
                module_detruire(b);
                return EXIT_FAILURE;
            }
            const int a_echeances = nombre_d_echeances(b) > 0;
            const char *point = strrchr(argv[2], '.');
            const int depuis_bytecode = point && strcmp(point, ".grymb") == 0;
            module_detruire(b);
            if (chiffree && trousseau) {   /* sans personne au clavier : le démarrage automatique (§ 11) */
                char *pb = NULL, *mdp = lire_trousseau(trousseau, &pb);
                if (!mdp) {
                    fprintf(stderr, "%s\n", pb);
                    free(pb);
                    return EXIT_FAILURE;
                }
                poser_env("GRYM_MOT_DE_PASSE_BASE", mdp);
                memset(mdp, 0, strlen(mdp));
                free(mdp);
            }
            if (chiffree && !getenv("GRYM_MOT_DE_PASSE_BASE")) {
                /* 3.18 : une base chiffrée, son mot de passe une fois ici, pour toutes les sessions ; les postes
                 * n'ont pas à le connaître (chacun se connecte comme le programme le demande) */
                char *mdp = lire_masque("Mot de passe de la base, pour toutes les sessions : ");
                if (!mdp || !*mdp) {
                    fputs("Sans le mot de passe de la base, rien ne s'ouvre.\n", stderr);
                    free(mdp);
                    return EXIT_FAILURE;
                }
                poser_env("GRYM_MOT_DE_PASSE_BASE", mdp);
                memset(mdp, 0, strlen(mdp));
                free(mdp);
            }
            if (nom_public) {
                const int r = public_sans_utilisateur(argv[2], base, chiffree);
                if (r) return EXIT_FAILURE;
            }
            /* 3.53 : le veilleur du programme, s'il a des échéances (le mot de passe de la base est maintenant connu) */
            const int avec_veilleur = a_echeances && !depuis_bytecode;
            if (a_echeances && depuis_bytecode)
                printf("« %s » a des échéances : le veilleur les joue depuis la source (« grym veiller fichier.grym »), pas "
                       "depuis le bytecode.\n", argv[2]);
            return aiguilleur_servir(argv[0], argv[2], port, navigateur, inactivite, reseau, base, ecriture, ouvrir_navigateur,
                                     avec_veilleur, nom_public ? &en_public : NULL);
        }
        if (bon) return servir(argv[0], argv[2], port, navigateur, base, ecriture);
    }
    if (argc >= 3 && strcmp(argv[1], "veiller") == 0) {   /* grym veiller app.grym [--base f] [--un-tour] … (§ 23.7) */
        for (int k = 3; k < argc; k++)
            if (strcmp(argv[k], "--plist") == 0 || strcmp(argv[k], "--systemd") == 0 || strcmp(argv[k], "--tache") == 0)
                return demarrage(argc, argv, argv[k]);
        const char *base = NULL, *ecriture = NULL, *trousseau = NULL;
        int un_tour = 0, bon = 1;
        for (int k = 3; k < argc && bon; k++) {
            if (strcmp(argv[k], "--base") == 0 && k + 1 < argc) base = argv[++k];
            else if (strcmp(argv[k], "--ecriture") == 0 && k + 1 < argc) ecriture = argv[++k];
            else if (strcmp(argv[k], "--trousseau") == 0 && k + 1 < argc) trousseau = argv[++k];
            else if (strcmp(argv[k], "--un-tour") == 0) un_tour = 1;
            else bon = 0;
        }
        if (bon) return veiller(argv[2], base, ecriture, trousseau, un_tour);
    }
    if (argc >= 3 && strcmp(argv[1], "publier") == 0) {   /* grym publier app.grym [--base f] [--dossier d] (§ 24.5) */
        const char *base = NULL, *dossier = NULL;
        int bon = 1;
        for (int k = 3; k < argc && bon; k++) {
            if (strcmp(argv[k], "--base") == 0 && k + 1 < argc) base = argv[++k];
            else if (strcmp(argv[k], "--dossier") == 0 && k + 1 < argc) dossier = argv[++k];
            else bon = 0;
        }
        if (bon) return publier(argv[2], base, dossier);
    }
    if (argc >= 5 && strcmp(argv[1], "certificat") == 0)   /* grym certificat dossier cabinet nom… (docs/v2.md, § 12) */
        return certificat(argv[2], argv[3], (const char *const *)(argv + 4), (size_t)(argc - 4));
    if (argc == 3 && strcmp(argv[1], "compiler") == 0) return compiler_fichier(argv[2]);
    if (argc == 3 && strcmp(argv[1], "migration") == 0) return migration(argv[2]);
    if (argc == 3 && strcmp(argv[1], "formater") == 0) return formater(argv[2]);
    if (argc == 3 && strcmp(argv[1], "traduire") == 0) return traduire(argv[2]);
    if (argc == 3 && (strcmp(argv[1], "desassembler") == 0 || strcmp(argv[1], "désassembler") == 0))
        return desassembler(argv[2]);
    fprintf(stderr,
            "GrymoiR %s\n"
            "Usage :\n"
            "  grym                                boucle interactive\n"
            "  grym lancer fichier.grym            compile puis exécute\n"
            "  grym lancer fichier.grymb           exécute un bytecode compilé\n"
            "  grym servir fichier.grym            l'application dans le navigateur\n"
            "    [--sessions] [--inactivite M]     une session par navigateur (docs/v2.md, § 11)\n"
            "    [--reseau dossier]                sur le réseau local, en TLS, avec ses certificats (§ 12)\n"
            "    [--public nom.exemple.ch]         derrière un frontal, sous ce nom, sans ouvrir de port (§ 24.11)\n"
            "    [--frontal 127.0.0.1]             l'adresse du frontal : lui seul dit l'adresse du visiteur\n"
            "    [--cookie-secure]                 le frontal fait le HTTPS : cookie « Secure », origine en https\n"
            "    [--base f.grymd] [--ecriture d]   la base et le dossier d'écriture d'une application fabriquée\n"
            "    [--trousseau nom]                 le mot de passe de la base, pris dans le trousseau du système\n"
            "    [--langue allemand]               la langue de départ, si l'application la parle (grammaire 3.128)\n"
            "    [--plist] [--systemd] [--tache]   le fichier qui démarre ce service à l'ouverture de session :\n"
            "                                      launchd (macOS), systemd (Linux), tâche planifiée (Windows)\n"
            "    [--port N] [--sans-navigateur]\n"
            "  grym veiller fichier.grym           le veilleur : joue les échéances à leur heure, sans personne (§ 23.7)\n"
            "    [--base f.grymd] [--ecriture d]   la base et le dossier d'écriture d'une application fabriquée\n"
            "    [--trousseau nom]                 le mot de passe de la base, pris dans le trousseau du système\n"
            "    [--un-tour]                       un seul tour, puis l'arrêt (un planificateur extérieur)\n"
            "    [--plist] [--systemd] [--tache]   le fichier qui démarre ce veilleur à l'ouverture de session\n"
            "  grym publier fichier.grym           le site : un dossier de pages fixes, la base lue sans rien y écrire (§ 24.5)\n"
            "    [--base f.grymd]                  la base (par défaut : fichier.grymd, à côté du programme)\n"
            "    [--dossier d]                     le dossier, neuf ou vide (par défaut : fichier.site, à côté)\n"
            "  grym certificat dossier cabinet nom…  l'autorité du cabinet et le certificat du serveur (§ 12)\n"
            "  grym compiler fichier.grym          produit fichier.grymb\n"
            "  grym migration fichier.grym         ce que le prochain lancement fera à la base, sans rien changer\n"
            "  grym verifier fichier.grym          analyse le programme sans l'exécuter ni rien écrire : erreurs et avertissements\n"
            "    [--langues-completes]             sortie 1 s'il manque une traduction (grammaire 3.133)\n"
            "  grym textes fichier.grym            les textes à traduire, en tableau CSV sur la sortie standard (grammaire 3.133)\n"
            "  grym echeances fichier.grym         les échéances du programme, sans l'exécuter : dernière et prochaine occurrence\n"
            "  grym exemples fichier.grym          vérifie les exemples du programme, sans exécuter le reste\n"
            "  grym scenarios fichier.grym         joue chaque scénario seul, sur une base neuve, sans exécuter le reste\n"
            "  grym desassembler fichier.grym(b)   affiche les instructions\n"
            "  grym --base fichier.grymd           boucle interactive sur une base conservée\n"
            "  grym lsp                            serveur d'aide à la saisie (protocole LSP)\n"
            "  grym formater fichier.grym(c)       affiche la forme canonique\n"
            "  grym traduire fichier.grym          produit la forme compacte fichier.grymc\n"
            "  grym traduire fichier.grymc         produit la forme littéraire fichier.grym\n", VERSION);
    return EXIT_FAILURE;
}
