#include "theme.h"
#include "settings.h"
#include <QLibraryInfo>
#include <QVersionNumber>
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QStandardPaths>
#include <QHash>
#include <cmath>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QStyleHints>
#include <QSvgRenderer>
static Theme cur;
const Theme &Theme::get() { return cur; }
static const QHash<QString, QString> &paths() {
    static const QHash<QString, QString> h = {
        {"play", "M8 5l11 7-11 7z"}, {"pencil", "M4 20l1-4.500L16.500 4l3.500 3.500L8.500 19zM14 6.500l3.500 3.500"}, {"hand", "M6 3l12 9.500-5.500.8L9.500 18.500z"}, {"marker", "M9 14l-3 3v3h5l2-2M9 14l7.500-9.500 4 4L13 18zM3 21h4"}, {"arrow", "M5 19L19 5M10 5h9v9"}, {"rect", "M4 6h16v12H4z"}, {"ellipse", "M12 6c5 0 8.500 2.700 8.500 6S17 18 12 18s-8.500-2.700-8.500-6S7 6 12 6z"}, {"letter", "M5 7V5h14v2M12 5v14M9 19h6"}, {"crop", "M7 2v15h15M2 7h15v15"}, {"rotate", "M20 12a8 8 0 1 1-2.500-5.800M20 3v5h-5"}, {"flip", "M12 3v18M9 7l-6 10h6zM15 7l6 10h-6z"}, {"size", "M4 20L20 4M14 4h6v6M10 20H4v-6"}, {"undo", "M8 5L4 9l4 4M4 9h10a5.500 5.500 0 0 1 0 11h-4"}, {"export", "M12 15V4M8 8l4-4 4 4M6 12v8h12v-8"}, {"down", "M12 5v14M6 13l6 6 6-6"}, {"pause", "M8 5v14M16 5v14"}, {"sound", "M4 9.500v5h3.500L12 18.500v-13L7.500 9.500zM15.500 9a4 4 0 0 1 0 6M18 6.500a7.500 7.500 0 0 1 0 11"}, {"mute", "M4 9.500v5h3.500L12 18.500v-13L7.500 9.500zM16 9.500l5 5M21 9.500l-5 5"}, {"fullscreen", "M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"}, {"open", "M10 5H5v14h14v-5M14 4h6v6M20 4l-9 9"},
        {"star", "M12 4l2.500 5.200 5.700.8-4.100 4 1 5.700-5.100-2.700-5.100 2.700 1-5.700-4.100-4 5.700-.8z"}, {"agent", "M5 8h14v11H5zM12 8V4M9 13h.01M15 13h.01M2.500 12v3M21.500 12v3"}, {"menu", "M4 7h16M4 12h16M4 17h10"}, {"back", "M15 18l-6-6 6-6"}, {"forward", "M9 18l6-6-6-6"}, {"up", "M12 19V5M6 11l6-6 6 6"},
        {"split", "M4 5h16v14H4zM12 5v14"}, {"preview", "M4 5h16v14H4zM15 5v14"}, {"sidebar", "M4 5h16v14H4zM9 5v14"},
        {"search", "M11 4a7 7 0 1 0 0 14a7 7 0 1 0 0-14M20 20l-4-4"},
        {"newfolder", "M3 7V5h6l2 2h10v12H3zM12 10v6M9 13h6"}, {"folder", "M3 7V5h6l2 2h10v12H3z"},
        {"home", "M4 11l8-7 8 7v9h-5v-6H9v6H4z"}, {"server", "M4 4h16v7H4zM4 13h16v7H4zM8 7.5h.01M8 16.5h.01"},
        {"db", "M4 6c0-1.7 3.6-3 8-3s8 1.3 8 3-3.6 3-8 3-8-1.3-8-3zM4 6v12c0 1.7 3.6 3 8 3s8-1.3 8-3V6M4 12c0 1.7 3.6 3 8 3s8-1.3 8-3"},
        {"git", "M6 3v12M18 9a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM18 9a9 9 0 0 1-9 9"},
        {"drive", "M3 14h18v6H3zM3 14L6 4h12l3 10M7 17h.01"}, {"trash", "M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"},
        {"close", "M6 6l12 12M18 6L6 18"}, {"plus", "M12 5v14M5 12h14"}, {"download", "M12 4v11M7 10l5 5 5-5M5 20h14"},
        {"doc", "M6 3h8l4 4v14H6zM14 3v4h4"}, {"image", "M4 5h16v14H4zM4 16l5-5 4 4 3-3 4 4M15 9h.01"},
        {"music", "M9 18V5l10-2v13M9 18a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0zM19 16a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z"},
        {"video", "M3 6h13v12H3zM16 11l5-3v8l-5-3z"}, {"desktop", "M3 4h18v12H3zM9 20h6M12 16v4"},
        {"gear", "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.500a2.500 2.500 0 1 0 0 5 2.500 2.500 0 0 0 0-5zM9 14.500a2.500 2.500 0 1 0 0 5 2.500 2.500 0 0 0 0-5z"}, {"eye", "M2.500 12S6 5.500 12 5.500 21.500 12 21.500 12 18 18.500 12 18.500 2.500 12 2.500 12zM12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6z"}, {"terminal", "M3 5h18v14H3zM7 9.500l3 2.500-3 2.500M12.500 15H16"}, {"keyboard", "M2.500 6h19v12h-19zM6 10h.01M10 10h.01M14 10h.01M18 10h.01M7 14h10"}, {"list", "M8 6h13M8 12h13M8 18h13M3.500 6h.01M3.500 12h.01M3.500 18h.01"}, {"palette", "M12 3a9 9 0 0 0 0 18c1.500 0 2-1 1.500-2.200-.6-1.500.3-2.800 2-2.800H18a3 3 0 0 0 3-3c0-5.500-4-10-9-10zM7.500 11.500h.01M10.500 7.500h.01M15 7.800h.01"}, {"table", "M4 5h16v14H4zM4 10h16M10 10v9"}, {"help", "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM9.5 9.5a2.5 2.5 0 1 1 3.5 2.3c-.7.3-1 .8-1 1.7M12 17h.01"}};
    return h;
}
static QPixmap render(const QByteArray &svg, int size, qreal dpr) {
    QPixmap pm(QSize(size, size) * dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QSvgRenderer(svg).render(&p);
    p.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}
QPixmap Theme::pixmap(const QString &n, int size, qreal dpr, QColor c) {
    if (!c.isValid()) c = cur.text;
    QString key = QString("l%1|%2|%3|%4").arg(n).arg(size).arg(dpr).arg(c.rgba());
    QPixmap pm;
    if (!QPixmapCache::find(key, &pm)) {
        pm = render(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%1' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'><path d='%2'/></svg>").arg(c.name(), paths().value(n)).toUtf8(), size, dpr);
        QPixmapCache::insert(key, pm);
    }
    return pm;
}
QIcon Theme::icon(const QString &n, QColor c) {
    QIcon i;
    for (qreal d : {1.0, 2.0}) {
        i.addPixmap(pixmap(n, 18, d, c)); i.addPixmap(pixmap(n, 18, d, c != cur.dim ? c : cur.selText.isValid() ? cur.selText : QColor(Qt::white)), QIcon::Selected); // sonst faerbt Qt ausgewaehlte Symbole ein
        QColor off = cur.dim; off = QColor((off.red() + cur.bar.red()) / 2, (off.green() + cur.bar.green()) / 2, (off.blue() + cur.bar.blue()) / 2);
        i.addPixmap(pixmap(n, 18, d, off), QIcon::Disabled);
    }
    return i;
}
// Datei-Symbole im Stil von macOS: weisses Blatt mit Eselsohr, farbiges Zeichen, bei grossen Symbolen die Endung.
// Stil "Flach": Linien-Symbole in einer Farbe je Dateityp
static QPixmap flatFile(const QString &k, int size, qreal dpr) {
    struct G { const char *dark, *light, *fill, *line; };
    static const char *page = "M6 3h8l4 4v14H6z";
    static const QHash<QString, G> g = {
        {"music", {"#f27ba0", "#b8326a", "", "M9 18V5l10-2v13M9 18a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0zM19 16a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z"}},
        {"image", {"#ffd166", "#8f6400", "M4 5h16v14H4z", "M4 16l5-5 4 4 3-3 4 4M15 9h.01"}},
        {"video", {"#ff9d6c", "#b34a14", "M3 6h13v12H3z", "M16 11l5-3v8l-5-3"}},
        {"archive", {"#d3b48c", "#7d5a2c", "M4 9h16v11H4zM3 4h18v5H3z", "M10 13h4"}},
        {"pdf", {"#ff8278", "#b9322a", page, "M14 3v4h4M9 12h6M9 16h6"}},
        {"code", {"#7cc4f5", "#1c6ba3", "", "M8 7l-5 5 5 5M16 7l5 5-5 5M13.5 5l-3 14"}},
        {"text", {"#a9b5ad", "#5b6a61", page, "M14 3v4h4M9 12h6M9 16h4"}},
        {"exec", {"#8fdc9b", "#1f7a3d", "M3 5h18v14H3z", "M7 9.500l3 2.500-3 2.500M12.500 15H16"}}};
    QString c, fill, line;
    if (k == "dir") { c = (cur.folder.isValid() ? cur.folder : cur.tint).name(); fill = "M3 6.500V5h6.500l2 2.500H21V19H3z"; }
    else { G x = g.value(k, {"#a9b5ad", "#5b6a61", page, "M14 3v4h4"}); c = cur.dark ? x.dark : x.light; fill = x.fill; line = x.line; }
    QString b;
    if (!fill.isEmpty()) b += QString("<path d='%1' fill='%2' fill-opacity='%3'/>").arg(fill, c).arg(k == "dir" ? 0.38 : 0.14);
    if (!line.isEmpty()) b += "<path d='" + line + "' fill='none'/>";
    return render(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' stroke='%1' stroke-width='%2' stroke-linecap='round' stroke-linejoin='round'>%3</svg>").arg(c).arg(size >= 48 ? 1.0 : 1.7).arg(b).toUtf8(), size, dpr);
}
QPainterPath Theme::cookie(const QRectF &r, int n, double a) {
    QPainterPath p; const double R = r.width() / 2;
    for (int i = 0; i <= 180; ++i) { double w = 2 * M_PI * i / 180, q = R * (1 - a + a * std::cos(n * w)); QPointF x(r.center().x() + q * std::sin(w), r.center().y() - q * std::cos(w)); if (i) p.lineTo(x); else p.moveTo(x); }
    p.closeSubpath();
    return p;
}
// Stil "Expressive": jede Dateiart hat eine eigene Form und einen eigenen Farbton
static QPixmap m3File(const QString &k, int size, qreal dpr) {
    if (k == "dir") {
        QColor c = cur.folder.isValid() ? cur.folder : cur.tint;
        return render(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='M2 7.200A3.200 3.200 0 0 1 5.200 4h3.900c.9 0 1.700.4 2.300 1l1.400 1.500h6A3.200 3.200 0 0 1 22 9.700v7.100a3.200 3.200 0 0 1-3.200 3.200H5.200A3.200 3.200 0 0 1 2 16.800z' fill='%1'/></svg>").arg(c.name()).toUtf8(), size, dpr);
    }
    struct G { int hue, sat; const char *shape, *glyph; bool solid; };
    static const QHash<QString, G> g = {
        {"image", {42, 200, "9", "M4 16l5-5 4 4 3-3 4 4M15 8h.01", false}}, {"video", {20, 210, "sq", "M9.500 7l8 5-8 5z", true}},
        {"music", {325, 190, "o", "M9.500 17V7l8-1.700V15M9.500 17a2.200 2.200 0 1 1-4.400 0 2.200 2.200 0 0 1 4.400 0zM17.500 15a2.200 2.200 0 1 1-4.400 0 2.200 2.200 0 0 1 4.400 0z", false}},
        {"archive", {32, 110, "4", "M12 5v3M12 11v2M12 16v3", false}}, {"pdf", {4, 210, "sq", "M7 8h10M7 12h10M7 16h5", false}}, {"code", {212, 200, "6", "M9 7l-5 5 5 5M15 7l5 5-5 5", false}},
        {"text", {-1, 30, "sq", "M7 8h10M7 12h10M7 16h5", false}}, {"exec", {140, 130, "9", "M6 8l4 4-4 4M13 16h5", false}}};
    const G x = g.value(k, {-1, 30, "o", "M8 12h8", false});
    const int hue = x.hue < 0 ? qMax(0, cur.tint.hslHue()) : x.hue;
    const QString fill = QColor::fromHsl(hue, x.sat, cur.dark ? 205 : 215).name(), ink = QColor::fromHsl(hue, qMin(255, x.sat + 20), cur.dark ? 45 : 60).name(), s = x.shape;
    QString shape = s == "o" ? "<circle cx='12' cy='12' r='11'/>" : "<rect x='1.500' y='1.500' width='21' height='21' rx='6.500'/>";
    if (s.size() == 1 && s[0].isDigit()) { const int n = s.toInt(); QString d; const auto pts = Theme::cookie({0.7, 0.7, 22.6, 22.6}, n, n == 4 ? 0.10 : 0.055).toFillPolygon(); for (auto &q : pts) d += QString("%1%2 %3").arg(d.isEmpty() ? "M" : "L").arg(q.x(), 0, 'f', 2).arg(q.y(), 0, 'f', 2); shape = "<path d='" + d + "z'/>"; }
    return render(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><g fill='%1'>%2</g><g transform='translate(12 12) scale(.68) translate(-12 -12)' fill='%5' stroke='%3' stroke-width='%6' stroke-linecap='round' stroke-linejoin='round'><path d='%4'/></g></svg>").arg(fill, shape, ink, x.glyph, x.solid ? ink : "none").arg(size >= 48 ? 2.2 : 2.8).toUtf8(), size, dpr);
}
static const QHash<QString, QString> &glyphs() {
    static const QHash<QString, QString> g = {
        {"music", "<linearGradient id='g' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ff6b93'/><stop offset='1' stop-color='#f72c56'/></linearGradient><g fill='url(#g)'>"
                  "<path d='M26 25.500Q26 24 27.500 23.600L42 20.200Q44 19.800 44 21.700V41.500H40.800V27.600L29.200 30.300V46H26z'/>"
                  "<ellipse cx='24.300' cy='46' rx='5.100' ry='3.900' transform='rotate(-20 24.300 46)'/><ellipse cx='39.100' cy='41.600' rx='5.100' ry='3.900' transform='rotate(-20 39.100 41.600)'/></g>"},
        {"image", "<rect x='18' y='22' width='28' height='23' rx='2.500' fill='#cfe8fb'/><circle cx='38.500' cy='28.500' r='3' fill='#ffc93c'/><path d='M18 41l8.500-10 7 8 3.500-3.800L46 43v-.5a2.500 2.500 0 0 1-2.500 2.500h-23A2.500 2.500 0 0 1 18 42.500z' fill='#39a86b'/>"},
        {"video", "<rect x='17' y='23' width='30' height='21' rx='3.500' fill='#4b4f58'/><path d='M28.500 28.300v10.400l9-5.200z' fill='#fff'/>"},
        {"archive", "<path d='M29 6h3v4h-3zM32 10h3v4h-3zM29 14h3v4h-3zM32 18h3v4h-3zM29 22h3v4h-3z' fill='#9097a1'/><rect x='27.500' y='28' width='9' height='13' rx='2.500' fill='#9097a1'/><rect x='30.300' y='34' width='3.400' height='4.500' rx='1' fill='#fff'/>"},
        {"pdf", "<path d='M20 25h24M20 31h24M20 37h15' stroke='#b9bec6' stroke-width='2.400' stroke-linecap='round'/><rect x='12' y='43' width='26' height='11' rx='2' fill='#e5342b'/><path d='M17.500 51.500v-5.500h1.800a1.700 1.700 0 0 1 0 3.400h-1.800M24 46v5.500h1.200a2.750 2.750 0 0 0 0-5.500zM32.300 51.500V46h3M32.300 48.800h2.400' stroke='#fff' stroke-width='1.300' fill='none'/>"},
        {"code", "<path d='M26 27l-7.500 7.500L26 42M38 27l7.500 7.500L38 42M34.500 24.500l-5 20' fill='none' stroke='#2f80d8' stroke-width='3' stroke-linecap='round' stroke-linejoin='round'/>"},
        {"text", "<path d='M20 24h24M20 30h24M20 36h24M20 42h14' stroke='#a7adb6' stroke-width='2.400' stroke-linecap='round'/>"},
        {"exec", "<rect x='16' y='22' width='32' height='24' rx='4' fill='#2b2d31'/><path d='M22 29l5 5-5 5M30 39.500h8' fill='none' stroke='#5fe07a' stroke-width='2.600' stroke-linecap='round' stroke-linejoin='round'/>"}};
    return g;
}
QPixmap Theme::file(const QString &k, int size, qreal dpr, const QString &label) {
    QString l = size >= 64 && k != "pdf" ? label.toUpper().left(5).toHtmlEscaped() : QString();
    QString key = QString("f%1|%2|%3|%4|%5").arg(k).arg(size).arg(dpr).arg(cur.dark).arg(l);
    QPixmap pm;
    if (QPixmapCache::find(key, &pm)) return pm;
    if (cur.m3) { pm = m3File(k, size, dpr); QPixmapCache::insert(key, pm); return pm; }
    if (cur.flat) { pm = flatFile(k, size, dpr); QPixmapCache::insert(key, pm); return pm; }
    QString b;
    if (k == "dir" && cur.folder.isValid()) { QColor c = cur.folder; b = QString("<path d='M3 15a5 5 0 0 1 5-5h14.500a5 5 0 0 1 3.300 1.300l3.400 3a5 5 0 0 0 3.300 1.200H56a5 5 0 0 1 5 5V30H3z' fill='%1'/><path d='M3 24a4 4 0 0 1 4-4h50a4 4 0 0 1 4 4v25a5 5 0 0 1-5 5H8a5 5 0 0 1-5-5z' fill='%2'/>").arg(c.darker(130).name(), c.name()); }
    else if (k == "dir") b = "<defs><linearGradient id='a' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#7fd0fb'/><stop offset='1' stop-color='#45aef2'/></linearGradient></defs>"
                        "<path d='M3 15a5 5 0 0 1 5-5h14.500a5 5 0 0 1 3.300 1.300l3.400 3a5 5 0 0 0 3.300 1.200H56a5 5 0 0 1 5 5V30H3z' fill='#3299dd'/><path d='M3 24a4 4 0 0 1 4-4h50a4 4 0 0 1 4 4v25a5 5 0 0 1-5 5H8a5 5 0 0 1-5-5z' fill='url(#a)'/><path d='M4 22.500h56' stroke='#b5e5ff' stroke-width='1.200' opacity='.8'/>";
    else {
        b = QString("<defs><linearGradient id='p' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#ffffff'/><stop offset='1' stop-color='#eff0f2'/></linearGradient></defs>"
                    "<path d='M12 7a4 4 0 0 1 4-4h22l15 15v39a4 4 0 0 1-4 4H16a4 4 0 0 1-4-4z' fill='url(#p)' stroke='%1' stroke-width='%2'/>").arg(cur.dark ? "#8d9198" : "#bfc4cb").arg(size < 32 ? 2.0 : 0.8);
        QString g = glyphs().value(k);
        b += l.isEmpty() ? g : "<g transform='translate(0,-3)'>" + g + "</g><text x='32.500' y='56' font-family='Inter,sans-serif' font-size='7.500' font-weight='600' fill='#7b818b' text-anchor='middle'>" + l + "</text>";
        b += "<path d='M38 3v11a4 4 0 0 0 4 4h11z' fill='#d9dde2'/>";
    }
    pm = render(("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'>" + b + "</svg>").toUtf8(), size, dpr);
    QPixmapCache::insert(key, pm);
    return pm;
}
QColor Theme::readable(QColor c, bool onDark) {
    // Akzent als Schrift/Symbol oder Flaeche so anpassen, dass genug Kontrast bleibt
    auto lum = [](QColor x) { auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }; return 0.2126 * f(x.redF()) + 0.7152 * f(x.greenF()) + 0.0722 * f(x.blueF()); };
    for (int i = 0; i < 40; ++i) {
        double l = lum(c);
        if (onDark ? (l + 0.05) / (lum(cur.side) + 0.05) >= 4 : 1.05 / (l + 0.05) >= 4.5) break;
        int h, s, v;
        if (onDark) { c.getHsl(&h, &s, &v); c = QColor::fromHsl(h, s, qMin(255, v + 4)); }
        else { c.getHsv(&h, &s, &v); c = QColor::fromHsv(h, s, qMax(0, v - 4)); } // nur dunkler, nicht greller
    }
    return c;
}
// Desktops wie GTK geben einzelnen Elementen eine eigene Schrift, die sonst Vorrang vor der eingestellten haette
void Theme::fixFonts() {
    const QFont f = QApplication::font();
    for (auto c : {"QLabel", "QAbstractItemView", "QListView", "QListBox", "QHeaderView", "QPushButton", "QToolButton", "QCheckBox", "QRadioButton", "QMenu", "QMenuBar", "QMenuItem", "QTipLabel", "QStatusBar", "QMessageBox", "QTitleBar", "QComboMenuItem", "QComboLineEdit"}) if (QApplication::font(c) != f) QApplication::setFont(f, c);
}
static QString late;
void Theme::applyLate(QApplication &app) { if (!late.isEmpty()) app.setStyleSheet(std::exchange(late, {})); }
void Theme::apply(QApplication &app, bool now) {
    QString mode = cfgS("theme");
    // 1 = Qt::ColorScheme::Light, die Eigenschaft gibt es ab Qt 6.5
    bool dark = mode == "dark" || (mode == "auto" && app.styleHints()->property("colorScheme").toInt() != 1);
    QColor acc(cfgS("accent"));
    const bool flat = cfgS("look") == "flat", m3 = cfgS("look") == "expressive";
    if (!acc.isValid() && m3) acc = QColor("#b980f0");
    if (!acc.isValid()) acc = QColor(!flat ? "#0a7aff" : dark ? "#b6f06a" : "#2f9459"); // "auto"
    cur = dark ? Theme{true, "#1f1f20", "#2a2a2b", "#282829", "#262627", "#e4e4e6", "#a0a0a5", "#3a3a3c", {}, "#464649", "#2c2c2e", {}}
               : Theme{false, "#ffffff", "#f4f5f5", "#ececee", "#ffffff", "#262628", "#68686d", "#dedee1", {}, "#dcdcdf", "#f1f1f3", {}};
    if (flat) cur = dark ? Theme{true, "#111614", "#141a17", "#111614", "#111614", "#e3e9e5", "#98a59d", "#27302b", {}, "#28322d", "#1a211d", {}}
                         : Theme{false, "#fbfcfb", "#f5f8f6", "#fbfcfb", "#fbfcfb", "#17211c", "#5a6961", "#d9e0dc", {}, "#dfe6e2", "#f0f4f1", {}};
    // Ein Farbton, viele Helligkeiten; graue Akzentfarben bleiben grau
    auto tone = [h = qMax(0, acc.hslHue()), full = acc.hslSaturationF()](double s, double l) { return QColor::fromHslF(h / 360.0, qBound(0.0, s * qMin(1.0, full * 1.6), 1.0), l); };
    if (m3) cur = dark ? Theme{true, tone(.13, .095), tone(.10, .145), tone(.13, .095), tone(.13, .095), tone(.18, .92), tone(.11, .74), tone(.10, .25), {}, tone(.20, .27), tone(.11, .175), {}}
                       : Theme{false, tone(.55, .955), tone(.75, .987), tone(.55, .955), tone(.55, .955), tone(.30, .13), tone(.14, .36), tone(.28, .85), {}, tone(.48, .86), tone(.46, .905), {}};
    cur.flat = flat; cur.m3 = m3;
    auto mix = [](QColor a, QColor b, double x) { return QColor::fromRgbF(a.redF() * (1 - x) + b.redF() * x, a.greenF() * (1 - x) + b.greenF() * x, a.blueF() * (1 - x) + b.blueF() * x); };
    if (!flat && !m3 && cfgB("tintWindow")) { // wie am Mac: Seitenleiste deutlich, der Rest nur ein Hauch
        cur.side = mix(cur.side, acc, dark ? 0.055 : 0.05);
        if (dark) for (auto *c : {&cur.bg, &cur.alt, &cur.bar, &cur.field, &cur.line}) *c = mix(*c, acc, 0.018);
    }
    auto own = [](const char *k, QColor c) { QColor x(cfgS(k)); return x.isValid() ? x : c; };
    if (QColor b = own("bgColor", {}); b.isValid()) { auto away = [&](int n) { return b.lightness() < 128 ? b.lighter(100 + n).lightness() > b.lightness() + n / 20 ? b.lighter(100 + n) : QColor(qMin(255, b.red() + n / 5), qMin(255, b.green() + n / 5), qMin(255, b.blue() + n / 5)) : b.darker(100 + n / 5); };
        cur.bg = cur.bar = b; cur.alt = away(18); cur.field = away(35); cur.line = away(60); cur.inactive = away(80); }
    cur.side = own("sideColor", cfgS("bgColor") != "auto" && flat ? cur.bg : cur.side); cur.text = own("textColor", cur.text);
    cur.folder = own("folderColor", {});
    cur.accent = readable(acc, false);
    cur.tint = dark ? readable(acc, true) : cur.accent;
    cur.sel = flat ? mix(cur.bg, cur.tint, dark ? 0.24 : 0.2) : cur.accent; cur.selText = flat ? cur.text : QColor(Qt::white);
    if (m3) {
        cur.sel = dark ? tone(.68, .82) : tone(.78, .85); cur.selText = tone(.45, dark ? .15 : .17);
        cur.accent = dark ? cur.sel : readable(tone(.42, .34), false); cur.onAcc = dark ? cur.selText : QColor(Qt::white); cur.tint = dark ? cur.sel : cur.accent;
    }
    QPixmapCache::clear();
    QString fam = cfgS("font");
    static bool bundled = false;
    if (fam.startsWith("Inter") && !bundled) { bundled = true; if (!QFontDatabase::hasFamily("Inter")) QFontDatabase::addApplicationFont(":/fonts/InterVariable.ttf"); }
    QFont f; f.setFamilies({fam == "Inter" && !QFontDatabase::hasFamily("Inter") ? QString("Inter Variable") : fam, "Noto Sans", "sans-serif"}); f.setPointSizeF(cfgD("fontSize"));
    app.setFont(f); fixFonts();
    static bool styled = false;
    if (!styled) { app.setStyle(QStyleFactory::create("Fusion")); styled = true; }
    QPalette p;
    p.setColor(QPalette::Window, cur.bar); p.setColor(QPalette::WindowText, cur.text);
    p.setColor(QPalette::Base, cur.bg); p.setColor(QPalette::AlternateBase, cur.alt);
    p.setColor(QPalette::Text, cur.text); p.setColor(QPalette::Button, cur.field); p.setColor(QPalette::ButtonText, cur.text);
    p.setColor(QPalette::Highlight, cur.accent); p.setColor(QPalette::HighlightedText, cur.onAcc);
    p.setColor(QPalette::PlaceholderText, cur.dim); p.setColor(QPalette::ToolTipBase, cur.side); p.setColor(QPalette::ToolTipText, cur.text);
    p.setColor(QPalette::Link, cur.tint); if (QLibraryInfo::version() >= QVersionNumber(6, 6)) p.setColor(QPalette::ColorRole(21), cur.accent); // QPalette::Accent, beim Bauen mit Qt 6.4 noch unbekannt
    for (auto r : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, cur.dim);
    app.setPalette(p);
    QString s = R"(
QToolTip{background:@side;color:@text;border:1px solid @line;padding:3px 6px}
#toolbar{background:@bar} #sidewrap{background:@side;border-right:1px solid @line}
#title{font-weight:700;padding:0 8px;font-size:@bigpt}
QToolButton{border:none;border-radius:6px;padding:5px}
QToolButton:hover{background:@field} QToolButton:checked,QToolButton:pressed{background:@inactive}
QToolButton:focus{border:1px solid @accent;padding:4px}
QPushButton{background:@field;color:@text;border:1px solid @line;border-radius:6px;padding:4px 12px}
QPushButton:hover{background:@inactive} QPushButton:focus{border-color:@tint} QPushButton:disabled{color:@dim;background:transparent}
QPushButton#link{background:transparent;border:none;color:@tint;padding:2px 4px} QPushButton#link:hover{text-decoration:underline} QPushButton#link:focus{border:1px solid @tint}
QPushButton:default{background:@accent;color:@onacc;border-color:@accent} QPushButton:default:disabled{background:@field;color:@dim;border-color:@line}
QLineEdit,QPlainTextEdit#sql,QPlainTextEdit#msg{background:@field;color:@text;border:1px solid @line;border-radius:6px;padding:3px 8px;selection-background-color:@accent}
QLineEdit:focus,QPlainTextEdit#sql:focus,QPlainTextEdit#msg:focus{border:1px solid @tint}
#pill{background:@pill;border:1px solid @edge;border-radius:16px} #pillline{background:@edge}
#pill QToolButton{border-radius:12px;padding:4px 8px} #pill QToolButton:hover{background:@edge} #pill QToolButton:checked,#pill QToolButton:pressed{background:@press}
QLineEdit#search{background:@pill;border:1px solid @edge;border-radius:16px;min-height:24px;padding:3px 6px} QLineEdit#search:focus{border-color:@tint} QLineEdit QToolButton{background:transparent;padding:0}
QTreeView QLineEdit{border-radius:3px;padding:0 3px;border:1px solid @tint}
#sidebar{background:transparent;border:none;outline:0}
#pathbar{background:@bg;border-top:1px solid @line}
#footer{background:@bg;color:@dim;border-top:1px solid @line;padding:3px 12px;font-size:@smallpt}
#jobs{background:@side;border-top:1px solid @line}
#previewpane,#gitpanel{background:@bg;border-left:1px solid @line}
QSplitter > #sidewrap,QSplitter #previewpane,QSplitter #gitpanel{border:none}
#previewname{font-weight:700;font-size:@bigpt}
#diffview{background:@bg} QPushButton#side{padding:2px 10px} QPushButton#side:checked{background:@accent;color:@onacc} QPlainTextEdit#qltext{background:@bg;color:@text;border:none} #quicklook{background:@bar}
#dim{color:@dim;font-size:@smallpt}
#banner{background:@field;border:1px solid @line;border-radius:8px}
QTreeView#files,QTableView,QListWidget{background:@bg;border:none;outline:0}
QHeaderView{background:@bg;border:none}
QHeaderView::section{background:@bg;color:@dim;border:none;border-bottom:1px solid @line;border-right:1px solid @line;padding:4px 8px;font-size:@smallpt}
QTableView{gridline-color:@line;selection-background-color:@accent;selection-color:@onacc}
QListWidget#plain::item{color:@text;padding:4px 6px;border-radius:5px} QListWidget#plain::item:disabled{color:@dim} QListWidget#plain::item:selected{background:@inactive;color:@text}
QListWidget#plain::item:selected:active{background:@accent;color:@onacc}
QTabBar{background:transparent} QTabBar::tab{background:@field;color:@text;padding:4px 11px;border:1px solid @line;margin:0} QTabBar::tab:first{border-top-left-radius:6px;border-bottom-left-radius:6px;border-right:none} QTabBar::tab:last{border-top-right-radius:6px;border-bottom-right-radius:6px;border-left:none} QTabBar::tab:selected{background:@inactive;font-weight:600} QTabBar::tab:focus{color:@tint}
#card{background:@card;border:1px solid @line;border-radius:9px} #cardline{background:@line}
#section{font-weight:600} #pagetitle{font-weight:700;font-size:@hugept}
QTextBrowser#news{background:transparent;color:@text;border:none}
QScrollArea,#page{background:transparent;border:none}
QComboBox,QAbstractSpinBox{background:@field;color:@text;border:1px solid @line;border-radius:6px;padding:3px 8px;min-height:18px}
QAbstractSpinBox::up-button,QAbstractSpinBox::down-button{width:0;height:0;border:none}
QDialogButtonBox{button-layout:3} QDialog QPushButton{min-width:52px;min-height:19px} QDialog QLineEdit{min-height:19px}
#key{background:@field;border:1px solid @line;border-bottom:2px solid @line;border-radius:5px;padding:1px 7px;font-size:@smallpt;font-weight:600}
#code{background:@field;border:1px solid @line;border-radius:8px;padding:10px}
QComboBox:focus,QAbstractSpinBox:focus{border-color:@tint} QComboBox::drop-down{subcontrol-origin:padding;subcontrol-position:center right;width:22px;height:18px;margin-right:3px;border:none;border-radius:6px;background:@press} QComboBox::down-arrow{image:url(:/chevron.svg);width:12px;height:12px}
QComboBoxPrivateScroller{background:transparent}
QComboBox QAbstractItemView{background:transparent;border:none;padding:0;selection-background-color:@accent;selection-color:@onacc;outline:0}
QSplitter::handle{background:@line} QSplitter::handle:horizontal{width:1px} QSplitter::handle:vertical{height:1px}
QScrollBar:vertical{background:transparent;width:10px;margin:0} QScrollBar:horizontal{background:transparent;height:10px;margin:0}
QScrollBar::handle{background:@inactive;border-radius:3px;margin:2px;min-height:28px;min-width:28px} QScrollBar::handle:hover{background:@dim}
QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0} QScrollBar::add-page,QScrollBar::sub-page{background:transparent}
QMenu{background:@side;border:1px solid @line;border-radius:9px;padding:5px} QMenu::item{padding:5px 28px 5px 12px;border-radius:5px} QMenu::item:selected{background:@accent;color:@onacc}
QMenu::item:disabled{color:@dim} QMenu::separator{height:1px;background:@line;margin:5px 10px}
QCheckBox::indicator,QListView::indicator{width:14px;height:14px;border:1px solid @dim;border-radius:4px;background:@field} QCheckBox::indicator:checked,QListView::indicator:checked{background:@accent;border-color:@tint;image:url(:/check.svg)} QCheckBox::indicator:indeterminate,QListView::indicator:indeterminate{background:@accent;border-color:@tint;image:url(:/dash.svg)} QCheckBox:focus{text-decoration:underline}
QTableCornerButton::section{background:@bg;border:none;border-bottom:1px solid @line}
QProgressBar{background:@inactive;border:none;border-radius:2px;max-height:4px} QProgressBar::chunk{background:@accent;border-radius:2px}
)";
    if (flat) {
        static const QRegularExpression radius("radius:(\\d+)px");
        s.replace(radius, "radius:3px");
        s += "#pill{background:transparent;border:none} #pillline{background:transparent} #pill QToolButton{padding:5px} #pill QToolButton:hover{background:@field} #pill QToolButton:checked,#pill QToolButton:pressed{background:@inactive} QLineEdit#search{min-height:18px} "
             "#toolbar{border-bottom:1px solid @line} #pathbar{border-top:none;border-bottom:1px solid @line} #card{background:transparent}"
             "QMenu::item:selected,QComboBox QAbstractItemView,QListWidget#plain::item:selected:active{selection-background-color:@sel;selection-color:@text} QMenu::item:selected,QListWidget#plain::item:selected:active{background:@sel;color:@text}"
             "QTableView{selection-background-color:@sel;selection-color:@text}";
    }
    if (m3) s += R"(
#title{font-weight:800;font-size:@hugept} #section{font-weight:700;color:@tint} #pagetitle{font-weight:800;font-size:@m3pt}
#pill{background:transparent;border:none} #pillline{background:transparent} #pill QToolButton{padding:9px}
QLineEdit,QPlainTextEdit#sql,QPlainTextEdit#msg,QComboBox,QAbstractSpinBox{border:2px solid @field;border-radius:12px;padding:4px 9px}
QLineEdit:focus,QPlainTextEdit#sql:focus,QPlainTextEdit#msg:focus,QComboBox:focus,QAbstractSpinBox:focus{border:2px solid @tint}
QLineEdit#search{border:2px solid @field;border-radius:19px;background:@field;min-height:28px} QLineEdit#search:focus{border-color:@tint}
QTreeView QLineEdit{border-radius:8px;padding:0 5px;border:2px solid @tint}
QPushButton{border:none;border-radius:17px;padding:8px 17px;font-weight:600} QPushButton:focus{border:2px solid @tint;padding:6px 15px} QPushButton:default{background:@accent;color:@onacc} QPushButton:default:disabled{background:@field;color:@dim} QPushButton:pressed{border-radius:9px}
#pathbar,#footer,#jobs{background:@bg;border:none} #sidewrap{border:none} #card QPushButton,#card QComboBox{background:@inactive} #card QComboBox{border-color:@inactive} #card QComboBox:focus{border-color:@tint}
#previewpane,#gitpanel{background:@alt;border:none;border-radius:24px;margin:2px 10px 10px 2px} #previewpane QPlainTextEdit{background:transparent}
QHeaderView::section{border:none} QSplitter::handle{background:@bar} QSplitter::handle:horizontal{width:6px}
#card{background:@alt;border:none;border-radius:22px} #cardline{background:@bar;min-height:2px;max-height:2px} #banner{border:none;border-radius:18px}
QMenu{background:@field;border:1px solid @line;border-radius:18px;padding:7px} QMenu::item{border-radius:11px;padding:7px 28px 7px 14px}
QListWidget#plain{background:transparent} QListWidget#plain::item{border-radius:15px;padding:6px 9px}
QTabBar::tab{border:none;border-radius:14px;padding:6px 13px;margin-right:3px} #gitpanel QTabBar::tab{padding:6px 7px;margin-right:2px} #gitpanel QPushButton,#diffview QPushButton{border-radius:15px} #diffview QPushButton#side{padding:3px 11px;border-radius:9px} QTabBar::tab:first,QTabBar::tab:last{border-radius:14px} QTabBar::tab:selected{background:@sel;color:@seltext}
QMenu::item:selected,QListWidget#plain::item:selected,QListWidget#plain::item:selected:active{background:@sel;color:@seltext}
QComboBox QAbstractItemView,QTableView{selection-background-color:@sel;selection-color:@seltext} QComboBox::drop-down{height:24px;width:24px;border-radius:12px;background:@sel}
#key{border:none;border-radius:8px;padding:3px 9px} #code{border:none;border-radius:16px} QToolTip{background:@field;border:none}
QCheckBox::indicator,QListView::indicator{border:2px solid @dim;border-radius:5px;background:transparent} QCheckBox::indicator:checked,QListView::indicator:checked{background:@accent;border-color:@accent;image:url(@check)} QCheckBox::indicator:indeterminate,QListView::indicator:indeterminate{background:@accent;border-color:@accent;image:url(@dash)}
)";
    s.replace("@check", m3 && dark ? ":/check-dark.svg" : ":/check.svg"); s.replace("@dash", m3 && dark ? ":/dash-dark.svg" : ":/dash.svg");
    s.replace("@m3pt", QString::number(f.pointSizeF() * 2.1, 'f', 1) + "pt");
    s.replace("@seltext", cur.selText.name()); s.replace("@onacc", cur.onAcc.name()); s.replace("@sel", cur.sel.name());
    double pt = f.pointSizeF();
    s.replace("@smallpt", QString::number(pt * 0.88, 'f', 1) + "pt"); s.replace("@bigpt", QString::number(pt * 1.18, 'f', 1) + "pt"); s.replace("@hugept", QString::number(pt * 1.5, 'f', 1) + "pt");
    const std::pair<const char *, QColor> v[] = {{"@pill", flat ? cur.field : mix(cur.bar, dark ? Qt::white : Qt::black, dark ? 0.05 : 0.035)}, {"@edge", flat ? cur.line : mix(cur.bar, dark ? Qt::white : Qt::black, dark ? 0.11 : 0.09)}, {"@press", mix(cur.bar, dark ? Qt::white : Qt::black, dark ? 0.18 : 0.14)}, {"@alt", cur.alt}, {"@card", flat ? cur.bg : dark ? QColor("#262628") : QColor("#f7f7f8")}, {"@bar", cur.bar}, {"@bg", cur.bg}, {"@text", cur.text}, {"@line", cur.line}, {"@inactive", cur.inactive}, {"@accent", cur.accent}, {"@field", cur.field}, {"@side", cur.side}, {"@dim", cur.dim}, {"@tint", cur.tint}};
    for (auto &[k, c] : v) s.replace(k, c.name());
    if (cfgB("userStyle")) { QFile u(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/snuffle/style.qss"); if (u.open(QIODevice::ReadOnly)) s += QString::fromUtf8(u.read(200000)); }
    if (now) { late.clear(); app.setStyleSheet(s); } else late = s;
}
