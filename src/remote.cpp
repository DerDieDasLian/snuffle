// GIO zuerst: dessen Header benutzen "signals" als Bezeichner
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include "i18n.h"
#include "remote.h"
#include <QFile>
#include <QUrl>
namespace {
struct Req { GFile *file; std::function<void(QString, QString)> done; bool wantDefault; };
struct Un { std::function<void(QString)> done; };
QString take(char *s) { QString r = QString::fromUtf8(s); g_free(s); return r; }
QString pathOf(GFile *f) { char *p = g_file_get_path(f); QString r = p ? QFile::decodeName(p) : QString(); g_free(p); return r; }
QString msg(GError *e) {
    QString r = e ? QString::fromUtf8(e->message) : QString();
    if (e && g_error_matches(e, G_IO_ERROR, G_IO_ERROR_FAILED_HANDLED)) r = L("Cancelled");
    g_clear_error(&e);
    return r;
}
void askPw(GMountOperation *op, char *m, char *defUser, char *, GAskPasswordFlags fl, gpointer) {
    QString user = QString::fromUtf8(g_mount_operation_get_username(op) ? g_mount_operation_get_username(op) : defUser), pw;
    if (fl & G_ASK_PASSWORD_ANONYMOUS_SUPPORTED && user == "anonymous") { g_mount_operation_set_anonymous(op, TRUE); g_mount_operation_reply(op, G_MOUNT_OPERATION_HANDLED); return; }
    auto &h = Remote::self()->onPassword;
    if (!h || !h(QString::fromUtf8(m), fl & G_ASK_PASSWORD_NEED_USERNAME, &user, &pw)) { g_mount_operation_reply(op, G_MOUNT_OPERATION_ABORTED); return; }
    g_mount_operation_set_username(op, user.toUtf8());
    g_mount_operation_set_password(op, pw.toUtf8());
    g_mount_operation_set_password_save(op, G_PASSWORD_SAVE_FOR_SESSION);
    g_mount_operation_reply(op, G_MOUNT_OPERATION_HANDLED);
}
void askQ(GMountOperation *op, char *m, char **ch, gpointer) {
    QStringList l;
    for (int i = 0; ch && ch[i]; ++i) l << QString::fromUtf8(ch[i]);
    auto &h = Remote::self()->onQuestion;
    int c = h ? h(QString::fromUtf8(m), l) : -1;
    if (c < 0) { g_mount_operation_reply(op, G_MOUNT_OPERATION_ABORTED); return; }
    g_mount_operation_set_choice(op, c);
    g_mount_operation_reply(op, G_MOUNT_OPERATION_HANDLED);
}
GMountOperation *makeOp() {
    auto *op = g_mount_operation_new();
    g_signal_connect(op, "ask-password", G_CALLBACK(askPw), nullptr);
    g_signal_connect(op, "ask-question", G_CALLBACK(askQ), nullptr);
    return op;
}
void mounted(GObject *src, GAsyncResult *res, gpointer d) {
    auto *r = static_cast<Req *>(d);
    GError *e = nullptr;
    bool ok = g_file_mount_enclosing_volume_finish(G_FILE(src), res, &e);
    if (!ok && g_error_matches(e, G_IO_ERROR, G_IO_ERROR_ALREADY_MOUNTED)) { ok = true; g_clear_error(&e); }
    QString path, err;
    if (ok) {
        if (r->wantDefault) if (GMount *m = g_file_find_enclosing_mount(r->file, nullptr, nullptr)) {
            GFile *l = g_mount_get_default_location(m);
            path = pathOf(l);
            g_object_unref(l); g_object_unref(m);
        }
        if (path.isEmpty()) path = pathOf(r->file);
        if (path.isEmpty()) err = L("The server is connected, but gvfsd-fuse does not provide a path.");
    } else err = msg(e);
    r->done(path, err);
    g_object_unref(r->file);
    delete r;
}
QList<GVolume *> vols;
void changed(GVolumeMonitor *, gpointer, gpointer) { emit Remote::self()->devicesChanged(); }
}
Remote *Remote::self() { static Remote *r = new Remote; return r; }
Remote::Remote() {}
QString Remote::stripPassword(const QString &uri) { QUrl u(uri); u.setPassword({}); return u.toString(QUrl::FullyEncoded); }
void Remote::mount(const QString &uri, std::function<void(QString, QString)> done) {
    QString p = QUrl(uri).path();
    auto *r = new Req{g_file_new_for_uri(stripPassword(uri).toUtf8()), std::move(done), p.isEmpty() || p == "/"};
    auto *op = makeOp();
    g_file_mount_enclosing_volume(r->file, G_MOUNT_MOUNT_NONE, op, nullptr, mounted, r);
    g_object_unref(op);
}
void Remote::unmount(const QString &path, std::function<void(QString)> done) {
    GFile *f = g_file_new_for_path(QFile::encodeName(path));
    GError *e = nullptr;
    GMount *m = g_file_find_enclosing_mount(f, nullptr, &e);
    g_object_unref(f);
    if (!m) return done(msg(e));
    auto *op = makeOp();
    g_mount_unmount_with_operation(m, G_MOUNT_UNMOUNT_NONE, op, nullptr, [](GObject *s, GAsyncResult *res, gpointer d) {
        auto *u = static_cast<Un *>(d);
        GError *e = nullptr;
        g_mount_unmount_with_operation_finish(G_MOUNT(s), res, &e);
        u->done(msg(e));
        delete u;
    }, new Un{std::move(done)});
    g_object_unref(op); g_object_unref(m);
}
QList<Device> Remote::devices() {
    static GVolumeMonitor *mon = nullptr;
    if (!mon) {
        mon = g_volume_monitor_get();
        for (auto s : {"mount-added", "mount-removed", "volume-added", "volume-removed"}) g_signal_connect(mon, s, G_CALLBACK(changed), nullptr);
    }
    for (auto *v : vols) g_object_unref(v);
    vols.clear();
    QList<Device> r;
    GList *l = g_volume_monitor_get_volumes(mon);
    for (GList *i = l; i; i = i->next) {
        auto *v = G_VOLUME(i->data);
        Device d{take(g_volume_get_name(v)), {}, int(vols.size()), false};
        if (GMount *m = g_volume_get_mount(v)) { GFile *f = g_mount_get_root(m); d.path = pathOf(f); d.mounted = true; g_object_unref(f); g_object_unref(m); }
        vols << v;
        r << d;
    }
    g_list_free(l);
    l = g_volume_monitor_get_mounts(mon);
    for (GList *i = l; i; i = i->next) {
        auto *m = G_MOUNT(i->data);
        GVolume *v = g_mount_get_volume(m);
        if (!v && !g_mount_is_shadowed(m)) { GFile *f = g_mount_get_default_location(m); QString p = pathOf(f); if (!p.isEmpty()) r << Device{take(g_mount_get_name(m)), p, -1, true}; g_object_unref(f); }
        if (v) g_object_unref(v);
        g_object_unref(m);
    }
    g_list_free(l);
    return r;
}
void Remote::mountDevice(int id, std::function<void(QString, QString)> done) {
    if (id < 0 || id >= vols.size()) return;
    auto *op = makeOp();
    g_volume_mount(vols[id], G_MOUNT_MOUNT_NONE, op, nullptr, [](GObject *s, GAsyncResult *res, gpointer d) {
        auto *r = static_cast<Req *>(d);
        GError *e = nullptr;
        QString p;
        if (g_volume_mount_finish(G_VOLUME(s), res, &e))
            if (GMount *m = g_volume_get_mount(G_VOLUME(s))) { GFile *f = g_mount_get_root(m); p = pathOf(f); g_object_unref(f); g_object_unref(m); }
        r->done(p, msg(e));
        delete r;
    }, new Req{nullptr, std::move(done), false});
    g_object_unref(op);
}
QList<AppChoice> Remote::appsFor(const QString &path) {
    QList<AppChoice> r;
    char *ct = g_content_type_guess(QFile::encodeName(path), nullptr, 0, nullptr);
    GList *l = g_app_info_get_all_for_type(ct);
    for (GList *i = l; i; i = i->next) r << AppChoice{QString::fromUtf8(g_app_info_get_display_name(G_APP_INFO(i->data))), QString::fromUtf8(g_app_info_get_id(G_APP_INFO(i->data)))};
    g_list_free_full(l, g_object_unref);
    g_free(ct);
    return r;
}
bool Remote::openWith(const QString &id, const QStringList &paths) {
    auto *a = g_desktop_app_info_new(id.toUtf8());
    if (!a) return false;
    GList *files = nullptr;
    for (auto &p : paths) files = g_list_append(files, g_file_new_for_path(QFile::encodeName(p)));
    bool ok = g_app_info_launch(G_APP_INFO(a), files, nullptr, nullptr);
    g_list_free_full(files, g_object_unref);
    g_object_unref(a);
    return ok;
}
