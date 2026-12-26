#include "i18n.h"
#include "quicklook.h"
#include "dialogs.h"
#include "pane.h"
#include "player.h"
#include "preview.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"
#include "fileops.h"
#include "chooser.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QImageWriter>
#include <QJsonArray>
#include <QLineEdit>
#include <QMenu>
#include <QPageSize>
#include <QPdfWriter>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImageReader>
#include <QLabel>
#include <QMovie>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWindow>
#include <QtConcurrent>
#include <cmath>
#include <sys/stat.h>
// ---- Bild
QSizeF ImageView::fit() const {
    if (m_img.isNull()) return {};
    const QSizeF real = QSizeF(m_img.size()) / (m_icon ? m_img.devicePixelRatio() : devicePixelRatioF()); QSizeF s = real.scaled(size(), Qt::KeepAspectRatio);
    return s.width() > real.width() ? real : s; // kleine Bilder nicht aufblasen
}
void ImageView::clamp() { const QSizeF s = fit() * m_zoom; const double x = qMax(0.0, (s.width() - width()) / 2), y = qMax(0.0, (s.height() - height()) / 2); m_off = {qBound(-x, m_off.x(), x), qBound(-y, m_off.y(), y)}; setCursor(x || y ? Qt::OpenHandCursor : Qt::ArrowCursor); }
void ImageView::zoom(double f, QPointF at) {
    if (m_img.isNull() || m_icon) return;
    const double z = qBound(1.0, m_zoom * f, 40.0), k = z / m_zoom; const QPointF c = at - QPointF(width() / 2.0, height() / 2.0); // Punkt unter der Maus bleibt stehen
    m_off = c - (c - m_off) * k; m_zoom = z; clamp(); update();
}
void ImageView::wheelEvent(QWheelEvent *e) { zoom(std::pow(1.0015, e->angleDelta().y()), e->position()); e->accept(); }
void ImageView::mouseMoveEvent(QMouseEvent *e) { if (!(e->buttons() & Qt::LeftButton)) return; m_off += e->position() - m_last; m_last = e->position(); clamp(); update(); }
void ImageView::mouseDoubleClickEvent(QMouseEvent *e) { if (m_zoom > 1.01) { m_zoom = 1; m_off = {}; clamp(); update(); } else { const double real = m_img.width() / devicePixelRatioF() / qMax(1.0, fit().width()); zoom(qMax(2.0, real), e->position()); } }
void ImageView::setMovie(const QString &path) {
    delete m_movie; m_movie = nullptr; if (path.isEmpty()) return;
    m_movie = new QMovie(path, {}, this); if (m_movie->frameCount() == 1 || !m_movie->isValid()) { delete m_movie; m_movie = nullptr; return; }
    connect(m_movie, &QMovie::frameChanged, this, [this] { m_img = m_movie->currentImage(); update(); }); m_movie->start();
}
void ImageView::paintEvent(QPaintEvent *) {
    if (m_img.isNull()) return;
    QPainter p(this); const QSizeF s = fit() * m_zoom; const double real = m_img.width() / devicePixelRatioF();
    p.setRenderHint(QPainter::SmoothPixmapTransform, s.width() < real * 3); // stark vergroessert sieht man echte Pixel
    p.drawImage(target(), m_img); if (overlay) overlay(p, target());
}
// ---- PDF
static QByteArray run(const QString &prog, const QStringList &a, const Cancel &c, int ms = 15000) {
    QProcess p; p.start(prog, a, QIODevice::ReadOnly);
    for (int i = 0; i < ms / 50 && !p.waitForFinished(50); ++i) if (*c || p.state() == QProcess::NotRunning) break;
    if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(500); return {}; }
    return p.readAllStandardOutput();
}
PdfView::PdfView(QWidget *p, bool thumbs) : QAbstractScrollArea(p), m_thumbs(thumbs), m_cancel(std::make_shared<std::atomic<bool>>()) {
    setFrameShape(QFrame::NoFrame); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); setFocusPolicy(Qt::NoFocus);
    m_later.setSingleShot(true); m_later.setInterval(90); connect(&m_later, &QTimer::timeout, this, &PdfView::want);
}
void PdfView::close() { *m_cancel = true; m_cancel = std::make_shared<std::atomic<bool>>(); m_refs.clear(); m_y.clear(); m_img.clear(); m_busy.clear(); m_now = -1; m_ids = 0; viewport()->update(); }
void PdfView::open(const QString &path) { close(); load(path, false); }
void PdfView::append(const QString &path) { load(path, true); }
int PdfView::indexOf(int id) const { for (int i = 0; i < m_refs.size(); ++i) if (m_refs[i].id == id) return i; return -1; }
void PdfView::setRefs(const QList<PageRef> &r) { m_refs = r; for (auto &x : r) m_ids = qMax(m_ids, x.id + 1); layoutPages(); m_later.start(); }
void PdfView::load(const QString &path, bool more) {
    auto c = m_cancel;
    QtConcurrent::run([path, c] { // Seitenzahl und Groessen
        QList<QSizeF> r; static const QRegularExpression re("Page\\s+\\d+ size:\\s+([\\d.]+) x ([\\d.]+)"), rot("Page\\s+\\d+ rot:\\s+(\\d+)");
        for (auto &l : QString::fromUtf8(run("pdfinfo", {"-f", "1", "-l", "5000", path}, c)).split('\n')) { if (auto m = re.match(l); m.hasMatch()) r << QSizeF(qMax(1.0, m.captured(1).toDouble()), qMax(1.0, m.captured(2).toDouble())); else if (auto n = rot.match(l); n.hasMatch() && n.captured(1).toInt() % 180 && !r.isEmpty()) r.last().transpose(); }
        return r;
    }).then(this, [this, c, path, more](QList<QSizeF> r) { if (*c) return; for (int i = 0; i < r.size(); ++i) m_refs << PageRef{path, i, r[i], m_ids++}; layoutPages(); if (!more) verticalScrollBar()->setValue(0); want(); emit opened(!r.isEmpty()); });
}
void PdfView::layoutPages() {
    const int gap = m_thumbs ? 10 : 14; m_w = qMax(60, viewport()->width() - (m_thumbs ? 32 : 40)); int y = gap; m_y.clear();
    for (auto &s : m_refs) { m_y << y; y += qRound(m_w * s.size.height() / s.size.width()) + gap; }
    verticalScrollBar()->setRange(0, qMax(0, y - viewport()->height())); verticalScrollBar()->setPageStep(viewport()->height()); verticalScrollBar()->setSingleStep(50); viewport()->update(); emit moved();
}
QRect PdfView::rect(int n) const { return {(viewport()->width() - m_w) / 2, m_y[n] - verticalScrollBar()->value(), m_w, qRound(m_w * m_refs[n].size.height() / m_refs[n].size.width())}; }
int PdfView::hit(QPointF at, QRectF *on) const { for (int n = 0; n < m_y.size(); ++n) if (const QRect r = rect(n); r.contains(at.toPoint())) { if (on) *on = r; return n; } return -1; }
int PdfView::page() const { const int mid = verticalScrollBar()->value() + viewport()->height() / 2; int n = 0; while (n + 1 < m_y.size() && m_y[n + 1] < mid) ++n; return n; }
void PdfView::toPage(int n) { if (!m_y.isEmpty()) verticalScrollBar()->setValue(m_y[qBound(0, n, int(m_y.size()) - 1)] - 14); }
void PdfView::resizeEvent(QResizeEvent *) { const int p = page(); layoutPages(); if (p) toPage(p); m_later.start(); }
void PdfView::scrollContentsBy(int, int) { viewport()->update(); m_later.start(); emit pageChanged(); emit moved(); }
void PdfView::mousePressEvent(QMouseEvent *e) { if (const int n = m_thumbs ? hit(e->position(), nullptr) : -1; n >= 0) emit picked(n); }
void PdfView::want() {
    if (m_refs.isEmpty() || !isVisible()) return;
    const int px = qMin(2400, qRound(m_w * devicePixelRatioF())); auto c = m_cancel; int a = 0, b = m_refs.size() - 1; while (a < b && rect(a).bottom() < 0) ++a; while (b > a && rect(b).top() > viewport()->height()) --b;
    QSet<int> keep; for (int n = qMax(0, a - 4); n <= qMin(int(m_refs.size()) - 1, b + 4); ++n) keep << m_refs[n].id;
    for (auto it = m_img.begin(); it != m_img.end();) if (!keep.contains(it.key())) it = m_img.erase(it); else ++it; // Speicher klein halten
    QList<int> order; for (int n = a; n <= b; ++n) order << n; order << b + 1 << a - 1;
    for (int n : order) {
        if (n < 0 || n >= m_refs.size()) continue;
        const PageRef f = m_refs[n]; if (m_busy.contains(f.id) || (m_img.contains(f.id) && qAbs(m_img[f.id].width() - px) < 3)) continue;
        if (m_busy.size() >= 3) break;
        m_busy << f.id;
        QtConcurrent::run([f, px, c] { return QImage::fromData(run("pdftoppm", {"-f", QString::number(f.n + 1), "-l", QString::number(f.n + 1), "-singlefile", "-scale-to-x", QString::number(px), "-scale-to-y", "-1", f.file}, c)); })
            .then(this, [this, f, px, c](QImage i) { if (*c) return; m_busy.remove(f.id); if (i.isNull()) { i = QImage(px, 8, QImage::Format_RGB32); i.fill(Qt::white); } m_img[f.id] = i; viewport()->update(); m_later.start(); });
    }
}
void PdfView::paintEvent(QPaintEvent *) {
    QPainter p(viewport()); p.setRenderHint(QPainter::SmoothPixmapTransform); const Theme &t = Theme::get();
    for (int n = 0; n < m_y.size(); ++n) {
        const QRect r = rect(n); if (r.bottom() < 0) continue; if (r.top() > viewport()->height()) break; const int id = m_refs[n].id;
        if (m_thumbs && n == m_now) { p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(t.sel); p.drawRoundedRect(r.adjusted(-5, -5, 5, 5), t.r(6), t.r(6)); }
        p.fillRect(r, Qt::white); if (m_img.contains(id)) p.drawImage(r, m_img[id]); if (overlay) { p.save(); p.setClipRect(r); overlay(p, id, r); p.restore(); }
    }
}
// ---- Fenster
static QPointer<QuickLook> open_;
bool QuickLook::mayQuit() { return !open_ || (!open_->m_saving && open_->leave()); }
QuickLook *QuickLook::toggle(Pane *pane, QWidget *parent) {
    if (open_) { open_->close(); return nullptr; }
    if (!pane || pane->isDb() || pane->selected().isEmpty()) return nullptr;
    open_ = new QuickLook(pane, parent); open_->setAttribute(Qt::WA_DeleteOnClose); return open_;
}
QuickLook::QuickLook(Pane *pane, QWidget *parent) : QDialog(parent), m_pane(pane), m_cancel(std::make_shared<std::atomic<bool>>()) {
    setProperty("own", true); setWindowTitle(L("Quick Look")); setObjectName("quicklook"); setAttribute(Qt::WA_StyledBackground); setMinimumSize(340, 240);
    const Theme &t = Theme::get(); const bool bare = framelessWanted(), right = lightsRight();
    auto tool = [&](const char *icon, const QString &tip, auto fn) { auto *b = new Tool; b->setIcon(Theme::icon(icon)); b->setIconSize({18, 18}); b->setFocusPolicy(Qt::NoFocus); b->setToolTip(tip); b->setAccessibleName(tip); connect(b, &QToolButton::clicked, this, fn); return b; };
    auto *head = new QWidget; auto *h = new QHBoxLayout(head); h->setContentsMargins(16, 8, 10, 8); h->setSpacing(4);
    if (bare && !right) { h->addWidget(new Lights(false, false, nullptr, true)); h->addSpacing(8); }
    auto pill = [&](std::initializer_list<QWidget *> bs) { auto *c = new QWidget; c->setObjectName("pill"); c->setAttribute(Qt::WA_StyledBackground); auto *in = new QHBoxLayout(c); in->setContentsMargins(2, 2, 2, 2); in->setSpacing(t.m3 ? 5 : 1); for (auto *b : bs) in->addWidget(b); return c; };
    m_prev = tool("back", L("Previous file"), [this] { step(-1); }); m_next = tool("forward", L("Next file"), [this] { step(1); });
    h->addWidget(pill({m_prev, m_next})); h->addSpacing(8);
    auto *mid = new QVBoxLayout; mid->setSpacing(0); m_name = new QLabel; m_name->setObjectName("previewname"); m_name->setTextFormat(Qt::PlainText); m_info = new QLabel; m_info->setObjectName("dim"); m_info->setTextFormat(Qt::PlainText);
    for (auto *x : {m_name, m_info}) { x->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); x->setAttribute(Qt::WA_TransparentForMouseEvents); mid->addWidget(x); } h->addLayout(mid, 1); h->addSpacing(8);
    m_fullBtn = tool("fullscreen", L("Full screen") + " (F)", [this] { full(); }); m_open = tool("open", L("Open") + " (" + QKeySequence(Qt::Key_Return).toString(QKeySequence::NativeText) + ")", [this] { openCurrent(); });
    m_findBtn = tool("search", L("Search") + " (" + QKeySequence("Ctrl+F").toString(QKeySequence::NativeText) + ")", [this] { m_findBar->setVisible(m_findBar->isHidden()); if (m_findBar->isVisible()) { m_findEdit->setFocus(); m_findEdit->selectAll(); } else { m_hits.clear(); m_pdf->viewport()->update(); setFocus(); } });
    m_editBtn = tool("pencil", L("Edit") + " (E)", [this] { edit(m_tools->isHidden()); }); m_editBtn->setCheckable(true);
    h->addWidget(pill({m_findBtn, m_editBtn, m_fullBtn, m_open})); if (bare && right) { h->addSpacing(4); h->addWidget(new Lights(false, true, nullptr, true)); }
    m_image = new ImageView; m_text = new QPlainTextEdit; m_text->setReadOnly(true); m_text->setFrameShape(QFrame::NoFrame); m_text->setFocusPolicy(Qt::ClickFocus); m_text->installEventFilter(this); m_text->setObjectName("qltext");
    { QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont); f.setPointSizeF(cfgD("prevFont") + 1); m_text->setFont(f); m_text->setLineWrapMode(cfgB("prevWrap") ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap); m_text->document()->setDocumentMargin(14); }
    m_pdf = new PdfView; m_player = new Player; m_stack = new QStackedWidget; for (QWidget *x : {static_cast<QWidget *>(m_image), static_cast<QWidget *>(m_text), static_cast<QWidget *>(m_pdf), static_cast<QWidget *>(m_player)}) m_stack->addWidget(x);
    // Bearbeiten: Werkzeuge, darunter je nach Datei Bild- oder Seitenknoepfe
    m_tools = new QWidget; auto *tl = new QHBoxLayout(m_tools); tl->setContentsMargins(12, 0, 12, 8); tl->setSpacing(6);
    { const char *icons[] = {"hand", "pencil", "marker", "arrow", "rect", "ellipse", "letter"}; const QString tips[] = {L("Move and select"), L("Draw"), L("Highlighter"), L("Arrow"), L("Rectangle"), L("Oval"), L("Text")};
      auto *c = pill({}); for (int i = 0; i < 7; ++i) { auto *b = tool(icons[i], tips[i], [this, i] { pick(i); }); b->setCheckable(true); m_picks << b; c->layout()->addWidget(b); } tl->addWidget(c); }
    m_colorBtn = tool("star", L("Color and thickness"), [this] { colorMenu(); }); tl->addWidget(pill({m_colorBtn}));
    { auto *cr = tool("crop", L("Crop: drag a frame"), [this] { pick(Crop); }); cr->setCheckable(true); m_picks << cr; m_imgPill = pill({cr, tool("rotate", L("Rotate") + " (R)", [this] { rotate(1); }), tool("flip", L("Mirror"), [this] { flip(); }), tool("size", L("Change size …"), [this] { askSize(); })}); tl->addWidget(m_imgPill); }
    m_pdfPill = pill({tool("up", L("Move page up"), [this] { movePage(-1); }), tool("down", L("Move page down"), [this] { movePage(1); }), tool("trash", L("Remove page"), [this] { removePage(); }), tool("plus", L("Add pages from another PDF …"), [this] { const QString f = Chooser::file(this, L("Add pages from another PDF …"), m_cur.dir); if (!f.isEmpty()) appendPdf(f); })}); tl->addWidget(m_pdfPill);
    tl->addStretch(); m_undoBtn = tool("undo", L("Undo") + " (" + QKeySequence("Ctrl+Z").toString(QKeySequence::NativeText) + ")", [this] { undo(); }); tl->addWidget(pill({m_undoBtn, tool("export", L("Save a copy as …"), [this] { exportAs(); })}));
    m_saveBtn = new QPushButton(L("Save")); m_saveBtn->setFocusPolicy(Qt::NoFocus); m_saveBtn->setDefault(true); m_saveBtn->setAutoDefault(false); connect(m_saveBtn, &QPushButton::clicked, this, [this] { save(); }); tl->addWidget(m_saveBtn); m_tools->hide();
    m_findBar = new QWidget; auto *fl = new QHBoxLayout(m_findBar); fl->setContentsMargins(14, 0, 14, 8); fl->setSpacing(8); m_findEdit = new QLineEdit; m_findEdit->setPlaceholderText(L("Search")); m_findEdit->setClearButtonEnabled(true); m_findInfo = new QLabel; m_findInfo->setObjectName("dim"); m_findInfo->setMinimumWidth(70);
    fl->addWidget(m_findEdit, 1); fl->addWidget(m_findInfo); fl->addWidget(pill({tool("up", L("Previous match"), [this] { nextHit(-1); }), tool("down", L("Next match"), [this] { nextHit(1); })})); m_findBar->hide();
    { auto *t2 = new QTimer(this); t2->setSingleShot(true); t2->setInterval(250); connect(m_findEdit, &QLineEdit::textChanged, t2, qOverload<>(&QTimer::start)); connect(t2, &QTimer::timeout, this, [this] { find(m_findEdit->text()); }); m_findEdit->installEventFilter(this); }
    m_thumbs = new PdfView(nullptr, true); m_thumbs->setFixedWidth(136); m_thumbs->hide(); connect(m_thumbs, &PdfView::picked, m_pdf, &PdfView::toPage);
    m_image->installEventFilter(this); m_pdf->viewport()->installEventFilter(this); m_image->setMouseTracking(true);
    m_image->overlay = [this](QPainter &p, const QRectF &on) { if (!m_drawing) return; if (m_tool == Crop) { const QRectF r = QRectF(m_from, m_draw.pts.isEmpty() ? m_from : m_draw.pts.last()).normalized(); const QRectF q(on.x() + r.x() * on.width(), on.y() + r.y() * on.height(), r.width() * on.width(), r.height() * on.height()); QPainterPath d; d.addRect(on); d.addRect(q); p.fillPath(d, QColor(0, 0, 0, 130)); p.setPen(QPen(Qt::white, 1.5)); p.drawRect(q); } else m_draw.paint(p, on); };
    m_pdf->overlay = [this](QPainter &p, int id, const QRectF &on) {
        auto box = [&](const QRectF &r) { return QRectF(on.x() + r.x() * on.width(), on.y() + r.y() * on.height(), r.width() * on.width(), r.height() * on.height()); };
        for (auto &m : m_marks) if (m.page == id) m.paint(p, on);
        if (m_drawing && m_draw.page == id && m_tool != Hand && m_tool != Marker) m_draw.paint(p, on);
        for (int i = 0; i < m_hits.size(); ++i) if (m_hits[i].page == id) p.fillRect(box(m_hits[i].r), i == m_hit ? QColor(255, 140, 0, 130) : QColor(255, 214, 10, 100));
        if (m_selPage == id) for (auto &r : m_sel) p.fillRect(box(r), QColor(10, 122, 255, 70));
    };
    connect(m_pdf, &PdfView::moved, this, &QuickLook::placeFields); connect(m_pdf, &PdfView::pageChanged, this, [this] { m_thumbs->mark(m_pdf->page()); });
    m_ctrl = new QWidget; auto *c = new QHBoxLayout(m_ctrl); c->setContentsMargins(12, 6, 14, 8); c->setSpacing(8);
    m_play = tool("pause", L("Play or pause") + " (K)", [this] { m_player->setPaused(!m_player->paused()); }); m_mute = tool("sound", L("Sound on or off") + " (M)", [this] { if (!m_player->volume()) setLoud(50); else m_player->setMuted(!m_player->muted()); });
    m_seek = new SeekBar; m_time = new QLabel; m_time->setObjectName("dim"); m_time->setMinimumWidth(88); m_time->setAlignment(Qt::AlignCenter);
    c->addWidget(pill({m_play})); c->addWidget(m_seek, 1); c->addWidget(m_time); m_vol = new SeekBar; m_vol->setFixedWidth(96); m_vol->setToolTip(L("Volume") + " (" + QKeySequence("Ctrl+Up").toString(QKeySequence::NativeText) + ", " + QKeySequence("Ctrl+Down").toString(QKeySequence::NativeText) + ")"); m_vol->setAccessibleName(L("Volume")); connect(m_vol, &SeekBar::moved, this, [this](double v) { setLoud(qRound(v * 100)); }); c->addWidget(pill({m_mute})); c->addWidget(m_vol); m_ctrl->hide(); m_player->setVolume(cfgI("qlVolume"));
    auto *l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0); l->addWidget(head); l->addWidget(m_tools); l->addWidget(m_findBar); { auto *row = new QHBoxLayout; row->setSpacing(0); row->addWidget(m_thumbs); row->addWidget(m_stack, 1); l->addLayout(row, 1); } l->addWidget(m_ctrl); m_bar = head;
    connect(m_seek, &SeekBar::moved, this, [this](double v) { m_player->seek(v * m_player->duration()); });
    connect(m_player, &Player::changed, this, &QuickLook::refreshMedia); connect(m_player, &Player::sized, this, &QuickLook::fitTo);
    connect(m_player, &Player::failed, this, [this] { info(L("This file can't be played")); });
    connect(m_pdf, &PdfView::pageChanged, this, [this] { if (m_pdf->pages()) info(L("Page %1 of %2").arg(m_pdf->page() + 1).arg(m_pdf->pages())); });
    connect(m_pdf, &PdfView::opened, this, [this](bool ok) { if (ok) { info(L("Page %1 of %2").arg(m_pdf->page() + 1).arg(m_pdf->pages())); m_thumbs->setRefs(m_pdf->refs()); m_thumbs->mark(m_pdf->page()); if (!m_asking) { m_asking = true; loadFields(); } return; } if (m_pdf->pages()) { info(L("The PDF could not be processed")); return; } m_stack->setCurrentIndex(Picture); m_image->setImage(Theme::file("pdf", 160, devicePixelRatioF(), "pdf").toImage(), true); info(L("Install “poppler” to see PDF pages here")); });
    m_wait.setSingleShot(true); m_wait.setInterval(60); connect(&m_wait, &QTimer::timeout, this, &QuickLook::follow);
    connect(pane, &Pane::selectionChanged, &m_wait, qOverload<>(&QTimer::start)); connect(pane->view()->selectionModel(), &QItemSelectionModel::currentChanged, &m_wait, qOverload<>(&QTimer::start)); connect(pane, &QObject::destroyed, this, &QDialog::close);
    if (auto s = pane->selected(); s.size() > 1) m_many = s;
    m_ready = true; resize(760, 560); follow(); QDialog::show(); raise(); activateWindow(); setFocus();
}
int QuickLook::page() const { return m_stack->currentIndex(); }
QString QuickLook::text() const { return m_text->toPlainText(); }
void QuickLook::reject() { // Esc, Leertaste, Schliessen-Knopf und Strg+W kommen alle hier an
    if (m_saving || !leave()) return;
    keepVolume(); *m_cancel = true; m_player->stop(); m_pdf->close(); if (open_ == this) open_ = nullptr; if (m_pane) m_pane->focusView(); QDialog::reject();
}
void QuickLook::follow() {
    if (!m_pane || dirty() || m_saving) return; // nicht gespeicherte Aenderungen nicht wegwerfen
    auto s = m_pane->selected();
    if (s.size() > 1) { if (m_many.size() != s.size()) { m_many = s; m_at = 0; } } else { if (!m_many.isEmpty() && s.size() == 1) m_many.clear(); if (s.isEmpty()) return; }
    const Entry &e = m_many.isEmpty() ? s[0] : m_many[qBound(0, m_at, int(m_many.size()) - 1)];
    if (e == m_cur && e.path() == shown()) return;
    show(e);
}
void QuickLook::step(int by) {
    if (m_saving || !leave()) return;
    if (!m_many.isEmpty()) { m_at = (m_at + by + m_many.size()) % m_many.size(); show(m_many[m_at]); return; }
    if (!m_pane) return;
    auto *v = m_pane->view(); const int n = v->currentIndex().row() + by; if (n < 0 || n >= v->model()->rowCount()) return;
    v->setCurrentIndex(v->model()->index(n, 0));
}
void QuickLook::info(const QString &extra) {
    QStringList x; if (!m_many.isEmpty()) x << QString(L("%1 of %2")).arg(m_at + 1).arg(m_many.size()); x << kindOf(m_cur); if (!m_cur.isDir) x << humanSize(m_cur.size); if (!extra.isEmpty()) x << QString(extra).replace('\n', "  ·  ");
    m_info->setText(x.join("  ·  ")); m_info->setToolTip(m_info->text());
}
void QuickLook::setWish(QSize s) {
    // Unter Wayland kann der Desktop eine Groesse kurz nach dem Oeffnen mit der alten ueberschreiben: dann noch einmal bitten
    if (s == size()) { m_wish = {}; return; }
    m_was = size(); m_wish = s; resize(s); const int id = ++m_wishId;
    for (int ms : {60, 150, 300}) QTimer::singleShot(ms, this, [this, id] { if (id == m_wishId && !m_wish.isEmpty() && size() == m_was && !isFullScreen() && !isMaximized()) resize(m_wish); });
}
void QuickLook::fitTo(QSize s) { // Fenster passend zum Inhalt, hoechstens vier Fuenftel vom Bildschirm
    if (isFullScreen() || s.isEmpty()) return;
    const QSize screen = (this->screen() ? this->screen()->availableSize() : QSize(1280, 800)) * 0.8, frame(0, m_bar->sizeHint().height() + (m_ctrl->isHidden() ? 0 : m_ctrl->sizeHint().height())); QSize in = screen - frame;
    QSizeF c = QSizeF(s) / devicePixelRatioF(); if (c.width() > in.width() || c.height() > in.height()) c.scale(in, Qt::KeepAspectRatio);
    setWish(QSize(qMax(420, qRound(c.width())), qMax(200, qRound(c.height())) + frame.height()));
}
void QuickLook::show(const Entry &e) {
    *m_cancel = true; m_cancel = std::make_shared<std::atomic<bool>>(); auto c = m_cancel;
    m_cur = e; const QString p = e.path(), k = iconOf(e); const bool far = isRemotePath(p) && e.size > cfgI("prevRemoteMb") * 1000000LL;
    m_edits.clear(); m_marks.clear(); m_undo.clear(); m_values = {}; qDeleteAll(m_fields); m_fields.clear(); m_base = m_now = {}; m_sel.clear(); m_selText.clear(); m_selPage = -1; m_hits.clear(); m_hit = -1; m_findInfo->clear(); m_asking = m_drawing = false; delete m_entry; m_entry = nullptr; m_thumbs->close();
    m_player->stop(); m_player->cover = {}; m_pdf->close(); m_text->clear(); m_image->setMovie({}); m_ctrl->hide();
    m_name->setText(e.name); setWindowTitle(e.name); info();
    auto icon = [this, k, e] { m_image->setImage(Theme::file(k, 160, devicePixelRatioF(), e.isDir ? QString() : extOf(e.name)).toImage(), true); m_stack->setCurrentIndex(Picture); };
    icon(); updateTools();
    const bool file = S_ISREG(e.mode);
    if (far) { info(L("Previews of large files on servers are off")); return; }
    if (file && k == "pdf") { m_stack->setCurrentIndex(Pdf); if (!m_placed) { const QSize s = screen() ? screen()->availableSize() : QSize(1280, 800); setWish(QSize(qMin(820, s.width() * 4 / 5), s.height() * 4 / 5)); } m_placed = true; m_pdf->open(p); updateTools(); if (!isFullScreen()) setWish(QSize(qMax(width(), 640), qMax(height(), 600))); return; }
    m_placed = true;
    if (file && (k == "video" || k == "music")) {
        if (!Player::available()) info(L("Install “mpv” to play this here"));
        else { m_stack->setCurrentIndex(Media); m_ctrl->show(); if (k == "music") { m_player->cover = Theme::file("music", 200, devicePixelRatioF()).toImage(); if (!isFullScreen()) setWish(QSize(560, 440)); } m_player->play(p, !cfgB("qlAutoplay"), cfgB("qlMute")); refreshMedia(); if (k == "video") return; }
    }
    QtConcurrent::run([e, k, c, p, file] {
        Preview::Result r; if (!(file && k == "image")) return Preview::make(e, c);
        QImageReader rd(p); rd.setAutoTransform(true); rd.setDecideFormatFromContent(true); QSize s = rd.size(); const int m = 6000; // gross genug zum Zoomen, ohne den Speicher zu sprengen
        if (s.isValid()) { r.extra = QString(L("%1 × %2 pixels")).arg(s.width()).arg(s.height()); if (s.width() > m || s.height() > m) rd.setScaledSize(s.scaled(m, m, Qt::KeepAspectRatio)); else if (rd.format().startsWith("svg")) rd.setScaledSize(s.scaled(1600, 1600, Qt::KeepAspectRatio)); }
        r.img = rd.read(); if (r.img.isNull()) return Preview::make(e, c);
        return r;
    }).then(this, [this, c, k, p](Preview::Result r) {
        if (*c) return;
        info(r.extra);
        if (k == "music") { if (!r.img.isNull()) { m_player->cover = r.img; m_player->update(); } return; }
        if (!r.text.isEmpty()) { m_text->setPlainText(r.text); m_stack->setCurrentIndex(Text); updateTools(); if (!isFullScreen()) setWish(QSize(qMax(width(), 720), qMax(height(), 560))); return; }
        if (r.img.isNull()) return;
        m_image->setImage(r.img); if (k == "image") { fitTo(r.img.size()); m_image->setMovie(p); if (!m_image->moving()) m_base = m_now = r.img; } updateTools();
    });
}
static QString clock(double s) { const int t = qMax(0, int(s)); return (t >= 3600 ? QString::number(t / 3600) + ':' + QString("%1").arg(t / 60 % 60, 2, 10, QChar('0')) : QString::number(t / 60)) + ':' + QString("%1").arg(t % 60, 2, 10, QChar('0')); }
void QuickLook::refreshMedia() {
    const double d = m_player->duration(); m_seek->setValue(d > 0 ? m_player->position() / d : 0); m_time->setText(clock(m_player->position()) + " / " + clock(d));
    auto set = [](Tool *t, const char *n) { if (t->property("shown").toByteArray() == n) return; t->setProperty("shown", QByteArray(n)); t->setIcon(Theme::icon(n)); };
    set(m_play, m_player->paused() ? "play" : "pause"); const bool quiet = m_player->muted() || !m_player->volume(); set(m_mute, quiet ? "mute" : "sound"); m_vol->setValue(quiet ? 0 : m_player->volume() / 100.0);
}
void QuickLook::setLoud(int v) { m_player->setVolume(v); if (v > 0 && m_player->muted()) m_player->setMuted(false); }
void QuickLook::louder(int by) { setLoud(qBound(0, (m_player->muted() ? 0 : m_player->volume()) + by, 100)); }
void QuickLook::keepVolume() { if (m_player->volume() != cfgI("qlVolume")) Settings::self()->set("qlVolume", m_player->volume()); }
void QuickLook::wheelEvent(QWheelEvent *e) { if (page() == Media && e->angleDelta().y()) { louder(e->angleDelta().y() > 0 ? 5 : -5); e->accept(); } else QDialog::wheelEvent(e); }
void QuickLook::openCurrent() { const QString p = shown(); const bool dir = m_cur.isDir; QPointer<QuickLook> alive(this); close(); if (alive && isVisible()) return; if (dir) { if (m_pane) m_pane->go(p); } else emit openFile(p); }
void QuickLook::full() { if (isFullScreen()) showNormal(); else showFullScreen(); }
void QuickLook::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton && e->position().y() < m_bar->height() && windowHandle() && !isFullScreen()) windowHandle()->startSystemMove(); }
bool QuickLook::eventFilter(QObject *o, QEvent *e) {
    if (!m_ready) return false; // noch im Aufbau
    if (e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e); const int c = k->key();
        if (o == m_entry && (c == Qt::Key_Return || c == Qt::Key_Enter || c == Qt::Key_Escape)) { if (c == Qt::Key_Escape) m_entry->clear(); emit m_entry->editingFinished(); return true; } // vor dem Feld abfangen: danach gibt es das Feld nicht mehr und das Fenster bekaeme die Taste
        if (o == m_findEdit) { if (c == Qt::Key_Return || c == Qt::Key_Enter) { nextHit(k->modifiers() & Qt::ShiftModifier ? -1 : 1); return true; } if (c == Qt::Key_Escape) { m_findBtn->click(); return true; } return false; }
        if (o == m_text && (c == Qt::Key_Space || c == Qt::Key_Escape || c == Qt::Key_Return)) { keyPressEvent(k); return true; } // angeklickter Text: die Tasten gelten trotzdem dem Fenster
        return false;
    }
    if (o == m_image || o == m_pdf->viewport()) {
        const bool own = o == m_image ? m_tool != Hand && editing() && !m_now.isNull() : true; if (!own) return false;
        auto *m = static_cast<QMouseEvent *>(e);
        if (e->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton) { setFocus(); press(m->position()); return true; }
        if (e->type() == QEvent::MouseMove && m_drawing) { drag(m->position()); return true; }
        if (e->type() == QEvent::MouseButtonRelease && m_drawing) { drop(m->position()); return true; }
        if (e->type() == QEvent::MouseButtonDblClick) return true;
    }
    return QDialog::eventFilter(o, e);
}
// ---- Bearbeiten
bool QuickLook::editing() const { return !m_tools->isHidden(); }
void QuickLook::updateTools() {
    const bool pdf = page() == Pdf, can = pdf || !m_now.isNull(); m_editBtn->setVisible(can); m_findBtn->setVisible(pdf || page() == Text); if (!can) m_tools->hide(); if (m_findBtn->isHidden()) m_findBar->hide();
    m_editBtn->setChecked(editing()); m_imgPill->setVisible(!pdf); m_pdfPill->setVisible(pdf); m_thumbs->setVisible(pdf && editing()); m_undoBtn->setEnabled(!m_undo.isEmpty()); m_saveBtn->setEnabled(dirty());
    for (int i = 0; i < m_picks.size(); ++i) m_picks[i]->setChecked(i == m_tool);
    QPixmap pm(QSize(18, 18) * devicePixelRatioF()); pm.setDevicePixelRatio(devicePixelRatioF()); pm.fill(Qt::transparent); { QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setBrush(m_color); p.setPen(QPen(Theme::get().dim, 1)); const double r = 4 + m_size * 2; p.drawEllipse(QPointF(9, 9), r, r); } m_colorBtn->setIcon(QIcon(pm));
    const auto cur = m_tool == Hand || !editing() ? (pdf ? Qt::IBeamCursor : Qt::ArrowCursor) : m_tool == Words ? Qt::IBeamCursor : Qt::CrossCursor; m_pdf->viewport()->setCursor(cur); if (!pdf) m_image->setCursor(cur);
}
void QuickLook::edit(bool on) {
    if (on && page() != Pdf && m_now.isNull()) return;
    m_tools->setVisible(on); if (!on) m_tool = Hand; updateTools(); if (on && !isFullScreen()) { const int w = m_tools->sizeHint().width() + (page() == Pdf ? 136 : 0); if (width() < w || height() < 460) setWish(QSize(qMax(w, width()), qMax(460, height()))); }
}
void QuickLook::pick(int t) { if (!editing()) edit(true); m_tool = t; m_sel.clear(); m_selText.clear(); m_selPage = -1; updateTools(); m_pdf->viewport()->update(); }
void QuickLook::colorMenu() {
    QMenu m(this); const std::pair<QString, const char *> cs[] = {{L("Red"), "#e5342b"}, {L("Orange"), "#f7821b"}, {L("Yellow"), "#ffd60a"}, {L("Green"), "#34a853"}, {L("Blue"), "#0a7aff"}, {L("Purple"), "#a550a7"}, {L("Black"), "#111111"}, {L("White"), "#ffffff"}};
    for (auto &[n, c] : cs) { QPixmap pm(32, 32); pm.setDevicePixelRatio(2); pm.fill(Qt::transparent); { QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setBrush(QColor(c)); p.setPen(QPen(Theme::get().dim, 0.7)); p.drawEllipse(QRectF(1.5, 1.5, 13, 13)); } auto *a = m.addAction(QIcon(pm), n); QColor q(c); connect(a, &QAction::triggered, this, [this, q] { m_color = q; updateTools(); }); }
    m.addSeparator(); const QString w[] = {L("Thin"), L("Medium"), L("Thick")}; for (int i = 0; i < 3; ++i) { auto *a = m.addAction(w[i]); a->setCheckable(true); a->setChecked(i == m_size); connect(a, &QAction::triggered, this, [this, i] { m_size = i; updateTools(); }); }
    m.exec(m_colorBtn->mapToGlobal(QPoint(0, m_colorBtn->height() + 6)));
}
void QuickLook::remember() { m_undo << State{m_edits, m_marks, m_pdf->refs()}; if (m_undo.size() > 200) m_undo.removeFirst(); }
void QuickLook::undo() { if (m_undo.isEmpty() || m_saving) return; const State s = m_undo.takeLast(); m_edits = s.edits; m_marks = s.marks; if (page() == Pdf) { m_pdf->setRefs(s.refs); m_thumbs->setRefs(s.refs); } else replay(); updateTools(); }
void QuickLook::replay() { m_now = m_base; for (auto &e : m_edits) { Edit x = e; if (x.kind == Edit::Resize) continue; x.apply(m_now); } m_image->change(m_now); if (!m_edits.isEmpty() && m_edits.last().kind == Edit::Resize) info(QString(L("%1 × %2 pixels")).arg(m_edits.last().size.width()).arg(m_edits.last().size.height())); }
void QuickLook::addMark(const Mark &m) { remember(); if (page() == Pdf) { m_marks << m; m_pdf->viewport()->update(); } else { Edit e; e.mark = m; m_edits << e; e.apply(m_now); m_image->change(m_now); } updateTools(); }
void QuickLook::rotate(int n) { if (m_now.isNull() || page() == Pdf) return; remember(); Edit e; e.kind = Edit::Rotate; e.n = n; m_edits << e; replay(); fitTo(m_now.size()); updateTools(); }
void QuickLook::flip() { if (m_now.isNull()) return; remember(); Edit e; e.kind = Edit::Flip; m_edits << e; replay(); updateTools(); }
void QuickLook::resizeImage(QSize s) { if (m_now.isNull() || s.isEmpty()) return; remember(); Edit e; e.kind = Edit::Resize; e.size = s; m_edits << e; replay(); updateTools(); }
void QuickLook::askSize() {
    if (m_now.isNull()) return;
    QSize now = QImageReader(shown()).size(); if (now.isEmpty()) now = m_base.size(); QSizeF s = now; for (auto &e : m_edits) { if (e.kind == Edit::Rotate && e.n % 2) s.transpose(); if (e.kind == Edit::Crop) s = {s.width() * e.crop.width(), s.height() * e.crop.height()}; if (e.kind == Edit::Resize) s = e.size; }
    QDialog d(this); d.setWindowTitle(L("Change size")); auto *f = new QFormLayout(&d); auto *w = new QSpinBox, *h = new QSpinBox; for (auto *x : {w, h}) { x->setRange(1, 20000); x->setSuffix(" px"); x->setButtonSymbols(QAbstractSpinBox::NoButtons); } w->setValue(qRound(s.width())); h->setValue(qRound(s.height())); f->addRow(L("Width"), w); f->addRow(L("Height"), h);
    const double k = s.height() / qMax(1.0, s.width()); connect(w, &QSpinBox::valueChanged, h, [h, k](int v) { QSignalBlocker b(h); h->setValue(qRound(v * k)); }); connect(h, &QSpinBox::valueChanged, w, [w, k](int v) { QSignalBlocker b(w); w->setValue(qRound(v / k)); });
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject); f->addRow(b);
    if (d.exec() == QDialog::Accepted) resizeImage({w->value(), h->value()});
}
void QuickLook::removePage() { auto r = m_pdf->refs(); const int n = m_pdf->page(); if (r.size() < 2 || n >= r.size()) return; remember(); r.removeAt(n); m_pdf->setRefs(r); m_thumbs->setRefs(r); updateTools(); emit m_pdf->pageChanged(); }
void QuickLook::movePage(int by) { auto r = m_pdf->refs(); const int n = m_pdf->page(), to = n + by; if (n >= r.size() || to < 0 || to >= r.size()) return; remember(); r.move(n, to); m_pdf->setRefs(r); m_thumbs->setRefs(r); m_pdf->toPage(to); updateTools(); }
void QuickLook::appendPdf(const QString &f) { if (page() != Pdf) return; remember(); m_pdf->append(f); updateTools(); }
bool QuickLook::where(QPointF at, int *pg, QRectF *on) const { if (page() == Pdf) { const int n = m_pdf->hit(at, on); if (n < 0) return false; *pg = m_pdf->refs()[n].id; return true; } *pg = 0; *on = m_image->target(); return on->contains(at); }
void QuickLook::press(QPointF at) {
    if (m_entry) { emit m_entry->editingFinished(); return; } // erst den offenen Text uebernehmen
    m_sel.clear(); m_selText.clear(); m_selPage = -1; m_pdf->viewport()->update();
    int pg; if (!where(at, &pg, &m_on)) return;
    if (editing() && m_tool == Words) { startText(at); return; }
    m_drawing = true; m_from = {(at.x() - m_on.x()) / m_on.width(), (at.y() - m_on.y()) / m_on.height()};
    static const Mark::Kind kinds[] = {Mark::Pen, Mark::Pen, Mark::Marker, Mark::Arrow, Mark::Rect, Mark::Ellipse, Mark::Text, Mark::Rect}; const double w[] = {0.002, 0.004, 0.009};
    m_draw = {}; m_draw.kind = kinds[editing() ? m_tool : Hand]; m_draw.page = pg; m_draw.color = m_color; m_draw.width = w[m_size]; m_draw.pts << m_from;
}
void QuickLook::drag(QPointF at) {
    const QPointF q(qBound(0.0, (at.x() - m_on.x()) / m_on.width(), 1.0), qBound(0.0, (at.y() - m_on.y()) / m_on.height(), 1.0)); const int t = editing() ? m_tool : int(Hand); const bool free = t == Pen || (t == Marker && page() != Pdf);
    if (free) { if (QPointF d = q - m_draw.pts.last(); std::hypot(d.x() * m_on.width(), d.y() * m_on.height()) >= 1.5) m_draw.pts << q; } else m_draw.pts = {m_from, q};
    if (page() == Pdf && (t == Hand || t == Marker)) words(m_draw.page, m_from, q, false);
    if (page() == Pdf) m_pdf->viewport()->update(); else m_image->update();
}
void QuickLook::drop(QPointF at) {
    drag(at); m_drawing = false; const int t = editing() ? m_tool : int(Hand); const QPointF q = m_draw.pts.last(); const bool tiny = std::hypot((q.x() - m_from.x()) * m_on.width(), (q.y() - m_from.y()) * m_on.height()) < 4;
    m_image->update(); m_pdf->viewport()->update();
    if (page() == Pdf && (t == Hand || t == Marker)) { if (!tiny) words(m_draw.page, m_from, q, t == Marker); else { m_selNext = {}; } return; }
    if (t == Crop) { if (tiny) return; remember(); Edit e; e.kind = Edit::Crop; e.crop = QRectF(m_from, q).normalized(); m_edits << e; m_tool = Hand; replay(); m_image->setImage(m_now); fitTo(m_now.size()); updateTools(); return; }
    if (tiny && t != Pen) return;
    addMark(m_draw);
}
void QuickLook::words(int id, QPointF a, QPointF b, bool mark) { // Text unter der Maus sucht der Hilfsprozess; immer nur eine Anfrage, die neueste gewinnt
    if (m_selBusy) { m_selNext = [=, this] { words(id, a, b, mark); }; return; }
    const int n = m_pdf->indexOf(id); if (n < 0) return; const PageRef f = m_pdf->refs()[n]; m_selBusy = true; auto c = m_cancel;
    QtConcurrent::run([=] { return runPdfTool({{"op", "select"}, {"file", f.file}, {"page", f.n}, {"x1", a.x()}, {"y1", a.y()}, {"x2", b.x()}, {"y2", b.y()}}); }).then(this, [=, this](QJsonObject o) {
        m_selBusy = false; auto next = std::exchange(m_selNext, {}); if (*c) return;
        const auto r = o["rects"].toArray(); QList<QRectF> l; for (int i = 0; i + 3 < r.size(); i += 4) l << QRectF(QPointF(r[i].toDouble(), r[i + 1].toDouble()), QPointF(r[i + 2].toDouble(), r[i + 3].toDouble()));
        if (mark) { m_sel.clear(); m_selPage = -1; if (o["text"].toString().trimmed().isEmpty()) l = {QRectF(a, b).normalized()}; Mark m; m.kind = Mark::Highlight; m.page = id; m.color = m_color; for (auto &x : l) m.pts << x.topLeft() << x.bottomRight(); addMark(m); } // ohne Text: die gezogene Flaeche
        else { m_sel = l; m_selPage = id; m_selText = o["text"].toString(); }
        m_pdf->viewport()->update(); if (next) next();
    });
}
void QuickLook::startText(QPointF at) {
    QWidget *on = page() == Pdf ? m_pdf->viewport() : static_cast<QWidget *>(m_image); int pg = 0; if (!where(at, &pg, &m_on)) return; const double w[] = {0.002, 0.004, 0.009}; const double px = qMax(1.0, w[m_size] * m_on.width()) * 7;
    m_entry = new QLineEdit(on); QFont f("Inter"); f.setPixelSize(qMax(10, qRound(px))); f.setWeight(QFont::DemiBold); m_entry->setFont(f); m_entry->setStyleSheet(QString("background:rgba(128,128,128,40);color:%1;border:1px dashed %1;border-radius:3px;padding:0;min-height:0").arg(m_color.name()));
    m_entry->setGeometry(int(at.x()), int(at.y()), qMax(60, int(m_on.right() - at.x()) - 2), qRound(px * 1.5) + 4); m_entry->installEventFilter(this); m_entry->show(); m_entry->setFocus();
    Mark m; m.kind = Mark::Text; m.page = pg; m.color = m_color; m.width = w[m_size]; m.pts << QPointF((at.x() - m_on.x()) / m_on.width(), (at.y() - m_on.y()) / m_on.height());
    connect(m_entry, &QLineEdit::editingFinished, this, [this, m]() mutable { if (!m_entry) return; auto *e = std::exchange(m_entry, nullptr); m.text = e->text(); e->hide(); e->deleteLater(); setFocus(); if (!m.text.trimmed().isEmpty()) addMark(m); });
}
void QuickLook::find(const QString &t) {
    m_hits.clear(); m_hit = -1; m_findInfo->clear(); m_pdf->viewport()->update(); if (t.trimmed().isEmpty()) return;
    if (page() == Text) { m_text->moveCursor(QTextCursor::Start); m_findInfo->setText(m_text->find(t) ? QString() : L("Not found")); return; }
    const QString f = shown(); auto c = m_cancel;
    QtConcurrent::run([f, t] { return runPdfTool({{"op", "find"}, {"file", f}, {"text", t}}); }).then(this, [this, c, t, f](QJsonObject o) {
        if (*c || t != m_findEdit->text()) return;
        if (o.contains("error")) { m_findInfo->setText(o["error"].toString()); return; }
        for (auto v : o["hits"].toArray()) { const auto a = v.toArray(); int id = -1; for (auto &r : m_pdf->refs()) if (r.file == f && r.n == a[0].toInt()) id = r.id; if (id >= 0) m_hits << Hit{id, QRectF(QPointF(a[1].toDouble(), a[2].toDouble()), QPointF(a[3].toDouble(), a[4].toDouble()))}; }
        if (m_hits.isEmpty()) m_findInfo->setText(L("Not found")); else nextHit(1); });
}
void QuickLook::nextHit(int by) {
    if (page() == Text) { const QString t = m_findEdit->text(); if (!m_text->find(t, by < 0 ? QTextDocument::FindBackward : QTextDocument::FindFlags())) { m_text->moveCursor(by < 0 ? QTextCursor::End : QTextCursor::Start); m_text->find(t, by < 0 ? QTextDocument::FindBackward : QTextDocument::FindFlags()); } return; }
    if (m_hits.isEmpty()) return;
    m_hit = (m_hit + by + m_hits.size()) % m_hits.size(); m_findInfo->setText(L("%1 of %2").arg(m_hit + 1).arg(m_hits.size())); const int n = m_pdf->indexOf(m_hits[m_hit].page); if (n < 0) return;
    const QRect r = m_pdf->rect(n); const int y = r.y() + qRound(m_hits[m_hit].r.center().y() * r.height()); if (y < 40 || y > m_pdf->viewport()->height() - 40) { auto *b = m_pdf->verticalScrollBar(); b->setValue(b->value() + y - m_pdf->viewport()->height() / 2); } m_pdf->viewport()->update();
}
void QuickLook::loadFields() { // Formularfelder lassen sich direkt in der Seite ausfuellen
    const QString f = shown(); auto c = m_cancel;
    QtConcurrent::run([f] { return runPdfTool({{"op", "fields"}, {"file", f}}); }).then(this, [this, c](QJsonObject o) {
        if (*c) return;
        auto all = o["fields"].toArray().toVariantList(); std::stable_sort(all.begin(), all.end(), [](const QVariant &p, const QVariant &q) { const auto a = p.toMap(), b = q.toMap(); if (a["page"] != b["page"]) return a["page"].toInt() < b["page"].toInt(); const double d = a["y1"].toDouble() - b["y1"].toDouble(); return qAbs(d) > 0.008 ? d < 0 : a["x1"].toDouble() < b["x1"].toDouble(); }); // von oben nach unten, damit Tab richtig springt
        for (auto v : QJsonArray::fromVariantList(all)) {
            const auto x = v.toObject(); if (m_fields.size() >= 600) break;
            const QString id = QString::number(x["id"].toInt()), t = x["type"].toString(); QWidget *w; auto put = [this, id](QJsonValue n) { m_values[id] = n; updateTools(); };
            if (t == "check" || t == "radio") { auto *b = new QCheckBox; b->setChecked(x["value"].toBool()); w = b; b->setProperty("id", id); if (t == "radio") b->setProperty("group", x["group"].toString());
                connect(b, &QCheckBox::clicked, this, [this, put, b](bool on) { // aus einer Gruppe runder Knoepfe gilt immer genau einer
                    if (const auto g = b->property("group"); g.isValid()) { on = true; b->setChecked(true); for (auto *o : m_fields) if (o != b && o->property("group") == g) { static_cast<QCheckBox *>(o)->setChecked(false); m_values.remove(o->property("id").toString()); } } put(on); }); }
            else if (t == "choice") { auto *b = new QComboBox; for (auto i : x["items"].toArray()) b->addItem(i.toString()); b->setCurrentIndex(x["value"].toInt()); connect(b, &QComboBox::activated, this, [put](int i) { put(i); }); w = b; }
            else if (t == "lines") { auto *b = new QPlainTextEdit(x["value"].toString()); connect(b, &QPlainTextEdit::textChanged, this, [put, b] { put(b->toPlainText()); }); w = b; }
            else { auto *b = new QLineEdit(x["value"].toString()); connect(b, &QLineEdit::textEdited, this, [put](const QString &s) { put(s); }); w = b; }
            if (t != "check" && t != "radio") w->setStyleSheet("QLineEdit,QPlainTextEdit,QComboBox{background:#eaf2ff;color:#111;border:none;border-radius:2px;padding:0 3px;min-height:0;selection-background-color:#0a7aff;selection-color:white} QLineEdit:focus,QPlainTextEdit:focus,QComboBox:focus{border:1px solid #0a7aff}");
            w->setParent(m_pdf->viewport()); w->setProperty("at", QRectF(QPointF(x["x1"].toDouble(), x["y1"].toDouble()), QPointF(x["x2"].toDouble(), x["y2"].toDouble()))); w->setProperty("page", x["page"].toInt()); w->setCursor(t == "text" || t == "lines" ? Qt::IBeamCursor : Qt::ArrowCursor); m_fields << w;
        }
        if (!m_fields.isEmpty()) info(L("You can fill in this form right here"));
        placeFields();
    });
}
void QuickLook::placeFields() {
    const QString f = shown(); if (m_fields.isEmpty()) return; QHash<int, int> at; const auto &r = m_pdf->refs(); for (int i = 0; i < r.size(); ++i) if (r[i].file == f) at[r[i].n] = i;
    for (auto *w : m_fields) {
        const int n = at.value(w->property("page").toInt(), -1); if (n < 0) { w->hide(); continue; }
        const QRect p = m_pdf->rect(n); if (p.bottom() < 0 || p.top() > m_pdf->viewport()->height()) { w->hide(); continue; }
        const QRectF a = w->property("at").toRectF(); const QRect g = QRectF(p.x() + a.x() * p.width(), p.y() + a.y() * p.height(), a.width() * p.width(), a.height() * p.height()).toRect(); w->setGeometry(g); if (w->inherits("QCheckBox")) { const int k = qMax(6, qMin(g.width(), g.height()) - 4); const bool round = w->property("group").isValid(); const QString css = QString("QCheckBox{spacing:0;padding:0;background:#eaf2ff} QCheckBox::indicator{width:%1px;height:%1px;border:1px solid #7a8699;border-radius:%2px;background:white;margin-left:%3px} QCheckBox::indicator:checked{%4}").arg(k).arg(round ? k / 2 : 3).arg(qMax(0, (g.width() - k - 2) / 2)).arg(round ? "border-color:#0a7aff;background:qradialgradient(cx:0.5,cy:0.5,radius:0.5,fx:0.5,fy:0.5,stop:0 white,stop:0.38 white,stop:0.46 #0a7aff,stop:1 #0a7aff)" : "border-color:#0a7aff;background:#0a7aff;image:url(:/check.svg)"); if (w->styleSheet() != css) w->setStyleSheet(css); }
        QFont q("Inter"); q.setPixelSize(qBound(7, int((w->inherits("QPlainTextEdit") ? 0.024 * p.width() : g.height() * 0.58)), 40)); w->setFont(q); w->show();
    }
}
bool QuickLook::leave() {
    if (m_entry) emit m_entry->editingFinished();
    if (!dirty()) return true;
    Alert b(Alert::Question, L("Save the changes to “%1”?").arg(m_cur.name), L("The old version goes to the trash."), this);
    b.add(L("Don't save")); b.add(L("Cancel")); b.add(L("Save"), true); const int k = b.run();
    if (k == 0) { m_undo.clear(); m_values = {}; return true; }
    return k == 2 && save().isEmpty();
}
void QuickLook::exportAs() {
    const bool pdf = page() == Pdf; const QString base = QFileInfo(shown()).completeBaseName(); const QString to = Chooser::saveAs(this, L("Save a copy as …"), m_cur.dir, base + (pdf ? ".pdf" : ".png")); if (!to.isEmpty()) save(to);
}
QString QuickLook::save(const QString &copy) {
    if (m_entry) emit m_entry->editingFinished();
    if (m_saving) return "…";
    const QString from = shown(), to = copy.isEmpty() ? from : copy; const bool pdf = page() == Pdf; if (!pdf && m_now.isNull()) return "…";
    if (!pdf && !QImageWriter::supportedImageFormats().contains(QFileInfo(to).suffix().toLower().toUtf8()) && QFileInfo(to).suffix().toLower() != "pdf") { const QString e = L("Snuffle can't write this format. Save a copy as PNG, JPEG, WebP, TIFF or PDF."); if (isVisible()) tell(this, L("Save"), e); return e; }
    m_saving = true; m_saveBtn->setEnabled(false); info(L("Saving …")); const auto edits = m_edits; const auto marks = m_marks; const auto refs = m_pdf->refs(); const auto values = m_values;
    auto job = QtConcurrent::run([=]() -> QString {
        QTemporaryDir tmp(QFileInfo(to).absolutePath() + "/.snuffle-XXXXXX"); if (!tmp.isValid()) return L("This folder is read-only"); // daneben: Umbenennen ist dann ein einziger Schritt
        const QString out = tmp.path() + '/' + QFileInfo(to).fileName();
        if (!pdf) {
            QImageReader rd(from); rd.setAutoTransform(true); rd.setDecideFormatFromContent(true); rd.setAllocationLimit(2048); if (copy.isEmpty() && rd.imageCount() > 1) return L("This file holds several pictures. Save a copy instead, so none get lost."); QImage i = rd.read(); if (i.isNull()) return rd.errorString(); // immer das volle Bild, nicht die Vorschau
            for (auto &e : edits) e.apply(i);
            const QString x = QFileInfo(to).suffix().toLower();
            if (x == "pdf") { QPdfWriter w(out); w.setResolution(150); w.setPageMargins({}); w.setPageSize(QPageSize(QSizeF(i.size()) * 72 / 150, QPageSize::Point, {}, QPageSize::ExactMatch)); QPainter p(&w); if (!p.isActive()) return L("Could not save"); p.drawImage(QRect(0, 0, w.width(), w.height()), i); }
            else { QImageWriter w(out); if (x == "jpg" || x == "jpeg" || x == "webp") w.setQuality(92); if ((x == "jpg" || x == "jpeg") && i.hasAlphaChannel()) { QImage f(i.size(), QImage::Format_RGB32); f.fill(Qt::white); { QPainter p(&f); p.drawImage(0, 0, i); } i = f; } if (!w.write(i)) return w.errorString(); }
        } else {
            QHash<QString, QString> done; QStringList files; for (auto &r : refs) if (!files.contains(r.file)) files << r.file;
            for (int k = 0; k < files.size(); ++k) { // Markierungen und Formularwerte in jede beteiligte Datei
                QJsonArray ms; for (auto m : marks) for (auto &r : refs) if (r.id == m.page && r.file == files[k]) { m.page = r.n; ms << m.json(); }
                const QJsonObject vals = files[k] == from ? values : QJsonObject(); done[files[k]] = files[k]; if (ms.isEmpty() && vals.isEmpty()) continue;
                const QString t = tmp.path() + QString("/a%1.pdf").arg(k); const auto o = runPdfTool({{"op", "apply"}, {"file", files[k]}, {"out", t}, {"marks", ms}, {"values", vals}}); if (o.contains("error")) return o["error"].toString(); done[files[k]] = t;
            }
            auto no = std::make_shared<std::atomic<bool>>(false); auto count = [&](const QString &f) { static const QRegularExpression re("Pages:\\s+(\\d+)"); return re.match(QString::fromUtf8(run("pdfinfo", {f}, no))).captured(1).toInt(); };
            bool same = files.size() == 1 && count(files[0]) == refs.size(); for (int i = 0; same && i < refs.size(); ++i) same = refs[i].n == i;
            if (same) { if (!QFile::copy(done[files[0]], out)) return L("Could not save"); }
            else { QStringList parts; for (int i = 0; i < refs.size(); ++i) { const QString t = tmp.path() + QString("/p%1.pdf").arg(i); QProcess p; p.start("pdfseparate", {"-f", QString::number(refs[i].n + 1), "-l", QString::number(refs[i].n + 1), done[refs[i].file], t}); if (!p.waitForFinished(30000) || p.exitCode() || !QFile::exists(t)) return L("The pages could not be rearranged"); parts << t; }
                if (parts.size() == 1) { if (!QFile::copy(parts[0], out)) return L("Could not save"); } else { QProcess p; p.start("pdfunite", QStringList(parts) << out); if (!p.waitForFinished(120000) || p.exitCode()) return L("The pages could not be rearranged"); } }
            if (count(out) != refs.size()) return L("The PDF could not be processed"); // nur ersetzen, was sich nachweislich wieder oeffnen laesst
        }
        const QString e = replaceFile(out, to); if (!e.isEmpty() && QFile::exists(out)) tmp.setAutoRemove(false); // die neue Version nie verlieren
        return e;
    });
    QFutureWatcher<QString> w; QEventLoop loop; connect(&w, &QFutureWatcher<QString>::finished, &loop, &QEventLoop::quit); w.setFuture(job); if (!job.isFinished()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    const QString e = job.result(); m_saving = false;
    if (!e.isEmpty()) { info(e); updateTools(); if (isVisible()) tell(this, L("Could not save"), e, true); return e; }
    if (to == from) { m_undo.clear(); m_values = {}; const bool was = editing(); const int at = pdf ? m_pdf->page() : 0; QFileInfo f(from); m_cur.size = f.size(); m_cur.mtime = f.lastModified().toSecsSinceEpoch(); const Entry n = m_cur; show(n); if (was) m_tools->show(); if (at) { auto *once = new QObject(this); connect(m_pdf, &PdfView::opened, once, [this, once, at] { m_pdf->toPage(at); once->deleteLater(); }); } updateTools(); }
    else info(L("Saved as “%1”").arg(QFileInfo(to).fileName()));
    return {};
}
void QuickLook::keyPressEvent(QKeyEvent *e) {
    if (auto *f = focusWidget(); f && (f == m_entry || m_fields.contains(f))) { // wer tippt, blaettert nicht aus Versehen weiter
        if (e->key() == Qt::Key_Escape) { setFocus(); return; }
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { if (f != m_entry) focusNextChild(); return; }
        if (!(e->modifiers() & Qt::ControlModifier) || e->key() != Qt::Key_S) return;
    }
    const bool media = page() == Media, pdf = page() == Pdf; auto *bar = pdf ? m_pdf->verticalScrollBar() : m_text->verticalScrollBar(); const bool scroll = pdf || page() == Text;
    if (e->modifiers() & Qt::ControlModifier) switch (e->key()) {
    case Qt::Key_Up: case Qt::Key_Down: if (media) { louder(e->key() == Qt::Key_Up ? 5 : -5); return; } break;
    case Qt::Key_Z: undo(); return;
    case Qt::Key_S: if (e->modifiers() & Qt::ShiftModifier) exportAs(); else if (dirty()) save(); return;
    case Qt::Key_F: if (m_findBtn->isVisible()) m_findBtn->click(); return;
    case Qt::Key_C: if (pdf) { if (!m_selText.isEmpty()) QApplication::clipboard()->setText(m_selText); } else if (!m_now.isNull()) QApplication::clipboard()->setImage(m_now); return;
    default: break; }
    switch (e->key()) {
    case Qt::Key_E: edit(m_tools->isHidden()); return;
    case Qt::Key_R: rotate(1); return;
    case Qt::Key_Escape: if (isFullScreen()) { showNormal(); return; } [[fallthrough]];
    case Qt::Key_Space: if (!e->isAutoRepeat()) close(); return;
    case Qt::Key_Return: case Qt::Key_Enter: openCurrent(); return;
    case Qt::Key_Up: step(-1); return;
    case Qt::Key_Down: step(1); return;
    case Qt::Key_Left: if (media) m_player->skip(-5); else step(-1); return;
    case Qt::Key_Right: if (media) m_player->skip(5); else step(1); return;
    case Qt::Key_PageDown: if (scroll) bar->setValue(bar->value() + bar->pageStep() * 9 / 10); return;
    case Qt::Key_PageUp: if (scroll) bar->setValue(bar->value() - bar->pageStep() * 9 / 10); return;
    case Qt::Key_Home: if (media) m_player->seek(0); else if (scroll) bar->setValue(0); return;
    case Qt::Key_End: if (scroll) bar->setValue(bar->maximum()); return;
    case Qt::Key_K: if (media) m_player->setPaused(!m_player->paused()); return;
    case Qt::Key_M: if (media) m_mute->click(); return;
    case Qt::Key_F: full(); return;
    case Qt::Key_Plus: m_image->zoom(1.25, QPointF(m_image->rect().center())); return;
    case Qt::Key_Minus: m_image->zoom(0.8, QPointF(m_image->rect().center())); return;
    }
    QDialog::keyPressEvent(e);
}
