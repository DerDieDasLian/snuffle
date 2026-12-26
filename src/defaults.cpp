#undef signals
#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#define signals Q_SIGNALS
#include "defaults.h"
#include "i18n.h"
#include "portal.h"
#include "settings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
namespace {
const char *dirType = "inode/directory", *desktop = "snuffle.desktop", *key = "org.freedesktop.impl.portal.FileChooser";
QString data() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation); }
QString config() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation); }
QString service(const char *name) { return data() + "/dbus-1/services/" + name + ".service"; }
QString read(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
QString write(const QString &p, const QString &t) { QDir().mkpath(p.section('/', 0, -2)); QSaveFile f(p); return f.open(QIODevice::WriteOnly) && f.write(t.toUtf8()) >= 0 && f.commit() ? QString() : p + ": " + f.errorString(); }
QString addService(const char *name) {
    QString old = read(service(name)); if (!old.isEmpty() && !old.contains("--service")) return L("“%1” already exists and belongs to another program.").arg(service(name));
    return write(service(name), QString("[D-BUS Service]\nName=%1\nExec=\"%2\" --service\n").arg(name, QCoreApplication::applicationFilePath()));
}
void dropService(const char *name) { if (read(service(name)).contains("--service")) QFile::remove(service(name)); }
void reloadBus() {
    GError *e = nullptr; GDBusConnection *b = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &e); if (!b) { g_error_free(e); return; }
    if (GVariant *r = g_dbus_connection_call_sync(b, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ReloadConfig", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, nullptr)) g_variant_unref(r);
    g_object_unref(b);
}
QString defaultId() { GAppInfo *a = g_app_info_get_default_for_type(dirType, FALSE); QString r = a ? QString::fromUtf8(g_app_info_get_id(a)) : QString(); if (a) g_object_unref(a); return r; }
QString makeDefault(const QString &id) {
    GDesktopAppInfo *a = g_desktop_app_info_new(id.toUtf8().constData()); if (!a) return L("Snuffle is not installed as an app yet. Run “make install” first.");
    GError *e = nullptr; g_app_info_set_as_default_for_type(G_APP_INFO(a), dirType, &e); g_object_unref(a);
    QString r = e ? QString::fromUtf8(e->message) : QString(); if (e) g_error_free(e); return r;
}
// Das Portal nimmt genau eine Datei: die erste, die es findet. Darum gilt hier dieselbe Reihenfolge.
QStringList names() { QStringList l; for (auto &d : qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().split(':', Qt::SkipEmptyParts)) if (!d.contains('/')) l << d + "-portals.conf"; return l << "portals.conf"; }
QString activeConfig() {
    QStringList dirs{config()}; dirs += qEnvironmentVariable("XDG_CONFIG_DIRS", "/etc/xdg").split(':', Qt::SkipEmptyParts); dirs << "/etc" << data(); dirs += qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share").split(':', Qt::SkipEmptyParts);
    for (auto &d : dirs) for (auto &n : names()) if (QString p = d + "/xdg-desktop-portal/" + n; QFile::exists(p)) return p;
    return {};
}
}
namespace Defaults {
bool folders() { return defaultId() == desktop; }
QString setFolders(bool on) {
    QSettings s;
    if (on) { QString was = defaultId(); QString e = makeDefault(desktop); if (e.isEmpty() && was != desktop) s.setValue("prevFolders", was); return e; }
    if (QString was = s.value("prevFolders").toString(); !was.isEmpty() && makeDefault(was).isEmpty()) return {};
    g_app_info_reset_type_associations(dirType); return {};
}
bool reveal() { return read(service("org.freedesktop.FileManager1")).contains("--service"); }
QString setReveal(bool on) {
    QString e; if (on) e = addService("org.freedesktop.FileManager1"); else dropService("org.freedesktop.FileManager1");
    if (e.isEmpty()) { Settings::self()->set("revealHere", on); reloadBus(); } return e;
}
QString portalConfig(const QString &old, bool on, const QString &before, QString *replaced) {
    QStringList l = old.split('\n'); int group = -1, at = -1; bool in = false;
    for (int i = 0; i < l.size(); ++i) { QString t = l[i].trimmed(); if (t.startsWith('[')) { in = t == "[preferred]"; if (in) group = i; } else if (in && t.section('=', 0, 0).trimmed() == key) at = i; }
    if (on) {
        if (at >= 0) { QString v = l[at].section('=', 1).trimmed(); if (v.section(';', 0, 0) == "snuffle") return old; if (replaced) *replaced = l[at]; l[at] = QString(key) + "=snuffle;" + (v == "none" ? "" : v); }
        else if (group >= 0) { QString def; for (int i = group + 1; i < l.size() && !l[i].trimmed().startsWith('['); ++i) if (l[i].section('=', 0, 0).trimmed() == "default") def = l[i].section('=', 1).trimmed(); l.insert(group + 1, QString(key) + "=snuffle;" + (def == "none" ? "" : def)); }
        else { while (!l.isEmpty() && l.last().isEmpty()) l.removeLast(); l << "[preferred]" << QString(key) + "=snuffle;gtk;" << ""; }
    } else if (at >= 0 && l[at].contains("snuffle")) { if (before.isEmpty()) l.removeAt(at); else l[at] = before; }
    return l.join('\n');
}
bool chooser() { return read(service(portalName)).contains("--service") && portalConfig(read(activeConfig()), true, {}, nullptr) == read(activeConfig()) && !activeConfig().isEmpty(); }
QString setChooser(bool on) {
    QSettings s; const QString portal = data() + "/xdg-desktop-portal/portals/snuffle.portal", from = activeConfig(), own = config() + "/xdg-desktop-portal/";
    if (!on) {
        const QString file = s.value("portalFile").toString(); QString old = read(file);
        if (!old.isEmpty()) { QString now = portalConfig(old, false, s.value("portalBefore").toString(), nullptr); if (s.value("portalMade").toBool() && (now.trimmed() == s.value("portalCopy").toString().trimmed() || now.trimmed() == "[preferred]")) QFile::remove(file); else if (QString e = write(file, now); !e.isEmpty()) return e; }
        QFile::remove(portal); dropService(portalName); for (auto k : {"portalFile", "portalBefore", "portalMade", "portalCopy"}) s.remove(k); reloadBus(); return {};
    }
    if (chooser()) return addService(portalName); // schon an, nur den Programmpfad auffrischen
    const bool mine = from.startsWith(own); const QString file = mine ? from : own + (from.isEmpty() ? names().first() : from.section('/', -1)), old = read(from); QString was;
    if (QString e = addService(portalName); !e.isEmpty()) return e;
    if (QString e = write(portal, QString("[portal]\nDBusName=%1\nInterfaces=%2;\n").arg(portalName, key)); !e.isEmpty()) return e;
    if (QString e = write(file, portalConfig(old, true, {}, &was)); !e.isEmpty()) return e;
    s.setValue("portalFile", file); s.setValue("portalBefore", was); s.setValue("portalMade", !mine); s.setValue("portalCopy", mine ? QString() : portalConfig(old, false, {}, nullptr)); reloadBus();
    return {};
}
void restartPortal() { QProcess::startDetached("systemctl", {"--user", "try-restart", "xdg-desktop-portal.service"}); }
}
