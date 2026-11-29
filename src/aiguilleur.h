/* GrymoiR : l'aiguilleur de « grym servir --sessions » (grammaire 3.18, docs/v2.md, § 11). */
#ifndef GRYM_AIGUILLEUR_H
#define GRYM_AIGUILLEUR_H

#include <stddef.h>

/* Sert programme, une session « grym servir » par navigateur, lancée par grym (le chemin de l'exécutable, ou son nom
 * cherché dans le PATH) ; port 0 : le système choisit ; inactivite : minutes avant qu'une session inactive s'arrête ;
 * ouvrir : ouvre l'adresse dans le navigateur (si navigateur). Rend le code de sortie. */
/* reseau : NULL (127.0.0.1, en clair), ou le dossier des certificats (grym certificat) : l'aiguilleur écoute alors sur
 * toutes les adresses de la machine, en TLS seulement, port 8443 par défaut, et n'accepte que les noms du certificat
 * (docs/v2.md, § 12). base, ecriture : passés à chaque session (--base, --ecriture), ou NULL. */
/* avec_veilleur (3.53, grammaire § 23.7) : le programme a des échéances ; l'aiguilleur lance son veilleur (« grym veiller
 * programme », sur la même base), le relance 30 s après s'il meurt en échec, et l'arrête en s'arrêtant. */
/* en_public (3.60, grammaire § 24.11) : NULL, ou le service derrière un frontal (« --public nom ») : l'aiguilleur écoute
 * en clair sur 127.0.0.1, n'accepte que le nom public, donne une session au visiteur sans jeton d'adresse, lit l'adresse
 * du visiteur dans « X-Forwarded-For » quand la requête vient du frontal, freine les essais de connexion par adresse, et
 * répond par une page quand toutes les places sont prises. Jamais avec reseau. */
typedef struct {
    const char *nom;         /* le nom public : le seul hôte accepté */
    unsigned long frontal;   /* l'adresse IPv4 du frontal, dans l'ordre de la machine : lui seul est cru */
    int cookie_secure;       /* le frontal fait le HTTPS : cookie « Secure », origine « https://nom » */
} AiguilleurPublic;

int aiguilleur_servir(const char *grym, const char *programme, int port, int navigateur, int inactivite,
                      const char *reseau, const char *base, const char *ecriture, void (*ouvrir)(const char *adresse),
                      int avec_veilleur, const AiguilleurPublic *en_public);

/* « 127.0.0.1 » : quatre nombres de 0 à 255, rien d'autre. Rend 1 et l'adresse dans l'ordre de la machine. */
int aiguilleur_ipv4(const char *s, size_t n, unsigned long *ip);

#endif
