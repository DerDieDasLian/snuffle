#include "i18n.h"
#include "widgets.h"
#include "theme.h"
#include <QAbstractItemView>
#include <QStyledItemDelegate>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
Tool::Tool(QWidget *p) : QToolButton(p) {
    m_an.setEasingCurve(QEasingCurve::OutBack); connect(&m_an, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_t = v.toDouble(); update(); });
    connect(this, &QToolButton::toggled, this, &Tool::morph); connect(this, &QToolButton::pressed, this, &Tool::morph); connect(this, &QToolButton::released, this, &Tool::morph);
}
void Tool::morph() {
    const double to = isChecked() || isDown() ? 1 : 0; const int ms = Theme::get().m3 && isVisible() ? qMin(240, style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this) * 2) : 0;
    m_an.stop(); if (!ms) { m_t = to; update(); return; } // Bewegung im System abgeschaltet
    m_an.setStartValue(m_t); m_an.setEndValue(to); m_an.setDuration(ms); m_an.start();
}
void Tool::paintEvent(QPaintEvent *e) {
    const Theme &t = Theme::get();
    if (!t.m3) { QToolButton::paintEvent(e); return; }
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const double h = qMin(width(), height()) / 2.0, rad = qBound(4.0, h + (h * 0.6 - h) * m_t, h);
    p.setPen(hasFocus() ? QPen(t.tint, 2) : QPen(Qt::NoPen)); p.setBrush(isChecked() ? t.sel : underMouse() && isEnabled() ? t.inactive : t.field); p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), rad, rad);
    QPixmap pm = icon().pixmap(iconSize(), devicePixelRatioF(), isEnabled() ? QIcon::Normal : QIcon::Disabled);
    if (isChecked()) { QPainter q(&pm); q.setCompositionMode(QPainter::CompositionMode_SourceIn); q.fillRect(pm.rect(), t.selText); }
    p.drawPixmap(QPointF((width() - iconSize().width()) / 2.0, (height() - iconSize().height()) / 2.0), pm);
}
Switch::Switch(QWidget *p) : QAbstractButton(p) { setCheckable(true); setFocusPolicy(Qt::StrongFocus); setCursor(Qt::PointingHandCursor); setFixedSize(sizeHint()); }
void Switch::paintEvent(QPaintEvent *) {
    const Theme &t = Theme::get();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (hasFocus()) { p.setPen(QPen(t.tint, 1.5)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), t.flat ? 4 : 10, t.flat ? 4 : 10); }
    QRectF r = QRectF(rect()).adjusted(3, 3, -3, -3);
    if (t.m3) { // Knopf waechst beim Einschalten
        r.adjust(-1.5, -1.5, 1.5, 1.5); const double k = isChecked() ? 6.6 : 4.2;
        p.setPen(isChecked() ? QPen(Qt::NoPen) : QPen(t.dim, 1.6)); p.setBrush(isChecked() ? t.accent : t.field); p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        p.setPen(Qt::NoPen); p.setBrush(isChecked() ? t.onAcc : t.dim); p.drawEllipse(QPointF(isChecked() ? r.right() - 9.5 : r.left() + 9.5, r.center().y()), k, k); return;
    }
    p.setPen(isChecked() ? Qt::NoPen : QPen(t.dim, 1)); p.setBrush(isChecked() ? t.accent : t.inactive); p.drawRoundedRect(r, t.r(8), t.r(8));
    p.setPen(Qt::NoPen); p.setBrush(Qt::white); p.drawRoundedRect(QRectF(isChecked() ? r.right() - 14 : r.left() + 2, r.top() + 2, 12, 12), t.flat ? 2 : 6, t.flat ? 2 : 6);
}
Lights::Lights(bool m, bool right, QWidget *p, bool only) : QWidget(p), m_min(m), m_right(right), m_only(only) { setFixedSize(sizeHint()); setMouseTracking(right); setAccessibleName(only ? L("Close") : L("Window buttons")); if (only) setToolTip(L("Close")); }
void Lights::paintEvent(QPaintEvent *) {
    const Theme &t = Theme::get();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_right) {
        for (int x = 0; x < width() / 28; ++x) {
            int i = hit({x * 28 + 1, 1}); QRectF b(x * 28 + 1, 1, 26, 26); QPointF c = b.center(); const double d = 4;
            if (i == m_at) { p.setPen(Qt::NoPen); p.setBrush(i == 0 ? QColor("#c93a32") : t.inactive); p.drawRoundedRect(b, t.m3 ? 13 : 3, t.m3 ? 13 : 3); }
            p.setPen(QPen(i == m_at ? (i == 0 ? QColor(Qt::white) : t.text) : t.dim, 1.4, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
            if (i == 0) { p.drawLine(c + QPointF(-d, -d), c + QPointF(d, d)); p.drawLine(c + QPointF(-d, d), c + QPointF(d, -d)); }
            if (i == 1) p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
            if (i == 2) p.drawRect(QRectF(c.x() - d, c.y() - d, 2 * d, 2 * d));
        }
        return;
    }
    const char *col[] = {"#ff5f57", "#febc2e", "#28c840"};
    for (int i = 0; i < (m_only ? 1 : 3); ++i) {
        QRectF r(1 + i * 20, 4, 12, 12);
        QColor c(i == 1 && !m_min ? t.inactive : QColor(col[i]));
        p.setPen(QPen(c.darker(112), 0.6)); p.setBrush(c); p.drawEllipse(r);
        if (!m_hover || (i == 1 && !m_min)) continue;
        p.setPen(QPen(QColor(0, 0, 0, 150), 1.3, Qt::SolidLine, Qt::RoundCap));
        QPointF m = r.center(); double d = 2.4;
        if (i == 0) { p.drawLine(m + QPointF(-d, -d), m + QPointF(d, d)); p.drawLine(m + QPointF(-d, d), m + QPointF(d, -d)); }
        if (i == 1) p.drawLine(m + QPointF(-3, 0), m + QPointF(3, 0));
        if (i == 2) { p.drawLine(m + QPointF(-3, 0), m + QPointF(3, 0)); p.drawLine(m + QPointF(0, -3), m + QPointF(0, 3)); }
    }
}
int Lights::hit(QPoint p) const { if (m_only) return 0; if (!m_right) return p.x() / 20; int n = width() / 28, i = n - 1 - p.x() / 28; return i == 0 ? 0 : i == 1 ? 2 : 1; } // rechts aussen: schliessen
void Lights::mouseMoveEvent(QMouseEvent *e) { int a = m_right && rect().contains(e->pos()) ? hit(e->pos()) : -1; if (a != m_at) { m_at = a; update(); } }
void Lights::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || !rect().contains(e->pos())) return;
    int i = hit(e->pos());
    if (i == 0) window()->close();
    else if (i == 1 && m_min) window()->showMinimized();
    else if (i == 2) { if (window()->isMaximized()) window()->showNormal(); else window()->showMaximized(); }
}
// ---- Dropdown
namespace {
class DropDelegate : public QStyledItemDelegate {
public:
    explicit DropDelegate(QComboBox *b) : QStyledItemDelegate(b), m_b(b), m_fonts(b->inherits("QFontComboBox")) {}
    QFont fontFor(const QModelIndex &i) const { return m_fonts ? QFont(i.data().toString(), m_b->font().pointSize()) : m_b->font(); }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &i) const override { const int h = Theme::get().m3 ? 38 : 26; return {m_fonts ? 200 : QFontMetrics(m_b->font()).horizontalAdvance(i.data().toString()) + 46, h}; } // Schriftnamen nicht einzeln vermessen: das dauert
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        const Theme &t = Theme::get(); const bool on = o.state & (QStyle::State_Selected | QStyle::State_MouseOver), off = !(i.flags() & Qt::ItemIsEnabled); p->save(); p->setRenderHint(QPainter::Antialiasing); QColor c = off ? t.dim : t.text;
        if (on && !off) { p->setPen(Qt::NoPen); const bool own = t.flat || t.m3; p->setBrush(own ? t.sel : t.accent); c = own ? (t.selText.isValid() ? t.selText : t.text) : t.onAcc; p->drawRoundedRect(QRectF(o.rect).adjusted(0, 0.5, 0, -0.5), t.r(6.5), t.r(6.5)); }
        if (i.row() == m_b->currentIndex()) { p->setPen(QPen(c, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); const QPointF m(o.rect.x() + 13, o.rect.center().y() + 1); p->drawPolyline(QPolygonF({m + QPointF(-4, 0), m + QPointF(-1.2, 3), m + QPointF(4, -4)})); }
        const QFont f = fontFor(i); p->setFont(f); p->setPen(c); const QRect r = o.rect.adjusted(25, 0, -10, 0); p->drawText(r, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, QFontMetrics(f).elidedText(i.data().toString(), Qt::ElideRight, r.width())); p->restore();
    }
private:
    QComboBox *m_b; bool m_fonts;
};
}
namespace {
struct PopupFrame : QObject { // runder Rahmen der Liste; per Stylesheet blieben die Ecken eckig
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() != QEvent::Paint) return false;
        const Theme &t = Theme::get(); auto *w = static_cast<QWidget *>(o); QPainter p(w); p.setRenderHint(QPainter::Antialiasing); p.setCompositionMode(QPainter::CompositionMode_Source); p.fillRect(w->rect(), Qt::transparent); p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(QPen(t.line, 1)); p.setBrush(t.m3 ? t.field : t.side); p.drawRoundedRect(QRectF(w->rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.r(11), t.r(11)); return true;
    }
};
}
Dropdown::Dropdown(QWidget *p) : QComboBox(p) { setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed); }
void Dropdown::dressPopup(QComboBox *b) {
    if (b->property("dressed").isValid()) return;
    b->setProperty("dressed", 9); if (!dynamic_cast<DropDelegate *>(b->itemDelegate())) b->setItemDelegate(new DropDelegate(b)); auto *v = b->view(); v->setMouseTracking(true); if (!b->inherits("QFontComboBox")) v->setFont(b->font());
    if (auto *c = v->parentWidget()) { c->setWindowFlag(Qt::FramelessWindowHint); c->setWindowFlag(Qt::NoDropShadowWindowHint); c->setAttribute(Qt::WA_TranslucentBackground); const int m = Theme::get().m3 ? 8 : 5; c->setContentsMargins(m, m, m, m); if (!c->property("framed").toBool()) { c->setProperty("framed", true); c->installEventFilter(new PopupFrame(c)); } }
}
bool Dropdown::inCard() const { for (auto *w = parentWidget(); w; w = w->parentWidget()) if (w->objectName() == "card") return true; return false; }
QSize Dropdown::sizeHint() const { int w = 0; const QFontMetrics m(font()); for (int i = 0; i < count(); ++i) w = qMax(w, m.horizontalAdvance(itemText(i))); const Theme &t = Theme::get(); return {qMin(w, 320) + (t.m3 ? 58 : 48), t.m3 ? 36 : 28}; }
void Dropdown::paintEvent(QPaintEvent *) {
    const Theme &t = Theme::get(); QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const bool card = inCard(), ring = hasFocus() && m_ring; const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1); const double rad = t.m3 ? r.height() / 2 : t.r(7);
    auto over = [&](double a) { QColor c = t.dark ? Qt::white : Qt::black; c.setAlphaF(a); return c; };
    const QColor bg = t.m3 ? (card ? t.inactive : t.field) : !card || t.flat ? t.field : m_hover || m_open ? over(0.06) : QColor(Qt::transparent);
    p.setBrush(bg); p.setPen(ring ? QPen(t.tint, 2) : !card && !t.m3 ? QPen(t.line, 1) : QPen(Qt::NoPen)); p.drawRoundedRect(ring ? r : r.adjusted(-0.5, -0.5, 0.5, 0.5), rad, rad); if (t.m3 && m_hover) { p.setPen(Qt::NoPen); p.setBrush(over(0.06)); p.drawRoundedRect(r, rad, rad); }
    if (!isEnabled()) p.setOpacity(0.45);
    const double d = t.m3 ? 24 : 20; const QRectF chip(r.right() - d - (t.m3 ? 5 : 3), r.center().y() - d / 2, d, d);
    if (!t.flat) { p.setPen(Qt::NoPen); p.setBrush(t.m3 ? t.sel : over(m_open ? 0.22 : m_hover ? 0.17 : 0.11)); p.drawEllipse(chip); }
    p.setPen(QPen(t.m3 ? t.selText : t.flat ? t.dim : t.text, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush); const QPointF c = chip.center();
    if (t.m3) { const double k = m_open ? -1 : 1; p.drawPolyline(QPolygonF({c + QPointF(-4, -2 * k), c + QPointF(0, 2 * k), c + QPointF(4, -2 * k)})); }
    else for (int k : {-1, 1}) p.drawPolyline(QPolygonF({c + QPointF(-3, 2.4 * k), c + QPointF(0, 5.4 * k), c + QPointF(3, 2.4 * k)}));
    const QRectF tr(r.left() + (t.m3 ? 14 : 9), r.top(), chip.left() - r.left() - (t.m3 ? 22 : 16), r.height()); p.setPen(t.text); p.setFont(font());
    p.drawText(tr, (card ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextSingleLine, QFontMetrics(font()).elidedText(currentText(), Qt::ElideRight, int(tr.width())));
}
