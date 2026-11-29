/* GrymoiR : chemins et lecture des fichiers source utilisés (grammaire, § 21). */
#define _XOPEN_SOURCE 700   /* realpath (POSIX 2008, XSI) */

#include "chemins.h"
#include "texte.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#ifdef _WIN32
/* UTF-8 → UTF-16, pour l'API « large » de Windows ; NULL si le texte n'est pas de l'UTF-8 valide. */
static wchar_t *large(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = grym_allouer((size_t)n * sizeof *w);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n);
    return w;
}

/* UTF-16 → UTF-8. */
static char *etroit(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    char *s = grym_allouer((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

FILE *grym_fopen(const char *chemin, const char *mode) {
    wchar_t *c = large(chemin), *m = large(mode);
    FILE *f = c && m ? _wfopen(c, m) : NULL;
    free(c);
    free(m);
    return f;
}

int grym_supprimer(const char *chemin) {
    wchar_t *c = large(chemin);
    int r = c ? _wremove(c) : -1;
    free(c);
    return r;
}

int grym_renommer(const char *de, const char *vers) {
    wchar_t *a = large(de), *b = large(vers);
    int r = a && b ? _wrename(a, b) : -1;
    free(a);
    free(b);
    return r;
}

static int creer_dossier(const char *d) {
    wchar_t *w = large(d);
    int r = w ? _wmkdir(w) : -1;
    free(w);
    return r == 0 || errno == EEXIST ? 0 : -1;
}

int grym_supprimer_dossier(const char *chemin) {
    wchar_t *w = large(chemin);
    int r = w ? _wrmdir(w) : -1;
    free(w);
    return r;
}
#else
FILE *grym_fopen(const char *chemin, const char *mode) { return fopen(chemin, mode); }

int grym_supprimer(const char *chemin) { return remove(chemin); }

int grym_renommer(const char *de, const char *vers) { return rename(de, vers); }

static int creer_dossier(const char *d) { return mkdir(d, 0755) == 0 || errno == EEXIST ? 0 : -1; }

int grym_supprimer_dossier(const char *chemin) { return rmdir(chemin); }
#endif

int grym_creer_dossiers(const char *chemin) {
    char *c = grym_dupliquer(chemin);
    int r = 0;
    for (char *p = c + 1; *p && r == 0; p++) {
        if (*p != '/' && *p != '\\') continue;
        const char garde = *p;
        *p = 0;
        if (!(p == c + 2 && c[1] == ':')) r = creer_dossier(c);   /* « C: » n'est pas un dossier à créer */
        *p = garde;
    }
    free(c);
    return r;
}

char *grym_chemin_utilisateur(const char *chemin) {
    if (!(chemin[0] == '~' && (chemin[1] == '/' || chemin[1] == '\\'))) return grym_dupliquer(chemin);
#ifdef _WIN32
    const char *maison = getenv("USERPROFILE");
#else
    const char *maison = getenv("HOME");
#endif
    if (!maison || !*maison) return grym_dupliquer(chemin);
    return grym_formater("%s%s", maison, chemin + 1);
}

char *chemin_absolu(const char *chemin) {
#ifdef _WIN32
    wchar_t *l = large(chemin);
    wchar_t *pl = l ? _wfullpath(NULL, l, 0) : NULL;
    free(l);
    if (!pl) return NULL;
    char *r = etroit(pl);
    free(pl);
    if (!r) return NULL;
    /* _fullpath ne change pas la casse : deux écritures d'un même fichier donneraient deux clés */
    for (char *p = r; *p; p++) {
        if (*p == '\\') *p = '/';
        else if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
    }
    char *c = grym_dupliquer(r);
    free(r);
    return c;
#else
    char *r = realpath(chemin, NULL);
    if (!r) return NULL;
    char *c = grym_dupliquer(r);
    free(r);
    return c;
#endif
}

int chemin_existe(const char *chemin) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

char *chemin_lire(const char *chemin, size_t *taille) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) return NULL;
    size_t n = 0, cap = 4096;
    char *d = grym_allouer(cap + 1);
    size_t lu;
    while ((lu = fread(d + n, 1, cap - n, f)) > 0) {
        n += lu;
        if (n == cap) {
            char *e = realloc(d, cap * 2 + 1);
            if (!e) { free(d); fclose(f); return NULL; }
            d = e;
            cap *= 2;
        }
    }
    int erreur = ferror(f);
    fclose(f);
    if (erreur) { free(d); return NULL; }
    d[n] = '\0';
    *taille = n;
    return d;
}

/* ---- Les entrées d'un dossier (le dossier surveillé, 3.54) ---- */

static void ajouter_entree(EntreeDossier **liste, size_t *n, size_t *cap, const EntreeDossier *e) {
    if (*n == *cap) {
        *cap = *cap ? 2 * *cap : 16;
        EntreeDossier *t = grym_allouer(*cap * sizeof *t);
        if (*n) memcpy(t, *liste, *n * sizeof *t);
        free(*liste);
        *liste = t;
    }
    (*liste)[(*n)++] = *e;
}

void grym_liberer_dossier(EntreeDossier *liste, size_t n) {
    for (size_t k = 0; k < n; k++) free(liste[k].nom);
    free(liste);
}

#ifdef _WIN32
/* Les 100 nanosecondes depuis 1601 de Windows, en secondes depuis 1970. */
static long long secondes_unix(FILETIME f) {
    const unsigned long long t = ((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime;
    return (long long)(t / 10000000ULL) - 11644473600LL;
}

static int sorte_windows(DWORD attributs) {
    if (attributs & FILE_ATTRIBUTE_REPARSE_POINT) return ENTREE_LIEN;   /* un lien, une jonction : jamais suivis */
    if (attributs & FILE_ATTRIBUTE_DIRECTORY) return ENTREE_DOSSIER;
    return ENTREE_FICHIER;
}

int grym_lister_dossier(const char *dossier, EntreeDossier **liste, size_t *n) {
    *liste = NULL;
    *n = 0;
    char *motif = grym_formater("%s\\*", dossier);
    wchar_t *w = large(motif);
    free(motif);
    if (!w) return 0;
    WIN32_FIND_DATAW t;
    HANDLE h = FindFirstFileW(w, &t);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;   /* un dossier vide (sans « . ») */
    size_t cap = 0;
    do {
        if (!wcscmp(t.cFileName, L".") || !wcscmp(t.cFileName, L"..")) continue;
        EntreeDossier e;
        e.nom = etroit(t.cFileName);
        if (!e.nom) continue;
        e.sorte = sorte_windows(t.dwFileAttributes);
        e.taille = (long long)(((unsigned long long)t.nFileSizeHigh << 32) | t.nFileSizeLow);
        e.modifie = secondes_unix(t.ftLastWriteTime);
        e.cache = (t.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
        ajouter_entree(liste, n, &cap, &e);
    } while (FindNextFileW(h, &t));
    FindClose(h);
    return 1;
}

int grym_etat_fichier(const char *chemin, EntreeDossier *e) {
    wchar_t *w = large(chemin);
    WIN32_FILE_ATTRIBUTE_DATA a;
    const BOOL ok = w && GetFileAttributesExW(w, GetFileExInfoStandard, &a);
    free(w);
    if (!ok) return 0;
    e->nom = NULL;
    e->sorte = sorte_windows(a.dwFileAttributes);
    e->taille = (long long)(((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow);
    e->modifie = secondes_unix(a.ftLastWriteTime);
    e->cache = (a.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
    return 1;
}
#else
static int etat_posix(const char *chemin, EntreeDossier *e) {
    struct stat s;
    if (lstat(chemin, &s) != 0) return 0;   /* lstat : un lien se voit comme un lien, jamais suivi */
    e->nom = NULL;
    e->sorte = S_ISLNK(s.st_mode) ? ENTREE_LIEN : S_ISDIR(s.st_mode) ? ENTREE_DOSSIER : S_ISREG(s.st_mode) ? ENTREE_FICHIER
                                                                                                            : ENTREE_AUTRE;
    e->taille = (long long)s.st_size;
    e->modifie = (long long)s.st_mtime;
    e->cache = 0;
    return 1;
}

int grym_lister_dossier(const char *dossier, EntreeDossier **liste, size_t *n) {
    *liste = NULL;
    *n = 0;
    DIR *d = opendir(dossier);
    if (!d) return 0;
    size_t cap = 0;
    for (struct dirent *x; (x = readdir(d)) != NULL;) {
        if (!strcmp(x->d_name, ".") || !strcmp(x->d_name, "..")) continue;
        char *chemin = grym_formater("%s/%s", dossier, x->d_name);
        EntreeDossier e;
        const int vu = etat_posix(chemin, &e);
        free(chemin);
        if (!vu) continue;   /* parti entre la lecture du dossier et celle du fichier */
        e.nom = grym_dupliquer(x->d_name);
        ajouter_entree(liste, n, &cap, &e);
    }
    closedir(d);
    return 1;
}

int grym_etat_fichier(const char *chemin, EntreeDossier *e) { return etat_posix(chemin, e); }
#endif
