#include "dirmodel.h"
#include "i18n.h"
#include "marks.h"
#include "tags.h"
#include <QStandardPaths>
#include <QDir>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLibrary>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QUrl>
#include <cmath>
#include <cstdio>
#undef signals // GLib benutzt das Wort als Namen
#include <gio/gio.h>
static QPainterPath smooth(const QList<QPointF> &p) { QPainterPath s; if (p.isEmpty()) return s; s.moveTo(p[0]); for (int i = 1; i + 1 < p.size(); ++i) s.quadTo(p[i], (p[i] + p[i + 1]) / 2); s.lineTo(p.size() > 1 ? p.last() : p[0] + QPointF(0.01, 0)); return s; }
static QList<QPointF> head(QPointF a, QPointF b, double w) { const double g = std::atan2(b.y() - a.y(), b.x() - a.x()), l = qMin(std::hypot(b.x() - a.x(), b.y() - a.y()) * 0.6, w * 6); return {b - QPointF(std::cos(g - 0.5) * l, std::sin(g - 0.5) * l), b, b - QPointF(std::cos(g + 0.5) * l, std::sin(g + 0.5) * l)}; }
void Mark::paint(QPainter &p, const QRectF &on) const {
    if (pts.isEmpty()) return;
    QList<QPointF> q; for (auto &x : pts) q << QPointF(on.x() + x.x() * on.width(), on.y() + x.y() * on.height());
    const double w = qMax(1.0, width * on.width()); p.save(); p.setRenderHint(QPainter::Antialiasing); p.setBrush(Qt::NoBrush); p.setPen(QPen(color, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); const QRectF box = QRectF(q.first(), q.last()).normalized();
    switch (kind) {
    case Pen: p.drawPath(smooth(q)); break;
    case Marker: { QColor c = color; c.setAlphaF(0.4f); p.setPen(QPen(c, w * 5, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin)); p.drawPath(smooth(q)); break; }
    case Arrow: { p.drawLine(q.first(), q.last()); const auto h = head(q.first(), q.last(), w); p.drawPolyline(h.constData(), h.size()); break; }
    case Rect: p.drawRect(box); break;
    case Ellipse: p.drawEllipse(box); break;
    case Text: { QFont f("Inter"); f.setPixelSize(qMax(4, qRound(w * 7))); f.setWeight(QFont::DemiBold); p.setFont(f); p.setPen(color); p.drawText(QRectF(q[0], QSizeF(on.right() - q[0].x(), on.bottom() - q[0].y() + 4 * w)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text); break; }
    case Highlight: { QColor c = color; c.setAlphaF(0.4f); for (int i = 0; i + 1 < q.size(); i += 2) p.fillRect(QRectF(q[i], q[i + 1]).normalized(), c); break; }
    }
    p.restore();
}
QJsonObject Mark::json() const { QJsonArray a; for (auto &x : pts) { a << x.x() << x.y(); } return {{"kind", kind}, {"page", page}, {"pts", a}, {"color", color.name()}, {"width", width}, {"text", text}}; }
Mark Mark::from(const QJsonObject &o) { Mark m; m.kind = Kind(qBound(0, o["kind"].toInt(), 6)); m.page = o["page"].toInt(); const auto a = o["pts"].toArray(); for (int i = 0; i + 1 < a.size(); i += 2) m.pts << QPointF(a[i].toDouble(), a[i + 1].toDouble()); m.color = QColor(o["color"].toString()); m.width = o["width"].toDouble(); m.text = o["text"].toString(); return m; }
void Edit::apply(QImage &i) const {
    if (i.isNull()) return;
    switch (kind) {
    case Draw: { if (i.format() != QImage::Format_ARGB32_Premultiplied && i.format() != QImage::Format_RGB32) i = i.convertToFormat(i.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32); i.setDevicePixelRatio(1); QPainter p(&i); mark.paint(p, QRectF(i.rect())); break; }
    case Rotate: i = i.transformed(QTransform().rotate(90 * n)); break;
    case Flip:
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        i = i.flipped(n ? Qt::Vertical : Qt::Horizontal); break;
#else
        i = i.mirrored(!n, n); break;
#endif
    case Crop: { const QRect r = QRectF(crop.x() * i.width(), crop.y() * i.height(), crop.width() * i.width(), crop.height() * i.height()).toRect().intersected(i.rect()); if (r.width() > 0 && r.height() > 0) i = i.copy(r); break; }
    case Resize: i = i.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); break;
    }
}
// ---- poppler-glib, erst bei Bedarf geladen
namespace {
struct Box { double x1, y1, x2, y2; }; struct Point { double x, y; }; struct Quad { Point p[4]; }; struct Color { guint16 r, g, b; }; struct FontDesc { char *name; double size; int stretch, weight, style; }; struct FieldMap { Box area; void *field; };
struct Pop {
    void *(*open)(const char *, const char *, GError **); int (*count)(void *); void *(*page)(void *, int); void (*size)(void *, double *, double *); gboolean (*save)(void *, const char *, GError **);
    char *(*selText)(void *, int, Box *); GList *(*selRegion)(void *, double, int, Box *); void (*regionFree)(GList *); GList *(*find)(void *, const char *); void (*rectFree)(void *);
    void (*add)(void *, void *); void (*color)(void *, Color *); void (*border)(void *, double); void (*contents)(void *, const char *); void (*opacity)(void *, double);
    void *(*highlight)(void *, Box *, GArray *); void *(*square)(void *, Box *); void *(*circle)(void *, Box *); void *(*free)(void *, Box *); void (*font)(void *, FontDesc *); void (*fontColor)(void *, Color *); FontDesc *(*fontNew)(const char *); void (*fontFree)(FontDesc *);
    void *(*ink)(void *, Box *); void (*inkList)(void *, void **, gsize); void *(*path)(Point *, gsize); void (*pathFree)(void *);
    GList *(*fields)(void *); void (*fieldsFree)(GList *); int (*fType)(void *); int (*fId)(void *); gboolean (*fLocked)(void *); int (*bType)(void *); gboolean (*bGet)(void *); void (*bSet)(void *, gboolean); int (*tType)(void *); char *(*tGet)(void *); void (*tSet)(void *, const char *);
    int (*cCount)(void *); char *(*cItem)(void *, int); gboolean (*cIs)(void *, int); void (*cSelect)(void *, int); void (*cClear)(void *); void *(*fieldAt)(void *, int); char *(*fName)(void *); bool ok = false;
};
const Pop &pop() {
    static const Pop a = [] {
        Pop x; static QLibrary l("poppler-glib", 8); l.setLoadHints(QLibrary::PreventUnloadHint); bool good = l.load();
        auto r = [&](auto &f, const char *n) { f = good ? reinterpret_cast<std::decay_t<decltype(f)>>(l.resolve((QByteArray("poppler_") + n).constData())) : nullptr; if (!f) good = false; };
        r(x.open, "document_new_from_file"); r(x.count, "document_get_n_pages"); r(x.page, "document_get_page"); r(x.size, "page_get_size"); r(x.save, "document_save"); r(x.selText, "page_get_selected_text"); r(x.selRegion, "page_get_selection_region"); r(x.regionFree, "page_selection_region_free"); r(x.find, "page_find_text"); r(x.rectFree, "rectangle_free");
        r(x.add, "page_add_annot"); r(x.color, "annot_set_color"); r(x.border, "annot_set_border_width"); r(x.contents, "annot_set_contents"); r(x.opacity, "annot_markup_set_opacity"); r(x.highlight, "annot_text_markup_new_highlight"); r(x.square, "annot_square_new"); r(x.circle, "annot_circle_new"); r(x.free, "annot_free_text_new"); r(x.font, "annot_free_text_set_font_desc"); r(x.fontColor, "annot_free_text_set_font_color"); r(x.fontNew, "font_description_new"); r(x.fontFree, "font_description_free");
        r(x.ink, "annot_ink_new"); r(x.inkList, "annot_ink_set_ink_list"); r(x.path, "path_new_from_array"); r(x.pathFree, "path_free"); r(x.fields, "page_get_form_field_mapping"); r(x.fieldsFree, "page_free_form_field_mapping"); r(x.fType, "form_field_get_field_type"); r(x.fId, "form_field_get_id"); r(x.fLocked, "form_field_is_read_only"); r(x.bType, "form_field_button_get_button_type"); r(x.bGet, "form_field_button_get_state"); r(x.bSet, "form_field_button_set_state");
        r(x.tType, "form_field_text_get_text_type"); r(x.tGet, "form_field_text_get_text"); r(x.tSet, "form_field_text_set_text"); r(x.cCount, "form_field_choice_get_n_items"); r(x.cItem, "form_field_choice_get_item"); r(x.cIs, "form_field_choice_is_item_selected"); r(x.cSelect, "form_field_choice_select_item"); r(x.cClear, "form_field_choice_unselect_all"); r(x.fieldAt, "document_get_form_field"); r(x.fName, "form_field_get_name");
        x.ok = good; return x;
    }();
    return a;
}
QString take(char *s) { QString r = QString::fromUtf8(s); g_free(s); return r; }
}
QJsonObject pdfTool(const QJsonObject &in) {
    auto &a = pop(); auto bad = [](const QString &e) { return QJsonObject{{"error", e}}; };
    if (!a.ok) return bad(L("Editing PDF files needs “poppler-glib” 25.06 or newer"));
    GError *err = nullptr; void *doc = a.open(QUrl::fromLocalFile(in["file"].toString()).toEncoded().constData(), nullptr, &err);
    if (!doc) { QString e = err ? QString::fromUtf8(err->message) : QString(); g_clear_error(&err); return bad(e); }
    const int n = a.count(doc); const QString op = in["op"].toString(); QJsonObject out; QHash<int, void *> pages;
    auto page = [&](int i) { if (!pages.contains(i)) pages[i] = i >= 0 && i < n ? a.page(doc, i) : nullptr; return pages[i]; }; auto size = [&](int i) { double w = 1, h = 1; if (page(i)) a.size(page(i), &w, &h); return QSizeF(w, h); };
    auto rel = [](double v, double all) { return v / all; };
    if (op == "select") {
        const int i = in["page"].toInt(); if (void *g = page(i)) { const QSizeF s = size(i); Box b{in["x1"].toDouble() * s.width(), in["y1"].toDouble() * s.height(), in["x2"].toDouble() * s.width(), in["y2"].toDouble() * s.height()};
            out["text"] = take(a.selText(g, 0, &b)); QJsonArray r; GList *l = a.selRegion(g, 1.0, 0, &b); for (GList *k = l; k; k = k->next) { auto *x = static_cast<Box *>(k->data); r << rel(x->x1, s.width()) << rel(x->y1, s.height()) << rel(x->x2, s.width()) << rel(x->y2, s.height()); } a.regionFree(l); out["rects"] = r; }
    } else if (op == "find") {
        const QByteArray t = in["text"].toString().toUtf8(); QJsonArray hits; for (int i = 0; i < n && hits.size() < 2000; ++i) { const QSizeF s = size(i); GList *l = page(i) ? a.find(page(i), t.constData()) : nullptr; // Ursprung unten links
            for (GList *k = l; k; k = k->next) { auto *x = static_cast<Box *>(k->data); hits << QJsonArray{i, rel(x->x1, s.width()), 1 - rel(qMax(x->y1, x->y2), s.height()), rel(x->x2, s.width()), 1 - rel(qMin(x->y1, x->y2), s.height())}; } g_list_free_full(l, a.rectFree); g_object_unref(pages.take(i)); }
        out["hits"] = hits;
    } else if (op == "fields") {
        QJsonArray r; for (int i = 0; i < n && r.size() < 3000; ++i) { const QSizeF s = size(i); GList *l = page(i) ? a.fields(page(i)) : nullptr;
            for (GList *k = l; k; k = k->next) { auto *m = static_cast<FieldMap *>(k->data); void *f = m->field; if (a.fLocked(f)) continue; const int t = a.fType(f); QJsonObject o{{"id", a.fId(f)}, {"page", i}, {"x1", rel(m->area.x1, s.width())}, {"y1", 1 - rel(m->area.y2, s.height())}, {"x2", rel(m->area.x2, s.width())}, {"y2", 1 - rel(m->area.y1, s.height())}};
                if (t == 1) { if (a.bType(f) == 0) continue; o["type"] = a.bType(f) == 2 ? "radio" : "check"; o["value"] = bool(a.bGet(f)); o["group"] = take(a.fName(f)); } else if (t == 2) { if (a.tType(f) == 2) continue; o["type"] = a.tType(f) == 1 ? "lines" : "text"; o["value"] = take(a.tGet(f)); }
                else if (t == 3) { QJsonArray c; int now = -1; for (int j = 0; j < a.cCount(f); ++j) { c << take(a.cItem(f, j)); if (a.cIs(f, j)) now = j; } o["type"] = "choice"; o["items"] = c; o["value"] = now; }
                else continue;
                r << o; }
            a.fieldsFree(l); g_object_unref(pages.take(i)); }
        out["fields"] = r;
    } else if (op == "apply") {
        const auto vals = in["values"].toObject(); for (auto it = vals.begin(); it != vals.end(); ++it) { void *f = a.fieldAt(doc, it.key().toInt()); if (!f) continue; const int t = a.fType(f); if (t == 1) a.bSet(f, it->toBool()); else if (t == 2) a.tSet(f, it->toString().toUtf8().constData()); else if (t == 3) { a.cClear(f); if (it->toInt() >= 0) a.cSelect(f, it->toInt()); } g_object_unref(f); }
        for (auto v : in["marks"].toArray()) {
            const Mark m = Mark::from(v.toObject()); void *g = page(m.page); if (!g || m.pts.isEmpty()) continue; const QSizeF s = size(m.page); auto pt = [&](QPointF q) { return Point{q.x() * s.width(), (1 - q.y()) * s.height()}; };
            double x1 = 1e9, y1 = 1e9, x2 = -1e9, y2 = -1e9; for (auto &q : m.pts) { Point p = pt(q); x1 = qMin(x1, p.x); y1 = qMin(y1, p.y); x2 = qMax(x2, p.x); y2 = qMax(y2, p.y); }
            const double w = qMax(0.5, m.width * s.width()), pad = m.kind == Mark::Marker ? w * 3 : m.kind == Mark::Arrow ? w * 5 : w; Color c{guint16(m.color.red() * 257), guint16(m.color.green() * 257), guint16(m.color.blue() * 257)}; void *n = nullptr;
            if (m.kind == Mark::Highlight) { Box b{x1, y1, x2, y2}; GArray *q = g_array_new(FALSE, FALSE, sizeof(Quad)); for (int i = 0; i + 1 < m.pts.size(); i += 2) { Point u = pt(m.pts[i]), d = pt(m.pts[i + 1]); Quad k{{{u.x, u.y}, {d.x, u.y}, {u.x, d.y}, {d.x, d.y}}}; g_array_append_val(q, k); } n = a.highlight(doc, &b, q); g_array_free(q, TRUE); a.color(n, &c); a.opacity(n, 0.5); a.add(g, n); }
            else if (m.kind == Mark::Rect || m.kind == Mark::Ellipse) { Box b{x1 - w / 2, y1 - w / 2, x2 + w / 2, y2 + w / 2}; n = m.kind == Mark::Rect ? a.square(doc, &b) : a.circle(doc, &b); a.color(n, &c); a.border(n, w); a.add(g, n); }
            else if (m.kind == Mark::Text) { const double pts = w * 7; const int lines = m.text.count('\n') + 1; int longest = 1; for (auto &t : m.text.split('\n')) longest = qMax(longest, int(t.size())); Box b{x1, y1 - pts * 1.35 * lines - 4, qMin(s.width(), x1 + longest * pts * 0.68 + 8), y1}; n = a.free(doc, &b); a.contents(n, m.text.toUtf8().constData()); FontDesc *f = a.fontNew("Sans"); /* erst der Text, dann die Schrift: sonst fehlen Umlaute */ f->size = pts; a.font(n, f); a.fontColor(n, &c); a.fontFree(f); a.border(n, 0); a.add(g, n); }
            else { Box b{x1 - pad, y1 - pad, x2 + pad, y2 + pad}; n = a.ink(doc, &b); QList<QList<QPointF>> strokes{m.pts}; std::vector<void *> ps;
                if (m.kind == Mark::Arrow) { QList<QPointF> h; for (auto &q : head({m.pts.first().x() * s.width(), m.pts.first().y() * s.height()}, {m.pts.last().x() * s.width(), m.pts.last().y() * s.height()}, w)) h << QPointF(q.x() / s.width(), q.y() / s.height()); strokes = {{m.pts.first(), m.pts.last()}, h}; }
                for (auto &st : strokes) { std::vector<Point> v; for (auto &q : st) v.push_back(pt(q)); if (v.size() == 1) v.push_back({v[0].x + 0.1, v[0].y}); /* uebernimmt den Speicher */ ps.push_back(a.path(static_cast<Point *>(g_memdup2(v.data(), v.size() * sizeof(Point))), v.size())); }
                a.color(n, &c); a.border(n, m.kind == Mark::Marker ? w * 5 : w); if (m.kind == Mark::Marker) a.opacity(n, 0.4); a.add(g, n); a.inkList(n, ps.data(), ps.size()); for (auto *q : ps) a.pathFree(q); }
            if (n) g_object_unref(n);
        }
        if (!a.save(doc, QUrl::fromLocalFile(in["out"].toString()).toEncoded().constData(), &err)) { out = bad(err ? QString::fromUtf8(err->message) : QString("?")); g_clear_error(&err); }
    }
    for (auto *p : pages) if (p) g_object_unref(p);
    g_object_unref(doc); return out;
}
int pdfToolMain() { QFile i, o; if (!i.open(stdin, QIODevice::ReadOnly) || !o.open(stdout, QIODevice::WriteOnly)) return 1; o.write(QJsonDocument(pdfTool(QJsonDocument::fromJson(i.readAll()).object())).toJson(QJsonDocument::Compact)); return 0; }
QJsonObject runPdfTool(const QJsonObject &in) {
    QProcess p; p.setProcessChannelMode(QProcess::ForwardedErrorChannel); const QString self = qEnvironmentVariable("SNUFFLE_BIN", QCoreApplication::applicationFilePath());
    p.start(self, {"--pdf-tool"}); if (!p.waitForStarted(5000)) return {{"error", p.errorString()}};
    p.write(QJsonDocument(in).toJson(QJsonDocument::Compact)); p.closeWriteChannel();
    if (!p.waitForFinished(60000)) { p.kill(); p.waitForFinished(500); return {{"error", L("This took too long")}}; }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode()) return {{"error", L("The PDF could not be processed")}};
    return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
}
QString replaceFile(const QString &fresh, const QString &given) {
    const QString target = QFileInfo(given).exists() ? QFileInfo(given).canonicalFilePath() : given; // bei Links die echte Datei
    if (QFileInfo(target).exists()) {
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)); // sonst findet Qt keinen Papierkorb
        const auto tags = Tags::read(QFile::encodeName(target)); QFile::setPermissions(fresh, QFile::permissions(target)); if (!tags.isEmpty()) Tags::write(fresh, tags);
        if (!toTrash(target)) { QFile::remove(fresh); return L("The old version could not be moved to the trash, so nothing was changed"); }
    }
    if (QFile::rename(fresh, target)) return {};
    return L("Could not save. The new version is here: %1").arg(fresh);
}
