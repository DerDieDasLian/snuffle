#include "dirmodel.h"
#include "i18n.h"
#include "fileops.h"
#include "settings.h"
#include <QStandardPaths>
#include <QDir>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRandomGenerator>
#include <QThread>
#include <archive.h>
#include <archive_entry.h>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <vector>

static QByteArray enc(const QString &s) { return QFile::encodeName(s); }
static QString why(int e = errno) {
    switch (e) {
    case EACCES: case EPERM: return L("No permission");
    case ENOSPC: return L("No space left");
    case EROFS: return L("The drive is read-only");
    case EEXIST: case ENOTEMPTY: return L("The name is already taken");
    case ENOENT: return L("Not found");
    default: return QString::fromLocal8Bit(strerror(e));
    }
}
static QString join(const QString &d, const QString &n) { return d.endsWith('/') ? d + n : d + '/' + n; }
static QString base(const QString &p) { return p.mid(p.lastIndexOf('/') + 1); }
static QString parent(const QString &p) { int i = p.lastIndexOf('/'); return i > 0 ? p.left(i) : "/"; }
static bool exists(const QString &p) { struct stat s; return lstat(enc(p), &s) == 0; }
static QString tempName(const QString &dir) { return join(dir, ".snuffle-" + QString::number(QRandomGenerator::system()->generate64(), 36)); }

// Umbenennen, ohne jemals ein vorhandenes Ziel zu ueberschreiben.
static int renameSafe(const QByteArray &a, const QByteArray &b) {
    if (renameat2(AT_FDCWD, a, AT_FDCWD, b, RENAME_NOREPLACE) == 0) return 0;
    if (errno != EINVAL && errno != ENOSYS) return -1;
    struct stat s;
    if (lstat(b, &s) == 0) { errno = EEXIST; return -1; }
    return ::rename(a, b);
}
static bool removeTree(const QString &p, QString *err) {
    std::error_code ec;
    std::filesystem::remove_all(enc(p).toStdString(), ec); // folgt keinen Symlinks
    if (ec && err) *err = why(ec.value());
    return !ec;
}
QString uniqueName(const QString &dir, const QString &name, bool isDir) {
    if (!exists(join(dir, name))) return name;
    int dot = isDir ? -1 : name.lastIndexOf('.');
    if (dot > 4 && name.left(dot).endsWith(".tar")) dot -= 4;
    QString stem = dot > 0 ? name.left(dot) : name, ext = dot > 0 ? name.mid(dot) : QString();
    for (int i = 1;; ++i) {
        QString n = stem + " " + L("copy") + (i > 1 ? " " + QString::number(i) : QString()) + ext;
        if (!exists(join(dir, n))) return n;
    }
}

Conflict Job::ask(const QString &name, bool noTrash) {
    int &mem = noTrash ? rememberedGone : remembered;
    if (mem >= 0) return Conflict(mem);
    Conflict r = Conflict::Abort;
    bool all = false;
    QMetaObject::invokeMethod(ops, [&] { if (auto &f = noTrash ? ops->onNoTrash : ops->onConflict) r = f(name, &all); }, Qt::BlockingQueuedConnection);
    if (r == Conflict::Abort) cancel = true;
    else if (all) mem = int(r);
    return r;
}
QString Job::password(const QString &a) {
    QString r;
    QMetaObject::invokeMethod(ops, [&] { if (ops->onPassword) r = ops->onPassword(a); }, Qt::BlockingQueuedConnection);
    return r;
}

static qint64 measure(const QString &p, Job &j) {
    struct stat st;
    if (j.cancel || lstat(enc(p), &st) != 0) return 0;
    if (!S_ISDIR(st.st_mode)) return st.st_size;
    qint64 sum = 0;
    if (DIR *d = opendir(enc(p))) {
        while (dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) sum += measure(join(p, QFile::decodeName(e->d_name)), j);
        closedir(d);
    }
    return sum;
}
static void copyXattrs(int in, int out) {
    ssize_t n = flistxattr(in, nullptr, 0);
    if (n <= 0) return;
    std::vector<char> names(n);
    n = flistxattr(in, names.data(), n);
    for (ssize_t i = 0; i < n; i += strlen(&names[i]) + 1) {
        if (strncmp(&names[i], "user.", 5)) continue;
        ssize_t l = fgetxattr(in, &names[i], nullptr, 0);
        if (l < 0) continue;
        std::vector<char> v(l + 1);
        l = fgetxattr(in, &names[i], v.data(), l);
        if (l >= 0) fsetxattr(out, &names[i], v.data(), l, 0);
    }
}
// Buckets selbst bleiben tabu: sie enthalten schnell alles, und ihre Namen gelten weltweit
static bool isBucket(const QString &p, Job &j) { if (!isBucketPath(p)) return false; j.fail(base(p), L("Buckets can only be created, renamed or deleted at your provider.")); return true; }
static bool copyData(int in, int out, qint64 size, Job &j) {
    qint64 start = j.done;
    if (ioctl(out, FICLONE, in) == 0) { j.done += size; return true; } // btrfs/xfs: sofort, ohne Extra-Platz
    // Der Kernel kopiert selbst: erst copy_file_range, auf ein anderes Dateisystem sendfile. Klappt beides nicht, von Hand.
    for (int way = 0; way < 2 && !j.cancel; ++way) {
        bool any = false;
        while (!j.cancel) {
            const ssize_t n = way ? sendfile(out, in, nullptr, 8 << 20) : copy_file_range(in, nullptr, out, nullptr, 8 << 20, 0);
            if (n > 0) { any = true; j.done += n; continue; }
            if (n < 0 && errno == EINTR) continue;
            if (n == 0 && (any || size == 0)) return true;
            if (n < 0 && any) return false;
            break;
        }
    }
    j.done = start;
    std::vector<char> buf(256 << 10);
    while (!j.cancel) {
        ssize_t n = read(in, buf.data(), buf.size());
        if (n == 0) return true;
        if (n < 0) { if (errno == EINTR) continue; return false; }
        for (ssize_t o = 0; o < n;) {
            ssize_t w = write(out, buf.data() + o, n - o);
            if (w < 0) { if (errno == EINTR) continue; return false; }
            o += w;
        }
        j.done += n;
    }
    errno = ECANCELED;
    return false;
}
static bool copyFile(const QString &src, const QString &dst, const struct stat &st, Job &j) {
    int in = open(enc(src), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (in < 0) { j.fail(base(src), why()); return false; }
    // Erst in eine Temporaerdatei: bei Abbruch bleibt nie eine halbe Datei unter dem echten Namen.
    QByteArray part = enc(tempName(parent(dst)));
    int out = open(part, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (out < 0) { j.fail(base(dst), why()); close(in); return false; }
    bool ok = copyData(in, out, st.st_size, j);
    int e = errno;
    if (ok) {
        copyXattrs(in, out);
        (void)!fchmod(out, st.st_mode & 0777);
        timespec t[2] = {st.st_atim, st.st_mtim};
        futimens(out, t);
        if (j.sync && fsync(out) != 0 && errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP) { ok = false; e = errno; }
    }
    close(in);
    if (close(out) != 0 && ok) { ok = false; e = errno; }
    if (ok && renameSafe(part, enc(dst)) != 0) { ok = false; e = errno; }
    if (!ok) { unlink(part); if (!j.cancel) j.fail(base(src), why(e)); }
    return ok;
}
static bool copyTree(const QString &src, const QString &dst, Job &j) {
    if (j.cancel) return false;
    struct stat st;
    if (lstat(enc(src), &st) != 0) { j.fail(base(src), why()); return false; }
    if (S_ISLNK(st.st_mode)) {
        std::vector<char> b(65536);
        ssize_t n = readlink(enc(src), b.data(), b.size() - 1);
        if (n < 0 || symlink(QByteArray(b.data(), n), enc(dst)) != 0) { j.fail(base(src), why()); return false; }
        return true;
    }
    if (S_ISREG(st.st_mode)) return copyFile(src, dst, st, j);
    if (!S_ISDIR(st.st_mode)) { j.fail(base(src), L("Special files cannot be copied")); return false; }
    if (::mkdir(enc(dst), 0700) != 0) { j.fail(base(dst), why()); return false; }
    DIR *d = opendir(enc(src));
    if (!d) { j.fail(base(src), why()); return false; }
    bool ok = true;
    while (dirent *e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        QString n = QFile::decodeName(e->d_name);
        ok = copyTree(join(src, n), join(dst, n), j) && ok;
        if (j.cancel) { ok = false; break; }
    }
    int out = open(enc(dst), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (out >= 0) { copyXattrs(dirfd(d), out); close(out); }
    closedir(d);
    chmod(enc(dst), st.st_mode & 0777);
    timespec t[2] = {st.st_atim, st.st_mtim};
    utimensat(AT_FDCWD, enc(dst), t, 0);
    return ok;
}
static void transferOne(const QString &src, const QString &destDir, bool move, Job &j) {
    QString name = base(src);
    struct stat st;
    if (isBucket(join(destDir, name), j) || (move && isBucket(src, j))) return;
    if (lstat(enc(src), &st) != 0) { j.fail(name, why()); return; }
    bool isDir = S_ISDIR(st.st_mode);
    QString realDest = QFileInfo(destDir).canonicalFilePath(), realSrc = join(QFileInfo(parent(src)).canonicalFilePath(), name);
    if (realDest.isEmpty()) { j.fail(destDir, L("Target folder not found")); return; }
    if (isDir && (realDest == realSrc || realDest.startsWith(realSrc + '/'))) { j.fail(name, L("A folder cannot go inside itself")); return; }
    bool same = join(realDest, name) == realSrc;
    if (same && move) return;
    QString dst = join(destDir, name), backup;
    if (exists(dst)) {
        switch (same ? Conflict::KeepBoth : j.ask(name)) {
        case Conflict::Abort: return;
        case Conflict::Skip: j.done += measure(src, j); return;
        case Conflict::KeepBoth: dst = join(destDir, uniqueName(destDir, name, isDir)); break;
        case Conflict::Replace:
            // Ziel, das die Quelle enthaelt, darf nie ersetzt werden
            if (realSrc.startsWith(join(realDest, name) + '/')) { j.fail(name, L("The target contains the source")); return; }
            if (!toTrash(dst)) {
                const Conflict c = j.ask(name, true);
                if (c == Conflict::Abort) return;
                if (c == Conflict::Skip) { j.done += measure(src, j); return; }
                if (c == Conflict::KeepBoth) { dst = join(destDir, uniqueName(destDir, name, isDir)); break; }
                backup = tempName(destDir);
                if (renameSafe(enc(dst), enc(backup)) != 0) { j.fail(name, why()); return; }
            }
        }
    }
    bool ok = false;
    if (move) {
        if (renameSafe(enc(src), enc(dst)) == 0) ok = true;
        else if (errno != EXDEV && errno != EOPNOTSUPP) j.fail(name, why());
        else if (copyTree(src, dst, j)) {
            QString err;
            ok = true;
            if (!removeTree(src, &err)) j.fail(name, L("Copied, but the original could not be deleted: %1").arg(err));
        }
    } else ok = copyTree(src, dst, j);
    if (!ok && j.cancel) removeTree(dst, nullptr); // dst wurde von uns neu angelegt
    if (!backup.isEmpty()) {
        if (ok) removeTree(backup, nullptr);
        else if (!exists(dst)) renameSafe(enc(backup), enc(dst));
        else j.fail(name, L("Incomplete. The old version is kept as %1").arg(base(backup)));
    }
}

Ops *Ops::self() { static Ops *o = new Ops; return o; }
JobPtr Ops::start(const QString &title, std::function<void(Job &)> fn) {
    auto j = std::make_shared<Job>();
    j->title = title; j->ops = this;
    auto *t = QThread::create([j, fn] { fn(*j); });
    m_jobs << j;
    m_threads.insert(j.get(), t);
    connect(t, &QThread::finished, this, [this, j, t] {
        m_jobs.removeOne(j); m_threads.remove(j.get());
        t->deleteLater();
        emit finished(j);
    });
    t->start(QThread::LowPriority);
    emit started();
    return j;
}
void Ops::cancelAndWait() {
    onConflict = onNoTrash = nullptr; onPassword = nullptr;
    for (auto &j : m_jobs) j->cancel = true;
    while (!m_jobs.isEmpty()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 100);
}
static QString title(const QStringList &l, const QString &one, const QString &many) { return l.size() == 1 ? one.arg(base(l[0])) : many.arg(l.size()); }
void Ops::transfer(const QStringList &src, const QString &dest, bool move) {
    start(move ? title(src, L("Move “%1”"), L("Move %1 items")) : title(src, L("Copy “%1”"), L("Copy %1 items")), [=](Job &j) {
        j.sync = move && cfgB("syncMove");
        for (auto &s : src) j.total += measure(s, j);
        for (auto &s : src) { if (j.cancel) break; transferOne(s, dest, move, j); }
    });
}
void Ops::trash(const QStringList &p) {
    start(title(p, L("Move “%1” to the trash"), L("Move %1 items to the trash")), [=](Job &j) {
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)); // sonst findet Qt keinen Papierkorb
        for (auto &s : p) { if (j.cancel) break; if (isBucket(s, j)) continue; if (!toTrash(s)) j.fail(base(s), L("There is no trash here. Delete permanently with Shift+Delete")); }
    });
}
void Ops::remove(const QStringList &p) {
    start(title(p, L("Delete “%1”"), L("Delete %1 items")), [=](Job &j) {
        for (auto &s : p) { if (j.cancel) break; if (isBucket(s, j)) continue; QString e; if (!removeTree(s, &e)) j.fail(base(s), e); }
    });
}
void Ops::rename(const QString &path, const QString &name) {
    start(L("Rename"), [=, this](Job &j) {
        if (name.trimmed().isEmpty() || name == "." || name == ".." || name.contains('/')) { j.fail(name, L("Invalid name")); return; }
        if (isBucket(path, j)) return;
        QString to = join(::parent(path), name);
        if (renameSafe(enc(path), enc(to)) != 0) j.fail(base(path), why()); else emit created(to);
    });
}
void Ops::mkdir(const QString &path) {
    start(L("New folder"), [=, this](Job &j) {
        QString n = base(path);
        if (n.trimmed().isEmpty() || n == "." || n == "..") { j.fail(n, L("Invalid name")); return; }
        if (isBucket(path, j)) return;
        if (::mkdir(enc(path), 0777) != 0) j.fail(n, why()); else emit created(path);
    });
}

static bool zipAdd(archive *a, const QString &path, const QString &rel, Job &j) {
    if (j.cancel) return false;
    struct stat st;
    if (lstat(enc(path), &st) != 0) { j.fail(rel, why()); return false; }
    bool dir = S_ISDIR(st.st_mode), reg = S_ISREG(st.st_mode), lnk = S_ISLNK(st.st_mode);
    if (!dir && !reg && !lnk) { j.fail(rel, L("Special file skipped")); return true; }
    int fd = -1;
    if (reg && (fd = open(enc(path), O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0) { j.fail(rel, why()); return false; }
    archive_entry *e = archive_entry_new();
    archive_entry_copy_stat(e, &st);
    archive_entry_set_pathname_utf8(e, (dir ? rel + '/' : rel).toUtf8());
    if (lnk) { std::vector<char> b(65536); ssize_t n = readlink(enc(path), b.data(), b.size() - 1); archive_entry_set_symlink(e, QByteArray(b.data(), n > 0 ? n : 0)); }
    bool ok = archive_write_header(a, e) >= ARCHIVE_WARN;
    archive_entry_free(e);
    if (!ok) j.fail(rel, QString::fromUtf8(archive_error_string(a)));
    if (reg) {
        std::vector<char> buf(1 << 18);
        ssize_t n = 0;
        while (ok && !j.cancel && (n = read(fd, buf.data(), buf.size())) > 0) {
            if (archive_write_data(a, buf.data(), n) < 0) { ok = false; j.fail(rel, QString::fromUtf8(archive_error_string(a))); }
            j.done += n;
        }
        if (n < 0) { ok = false; j.fail(rel, why()); }
        close(fd);
    }
    if (dir && ok) for (auto &c : QDir(path).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
        if (!zipAdd(a, join(path, c), rel + '/' + c, j)) { ok = false; break; }
    return ok && !j.cancel;
}
void Ops::zip(const QStringList &p, const QString &destDir) {
    start(title(p, L("Compress “%1”"), L("Compress %1 items")), [=, this](Job &j) {
        for (auto &s : p) j.total += measure(s, j);
        QString name = uniqueName(destDir, (p.size() == 1 ? base(p[0]) : QString(L("Archive"))) + ".zip", false), part = tempName(destDir);
        archive *a = archive_write_new();
        archive_write_set_format_zip(a);
        archive_write_set_options(a, "hdrcharset=UTF-8");
        bool ok = archive_write_open_filename(a, enc(part)) == ARCHIVE_OK;
        if (!ok) j.fail(name, QString::fromUtf8(archive_error_string(a)));
        for (auto &s : p) { if (!ok) break; ok = zipAdd(a, s, base(s), j); }
        if (archive_write_close(a) != ARCHIVE_OK && ok) { ok = false; j.fail(name, QString::fromUtf8(archive_error_string(a))); }
        archive_write_free(a);
        if (ok && renameSafe(enc(part), enc(join(destDir, name))) != 0) { ok = false; j.fail(name, why()); }
        if (ok) emit created(join(destDir, name)); else unlink(enc(part));
    });
}
struct PassCtx { Job *j; QString file; QByteArray pw; int tries = 0; };
static const char *passCb(archive *, void *d) {
    auto *c = static_cast<PassCtx *>(d);
    if (c->tries++ >= 3) return nullptr;
    c->pw = c->j->password(c->file).toUtf8();
    return c->pw.isEmpty() ? nullptr : c->pw.constData();
}
static archive *openArchive(const QString &p, QString *err, PassCtx *pc = nullptr) {
    archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    archive_read_set_options(a, "zip:hdrcharset=CP850"); // greift nur ohne UTF-8-Kennzeichnung (alte Windows-ZIPs)
    if (pc) archive_read_set_passphrase_callback(a, pc, passCb);
    if (archive_read_open_filename(a, enc(p), 1 << 18) != ARCHIVE_OK) { *err = QString::fromUtf8(archive_error_string(a)); archive_read_free(a); return nullptr; }
    return a;
}
static QString entryName(archive_entry *e) {
    if (auto u = archive_entry_pathname_utf8(e)) return QString::fromUtf8(u);
    return QFile::decodeName(archive_entry_pathname(e));
}
QList<ArchiveItem> listArchive(const QString &path, int max, QString *err) {
    QList<ArchiveItem> r;
    archive *a = openArchive(path, err);
    if (!a) return r;
    archive_entry *e;
    int rc = ARCHIVE_OK;
    while (r.size() < max && (rc = archive_read_next_header(a, &e)) >= ARCHIVE_WARN && rc != ARCHIVE_EOF)
        r.append({entryName(e), archive_entry_size(e), archive_entry_filetype(e) == AE_IFDIR});
    if (rc < ARCHIVE_WARN) *err = QString::fromUtf8(archive_error_string(a));
    archive_read_free(a);
    return r;
}
static void unzipOne(const QString &file, const QString &destDir, Job &j, Ops *ops) {
    QString err, tmp = tempName(destDir);
    PassCtx pc{&j, base(file), {}};
    archive *a = openArchive(file, &err, &pc);
    if (!a) { j.fail(base(file), err); return; }
    if (::mkdir(enc(tmp), 0777) != 0) { j.fail(base(file), why()); archive_read_free(a); return; }
    QString root = QFileInfo(tmp).canonicalFilePath();
    archive *w = archive_write_disk_new();
    // Schutz vor boesartigen Archiven: kein "../", kein Schreiben durch Symlinks hindurch
    archive_write_disk_set_options(w, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
    bool ok = true;
    qint64 before = j.done;
    while (ok && !j.cancel) {
        archive_entry *e;
        int rc = archive_read_next_header(a, &e);
        if (rc == ARCHIVE_EOF) break;
        if (rc < ARCHIVE_WARN) { ok = false; j.fail(base(file), QString::fromUtf8(archive_error_string(a))); break; }
        auto type = archive_entry_filetype(e);
        QString n = entryName(e);
        if (type != AE_IFREG && type != AE_IFDIR && type != AE_IFLNK && !archive_entry_hardlink(e)) { j.fail(n, L("Special file skipped")); continue; }
        archive_entry_copy_pathname(e, enc(root + '/' + n));
        if (auto h = archive_entry_hardlink(e)) archive_entry_copy_hardlink(e, enc(root + '/' + QFile::decodeName(h)));
        archive_entry_set_perm(e, archive_entry_perm(e) & 0777);
        if (archive_write_header(w, e) < ARCHIVE_WARN) { ok = false; j.fail(n, QString::fromUtf8(archive_error_string(w))); break; }
        const void *buf; size_t len; la_int64_t off;
        while (!j.cancel && (rc = archive_read_data_block(a, &buf, &len, &off)) == ARCHIVE_OK) {
            if (archive_write_data_block(w, buf, len, off) < ARCHIVE_WARN) { ok = false; j.fail(n, QString::fromUtf8(archive_error_string(w))); break; }
            j.done = before + archive_filter_bytes(a, -1);
        }
        if (ok && rc < ARCHIVE_WARN) { ok = false; j.fail(n, QString::fromUtf8(archive_error_string(a))); }
        if (ok && archive_write_finish_entry(w) < ARCHIVE_WARN) { ok = false; j.fail(n, QString::fromUtf8(archive_error_string(w))); }
    }
    archive_read_free(a);
    if (archive_write_close(w) < ARCHIVE_WARN) ok = false;
    archive_write_free(w);
    if (!ok || j.cancel) { removeTree(tmp, nullptr); return; }
    // Genau ein Ordner im Archiv? Dann nicht doppelt verschachteln.
    auto kids = QDir(tmp).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    QString from = tmp, name = base(file);
    if (kids.size() == 1) { from = join(tmp, kids[0]); name = kids[0]; }
    else { int d = name.lastIndexOf('.'); if (d > 0) name = name.left(d); if (name.endsWith(".tar")) name.chop(4); }
    name = uniqueName(destDir, name, QFileInfo(from).isDir());
    if (renameSafe(enc(from), enc(join(destDir, name))) != 0) { j.fail(name, why()); return; }
    if (from != tmp) rmdir(enc(tmp));
    emit ops->created(join(destDir, name));
}
void Ops::unzip(const QStringList &files, const QString &destDir) {
    start(title(files, L("Extract “%1”"), L("Extract %1 archives")), [=, this](Job &j) {
        for (auto &f : files) j.total += QFileInfo(f).size();
        for (auto &f : files) { if (j.cancel || isBucket(join(destDir, base(f)), j)) break; unzipOne(f, destDir, j, this); }
    });
}
