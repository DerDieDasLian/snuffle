#include "i18n.h"
#include "dirmodel.h"
#include "settings.h"
#include "tags.h"
#include <QCollator>
#include <QDateTime>
#include <QFile>
#include <QLocale>
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <numeric>
#include <sys/stat.h>
#include <unistd.h>

bool isRemotePath(const QString &p) {
    static const QString root = QString("/run/user/%1/gvfs").arg(getuid());
    return p.startsWith(root) || isS3Path(p);
}
QString s3Root() { static const QString r = QString("/run/user/%1/snuffle-s3").arg(getuid()); return r; }
bool isS3Path(const QString &p) { return p.startsWith(s3Root() + '/'); }
bool isBucketPath(const QString &p) { const QString a = s3Root() + "/account/"; return p.startsWith(a) && p.mid(a.size()).split('/', Qt::SkipEmptyParts).size() == 2; }
// Auf S3 wuerde Qt einen versteckten Ordner .Trash-1000 im Bucket anlegen und alles dorthin kopieren
bool toTrash(const QString &p) { return !isS3Path(p) && QFile::moveToTrash(p); }
bool isArchive(const QString &n) {
    static const char *x[] = {".zip", ".tar", ".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.zst", ".tar.bz2", ".tbz2", ".7z", ".rar", ".jar"};
    return std::any_of(std::begin(x), std::end(x), [&](auto e) { return n.endsWith(QLatin1String(e), Qt::CaseInsensitive); });
}
namespace { struct Kind { const char *text, *icon; }; }
static const QHash<QString, Kind> &kinds() {
    static const QHash<QString, Kind> h = [] {
        QHash<QString, Kind> r;
        auto add = [&](const char *exts, const char *text, const char *icon) {
            for (auto &e : QString(exts).split(' ')) r.insert(e, {text, icon});
        };
        add("png jpg jpeg gif webp bmp svg avif heic heif tif tiff ico xcf", "Image", "image");
        add("mp4 mkv webm mov avi m4v wmv", "Video", "video");
        add("mp3 flac ogg opus wav m4a aac", "Audio", "music");
        add("zip tar gz tgz xz txz zst bz2 tbz2 7z rar jar", "Archive", "archive");
        add("pdf", "PDF document", "pdf");
        add("txt md log rst", "Text document", "text");
        add("doc docx odt rtf", "Text document", "text");
        add("xls xlsx ods csv tsv", "Spreadsheet", "text");
        add("ppt pptx odp", "Presentation", "text");
        add("c h cpp hpp cc rs go py js jsx ts tsx java kt rb php lua swift dart vue svelte", "Source code", "code");
        add("html htm css scss xml json yaml yml toml ini conf sql", "Source code", "code");
        add("sh bash fish zsh", "Shell script", "code");
        add("ttf otf woff woff2", "Font", "text");
        add("iso img", "Disk image", "archive");
        add("appimage", "AppImage", "exec");
        add("deb rpm", "Package", "archive");
        return r;
    }();
    return h;
}
QString extOf(const QString &n) { int i = n.lastIndexOf('.'); return i > 0 ? n.mid(i + 1).toLower() : QString(); }
static QString ext(const QString &n) { return extOf(n); }
QString kindOf(const Entry &e) {
    if (e.isDir) return e.isLink ? L("Folder (link)") : L("Folder");
    if (e.isLink && !e.mode) return L("Broken link");
    QString x = ext(e.name);
    auto it = kinds().constFind(x);
    if (it != kinds().cend()) return L(it->text);
    if (S_ISREG(e.mode) && (e.mode & 0111)) return L("Program");
    return x.isEmpty() || x.size() > 8 ? L("Document") : L("%1 file").arg(x.toUpper());
}
QString iconOf(const Entry &e) {
    if (e.isDir) return "dir";
    auto it = kinds().constFind(ext(e.name));
    if (it != kinds().cend()) return it->icon;
    return S_ISREG(e.mode) && (e.mode & 0111) ? "exec" : "file";
}
static struct Fmt { bool rel = true, sec = false, ext = true; QString date = "medium", unit = "dec"; } fmt;
void reloadFormats() { fmt = {cfgB("dateRelative"), cfgB("dateSeconds"), cfgB("extensions"), cfgS("dateStyle"), cfgS("sizeUnit")}; }
QString shownName(const Entry &e) { if (fmt.ext || e.isDir) return e.name; int i = e.name.lastIndexOf('.'); return i > 0 ? e.name.left(i) : e.name; }
QString humanSize(qint64 b) {
    const QLocale &de = uiLocale();
    if (fmt.unit == "bytes") return de.toString(b) + " B";
    bool bin = fmt.unit == "bin";
    double base = bin ? 1024 : 1000;
    if (b < base) return QString::number(b) + (b == 1 ? QString(" Byte") : L(" Bytes"));
    static const char *u[2][5] = {{"KB", "MB", "GB", "TB", "PB"}, {"KiB", "MiB", "GiB", "TiB", "PiB"}};
    double v = b / base; int i = 0;
    while (v >= base - 0.5 && i < 4) { v /= base; ++i; }
    int dec = i == 0 ? 0 : v < 100 ? 1 : 0;
    return de.toString(v, 'f', dec) + ' ' + u[bin][i];
}
QString humanDate(qint64 t) {
    if (!t) return "–";
    QDateTime d = QDateTime::fromSecsSinceEpoch(t);
    QString time = d.time().toString(fmt.sec ? "HH:mm:ss" : "HH:mm");
    if (fmt.rel) { qint64 diff = d.date().daysTo(QDate::currentDate()); if (diff == 0) return L("Today, %1").arg(time); if (diff == 1) return L("Yesterday, %1").arg(time); }
    if (fmt.date == "iso") return d.date().toString(Qt::ISODate) + ' ' + time;
    if (fmt.date == "short") return uiLocale().toString(d.date(), QLocale::ShortFormat) + ", " + time;
    if (fmt.date == "long") return L("%1 at %2").arg(uiLocale().toString(d.date(), uiLanguage() == "de" ? "d. MMMM yyyy" : "d MMMM yyyy"), time);
    return uiLocale().toString(d.date(), uiLanguage() == "de" ? "d. MMM yyyy" : "d MMM yyyy") + ", " + time;
}
static bool fill(int fd, const char *name, Entry &e) {
    struct stat st;
    if (fstatat(fd, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return false;
    if (S_ISLNK(st.st_mode)) {
        e.isLink = true;
        struct stat t;
        if (fstatat(fd, name, &t, 0) == 0) st = t; else { e.mtime = st.st_mtime; return true; }
    }
    e.isDir = S_ISDIR(st.st_mode); e.size = st.st_size; e.mtime = st.st_mtime; e.mode = st.st_mode;
    return true;
}
void sortEntries(Entries &e, int col, Qt::SortOrder o) {
    QLocale loc = QLocale::system();
    if (loc.language() == QLocale::C) loc = QLocale(QLocale::English);
    QCollator c(loc);
    c.setNumericMode(cfgB("naturalSort"));
    c.setCaseSensitivity(cfgB("caseSort") ? Qt::CaseSensitive : Qt::CaseInsensitive);
    const bool dirsFirst = cfgB("foldersFirst");
    std::vector<QCollatorSortKey> keys;
    keys.reserve(e.size());
    for (auto &x : std::as_const(e)) keys.push_back(c.sortKey(x.name));
    QStringList kind;
    if (col == ColKind) for (auto &x : std::as_const(e)) kind << kindOf(x);
    std::vector<int> ix(e.size());
    std::iota(ix.begin(), ix.end(), 0);
    const Entries &s = e;
    bool desc = o == Qt::DescendingOrder;
    std::sort(ix.begin(), ix.end(), [&](int a, int b) {
        const Entry &x = s[a], &y = s[b];
        if (dirsFirst && x.isDir != y.isDir) return x.isDir;
        if (col == ColDate && x.mtime != y.mtime) return desc ? x.mtime > y.mtime : x.mtime < y.mtime;
        if (col == ColSize && x.isDir != y.isDir) return x.isDir != desc;
        if (col == ColSize && !x.isDir && x.size != y.size) return desc ? x.size > y.size : x.size < y.size;
        if (col == ColKind && kind[a] != kind[b]) return desc ? kind[a] > kind[b] : kind[a] < kind[b];
        int r = keys[a].compare(keys[b]);
        if (r == 0) return a < b;
        return col == ColName && desc ? r > 0 : r < 0;
    });
    Entries out;
    out.reserve(e.size());
    for (int i : ix) out.append(s[i]);
    e = std::move(out);
}
LoadResult loadDir(const QString &path, bool hidden, int col, Qt::SortOrder o, const Cancel &c, const QSet<QString> &expanded) {
    LoadResult r;
    DIR *d = opendir(QFile::encodeName(path));
    if (!d) { r.error = errno == EACCES ? L("No access to this folder") : errno == ENOENT ? L("This folder no longer exists") : QString::fromLocal8Bit(strerror(errno)); return r; }
    bool remote = isRemotePath(path);
    QByteArray base = QFile::encodeName(path) + '/';
    QStringList tagged;
    while (dirent *de = readdir(d)) {
        if (*c) break;
        const char *n = de->d_name;
        if (n[0] == '.' && (!hidden || !n[1] || (n[1] == '.' && !n[2]))) continue;
        Entry e;
        if (!fill(dirfd(d), n, e)) continue;
        e.dir = path;
        e.name = QFile::decodeName(n);
        if (!remote && !e.isLink) { e.tags = Tags::read(base + n); if (!e.tags.isEmpty()) tagged << e.path(); }
        r.entries.append(std::move(e));
    }
    closedir(d);
    if (!tagged.isEmpty()) Tags::remember(tagged);
    if (*c) return r;
    sortEntries(r.entries, col, o);
    if (expanded.isEmpty()) return r;
    Entries flat; // aufgeklappte Ordner: Inhalt direkt darunter, eine Ebene tiefer
    for (auto &e : r.entries) {
        flat << e;
        QString p = e.path();
        if (!e.isDir || !expanded.contains(p)) continue;
        flat.last().open = true;
        for (auto &k : loadDir(p, hidden, col, o, c, expanded).entries) { flat << k; ++flat.last().depth; }
    }
    r.entries = std::move(flat);
    return r;
}
LoadResult loadTag(const QString &tag, int col, Qt::SortOrder o, const Cancel &c) {
    LoadResult r;
    for (auto &p : Tags::known()) {
        if (*c) break;
        auto t = Tags::read(QFile::encodeName(p));
        if (!t.contains(tag)) continue;
        Entry e;
        if (!fill(AT_FDCWD, QFile::encodeName(p), e)) continue;
        int i = p.lastIndexOf('/');
        e.dir = i > 0 ? p.left(i) : "/"; e.name = p.mid(i + 1); e.tags = t;
        r.entries.append(e);
    }
    sortEntries(r.entries, col, o);
    return r;
}
bool searchTree(const QString &root, const QString &needle, bool hidden, const Cancel &c,
                const std::function<void(Entries)> &emitBatch, int limit) {
    // Breitensuche: Treffer in der Naehe erscheinen zuerst. stat() nur fuer Treffer.
    QStringList words = needle.split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) return false;
    QSet<QByteArray> skip;
    for (auto &x : cfgS("searchSkip").split(',', Qt::SkipEmptyParts)) skip << QFile::encodeName(x.trimmed());
    std::vector<QByteArray> level{QFile::encodeName(root)}, next;
    Entries batch;
    int found = 0;
    qint64 last = QDateTime::currentMSecsSinceEpoch();
    auto flush = [&] { if (!batch.isEmpty()) emitBatch(std::exchange(batch, {})); last = QDateTime::currentMSecsSinceEpoch(); };
    while (!level.empty()) {
        next.clear();
        for (auto &dir : level) {
            if (*c) return false;
            DIR *d = opendir(dir);
            if (!d) continue;
            QString qdir;
            while (dirent *de = readdir(d)) {
                const char *n = de->d_name;
                if (n[0] == '.' && (!hidden || !n[1] || (n[1] == '.' && !n[2]))) continue;
                unsigned char type = de->d_type;
                if (type == DT_UNKNOWN) { struct stat st; if (fstatat(dirfd(d), n, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode)) type = DT_DIR; }
                if (type == DT_DIR) {
                    QByteArray p = dir.endsWith('/') ? dir + n : dir + '/' + n;
                    if (!skip.contains(n) && p != "/proc" && p != "/sys" && p != "/dev") next.push_back(p);
                }
                QString name = QFile::decodeName(n);
                if (!std::all_of(words.cbegin(), words.cend(), [&](const QString &w) { return name.contains(w, Qt::CaseInsensitive); })) continue;
                Entry e;
                if (!fill(dirfd(d), n, e)) continue;
                if (qdir.isEmpty()) qdir = QFile::decodeName(dir);
                e.dir = qdir; e.name = name;
                batch.append(e);
                if (++found >= limit) { closedir(d); flush(); return true; }
            }
            closedir(d);
            if (batch.size() >= 500 || (!batch.isEmpty() && QDateTime::currentMSecsSinceEpoch() - last > 60)) flush();
        }
        std::swap(level, next);
    }
    if (!*c) flush();
    return false;
}

QVariant DirModel::data(const QModelIndex &i, int role) const {
    if (!i.isValid() || (role != Qt::DisplayRole && role != Qt::EditRole)) return {};
    const Entry &e = at(i.row());
    switch (i.column()) {
    case ColName: return e.name;
    case ColDate: return humanDate(e.mtime);
    case ColSize: return e.isDir ? "–" : humanSize(e.size);
    default: return kindOf(e);
    }
}
QVariant DirModel::headerData(int s, Qt::Orientation, int role) const {
    static const char *n[] = {"Name", "Date Modified", "Size", "Kind"};
    if (role == Qt::DisplayRole) return L(n[s]);
    if (role == Qt::TextAlignmentRole) return int((s == ColSize ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    return {};
}
Qt::ItemFlags DirModel::flags(const QModelIndex &i) const {
    auto f = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemNeverHasChildren;
    if (i.column() == ColName) f |= Qt::ItemIsEditable;
    return f;
}
bool DirModel::setData(const QModelIndex &i, const QVariant &v, int) {
    const Entry &e = at(i.row());
    if (v.toString() != e.name) emit renameRequested(e.path(), v.toString());
    return false;
}
void DirModel::rebuild() {
    m_view.clear();
    m_view.reserve(m_all.size());
    for (int i = 0; i < m_all.size(); ++i)
        if (fits(m_all[i])) m_view.append(i);
}
void DirModel::setEntries(Entries e) { beginResetModel(); m_all = std::move(e); rebuild(); endResetModel(); }
void DirModel::setFilter(const QString &f) { if (f == m_filter) return; beginResetModel(); m_filter = f; rebuild(); endResetModel(); }
void DirModel::append(const Entries &e) {
    QList<int> add;
    for (int i = 0; i < e.size(); ++i) if (fits(e[i])) add << m_all.size() + i;
    if (add.isEmpty()) { m_all += e; return; }
    beginInsertRows({}, m_view.size(), m_view.size() + add.size() - 1);
    m_all += e; m_view += add;
    endInsertRows();
}
int DirModel::rowOf(const QString &path) const {
    for (int i = 0; i < m_view.size(); ++i) if (at(i).path() == path) return i;
    return -1;
}
