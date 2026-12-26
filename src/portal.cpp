#undef signals
#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#define signals Q_SIGNALS
#include "portal.h"
#include "chooser.h"
#include "settings.h"
#include <QApplication>
#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QUrl>
namespace {
const char *xml = R"(<node>
<interface name="org.freedesktop.impl.portal.FileChooser">
<method name="OpenFile"><arg type="o" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="a{sv}" direction="in"/><arg type="u" direction="out"/><arg type="a{sv}" direction="out"/></method>
<method name="SaveFile"><arg type="o" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="a{sv}" direction="in"/><arg type="u" direction="out"/><arg type="a{sv}" direction="out"/></method>
<method name="SaveFiles"><arg type="o" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="a{sv}" direction="in"/><arg type="u" direction="out"/><arg type="a{sv}" direction="out"/></method>
</interface>
<interface name="org.freedesktop.impl.portal.Request"><method name="Close"/></interface>
<interface name="org.freedesktop.FileManager1">
<method name="ShowFolders"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
<method name="ShowItems"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
<method name="ShowItemProperties"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
</interface></node>)";
GDBusNodeInfo *info; int busy = 0; QTimer *idle;
void rest() { if (!busy) idle->start(); }
QString str(GVariant *o, const char *k) { const char *s = nullptr; return g_variant_lookup(o, k, "&s", &s) ? QString::fromUtf8(s) : QString(); }
bool flag(GVariant *o, const char *k) { gboolean b = FALSE; g_variant_lookup(o, k, "b", &b); return b; }
QString path(GVariant *o, const char *k) { GVariant *v = g_variant_lookup_value(o, k, G_VARIANT_TYPE_BYTESTRING); if (!v) return {}; gsize n; auto *d = static_cast<const char *>(g_variant_get_fixed_array(v, &n, 1)); QString r = QFile::decodeName(QByteArray(d, qstrnlen(d, n))); g_variant_unref(v); return r; }
ChooserFilter filterOf(GVariant *v) {
    ChooserFilter f; const char *n; GVariantIter *it; guint k; const char *x; g_variant_get(v, "(&sa(us))", &n, &it); f.name = QString::fromUtf8(n);
    while (g_variant_iter_next(it, "(u&s)", &k, &x)) f.rules << std::pair<uint, QString>{k, QString::fromUtf8(x)};
    g_variant_iter_free(it); return f;
}
void choose(const QString &method, GVariant *args, GDBusMethodInvocation *inv, GDBusConnection *bus) {
    const char *handle, *app, *parent, *title; GVariant *o; g_variant_get(args, "(&o&s&s&s@a{sv})", &handle, &app, &parent, &title, &o);
    ChooserRequest r; using M = ChooserRequest;
    r.title = QString::fromUtf8(title); r.accept = str(o, "accept_label"); r.dir = path(o, "current_folder"); r.name = str(o, "current_name"); r.multiple = flag(o, "multiple");
    r.mode = method == "SaveFile" ? M::Save : method == "SaveFiles" ? M::SaveMany : flag(o, "directory") ? M::Folder : M::Open;
    if (QString f = path(o, "current_file"); !f.isEmpty()) { r.dir = f.section('/', 0, -2); r.name = f.section('/', -1); }
    r.name = r.name.section('/', -1);
    if (*app) if (GDesktopAppInfo *a = g_desktop_app_info_new((QByteArray(app) + ".desktop").constData())) { r.app = QString::fromUtf8(g_app_info_get_display_name(G_APP_INFO(a))); g_object_unref(a); }
    QList<GVariant *> raw; // die Filter gehen unveraendert zurueck
    if (GVariant *l = g_variant_lookup_value(o, "filters", G_VARIANT_TYPE("a(sa(us))"))) { for (gsize i = 0; i < g_variant_n_children(l); ++i) { raw << g_variant_get_child_value(l, i); r.filters << filterOf(raw.last()); } g_variant_unref(l); }
    if (GVariant *c = g_variant_lookup_value(o, "current_filter", G_VARIANT_TYPE("(sa(us))"))) { for (int i = 0; i < raw.size(); ++i) if (g_variant_equal(raw[i], c)) r.filter = i; if (raw.isEmpty()) { raw << g_variant_ref(c); r.filters << filterOf(c); } g_variant_unref(c); }
    if (GVariant *l = g_variant_lookup_value(o, "files", G_VARIANT_TYPE("aay"))) { for (gsize i = 0; i < g_variant_n_children(l); ++i) { GVariant *x = g_variant_get_child_value(l, i); r.files << QFile::decodeName(g_variant_get_bytestring(x)); g_variant_unref(x); } g_variant_unref(l); }
    if (GVariant *l = g_variant_lookup_value(o, "choices", G_VARIANT_TYPE("a(ssa(ss)s)"))) {
        GVariantIter it; g_variant_iter_init(&it, l); const char *id, *lab, *cur; GVariantIter *op;
        while (g_variant_iter_next(&it, "(&s&sa(ss)&s)", &id, &lab, &op, &cur)) { ChooserChoice c{QString::fromUtf8(id), QString::fromUtf8(lab), {}, QString::fromUtf8(cur)}; const char *a, *b; while (g_variant_iter_next(op, "(&s&s)", &a, &b)) c.options << std::pair{QString::fromUtf8(a), QString::fromUtf8(b)}; g_variant_iter_free(op); r.choices << c; }
        g_variant_unref(l);
    }
    ++busy; idle->stop();
    auto *d = new Chooser(r); d->setAttribute(Qt::WA_DeleteOnClose);
    static const GDBusInterfaceVTable close = {[](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *, GDBusMethodInvocation *i, gpointer p) {
        auto g = *static_cast<QPointer<Chooser> *>(p); g_dbus_method_invocation_return_value(i, nullptr); if (g) QMetaObject::invokeMethod(g, &QDialog::reject, Qt::QueuedConnection); }, nullptr, nullptr, {}};
    guint id = g_dbus_connection_register_object(bus, handle, g_dbus_node_info_lookup_interface(info, "org.freedesktop.impl.portal.Request"), &close, new QPointer<Chooser>(d), [](gpointer p) { delete static_cast<QPointer<Chooser> *>(p); }, nullptr);
    g_variant_unref(o);
    QObject::connect(d, &QDialog::finished, qApp, [d, inv, bus, id, raw](int code) {
        GVariantBuilder b; g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
        if (code == QDialog::Accepted) {
            GVariantBuilder u; g_variant_builder_init(&u, G_VARIANT_TYPE_STRING_ARRAY); for (auto &p : d->paths()) g_variant_builder_add(&u, "s", QUrl::fromLocalFile(p).toEncoded().constData());
            g_variant_builder_add(&b, "{sv}", "uris", g_variant_builder_end(&u)); g_variant_builder_add(&b, "{sv}", "writable", g_variant_new_boolean(TRUE));
            if (auto c = d->choices(); !c.isEmpty()) { GVariantBuilder l; g_variant_builder_init(&l, G_VARIANT_TYPE("a(ss)")); for (auto &x : c) g_variant_builder_add(&l, "(ss)", x.id.toUtf8().constData(), x.value.toUtf8().constData()); g_variant_builder_add(&b, "{sv}", "choices", g_variant_builder_end(&l)); }
            if (int i = d->filter(); i >= 0 && i < raw.size()) g_variant_builder_add(&b, "{sv}", "current_filter", raw[i]);
        }
        g_dbus_method_invocation_return_value(inv, g_variant_new("(ua{sv})", code == QDialog::Accepted ? 0u : 1u, &b));
        for (auto *x : raw) g_variant_unref(x);
        if (id) g_dbus_connection_unregister_object(bus, id);
        --busy; rest();
    });
    d->show(); d->raise(); d->activateWindow();
}
void reveal(const QString &method, GVariant *args) {
    GVariantIter *it; const char *u, *startup; g_variant_get(args, "(as&s)", &it, &startup); QSet<QString> seen;
    while (g_variant_iter_next(it, "&s", &u)) {
        QString p = QUrl(QString::fromUtf8(u)).toLocalFile(); while (p.size() > 1 && p.endsWith('/')) p.chop(1);
        QString dir = method == "ShowFolders" ? p : p.section('/', 0, -2); if (p.isEmpty() || seen.contains(dir) || seen.size() >= 5) continue; // je Ordner ein Fenster
        seen << dir; QStringList a; if (method != "ShowFolders") a << "--select"; QProcess::startDetached(QCoreApplication::applicationFilePath(), a << p);
    }
    g_variant_iter_free(it);
}
void call(GDBusConnection *bus, const char *, const char *, const char *iface, const char *method, GVariant *args, GDBusMethodInvocation *inv, gpointer) {
    if (!qstrcmp(iface, "org.freedesktop.FileManager1")) { reveal(method, args); g_dbus_method_invocation_return_value(inv, nullptr); rest(); }
    else choose(method, args, inv, bus);
}
}
bool startService() {
    GError *e = nullptr; GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &e);
    if (!bus) { qWarning("%s", e->message); g_error_free(e); return false; }
    QApplication::setQuitOnLastWindowClosed(false);
    idle = new QTimer(qApp); idle->setSingleShot(true); idle->setInterval(20000); QObject::connect(idle, &QTimer::timeout, qApp, &QCoreApplication::quit); // belegt sonst unnoetig Speicher
    info = g_dbus_node_info_new_for_xml(xml, nullptr); static const GDBusInterfaceVTable v = {call, nullptr, nullptr, {}};
    if (!g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", g_dbus_node_info_lookup_interface(info, "org.freedesktop.impl.portal.FileChooser"), &v, nullptr, nullptr, nullptr)
        || !g_dbus_connection_register_object(bus, "/org/freedesktop/FileManager1", g_dbus_node_info_lookup_interface(info, "org.freedesktop.FileManager1"), &v, nullptr, nullptr, nullptr)) return false;
    g_bus_own_name_on_connection(bus, portalName, G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
    if (cfgB("revealHere")) g_bus_own_name_on_connection(bus, "org.freedesktop.FileManager1", G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
    rest();
    return true;
}
