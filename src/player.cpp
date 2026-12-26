#include "player.h"
#include "theme.h"
#include <QLibrary>
#include <QMouseEvent>
#include <QPainter>
#include <clocale>
#include <cstring>
namespace {
// Nur die paar Teile der oeffentlichen libmpv-Schnittstelle, die gebraucht werden; so ist mpv beim Bauen nicht noetig.
struct Event { int id, error; uint64_t user; void *data; };
struct Property { const char *name; int format; void *data; };
struct Param { int type; void *data; };
enum { String = 1, Flag = 3, Int64 = 4, Double = 5, EndFile = 7, PropertyChange = 22, ApiType = 1, BlockForTime = 12, SwSize = 17, SwFormat = 18, SwStride = 19, SwPointer = 20 };
struct Api {
    void *(*create)(); int (*init)(void *); void (*destroy)(void *); int (*option)(void *, const char *, const char *); int (*command)(void *, const char **); int (*setAsync)(void *, uint64_t, const char *, int, void *); int (*observe)(void *, uint64_t, const char *, int);
    Event *(*wait)(void *, double); void (*wakeup)(void *, void (*)(void *), void *);
    int (*rCreate)(void **, void *, Param *); void (*rCallback)(void *, void (*)(void *), void *); uint64_t (*rUpdate)(void *); int (*rRender)(void *, Param *); void (*rFree)(void *);
    bool ok = false;
};
const Api &api() {
    static const Api a = [] {
        Api x; static QLibrary l("mpv", 2);
        auto r = [&](auto &f, const char *n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(l.resolve(n)); return f != nullptr; };
        x.ok = l.load() && r(x.create, "mpv_create") && r(x.init, "mpv_initialize") && r(x.destroy, "mpv_terminate_destroy") && r(x.option, "mpv_set_option_string") && r(x.command, "mpv_command") && r(x.setAsync, "mpv_set_property_async") && r(x.observe, "mpv_observe_property")
            && r(x.wait, "mpv_wait_event") && r(x.wakeup, "mpv_set_wakeup_callback") && r(x.rCreate, "mpv_render_context_create") && r(x.rCallback, "mpv_render_context_set_update_callback") && r(x.rUpdate, "mpv_render_context_update") && r(x.rRender, "mpv_render_context_render") && r(x.rFree, "mpv_render_context_free");
        return x;
    }();
    return a;
}
}
Player::Player(QWidget *p) : QWidget(p) { setMinimumSize(120, 60); }
Player::~Player() { stop(); }
bool Player::available() { return api().ok; }
void Player::stop() {
    auto &a = api();
    if (m_ctx) { a.rCallback(m_ctx, nullptr, nullptr); a.rFree(m_ctx); m_ctx = nullptr; }
    if (m_mpv) { a.wakeup(m_mpv, nullptr, nullptr); a.destroy(m_mpv); m_mpv = nullptr; }
    m_frame = {}; m_video = {}; m_turn = 0; m_curve.clear(); m_pos = m_len = 0; m_evt = m_draw = false; m_end = false; update();
}
bool Player::play(const QString &path, bool paused, bool muted) {
    stop();
    auto &a = api(); if (!a.ok) return false;
    std::setlocale(LC_NUMERIC, "C"); // verlangt libmpv; Qt rechnet mit eigenen Regeln
    if (!(m_mpv = a.create())) return false;
    m_paused = paused; m_muted = muted;
    // Keine eigenen Einstellungen, Skripte oder Netzzugriffe: es geht nur um diese eine Datei
    for (auto [k, v] : {std::pair{"config", "no"}, {"vo", "libmpv"}, {"load-scripts", "no"}, {"ytdl", "no"}, {"terminal", "no"}, {"input-default-bindings", "no"}, {"osc", "no"}, {"osd-level", "0"}, {"keep-open", "yes"}, {"access-references", "no"}, {"autoload-files", "no"},
                        {"load-unsafe-playlists", "no"}, {"demuxer-lavf-o", "protocol_whitelist=file"}, {"hwdec", "no"}, {"audio-client-name", "Snuffle"}, {"sub-auto", "no"}, {"audio-display", "no"}, {"save-position-on-quit", "no"}}) a.option(m_mpv, k, v);
    a.option(m_mpv, "pause", paused ? "yes" : "no"); a.option(m_mpv, "mute", muted ? "yes" : "no"); a.option(m_mpv, "volume", QByteArray::number(m_vol).constData());
    if (a.init(m_mpv) < 0) { stop(); return false; }
    int i = 0; for (auto [n, f] : {std::pair{"time-pos", Double}, {"duration", Double}, {"pause", Flag}, {"mute", Flag}, {"eof-reached", Flag}, {"dwidth", Int64}, {"dheight", Int64}, {"video-params/rotate", Int64}, {"video-params/gamma", String}}) a.observe(m_mpv, ++i, n, f);
    a.wakeup(m_mpv, [](void *s) { auto *p = static_cast<Player *>(s); if (!p->m_evt.exchange(true)) QMetaObject::invokeMethod(p, [p] { p->events(); }, Qt::QueuedConnection); }, this);
    char type[] = "sw"; Param ps[] = {{ApiType, type}, {0, nullptr}};
    if (a.rCreate(&m_ctx, m_mpv, ps) < 0) { m_ctx = nullptr; stop(); return false; }
    a.rCallback(m_ctx, [](void *s) { auto *p = static_cast<Player *>(s); if (!p->m_draw.exchange(true)) QMetaObject::invokeMethod(p, [p] { p->m_draw = false; if (p->m_ctx && (api().rUpdate(p->m_ctx) & 1)) p->render(); }, Qt::QueuedConnection); }, this);
    const QByteArray f = path.toUtf8(); const char *cmd[] = {"loadfile", f.constData(), nullptr};
    if (a.command(m_mpv, cmd) < 0) { stop(); return false; }
    return true;
}
void Player::events() {
    m_evt = false; bool any = false, bad = false; const QSize before = upright();
    while (m_mpv) {
        Event *e = api().wait(m_mpv, 0); if (!e || !e->id) break;
        if (e->id == EndFile && *static_cast<int *>(e->data) == 4) bad = true; // MPV_END_FILE_REASON_ERROR
        if (e->id != PropertyChange) continue;
        auto *p = static_cast<Property *>(e->data); if (!p->data) continue;
        const double d = p->format == Double ? *static_cast<double *>(p->data) : 0; const bool f = p->format == Flag && *static_cast<int *>(p->data);
        switch (e->user) { case 1: m_pos = d; break; case 2: m_len = d; break; case 3: m_paused = f; break; case 4: m_muted = f; break; case 5: m_end = f; break; case 6: m_video.setWidth(*static_cast<qint64 *>(p->data)); break; case 7: m_video.setHeight(*static_cast<qint64 *>(p->data)); break;
            case 8: m_turn = int(((*static_cast<qint64 *>(p->data)) % 360 + 360) % 360); m_frame = {}; if (m_ctx) render(); break; case 9: curve(*static_cast<char **>(p->data)); break; }
        any = true;
    }
    if (upright() != before && !m_video.isEmpty()) emit sized(upright());
    if (any) emit changed();
    if (bad) emit failed();
}
void Player::curve(const QByteArray &c) { // HDR: ohne Umrechnung waeren helle Stellen einfach weiss abgeschnitten
    if (c == m_curve || !m_mpv) return;
    m_curve = c; const char *vf = c == "hlg" ? "format:gamma=bt.1886" // HLG ist so gebaut, dass es auf normalen Bildschirmen direkt passt
        : c == "pq" ? "lavfi=[fps=30,scale=w=960:h=960:force_original_aspect_ratio=decrease:force_divisible_by=2,zscale=t=linear:npl=203,format=gbrpf32le,zscale=p=bt709,tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p]" : nullptr;
    if (vf) { const char *cmd[] = {"vf", "set", vf, nullptr}; api().command(m_mpv, cmd); }
}
void Player::render() {
    if (!m_ctx || m_video.isEmpty()) return;
    // Groesse wie auf dem Bildschirm, aber hoechstens Full HD: mehr sieht man in einer Vorschau kaum
    QSize s = (QSizeF(size()) * devicePixelRatioF()).toSize(); if (m_turn % 180) s.transpose(); s = m_video.scaled(s, Qt::KeepAspectRatio); // gerendert wird ungedreht, gedreht erst beim Zeichnen
    if (s.width() > 1920 || s.height() > 1200) s.scale(1920, 1200, Qt::KeepAspectRatio);
    s = s.expandedTo({16, 16});
    if (m_frame.size() != s) m_frame = QImage(s, QImage::Format_RGB32);
    int wh[] = {s.width(), s.height()}, block = 0; size_t stride = m_frame.bytesPerLine(); char fmt[] = "bgr0";
    Param ps[] = {{SwSize, wh}, {SwFormat, fmt}, {SwStride, &stride}, {SwPointer, m_frame.bits()}, {BlockForTime, &block}, {0, nullptr}};
    api().rRender(m_ctx, ps); update();
}
void Player::resizeEvent(QResizeEvent *) { if (m_paused || m_end) render(); }
void Player::setPaused(bool on) { if (!m_mpv) return; if (!on && m_end) seek(0); int v = on; api().setAsync(m_mpv, 0, "pause", Flag, &v); }
void Player::setMuted(bool on) { if (!m_mpv) return; int v = on; api().setAsync(m_mpv, 0, "mute", Flag, &v); }
void Player::setVolume(int v) { m_vol = qBound(0, v, 100); if (m_mpv) { double d = m_vol; api().setAsync(m_mpv, 0, "volume", Double, &d); } emit changed(); }
void Player::seek(double t) { if (!m_mpv) return; if (m_len > 0) t = qBound(0.0, t, m_len); double v = qMax(0.0, t); m_pos = v; api().setAsync(m_mpv, 0, "time-pos", Double, &v); emit changed(); }
void Player::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton) setPaused(!m_paused || m_end ? !m_end : false); }
void Player::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::SmoothPixmapTransform); const QImage &i = m_frame.isNull() ? cover : m_frame; if (i.isNull()) return;
    if (&i == &m_frame && m_turn) { // Handys filmen quer und schreiben nur "bitte drehen" dazu
        const QSizeF s = QSizeF(i.size()).scaled(m_turn % 180 ? QSizeF(size()).transposed() : QSizeF(size()), Qt::KeepAspectRatio); p.translate(width() / 2.0, height() / 2.0); p.rotate(m_turn); p.drawImage(QRectF(-s.width() / 2, -s.height() / 2, s.width(), s.height()), i); return;
    }
    QSizeF s = QSizeF(i.size()).scaled(size(), Qt::KeepAspectRatio); if (&i == &cover) s = QSizeF(i.size()).scaled(QSizeF(size()).boundedTo({420, 420}), Qt::KeepAspectRatio);
    p.drawImage(QRectF((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height()), i);
}
SeekBar::SeekBar(QWidget *p) : QWidget(p) { setCursor(Qt::PointingHandCursor); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
void SeekBar::at(double x) { m_v = qBound(0.0, (x - 8) / qMax(1, width() - 16), 1.0); update(); emit moved(m_v); }
void SeekBar::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton) { m_drag = true; at(e->position().x()); } }
void SeekBar::mouseMoveEvent(QMouseEvent *e) { if (m_drag) at(e->position().x()); }
void SeekBar::paintEvent(QPaintEvent *) {
    const Theme &t = Theme::get(); QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen);
    const double l = 8, w = width() - 16, x = l + w * m_v, c = height() / 2.0;
    if (t.m3) { // dicke Bahn mit Luecke und senkrechtem Griff
        if (x - 6 > l) { p.setBrush(t.tint); p.drawRoundedRect(QRectF(l, c - 5, x - 6 - l, 10), 5, 5); }
        if (x + 6 < l + w) { p.setBrush(t.inactive); p.drawRoundedRect(QRectF(x + 6, c - 5, l + w - x - 6, 10), 5, 5); }
        p.setBrush(t.tint); const double k = m_drag ? 1.5 : 2; p.drawRoundedRect(QRectF(x - k, 1, 2 * k, height() - 2), k, k); return;
    }
    p.setBrush(t.inactive); p.drawRoundedRect(QRectF(l, c - 2, w, 4), 2, 2); p.setBrush(t.tint); p.drawRoundedRect(QRectF(l, c - 2, x - l, 4), 2, 2);
    p.setBrush(t.dark ? QColor("#e6e6e8") : QColor(Qt::white)); p.setPen(QPen(t.dark ? QColor(0, 0, 0, 90) : QColor("#b9b9be"), 1)); if (t.flat) p.drawRoundedRect(QRectF(x - 4, c - 7, 8, 14), 2, 2); else p.drawEllipse(QPointF(x, c), 6.5, 6.5);
}
