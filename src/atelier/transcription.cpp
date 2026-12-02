#include "transcription.h"
#include "video_son.h"
#include <QBuffer>
#include <QTimer>
#include <cmath>
#include <algorithm>

#include <QAudioBuffer>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QList>
#include <QPair>
#include <QAudioDecoder>
#include <QAudioFormat>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QMutex>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QThread>
#include <QUrl>
#include <QtEndian>
#include <cstdio>
#include <cstring>

#include "whisper.h"

extern "C" {
#include "json.h"
#include "texte.h"
}

static const char *const NOM_MODELE = "ggml-large-v3-turbo-q5_0.bin";

QString modele_de_transcription() {
    // GRYMOIR_MODELE_TRANSCRIPTION : un autre modèle, pour un essai, sans rien reconstruire
    const QString impose = qEnvironmentVariable("GRYMOIR_MODELE_TRANSCRIPTION");
    if (!impose.isEmpty()) return QFileInfo(impose).isFile() ? QFileInfo(impose).absoluteFilePath() : QString();
    const QString app = QCoreApplication::applicationDirPath();
    QStringList candidats = {app + "/../Resources/modeles/" + NOM_MODELE, app + "/modeles/" + NOM_MODELE,
                             app + "/../share/grymoir/modeles/" + NOM_MODELE};
#ifdef Q_OS_MACOS
    candidats << QDir::homePath() + "/Library/Application Support/GrymoiR/modeles/" + NOM_MODELE;
#endif
    const QString donnees = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    candidats << donnees + "/GrymoiR/modeles/" + NOM_MODELE;
    for (const QString &c : candidats)
        if (QFileInfo(c).isFile()) return QFileInfo(c).absoluteFilePath();
    return QString();
}

// Ramène des échantillons à 16 kHz par interpolation linéaire (la parole n'en souffre pas pour Whisper).
static void reechantillonner(const std::vector<float> &e, int frequence, std::vector<float> *pcm) {
    pcm->clear();
    if (frequence == 16000) { *pcm = e; return; }
    const double pas = frequence / 16000.0;
    const size_t n = (size_t)(e.size() / pas);
    pcm->reserve(n);
    for (size_t i = 0; i < n; i++) {
        const double x = i * pas;
        const size_t a = (size_t)x;
        const double f = x - a;
        const float u = e[a], v = a + 1 < e.size() ? e[a + 1] : e[a];
        pcm->push_back((float)(u + (v - u) * f));
    }
}

bool wav_en_16k(const QByteArray &o, std::vector<float> *pcm) {
    if (o.size() < 44 || std::memcmp(o.constData(), "RIFF", 4) != 0 || std::memcmp(o.constData() + 8, "WAVE", 4) != 0) return false;
    const auto *d = reinterpret_cast<const uchar *>(o.constData());
    int format = 0, canaux = 0, frequence = 0, bits = 0;
    const uchar *donnees = nullptr;
    qsizetype taille = 0;
    for (qsizetype p = 12; p + 8 <= o.size();) {   // les morceaux : « fmt », puis « data »
        const quint32 t = qFromLittleEndian<quint32>(d + p + 4);
        if (std::memcmp(d + p, "fmt ", 4) == 0 && t >= 16 && p + 8 + 16 <= o.size()) {
            format = qFromLittleEndian<quint16>(d + p + 8);
            canaux = qFromLittleEndian<quint16>(d + p + 10);
            frequence = (int)qFromLittleEndian<quint32>(d + p + 12);
            bits = qFromLittleEndian<quint16>(d + p + 22);
            if (format == 0xFFFE && t >= 40) format = qFromLittleEndian<quint16>(d + p + 32);   // WAVE_FORMAT_EXTENSIBLE
        } else if (std::memcmp(d + p, "data", 4) == 0) {
            donnees = d + p + 8;
            taille = qMin<qsizetype>(t, o.size() - p - 8);
            break;
        }
        p += 8 + t + (t & 1);
    }
    if (!donnees || canaux < 1 || frequence < 8000 || !((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32))
                                                       || (format == 3 && bits == 32)))
        return false;
    const int octets = bits / 8;
    const qsizetype trames = taille / (octets * canaux);
    std::vector<float> mono((size_t)trames);
    for (qsizetype i = 0; i < trames; i++) {
        float somme = 0;
        for (int c = 0; c < canaux; c++) {
            const uchar *s = donnees + (i * canaux + c) * octets;
            float x;
            if (format == 3) { float f; std::memcpy(&f, s, 4); x = f; }
            else if (bits == 8) x = (s[0] - 128) / 128.0f;
            else if (bits == 16) x = qFromLittleEndian<qint16>(s) / 32768.0f;
            else if (bits == 24) x = ((qint32)((s[0] << 8) | (s[1] << 16) | (s[2] << 24)) >> 8) / 8388608.0f;
            else x = qFromLittleEndian<qint32>(s) / 2147483648.0f;
            somme += x;
        }
        mono[(size_t)i] = somme / canaux;
    }
    reechantillonner(mono, frequence, pcm);
    return true;
}

// L'extension d'un son, d'après ses premiers octets : le décodeur de macOS (AVFoundation) ne lit un fichier que s'il porte
// la bonne ; sans elle, « Could not load media source's tracks » (24 octobre 2026)
QString extension_de_son(const QByteArray &o) {
    if (o.size() >= 12 && o.mid(4, 4) == "ftyp") return "m4a";
    if (o.startsWith("RIFF") && o.mid(8, 4) == "WAVE") return "wav";
    if (o.startsWith("OggS")) return "ogg";
    if (o.startsWith("fLaC")) return "flac";
    if (o.startsWith("\x1A\x45\xDF\xA3")) return "webm";
    // l'AAC en ADTS avant le MP3 : sa synchronisation commence pareil, sa couche (deux bits) est nulle (3.71)
    if (o.size() >= 2 && (uchar)o[0] == 0xFF && ((uchar)o[1] & 0xF6) == 0xF0) return "aac";
    if (o.startsWith("ID3") || (o.size() >= 2 && (uchar)o[0] == 0xFF && ((uchar)o[1] & 0xE0) == 0xE0)) return "mp3";
    return "son";
}

bool decoder_en_16k(const QByteArray &octets, std::vector<float> *pcm, QString *erreur, const std::function<bool(double)> &avance) {
    // une vidéo (3.71) : sa piste son seule, sans les images. Le moteur GStreamer de Qt 6.4.2 tombe quand on lui donne un
    // MP4 qui porte des images (erreur de segmentation, 2 décembre 2026) ; les autres moteurs n'ont pas à les décoder.
    if (conteneur_iso(octets.left(16))) {
        QBuffer b;
        b.setData(octets);
        b.open(QIODevice::ReadOnly);
        if (porte_des_images(&b)) {
            const QByteArray piste = piste_son(&b, erreur);
            return !piste.isEmpty() && decoder_en_16k(piste, pcm, erreur, avance);
        }
    }
    // le décodeur lit un fichier, qui porte l'extension de son format
    QTemporaryFile f(QDir::tempPath() + "/grymoir-son-XXXXXX." + extension_de_son(octets));
    if (!f.open() || f.write(octets) != octets.size()) { *erreur = "Le son ne peut pas être préparé."; return false; }
    f.flush();
    QAudioDecoder d;
    QAudioFormat format;
    format.setSampleRate(16000);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Float);
    d.setAudioFormat(format);
    d.setSource(QUrl::fromLocalFile(QFileInfo(f.fileName()).absoluteFilePath()));
    pcm->clear();
    QEventLoop boucle;
    bool rate = false;
    // annulé (atelier 1.30) : le décodeur n'est pas arrêté en route, il finit seul et ses morceaux sont lus pour rien.
    // Arrêter un QAudioDecoder qui décode encore : soupçonné de la chute de test_atelier sous macOS (moteur FFmpeg de
    // Qt, 2 décembre 2026, non prouvé) ; on s'en passe.
    bool annule = false;
    QObject::connect(&d, &QAudioDecoder::bufferReady, &boucle, [&] {
        const QAudioBuffer b = d.read();
        if (annule) return;
        if (b.format().sampleFormat() != QAudioFormat::Float || b.format().channelCount() != 1 || b.format().sampleRate() != 16000) {
            rate = true;   // le décodeur n'a pas converti : on ne devine pas
            boucle.quit();
            return;
        }
        const float *p = b.constData<float>();
        pcm->insert(pcm->end(), p, p + b.frameCount());
        if (avance && !avance(pcm->size() / 16000.0)) {
            *erreur = "Annulé.";
            annule = true;
            pcm->clear();
        }
    });
    QObject::connect(&d, &QAudioDecoder::finished, &boucle, &QEventLoop::quit);
    QObject::connect(&d, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &boucle, [&](QAudioDecoder::Error) {
        *erreur = "Ce son ne se décode pas : " + d.errorString();
        rate = true;
        boucle.quit();
    });
    // un décodeur qui ne dit plus rien, ni morceau, ni fin, ni erreur (le moteur FFmpeg de Qt 6.4.2, devant un fichier
    // tronqué, 2 décembre 2026) : trente secondes de silence, et il échoue au lieu de tenir l'application
    QTimer veille;
    veille.setSingleShot(true);
    veille.setInterval(30000);
    QObject::connect(&veille, &QTimer::timeout, &boucle, [&] {
        *erreur = "Le décodeur ne répond plus : le son est peut-être abîmé.";
        rate = true;
        boucle.quit();
    });
    QObject::connect(&d, &QAudioDecoder::bufferReady, &veille, [&] { veille.start(); });
    veille.start();
    d.start();
    boucle.exec();
    if (annule) {
        pcm->clear();
        return false;
    }
    if (rate && erreur->isEmpty()) *erreur = "Ce son ne se convertit pas en 16 kHz mono.";
    return !rate && !pcm->empty();
}

QString nettoyer_transcription(const QString &texte) {
    static const QRegularExpression regles[] = {
        QRegularExpression(R"(\[\s*Propos inaudibles\s*\])", QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(R"(\[\s*(Musique|Applaudissements|Rires|Silence|Bruit[^\]]*)\s*\])", QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(R"(\[?\s*Sous-titr(?:es|age)[^\]\n]*?(?:Amara\.org|Radio-Canada|ST.? ?501)[^\]\n]*\]?)",
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(R"(Merci d.avoir regard[ée] (cette vidéo|la vidéo)[^.\n]*\.?)", QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(R"((N.oubliez pas de )?(vous )?abonnez?-vous[^.\n]*\.?)", QRegularExpression::CaseInsensitiveOption)};
    QString t = texte;
    for (const auto &r : regles) t.remove(r);
    QStringList lignes;
    for (const QString &l : t.split('\n'))
        if (!l.trimmed().isEmpty()) lignes << l.trimmed();
    return lignes.join('\n');
}

// Le modèle gardé entre deux transcriptions. Il doit être libéré avant la fin du programme : sur Mac, Metal (la puce
// graphique, dont whisper.cpp se sert) vérifie en se fermant qu'aucune ressource n'est plus réservée, et arrête le
// programme sinon. qAddPostRoutine le libère à la fermeture de l'application, avant cet inventaire.
static QMutex verrou;
static whisper_context *ctx = nullptr;
static QString charge;

// À la fermeture de l'application, plus aucune transcription ne commence : un fil encore au travail (une dictée par
// segments, une zone en attente) rechargerait le modèle après sa libération, et Metal arrêterait le programme.
static bool fermeture = false;   // lu et écrit sous le verrou

void liberer_transcription() {
    QMutexLocker garde(&verrou);
    if (ctx) whisper_free(ctx);
    ctx = nullptr;
    charge.clear();
}

static void fermer_transcription() {
    { QMutexLocker garde(&verrou); fermeture = true; }
    liberer_transcription();
}

bool modele_charge() {
    QMutexLocker garde(&verrou);
    return ctx != nullptr;
}

static std::shared_ptr<Dictee> dictee_promise(const QByteArray &octets);

QString transcrire_son(const QByteArray &octets, const QString &modele, QString *erreur, const QString &amorce) {
    if (modele.isEmpty()) {
        *erreur = "Le modèle de transcription est introuvable (ggml-large-v3-turbo-q5_0.bin).";
        return QString();
    }
    // une dictée déjà transcrite par segments, pendant qu'on parlait (12 novembre 2026) : son texte, sans refaire la passe ;
    // avec une amorce, la passe complète, qui seule en tient compte
    if (amorce.isEmpty()) {
        if (const std::shared_ptr<Dictee> d = dictee_promise(octets)) {
            QString t;
            if (d->attendre(&t) && !QString(t).remove(QChar(MARQUE_TRANSCRIT)).trimmed().isEmpty()) return t;
        }
    }
    std::vector<float> pcm;
    if (!wav_en_16k(octets, &pcm) && !decoder_en_16k(octets, &pcm, erreur)) return QString();
    return transcrire_pcm(std::move(pcm), modele, erreur, false, amorce);
}

static bool charger_modele(const QString &modele, QString *erreur);
static whisper_full_params parametres(bool rapide, const QString &amorce, QByteArray *amorce8_garde);
static QString texte_des_segments();

QString transcrire_pcm(std::vector<float> pcm, const QString &modele, QString *erreur, bool rapide, const QString &amorce) {
    if (modele.isEmpty()) {
        *erreur = "Le modèle de transcription est introuvable (ggml-large-v3-turbo-q5_0.bin).";
        return QString();
    }
    // un enregistrement faible (micro peu sensible, casque) : ramené à un niveau que Whisper entend, au plus vingt fois plus
    // fort ; le son gardé dans la fiche ne change pas (24 octobre 2026)
    float crete = 0;
    for (const float x : pcm) crete = std::max(crete, std::fabs(x));
    if (crete > 0 && crete < 0.5f) {
        const float gain = std::min(0.9f / crete, 20.0f);
        for (float &x : pcm) x *= gain;
    }
    // le modèle, chargé une fois (environ un gigaoctet en mémoire), gardé pour les transcriptions suivantes
    QMutexLocker garde(&verrou);
    if (!charger_modele(modele, erreur)) return QString();
    // en direct (24 octobre 2026) : la recherche gloutonne, plus rapide ; le texte final reprend la recherche en faisceau
    QByteArray amorce8;
    whisper_full_params p = parametres(rapide, amorce, &amorce8);
    if (whisper_full(ctx, p, pcm.data(), (int)pcm.size()) != 0) {
        *erreur = "La transcription a échoué.";
        return QString();
    }
    return texte_des_segments();
}

// Le modèle, chargé une fois, sous le verrou ; faux et *erreur s'il ne se charge pas, ou si l'application se ferme.
static bool charger_modele(const QString &modele, QString *erreur) {
    if (fermeture) { *erreur = "L'application se ferme."; return false; }
    if (!ctx || charge != modele) {
        whisper_log_set([](enum ggml_log_level, const char *, void *) {}, nullptr);   // pas de journal dans une application
        if (ctx) whisper_free(ctx);
        whisper_context_params cp = whisper_context_default_params();
        ctx = whisper_init_from_file_with_params(modele.toUtf8().constData(), cp);
        charge = ctx ? modele : QString();
        static bool inscrit = false;   // une seule fois : libérer à la fermeture de l'application
        if (ctx && !inscrit && QCoreApplication::instance()) {
            qAddPostRoutine(fermer_transcription);
            inscrit = true;
        }
        if (!ctx) { *erreur = "Le modèle de transcription ne se charge pas : " + modele; return false; }
    }
    return true;
}

// Les réglages de Whisper, communs à la transcription d'un son et à ses segments (3.39). amorce8 garde le texte de
// l'amorce, que les réglages désignent : il doit vivre jusqu'à la fin de whisper_full.
static whisper_full_params parametres(bool rapide, const QString &amorce, QByteArray *amorce8_garde) {
    whisper_full_params p = whisper_full_default_params(rapide ? WHISPER_SAMPLING_GREEDY : WHISPER_SAMPLING_BEAM_SEARCH);
    // « en toute langue » (2.86) : l'amorce commence par U+001D ; Whisper reconnaît la langue parlée et l'écrit telle
    // quelle (« auto ») ; sinon, le français imposé, comme avant
    const bool toute_langue = amorce.startsWith(QChar(0x1d));
    const int clos = toute_langue ? amorce.indexOf(QChar(0x1e)) : -1;   // les langues attendues (3.42), avant U+001E
    p.language = toute_langue ? "auto" : "fr";
    p.translate = false;
    p.n_max_text_ctx = 0;   // « -mc 0 » : sans s'appuyer sur son propre texte, il ne s'y enferme pas
    p.n_threads = qMin(4, qMax(1, QThread::idealThreadCount()));
    p.print_progress = false;
    p.print_realtime = false;
    p.print_timestamps = false;
    p.print_special = false;
    // L'amorce (2.80) : le vocabulaire, donné comme texte précédent à chaque fenêtre de 30 secondes (carry_initial_prompt).
    // whisper.cpp (v1.9.5) ne met aucun texte précédent si n_max_text_ctx vaut 0 : il vaut ici la taille de l'amorce,
    // plus la marque qui la précède, si bien que le texte déjà transcrit n'y entre toujours pas (« -mc 0 » tenu).
    *amorce8_garde = (toute_langue ? amorce.mid(clos >= 0 ? clos + 1 : 1) : amorce).trimmed().toUtf8();
    const QByteArray &amorce8 = *amorce8_garde;
    if (!amorce8.isEmpty()) {
        std::vector<whisper_token> jetons(1024);
        int n = whisper_tokenize(ctx, amorce8.constData(), jetons.data(), (int)jetons.size());
        if (n < 0) n = -n;   // trop long : coupé par whisper.cpp à la moitié du contexte de texte
        if (n > 0) {
            p.initial_prompt = amorce8.constData();
            p.carry_initial_prompt = true;
            p.n_max_text_ctx = n + 1;
        }
    }
    return p;
}

// Le texte de la dernière passe, sous le verrou.
static QString texte_des_segments() {
    // le texte, mot par mot, avec ses doutes : un mot commence par un morceau précédé d'une espace ; sa probabilité est
    // celle de son morceau le moins sûr ; un passage entièrement inventé (« [Propos inaudibles] »…) est écarté
    const whisper_token fin = whisper_token_eot(ctx);
    QStringList passages;
    const int n = whisper_full_n_segments(ctx);
    for (int i = 0; i < n; i++) {
        if (nettoyer_transcription(QString::fromUtf8(whisper_full_get_segment_text(ctx, i))).trimmed().isEmpty()) continue;
        QString passage;
        QByteArray mot;   // en octets : un caractère accentué peut tenir sur deux morceaux
        float sur = 1;
        auto finir = [&] {
            if (mot.isEmpty()) return;
            QString m = QString::fromUtf8(mot);
            const qsizetype debut = m.startsWith(' ') ? 1 : 0;   // l'espace avant le mot reste hors du doute
            if (sur < 0.5f && !m.trimmed().isEmpty())
                m = m.left(debut) + QChar(DEBUT_DOUTE) + m.mid(debut) + QChar(FIN_DOUTE);
            passage += m;
            mot.clear();
            sur = 1;
        };
        for (int j = 0; j < whisper_full_n_tokens(ctx, i); j++) {
            const whisper_token_data d = whisper_full_get_token_data(ctx, i, j);
            if (d.id >= fin) continue;   // les jetons spéciaux (fin, horodatage…)
            const QByteArray t = whisper_full_get_token_text(ctx, i, j);
            if (t.startsWith(' ')) finir();
            mot += t;
            sur = qMin(sur, d.p);
        }
        finir();
        if (!passage.trimmed().isEmpty()) passages << passage.trimmed();
    }
    return passages.isEmpty() ? QString() : QString(QChar(MARQUE_TRANSCRIT)) + passages.join('\n');
}

// --- Les segments d'un son (3.39) ---

// Les morceaux d'un son, coupés aux pauses : [début, fin[ en échantillons. Les niveaux par trames de 20 ms ; une pause,
// 0,4 seconde au moins sous le seuil, tiré comme celui de la dictée : huit décibels au-dessus du bruit de fond (le 2e
// centile), dix au moins sous la voix (le 90e) ; sans quinze décibels entre les deux, aucune pause ne se reconnaît. Un
// morceau qui dépasse 28 secondes est coupé à la trame la plus calme de la seconde moitié de sa fenêtre. Chaque morceau est
// ramené à sa parole, avec 0,2 seconde de marge ; un morceau sans aucune trame au-dessus du seuil (du silence) est écarté. Un morceau de moins d'une seconde rejoint son voisin le plus proche : Whisper reconnaît mal
// la langue, et invente, sur un son trop court.
std::vector<std::pair<size_t, size_t>> morceaux_aux_pauses(const std::vector<float> &pcm) {
    const size_t trame = 320, nb = pcm.size() / trame + (pcm.size() % trame ? 1 : 0);
    std::vector<std::pair<size_t, size_t>> r;
    if (!nb) return r;
    std::vector<double> db(nb);
    for (size_t t = 0; t < nb; t++) {
        double e = 0;
        const size_t d = t * trame, f = std::min(pcm.size(), d + trame);
        for (size_t i = d; i < f; i++) e += (double)pcm[i] * pcm[i];
        e /= (double)(f - d);
        db[t] = e > 1e-10 ? 10 * std::log10(e) : -100;
    }
    std::vector<double> tri = db;
    std::sort(tri.begin(), tri.end());
    const double fond = tri[(size_t)(0.02 * (double)(nb - 1))], voix = tri[(size_t)(0.90 * (double)(nb - 1))];
    const bool contraste = nb >= 50 && voix - fond >= 15;
    const double seuil = contraste ? std::min(fond + 8, voix - 10) : -1000;
    const size_t pause = 20, maximum = 28 * 50, minimum = 50;   // en trames : 0,4 s, 28 s, 1 s
    // les coupes : au milieu de chaque pause assez longue
    std::vector<size_t> coupes{0};
    if (contraste) {
        size_t t = 0;
        while (t < nb) {
            if (db[t] >= seuil) { t++; continue; }
            size_t f = t;
            while (f < nb && db[f] < seuil) f++;
            if (f - t >= pause && t > 0 && f < nb) coupes.push_back((t + f) / 2);
            t = f;
        }
    }
    coupes.push_back(nb);
    // trop long : coupé à la trame la plus calme, en gardant une seconde de part et d'autre
    std::vector<size_t> c2{0};
    for (size_t k = 1; k < coupes.size(); k++) {
        size_t d = c2.back();
        const size_t f = coupes[k];
        while (f - d > maximum) {   // dans la seconde moitié de la fenêtre : des morceaux de 14 à 28 secondes
            size_t meilleure = d + maximum / 2;
            for (size_t t = d + maximum / 2; t < d + maximum && t < f; t++)
                if (db[t] < db[meilleure]) meilleure = t;
            c2.push_back(meilleure);
            d = meilleure;
        }
        c2.push_back(f);
    }
    // les morceaux, ramenés à leur parole, avec 0,2 seconde de marge ; le silence écarté
    std::vector<std::pair<size_t, size_t>> m;
    const size_t marge = 10;
    for (size_t k = 0; k + 1 < c2.size(); k++) {
        if (!contraste) { m.push_back({c2[k], c2[k + 1]}); continue; }
        size_t d = c2[k + 1], f = c2[k];
        for (size_t t = c2[k]; t < c2[k + 1]; t++)
            if (db[t] >= seuil) { d = std::min(d, t); f = t + 1; }
        if (f <= d) continue;
        m.push_back({d > c2[k] + marge ? d - marge : c2[k], std::min(c2[k + 1], f + marge)});
    }
    // trop court : rejoint le voisin le plus proche, s'il en reste un et que l'ensemble ne dépasse pas le maximum
    for (size_t k = 0; k < m.size();) {
        if (m.size() == 1 || m[k].second - m[k].first >= minimum) { k++; continue; }
        const bool avant = k > 0, apres = k + 1 < m.size();
        const size_t ecart_avant = avant ? m[k].first - m[k - 1].second : SIZE_MAX;
        const size_t ecart_apres = apres ? m[k + 1].first - m[k].second : SIZE_MAX;
        const size_t v = ecart_avant <= ecart_apres ? k - 1 : k + 1;
        const size_t d = std::min(m[v].first, m[k].first), f = std::max(m[v].second, m[k].second);
        if (f - d > maximum) { k++; continue; }
        m[std::min(v, k)] = {d, f};
        m.erase(m.begin() + (long)std::max(v, k));
        if (v < k) k = v;
    }
    for (const auto &x : m) r.push_back({x.first * trame, std::min(pcm.size(), x.second * trame)});
    return r;
}

// Un nombre de secondes pour le JSON : au centième, avec un point.
static QString secondes(double s) {
    return QString::number(std::round(s * 100) / 100, 'g', 12);
}

QString transcrire_segments_son(const QByteArray &octets, const QString &modele, QString *erreur, const QString &amorce,
                                const std::function<void(int, int)> &avancement) {
    if (modele.isEmpty()) {
        *erreur = "Le modèle de transcription est introuvable (ggml-large-v3-turbo-q5_0.bin).";
        return QString();
    }
    std::vector<float> pcm;
    if (!wav_en_16k(octets, &pcm) && !decoder_en_16k(octets, &pcm, erreur)) return QString();
    float crete = 0;   // comme transcrire_pcm : un enregistrement faible, ramené à un niveau que Whisper entend
    for (const float x : pcm) crete = std::max(crete, std::fabs(x));
    if (crete > 0 && crete < 0.5f) {
        const float gain = std::min(0.9f / crete, 20.0f);
        for (float &x : pcm) x *= gain;
    }
    const std::vector<std::pair<size_t, size_t>> morceaux = morceaux_aux_pauses(pcm);
    QMutexLocker garde(&verrou);
    if (!charger_modele(modele, erreur)) return QString();
    QByteArray amorce8;
    whisper_full_params p = parametres(false, amorce, &amorce8);
    p.token_timestamps = true;   // l'heure de chaque morceau de mot
    const whisper_token fin = whisper_token_eot(ctx);
    // « en toute langue parmi « fr, tr » » (3.42) : les langues attendues, que Whisper connaît
    std::vector<int> attendues;
    if (amorce.startsWith(QChar(0x1d)) && amorce.indexOf(QChar(0x1e)) > 0) {
        const QString liste = amorce.mid(1, amorce.indexOf(QChar(0x1e)) - 1);
        for (const QString &c : liste.split(QRegularExpression("[^A-Za-z]+"), Qt::SkipEmptyParts)) {
            const int l = whisper_lang_id(c.toLower().toUtf8().constData());
            if (l >= 0) attendues.push_back(l);
        }
    }
    QString json = "[";
    bool premier = true;
    int faits = 0;
    for (const auto &mc : morceaux) {
        if (fermeture) { *erreur = "L'application se ferme."; return QString(); }
        if (avancement) avancement(faits++, (int)morceaux.size());
        const double decalage = (double)mc.first / 16000;
        const float *son = pcm.data() + mc.first;
        const int taille = (int)(mc.second - mc.first);
        p.language = attendues.size() == 1 ? whisper_lang_str(attendues[0]) : p.language;
        if (whisper_full(ctx, p, son, taille) != 0) {
            *erreur = "La transcription a échoué.";
            return QString();
        }
        // un morceau reconnu hors des langues attendues (trois mots de turc pris pour de l'azéri) : la plus probable des
        // langues attendues, d'après Whisper lui-même, puis le morceau transcrit de nouveau dans cette langue
        if (attendues.size() > 1 && std::find(attendues.begin(), attendues.end(), whisper_full_lang_id(ctx)) == attendues.end()) {
            int choix = attendues[0];
            std::vector<float> probas((size_t)whisper_lang_max_id() + 1, 0.0f);
            if (whisper_pcm_to_mel(ctx, son, taille, p.n_threads) == 0 && whisper_encode(ctx, 0, p.n_threads) == 0
                && whisper_lang_auto_detect(ctx, 0, p.n_threads, probas.data()) >= 0)
                for (const int l : attendues)
                    if (probas[(size_t)l] > probas[(size_t)choix]) choix = l;
            whisper_full_params q = p;
            q.language = whisper_lang_str(choix);
            if (whisper_full(ctx, q, son, taille) != 0) {
                *erreur = "La transcription a échoué.";
                return QString();
            }
        }
        // la langue du morceau : reconnue (« en toute langue »), ou celle imposée
        const int id = whisper_full_lang_id(ctx);
        const char *langue = id >= 0 ? whisper_lang_str(id) : p.language;
        const int n = whisper_full_n_segments(ctx);
        for (int i = 0; i < n; i++) {
            const QString texte = nettoyer_transcription(QString::fromUtf8(whisper_full_get_segment_text(ctx, i))).trimmed();
            if (texte.isEmpty()) continue;
            // les mots : un mot commence par un morceau précédé d'une espace ; son heure va du début de son premier
            // morceau à la fin de son dernier ; douteux si son morceau le moins sûr l'est (sous 0,5)
            QString mots;
            QByteArray mot;
            float sur = 1;
            long t0 = -1, t1 = -1;
            auto finir = [&] {
                const QString m = QString::fromUtf8(mot).trimmed();
                if (!m.isEmpty()) {
                    Chaine c = {};
                    json_ecrire_texte(&c, m.toUtf8().constData());
                    char *e = chaine_rendre(&c);
                    if (!mots.isEmpty()) mots += ",";
                    mots += QString("{\"mot\":%1,\"début\":%2,\"fin\":%3,\"douteux\":%4}")
                                .arg(QString::fromUtf8(e), secondes(decalage + (double)t0 / 100),
                                     secondes(decalage + (double)t1 / 100), sur < 0.5f ? "true" : "false");
                    free(e);
                }
                mot.clear();
                sur = 1;
                t0 = t1 = -1;
            };
            for (int j = 0; j < whisper_full_n_tokens(ctx, i); j++) {
                const whisper_token_data d = whisper_full_get_token_data(ctx, i, j);
                if (d.id >= fin) continue;   // les jetons spéciaux
                const QByteArray t = whisper_full_get_token_text(ctx, i, j);
                if (t.startsWith(' ')) finir();
                if (t0 < 0) t0 = d.t0;
                t1 = d.t1;
                mot += t;
                sur = qMin(sur, d.p);
            }
            finir();
            Chaine c = {};
            json_ecrire_texte(&c, texte.toUtf8().constData());
            char *e = chaine_rendre(&c);
            if (!premier) json += ",";
            premier = false;
            json += QString("{\"début\":%1,\"fin\":%2,\"langue\":\"%3\",\"texte\":%4,\"mots\":[%5]}")
                        .arg(secondes(decalage + (double)whisper_full_get_segment_t0(ctx, i) / 100),
                             secondes(decalage + (double)whisper_full_get_segment_t1(ctx, i) / 100),
                             QString::fromUtf8(langue ? langue : ""), QString::fromUtf8(e), mots);
            free(e);
        }
    }
    if (avancement) avancement((int)morceaux.size(), (int)morceaux.size());
    return json + "]";
}

// --- Le son du micro, en 16 kHz mono (24 octobre 2026) ---

void pcm_en_16k(const std::vector<float> &entree, int frequence, int canaux, std::vector<float> *pcm) {
    std::vector<float> mono;
    if (canaux <= 1) mono = entree;
    else {
        mono.reserve(entree.size() / (size_t)canaux);
        for (size_t i = 0; i + (size_t)canaux <= entree.size(); i += (size_t)canaux) {
            float x = 0;
            for (int c = 0; c < canaux; c++) x += entree[i + (size_t)c];
            mono.push_back(x / (float)canaux);
        }
    }
    if (frequence == 16000) { pcm->insert(pcm->end(), mono.begin(), mono.end()); return; }
    std::vector<float> r;
    reechantillonner(mono, frequence, &r);
    pcm->insert(pcm->end(), r.begin(), r.end());
}

// --- La dictée par segments (12 novembre 2026) ---

static const size_t TRAME = 320;   // 20 ms à 16 kHz

// Le seuil sous lequel une trame est une pause, en dB : huit décibels au-dessus du bruit de fond (le 2e centile des
// niveaux reçus, que le « Un instant… » du début donne presque toujours), et dix au moins sous la voix (le 90e centile).
// Sans contraste (quinze décibels entre les deux), ou avant une seconde de son, aucune pause ne se reconnaît : seule la
// coupe forcée joue, et rien n'est coupé au milieu d'une voix faible.
double Dictee::seuil() const {
    if (trames_comptees_ < 50) return -1000;
    auto centile = [this](double part) {
        const int rang = (int)(trames_comptees_ * part);
        int vus = 0;
        for (int i = 0; i <= 100; i++) {
            vus += histogramme_[i];
            if (vus > rang) return (double)(i - 100);
        }
        return 0.0;
    };
    const double fond = centile(0.02), voix = centile(0.90);
    if (voix - fond < 15) return -1000;
    return std::min(fond + 8, voix - 10);
}

void Dictee::ajouter(const std::vector<float> &pcm16k) {
    std::lock_guard<std::mutex> garde(verrou_);
    if (terminee_ || abandonnee_) return;
    son_.insert(son_.end(), pcm16k.begin(), pcm16k.end());
    total_ = son_.size();
    while ((niveaux_.size() + 1) * TRAME <= son_.size()) {
        const float *t = son_.data() + niveaux_.size() * TRAME;
        double somme = 0;
        for (size_t i = 0; i < TRAME; i++) somme += (double)t[i] * t[i];
        const double efficace = std::sqrt(somme / TRAME);
        const double db = efficace > 1e-5 ? std::max(-100.0, 20 * std::log10(efficace)) : -100.0;
        niveaux_.push_back((float)db);
        if (db > -90) {   // le silence numérique (un micro pas encore ouvert) ne dit rien du bruit de fond
            histogramme_[std::min(100, std::max(0, (int)std::lround(db + 100)))]++;
            trames_comptees_++;
        }
    }
    const size_t avant = segments_.size();
    couper();
    if (segments_.size() != avant) signal_.notify_all();
}

// Ferme les segments finis : à la première pause assez longue qui suit de la voix, en son milieu, à deux secondes au
// moins du début ; sinon, à la durée maximale, au creux le plus calme de ses dix dernières secondes.
void Dictee::couper() {
    const size_t pause = std::max<size_t>(2, (size_t)(pause_secondes * 50)), voix_requise = 15;
    const size_t minimum = (size_t)(minimum_secondes * 16000), maximum = (size_t)(maximum_secondes * 16000);
    for (;;) {
        const double s = seuil();
        const size_t premiere = (debut_ + TRAME - 1) / TRAME;
        size_t coupe = 0, voisees = 0, suite = 0;
        for (size_t f = premiere; f < niveaux_.size() && !coupe; f++) {
            const bool calme = niveaux_[f] < s || niveaux_[f] <= -90;
            if (!calme) { voisees++; suite = 0; continue; }
            suite++;
            if (suite < pause || voisees < voix_requise) continue;
            // au milieu de la pause exigée, jamais avant la durée minimale, et toujours avec une demi-pause de calme après
            const size_t voulue = std::max(f + 1 - suite + pause / 2, (debut_ + minimum + TRAME - 1) / TRAME);
            if (voulue + pause / 2 <= f + 1) coupe = voulue * TRAME;
        }
        if (!coupe && son_.size() - debut_ >= maximum) {
            const size_t de = (debut_ + std::max(minimum, maximum > 160000 ? maximum - 160000 : minimum)) / TRAME,
                         a = (debut_ + maximum) / TRAME;
            size_t meilleure = a;
            double plus_calme = 1e9;
            for (size_t f = de; f + 10 <= a && f + 10 <= niveaux_.size(); f++) {
                double somme = 0;
                for (size_t k = 0; k < 10; k++) somme += niveaux_[f + k];
                if (somme <= plus_calme) { plus_calme = somme; meilleure = f + 5; }   // à égalité, le plus tard
            }
            coupe = meilleure * TRAME;
        }
        if (!coupe || coupe <= debut_ || coupe > son_.size()) return;
        Segment g;
        g.debut = debut_;
        g.fin = coupe;
        g.apercu = courant_;
        segments_.push_back(g);
        courant_.clear();
        debut_ = coupe;
    }
}

void Dictee::finir() {
    std::lock_guard<std::mutex> garde(verrou_);
    if (terminee_ || abandonnee_) return;
    terminee_ = true;
    if (son_.size() > debut_) {
        const size_t minimum = (size_t)(minimum_secondes * 16000);
        // une fin trop courte pour être transcrite seule rejoint le segment d'avant, refait (trente secondes au plus :
        // ce que Whisper voit d'un coup)
        if (son_.size() - debut_ < minimum && !segments_.empty() && son_.size() - segments_.back().debut <= 29 * 16000) {
            Segment &g = segments_.back();
            g.fin = son_.size();
            g.fait = false;
            g.texte.clear();
            g.version++;
            if (!courant_.isEmpty()) g.apercu = g.apercu.isEmpty() ? courant_ : g.apercu + " " + courant_;
        } else {
            Segment g;
            g.debut = debut_;
            g.fin = son_.size();
            g.apercu = courant_;
            segments_.push_back(g);
        }
        courant_.clear();
        debut_ = son_.size();
    }
    signal_.notify_all();
}

void Dictee::abandonner() {
    std::lock_guard<std::mutex> garde(verrou_);
    abandonnee_ = true;
    signal_.notify_all();
}

void Dictee::echouer() {
    std::lock_guard<std::mutex> garde(verrou_);
    echec_ = true;
    signal_.notify_all();
}

bool Dictee::passe(std::vector<float> *morceau, size_t *debut, size_t *fin) const {
    std::lock_guard<std::mutex> garde(verrou_);
    if (terminee_ || abandonnee_ || son_.size() < debut_ + (size_t)(16000 * 1.5)) return false;
    *debut = debut_;
    *fin = son_.size();
    morceau->assign(son_.begin() + (long)debut_, son_.end());
    return true;
}

static QString sans_marques(const QString &texte) {
    QString t = texte;
    t.remove(QChar(MARQUE_TRANSCRIT)).remove(QChar(DEBUT_DOUTE)).remove(QChar(FIN_DOUTE));
    return t.simplified();
}

static QString sans_marques_par_ligne(const QString &texte) {
    QString t = texte;
    t.remove(QChar(MARQUE_TRANSCRIT)).remove(QChar(DEBUT_DOUTE)).remove(QChar(FIN_DOUTE));
    return t + "\n";
}

void Dictee::recevoir(const QString &texte, size_t debut) {
    std::lock_guard<std::mutex> garde(verrou_);
    const QString t = sans_marques(texte);
    if (debut == debut_ && !terminee_) { courant_ = t; return; }
    for (Segment &g : segments_)   // le segment s'est fermé pendant la passe : son aperçu, en attendant son texte
        if (g.debut == debut && !g.fait) g.apercu = t;
}

bool Dictee::segment_a_faire(int *rang, int *version, std::vector<float> *morceau) const {
    std::lock_guard<std::mutex> garde(verrou_);
    if (abandonnee_ || echec_) return false;
    for (size_t k = 0; k < segments_.size(); k++) {
        const Segment &g = segments_[k];
        if (g.fait) continue;
        *rang = (int)k;
        *version = g.version;
        morceau->assign(son_.begin() + (long)g.debut, son_.begin() + (long)g.fin);
        return true;
    }
    return false;
}

void Dictee::recevoir_segment(int rang, int version, const QString &texte) {
    std::lock_guard<std::mutex> garde(verrou_);
    if (rang < 0 || rang >= (int)segments_.size() || segments_[(size_t)rang].version != version) return;   // refait depuis
    Segment &g = segments_[(size_t)rang];
    g.texte = texte;
    g.fait = true;
    if (terminee_ && tout_fait()) { son_.clear(); son_.shrink_to_fit(); niveaux_.clear(); niveaux_.shrink_to_fit(); }
    signal_.notify_all();
}

bool Dictee::tout_fait() const {
    for (const Segment &g : segments_)
        if (!g.fait) return false;
    return true;
}

bool Dictee::en_retard() const {
    std::lock_guard<std::mutex> garde(verrou_);
    return !tout_fait();
}

bool Dictee::finie() const {
    std::lock_guard<std::mutex> garde(verrou_);
    return terminee_ && tout_fait();
}

QString Dictee::texte() const {
    std::lock_guard<std::mutex> garde(verrou_);
    QStringList parts;
    for (const Segment &g : segments_) {
        const QString t = g.fait ? sans_marques(g.texte) : g.apercu;
        if (!t.isEmpty()) parts << t;
    }
    if (!courant_.isEmpty()) parts << courant_;
    return parts.join(' ');
}

QString Dictee::texte_final() const {
    std::lock_guard<std::mutex> garde(verrou_);
    QStringList passages;
    for (const Segment &g : segments_) {
        QString t = g.texte;
        t.remove(QChar(MARQUE_TRANSCRIT));   // une seule marque, en tête du tout ; les doutes restent
        if (!t.trimmed().isEmpty()) passages << t.trimmed();
    }
    return passages.isEmpty() ? QString() : QString(QChar(MARQUE_TRANSCRIT)) + passages.join('\n');
}

bool Dictee::attendre(QString *texte) {
    {
        std::unique_lock<std::mutex> garde(verrou_);
        signal_.wait(garde, [this] { return abandonnee_ || echec_ || (terminee_ && tout_fait()); });
        if (abandonnee_ || echec_) return false;
    }
    *texte = texte_final();
    return true;
}

void Dictee::travailler(const QString &modele) {
    for (;;) {
        {
            std::unique_lock<std::mutex> garde(verrou_);
            signal_.wait(garde, [this] { return abandonnee_ || echec_ || !tout_fait() || terminee_; });
            if (abandonnee_ || echec_ || (terminee_ && tout_fait())) return;
        }
        int rang = 0, version = 0;
        std::vector<float> morceau;
        if (!segment_a_faire(&rang, &version, &morceau)) return;
        QString probleme;
        const QString texte = transcrire_pcm(std::move(morceau), modele, &probleme, false);
        if (!probleme.isEmpty()) { echouer(); return; }
        recevoir_segment(rang, version, texte);
    }
}

std::vector<std::pair<size_t, size_t>> Dictee::bornes() const {
    std::lock_guard<std::mutex> garde(verrou_);
    std::vector<std::pair<size_t, size_t>> b;
    for (const Segment &g : segments_) b.push_back({g.debut, g.fin});
    return b;
}

size_t Dictee::echantillons() const {
    std::lock_guard<std::mutex> garde(verrou_);
    return total_;
}

// Les dictées promises, par l'empreinte de leur enregistrement ; les huit dernières.
static QMutex verrou_promesses;
static QList<QPair<QByteArray, std::shared_ptr<Dictee>>> promesses;

void promettre_transcription(const QByteArray &octets, std::shared_ptr<Dictee> dictee) {
    if (!dictee || octets.isEmpty()) return;
    const QByteArray cle = QCryptographicHash::hash(octets, QCryptographicHash::Sha256);
    QMutexLocker garde(&verrou_promesses);
    promesses.append({cle, std::move(dictee)});
    while (promesses.size() > 8) promesses.removeFirst();
}

static std::shared_ptr<Dictee> dictee_promise(const QByteArray &octets) {
    {
        QMutexLocker garde(&verrou_promesses);
        if (promesses.isEmpty()) return nullptr;
    }
    const QByteArray cle = QCryptographicHash::hash(octets, QCryptographicHash::Sha256);
    QMutexLocker garde(&verrou_promesses);
    for (qsizetype k = promesses.size() - 1; k >= 0; k--)
        if (promesses[k].first == cle) return promesses[k].second;
    return nullptr;
}

bool dictee_par_segments() { return !qEnvironmentVariableIsSet("GRYMOIR_DICTEE_ENTIERE"); }

// Les mots d'un texte, pour les comparer : sans marques, sans ponctuation, en minuscules.
static QStringList mots_nus(const QString &texte) {
    QString t = sans_marques(texte).toLower();
    for (QChar &c : t)
        if (!c.isLetterOrNumber() && c != QChar('\'') && c != QChar(0x2019)) c = QChar(' ');
    return t.split(' ', Qt::SkipEmptyParts);
}

int comparer_dictee(const QString &chemin) {
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) { std::fprintf(stderr, "« %s » ne s'ouvre pas.\n", qPrintable(chemin)); return 1; }
    const QByteArray octets = f.readAll();
    const QString modele = modele_de_transcription();
    if (modele.isEmpty()) { std::fprintf(stderr, "Le modèle de transcription est introuvable.\n"); return 1; }
    std::vector<float> pcm;
    QString probleme;
    if (!wav_en_16k(octets, &pcm) && !decoder_en_16k(octets, &pcm, &probleme)) {
        std::fprintf(stderr, "%s\n", qPrintable(probleme.isEmpty() ? QString::fromUtf8("Ce son ne se lit pas.") : probleme));
        return 1;
    }
    const double duree = pcm.size() / 16000.0;
    std::printf("Son : %.0f secondes.\n", duree);
    std::fflush(stdout);
    auto ecrire = [&](const QString &suffixe, const QString &texte) {
        QFile s(chemin + suffixe);
        if (s.open(QIODevice::WriteOnly)) s.write(sans_marques_par_ligne(texte).toUtf8());
        return s.fileName();
    };
    QElapsedTimer chrono;
    chrono.start();
    const QString bloc = transcrire_pcm(pcm, modele, &probleme, false);
    if (!probleme.isEmpty()) { std::fprintf(stderr, "%s\n", qPrintable(probleme)); return 1; }
    const double temps_bloc = chrono.elapsed() / 1000.0;
    std::printf("D'un bloc : %.1f s de calcul, écrit dans %s\n", temps_bloc, qPrintable(ecrire("-bloc.txt", bloc)));
    std::fflush(stdout);
    // par segments : le son arrive par dixièmes de seconde, comme du micro ; chaque segment est transcrit à sa fermeture
    Dictee d;
    chrono.restart();
    double dernier = 0, plus_long = 0;
    QStringList textes;   // le texte de chaque segment, pour la liste des coupes
    auto vider = [&](bool fin) {
        int rang = 0, version = 0;
        std::vector<float> morceau;
        while (d.segment_a_faire(&rang, &version, &morceau)) {
            QElapsedTimer un;
            un.start();
            plus_long = std::max(plus_long, morceau.size() / 16000.0);
            const QString t = transcrire_pcm(std::move(morceau), modele, &probleme, false);
            if (!probleme.isEmpty()) return false;
            d.recevoir_segment(rang, version, t);
            while (textes.size() <= rang) textes << QString();
            textes[rang] = sans_marques(t);
            if (fin) dernier = un.elapsed() / 1000.0;
            morceau.clear();
        }
        return true;
    };
    for (size_t i = 0; i < pcm.size(); i += 1600) {
        d.ajouter(std::vector<float>(pcm.begin() + (long)i, pcm.begin() + (long)std::min(pcm.size(), i + 1600)));
        if (!vider(false)) { std::fprintf(stderr, "%s\n", qPrintable(probleme)); return 1; }
    }
    d.finir();
    if (!vider(true)) { std::fprintf(stderr, "%s\n", qPrintable(probleme)); return 1; }
    const QString segments = d.texte_final();
    std::printf("Par segments : %d segments (le plus long : %.1f s), %.1f s de calcul en tout, %.1f s pour le dernier "
                "(l'attente à l'arrêt), écrit dans %s\n",
                (int)d.bornes().size(), plus_long, chrono.elapsed() / 1000.0, dernier, qPrintable(ecrire("-segments.txt", segments)));
    // les coupes : où chaque segment commence et finit, et ce qu'il a donné (pour voir une coupe mal tombée)
    {
        QString coupes;
        const auto bornes = d.bornes();
        for (size_t k = 0; k < bornes.size(); k++)
            coupes += QString("%1 à %2 s : %3\n").arg(bornes[k].first / 16000.0, 0, 'f', 2).arg(bornes[k].second / 16000.0, 0, 'f', 2)
                          .arg((qsizetype)k < textes.size() ? textes[(qsizetype)k] : QString());
        QFile c(chemin + "-coupes.txt");
        if (c.open(QIODevice::WriteOnly)) c.write(coupes.toUtf8());
        std::printf("Les coupes : %s\n", qPrintable(c.fileName()));
    }
    // l'écart : les mots communs aux deux textes, dans l'ordre (plus longue sous-suite commune)
    const QStringList a = mots_nus(bloc), b = mots_nus(segments);
    std::vector<int> avant((size_t)b.size() + 1, 0), ligne((size_t)b.size() + 1, 0);
    for (qsizetype i = 0; i < a.size(); i++) {
        for (qsizetype j = 0; j < b.size(); j++)
            ligne[(size_t)j + 1] = a[i] == b[j] ? avant[(size_t)j] + 1 : std::max(avant[(size_t)j + 1], ligne[(size_t)j]);
        std::swap(avant, ligne);
    }
    const int communs = avant[(size_t)b.size()];
    const qsizetype plus = std::max(a.size(), b.size());
    std::printf("Mots : %d d'un bloc, %d par segments, %d communs dans l'ordre ; écart : %.1f %%\n", (int)a.size(), (int)b.size(),
                communs, plus ? 100.0 * (double)(plus - communs) / (double)plus : 0.0);
    return 0;
}
