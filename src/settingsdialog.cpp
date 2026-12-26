#include "i18n.h"
#include "settingsdialog.h"
#include "branding.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"
#include "dialogs.h"
#include "chooser.h"
#ifndef SNUFFLE_LITE
#include "agent.h"
#include "defaults.h"
#include "updater.h"
#endif
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QWindow>
#include <QVBoxLayout>
namespace {
const std::pair<const char *, const char *> accents[] = {{"Blue", "#0a7aff"}, {"Purple", "#a550a7"}, {"Pink", "#f74f9e"}, {"Rose", "#d8647c"}, {"Red", "#ff5257"}, {"Orange", "#f7821b"}, {"Yellow", "#ffc600"}, {"Green", "#62ba46"}, {"Graphite", "#8c8c8c"}};
struct { const char *name, *icon, *color; } pages[] = {{"General", "gear", "#8e8e93"}, {"Default app", "star", "#e0a100"}, {"Appearance", "palette", "#0a7aff"}, {"List", "list", "#5e5ce6"}, {"Sidebar", "sidebar", "#30a5c9"}, {"Context menu", "menu", "#7a6ff0"}, {"Keyboard", "keyboard", "#6d6d72"}, {"Preview", "eye", "#2fa84f"}, {"Search", "search", "#8e8e93"}, {"Git", "git", "#e8622c"}, {"Databases", "db", "#336791"}, {"AI agents", "agent", "#0e8f86"}, {"Updates", "download", "#34a853"}, {"About", "help", "#bf5af2"}};
#ifdef SNUFFLE_LITE // Mac-Fassung: nur Git und Datenbanken
bool offered(const QString &page) { static const QSet<QString> s{"General", "Appearance", "Sidebar", "Git", "Databases", "About"}; return s.contains(page); }
bool offered(const Pref &p) { static const QSet<QString> s{"language", "look", "theme", "accent", "tintWindow", "bgColor", "sideColor", "textColor", "font", "fontSize", "sideSize", "sideIcon"}; return s.contains(p.key) || (p.page == "Git" && p.key != "gitBadges" && p.key != "gitAuto") || (p.page == "Databases" && p.key != "openSqlite"); }
QString hintOf(const Pref &p) { return p.key == "gitScanRoot" ? L("Leave empty for the usual folders such as Projects, Developer and Code") : L(p.hint); }
#else
bool offered(const QString &) { return true; }
bool offered(const Pref &) { return true; }
QString hintOf(const Pref &p) { return L(p.hint); }
#endif
QIcon tile(const char *icon, const char *color, qreal dpr) {
    if (Theme::get().flat) return QIcon(Theme::pixmap(icon, 18, dpr, Theme::get().tint));
    QPixmap pm(QSize(22, 22) * dpr); pm.fill(Qt::transparent); pm.setDevicePixelRatio(dpr);
    QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); const bool m3 = Theme::get().m3;
    if (m3) { QColor c(color); p.setBrush(QColor::fromHsl(qMax(0, c.hslHue()), qMin(190, c.hslSaturation()), 205)); p.drawPath(Theme::cookie({0, 0, 22, 22}, 9, 0.05)); }
    else { p.setBrush(QColor(color)); p.drawRoundedRect(0, 0, 22, 22, 5.5, 5.5); }
    p.drawPixmap(m3 ? 4 : 3, m3 ? 4 : 3, Theme::pixmap(icon, m3 ? 14 : 16, dpr, m3 ? QColor::fromHsl(qMax(0, QColor(color).hslHue()), qMin(190, QColor(color).hslSaturation()), 45) : QColor(Qt::white)));
    QIcon i(pm); i.addPixmap(pm, QIcon::Selected); return i;
}
struct Card : QWidget { // gerundete Gruppe mit Trennlinien
    QVBoxLayout *l; bool first = true;
    Card() { setObjectName("card"); setAttribute(Qt::WA_StyledBackground); l = new QVBoxLayout(this); l->setContentsMargins(14, 2, 14, 2); l->setSpacing(0); }
    void row(const QString &label, const QString &hint, QWidget *w) {
        if (!first) { auto *s = new QWidget; s->setObjectName("cardline"); s->setAttribute(Qt::WA_StyledBackground); s->setFixedHeight(1); l->addWidget(s); }
        first = false;
        auto *r = new QWidget; auto *h = new QHBoxLayout(r); h->setContentsMargins(0, 7, 0, 7); h->setSpacing(16);
        auto *t = new QVBoxLayout; t->setSpacing(1);
        auto *a = new QLabel(label); a->setWordWrap(true); t->addWidget(a);
        if (!hint.isEmpty()) { auto *b = new QLabel(hint); b->setObjectName("dim"); b->setWordWrap(true); t->addWidget(b); }
        h->addLayout(t, 1); h->addWidget(w, 0, Qt::AlignVCenter);
        w->setAccessibleName(label);
        l->addWidget(r);
    }
};
struct NoWheel : QObject { using QObject::QObject; bool eventFilter(QObject *o, QEvent *e) override { if (e->type() == QEvent::Wheel && !static_cast<QWidget *>(o)->hasFocus()) { e->ignore(); return true; } return false; } };
QWidget *control(const Pref &p, QWidget *owner) {
    auto *S = Settings::self();
    QVariant v = S->value(p.key); QString k = p.key;
    switch (p.type) {
    case Pref::Bool: { auto *w = new Switch; w->setChecked(v.toBool()); QObject::connect(w, &Switch::toggled, S, [k](bool b) { Settings::self()->set(k, b); }); return w; }
    case Pref::Int: { auto *w = new QSpinBox; w->setRange(p.min, p.max); w->setSuffix(L(p.suffix)); w->setValue(v.toInt()); w->setKeyboardTracking(false); w->setMinimumWidth(110); w->setButtonSymbols(QAbstractSpinBox::NoButtons); w->setAlignment(Qt::AlignRight); w->setToolTip(QString(L("%1 to %2, ↑ and ↓ change the value")).arg(p.min).arg(p.max)); w->installEventFilter(new NoWheel(w)); w->setFocusPolicy(Qt::StrongFocus); QObject::connect(w, &QSpinBox::valueChanged, S, [k](int n) { Settings::self()->set(k, n); }); return w; }
    case Pref::Real: { auto *w = new QDoubleSpinBox; w->setRange(p.min, p.max); w->setDecimals(1); w->setSingleStep(0.5); w->setSuffix(p.suffix); w->setValue(v.toDouble()); w->setKeyboardTracking(false); w->setMinimumWidth(110); w->setButtonSymbols(QAbstractSpinBox::NoButtons); w->setAlignment(Qt::AlignRight); w->installEventFilter(new NoWheel(w)); w->setFocusPolicy(Qt::StrongFocus); QObject::connect(w, &QDoubleSpinBox::valueChanged, S, [k](double n) { Settings::self()->set(k, n); }); return w; }
    case Pref::Choice: { auto *w = new Dropdown; for (auto &c : p.choices) w->addItem(L(c.second), c.first); w->setCurrentIndex(w->findData(v)); w->installEventFilter(new NoWheel(w)); w->setFocusPolicy(Qt::StrongFocus); QObject::connect(w, &QComboBox::activated, S, [k, w] { Settings::self()->set(k, w->currentData()); }); return w; }
    case Pref::Font: { auto *w = new FontDrop; w->setCurrentFont(QFont(v.toString() == "Inter" && !QFontDatabase::hasFamily("Inter") ? QString("Inter Variable") : v.toString())); w->setMaximumWidth(220); w->installEventFilter(new NoWheel(w)); w->setFocusPolicy(Qt::StrongFocus); QObject::connect(w, &QComboBox::activated, S, [k, w] { Settings::self()->set(k, w->currentFont().family()); }); return w; }
    case Pref::Color: {
        auto *w = new QWidget; auto *h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4);
        auto dot = [](QColor c, bool on) { QPixmap pm(44, 44); pm.fill(Qt::transparent); pm.setDevicePixelRatio(2); QPainter q(&pm); q.setRenderHint(QPainter::Antialiasing); q.setPen(Qt::NoPen); q.setBrush(c); q.drawEllipse(3, 3, 16, 16); if (on) { q.setBrush(Qt::white); q.drawEllipse(QRectF(8, 8, 6, 6)); } return QIcon(pm); };
        const bool accent = p.key == "accent"; const QColor now = accent ? QColor() : QColor(v.toString());
        QPixmap am(44, 44); am.fill(Qt::transparent); am.setDevicePixelRatio(2);
        { QPainter q(&am); q.setRenderHint(QPainter::Antialiasing); q.setPen(Qt::NoPen); q.setBrush(QColor("#0a7aff")); q.drawPie(3, 3, 16, 16, 90 * 16, 180 * 16); q.setBrush(QColor("#3fae6a")); q.drawPie(3, 3, 16, 16, -90 * 16, 180 * 16); if (v.toString() == "auto") { q.setBrush(Qt::white); q.drawEllipse(QRectF(8, 8, 6, 6)); } }
        if (now.isValid()) { auto *c = new QLabel; c->setPixmap(dot(now, true).pixmap(22, 22)); h->addWidget(c); }
        auto *au = new QToolButton; au->setIcon(QIcon(am)); au->setIconSize({22, 22}); au->setToolTip(L("Matches the style")); au->setAccessibleName(L("Matches the style")); au->setStyleSheet("padding:0"); QObject::connect(au, &QToolButton::clicked, S, [k] { Settings::self()->set(k, "auto"); }); h->addWidget(au);
        if (accent) for (auto &[n, c] : accents) { auto *b = new QToolButton; b->setIcon(dot(QColor(c), v.toString().compare(c, Qt::CaseInsensitive) == 0)); b->setIconSize({22, 22}); b->setToolTip(L(n)); b->setAccessibleName(L(n)); b->setStyleSheet("padding:0"); QObject::connect(b, &QToolButton::clicked, S, [k, c = QString(c)] { Settings::self()->set(k, c); }); h->addWidget(b); }
        auto *o = new QPushButton(L("Custom …")); o->setAutoDefault(false); QObject::connect(o, &QPushButton::clicked, owner, [k, owner, name = L(p.label)] { QColor old(cfgS(k.toLatin1())); QColor c = QColorDialog::getColor(old.isValid() ? old : Theme::get().tint, owner, name); if (c.isValid()) Settings::self()->set(k, c.name()); }); h->addWidget(o);
        return w;
    }
    case Pref::Text: case Pref::Folder: {
        auto *e = new QLineEdit(v.toString()); e->setMinimumWidth(200); e->setPlaceholderText(p.type == Pref::Folder ? L("Path") : "");
        QObject::connect(e, &QLineEdit::editingFinished, S, [k, e] { Settings::self()->set(k, e->text().trimmed()); });
        if (p.type == Pref::Text) return e;
        auto *w = new QWidget; auto *h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->addWidget(e);
        auto *b = new QPushButton(L("Choose …")); b->setAutoDefault(false); QObject::connect(b, &QPushButton::clicked, owner, [e, k, owner] { QString d = Chooser::folder(owner, L("Choose folder"), e->text()); if (!d.isEmpty()) { e->setText(d); Settings::self()->set(k, d); } }); h->addWidget(b);
        return w;
    }
    }
    return nullptr;
}
}
void SettingsDialog::loadShortcuts(const QMap<QString, QAction *> &a) {
    QSettings s;
    for (auto it = a.begin(); it != a.end(); ++it) {
        if (!it.value()->property("std").isValid()) it.value()->setProperty("std", QKeySequence::listToString(it.value()->shortcuts()));
        it.value()->setShortcuts(QKeySequence::listFromString(s.value("keys/" + it.key(), it.value()->property("std")).toString()));
        if (!it.value()->shortcut().isEmpty()) it.value()->setToolTip(it.value()->text() + " (" + it.value()->shortcut().toString(QKeySequence::NativeText) + ")"); else it.value()->setToolTip(it.value()->text());
    }
}
SettingsDialog::SettingsDialog(const QMap<QString, QAction *> &a, const QStringList &o, QWidget *p) : QDialog(p), m_act(a), m_order(o) {
    setWindowTitle(L("Settings")); resize(860, 640); setProperty("own", true);
    auto *side = new QWidget; side->setObjectName("sidewrap"); side->setAttribute(Qt::WA_StyledBackground); side->setFixedWidth(210);
    m_search = new QLineEdit; m_search->setPlaceholderText(L("Search settings")); m_search->setClearButtonEnabled(true);
    m_nav = new QListWidget; m_nav->setObjectName("plain"); m_nav->setStyleSheet("background:transparent"); m_nav->setIconSize({22, 22}); m_nav->setAccessibleName(L("Sections"));
    for (auto &x : pages) if (offered(QString(x.name))) (new QListWidgetItem(tile(x.icon, x.color, devicePixelRatioF()), L(x.name), m_nav))->setData(Qt::UserRole, x.name);
    auto *sl = new QVBoxLayout(side); sl->setContentsMargins(10, 12, 10, 10); sl->setSpacing(10);
    const bool bare = framelessWanted(), rightX = lightsRight(); // sonst zeichnet das System die Titelleiste
    if (bare && !rightX) { auto *h = new QHBoxLayout; h->setContentsMargins(8, 2, 0, 4); h->addWidget(new Lights(false, false, nullptr, true)); h->addStretch(); sl->addLayout(h); }
    sl->addWidget(m_search); sl->addWidget(m_nav);
    m_area = new QScrollArea; m_area->setWidgetResizable(true); m_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *l = new QHBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0); l->addWidget(side); l->addWidget(m_area, 1);
    if (bare) { side->installEventFilter(this); m_area->viewport()->installEventFilter(this); }
    if (bare && rightX) { m_x = new Lights(false, true, this, true); m_x->raise(); }
    connect(m_nav, &QListWidget::currentRowChanged, this, [this] { if (!m_search->text().isEmpty()) { QSignalBlocker b(m_search); m_search->clear(); } rebuild(); });
    connect(m_search, &QLineEdit::textChanged, this, &SettingsDialog::rebuild);
    connect(Settings::self(), &Settings::changed, this, [this](const QString &k) { if (k == "look" || k == "theme" || k == "accent" || k.endsWith("Color")) for (int i = 0; i < m_nav->count(); ++i) for (auto &x : pages) if (m_nav->item(i)->data(Qt::UserRole).toString() == x.name) m_nav->item(i)->setIcon(tile(x.icon, x.color, devicePixelRatioF()));
        if (k == "accent" || k == "theme" || k == "look" || k.endsWith("Color") || k == "*") QMetaObject::invokeMethod(this, &SettingsDialog::rebuild, Qt::QueuedConnection); });
    m_nav->setCurrentRow(0);
    m_nav->setFocus();
}
bool SettingsDialog::eventFilter(QObject *o, QEvent *e) { // freie Flaechen verschieben das Fenster
    if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
    return QDialog::eventFilter(o, e);
}
void SettingsDialog::resizeEvent(QResizeEvent *e) { QDialog::resizeEvent(e); if (m_x) m_x->move(width() - m_x->width() - 14, 12); }
void SettingsDialog::showPage(const QString &n) { for (int i = 0; i < m_nav->count(); ++i) if (m_nav->item(i)->data(Qt::UserRole).toString() == n) m_nav->setCurrentRow(i); }
void SettingsDialog::rebuild() {
    int y = m_area->verticalScrollBar()->value();
    QString key = m_search->text().trimmed(), page = m_nav->currentItem() ? m_nav->currentItem()->data(Qt::UserRole).toString() : "General", old = m_area->property("p").toString();
    m_area->setWidget(key.isEmpty() && page == "About" ? about() : build(page, key));
    m_area->setProperty("p", page + key);
    if (old == page + key) QMetaObject::invokeMethod(this, [this, y] { m_area->verticalScrollBar()->setValue(y); }, Qt::QueuedConnection);
}
QWidget *SettingsDialog::build(const QString &page, const QString &f) {
    auto *w = new QWidget; w->setObjectName("page");
    auto *l = new QVBoxLayout(w); l->setContentsMargins(26, 20, 26, 20); l->setSpacing(8);
    auto *t = new QLabel(f.isEmpty() ? L(page) : L("Search")); t->setObjectName("pagetitle"); l->addWidget(t);
#ifndef SNUFFLE_LITE
    if (page == "Default app" && f.isEmpty()) addDefault(l);
#endif
    Card *card = nullptr; QString sec;
    for (auto &p : Settings::prefs()) {
        if (p.page.isEmpty() || !offered(p) || (f.isEmpty() ? p.page != page : !(L(p.label) + ' ' + L(p.page) + ' ' + L(p.section) + ' ' + hintOf(p)).contains(f, Qt::CaseInsensitive))) continue;
        QString s = f.isEmpty() ? L(p.section) : L(p.page) + " › " + L(p.section);
        if (s != sec) { sec = s; auto *h = new QLabel(s); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h); card = new Card; l->addWidget(card); }
        card->row(L(p.label), hintOf(p), control(p, this));
    }
    if (page == "Keyboard" || !f.isEmpty()) addKeys(l, f);
    if (page == "General" && f.isEmpty()) {
        auto *h = new QLabel(L("Settings file")); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h); auto *c = new Card; l->addWidget(c);
        auto *w = new QWidget; auto *b = new QHBoxLayout(w); b->setContentsMargins(0, 0, 0, 0); auto *ex = new QPushButton(L("Export …")), *im = new QPushButton(L("Import …")); for (auto *x : {ex, im}) { x->setAutoDefault(false); b->addWidget(x); }
        c->row(L("Save or share your setup"), L("Contains look, behavior and shortcuts. Servers, databases and folders stay private"), w);
        connect(ex, &QPushButton::clicked, this, [this] { QString p = Chooser::saveAs(this, L("Export settings"), QDir::homePath(), "snuffle.json"); if (p.isEmpty()) return; QSaveFile o(p); if (!o.open(QIODevice::WriteOnly) || o.write(Settings::self()->exportAll()) < 0 || !o.commit()) tell(this, L("Export settings"), o.errorString(), true); });
        connect(im, &QPushButton::clicked, this, [this] { QString p = Chooser::file(this, L("Import settings"), QDir::homePath(), {"JSON", {{0, "*.json"}}}); QFile i(p); if (p.isEmpty()) return; QString e = i.open(QIODevice::ReadOnly) ? Settings::self()->importAll(i.read(1000000)) : i.errorString(); if (!e.isEmpty()) tell(this, L("Import settings"), e, true); loadShortcuts(m_act); QMetaObject::invokeMethod(this, &SettingsDialog::rebuild, Qt::QueuedConnection); });
    }
    if (page == "Sidebar" && f.isEmpty()) {
        const int n = QSettings().value("sideHidden").toStringList().size(); auto *c = new Card; l->addSpacing(8); l->addWidget(c); auto *b = new QPushButton(L("Show again")); b->setAutoDefault(false); b->setEnabled(n);
        c->row(L("Hidden entries: %1").arg(n), L("Right-click an entry or heading in the sidebar to hide, rename or move it"), b);
        connect(b, &QPushButton::clicked, this, [this] { QSettings().remove("sideHidden"); emit sidebarChanged(); QMetaObject::invokeMethod(this, &SettingsDialog::rebuild, Qt::QueuedConnection); });
    }
#ifndef SNUFFLE_LITE
    if (page == "AI agents" && f.isEmpty()) addAgent(l);
    if (page == "Updates" && f.isEmpty()) { addUpdates(l); return w; }
#endif
    if (f.isEmpty()) {
        auto *b = new QPushButton(L("Reset this section")); b->setAutoDefault(false); l->addSpacing(8); l->addWidget(b, 0, Qt::AlignRight);
        connect(b, &QPushButton::clicked, this, [this, page] {
            if (!ask(this, L("Reset?"), L("All settings under “%1” go back to their defaults.").arg(L(page)), L("Reset"))) return;
            Settings::self()->resetPage(page);
            if (page == "Keyboard") { QSettings().remove("keys"); loadShortcuts(m_act); }
            QMetaObject::invokeMethod(this, &SettingsDialog::rebuild, Qt::QueuedConnection);
        });
    } else if (l->count() == 1) l->addWidget(new QLabel(L("No matching setting found.")));
    l->addStretch();
    return w;
}
void SettingsDialog::addKeys(QVBoxLayout *l, const QString &f) {
    Card *card = nullptr;
    for (auto &id : m_order) {
        auto *a = m_act[id];
        QString name = a->text().remove(" …");
        if (!f.isEmpty() && !name.contains(f, Qt::CaseInsensitive)) continue;
        if (!card) { auto *h = new QLabel(f.isEmpty() ? L("Shortcuts") : L("Keyboard") + " › " + L("Shortcuts")); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h); card = new Card; l->addWidget(card); }
        auto *e = new QKeySequenceEdit(a->shortcut()); e->setProperty("maximumSequenceLength", 1); e->setClearButtonEnabled(true); e->setFixedWidth(170);
        connect(e, &QKeySequenceEdit::editingFinished, this, [this, e, a, id] {
            QKeySequence k = e->keySequence();
            if (k == a->shortcut()) return;
            for (auto it = m_act.begin(); it != m_act.end() && !k.isEmpty(); ++it) if (it.value() != a && it.value()->shortcuts().contains(k)) {
                tell(this, L("Shortcut already in use"), L("%1 belongs to “%2”.").arg(k.toString(QKeySequence::NativeText), it.value()->text()));
                e->setKeySequence(a->shortcut());
                return;
            }
            QSettings().setValue("keys/" + id, k.toString()); loadShortcuts(m_act);
        });
        card->row(name, {}, e);
    }
}
#ifndef SNUFFLE_LITE
void SettingsDialog::addDefault(QVBoxLayout *l) {
    auto *h = new QLabel(L("Use Snuffle everywhere")); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h); auto *c = new Card; l->addWidget(c);
    auto row = [&](const QString &name, const QString &hint, bool (*get)(), QString (*set)(bool), bool portal) {
        auto *w = new Switch; w->setChecked(get()); c->row(name, hint, w);
        connect(w, &Switch::toggled, this, [this, w, get, set, portal](bool on) {
            if (QString e = set(on); !e.isEmpty()) tell(this, L("That did not work"), e, true);
            { QSignalBlocker b(w); w->setChecked(get()); w->update(); }
            if (!portal || w->isChecked() != on) return;
            Alert m(Alert::Question, L("Apply now?"), L("The system service for file dialogs has to restart. This ends running screen sharing. Otherwise the change takes effect the next time you log in."), this);
            m.add(L("Later")); m.add(L("Restart it"), true); if (m.run() == 1) Defaults::restartPortal();
        });
    };
    row(L("Open folders with Snuffle"), L("When another app opens a folder"), Defaults::folders, Defaults::setFolders, false);
    row(L("“Show in folder” opens Snuffle"), L("For example after a download in your browser"), Defaults::reveal, Defaults::setReveal, false);
    row(L("File chooser for other apps"), L("When an app opens or saves a file, Snuffle’s small window appears. Works with apps that use the desktop portal"), Defaults::chooser, Defaults::setChooser, true);
}
void SettingsDialog::addAgent(QVBoxLayout *l) {
    auto head = [l](const QString &t) { auto *h = new QLabel(t); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h); };
    QString exe = QCoreApplication::applicationFilePath(), q = exe.contains(' ') ? '"' + exe + '"' : exe;
    head(L("Connect")); auto *c = new Card; l->addWidget(c);
    auto row = [&](const QString &name, const QString &text) { auto *b = new QPushButton(L("Copy")); b->setAutoDefault(false); connect(b, &QPushButton::clicked, b, [b, text] { QApplication::clipboard()->setText(text); b->setText(L("Copied")); }); c->row(name, text, b); };
    row(L("Claude Code, in the terminal"), "claude mcp add snuffle -- " + q + " --mcp");
    { auto *b = new QPushButton; b->setAutoDefault(false); auto show = [b] { const bool ok = Agent::skillCurrent(); b->setEnabled(!ok); b->setText(ok ? L("Installed") : QFileInfo::exists(Agent::skillPath()) ? L("Update") : L("Install")); }; show();
      connect(b, &QPushButton::clicked, this, [this, show] { if (QString e = Agent::installSkill(); !e.isEmpty()) tell(this, L("That did not work"), e, true); show(); });
      c->row(L("Skill for Claude Code"), L("Teaches the agent when to use Snuffle and how to change databases carefully. Saved in ~/.claude/skills/snuffle"), b); }
    row(L("Other programs"), QString::fromUtf8(QJsonDocument(QJsonObject{{"mcpServers", QJsonObject{{"snuffle", QJsonObject{{"command", exe}, {"args", QJsonArray{"--mcp"}}}}}}}).toJson(QJsonDocument::Compact)));
    head(L("Last actions")); auto *k = new Card; l->addWidget(k);
    auto *t = new QLabel; t->setObjectName("dim"); t->setTextFormat(Qt::PlainText); t->setWordWrap(true); t->setContentsMargins(0, 8, 0, 8); k->l->addWidget(t);
    auto show = [t] { auto &g = Agent::self()->log; t->setText(g.isEmpty() ? L("No agent has used Snuffle yet.") : g.mid(0, 12).join('\n')); };
    connect(Agent::self(), &Agent::used, t, show); show();
}
void SettingsDialog::addUpdates(QVBoxLayout *l) {
    auto *u = Updater::self();
    auto *c = new Card; l->addWidget(c);
    auto *b = new QPushButton; b->setAutoDefault(false);
    auto *st = new QLabel; st->setObjectName("dim"); st->setTextFormat(Qt::PlainText); st->setWordWrap(true);
    c->row(L("Installed version: %1").arg(Brand::version), {}, b);
    c->l->addWidget(st); c->l->addSpacing(8);
    auto show = [u, b, st] {
        QString t; auto s = u->state();
        b->setText(s == Updater::Available || (s == Updater::Failed && !u->version().isEmpty()) ? L("Install") : s == Updater::Ready ? L("Restart") : L("Check now"));
        b->setEnabled(u->configured() && s != Updater::Checking && s != Updater::Downloading);
        if (!u->configured()) t = L("Updates start working once Snuffle is published on GitHub.");
        else if (s == Updater::Checking) t = L("Checking …");
        else if (s == Updater::UpToDate) t = L("You have the latest version.");
        else if (s == Updater::Available) t = L("Version %1 is available.").arg(u->version());
        else if (s == Updater::Downloading) t = L("Downloading version %1: %2 %").arg(u->version()).arg(u->percent());
        else if (s == Updater::Ready) t = L("Version %1 is installed and runs after a restart.").arg(u->version());
        else if (s == Updater::Failed) t = u->error();
        st->setText(t); st->setVisible(!t.isEmpty());
    };
    connect(u, &Updater::changed, st, show); show();
    connect(b, &QPushButton::clicked, this, [this, u] { if (u->state() == Updater::Ready) emit restartWanted(); else if (u->state() == Updater::Available || (u->state() == Updater::Failed && !u->version().isEmpty())) u->install(); else u->check(true); });
    auto *h = new QLabel(L("What's new")); h->setObjectName("section"); h->setContentsMargins(2, 10, 0, 0); l->addWidget(h);
    auto *t = new QTextBrowser; t->setObjectName("news"); t->setOpenExternalLinks(true); t->setFrameShape(QFrame::NoFrame); t->setAccessibleName(h->text());
    QFile f(uiLanguage() == "de" ? ":/CHANGELOG.de.md" : ":/CHANGELOG.md");
    QString md = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).section('\n', 2) : QString();
    auto fill = [u, t, md, last = QString("-")]() mutable { // neu fuellen, sobald eine neue Version gefunden ist
        QString v = u->version();
        if (v == last) return;
        last = v;
        t->document()->setMarkdown(v.isEmpty() ? md : "## " + v + "\n\n" + u->notes() + "\n\n" + md, QTextDocument::MarkdownNoHTML); // Text aus dem Netz: kein HTML
        t->moveCursor(QTextCursor::Start); // sonst springt die Ansicht beim Oeffnen ans Ende
    };
    connect(u, &Updater::changed, t, fill); fill();
    l->addWidget(t, 1);
}
#endif
QWidget *SettingsDialog::about() {
    auto *w = new QWidget; w->setObjectName("page");
    auto *l = new QVBoxLayout(w); l->setContentsMargins(40, 24, 40, 20); l->setSpacing(6);
    auto add = [&](const QString &t, const char *id) { auto *x = new QLabel(t); x->setObjectName(id); x->setAlignment(Qt::AlignCenter); x->setWordWrap(true); x->setTextFormat(Qt::PlainText); l->addWidget(x); return x; };
    auto *i = new QLabel; i->setPixmap(QIcon(":/snuffle.svg").pixmap(QSize(96, 96), devicePixelRatioF())); i->setAlignment(Qt::AlignCenter); l->addWidget(i);
    add(Brand::app, "pagetitle"); add(L(Brand::claim), ""); add(QString("Version %1  ·  Qt %2").arg(Brand::version, qVersion()), "dim");
    l->addSpacing(14);
    auto *c = new Card;
    auto val = [](const QString &t) { auto *x = new QLabel(t); x->setTextFormat(Qt::PlainText); return x; };
    auto link = [this](const QString &t, const char *url) { auto *b = new QPushButton(t); b->setObjectName("link"); b->setAutoDefault(false); b->setCursor(Qt::PointingHandCursor); b->setToolTip(url); connect(b, &QPushButton::clicked, this, [url] { QDesktopServices::openUrl(QUrl(url)); }); return b; };
    // Dachmarke: das Logo selbst ist der Link
    QPixmap logo(Theme::get().dark ? ":/brand/whirlybyte-weiss.png" : ":/brand/whirlybyte-dunkel.png");
    auto *lb = new QToolButton; lb->setIcon(QIcon(logo)); lb->setIconSize(logo.size().scaled(190, 60, Qt::KeepAspectRatio)); lb->setCursor(Qt::PointingHandCursor); lb->setToolTip(Brand::homeUrl); lb->setAccessibleName(L("Open whirlybyte"));
    connect(lb, &QToolButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(Brand::homeUrl)); });
    c->row(QString(L("%1 is part of whirlybyte")).arg(Brand::app), L("The home of my apps"), lb);
    c->row(L("Made by"), {}, val(Brand::author));
    c->row(L("My main project"), {}, link(Brand::project, Brand::projectUrl));
    if (*Brand::repoUrl) c->row(L("Source code"), {}, link("GitHub", Brand::repoUrl));
    c->row(L("License"), L("Free software: use it, change it and share it"), val("GPL-3.0-or-later"));
    c->row(L("Font"), {}, val("Inter (SIL Open Font License)"));
    l->addWidget(c);
    l->addSpacing(8); add(L(Brand::note), "dim");
    l->addSpacing(8); add(L(Brand::made), "dim");
    l->addStretch();
    return w;
}
