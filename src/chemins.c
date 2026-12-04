/* GrymoiR : chemins et lecture des fichiers source utilisés (grammaire, § 21). */
#define _XOPEN_SOURCE 700   /* realpath (POSIX 2008, XSI) */
#define _DARWIN_C_SOURCE    /* macOS : O_NOFOLLOW, que _XOPEN_SOURCE seul y cache (3.59, grym_supprimer_arbre) */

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
#include <fcntl.h>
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

#ifdef _WIN32
/* Le dossier « Documents » de Windows, où qu'il soit (3.78) : OneDrive le déplace souvent, avec la sauvegarde de
 * dossiers (« C:\Users\x\OneDrive\Documents ») ; « %USERPROFILE%\Documents » est alors un dossier que l'Explorateur ne
 * montre pas sous ce nom. SHGetFolderPathW (shell32, CSIDL_PERSONAL) suit ce déplacement ; chargée à la demande, elle ne
 * demande rien de plus à l'édition des liens. NULL si elle échoue : « ~ » garde alors son sens d'avant. */
static char *documents_windows(void) {
    typedef HRESULT (WINAPI *Fonction)(HWND, int, HANDLE, DWORD, LPWSTR);
    HMODULE shell = LoadLibraryW(L"shell32.dll");
    if (!shell) return NULL;
    Fonction f = (Fonction)(void (*)(void))GetProcAddress(shell, "SHGetFolderPathW");
    wchar_t w[MAX_PATH + 1];
    char *r = NULL;
    if (f && f(NULL, 0x0005 /* CSIDL_PERSONAL */, NULL, 0 /* SHGFP_TYPE_CURRENT */, w) == 0) {
        r = etroit(w);
        if (r) for (char *p = r; *p; p++) if (*p == '\\') *p = '/';
    }
    FreeLibrary(shell);
    return r;
}
#endif

char *grym_chemin_utilisateur(const char *chemin) {
    if (!(chemin[0] == '~' && (chemin[1] == '/' || chemin[1] == '\\'))) return grym_dupliquer(chemin);
#ifdef _WIN32
    /* « ~/Documents » et ce qui suit : le vrai dossier Documents (3.78) */
    if (_strnicmp(chemin + 2, "Documents", 9) == 0 && (chemin[11] == 0 || chemin[11] == '/' || chemin[11] == '\\')) {
        char *d = documents_windows();
        if (d) {
            char *r = grym_formater("%s%s", d, chemin + 11);
            free(d);
            return r;
        }
    }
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

/* ---- Supprimer un arbre (3.59 : l'ancien site d'une republication, les restes d'une publication interrompue) ---- */

#ifdef _WIN32
/* Les noms d'un dossier et leurs attributs, lus en entier avant toute suppression ; 0 si le dossier ne se lit pas. */
static int lire_noms(const wchar_t *dossier, wchar_t ***noms, DWORD **attributs, size_t *n) {
    *noms = NULL;
    *attributs = NULL;
    *n = 0;
    const size_t l = wcslen(dossier);
    wchar_t *motif = grym_allouer((l + 3) * sizeof *motif);
    memcpy(motif, dossier, l * sizeof *motif);
    motif[l] = L'\\';
    motif[l + 1] = L'*';
    motif[l + 2] = 0;
    WIN32_FIND_DATAW t;
    HANDLE h = FindFirstFileW(motif, &t);
    free(motif);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    size_t cap = 0;
    do {
        if (!wcscmp(t.cFileName, L".") || !wcscmp(t.cFileName, L"..")) continue;
        if (*n == cap) {
            cap = cap ? 2 * cap : 16;
            wchar_t **u = realloc(*noms, cap * sizeof *u);
            DWORD *a = realloc(*attributs, cap * sizeof *a);
            if (!u || !a) abort();
            *noms = u;
            *attributs = a;
        }
        const size_t m = wcslen(t.cFileName) + 1;
        (*noms)[*n] = grym_allouer(m * sizeof(wchar_t));
        memcpy((*noms)[*n], t.cFileName, m * sizeof(wchar_t));
        (*attributs)[*n] = t.dwFileAttributes;
        (*n)++;
    } while (FindNextFileW(h, &t));
    const int fini = GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(h);
    return fini;
}

static int vider_w(const wchar_t *dossier, const wchar_t *en_dernier);

/* Une entrée : un lien ou une jonction (point d'analyse) est supprimé lui-même, jamais suivi ; un dossier, vidé puis
 * supprimé ; un fichier, supprimé. */
static int supprimer_entree_w(const wchar_t *dossier, const wchar_t *nom, DWORD a) {
    const size_t l = wcslen(dossier), m = wcslen(nom);
    wchar_t *c = grym_allouer((l + m + 2) * sizeof *c);
    memcpy(c, dossier, l * sizeof *c);
    c[l] = L'\\';
    memcpy(c + l + 1, nom, (m + 1) * sizeof *c);
    int r;
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) r = (a & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryW(c) : DeleteFileW(c)) ? 0 : -1;
    else if (a & FILE_ATTRIBUTE_DIRECTORY) r = vider_w(c, NULL) == 0 && RemoveDirectoryW(c) ? 0 : -1;
    else r = DeleteFileW(c) ? 0 : -1;
    free(c);
    return r;
}

static int vider_w(const wchar_t *dossier, const wchar_t *en_dernier) {
    wchar_t **noms;
    DWORD *attributs;
    size_t n;
    int r = lire_noms(dossier, &noms, &attributs, &n) ? 0 : -1;
    for (size_t k = 0; k < n; k++)
        if (!(en_dernier && !wcscmp(noms[k], en_dernier)) && supprimer_entree_w(dossier, noms[k], attributs[k]) != 0) r = -1;
    for (size_t k = 0; r == 0 && en_dernier && k < n; k++)
        if (!wcscmp(noms[k], en_dernier) && supprimer_entree_w(dossier, noms[k], attributs[k]) != 0) r = -1;
    for (size_t k = 0; k < n; k++) free(noms[k]);
    free(noms);
    free(attributs);
    return r;
}

int grym_supprimer_arbre(const char *dossier, const char *en_dernier) {
    wchar_t *w = large(dossier), *dernier = en_dernier ? large(en_dernier) : NULL;
    const DWORD a = w ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    int r = -1;
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT)
        && (!en_dernier || dernier))
        r = vider_w(w, dernier) == 0 && RemoveDirectoryW(w) ? 0 : -1;
    free(w);
    free(dernier);
    return r;
}
#else
static void ajouter_nom(char ***noms, size_t *n, size_t *cap, char *nom) {
    if (*n == *cap) {
        *cap = *cap ? 2 * *cap : 16;
        char **t = realloc(*noms, *cap * sizeof *t);
        if (!t) abort();
        *noms = t;
    }
    (*noms)[(*n)++] = nom;
}

static void liberer_noms(char **noms, size_t n) {
    for (size_t k = 0; k < n; k++) free(noms[k]);
    free(noms);
}

/* Les noms d'un dossier ouvert, lus en entier avant toute suppression (rien ne s'efface pendant la lecture) ; 0 si le
 * dossier ne se lit pas. Le descripteur reste ouvert : c'est par lui, jamais par un chemin, qu'on descend et qu'on efface. */
static int lire_noms(int fd, char ***noms, size_t *n) {
    *noms = NULL;
    *n = 0;
    const int copie = dup(fd);
    DIR *d = copie >= 0 ? fdopendir(copie) : NULL;
    if (!d) {
        if (copie >= 0) close(copie);
        return 0;
    }
    size_t cap = 0;
    errno = 0;
    for (struct dirent *x; (x = readdir(d)) != NULL; errno = 0)
        if (strcmp(x->d_name, ".") && strcmp(x->d_name, "..")) ajouter_nom(noms, n, &cap, grym_dupliquer(x->d_name));
    const int lu = errno == 0;
    closedir(d);
    return lu;
}

static int vider(int fd, dev_t dev, const char *en_dernier);

/* Une entrée du dossier fd : un lien (ou tout ce qui n'est pas un dossier) est supprimé lui-même, jamais suivi ; un
 * dossier est ouvert sans suivre de lien (O_NOFOLLOW), vérifié être celui qu'on a vu, vidé, puis supprimé. Un dossier
 * d'un autre système de fichiers (un point de montage) : jamais descendu, échec. */
static int supprimer_entree(int fd, const char *nom, dev_t dev) {
    struct stat s, t;
    if (fstatat(fd, nom, &s, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT ? 0 : -1;
    if (!S_ISDIR(s.st_mode)) return unlinkat(fd, nom, 0) == 0 || errno == ENOENT ? 0 : -1;
    if (s.st_dev != dev) return -1;
    const int sous = openat(fd, nom, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (sous < 0) return -1;
    int r = fstat(sous, &t) == 0 && t.st_dev == s.st_dev && t.st_ino == s.st_ino ? vider(sous, dev, NULL) : -1;
    close(sous);
    if (r == 0 && unlinkat(fd, nom, AT_REMOVEDIR) != 0) r = -1;
    return r;
}

static int vider(int fd, dev_t dev, const char *en_dernier) {
    char **noms;
    size_t n;
    int r = lire_noms(fd, &noms, &n) ? 0 : -1;
    for (size_t k = 0; k < n; k++)
        if (!(en_dernier && !strcmp(noms[k], en_dernier)) && supprimer_entree(fd, noms[k], dev) != 0) r = -1;
    for (size_t k = 0; r == 0 && en_dernier && k < n; k++)
        if (!strcmp(noms[k], en_dernier) && supprimer_entree(fd, noms[k], dev) != 0) r = -1;
    liberer_noms(noms, n);
    return r;
}

int grym_supprimer_arbre(const char *dossier, const char *en_dernier) {
    const int fd = open(dossier, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (fd < 0) return -1;
    struct stat s;
    int r = fstat(fd, &s) == 0 ? vider(fd, s.st_dev, en_dernier) : -1;
    close(fd);
    if (r == 0 && rmdir(dossier) != 0) r = -1;
    return r;
}
#endif

char *grym_fuseau_local(void) {
#ifdef _WIN32
    return NULL;   /* Windows nomme ses fuseaux autrement (« W. Europe Standard Time ») : pas de table de correspondance */
#else
    const char *tz = getenv("TZ");
    if (tz && *tz == ':') tz++;
    if (tz && *tz) {
        /* un nom de la base des fuseaux (« Europe/Zurich »), pas une règle POSIX (« CET-1CEST ») ni un chemin */
        if (*tz == '/' || !strchr(tz, '/')) return NULL;
        for (const char *p = tz; *p; p++)
            if (*p == ',' || (*p >= '0' && *p <= '9' && p == tz)) return NULL;
        return grym_dupliquer(tz);
    }
    char lien[1024];
    const ssize_t n = readlink("/etc/localtime", lien, sizeof lien - 1);
    if (n <= 0) return NULL;
    lien[n] = 0;
    const char *z = strstr(lien, "zoneinfo/");
    return z && z[9] ? grym_dupliquer(z + 9) : NULL;
#endif
}
