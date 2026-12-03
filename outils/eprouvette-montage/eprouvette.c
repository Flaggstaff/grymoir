/* GrymoiR : l'éprouvette du montage (chantier 9, étape H1 ; docs/conceptions/9-hyperclap.md, § 6).
 *
 * Un programme C seul, hors du langage : il lit un « .clap » version 1 (Le Clap 1.0), place ses plans comme Le Clap
 * (disposer()), les confie à GES (GStreamer Editing Services) et rend le film en MP4. Il répond aux critères fixés avant
 * de le lancer : un vrai montage rendu sans plan manquant, deux pistes vidéo lues sans image sautée, un export plus
 * rapide que le film, l'encodeur NVIDIA employé ou absent.
 *
 *   eprouvette montage.clap dossier-des-medias [sortie.mp4] [--encodeur NOM] [--lecture] [--plan] [--hauteur N]
 *
 * Sans sortie, il vérifie seulement : chaque média trouvé dans le dossier, chaque plan placé. --plan montre la place de
 * chaque plan, en secondes et en images. --lecture joue le montage à sa vitesse, sans fenêtre, et compte les images
 * sautées. --encodeur force un encodeur H.264 (nvh264enc, x264enc…) ; sinon le premier présent, NVIDIA d'abord.
 *
 * Ce qui n'est pas rendu (une éprouvette mesure le moteur, pas la fidélité) est listé à la fin : les filtres, les
 * transitions autres qu'un fondu, la vitesse, les animations, le zoom, l'écran partagé, le fond vert.
 */
#include "../../src/json.h"

#include <ges/ges.h>
#include <gst/pbutils/encoding-profile.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------- le montage lu ---------- */

typedef struct {
    const char *id, *nom, *genre;   /* genre : video, image, audio (version 1) */
    char *uri;                      /* NULL : introuvable */
} Media;

typedef struct {
    const Json *j;
    char piste;          /* v, w, t, m, x */
    const Media *media;  /* NULL : carton, titre, ou média introuvable */
    double debut, duree, entree;
    int manquant;
} Plan;

static Media *medias;
static size_t nb_medias;
static Plan *plans;
static size_t nb_plans;
static int cadence = 30;
static int manquants = 0;

static double nombre(const Json *o, const char *cle, double defaut) {
    const Json *x = o ? json_champ(o, cle) : NULL;
    return x && x->type == JSON_NOMBRE ? x->nombre : defaut;
}
static int vrai(const Json *o, const char *cle) {
    const Json *x = o ? json_champ(o, cle) : NULL;
    return x && x->type == JSON_BOOLEEN && x->vrai;
}
static const char *texte(const Json *o, const char *cle) {
    const Json *x = o ? json_champ(o, cle) : NULL;
    return x ? json_texte(x) : NULL;
}

static const Media *media_de(const char *id) {
    for (size_t k = 0; id && k < nb_medias; k++)
        if (strcmp(medias[k].id, id) == 0) return &medias[k];
    return NULL;
}

/* Le Clap : estVideo(c), vit(c), longueur(c) */
static int est_video(const Json *c) {
    const char *t = texte(c, "type");
    const Media *m = media_de(texte(c, "mid"));
    return t && strcmp(t, "media") == 0 && m && strcmp(m->genre, "video") == 0;
}
static double vitesse(const Json *c) { return est_video(c) ? nombre(c, "vitesse", 1) : 1; }
static double longueur(const Json *c) {
    if (est_video(c)) return fmax(0.05, (nombre(c, "out", 0) - nombre(c, "in", 0)) / vitesse(c));
    return nombre(c, "dur", 0);
}

/* Le Clap : disposer(). La piste V1 aimantée, puis les plans liés à elle ; les autres gardent leur début. */
static void disposer(const Json *projet) {
    const Json *v = json_champ(projet, "v");
    double t = 0, *debuts = NULL;
    size_t nv = v && v->type == JSON_TABLEAU ? v->nb : 0;
    debuts = calloc(nv ? nv : 1, sizeof *debuts);
    for (size_t i = 0; i < nv; i++) {
        const Json *c = v->elements[i];
        const double L = longueur(c), dc = nombre(c, "decal", 0);
        const double tr = i > 0 && dc <= 0 ? fmax(0, fmin(fmin(nombre(c, "trans", 0), L / 2), longueur(v->elements[i - 1]) / 2)) : 0;
        double d = t - tr + dc;
        d = i > 0 ? fmax(d, debuts[i - 1] + 0.1) : fmax(0, d);
        debuts[i] = d;
        t = fmax(t, d + L);
        Plan *p = &plans[nb_plans++];
        p->j = c; p->piste = 'v'; p->debut = d; p->duree = L; p->entree = nombre(c, "in", 0);
    }
    static const char AUTRES[] = "wtmx";
    for (const char *q = AUTRES; *q; q++) {
        const char cle[2] = { *q, 0 };
        const Json *l = json_champ(projet, cle);
        for (size_t i = 0; l && l->type == JSON_TABLEAU && i < l->nb; i++) {
            const Json *c = l->elements[i];
            double debut = nombre(c, "debut", 0);
            const Json *lien = json_champ(c, "lien");
            const char *vers = texte(lien, "id");
            for (size_t k = 0; vers && k < nv; k++)   /* lié à un plan de V1 : il le suit (un lien perdu ne compte pas) */
                if (texte(v->elements[k], "id") && strcmp(texte(v->elements[k], "id"), vers) == 0)
                    debut = fmax(0, debuts[k] + nombre(lien, "dec", 0));
            Plan *p = &plans[nb_plans++];
            p->j = c; p->piste = *q; p->debut = debut; p->entree = nombre(c, "in", 0);
            p->duree = *q == 't' ? nombre(c, "dur", 0) : *q == 'w' ? longueur(c) : nombre(c, "out", 0) - nombre(c, "in", 0);
        }
    }
    free(debuts);
}

/* ---------- les médias, trouvés dans le dossier ---------- */

static char *trouver(const char *dossier, const char *nom) {
    char *chemin = g_build_filename(dossier, nom, NULL);
    char *uri = NULL;
    if (g_file_test(chemin, G_FILE_TEST_IS_REGULAR)) uri = gst_filename_to_uri(chemin, NULL);
    g_free(chemin);
    return uri;
}

/* ---------- GES ---------- */

static GstClockTime en_temps(double secondes) {   /* à l'image la plus proche, à la cadence du projet */
    const double images = floor(secondes * cadence + 0.5);
    return images <= 0 ? 0 : gst_util_uint64_scale((guint64)images, GST_SECOND, (guint64)cadence);
}

static guint32 couleur(const char *hex, guint32 defaut) {   /* « #231C3A » → 0xFF231C3A (ARGB) */
    if (!hex || hex[0] != '#' || strlen(hex) != 7) return defaut;
    return 0xFF000000u | (guint32)strtoul(hex + 1, NULL, 16);
}

static int non_rendus[16];
static const char *const NON_RENDUS[] = { "vitesse différente de 1", "filtre ou retouche (fx)", "transformation (tf)",
    "zoom ciblé (zp)", "incrustation, fond vert ou écran partagé (ck)", "effets du son (afx)", "animation de titre",
    "ouverture ou fermeture au noir", "fondu du son", "transition autre qu'un fondu", "zoom lent d'une image",
    "images clés (kf)", "motif d'un carton" };
static void noter(int k) { non_rendus[k]++; }

static GESClip *titre(GESLayer *couche, const char *texte_titre, const char *sous, guint32 fond, guint32 encre,
                      GstClockTime debut, GstClockTime duree, int plein) {
    GESClip *c = GES_CLIP(ges_title_clip_new());
    char *ecrit = sous && *sous ? g_strdup_printf("%s\n%s", texte_titre ? texte_titre : "", sous) : g_strdup(texte_titre ? texte_titre : "");
    ges_timeline_element_set_start(GES_TIMELINE_ELEMENT(c), debut);
    ges_timeline_element_set_duration(GES_TIMELINE_ELEMENT(c), duree);
    if (!ges_layer_add_clip(couche, c)) { g_free(ecrit); return NULL; }
    ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(c), "text", ecrit, "color", encre,
                                              "font-desc", "Sans Bold 48", NULL);
    /* un carton couvre l'image ; un titre se pose dessus, sans fond */
    ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(c), "background", plein ? fond : 0x00000000u, NULL);
    g_free(ecrit);
    return c;
}

static int largeur_film, hauteur_film;

static GESClip *plan_media(GESLayer *couche, const Plan *p, double volume_piste, int muet_piste, GstClockTime debut, GstClockTime duree) {
    GError *e = NULL;
    GESUriClipAsset *a = ges_uri_clip_asset_request_sync(p->media->uri, &e);
    if (!a) {
        fprintf(stderr, "  %s : illisible par GStreamer (%s)\n", p->media->nom, e ? e->message : "?");
        g_clear_error(&e);
        return NULL;
    }
    /* sur une piste son, un plan d'une vidéo n'en prend que le son */
    const GESTrackType pistes = p->piste == 'm' || p->piste == 'x' ? GES_TRACK_TYPE_AUDIO : GES_TRACK_TYPE_UNKNOWN;
    GESClip *c = ges_layer_add_asset(couche, GES_ASSET(a), debut, ges_uri_clip_asset_is_image(a) ? 0 : en_temps(p->entree), duree,
                                     pistes);
    gst_object_unref(a);
    if (!c) return NULL;
    const double vol = (vrai(p->j, "muet") || muet_piste) ? 0 : nombre(p->j, "vol", 1) * volume_piste;
    ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(c), "volume", vol, NULL);   /* sans son : ignoré */
    /* V2 en incrustation (Le Clap, dessinerImage) : un cadre de « echelle » fois l'image, centré en (px, py) */
    const double k = nombre(p->j, "echelle", 1);
    if (p->piste == 'w' && k < 0.999 && k > 0) {
        const int w = (int)lround(largeur_film * k), h = (int)lround(hauteur_film * k);
        ges_timeline_element_set_child_properties(GES_TIMELINE_ELEMENT(c),
            "posx", (int)lround(largeur_film * nombre(p->j, "px", 0.5) - w / 2.0),
            "posy", (int)lround(hauteur_film * nombre(p->j, "py", 0.5) - h / 2.0), "width", w, "height", h, NULL);
    }
    return c;
}

static void relever_non_rendus(const Plan *p) {
    const Json *c = p->j;
    if (fabs(nombre(c, "vitesse", 1) - 1) > 1e-9 && est_video(c)) noter(0);
    if (json_champ(c, "fx")) {
        const Json *fx = json_champ(c, "fx");
        for (size_t k = 0; k < fx->nb; k++)
            if ((fx->elements[k]->type == JSON_NOMBRE && fx->elements[k]->nombre != 0)
                || (fx->elements[k]->type == JSON_TEXTE && strcmp(fx->elements[k]->texte, "aucun") != 0)) { noter(1); break; }
    }
    if (json_champ(c, "tf")) noter(2);
    if (vrai(json_champ(c, "zp"), "on")) noter(3);
    if (vrai(json_champ(c, "ck"), "on")) noter(4);
    if (json_champ(c, "afx")) noter(5);
    if (texte(c, "animIn") || texte(c, "animOut")) noter(6);
    if (nombre(c, "nIn", 0) > 0 || nombre(c, "nOut", 0) > 0) noter(7);
    if (nombre(c, "fIn", 0) > 0 || nombre(c, "fOut", 0) > 0) noter(8);
    if (texte(c, "transType") && strcmp(texte(c, "transType"), "fondu") != 0 && nombre(c, "trans", 0) > 0) noter(9);
    if (vrai(c, "zoom")) noter(10);
    if (json_champ(c, "kf")) noter(11);
    if (texte(json_champ(c, "carton"), "motif") && strcmp(texte(json_champ(c, "carton"), "motif"), "uni") != 0) noter(12);
}

/* ---------- le rendu, la lecture ---------- */

static GMainLoop *boucle;
static GESPipeline *tuyau;
static GstClockTime duree_film;
static int erreur_rendu = 0;
static guint64 sautees = 0;
static gint64 depart_us;

static gboolean bus(GstBus *b, GstMessage *m, gpointer donnees) {
    (void)b; (void)donnees;
    switch (GST_MESSAGE_TYPE(m)) {
    case GST_MESSAGE_EOS: g_main_loop_quit(boucle); break;
    case GST_MESSAGE_ERROR: {
        GError *e = NULL;
        char *detail = NULL;
        gst_message_parse_error(m, &e, &detail);
        fprintf(stderr, "Erreur de GStreamer : %s\n%s\n", e ? e->message : "?", detail ? detail : "");
        g_clear_error(&e);
        g_free(detail);
        erreur_rendu = 1;
        g_main_loop_quit(boucle);
        break;
    }
    case GST_MESSAGE_QOS: {   /* une image jetée parce qu'elle arrivait trop tard */
        GstFormat f;
        guint64 traitees = 0, jetees = 0;
        gst_message_parse_qos_stats(m, &f, &traitees, &jetees);
        if (f == GST_FORMAT_BUFFERS && jetees > sautees) sautees = jetees;
        break;
    }
    default: break;
    }
    return TRUE;
}

static gboolean avancement(gpointer donnees) {
    (void)donnees;
    gint64 pos = 0;
    if (gst_element_query_position(GST_ELEMENT(tuyau), GST_FORMAT_TIME, &pos) && duree_film > 0) {
        const double ecoule = (g_get_monotonic_time() - depart_us) / 1e6;
        fprintf(stderr, "\r  %5.1f %%  %6.1f s du film en %6.1f s", 100.0 * (double)pos / (double)duree_film, pos / 1e9, ecoule);
    }
    return G_SOURCE_CONTINUE;
}

static const char *encodeur_present(const char *voulu) {
    static const char *const ORDRE[] = { "nvh264enc", "nvautogpuh264enc", "x264enc", "openh264enc", "avenc_h264_omx", NULL };
    if (voulu) {
        GstElementFactory *f = gst_element_factory_find(voulu);
        if (f) { gst_object_unref(f); return voulu; }
        return NULL;
    }
    for (int k = 0; ORDRE[k]; k++) {
        GstElementFactory *f = gst_element_factory_find(ORDRE[k]);
        if (f) { gst_object_unref(f); return ORDRE[k]; }
    }
    return NULL;
}

static int usage(void) {
    fprintf(stderr, "Usage : eprouvette montage.clap dossier-des-medias [sortie.mp4] [--encodeur NOM] [--lecture] [--plan] [--hauteur N]\n");
    return 2;
}

int main(int argc, char **argv) {
    const char *clap = NULL, *dossier = NULL, *sortie = NULL, *voulu = NULL;
    int lecture = 0, montrer = 0, hauteur = 1080;
    for (int k = 1; k < argc; k++) {
        if (strcmp(argv[k], "--encodeur") == 0 && k + 1 < argc) voulu = argv[++k];
        else if (strcmp(argv[k], "--hauteur") == 0 && k + 1 < argc) hauteur = atoi(argv[++k]);
        else if (strcmp(argv[k], "--lecture") == 0) lecture = 1;
        else if (strcmp(argv[k], "--plan") == 0) montrer = 1;
        else if (argv[k][0] == '-') return usage();
        else if (!clap) clap = argv[k];
        else if (!dossier) dossier = argv[k];
        else if (!sortie) sortie = argv[k];
        else return usage();
    }
    if (!clap || !dossier || hauteur < 120 || hauteur > 4320) return usage();
    gst_init(&argc, &argv);
    if (!ges_init()) { fprintf(stderr, "GES ne s'initialise pas.\n"); return 1; }

    /* le fichier */
    char *contenu = NULL;
    gsize taille = 0;
    if (!g_file_get_contents(clap, &contenu, &taille, NULL)) { fprintf(stderr, "Je ne lis pas « %s ».\n", clap); return 1; }
    char *mal = NULL;
    Json *doc = json_lire(contenu, taille, &mal);
    if (!doc) { fprintf(stderr, "« %s » n'est pas du JSON : %s\n", clap, mal ? mal : ""); return 1; }
    if (!texte(doc, "app") || strcmp(texte(doc, "app"), "le-clap") != 0) { fprintf(stderr, "« %s » n'est pas un montage de Le Clap.\n", clap); return 1; }
    if ((long)nombre(doc, "version", 0) != 1) {
        fprintf(stderr, "Ce montage est en version %ld : l'éprouvette ne lit que la version 1.\n", (long)nombre(doc, "version", 0));
        return 1;
    }
    const Json *projet = json_champ(doc, "projet");
    if (!projet) { fprintf(stderr, "Ce montage n'a pas de projet.\n"); return 1; }
    cadence = (int)nombre(projet, "fps", 30);
    if (cadence < 1 || cadence > 240) cadence = 30;
    const int vertical = texte(projet, "format") && strcmp(texte(projet, "format"), "9:16") == 0;
    const int largeur = vertical ? (hauteur * 9 / 16) & ~1 : (hauteur * 16 / 9) & ~1;
    const int haut = vertical ? hauteur * 16 / 9 & ~1 : hauteur;
    largeur_film = largeur;
    hauteur_film = haut;

    /* les médias */
    const Json *lm = json_champ(projet, "medias");
    nb_medias = lm && lm->type == JSON_TABLEAU ? lm->nb : 0;
    medias = calloc(nb_medias ? nb_medias : 1, sizeof *medias);
    for (size_t k = 0; k < nb_medias; k++) {
        medias[k].id = texte(lm->elements[k], "id") ? texte(lm->elements[k], "id") : "";
        medias[k].nom = texte(lm->elements[k], "nom") ? texte(lm->elements[k], "nom") : "";
        medias[k].genre = texte(lm->elements[k], "kind") ? texte(lm->elements[k], "kind") : "";
        medias[k].uri = trouver(dossier, medias[k].nom);
    }
    size_t total = 0;
    static const char TOUTES[] = "vwtmx";
    for (const char *q = TOUTES; *q; q++) {
        const char cle[2] = { *q, 0 };
        const Json *l = json_champ(projet, cle);
        if (l && l->type == JSON_TABLEAU) total += l->nb;
    }
    plans = calloc(total ? total : 1, sizeof *plans);
    disposer(projet);

    /* chaque plan d'un média : son fichier trouvé ? */
    for (size_t k = 0; k < nb_plans; k++) {
        Plan *p = &plans[k];
        const char *mid = texte(p->j, "mid");
        if (!mid) continue;
        const Media *m = media_de(mid);
        if (m && m->uri) { p->media = m; continue; }
        p->manquant = 1;
        manquants++;
        fprintf(stderr, "Plan manquant : %s (piste %c), média « %s » introuvable dans « %s ».\n",
                texte(p->j, "id") ? texte(p->j, "id") : "?", p->piste, m ? m->nom : mid, dossier);
    }
    double fin = 0;
    for (size_t k = 0; k < nb_plans; k++) fin = fmax(fin, plans[k].debut + plans[k].duree);
    printf("Montage « %s » : %zu plans, %zu médias, %d images par seconde, %dx%d, %.2f s.\n",
           texte(projet, "nom") ? texte(projet, "nom") : "", nb_plans, nb_medias, cadence, largeur, haut, fin);
    if (montrer)
        for (size_t k = 0; k < nb_plans; k++)
            printf("  %c %-8s début %9.3f s (image %6ld), durée %8.3f s%s\n", plans[k].piste,
                   texte(plans[k].j, "id") ? texte(plans[k].j, "id") : "?", plans[k].debut, (long)floor(plans[k].debut * cadence + 0.5),
                   plans[k].duree, plans[k].manquant ? "  MANQUANT" : "");

    /* la ligne de temps de GES : les titres au-dessus, puis V2, V1, les sons */
    GESTimeline *tl = ges_timeline_new();
    GESTrack *video = GES_TRACK(ges_video_track_new()), *audio = GES_TRACK(ges_audio_track_new());
    GstCaps *contrainte = gst_caps_new_simple("video/x-raw", "width", G_TYPE_INT, largeur, "height", G_TYPE_INT, haut,
                                              "framerate", GST_TYPE_FRACTION, cadence, 1, NULL);
    ges_track_set_restriction_caps(video, contrainte);
    gst_caps_unref(contrainte);
    ges_timeline_add_track(tl, video);
    ges_timeline_add_track(tl, audio);
    GESLayer *c_titres = ges_timeline_append_layer(tl), *c_v2 = ges_timeline_append_layer(tl),
             *c_v1 = ges_timeline_append_layer(tl), *c_m = ges_timeline_append_layer(tl), *c_x = ges_timeline_append_layer(tl);
    ges_layer_set_auto_transition(c_v1, TRUE);   /* deux plans de V1 qui se chevauchent : un fondu */
    const Json *pistes = json_champ(projet, "pistes");
    int refuses = 0;
    for (size_t k = 0; k < nb_plans; k++) {
        const Plan *p = &plans[k];
        if (p->manquant) continue;
        const char cle[2] = { p->piste, 0 };
        const Json *reglage = json_champ(pistes, cle);
        const double vol_piste = nombre(reglage, "vol", 1);
        const int muet_piste = vrai(reglage, "muet");
        const GstClockTime debut = en_temps(p->debut), duree = en_temps(p->duree);
        if (duree == 0) continue;
        GESLayer *couche = p->piste == 't' ? c_titres : p->piste == 'w' ? c_v2 : p->piste == 'v' ? c_v1 : p->piste == 'm' ? c_m : c_x;
        GESClip *c = NULL;
        relever_non_rendus(p);
        if (p->media) c = plan_media(couche, p, vol_piste, muet_piste, debut, duree);
        else if (p->piste == 't')
            c = titre(couche, texte(p->j, "texte"), texte(p->j, "sous"), 0, couleur(texte(p->j, "encre"), 0xFFFFFFFFu), debut, duree, 0);
        else if (json_champ(p->j, "carton")) {
            const Json *ct = json_champ(p->j, "carton");
            c = titre(couche, texte(ct, "texte"), texte(ct, "sous"), couleur(texte(ct, "fond"), 0xFF000000u),
                      couleur(texte(ct, "encre"), 0xFFFFFFFFu), debut, duree, 1);
        }
        if (!c) {
            refuses++;
            fprintf(stderr, "GES refuse le plan %s (piste %c, à %.3f s) : il en chevauche trop d'autres sur sa piste ?\n",
                    texte(p->j, "id") ? texte(p->j, "id") : "?", p->piste, p->debut);
        }
    }
    ges_timeline_commit_sync(tl);
    duree_film = ges_timeline_get_duration(tl);

    int code = manquants || refuses ? 1 : 0;
    printf("Placés dans GES : %zu plans sur %zu (%d manquant(s), %d refusé(s)).\n", nb_plans - (size_t)manquants - (size_t)refuses,
           nb_plans, manquants, refuses);
    for (int k = 0; k < (int)(sizeof NON_RENDUS / sizeof *NON_RENDUS); k++)
        if (non_rendus[k]) printf("  Pas rendu : %s (%d plan(s)).\n", NON_RENDUS[k], non_rendus[k]);

    if (sortie || lecture) {
        tuyau = ges_pipeline_new();
        ges_pipeline_set_timeline(tuyau, tl);
        if (sortie) {
            const char *enc = encodeur_present(voulu);
            if (!enc) { fprintf(stderr, "Aucun encodeur H.264 %s.\n", voulu ? "de ce nom" : "présent"); return 1; }
            printf("Encodeur : %s%s.\n", enc, strncmp(enc, "nv", 2) == 0 ? " (NVIDIA)" : "");
            GstEncodingContainerProfile *mp4 = gst_encoding_container_profile_new("mp4", NULL, gst_caps_from_string("video/quicktime,variant=iso"), NULL);
            GstEncodingVideoProfile *v = gst_encoding_video_profile_new(gst_caps_from_string("video/x-h264"), NULL, NULL, 0);
            gst_encoding_profile_set_preset_name(GST_ENCODING_PROFILE(v), enc);
            gst_encoding_container_profile_add_profile(mp4, GST_ENCODING_PROFILE(v));
            gst_encoding_container_profile_add_profile(mp4, GST_ENCODING_PROFILE(
                gst_encoding_audio_profile_new(gst_caps_from_string("audio/mpeg,mpegversion=4"), NULL, NULL, 0)));
            char *absolu = g_canonicalize_filename(sortie, NULL);
            char *uri = gst_filename_to_uri(absolu, NULL);
            if (!ges_pipeline_set_render_settings(tuyau, uri, GST_ENCODING_PROFILE(mp4))
                || !ges_pipeline_set_mode(tuyau, GES_PIPELINE_MODE_RENDER)) {
                fprintf(stderr, "Le rendu en MP4 ne se prépare pas.\n");
                return 1;
            }
            g_free(uri);
            g_free(absolu);
        } else {   /* la lecture à sa vitesse, sans fenêtre : les images jetées en retard se comptent */
            GstElement *vs = gst_element_factory_make("fakesink", NULL), *as = gst_element_factory_make("fakesink", NULL);
            g_object_set(vs, "sync", TRUE, "qos", TRUE, NULL);
            g_object_set(as, "sync", TRUE, NULL);
            ges_pipeline_preview_set_video_sink(tuyau, vs);
            ges_pipeline_preview_set_audio_sink(tuyau, as);
            ges_pipeline_set_mode(tuyau, GES_PIPELINE_MODE_PREVIEW);
        }
        boucle = g_main_loop_new(NULL, FALSE);
        GstBus *b = gst_pipeline_get_bus(GST_PIPELINE(tuyau));
        gst_bus_add_watch(b, bus, NULL);
        gst_object_unref(b);
        g_timeout_add(1000, avancement, NULL);
        depart_us = g_get_monotonic_time();
        gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_PLAYING);
        g_main_loop_run(boucle);
        const double ecoule = (g_get_monotonic_time() - depart_us) / 1e6;
        gst_element_set_state(GST_ELEMENT(tuyau), GST_STATE_NULL);
        fprintf(stderr, "\n");
        if (erreur_rendu) code = 1;
        else if (sortie)
            printf("Rendu : %.2f s de film en %.2f s, %.2f fois %s que le film.\n", duree_film / 1e9, ecoule,
                   ecoule > 0 ? (duree_film / 1e9) / ecoule : 0, ecoule <= duree_film / 1e9 ? "plus vite" : "moins vite");
        else
            printf("Lecture : %.2f s de film en %.2f s, %llu image(s) sautée(s).\n", duree_film / 1e9, ecoule, (unsigned long long)sautees);
        if (sortie && !erreur_rendu && ecoule > duree_film / 1e9) code = code ? code : 3;
        if (lecture && sautees) code = code ? code : 4;
        gst_object_unref(tuyau);
        g_main_loop_unref(boucle);
    } else
        gst_object_unref(tl);
    for (size_t k = 0; k < nb_medias; k++) g_free(medias[k].uri);
    free(medias);
    free(plans);
    json_liberer(doc);
    g_free(contenu);
    return code;
}
