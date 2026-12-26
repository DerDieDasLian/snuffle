#include "dialogs.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"
#include <QApplication>
#include <QDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include <QWindow>
bool isTiling() { QString d = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower(); return d.contains("niri") || d.contains("sway") || d.contains("hyprland") || d.contains("river"); }
bool framelessWanted() { QString s = cfgS("windowStyle"); return s == "mac" || s == "right" || s == "none" || (s == "auto" && isTiling()); }
bool lightsRight() { QString s = cfgS("windowStyle"); return s == "right" || (s != "mac" && cfgS("look") != "mac"); }
TitleBar::TitleBar(const QString &t, QWidget *p) : QWidget(p) {
    m_l = new Lights(false, lightsRight(), this, true); setWindowTitle(t); setAttribute(Qt::WA_NoSystemBackground);
}
void TitleBar::resizeEvent(QResizeEvent *) { m_l->move(lightsRight() ? width() - m_l->width() - 10 : 14, (height() - m_l->height()) / 2); }
void TitleBar::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton && window()->windowHandle()) window()->windowHandle()->startSystemMove(); }
void TitleBar::paintEvent(QPaintEvent *) {
    QPainter p(this); QFont f = font(); f.setWeight(QFont::DemiBold); p.setFont(f); p.setPen(Theme::get().text);
    p.drawText(rect().adjusted(46, 0, -46, 0), Qt::AlignCenter | Qt::TextSingleLine, QFontMetrics(f).elidedText(window()->windowTitle(), Qt::ElideRight, width() - 92));
}
namespace {
// Symbole fuer Meldungen im Stil der App statt der bunten Standardsymbole
QPixmap alertIcon(QMessageBox::Icon k, qreal dpr) {
    const Theme &t = Theme::get();
    QColor c = k == QMessageBox::Warning || k == QMessageBox::Critical ? QColor(t.dark ? "#ff7b72" : "#c4312a") : t.tint, soft = c; soft.setAlphaF(0.16f);
    QPixmap pm(QSize(44, 44) * dpr); pm.fill(Qt::transparent); pm.setDevicePixelRatio(dpr);
    QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(soft); if (t.m3) p.drawPath(Theme::cookie({0, 0, 44, 44}, 9, 0.055)); else p.drawRoundedRect(QRectF(0, 0, 44, 44), t.r(12), t.r(12));
    p.setPen(QPen(c, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush);
    if (k == QMessageBox::Question) { QPainterPath a; a.moveTo(16.5, 17.5); a.cubicTo(17, 10.5, 28, 10.8, 27.6, 18); a.cubicTo(27.3, 22, 22, 21.8, 22, 26.5); p.drawPath(a); }
    else if (k == QMessageBox::Information) p.drawLine(QPointF(22, 21), QPointF(22, 32));
    else p.drawLine(QPointF(22, 12), QPointF(22, 24));
    p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(QPointF(22, k == QMessageBox::Information ? 14.2 : 31.6), 1.9, 1.9);
    return pm;
}
class Dresser : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        const auto ty = e->type();
        if (ty != QEvent::Polish && ty != QEvent::Resize && ty != QEvent::MouseButtonPress) return false;
        if (ty == QEvent::Polish) {
            if (auto *m = qobject_cast<QMenu *>(o)) { m->setAttribute(Qt::WA_TranslucentBackground); m->setWindowFlag(Qt::FramelessWindowHint); m->setWindowFlag(Qt::NoDropShadowWindowHint); }
            else if (auto *b = qobject_cast<QComboBox *>(o)) Dropdown::dressPopup(b);
            else if (auto *d = qobject_cast<QDialog *>(o); d && d->isWindow() && !d->property("dressed").isValid()) dress(d);
        } else if (o->property("dressed").toInt() == 2) { if (ty == QEvent::Resize) if (auto *b = o->findChild<TitleBar *>(QString(), Qt::FindDirectChildrenOnly)) b->setGeometry(0, 0, static_cast<QWidget *>(o)->width(), TitleBar::H); }
        else if (ty == QEvent::MouseButtonPress && o->property("dressed").toInt() == 3) { auto *w = static_cast<QWidget *>(o); if (w->windowHandle()) w->windowHandle()->startSystemMove(); }
        return false;
    }
private:
    void dress(QDialog *d) {
        const bool bare = framelessWanted();
        auto *close = new QShortcut(QKeySequence("Ctrl+W"), d); connect(close, &QShortcut::activated, d, &QDialog::reject);
        if (auto *m = qobject_cast<QMessageBox *>(d)) {
            m->setProperty("dressed", bare ? 3 : 1); if (bare) m->setWindowFlag(Qt::FramelessWindowHint);
            if (m->icon() != QMessageBox::NoIcon) m->setIconPixmap(alertIcon(m->icon(), m->devicePixelRatioF()));
            if (auto *g = qobject_cast<QGridLayout *>(m->layout())) { g->setContentsMargins(22, 22, 22, 18); g->setHorizontalSpacing(6); g->setVerticalSpacing(12); }
            if (auto *t = m->findChild<QLabel *>("qt_msgbox_label")) { t->setStyleSheet("font-weight:600"); t->setMinimumWidth(260); }
            return;
        }
        if (d->property("own").toBool()) { d->setProperty("dressed", 1); if (bare) d->setWindowFlag(Qt::FramelessWindowHint); return; } // zeichnet seine Titelleiste selbst
        if (auto *l = d->layout()) { l->setContentsMargins(22, bare ? 6 : 20, 22, 20); if (auto *f = qobject_cast<QFormLayout *>(l)) { f->setHorizontalSpacing(16); f->setVerticalSpacing(10); f->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter); } else l->setSpacing(qMax(10, l->spacing())); }
        if (d->inherits("QInputDialog")) d->setMinimumWidth(360);
        d->setProperty("dressed", bare ? 2 : 1);
        if (!bare) return;
        d->setWindowFlag(Qt::FramelessWindowHint); d->setContentsMargins(0, TitleBar::H, 0, 0);
        auto *b = new TitleBar(d->windowTitle(), d); b->setGeometry(0, 0, d->width(), TitleBar::H); b->show();
    }
};
}
void dressDialogs(QApplication &app) { app.installEventFilter(new Dresser(&app)); }
