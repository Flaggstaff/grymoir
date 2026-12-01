/* Les types de valeur qui sont des textes (grammaire, § 16.1) : « texte », et trois textes à la forme contrôlée,
 * « courriel », « téléphone », « adresse web ». Rangés et comparés comme des textes ; seul leur contrôle diffère.
 * « vidéo » (3.68, § 15.11) en est un aussi : le chemin d'un fichier resté sur le disque, contrôlé par la machine
 * (vm.c), qui seule lit le disque.
 * Deux textes cachés s'y ajoutent : « mot de passe » (rangé en empreinte) et « secret » (§ 22.17, rangé tel quel). */
#ifndef GRYM_TYPES_H
#define GRYM_TYPES_H

#include <string.h>

static inline int type_textuel(const char *t) {
    return t && (strcmp(t, "texte") == 0 || strcmp(t, "courriel") == 0 || strcmp(t, "téléphone") == 0
                 || strcmp(t, "adresse web") == 0 || strcmp(t, "mot de passe") == 0
                 || strcmp(t, "secret") == 0 || strcmp(t, "vidéo") == 0);
}

/* Une vidéo (§ 15.11, 3.68) : son chemin, un texte ; le fichier reste sur le disque. */
static inline int type_video(const char *t) {
    return t && strcmp(t, "vidéo") == 0;
}

/* Les parties d'une vidéo, lues dans l'en-tête du fichier (§ 15.11) : 'n' un nombre entier, 't' un texte, 0 sinon. */
static inline char partie_video(const char *champ) {
    if (strcmp(champ, "durée") == 0 || strcmp(champ, "largeur") == 0 || strcmp(champ, "hauteur") == 0
        || strcmp(champ, "taille") == 0) return 'n';
    if (strcmp(champ, "cadence") == 0 || strcmp(champ, "format") == 0 || strcmp(champ, "nom de fichier") == 0) return 't';
    return 0;
}

/* Un fichier (§ 15.1) : « fichier », ou un fichier à la signature reconnue, « image » (§ 15.3) ou « son » (§ 15.7). */
static inline int type_fichier(const char *t) {
    return t && (strcmp(t, "fichier") == 0 || strcmp(t, "image") == 0 || strcmp(t, "son") == 0);
}

/* Un mot de passe (§ 16.1) : rangé en empreinte, jamais en clair ; il ne se lit pas, il se vérifie (« correspond à »). */
static inline int type_mot_de_passe(const char *t) {
    return t && strcmp(t, "mot de passe") == 0;
}

/* Un secret (§ 22.17, 2.40) : la clé d'un service, rangée telle quelle dans une base chiffrée ; il ne se lit que pour être
 * envoyé. */
static inline int type_secret(const char *t) {
    return t && strcmp(t, "secret") == 0;
}

/* Ce qui ne se montre jamais : un mot de passe ou un secret (« •••••• » dans les fiches et les listes, vide dans un CSV,
 * masqué dans une zone, jamais proposé en valeur actuelle). */
static inline int type_cache(const char *t) {
    return type_mot_de_passe(t) || type_secret(t);
}

/* La forme d'un texte d'un de ces types : NULL si elle convient, sinon ce qu'on attendait. Volontairement simple :
 * attraper les fautes de frappe, pas valider tous les cas que les normes admettent. */
static inline const char *forme_refusee(const char *type, const char *v) {
    if (!type || !v) return NULL;
    if (strcmp(type, "courriel") == 0) {   /* un seul @, quelque chose avant, un point après, pas d'espace */
        const char *a = strchr(v, '@');
        if (!a || a == v || strchr(a + 1, '@') || strchr(v, ' ')) return "un courriel (nom@domaine.ch)";
        const char *p = strchr(a + 1, '.');
        if (!p || p == a + 1 || !p[1]) return "un courriel (nom@domaine.ch)";
        return NULL;
    }
    if (strcmp(type, "téléphone") == 0) {   /* des chiffres, espaces, + ( ) - . ; au moins 6 chiffres */
        int chiffres = 0;
        for (const char *p = v; *p; p++) {
            if (*p >= '0' && *p <= '9') chiffres++;
            else if (!strchr(" +()-./", *p)) return "un numéro de téléphone (+41 26 912 34 56)";
        }
        return chiffres >= 6 ? NULL : "un numéro de téléphone (+41 26 912 34 56)";
    }
    if (strcmp(type, "adresse web") == 0) {   /* http:// ou https://, puis quelque chose, sans espace */
        const char *r = strncmp(v, "https://", 8) == 0 ? v + 8 : strncmp(v, "http://", 7) == 0 ? v + 7 : NULL;
        if (!r || !*r || strchr(v, ' ')) return "une adresse web (https://exemple.ch)";
        return NULL;
    }
    return NULL;
}

#endif
