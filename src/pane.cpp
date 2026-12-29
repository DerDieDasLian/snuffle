#include "i18n.h"
#include "pane.h"
#include "dbview.h"
#include "settings.h"
#include "tags.h"
#include "theme.h"
#include <QApplication>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFileSystemWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QStyledItemDelegate>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>
bool Pane::showHidden = false;
namespace {
struct Editor : QStyledItemDelegate {
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {40, cfgI("rowHeight") + (Theme::get().m3 ? 8 : 0)}; }
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        auto *v = static_cast<FileView *>(parent());
        w->setGeometry(o.rect.adjusted(8 + v->indent(v->dm()->at(i.row())) + v->iconSize() + 2, 1, -4, -1));
    }
    void setEditorData(QWidget *w, const QModelIndex &i) const override {
        auto *e = qobject_cast<QLineEdit *>(w);
        if (!e || e->isModified()) return;
        auto *m = static_cast<const DirModel *>(i.model());
        QString n = m->at(i.row()).name;
        e->setText(n);
        int d = m->at(i.row()).isDir ? -1 : n.lastIndexOf('.');
        if (d > 4 && n.left(d).endsWith(".tar")) d -= 4;
        // Der View markiert nach dem Oeffnen alles, darum danach nur den Namen ohne Endung
        QTimer::singleShot(0, e, [e, d, n] { e->setSelection(0, d > 0 ? d : n.size()); });
    }
};
}
FileView::FileView(DirModel *m, QWidget *p) : QTreeView(p), m_m(m) {
    setObjectName("files");
    setHeader(new HeaderView(this));
    setModel(m);
    setItemDelegate(new Editor(this));
    setRootIsDecorated(false); setItemsExpandable(false); setUniformRowHeights(true);
    setSelectionMode(ExtendedSelection); setSelectionBehavior(SelectRows); setAllColumnsShowFocus(true);
    setEditTriggers(NoEditTriggers); setContextMenuPolicy(Qt::CustomContextMenu);
    setDragEnabled(true); setAcceptDrops(true); setDragDropMode(DragDrop); setDropIndicatorShown(false);
    setVerticalScrollMode(ScrollPerPixel); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(NoFrame);
    header()->setStretchLastSection(false); header()->setSectionsMovable(false); header()->setMinimumSectionSize(50);
    header()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    for (int c : {ColDate, ColSize, ColKind}) header()->setSectionResizeMode(c, QHeaderView::Interactive);
    header()->resizeSection(ColDate, 158); header()->resizeSection(ColSize, 88); header()->resizeSection(ColKind, 120);
    header()->setSectionsClickable(true); header()->setSortIndicatorShown(true); header()->setSortIndicator(ColName, Qt::AscendingOrder);
    connect(m, &DirModel::gitChanged, viewport(), qOverload<>(&QWidget::update));
    applyPrefs();
}
void HeaderView::paintSection(QPainter *p, const QRect &r, int i) const {
    const Theme &t = Theme::get();
    bool sorted = sortIndicatorSection() == i;
    p->fillRect(r, t.bar);
    p->setPen(t.line);
    if (!t.m3) p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
    if (visualIndex(i) > 0 && !t.flat && !t.m3) p->drawLine(r.left(), r.top() + 6, r.left(), r.bottom() - 6);
    QFont f = font(); f.setPointSizeF(QApplication::font().pointSizeF() * 0.9); f.setWeight(sorted ? QFont::DemiBold : QFont::Normal);
    p->setFont(f); p->setPen(sorted ? t.text : t.dim);
    QRect x = r.adjusted(i == ColName ? (t.m3 ? 22 : 14) : 8, 0, sorted ? -22 : -8, 0);
    bool right = i == ColSize && t.flat; // im Finder steht "Groesse" links, die Werte rechts
    if (right && sorted) x = r.adjusted(8, 0, -22, 0);
    p->drawText(x, (right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, QFontMetrics(f).elidedText(model()->headerData(i, Qt::Horizontal).toString(), Qt::ElideRight, x.width()));
    if (!sorted) return;
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(t.dim, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    double cx = r.right() - 12, cy = r.center().y() + 0.5, d = sortIndicatorOrder() == Qt::AscendingOrder ? 2 : -2;
    p->drawPolyline(QPolygonF({{cx - 3.5, cy + d}, {cx, cy - d}, {cx + 3.5, cy + d}}));
}
void FileView::applyPrefs() {
    const bool m3 = Theme::get().m3; // groessere Zeilen und Formen
    m_o = {cfgI("rowHeight") + (m3 ? 8 : 0), cfgB("showIcons") ? cfgI("iconSize") + (m3 ? 5 : 0) : 0, cfgI("rowRadius"), cfgI("indent"), cfgB("altRows"), cfgB("expandable"), cfgB("showTags"), cfgB("gitBadges"), cfgB("colDate"), cfgB("colSize"), cfgB("colKind"), cfgB("colAuto"), m3 ? 4 : 0};
    header()->setVisible(cfgB("listHeader"));
    verticalScrollBar()->setSingleStep(m_o.row);
    columns();
    scheduleDelayedItemsLayout(); // Zeilenhoehe neu berechnen
}
void FileView::columns() {
    int w = viewport()->width();
    bool a = m_o.autoCols;
    setColumnHidden(ColKind, !m_o.kind || (a && w < 560)); setColumnHidden(ColDate, !m_o.date || (a && w < 400)); setColumnHidden(ColSize, !m_o.size || (a && w < 260));
}
void FileView::resizeEvent(QResizeEvent *e) { columns(); QTreeView::resizeEvent(e); }
bool FileView::onChevron(const QPoint &p, int *row) const {
    auto i = indexAt(p);
    if (!m_o.expand || !i.isValid() || !m_m->at(i.row()).isDir) return false;
    int x = columnViewportPosition(0) + 8 + indent(m_m->at(i.row()));
    *row = i.row();
    return p.x() >= x - 19 && p.x() < x;
}
void FileView::mousePressEvent(QMouseEvent *e) {
    int row;
    if (e->button() == Qt::LeftButton && onChevron(e->pos(), &row)) { emit toggle(row); return; }
    if (e->button() == Qt::BackButton || e->button() == Qt::ForwardButton) { e->ignore(); return; }
    QTreeView::mousePressEvent(e);
}
void FileView::mouseDoubleClickEvent(QMouseEvent *e) { int row; if (e->button() == Qt::LeftButton && onChevron(e->pos(), &row)) { emit toggle(row); return; } QTreeView::mouseDoubleClickEvent(e); }
void FileView::drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const Theme &t = Theme::get();
    const Entry &e = m_m->at(i.row());
    QRect row(8, o.rect.y(), viewport()->width() - 16, o.rect.height());
    const double rad = t.r(m_o.radius);
    bool sel = selectionModel()->isSelected(i.siblingAtColumn(0)), cur = i.row() == currentIndex().row();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    QColor text = t.text, dim = t.dim;
    const bool act = active && !m_dragging;
    if (t.m3) { // jede Zeile eine eigene Flaeche, aussen rund, innen fast eckig; ausgewaehlt wird sie zur Kapsel
        const int n = m_m->rowCount(), k = i.row(); auto with = [&](int x) { return x >= 0 && x < n && selectionModel()->isSelected(m_m->index(x, 0)); };
        const QRectF b = QRectF(row).adjusted(0, 1, 0, -1); const double big = b.height() / 2, small = qMin(5.0, big);
        const double a = sel ? (with(k - 1) ? small : big) : k == 0 ? big : small, z = sel ? (with(k + 1) ? small : big) : k == n - 1 ? big : small;
        QPainterPath s; s.moveTo(b.left(), b.top() + a); s.arcTo(b.left(), b.top(), 2 * a, 2 * a, 180, -90); s.arcTo(b.right() - 2 * a, b.top(), 2 * a, 2 * a, 90, -90); s.arcTo(b.right() - 2 * z, b.bottom() - 2 * z, 2 * z, 2 * z, 0, -90); s.arcTo(b.left(), b.bottom() - 2 * z, 2 * z, 2 * z, 270, -90); s.closeSubpath();
        p->setBrush(sel ? (act ? t.sel : t.inactive) : m_o.alt ? t.alt : t.bg); p->drawPath(s);
        if (sel && act) { text = t.selText; dim = t.selText; dim.setAlphaF(0.8f); }
        if (k == m_dropRow || (cur && !sel && active && hasFocus())) { p->setPen(QPen(t.tint, 2)); p->setBrush(Qt::NoBrush); p->drawPath(s); p->setPen(Qt::NoPen); }
    } else if (sel) { // benachbarte Zeilen werden ein Block mit feinen Trennlinien
        auto with = [&](int n) { return n >= 0 && n < m_m->rowCount() && selectionModel()->isSelected(m_m->index(n, 0)); };
        const bool above = with(i.row() - 1), below = with(i.row() + 1);
        const int more = int(rad) + 1;
        p->setBrush(act ? t.sel : t.inactive);
        p->save(); p->setClipRect(row, Qt::IntersectClip); p->drawRoundedRect(row.adjusted(0, above ? -more : 0, 0, below ? more : 0), rad, rad); p->restore();
        if (above) { QColor l = act && !t.flat ? QColor(Qt::white) : t.text; l.setAlphaF(0.13f); const int in = 10; p->fillRect(QRectF(row.x() + in, row.y(), row.width() - 2 * in, 1 / devicePixelRatioF()), l); }
        if (act && !t.flat) { text = Qt::white; dim = QColor(255, 255, 255, 215); }
    } else if (m_o.alt && i.row() % 2) { p->setBrush(t.alt); p->drawRoundedRect(row, rad, rad); }
    if (!t.m3 && (i.row() == m_dropRow || (cur && !sel && active && hasFocus()))) { p->setPen(QPen(t.flat ? t.tint : t.accent, i.row() == m_dropRow ? 2 : 1)); p->setBrush(Qt::NoBrush); p->drawRoundedRect(QRectF(row).adjusted(1, 1, -1, -1), rad, rad); }
    if (cut.contains(e.path()) || (faded && faded(e))) p->setOpacity(0.45);
    QFontMetrics fm(font());
    int y = o.rect.y(), h = o.rect.height();
    for (int c = 0; c < ColCount; ++c) {
        if (isColumnHidden(c)) continue;
        QRect r(columnViewportPosition(c), y, columnWidth(c), h);
        if (c != ColName) {
            p->setPen(dim);
            p->drawText(r.adjusted(8, 0, c == ColSize ? -16 : -8, 0), int(c == ColSize ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, fm.elidedText(m_m->data(m_m->index(i.row(), c), Qt::DisplayRole).toString(), Qt::ElideRight, r.width() - 16));
            continue;
        }
        int x = r.x() + 8 + indent(e), right = r.right() - 8;
        if (m_o.expand && e.isDir && !showDir) {
            p->setPen(QPen(sel && act ? t.selText : t.dim, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            double cx = x - 9, cy = y + h / 2.0;
            p->drawPolyline(e.open ? QPolygonF({{cx - 3.5, cy - 1.7}, {cx, cy + 1.8}, {cx + 3.5, cy - 1.7}}) : QPolygonF({{cx - 1.7, cy - 3.5}, {cx + 1.8, cy}, {cx - 1.7, cy + 3.5}}));
        }
        if (m_o.icon) p->drawPixmap(x, y + (h - m_o.icon) / 2, Theme::file(iconOf(e), m_o.icon, devicePixelRatioF()));
        x += m_o.icon ? m_o.icon + 7 : 2;
        p->setPen(Qt::NoPen);
        if (m_o.tags) for (int k = e.tags.size() - 1; k >= 0; --k) {
            p->setBrush(Tags::color(e.tags[k]));
            if (sel && act && !t.flat) p->setPen(QPen(t.selText, 1));
            p->drawEllipse(QRectF(right - 9, y + h / 2.0 - 4.5, 9, 9));
            right -= 12;
        }
        if (char g = m_o.git ? m_m->git(e) : 0) {
            const char *s = g == 'M' ? "M" : g == 'A' ? "✓" : g == 'U' ? "!" : "U";
            QColor gc = g == 'M' ? QColor(t.dark ? "#e8a33d" : "#a86400") : g == 'U' ? QColor(t.dark ? "#ff7b72" : "#c4312a") : QColor(t.dark ? "#5cc46e" : "#1f7f35");
            p->setPen(sel && act && !t.flat ? t.selText : gc);
            p->drawText(QRect(right - 14, y, 14, h), Qt::AlignCenter, QString::fromUtf8(s));
            right -= 18;
        }
        int w = qMax(0, right - x - 4);
        p->setPen(text);
        QString n = fm.elidedText(shownName(e), Qt::ElideMiddle, w);
        p->drawText(QRect(x, y, w, h), Qt::AlignVCenter | Qt::TextSingleLine, n);
        if (showDir) {
            int nw = fm.horizontalAdvance(n) + 12;
            if (w - nw > 50) { p->setPen(dim); QString d = e.dir; if (d.startsWith(QDir::homePath())) d = '~' + d.mid(QDir::homePath().size()); p->drawText(QRect(x + nw, y, w - nw, h), Qt::AlignVCenter | Qt::TextSingleLine, fm.elidedText(d, Qt::ElideMiddle, w - nw)); }
        }
    }
    p->restore();
}
void FileView::paintEvent(QPaintEvent *e) {
    QTreeView::paintEvent(e);
    QPainter p(viewport());
    if (m_m->rowCount() == 0 && !message.isEmpty()) { p.setPen(Theme::get().dim); p.drawText(viewport()->rect(), Qt::AlignCenter | Qt::TextWordWrap, message); }
    if (const Theme &t = Theme::get(); m_o.alt && !t.flat && !t.m3 && (m_m->rowCount() || message.isEmpty())) { // Streifen laufen wie im Finder bis unten weiter
        const int n = m_m->rowCount(); int y = n ? visualRect(m_m->index(n - 1, 0)).bottom() + 1 : 0;
        p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(t.alt);
        if (!n || y > 0) for (int k = n; y < viewport()->height() && m_o.row > 0; ++k, y += m_o.row) if (k % 2) p.drawRoundedRect(QRect(8, y, viewport()->width() - 16, m_o.row), m_o.radius, m_o.radius);
        p.setRenderHint(QPainter::Antialiasing, false); p.setBrush(Qt::NoBrush);
    }
    if (m_dropRow == -1) { p.setPen(QPen(Theme::get().accent, 2)); p.drawRect(viewport()->rect().adjusted(1, 1, -1, -1)); }
}
void FileView::keyPressEvent(QKeyEvent *e) {
    auto mod = e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
    if (state() == EditingState) return QTreeView::keyPressEvent(e);
    if (mod == Qt::ControlModifier && e->key() == Qt::Key_Down) { emit open(); return; }
    if (!mod) {
        QString f = m_m->filter();
        switch (e->key()) {
        case Qt::Key_Return: case Qt::Key_Enter: if (cfgS("enterKey") == "rename") emit rename(); else emit open(); return;
        case Qt::Key_Right: case Qt::Key_Left: {
            bool right = e->key() == Qt::Key_Right;
            int r = currentIndex().row();
            if (cfgS("arrowKeys") == "navigate") { if (right) emit open(); else emit up(); return; }
            if (r < 0 || r >= m_m->rowCount()) return;
            const Entry &x = m_m->at(r);
            if (m_o.expand && !showDir && x.isDir && x.open != right) { emit toggle(r); return; }
            if (!right && x.depth > 0) { while (r > 0 && m_m->at(r).depth >= x.depth) --r; setCurrentIndex(m_m->index(r, 0)); }
            return;
        }
        case Qt::Key_Backspace: if (f.isEmpty()) emit up(); else emit typed(f.chopped(1)); return;
        case Qt::Key_Escape: emit escape(); return;
        case Qt::Key_Space: if (f.isEmpty()) { if (!e->isAutoRepeat()) emit preview(); return; } break;
        }
        if (!e->text().isEmpty() && e->text().at(0).isPrint()) { emit typed(f + e->text()); return; }
    }
    QTreeView::keyPressEvent(e);
}
static QStringList localPaths(const QMimeData *m) { QStringList r; for (auto &u : m->urls()) if (u.isLocalFile()) { QString p = u.toLocalFile(); while (p.size() > 1 && p.endsWith('/')) p.chop(1); r << p; } return r; }
QString FileView::target(const QPoint &pt, int *row) const {
    auto i = indexAt(pt);
    if (i.isValid() && m_m->at(i.row()).isDir) { if (row) *row = i.row(); return m_m->at(i.row()).path(); }
    if (row) *row = -1;
    return dropDir;
}
QPixmap FileView::dragPicture() const {
    const Theme &t = Theme::get(); const double dpr = devicePixelRatioF();
    QList<int> rows; for (auto &i : selectionModel()->selectedRows()) rows << i.row();
    std::sort(rows.begin(), rows.end());
    if (rows.isEmpty()) return {};
    const int all = rows.size(), n = qMin(all, 11), h = 21, ic = 16, x0 = all > 1 ? 12 : 2, y0 = all > 1 ? 10 : 2; QFontMetrics fm(font());
    int wide = 0; for (int k = 0; k < n; ++k) wide = qMax(wide, qMin(260, fm.horizontalAdvance(m_m->at(rows[k]).name)));
    QPixmap pm(QSize(x0 + ic + 6 + wide + 18, y0 + n * h + 2) * dpr); pm.setDevicePixelRatio(dpr); pm.fill(Qt::transparent);
    QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setFont(font());
    for (int k = 0; k < n; ++k) {
        const Entry &e = m_m->at(rows[k]); const int y = y0 + k * h; const QString s = fm.elidedText(e.name, Qt::ElideMiddle, 260);
        p.setOpacity(k < 6 || all < 8 ? 0.95 : qMax(0.12, 0.95 - (k - 5) * 0.16)); // nach unten ausblenden
        p.drawPixmap(x0, y + (h - ic) / 2, Theme::file(iconOf(e), ic, dpr));
        QRectF r(x0 + ic + 4, y + 1, fm.horizontalAdvance(s) + 14, h - 2);
        p.setPen(Qt::NoPen); p.setBrush(t.sel); p.drawRoundedRect(r, t.flat ? 3 : 9, t.flat ? 3 : 9); p.setPen(t.selText); p.drawText(r, Qt::AlignCenter, s);
    }
    if (all > 1) {
        p.setOpacity(1); QFont f = font(); f.setPointSizeF(f.pointSizeF() * 0.85); f.setBold(true); const QString s = QLocale().toString(all); const double w = qMax(18, QFontMetrics(f).horizontalAdvance(s) + 10);
        p.setPen(Qt::NoPen); p.setBrush(QColor("#d92f27")); p.drawRoundedRect(QRectF(0, 0, w, 18), 9, 9); p.setFont(f); p.setPen(Qt::white); p.drawText(QRectF(0, 0, w, 18), Qt::AlignCenter, s);
    }
    return pm;
}
void FileView::startDrag(Qt::DropActions) {
    auto *m = new QMimeData;
    QList<QUrl> u;
    for (auto &i : selectionModel()->selectedRows()) u << QUrl::fromLocalFile(m_m->at(i.row()).path());
    if (u.isEmpty()) { delete m; return; }
    m->setUrls(u);
    auto *d = new QDrag(this);
    d->setMimeData(m);
    d->setPixmap(dragPicture()); d->setHotSpot({6, 6});
    m_dragging = true; viewport()->update(); // die Zeilen selbst werden solange grau
    QPointer<FileView> alive(this); d->exec(Qt::CopyAction | Qt::MoveAction, Qt::MoveAction);
    if (alive) { m_dragging = false; viewport()->update(); }
}
void FileView::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void FileView::dragMoveEvent(QDragMoveEvent *e) {
    int row;
    QString t = target(e->position().toPoint(), &row);
    bool inner = qobject_cast<FileView *>(e->source());
    bool copy = !inner || (cfgS("dropAction") == "copy" ? !(e->modifiers() & Qt::ShiftModifier) : bool(e->modifiers() & Qt::ControlModifier));
    bool ok = e->mimeData()->hasUrls() && !t.isEmpty();
    if (ok && inner && !copy) for (auto &p : localPaths(e->mimeData())) if (p == t || p.left(p.lastIndexOf('/')) == t) ok = false;
    m_dropRow = ok ? row : -2;
    viewport()->update();
    if (!ok) { e->ignore(); return; }
    e->setDropAction(copy ? Qt::CopyAction : Qt::MoveAction);
    e->accept();
}
void FileView::dragLeaveEvent(QDragLeaveEvent *) { m_dropRow = -2; viewport()->update(); }
void FileView::dropEvent(QDropEvent *e) {
    QString t = target(e->position().toPoint());
    QStringList l = localPaths(e->mimeData());
    bool move = qobject_cast<FileView *>(e->source()) && (cfgS("dropAction") == "copy" ? bool(e->modifiers() & Qt::ShiftModifier) : !(e->modifiers() & Qt::ControlModifier));
    m_dropRow = -2; viewport()->update();
    if (t.isEmpty() || l.isEmpty()) { e->ignore(); return; }
    e->setDropAction(Qt::CopyAction); // die Quelle soll selbst nichts loeschen, das macht Ops
    e->accept();
    emit dropped(l, t, move);
}

PathBar::PathBar(QWidget *p) : QWidget(p) {
    setObjectName("pathbar"); setAttribute(Qt::WA_StyledBackground); setFixedHeight(27); setMouseTracking(true);
    m_edit = new QLineEdit(this); m_edit->hide(); m_edit->installEventFilter(this); m_edit->setPlaceholderText(L("Path, sftp://… or ftp://…"));
    connect(m_edit, &QLineEdit::returnPressed, this, [this] {
        QString t = m_edit->text().trimmed();
        m_edit->hide(); emit done();
        if (t.startsWith('~')) t = QDir::homePath() + t.mid(1);
        if (!t.isEmpty()) emit go(t);
    });
}
void PathBar::setLoc(const QString &l, const QString &title) {
    m_loc = l; m_parts.clear(); m_hover = -1;
    if (l.startsWith('/')) {
        QString home = QDir::homePath(), acc;
        QStringList s = l.split('/', Qt::SkipEmptyParts);
        if (l == home || l.startsWith(home + '/')) { m_parts << Part{L("Home"), home, {}}; acc = home; s = l.mid(home.size()).split('/', Qt::SkipEmptyParts); }
        else if (isS3Path(l) && s.size() > 5) { acc = '/' + s.mid(0, 6).join('/'); m_parts << Part{s[5], acc, {}}; s = s.mid(6); }
        else if (isRemotePath(l) && s.size() > 4) {
            acc = '/' + s.mid(0, 5).join('/');
            QString host = s[4].section("host=", 1).section(',', 0, 0), user = s[4].section("user=", 1).section(',', 0, 0);
            m_parts << Part{host.isEmpty() ? s[4] : user.isEmpty() ? host : user + '@' + host, acc, {}}; s = s.mid(5);
        } else m_parts << Part{L("Computer"), "/", {}};
        for (auto &x : s) { acc += '/' + x; m_parts << Part{x, acc, {}}; }
    } else m_parts << Part{title, l, {}};
    layoutParts(); update();
}
void PathBar::layoutParts() {
    QFont f = QApplication::font(); f.setPointSizeF(f.pointSizeF() * 0.9); setFont(f);
    QFontMetrics fm(f);
    int total = 12;
    for (auto &p : m_parts) { p.r = QRect(0, 0, fm.horizontalAdvance(p.text) + 30, height()); total += p.r.width() + 14; }
    int first = 0; // zu lang: vorne weglassen
    while (total > width() && first < m_parts.size() - 1) total -= m_parts[first++].r.width() + 14;
    int x = 8;
    for (int i = 0; i < m_parts.size(); ++i) { if (i < first) { m_parts[i].r = {}; continue; } m_parts[i].r.moveLeft(x); x += m_parts[i].r.width() + 14; }
}
void PathBar::resizeEvent(QResizeEvent *) { m_edit->setGeometry(rect().adjusted(6, 2, -6, -3)); layoutParts(); }
void PathBar::edit() { m_edit->setText(m_loc.startsWith('/') ? m_loc : QString()); m_edit->show(); m_edit->setFocus(); m_edit->selectAll(); }
bool PathBar::eventFilter(QObject *o, QEvent *e) {
    if (e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) e->accept();
    if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) { m_edit->hide(); emit done(); return true; }
    if (e->type() == QEvent::FocusOut) m_edit->hide();
    return QWidget::eventFilter(o, e);
}
void PathBar::paintEvent(QPaintEvent *e) {
    QWidget::paintEvent(e);
    const Theme &t = Theme::get();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < m_parts.size(); ++i) {
        auto &x = m_parts[i];
        if (x.r.isNull()) continue;
        bool last = i == m_parts.size() - 1;
        if (i == m_hover) { p.setPen(Qt::NoPen); p.setBrush(t.inactive); p.drawRoundedRect(x.r.adjusted(1, 4, -1, -3), t.r(5), t.r(5)); }
        p.setPen(last || i == m_hover ? t.text : t.dim);
        bool dir = x.loc.startsWith('/');
        if (dir) p.drawPixmap(x.r.x() + 6, (height() - 14) / 2 + 1, x.loc == "/" ? Theme::pixmap("drive", 14, devicePixelRatioF(), t.dim) : Theme::file("dir", 14, devicePixelRatioF()));
        p.drawText(x.r.adjusted(dir ? 24 : 6, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, x.text);
        if (!last) p.drawPixmap(x.r.right() + 1, height() / 2 - 6, Theme::pixmap("forward", 12, devicePixelRatioF(), t.dim));
    }
}
void PathBar::mouseMoveEvent(QMouseEvent *e) {
    int h = -1;
    for (int i = 0; i < m_parts.size(); ++i) if (m_parts[i].r.contains(e->pos())) h = i;
    if (h != m_hover) { m_hover = h; update(); }
}
void PathBar::leaveEvent(QEvent *) { m_hover = -1; update(); }
void PathBar::mousePressEvent(QMouseEvent *e) {
    for (auto &x : m_parts) if (x.r.contains(e->pos())) { emit go(x.loc); emit done(); return; }
    edit();
}

Pane::Pane(QWidget *p) : QWidget(p), m_cancel(std::make_shared<std::atomic<bool>>()) {
    m_model = new DirModel(this);
    m_path = new PathBar(this);
    m_view = new FileView(m_model, this);
    m_foot = new QLabel(this); m_foot->setObjectName("footer"); m_foot->setTextFormat(Qt::PlainText); m_foot->setMinimumWidth(1);
    m_stack = new QStackedWidget(this); m_stack->addWidget(m_view);
    m_foot->setAlignment(Qt::AlignCenter);
    m_strip = new QWidget; m_strip->setFixedHeight(2); m_strip->setAutoFillBackground(true);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0);
    l->addWidget(m_strip); l->addWidget(m_stack, 1); l->addWidget(m_path); l->addWidget(m_foot);
    setMinimumWidth(240);
    m_watch = new QFileSystemWatcher(this);
    m_reload.setSingleShot(true); m_reload.setInterval(150);
    connect(m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { if (!m_reload.isActive()) m_reload.start(); });
    connect(&m_reload, &QTimer::timeout, this, &Pane::reload);
    connect(m_path, &PathBar::go, this, [this](QString t) {
        static const QRegularExpression uri("^[a-z]+://");
        if (uri.match(t).hasMatch()) { emit openUri(t); return; }
        QFileInfo f(t);
        if (t.startsWith('/') && !isRemotePath(t) && f.isFile()) go(f.path(), f.fileName()); else go(t.startsWith('/') && t.size() > 1 ? QDir::cleanPath(t) : t);
    });
    connect(m_path, &PathBar::done, this, &Pane::focusView);
    connect(m_view, &FileView::open, this, &Pane::openCurrent);
    connect(m_view, &QTreeView::doubleClicked, this, [this] { if (!cfgB("singleClick")) openCurrent(); });
    connect(m_view, &QTreeView::clicked, this, [this] { if (cfgB("singleClick") && !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) openCurrent(); });
    connect(m_view, &FileView::toggle, this, &Pane::toggle);
    connect(m_view, &FileView::rename, this, &Pane::renameWanted);
    connect(m_view, &FileView::up, this, &Pane::up);
    connect(m_view, &FileView::preview, this, &Pane::preview);
    connect(m_view, &FileView::switchPane, this, &Pane::switchPane);
    connect(m_view, &FileView::typed, this, &Pane::typed);
    connect(m_view, &FileView::escape, this, [this] {
        if (!m_model->filter().isEmpty()) applyFilter({});
        else if (!m_needle.isEmpty()) { emit searchEnded(); }
        else { m_view->clearSelection(); emit escaped(); }
    });
    connect(m_view, &QWidget::customContextMenuRequested, this, [this](QPoint pt) { emit menu(m_view->viewport()->mapToGlobal(pt)); });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { updateFooter(); emit selectionChanged(); });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] { updateFooter(); emit selectionChanged(); });
    connect(m_view->header(), &QHeaderView::sortIndicatorChanged, this, [this] { if (m_needle.isEmpty()) load(true); else { auto e = m_model->all(); sortEntries(e, m_view->header()->sortIndicatorSection(), m_view->header()->sortIndicatorOrder()); m_model->setEntries(e); } });
}
QString Pane::title() const {
    if (m_loc.startsWith("tag:")) return L("Tag: %1").arg(Tags::label(m_loc.mid(4)));
    if (isDb()) return Db::find(m_loc).name;
    return m_loc == "/" ? L("Computer") : m_loc.section('/', -1);
}
void Pane::setActive(bool a, bool split) {
    m_view->active = a;
    QPalette p; p.setColor(QPalette::Window, a && split ? Theme::get().tint : Theme::get().bar); m_strip->setPalette(p);
    m_view->viewport()->update();
}
void Pane::applyPrefs() {
    QString pb = cfgS("pathBar");
    if (pb == "auto") pb = cfgS("look") == "flat" ? "top" : "bottom";
    auto *l = static_cast<QVBoxLayout *>(layout());
    l->removeWidget(m_path); l->insertWidget(pb == "top" ? 1 : 2, m_path);
    m_path->setVisible(pb != "off");
    m_foot->setVisible(cfgB("statusBar") && !isDb() && !m_compact);
    m_view->applyPrefs();
    if (m_db) m_db->applyPrefs();
    if (!m_loc.isEmpty()) m_path->setLoc(m_loc, title());
    if (!cfgB("expandable")) m_open.clear();
    updateFooter();
}
void Pane::toggle(int row) {
    if (row < 0 || row >= m_model->rowCount() || dir().isEmpty() || !m_needle.isEmpty()) return;
    Entry e = m_model->at(row);
    QString p = e.path();
    auto cut = [&](Entries l) { // Unterbaum entfernen
        int i = 0; while (i < l.size() && l[i].path() != p) ++i;
        if (i == l.size()) return l;
        int n = i + 1; while (n < l.size() && l[n].depth > l[i].depth) ++n;
        l.remove(i + 1, n - i - 1); l[i].open = false;
        return l;
    };
    if (e.open) { for (auto it = m_open.begin(); it != m_open.end();) if (*it == p || it->startsWith(p + '/')) it = m_open.erase(it); else ++it; m_watch->removePath(p); apply(cut(m_model->all()), true); return; }
    m_open.insert(p);
    if (!isRemotePath(p)) m_watch->addPath(p);
    auto c = m_cancel;
    int col = m_view->header()->sortIndicatorSection(); auto ord = m_view->header()->sortIndicatorOrder();
    QtConcurrent::run([p, c, col, ord, h = showHidden, x = m_open] { return loadDir(p, h, col, ord, c, x); }).then(this, [this, c, p](LoadResult r) {
        if (*c || !m_open.contains(p)) return;
        Entries l = m_model->all();
        for (int i = 0; i < l.size(); ++i) if (l[i].path() == p) {
            if (l[i].open) return;
            l[i].open = true;
            for (auto &k : r.entries) k.depth += l[i].depth + 1;
            Entries tail = l.mid(i + 1); l.resize(i + 1); l += r.entries; l += tail;
            apply(std::move(l), true);
            return;
        }
    });
}
void Pane::typed(const QString &f) {
    if (cfgS("typing") == "filter") { applyFilter(f); return; }
    if (!m_jumpT.isValid() || m_jumpT.elapsed() > cfgI("jumpDelay")) m_jump.clear();
    m_jumpT.start(); m_jump += f;
    for (int i = 0; i < m_model->rowCount(); ++i) if (m_model->at(i).name.startsWith(m_jump, Qt::CaseInsensitive)) { m_view->setCurrentIndex(m_model->index(i, 0)); return; }
}
void Pane::focusView() { if (m_view->editing()) return; if (isDb()) m_db->focusMain(); else m_view->setFocus(); }
void Pane::go(const QString &loc, const QString &sel) {
    if (loc.isEmpty()) return;
    if (loc != m_loc) { if (!m_loc.isEmpty()) m_back << m_loc; m_fwd.clear(); }
    m_loc = loc; m_want = sel;
    load(false);
}
void Pane::back() { if (m_back.isEmpty()) return; m_fwd << m_loc; m_want = m_loc.section('/', -1); m_loc = m_back.takeLast(); load(false); }
void Pane::forward() { if (m_fwd.isEmpty()) return; m_back << m_loc; m_loc = m_fwd.takeLast(); load(false); }
void Pane::up() {
    if (m_loc.startsWith("sqlite:")) { go(m_loc.mid(7).section('/', 0, -2), m_loc.section('/', -1)); return; }
    if (!m_loc.startsWith('/') || m_loc == "/") return;
    int i = m_loc.lastIndexOf('/');
    go(i > 0 ? m_loc.left(i) : "/", m_loc.mid(i + 1));
}
void Pane::reload() { if (isDb()) return; if (m_needle.isEmpty()) load(true); }
void Pane::selectLater(const QString &p) {
    QString d = p.left(qMax(1, int(p.lastIndexOf('/'))));
    if (d == m_loc || m_open.contains(d)) { m_want = p; reload(); }
}
void Pane::load(bool keep) {
    *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>();
    m_reload.stop();
    if (!keep) {
        if (!m_needle.isEmpty()) { m_needle.clear(); emit searchEnded(); }
        m_truncated = false; m_git = {}; m_gitKnown = false; m_free.clear(); m_model->setGit({}); m_view->showDir = m_loc.startsWith("tag:");
        m_path->setLoc(m_loc, title());
        if (!m_watch->directories().isEmpty()) m_watch->removePaths(m_watch->directories());
        if (!dir().isEmpty() && !isRemotePath(m_loc)) m_watch->addPath(m_loc);
        m_view->dropDir = dir(); m_open.clear(); m_model->root = dir();
    }
    if (isDb()) {
        if (!m_db) { m_db = new DbView; m_stack->addWidget(m_db); }
        m_stack->setCurrentWidget(m_db); m_foot->hide();
        m_db->openConnection(Db::find(m_loc), std::exchange(m_dbPw, {}));
        m_model->setFilter({}); m_model->setEntries({});
        emit changed();
        return;
    }
    if (m_stack->currentWidget() != m_view) { m_stack->setCurrentWidget(m_view); m_foot->setVisible(cfgB("statusBar") && !m_compact); }
    if (!keep) { m_busy = true; emit changed(); }
    auto c = m_cancel;
    int col = m_view->header()->sortIndicatorSection();
    auto ord = m_view->header()->sortIndicatorOrder();
    // Nur wenn das Laden dauert (z.B. Server), alten Inhalt durch einen Hinweis ersetzen
    if (!keep) QTimer::singleShot(200, this, [this, c] { if (!*c && m_busy) { m_view->message = L("Loading …"); m_model->setFilter({}); m_model->setEntries({}); } });
    QtConcurrent::run([loc = m_loc, h = showHidden, col, ord, c, x = m_open] {
        LoadResult r = loc.startsWith("tag:") ? loadTag(loc.mid(4), col, ord, c) : loadDir(loc, h, col, ord, c, x);
        QString free;
        if (loc.startsWith('/') && !isRemotePath(loc)) { QStorageInfo s(loc); if (s.isValid()) free = L("%1 available").arg(humanSize(s.bytesAvailable())); }
        return std::pair{std::move(r), free};
    }).then(this, [this, c, keep](std::pair<LoadResult, QString> res) {
        if (*c) return;
        if (keep && m_view->editing()) { m_reload.start(); return; } // laufendes Umbenennen nicht stoeren
        m_busy = false; m_free = res.second;
        auto &r = res.first;
        m_view->message = !r.error.isEmpty() ? r.error : m_loc.startsWith("tag:") ? L("Nothing has this tag yet") : L("Empty folder");
        if (!keep) m_model->setFilter({});
        apply(std::move(r.entries), keep);
        updateFooter(); refreshGit();
        m_view->viewport()->update();
        emit loaded();
    });
}
void Pane::apply(Entries n, bool keep) {
    if (keep && m_want.isEmpty() && n == m_model->all()) return;
    QSet<QString> sel; QString cur; int row = m_view->currentIndex().row(), scroll = m_view->verticalScrollBar()->value();
    if (keep) { for (auto &e : selected()) sel.insert(e.path()); if (auto *e = current()) cur = e->path(); }
    m_model->setEntries(std::move(n));
    if (keep) {
        QItemSelection s;
        int now = -1;
        if (!sel.isEmpty() || !cur.isEmpty()) for (int i = 0; i < m_model->rowCount(); ++i) { QString p = m_model->at(i).path(); if (sel.contains(p)) s.select(m_model->index(i, 0), m_model->index(i, ColCount - 1)); if (p == cur) now = i; }
        if (now < 0) now = qMin(row, m_model->rowCount() - 1); // geloescht: beim Nachbarn bleiben
        if (now >= 0) m_view->selectionModel()->setCurrentIndex(m_model->index(now, 0), QItemSelectionModel::NoUpdate);
        m_view->selectionModel()->select(s, QItemSelectionModel::ClearAndSelect);
        m_view->verticalScrollBar()->setValue(scroll);
    }
    if (!m_want.isEmpty()) select(std::exchange(m_want, {}));
    else if (!keep && m_model->rowCount()) m_view->selectionModel()->setCurrentIndex(m_model->index(0, 0), QItemSelectionModel::NoUpdate);
}
void Pane::refreshGit() {
    if (dir().isEmpty()) return;
    int seq = ++m_gitSeq;
    if (isS3Path(m_loc)) { m_git = {}; m_gitKnown = true; m_model->setGit({}); updateFooter(); emit gitChanged(); return; } // jede Nachfrage kostet dort Zeit und oft Geld
    Git::status(this, m_loc, [this, seq](GitInfo g) { if (seq != m_gitSeq || isDb()) return; m_git = g; m_gitKnown = true; m_model->setGit(g.status); updateFooter(); emit gitChanged(); });
}
void Pane::select(const QString &n) {
    int r = m_model->rowOf(n.startsWith('/') ? n : m_loc == "/" ? '/' + n : m_loc + '/' + n);
    if (r < 0) return;
    auto i = m_model->index(r, 0);
    m_view->selectionModel()->setCurrentIndex(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_view->scrollTo(i, QAbstractItemView::EnsureVisible);
}
QList<Entry> Pane::selected() const { QList<Entry> r; if (!isDb()) for (auto &i : m_view->selectionModel()->selectedRows()) r << m_model->at(i.row()); return r; }
QStringList Pane::selectedPaths() const { QStringList r; for (auto &e : selected()) r << e.path(); return r; }
const Entry *Pane::current() const { auto i = m_view->currentIndex(); return i.isValid() && i.row() < m_model->rowCount() ? &m_model->at(i.row()) : nullptr; }
void Pane::openCurrent() {
    const Entry *e = current();
    if (!e) return;
    QString p = e->path();
    if (e->isDir) go(p); else emit openFile(p);
}
void Pane::applyFilter(const QString &f) {
    m_model->setFilter(f);
    m_view->message = f.isEmpty() ? L("Empty folder") : L("No match in this folder. Ctrl+F also searches subfolders.");
    if (m_model->rowCount()) m_view->selectionModel()->setCurrentIndex(m_model->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    updateFooter();
}
void Pane::search(const QString &needle) {
    if (isDb() || dir().isEmpty()) return;
    if (needle.trimmed().isEmpty()) { if (!m_needle.isEmpty()) { m_needle.clear(); load(false); } return; }
    *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>();
    m_reload.stop();
    m_needle = needle.trimmed(); m_busy = true; m_truncated = false;
    m_view->message = L("Searching …"); m_view->showDir = true;
    m_model->setGit({}); m_model->setFilter({}); m_model->setEntries({});
    auto c = m_cancel;
    QtConcurrent::run([this, c, root = m_loc, n = m_needle, h = showHidden || cfgB("searchHidden"), lim = cfgI("searchLimit")] {
        return searchTree(root, n, h, c, [this, c](Entries e) { QMetaObject::invokeMethod(this, [this, c, e = std::move(e)] { if (!*c) { m_model->append(e); updateFooter(); } }); }, lim);
    }).then(this, [this, c](bool cut) { if (*c) return; m_busy = false; m_truncated = cut; m_view->message = L("Nothing found"); m_view->viewport()->update(); updateFooter(); emit loaded(); });
}
void Pane::updateFooter() {
    int n = m_model->rowCount(), s = 0;
    qint64 size = 0;
    for (auto &i : m_view->selectionModel()->selectedRows()) { ++s; auto &e = m_model->at(i.row()); if (!e.isDir) size += e.size; }
    QStringList l;
    if (!m_model->filter().isEmpty()) l << L("Filter “%1”").arg(m_model->filter());
    if (!m_needle.isEmpty()) l << QString(L("%1 results")).arg(n) + (m_busy ? " …" : m_truncated ? " " + L("(limit reached)") : "");
    else l << (s ? QString(L("%1 of %2 selected")).arg(s).arg(n) + (size ? " (" + humanSize(size) + ")" : "") : n == 1 ? L("1 item") : QString(L("%1 items")).arg(n));
    if (!m_free.isEmpty()) l << m_free;
    QString t = l.join(", ");
    if (!m_git.branch.isEmpty()) t += "   ·   " + m_git.branch + (m_git.ahead ? QString(" ↑%1").arg(m_git.ahead) : "") + (m_git.behind ? QString(" ↓%1").arg(m_git.behind) : "");
    m_foot->setText(t);
}
