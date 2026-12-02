// Le son d'une vidéo (grammaire § 15.7, 3.71) : voir video_son.h.
// Le conteneur ISO (ISO/IEC 14496-12 ; MP4, MOV et M4V en sont) range ses pistes dans « moov » : chacune dit sa nature
// (« hdlr » : « soun », « vide »), son codec (« stsd ») et où sont ses morceaux (« stsz » leurs tailles, « stsc » combien
// par bloc, « stco » ou « co64 » où commence chaque bloc). La piste son se lit morceau par morceau, à sa place dans le
// fichier ; les images ne sont jamais lues. Chaque morceau AAC reçoit l'en-tête ADTS de 7 octets (ISO/IEC 13818-7) qui
// en fait un flux autonome, que le décodeur lit comme un fichier « .aac ».
#include "video_son.h"
#include "son.h"
#include "transcription.h"
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIODevice>
#include <vector>

namespace {

struct Boite {
    qint64 corps = 0, fin = 0;
    QByteArray nom;
};

quint32 be32(const QByteArray &o, qsizetype p) {
    if (p < 0 || p + 4 > o.size()) return 0;
    const auto u = [&](qsizetype i) { return (quint32)(uchar)o[i]; };
    return (u(p) << 24) | (u(p + 1) << 16) | (u(p + 2) << 8) | u(p + 3);
}

quint64 be64(const QByteArray &o, qsizetype p) { return ((quint64)be32(o, p) << 32) | be32(o, p + 4); }

// La boîte qui commence en p, sans dépasser la limite ; faux au bout, ou sur une taille qui ne tient pas.
bool boite_en(QIODevice *d, qint64 p, qint64 limite, Boite *b) {
    if (p + 8 > limite || !d->seek(p)) return false;
    const QByteArray t = d->read(8);
    if (t.size() < 8) return false;
    quint64 taille = be32(t, 0);
    qint64 entete = 8;
    if (taille == 1) {
        const QByteArray g = d->read(8);
        if (g.size() < 8) return false;
        taille = be64(g, 0);
        entete = 16;
    } else if (taille == 0) {
        taille = (quint64)(limite - p);
    }
    if (taille < (quint64)entete || taille > (quint64)(limite - p)) return false;
    b->nom = t.mid(4, 4);
    b->corps = p + entete;
    b->fin = p + (qint64)taille;
    return true;
}

// La première boîte de ce nom entre debut et fin.
bool trouver(QIODevice *d, qint64 debut, qint64 fin, const char *nom, Boite *b) {
    for (qint64 p = debut; boite_en(d, p, fin, b); p = b->fin)
        if (b->nom == nom) return true;
    return false;
}

// Le contenu d'une boîte, s'il est raisonnable (une table de morceaux : quelques mégaoctets au plus).
QByteArray contenu(QIODevice *d, const Boite &b) {
    const qint64 n = b.fin - b.corps;
    if (n < 0 || n > 64 * 1024 * 1024 || !d->seek(b.corps)) return QByteArray();
    return d->read(n);
}

struct Piste {
    QByteArray nature;   // « soun », « vide »…
    QByteArray stsd, stsz, stsc, stco;
    bool co64 = false;
};

std::vector<Piste> pistes(QIODevice *d) {
    std::vector<Piste> r;
    const qint64 taille = d->size();
    Boite moov;
    if (!trouver(d, 0, taille, "moov", &moov)) return r;
    Boite trak;
    for (qint64 p = moov.corps; boite_en(d, p, moov.fin, &trak); p = trak.fin) {
        if (trak.nom != "trak") continue;
        Boite mdia, hdlr, minf, stbl;
        if (!trouver(d, trak.corps, trak.fin, "mdia", &mdia)) continue;
        Piste t;
        if (trouver(d, mdia.corps, mdia.fin, "hdlr", &hdlr)) t.nature = contenu(d, hdlr).mid(8, 4);   // version, pre_defined
        if (trouver(d, mdia.corps, mdia.fin, "minf", &minf) && trouver(d, minf.corps, minf.fin, "stbl", &stbl)) {
            Boite x;
            for (qint64 q = stbl.corps; boite_en(d, q, stbl.fin, &x); q = x.fin) {
                if (t.nature != "soun") break;   // les tables des images ne se lisent pas
                if (x.nom == "stsd") t.stsd = contenu(d, x);
                else if (x.nom == "stsz") t.stsz = contenu(d, x);
                else if (x.nom == "stsc") t.stsc = contenu(d, x);
                else if (x.nom == "stco") t.stco = contenu(d, x);
                else if (x.nom == "co64") { t.stco = contenu(d, x); t.co64 = true; }
            }
        }
        r.push_back(t);
    }
    return r;
}

// Un descripteur MPEG-4 : sa taille, écrite sur un à quatre octets de sept bits.
int taille_descripteur(const QByteArray &o, qsizetype *q) {
    int n = 0;
    for (int k = 0; k < 4 && *q < o.size(); k++) {
        const uchar c = (uchar)o[(*q)++];
        n = (n << 7) | (c & 0x7F);
        if (!(c & 0x80)) break;
    }
    return n;
}

struct Codec {
    QByteArray format;      // « mp4a », « .mp3 »…
    int objet = -1;         // objectTypeIndication : 0x40 AAC (MPEG-4), 0x66 à 0x68 AAC (MPEG-2), 0x69 et 0x6B MP3
    QByteArray config;      // AudioSpecificConfig
};

Codec lire_codec(const QByteArray &stsd) {
    Codec c;
    // version et drapeaux (4), nombre d'entrées (4), puis la première entrée : taille (4), format (4)
    if (stsd.size() < 16) return c;
    c.format = stsd.mid(12, 4);
    const qsizetype e = stsd.indexOf("esds", 16);   // dans l'entrée, ou dans sa boîte « wave » (MOV, QuickTime)
    if (e < 0) return c;
    qsizetype q = e + 4 + 4;   // le nom, puis version et drapeaux
    while (q + 2 <= stsd.size()) {
        const uchar tag = (uchar)stsd[q++];
        const int n = taille_descripteur(stsd, &q);
        if (tag == 0x03) {   // ES_Descriptor : son contenu suit, puis les descripteurs qu'il contient
            if (q + 3 > stsd.size()) break;
            const uchar drapeaux = (uchar)stsd[q + 2];
            q += 3;
            if (drapeaux & 0x80) q += 2;
            if ((drapeaux & 0x40) && q < stsd.size()) q += 1 + (uchar)stsd[q];
            if (drapeaux & 0x20) q += 2;
        } else if (tag == 0x04) {   // DecoderConfigDescriptor : l'objet, puis 12 octets, puis ses descripteurs
            if (q >= stsd.size()) break;
            c.objet = (uchar)stsd[q];
            q += 13;
        } else if (tag == 0x05) {   // DecoderSpecificInfo : l'AudioSpecificConfig
            c.config = stsd.mid(q, n);
            break;
        } else {
            q += n;
        }
    }
    return c;
}

// Les morceaux de la piste, dans l'ordre : leur place et leur taille.
bool morceaux(const Piste &t, std::vector<std::pair<qint64, quint32>> *r, QString *erreur) {
    const quint32 fixe = be32(t.stsz, 4), nombre = be32(t.stsz, 8);
    const quint32 blocs = be32(t.stco, 4), entrees = be32(t.stsc, 4);
    if (t.stsz.size() < 12 || t.stco.size() < 8 || t.stsc.size() < 8 || nombre == 0 || blocs == 0 || entrees == 0) {
        *erreur = "Le son de cette vidéo est rangé en fragments : cette forme ne se lit pas encore. Exporte la vidéo sans fragments, ou son son en M4A.";
        return false;
    }
    if ((fixe == 0 && t.stsz.size() < 12 + 4 * (qsizetype)nombre) || t.stco.size() < 8 + (t.co64 ? 8 : 4) * (qsizetype)blocs ||
        t.stsc.size() < 8 + 12 * (qsizetype)entrees) {
        *erreur = "La table du son de cette vidéo est abîmée.";
        return false;
    }
    r->reserve(nombre);
    quint32 s = 0, e = 0;
    for (quint32 b = 1; b <= blocs && s < nombre; b++) {
        while (e + 1 < entrees && be32(t.stsc, 8 + 12 * (e + 1)) <= b) e++;
        const quint32 par_bloc = be32(t.stsc, 8 + 12 * e + 4);
        qint64 place = t.co64 ? (qint64)be64(t.stco, 8 + 8 * (b - 1)) : (qint64)be32(t.stco, 8 + 4 * (b - 1));
        for (quint32 k = 0; k < par_bloc && s < nombre; k++, s++) {
            const quint32 taille = fixe ? fixe : be32(t.stsz, 12 + 4 * s);
            r->emplace_back(place, taille);
            place += taille;
        }
    }
    return true;
}

// Lire des bits, du poids fort au poids faible.
struct Bits {
    const QByteArray &o;
    qsizetype bit = 0;
    int lire(int n) {
        int v = 0;
        for (int k = 0; k < n; k++, bit++) {
            const qsizetype i = bit / 8;
            const int b = i < o.size() ? ((uchar)o[i] >> (7 - bit % 8)) & 1 : 0;
            v = (v << 1) | b;
        }
        return v;
    }
};

}   // namespace

bool conteneur_iso(const QByteArray &debut) {
    if (debut.size() < 8) return false;
    const QByteArray n = debut.mid(4, 4);
    return n == "ftyp" || n == "moov" || n == "wide" || n == "mdat" || n == "free" || n == "skip";
}

bool porte_des_images(QIODevice *d) {
    for (const Piste &t : pistes(d))
        if (t.nature == "vide") return true;
    return false;
}

bool extension_video(const QString &chemin) {
    const QString x = QFileInfo(chemin).suffix().toLower();
    return x == "mp4" || x == "mov" || x == "m4v";
}

QByteArray piste_son(QIODevice *d, QString *erreur) {
    const std::vector<Piste> ps = pistes(d);
    if (ps.empty()) {
        *erreur = "Cette vidéo ne se lit pas : son en-tête (« moov ») manque ou est abîmé. Une vidéo encore en cours d'enregistrement ou mal copiée fait ainsi.";
        return QByteArray();
    }
    const Piste *son = nullptr;
    for (const Piste &t : ps)
        if (t.nature == "soun") { son = &t; break; }
    if (!son) {
        *erreur = "Cette vidéo n'a pas de son.";
        return QByteArray();
    }
    const Codec c = lire_codec(son->stsd);
    const bool mp3 = c.format == ".mp3" || c.format == QByteArray("ms\0U", 4) || (c.format == "mp4a" && (c.objet == 0x69 || c.objet == 0x6B));
    const bool aac = c.format == "mp4a" && (c.objet == 0x40 || (c.objet >= 0x66 && c.objet <= 0x68));
    if (!mp3 && !aac) {
        QString nom = QString::fromLatin1(c.format).trimmed();
        if (nom.isEmpty()) nom = "inconnu";
        *erreur = "Le son de cette vidéo est en « " + nom + " » : seuls l'AAC et le MP3 se lisent (le son des téléphones et des appareils photo est en AAC). Exporte son son en M4A, puis choisis-le.";
        return QByteArray();
    }
    int profil = 1, frequence = 0, canaux = 0;
    if (aac) {
        Bits b{c.config};
        int objet = b.lire(5);
        if (objet == 31) objet = 32 + b.lire(6);
        frequence = b.lire(4);
        if (frequence == 15) b.lire(24);
        canaux = b.lire(4);
        if (objet == 5 || objet == 29) {   // HE-AAC signalé : le cœur suit (la fréquence étendue, puis l'objet de base)
            const int etendue = b.lire(4);
            if (etendue == 15) b.lire(24);
            objet = b.lire(5);
        }
        if (c.config.size() < 2 || objet < 1 || objet > 4 || frequence > 12 || canaux < 1 || canaux > 7) {
            *erreur = QString("Le son AAC de cette vidéo a une forme qui ne se lit pas encore (objet %1, fréquence %2, canaux %3).").arg(objet).arg(frequence).arg(canaux);
            return QByteArray();
        }
        profil = objet - 1;
    }
    std::vector<std::pair<qint64, quint32>> ms;
    if (!morceaux(*son, &ms, erreur)) return QByteArray();
    QByteArray r;
    qint64 total = 0;
    for (const auto &m : ms) total += m.second + (aac ? 7 : 0);
    if (total > 900LL * 1000 * 1000) {
        *erreur = "Le son de cette vidéo est trop lourd (plus de 900 Mo).";
        return QByteArray();
    }
    r.reserve(total);
    for (const auto &m : ms) {
        if (!d->seek(m.first)) { *erreur = "Cette vidéo est tronquée : son son s'arrête avant la fin annoncée."; return QByteArray(); }
        const QByteArray morceau = d->read(m.second);
        if (morceau.size() != (qsizetype)m.second) { *erreur = "Cette vidéo est tronquée : son son s'arrête avant la fin annoncée."; return QByteArray(); }
        if (aac) {
            const int n = morceau.size() + 7;
            if (n > 8191) { *erreur = "Un morceau du son AAC de cette vidéo est trop long pour un flux ADTS."; return QByteArray(); }
            const char entete[7] = {(char)0xFF, (char)0xF1, (char)(((profil & 3) << 6) | ((frequence & 15) << 2) | ((canaux >> 2) & 1)),
                                    (char)(((canaux & 3) << 6) | ((n >> 11) & 3)), (char)((n >> 3) & 0xFF), (char)(((n & 7) << 5) | 0x1F),
                                    (char)0xFC};
            r.append(entete, 7);
        }
        r.append(morceau);
    }
    return r;
}

QByteArray son_d_une_video(const QString &chemin, QString *erreur) {
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) {
        *erreur = "« " + QFileInfo(chemin).fileName() + " » ne s'ouvre pas.";
        return QByteArray();
    }
    if (!conteneur_iso(f.peek(16))) {
        *erreur = "« " + QFileInfo(chemin).fileName() + " » n'est pas une vidéo MP4, MOV ou M4V.";
        return QByteArray();
    }
    QString e;
    const QByteArray piste = piste_son(&f, &e);
    if (piste.isEmpty()) {
        *erreur = "« " + QFileInfo(chemin).fileName() + " » : " + e;
        return QByteArray();
    }
    const QByteArray mp3 = compresser_en_mp3(piste, &e);
    if (mp3.isEmpty()) {
        *erreur = "« " + QFileInfo(chemin).fileName() + " » : son son ne se décode pas (" + e + ").";
        return QByteArray();
    }
    return mp3;
}

bool lire_son_choisi(const QString &chemin, QByteArray *octets, QString *nom, QString *erreur) {
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) {
        *erreur = "Le fichier ne s'ouvre pas : " + chemin;
        return false;
    }
    bool video = extension_video(chemin);
    if (!video && conteneur_iso(f.peek(16))) video = porte_des_images(&f);   // un « .m4a » qui porte des images
    if (!video) {
        f.seek(0);   // porte_des_images a lu l'en-tête : on repart du début
        *octets = f.readAll();
        *nom = QFileInfo(chemin).fileName();
        return true;
    }
    f.close();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const QByteArray mp3 = son_d_une_video(chemin, erreur);
    QGuiApplication::restoreOverrideCursor();
    if (mp3.isEmpty()) return false;
    *octets = mp3;
    *nom = QFileInfo(chemin).completeBaseName() + ".mp3";
    return true;
}

QString filtre_sons() {
    return "Sons et vidéos (*.wav *.mp3 *.m4a *.aac *.ogg *.oga *.opus *.webm *.flac *.mp4 *.mov *.m4v "
           "*.WAV *.MP3 *.M4A *.AAC *.MP4 *.MOV *.M4V)";
}
