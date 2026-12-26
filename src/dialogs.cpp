#include "dialogs.h"
#include "i18n.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"
#include <QApplication>
#include <QAbstractButton>
#include <QDialog>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTextLayout>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include <QWindow>
#include <cstdio>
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
QPixmap alertIcon(Alert::Kind k, qreal dpr) {
    const Theme &t = Theme::get();
    QColor c = k == Alert::Warning ? QColor(t.dark ? "#ff7b72" : "#c4312a") : t.tint, soft = c; soft.setAlphaF(0.16f);
    QPixmap pm(QSize(44, 44) * dpr); pm.fill(Qt::transparent); pm.setDevicePixelRatio(dpr);
    QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(soft); if (t.m3) p.drawPath(Theme::cookie({0, 0, 44, 44}, 9, 0.055)); else p.drawRoundedRect(QRectF(0, 0, 44, 44), t.r(12), t.r(12));
    p.setPen(QPen(c, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush);
    if (k == Alert::Question) { QPainterPath a; a.moveTo(16.5, 17.5); a.cubicTo(17, 10.5, 28, 10.8, 27.6, 18); a.cubicTo(27.3, 22, 22, 21.8, 22, 26.5); p.drawPath(a); }
    else if (k == Alert::Info) p.drawLine(QPointF(22, 21), QPointF(22, 32));
    else p.drawLine(QPointF(22, 12), QPointF(22, 24));
    p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(QPointF(22, k == Alert::Info ? 14.2 : 31.6), 1.9, 1.9);
    return pm;
}
// Feste Zeilenumbrueche: so kennt jede Zeile ihre Groesse, und auch sehr lange Namen ohne Leerzeichen passen
QString wrapped(const QString &text, const QFont &f, int width) {
    QStringList out;
    for (const QString &line : text.split('\n')) {
        QTextLayout l(line, f); QTextOption o; o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere); l.setTextOption(o); l.beginLayout();
        for (QTextLine t = l.createLine(); t.isValid(); t = l.createLine()) { t.setLineWidth(width); out << line.mid(t.textStart(), t.textLength()).trimmed(); }
        l.endLayout(); if (line.isEmpty()) out << QString();
    }
    return out.join('\n');
}
class Dresser : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        const auto ty = e->type();
        if (ty == QEvent::ApplicationFontChange && o == qApp) Theme::fixFonts(); // Desktop-Schrift wurde im laufenden Betrieb geaendert
        if (ty != QEvent::Polish && ty != QEvent::Resize) return false;
        if (ty == QEvent::Polish) {
            if (auto *m = qobject_cast<QMenu *>(o)) { m->setAttribute(Qt::WA_TranslucentBackground); m->setWindowFlag(Qt::FramelessWindowHint); m->setWindowFlag(Qt::NoDropShadowWindowHint); }
            else if (auto *b = qobject_cast<QComboBox *>(o)) Dropdown::dressPopup(b);
            else if (auto *d = qobject_cast<QDialog *>(o); d && d->isWindow() && !d->property("dressed").isValid()) dress(d);
        } else if (o->property("dressed").toInt() == 2) { if (ty == QEvent::Resize) if (auto *b = o->findChild<TitleBar *>(QString(), Qt::FindDirectChildrenOnly)) b->setGeometry(0, 0, static_cast<QWidget *>(o)->width(), TitleBar::H); }
        return false;
    }
private:
    void dress(QDialog *d) {
        const bool bare = framelessWanted();
        for (auto *b : d->findChildren<QDialogButtonBox *>()) for (auto *x : b->buttons()) x->setIcon({}); // manche Desktops malen dort bunte Symbole
        auto *close = new QShortcut(QKeySequence("Ctrl+W"), d); connect(close, &QShortcut::activated, d, &QDialog::reject);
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
Alert::Alert(Kind k, const QString &title, const QString &text, QWidget *p) : QDialog(p) {
    setProperty("own", true); setWindowTitle(title); if (framelessWanted()) setWindowFlag(Qt::FramelessWindowHint);
    auto *all = new QHBoxLayout(this); all->setContentsMargins(22, 22, 22, 18); all->setSpacing(16); all->setSizeConstraint(QLayout::SetFixedSize);
    auto *icon = new QLabel; icon->setPixmap(alertIcon(k, devicePixelRatioF())); all->addWidget(icon, 0, Qt::AlignTop);
    m_col = new QVBoxLayout; m_col->setSpacing(6); all->addLayout(m_col, 1);
    for (bool head : {true, false}) if (const QString &t = head ? title : text; !t.isEmpty()) {
        auto *l = new QLabel(this); l->setTextFormat(Qt::PlainText); if (head) l->setStyleSheet("font-weight:600"); l->ensurePolished();
        l->setText(wrapped(t, l->font(), 380)); m_col->addWidget(l);
    }
    m_col->addStretch(); m_row = new QHBoxLayout; m_row->setContentsMargins(0, 10, 0, 0); m_row->setSpacing(8); m_row->addSpacing(130); m_row->addStretch(); m_col->addLayout(m_row);
}
void Alert::add(const QString &t, bool standard) {
    auto *b = new QPushButton(QString(t).replace('&', "&&")); const int n = int(m_buttons.size()); m_buttons << b; m_row->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, n] { m_hit = n; accept(); }); if (standard) { b->setDefault(true); b->setFocus(); }
}
void Alert::add(QWidget *w) { m_col->insertWidget(m_col->count() - 2, w); }
int Alert::run() { m_hit = -1; return exec() == Accepted ? m_hit : -1; }
void Alert::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove(); }
bool ask(QWidget *p, const QString &title, const QString &text, const QString &yes, bool danger, bool sure) {
    Alert a(danger ? Alert::Warning : Alert::Question, title, text, p); a.add(L("Cancel"), !sure); a.add(yes, sure); return a.run() == 1;
}
void tell(QWidget *p, const QString &title, const QString &text, bool warn) { Alert a(warn ? Alert::Warning : Alert::Info, title, text, p); a.add(L("OK"), true); a.run(); }
int askpass(const QString &q) {
    Theme::apply(*qApp);
    if (q.contains("yes/no")) {
        std::puts(ask(nullptr, L("Unknown server"), q, L("Trust")) ? "yes" : "no");
        return 0;
    }
    bool ok, user = q.startsWith("Username");
    QString a = QInputDialog::getText(nullptr, L("Sign in"), q, user ? QLineEdit::Normal : QLineEdit::Password, {}, &ok);
    if (!ok) return 1;
    std::puts(a.toUtf8().constData());
    return 0;
}
