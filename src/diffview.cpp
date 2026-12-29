#include "i18n.h"
#include "diffview.h"
#include "settings.h"
#include "theme.h"
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QToolButton>
#include <QtConcurrent>
namespace {
struct Colors { QColor add, del, addMark, delMark, addText, delText, a, b; };
Colors colors() {
    const bool d = Theme::get().dark; auto a = [](const char *c, double o) { QColor x(c); x.setAlphaF(float(o)); return x; };
    return d ? Colors{a("#2ea043", .20), a("#f85149", .18), a("#2ea043", .50), a("#f85149", .48), QColor("#7ee08f"), QColor("#ff9a92"), a("#3b8eea", .22), a("#e8923a", .20)} : Colors{a("#1f9d3f", .13), a("#e5342b", .11), a("#1f9d3f", .34), a("#e5342b", .28), QColor("#17702f"), QColor("#b42318"), a("#0a6fd6", .13), a("#e07b00", .15)};
}
QString what(const DiffFile &f) { return f.what == 'A' ? L("new") : f.what == 'D' ? L("deleted") : f.what == 'R' ? L("renamed") : QString(); }
}
class DiffGutter : public QWidget {
public:
    explicit DiffGutter(DiffText *t) : QWidget(t), m_t(t) { setMouseTracking(true); }
protected:
    void paintEvent(QPaintEvent *e) override {
        QPainter p(this); const auto c = colors(); const Theme &t = Theme::get(); p.setFont(m_t->font());
        const int cw = m_t->fontMetrics().horizontalAdvance('0'), num = cw * m_t->m_digits, x0 = m_t->m_conflict || m_t->m_units.isEmpty() ? 0 : cw * 3, h = m_t->fontMetrics().height(), y0 = m_t->viewport()->y() - y();
        for (QTextBlock b = m_t->firstVisibleBlock(); b.isValid(); b = b.next()) {
            const QRectF r = m_t->blockBoundingGeometry(b).translated(m_t->contentOffset()).translated(0, y0); if (r.top() > e->rect().bottom()) break;
            const auto &w = m_t->m_rows.value(b.blockNumber(), {' ', 0, 0, 0, 0});
            if (w.kind == '+' || w.kind == '-') p.fillRect(QRectF(0, r.top(), width(), r.height()), w.kind == '+' ? c.add : c.del);
            else if (w.kind == 'f' || w.kind == 'c') p.fillRect(QRectF(0, r.top(), width(), r.height()), t.field);
            else if (QString("AaBb").contains(w.kind)) p.fillRect(QRectF(0, r.top(), width(), r.height()), w.kind == 'A' || w.kind == 'a' ? c.a : c.b);
            if (w.unit >= 0 && w.unit == m_t->m_unit) p.fillRect(QRectF(0, r.top(), 3, r.height()), t.tint); // hier wirken die Tasten
            if (x0 && w.unit >= 0 && m_t->m_units[w.unit].row == b.blockNumber()) {
                const QRectF box = m_t->boxRect(w.unit); const bool on = m_t->m_units[w.unit].state; p.save(); p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(on ? t.accent : t.dim, 1.3)); p.setBrush(on ? QBrush(t.accent) : Qt::NoBrush); p.drawRoundedRect(box, t.flat ? 1 : 3.5, t.flat ? 1 : 3.5);
                if (on) { p.setPen(QPen(t.onAcc, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); const double s = box.width(); p.drawPolyline(QPolygonF{box.topLeft() + QPointF(s * .25, s * .53), box.topLeft() + QPointF(s * .43, s * .71), box.topLeft() + QPointF(s * .76, s * .31)}); }
                p.restore();
            }
            p.setPen(w.kind == '+' ? c.addText : w.kind == '-' ? c.delText : t.dim);
            if (w.a) p.drawText(QRectF(x0 + cw, r.top(), num, h), Qt::AlignRight, QString::number(w.a));
            if (w.b) p.drawText(QRectF(x0 + cw * 2 + num, r.top(), num, h), Qt::AlignRight, QString::number(w.b));
            if (w.kind == '+' || w.kind == '-') p.drawText(QRectF(x0 + cw * 3 + num * 2, r.top(), cw, h), Qt::AlignCenter, w.kind == '+' ? "+" : "−");
        }
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) m_t->toggleAt(m_t->cursorForPosition(QPoint(0, int(e->position().y()) + y() - m_t->viewport()->y())).blockNumber()); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override { const int n = m_t->m_rows.value(m_t->cursorForPosition(QPoint(0, int(e->position().y()) + y() - m_t->viewport()->y())).blockNumber(), {' ', 0, 0, 0, 0}).unit; setCursor(n >= 0 && !m_t->m_conflict ? Qt::PointingHandCursor : Qt::ArrowCursor); }
    void wheelEvent(QWheelEvent *e) override { QCoreApplication::sendEvent(m_t->viewport(), e); }
private:
    DiffText *m_t;
};
DiffText::DiffText(QWidget *p) : QPlainTextEdit(p) {
    setObjectName("qltext"); setReadOnly(true); setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard); setAccessibleName(L("Changes"));
    m_gutter = new DiffGutter(this); setFrameShape(QFrame::NoFrame);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &r, int dy) { if (dy) m_gutter->scroll(0, dy); else m_gutter->update(0, r.y(), m_gutter->width(), r.height()); place(); });
    applyPrefs();
}
void DiffText::applyPrefs() {
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont); f.setPointSizeF(cfgD("prevFont")); setFont(f);
    setLineWrapMode(cfgB("gitWrap") ? WidgetWidth : NoWrap); setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4); fit();
}
void DiffText::changeEvent(QEvent *e) { QPlainTextEdit::changeEvent(e); if (e->type() == QEvent::StyleChange && m_gutter) fit(); }
void DiffText::fit() {
    const int cw = fontMetrics().horizontalAdvance('0'), w = cw * (m_digits * 2 + 5 + (m_conflict || m_units.isEmpty() ? 0 : 3)); setViewportMargins(w, 0, 0, 0);
    m_gutter->setGeometry(contentsRect().left(), contentsRect().top(), w, viewport()->height()); m_gutter->update(); place();
}
void DiffText::resizeEvent(QResizeEvent *e) { QPlainTextEdit::resizeEvent(e); fit(); }
int DiffText::fileAt(int row) const { int n = 0; while (n + 1 < m_files.size() && m_files[n + 1] <= row) ++n; return n; }
void DiffText::goTo(int row) {
    const QTextBlock b = document()->findBlockByNumber(row); if (!b.isValid()) return;
    verticalScrollBar()->setValue(b.firstLineNumber()); horizontalScrollBar()->setValue(0);
}
void DiffText::setFiles(const Diff &d, bool heads) {
    m_rows.clear(); m_files.clear(); m_units.clear(); m_conflict = false; QStringList t; int top = 0;
    auto row = [&](char k, const QString &x, int a = 0, int b = 0, int mark = 0, int end = 0, int unit = -1) { m_rows << Row{k, a, b, mark, end, unit}; t << x; };
    for (auto &f : d.files) {
        if (heads && !m_rows.isEmpty()) row(' ', {});
        m_files << int(m_rows.size());
        if (heads) row('f', (f.from.isEmpty() ? f.path : f.from + " → " + f.path) + (what(f).isEmpty() ? QString() : "   " + what(f)));
        if (f.binary) row('!', L("Not a text file"));
        else if (f.lines.isEmpty()) row('!', f.what == 'A' ? L("The file is empty") : f.what == 'R' ? L("Only the name changed") : f.what == 'D' ? L("The file was empty") : L("No visible changes"));
        bool first = true; int a = 0, b = 0, unit = -1; const int file = int(m_files.size()) - 1;
        for (int i = 0; i < f.lines.size(); ++i) {
            const auto &l = f.lines[i];
            if (l.kind == '+' || l.kind == '-') { if (!i || (f.lines[i - 1].kind != '+' && f.lines[i - 1].kind != '-' && f.lines[i - 1].kind != '!')) {
                // Beginn einer Stelle: passt sie genau zu einem Abschnitt, bekommt sie ein Kaestchen
                int del = 0, add = 0; for (int k = i; k < f.lines.size() && QString("+-!").contains(f.lines[k].kind); ++k) { del += f.lines[k].kind == '-'; add += f.lines[k].kind == '+'; }
                unit = -1; for (int k = 0; k < f.sections.size(); ++k) { const auto &s = f.sections[k]; if (s.del == del && s.add == add && (del ? s.a == a : s.a == a - 1) && (add ? s.b == b : s.b == b - 1)) { unit = int(m_units.size()); m_units << Unit{int(m_rows.size()), file, k, s.on}; break; } }
            } } else if (l.kind != '!') unit = -1;
            if (l.kind == '@') { a = l.a + (l.a == 0); b = l.b + (l.b == 0); } else if (l.kind != '!') { a += l.kind != '+'; b += l.kind != '-'; }
            if (l.kind == '@') { if (!(first && l.a <= 1 && l.b <= 1)) row('@', L("Line %1").arg(qMax(l.a, l.b)) + (l.text.isEmpty() ? QString() : "   " + l.text)); }
            else row(l.kind, l.text, l.a, l.b, l.mark, l.end, unit);
            first = false; top = qMax(top, qMax(l.a, l.b));
        }
    }
    if (d.cut) { row(' ', {}); row('!', L("There is more, but it is too much to show here.")); }
    setRows(t, top);
}
void DiffText::setConflict(const ConflictFile &c, const QList<int> &take, const QString &na, const QString &nb) {
    m_rows.clear(); m_files = {0}; m_units.clear(); m_conflict = true; QStringList t; int line = 0, n = 0;
    auto row = [&](char k, const QString &x, int b = 0, int unit = -1) { m_rows << Row{k, 0, b, 0, 0, unit}; t << x; };
    auto split = [](const QByteArray &x) { QStringList l = QString::fromUtf8(x).split('\n'); if (l.size() > 1 && l.last().isEmpty()) l.removeLast(); if (x.isEmpty()) l.clear(); for (auto &s : l) { if (s.endsWith('\r')) s.chop(1); if (s.size() > 4000) s = s.left(4000) + " …"; for (auto &ch : s) if (ch == '\r' || ch == QChar(0x2028) || ch == QChar(0x2029) || ch == QChar(0) || ch == QChar(0xfdd0) || ch == QChar(0xfdd1)) ch = QChar(0xfffd); } return l; };
    for (int i = 0; i < c.parts.size(); ++i) {
        const auto &p = c.parts[i];
        if (!p.open) { // lange unveraenderte Stuecke abkuerzen
            const auto l = split(p.same); const int before = i ? 25 : 0, after = i + 1 < c.parts.size() ? 25 : 0;
            for (int k = 0; k < l.size(); ++k) { if (k == before && l.size() > before + after + 5) { k = int(l.size()) - after; if (k < l.size()) row('@', L("Line %1").arg(line + k + 1)); if (k >= l.size()) break; } row(' ', l[k], line + k + 1); }
            line += int(l.size()); continue;
        }
        const int got = take.value(n); m_units << Unit{int(m_rows.size()), 0, n, got};
        row('c', L("Conflict %1 of %2").arg(n + 1).arg(c.count()), 0, n); row('c', {}, 0, n);
        for (int side : {1, 2}) { row(got && !(got & side) ? 'x' : side == 1 ? 'a' : 'b', side == 1 ? na : nb, 0, n); const auto l = split(side == 1 ? p.a : p.b); if (l.isEmpty()) row(got && !(got & side) ? 'x' : side == 1 ? 'A' : 'B', L("(nothing here)"), 0, n); for (auto &s : l) row(got && !(got & side) ? 'x' : side == 1 ? 'A' : 'B', s, 0, n); }
        ++n; line += int(p.a.count('\n') + p.b.count('\n')) + 3;
    }
    setRows(t, line);
}
void DiffText::setRows(const QStringList &t, int top) {
    qDeleteAll(m_bars); m_bars.clear(); m_digits = qMax(2, int(QString::number(top).size())); setPlainText(t.join('\n'));
    const Theme &th = Theme::get(); QTextCursor c(document()); c.beginEditBlock();
    for (int i = 0; i < m_rows.size(); ++i) if (const char k = m_rows[i].kind; QString("f@!cabx").contains(k)) {
        QTextCharFormat f; f.setForeground(k == 'f' || k == 'c' ? th.text : th.dim); if (k == 'x') f.setFontStrikeOut(true); if (k == 'f' || k == 'c' || k == 'a' || k == 'b') f.setFontWeight(QFont::DemiBold); if (k == '!') f.setFontItalic(true);
        c.setPosition(document()->findBlockByNumber(i).position()); c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor); c.setCharFormat(f);
    }
    c.endEditBlock(); m_unit = m_units.isEmpty() ? -1 : qBound(0, m_unit, int(m_units.size()) - 1);
    if (m_conflict) for (int i = 0; i < m_units.size() && i < 300; ++i) {
        auto *w = new QWidget(viewport()); auto *l = new QHBoxLayout(w); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(6); w->hide(); m_bars << w;
        for (int v : {1, 2, 3}) { auto *b = new QPushButton(m_sides.value(v - 1)); b->setCheckable(true); b->setChecked(m_units[i].state == v); b->setCursor(Qt::ArrowCursor); b->setAutoDefault(false); b->setFocusPolicy(Qt::NoFocus); b->setObjectName("side"); b->setToolTip(b->text() + QString(" (%1)").arg(v)); l->addWidget(b); connect(b, &QPushButton::clicked, this, [this, i, v] { setUnit(i, false); emit unitClicked(i, v); }, Qt::QueuedConnection); }
        w->adjustSize();
    }
    fit();
}
void DiffText::place() {
    for (int i = 0; i < m_bars.size(); ++i) {
        const QTextBlock b = document()->findBlockByNumber(m_units[i].row); const QRectF r = blockBoundingGeometry(b).translated(contentOffset()); const bool in = b.isValid() && b.blockNumber() + 1 >= firstVisibleBlock().blockNumber() && r.top() < viewport()->height();
        if (in) m_bars[i]->move(int(fontMetrics().horizontalAdvance('0') * 20), int(r.top() + r.height() - m_bars[i]->height() / 2.));
        m_bars[i]->setVisible(in);
    }
}
QRect DiffText::boxRect(int n) const {
    const auto r = blockBoundingGeometry(document()->findBlockByNumber(m_units[n].row)).translated(contentOffset()); const int h = fontMetrics().height(), s = qMin(14, h - 2);
    return QRect(7, int(r.top()) + viewport()->y() - contentsRect().top() + (h - s) / 2, s, s);
}
void DiffText::setUnit(int n, bool scroll) {
    if (n < 0 || n >= m_units.size()) return;
    m_unit = n; if (scroll) { const int row = m_units[n].row, top = firstVisibleBlock().blockNumber(), page = viewport()->height() / qMax(1, fontMetrics().lineSpacing()); if (row < top || row > top + page * 2 / 3) goTo(qMax(0, row - 4)); }
    m_gutter->update();
}
void DiffText::setState(int n, int state) { if (n >= 0 && n < m_units.size()) { m_units[n].state = state; m_gutter->update(); } }
void DiffText::toggleAt(int row) { const int n = m_rows.value(row, {' ', 0, 0, 0, 0}).unit; if (n < 0) return; setFocus(Qt::MouseFocusReason); setUnit(n, false); if (!m_conflict) emit unitClicked(n, !m_units[n].state); }
// N und P springen, Leertaste hakt an; bei Konflikten 1, 2 und 3
void DiffText::keyPressEvent(QKeyEvent *e) {
    if (m_units.isEmpty() || e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier)) { QPlainTextEdit::keyPressEvent(e); return; }
    const int k = e->key();
    if (k == Qt::Key_N) setUnit(m_unit + 1); else if (k == Qt::Key_P) setUnit(m_unit - 1);
    else if (k == Qt::Key_Space && !m_conflict) { if (!e->isAutoRepeat()) emit unitClicked(m_unit, !m_units[m_unit].state); }
    else if (m_conflict && k >= Qt::Key_1 && k <= Qt::Key_3) { const int n = m_unit; emit unitClicked(n, k - Qt::Key_0); setUnit(n + 1); }
    else QPlainTextEdit::keyPressEvent(e);
}
void DiffText::paintEvent(QPaintEvent *e) {
    {
        QPainter p(viewport()); const auto c = colors(); const Theme &t = Theme::get(); const double w = viewport()->width();
        for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
            const QRectF r = blockBoundingGeometry(b).translated(contentOffset()); if (r.top() > e->rect().bottom()) break;
            const Row x = m_rows.value(b.blockNumber(), {' ', 0, 0, 0, 0}); const bool add = x.kind == '+';
            if (x.kind == 'f') p.fillRect(QRectF(0, r.top(), w, r.height()), t.field);
            if (x.kind == 'A' || x.kind == 'a' || x.kind == 'B' || x.kind == 'b') p.fillRect(QRectF(0, r.top(), w, r.height()), x.kind < 'B' || x.kind == 'a' ? c.a : c.b);
            if (x.kind == 'c') p.fillRect(QRectF(0, r.top(), w, r.height()), t.field);
            if (!add && x.kind != '-') continue;
            p.fillRect(QRectF(0, r.top(), w, r.height()), add ? c.add : c.del);
            if (x.end > x.mark) for (int i = 0; i < b.layout()->lineCount(); ++i) {
                const QTextLine l = b.layout()->lineAt(i); const int s = qMax(x.mark, l.textStart()), z = qMin(x.end, l.textStart() + l.textLength()); if (s >= z) continue;
                const double x1 = l.cursorToX(s), x2 = l.cursorToX(z); p.fillRect(QRectF(r.left() + x1, r.top() + l.y(), x2 - x1, l.height()), add ? c.addMark : c.delMark);
            }
        }
    }
    QPlainTextEdit::paintEvent(e);
}
// Kuerzt mit "…", statt mitten im Wort abzuschneiden; der ganze Text steht dann im Tooltip
class ShortLabel : public QLabel {
public:
    ShortLabel() { setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); setTextFormat(Qt::PlainText); }
    void setFull(const QString &t, bool path = false) { m_full = t; m_path = path; fit(); } // path: der Dateiname ist wichtiger als der Ordner davor
protected:
    void resizeEvent(QResizeEvent *e) override { QLabel::resizeEvent(e); fit(); }
    void changeEvent(QEvent *e) override { QLabel::changeEvent(e); if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange) fit(); }
private:
    void fit() { const int w = contentsRect().width(); QString s = fontMetrics().elidedText(m_full, Qt::ElideRight, w); if (m_path && s != m_full) s = fontMetrics().elidedText(m_full.section('/', -1), Qt::ElideMiddle, w); if (s != text()) setText(s); setToolTip(s == m_full ? QString() : m_full); }
    QString m_full; bool m_path = false;
};
DiffView::DiffView(QWidget *p) : QWidget(p) {
    setObjectName("diffview"); setAttribute(Qt::WA_StyledBackground);
    auto label = [](const char *n) { auto *l = new QLabel; l->setObjectName(n); l->setTextFormat(Qt::PlainText); l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); return l; };
    m_title = new ShortLabel; m_title->setObjectName("previewname"); m_sub = new ShortLabel; m_sub->setObjectName("dim"); m_message = label(""); m_message->setWordWrap(true); m_message->setTextInteractionFlags(Qt::TextSelectableByMouse); m_message->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::MinimumExpanding);
    m_count = new QLabel; m_count->setTextFormat(Qt::RichText); m_empty = new QLabel; m_empty->setObjectName("dim"); m_empty->setAlignment(Qt::AlignCenter);
    m_act = new QPushButton; m_act->setAutoDefault(false); m_allA = new QPushButton; m_allB = new QPushButton; m_apply = new QPushButton(L("Apply")); m_apply->setToolTip(L("Saves the file and marks its conflicts as solved")); for (auto *b : {m_allA, m_allB, m_apply}) b->setAutoDefault(false);
    connect(m_allA, &QPushButton::clicked, this, [this] { choice(); if (m_conf.whole) emit solveWholeWanted(m_want.paths.value(0), false); else { m_take.fill(1); showConflict(false); } });
    connect(m_allB, &QPushButton::clicked, this, [this] { choice(); if (m_conf.whole) emit solveWholeWanted(m_want.paths.value(0), true); else { m_take.fill(2); showConflict(false); } });
    connect(m_apply, &QPushButton::clicked, this, [this] { emit solveWanted(m_want.paths.value(0), m_conf.raw, m_take); });
    m_close = new QToolButton; m_close->setAccessibleName(L("Close")); m_close->setToolTip(L("Close") + " (Esc)"); m_close->setIconSize({18, 18});
    m_text = new DiffText; m_list = new QListWidget; m_list->setObjectName("plain"); m_list->setAccessibleName(L("Changed files")); m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); m_list->setTextElideMode(Qt::ElideLeft); m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto *names = new QVBoxLayout; names->setSpacing(2); names->addWidget(m_title); names->addWidget(m_sub);
    auto *head = new QHBoxLayout; head->setContentsMargins(16, 10, 10, 6); head->setSpacing(10); head->addLayout(names, 1); head->addWidget(m_count); head->addWidget(m_allA); head->addWidget(m_allB); head->addWidget(m_apply); head->addWidget(m_act); head->addWidget(m_close);
    auto *msg = new QHBoxLayout; msg->setContentsMargins(16, 0, 16, 8); msg->addWidget(m_message);
    auto *split = new QSplitter; m_body = split; auto *lw = new QWidget; auto *ll = new QVBoxLayout(lw); ll->setContentsMargins(8, 2, 4, 8); ll->addWidget(m_list); lw->setMinimumWidth(130); split->addWidget(lw); split->addWidget(m_text); split->setStretchFactor(0, 0); split->setStretchFactor(1, 1); split->setSizes({210, 700}); split->setChildrenCollapsible(false); split->setHandleWidth(1);
    auto *l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0); l->addLayout(head); l->addLayout(msg); l->addWidget(split, 1); l->addWidget(m_empty, 1);
    connect(m_text, &DiffText::unitClicked, this, &DiffView::press);
    connect(m_close, &QToolButton::clicked, this, &DiffView::closeWanted);
    connect(m_act, &QPushButton::clicked, this, [this] { if (m_want.kind == DiffWant::Work) emit discardWanted(m_want.paths); else emit undoWanted(m_want.hash); });
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int r) { if (r >= 0 && !m_follow) { m_follow = true; m_text->goTo(m_text->fileRow(r)); m_follow = false; } });
    // Beim Scrollen wandert die Markierung in der Dateiliste mit
    connect(m_text->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { if (m_follow || m_list->count() < 2) return; m_follow = true; m_list->setCurrentRow(m_text->fileAt(m_text->topRow())); m_follow = false; });
    applyPrefs();
}
void DiffView::applyPrefs() { m_text->applyPrefs(); m_close->setIcon(Theme::icon("close")); if (!m_want.root.isEmpty()) load(false); }
void DiffView::clear() { ++m_seq; m_loading = false; m_want = {}; m_diff = {}; m_conf = {}; m_take.clear(); m_text->setFiles({}, false); m_list->clear(); }
void DiffView::keyPressEvent(QKeyEvent *e) { if (e->key() == Qt::Key_Escape) emit closeWanted(); else QWidget::keyPressEvent(e); }
void DiffView::open(const DiffWant &w) {
    if (w.kind == DiffWant::Conflict && (m_want.kind != w.kind || m_want.paths != w.paths || m_want.root != w.root)) { m_conf = {}; m_take.clear(); }
    m_want = w; for (auto *b : {m_allA, m_allB, m_apply}) b->hide(); m_text->setSides({w.sideA, w.sideB, L("Both")});
    m_title->setFull(w.title, w.kind == DiffWant::Work || w.kind == DiffWant::Conflict); m_sub->setFull(w.sub); m_message->hide();
    m_act->setVisible(w.kind == DiffWant::Work || w.kind == DiffWant::Commit); m_act->setText(w.kind == DiffWant::Work ? L("Discard …") : L("Undo …")); m_act->setToolTip(w.kind == DiffWant::Work ? L("Back to the last commit") : L("Take back the changes of this commit"));
    load(true);
}
void DiffView::reload() { if (!m_want.root.isEmpty() && (m_want.kind == DiffWant::Work || m_want.kind == DiffWant::Conflict)) load(false); }
void DiffView::load(bool fresh) {
    m_loading = true; const int seq = ++m_seq;
    if (m_want.kind == DiffWant::Conflict) {
        QtConcurrent::run([w = m_want] { return Git::loadConflict(w.root, w.paths.value(0)); }).then(this, [this, seq, fresh](ConflictFile c) {
            if (seq != m_seq) return;
            m_loading = false; if (!c.ok) { emit closeWanted(); return; } // schon geloest
            if (c.raw != m_conf.raw || !m_conf.ok) m_take = QList<int>(c.count(), 0); // sonst bleibt die bisherige Wahl
            m_conf = std::move(c); showConflict(fresh);
        });
        return;
    }
    QtConcurrent::run([w = m_want] { return w.kind == DiffWant::Work ? Git::diffWork(w.root, w.paths) : Git::diffCommit(w.root, w.hash, w.kind == DiffWant::Stash); }).then(this, [this, seq, fresh](Diff d) {
        if (seq != m_seq) return;
        m_loading = false; m_diff = std::move(d); show(fresh);
    });
}
// Haken an einer Stelle oder Wahl an einem Konflikt
void DiffView::press(int n, int value) {
    if (n < 0 || n >= m_text->units().size()) return;
    const auto u = m_text->units()[n];
    if (m_want.kind == DiffWant::Conflict) { if (u.index < m_take.size()) { m_take[u.index] = m_take[u.index] == value ? 0 : value; showConflict(false); } return; }
    if (m_want.kind != DiffWant::Work || u.file >= m_diff.files.size()) return;
    auto &f = m_diff.files[u.file]; if (u.index >= f.sections.size()) return;
    ++m_seq; m_loading = false; // eine noch laufende Abfrage kennt diesen Haken nicht
    f.sections[u.index].on = value; m_text->setState(n, value);
    QList<bool> want; for (auto &s : f.sections) want << s.on; emit sectionsWanted(f.path, f.sections, want, f.foreign);
}
void DiffView::choice() { m_text->setFocus(Qt::OtherFocusReason); }
void DiffView::showConflict(bool fresh) {
    const int pos = m_text->verticalScrollBar()->value(), side = m_text->horizontalScrollBar()->value(), all = m_conf.count(); const bool pick = !m_conf.whole && !m_conf.module && all > 0; int left = 0; for (int t : m_take) left += !t;
    m_follow = true; m_list->clear(); m_list->parentWidget()->hide(); m_follow = false; m_count->clear(); m_message->hide();
    m_allA->setVisible(pick || m_conf.whole); m_allB->setVisible(pick || m_conf.whole); m_apply->setVisible(pick); m_apply->setEnabled(pick && !left);
    m_allA->setText(m_conf.whole ? (m_conf.hasA ? L("Take: %1") : L("Delete: %1")).arg(m_want.sideA) : L("All: %1").arg(m_want.sideA)); m_allB->setText(m_conf.whole ? (m_conf.hasB ? L("Take: %1") : L("Delete: %1")).arg(m_want.sideB) : L("All: %1").arg(m_want.sideB));
    m_sub->setFull(!pick ? L("Conflict") : left ? L("%1 of %2 conflicts chosen").arg(all - left).arg(all) : L("All conflicts chosen"));
    m_body->setVisible(pick); m_empty->setVisible(!pick);
    m_empty->setText(m_conf.module ? L("This is a repository of its own. Solve the conflict in a terminal.") : !m_conf.hasA || !m_conf.hasB ? L("One side changed the file, the other one deleted it.") : m_conf.whole ? L("This file can only be taken as a whole.") + "\n" + L("The version in the folder goes to the trash.") : L("There are no conflict marks left. Tick the file under “Changes” if it is right."));
    if (!pick) return;
    auto name = [](const QString &n, const QString &from) { return from.isEmpty() || from == "HEAD" ? n : n + "  ·  " + from; };
    m_text->setConflict(m_conf, m_take, name(m_want.sideA, m_conf.nameA), name(m_want.sideB, m_conf.nameB));
    if (fresh) { m_text->setUnit(0); m_text->setFocus(Qt::OtherFocusReason); } else { m_text->verticalScrollBar()->setValue(pos); m_text->horizontalScrollBar()->setValue(side); }
}
void DiffView::show(bool fresh) {
    if (m_diff.files.isEmpty() && m_diff.ok && !fresh && m_want.kind == DiffWant::Work) { emit closeWanted(); return; } // committet oder verworfen
    const int pos = m_text->verticalScrollBar()->value(), side = m_text->horizontalScrollBar()->value(); const bool many = m_diff.files.size() > 1; int add = 0, del = 0;
    m_follow = true; m_list->clear();
    for (auto &f : m_diff.files) {
        add += f.add; del += f.del; auto *i = new QListWidgetItem(f.path.section('/', -1) + (f.binary ? QString() : QString("   +%1 −%2").arg(f.add).arg(f.del)), m_list);
        i->setToolTip(f.path + (what(f).isEmpty() ? QString() : "\n" + what(f)));
    }
    m_list->parentWidget()->setVisible(many); m_text->setFiles(m_diff, many); if (fresh) m_text->setUnit(0, false);
    if (m_want.kind == DiffWant::Work) m_sub->setFull(m_want.sub + (m_text->units().isEmpty() ? QString() : "  ·  " + L("Tick the parts that go into the next commit")));
    const auto c = colors(); m_count->setText(m_diff.files.isEmpty() ? QString() : QString("<span style='color:%1'>+%2</span>&nbsp;&nbsp;<span style='color:%3'>−%4</span>").arg(c.addText.name()).arg(add).arg(c.delText.name()).arg(del));
    m_count->setToolTip(L("%1 lines added, %2 removed").arg(add).arg(del));
    // Die erste Zeile ist schon die Ueberschrift
    QStringList rest = m_diff.message.split('\n').mid(1); while (!rest.isEmpty() && rest.first().trimmed().isEmpty()) rest.removeFirst();
    m_message->setText(rest.mid(0, 8).join('\n') + (rest.size() > 8 ? "\n…" : "")); m_message->setToolTip(rest.size() > 8 ? rest.join('\n') : QString()); m_message->setVisible(!rest.isEmpty());
    m_body->setVisible(!m_diff.files.isEmpty()); m_empty->setVisible(m_diff.files.isEmpty()); m_empty->setText(!m_diff.ok ? L("Git cannot show these changes.") : m_want.kind == DiffWant::Commit ? L("This commit does not change any files.") : L("No changes"));
    if (!fresh) { m_text->verticalScrollBar()->setValue(pos); m_text->horizontalScrollBar()->setValue(side); }
    if (many) m_list->setCurrentRow(m_text->fileAt(m_text->topRow()));
    m_follow = false;
}
