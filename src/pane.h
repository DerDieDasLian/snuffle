#pragma once
#include "dirmodel.h"
#include "git.h"
#include <QElapsedTimer>
#include <QHeaderView>
#include <QTimer>
#include <QTreeView>
class QLabel; class QLineEdit; class QStackedWidget; class QFileSystemWatcher; class DbView;
class HeaderView : public QHeaderView {
public:
    explicit HeaderView(QWidget *p) : QHeaderView(Qt::Horizontal, p) {}
protected:
    void paintSection(QPainter *p, const QRect &r, int i) const override;
    QSize sizeHint() const override { return {100, 26}; }
};
class FileView : public QTreeView {
    Q_OBJECT
public:
    FileView(DirModel *m, QWidget *p);
    DirModel *dm() const { return m_m; }
    bool active = false, showDir = false;
    bool editing() const { return state() == EditingState; }
    QString message, dropDir; // dropDir: aktueller Ordner als Ziel, leer = kein Ablegen
    QSet<QString> cut;
    std::function<bool(const Entry &)> faded; // Dateiauswahl: nicht waehlbare Eintraege
    QPixmap dragPicture() const; // Namen der Auswahl, wie sie am Mauszeiger haengen
    void applyPrefs();
    int indent(const Entry &e) const { return e.depth * m_o.indent + (m_o.expand ? 18 : 6) + m_o.pad; }
    int iconSize() const { return m_o.icon; }
signals:
    void open(); void toggle(int row); void rename(); void up(); void preview(); void switchPane(); void escape(); void typed(QString filter);
    void dropped(QStringList paths, QString dest, bool move);
protected:
    void drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override; void mousePressEvent(QMouseEvent *e) override; void mouseDoubleClickEvent(QMouseEvent *e) override;
    bool focusNextPrevChild(bool) override { emit switchPane(); return true; }
    void keyboardSearch(const QString &) override {}
    void dragEnterEvent(QDragEnterEvent *e) override; void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *) override; void dropEvent(QDropEvent *e) override;
    void startDrag(Qt::DropActions a) override;
    void resizeEvent(QResizeEvent *e) override;
private:
    QString target(const QPoint &p, int *row = nullptr) const;
    void columns(); bool onChevron(const QPoint &p, int *row) const;
    struct { int row = 24, icon = 17, radius = 5, indent = 16; bool alt = true, expand = true, tags = true, git = true, date = true, size = true, kind = true, autoCols = true; int pad = 0; } m_o;
    DirModel *m_m; int m_dropRow = -2; bool m_dragging = false;
};
class PathBar : public QWidget {
    Q_OBJECT
public:
    explicit PathBar(QWidget *p);
    void setLoc(const QString &l, const QString &title);
    void edit();
signals:
    void go(QString loc); void done();
protected:
    void paintEvent(QPaintEvent *) override; void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override; void leaveEvent(QEvent *) override; void resizeEvent(QResizeEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    struct Part { QString text, loc; QRect r; };
    void layoutParts();
    QList<Part> m_parts; QString m_loc; QLineEdit *m_edit; int m_hover = -1;
};
class Pane : public QWidget {
    Q_OBJECT
public:
    explicit Pane(QWidget *p = nullptr);
    ~Pane() override { *m_cancel = true; m_view->selectionModel()->disconnect(this); m_model->disconnect(this); }
    void openDb(const QString &loc, const QString &password) { m_dbPw = password; go(loc); }
    void go(const QString &loc, const QString &select = {}); // Pfad | "tag:Rot" | "db:Name" | "sqlite:/pfad"
    void back(); void forward(); void up(); void reload();
    bool canBack() const { return !m_back.isEmpty(); } bool canForward() const { return !m_fwd.isEmpty(); }
    QString loc() const { return m_loc; }
    QString dir() const { return m_loc.startsWith('/') ? m_loc : QString(); }
    QString title() const;
    QList<Entry> selected() const; QStringList selectedPaths() const;
    const Entry *current() const;
    void select(const QString &name);
    void selectLater(const QString &path);
    void search(const QString &needle);
    void setActive(bool a, bool split);
    void applyPrefs(); void toggle(int row);
    void focusView();
    bool isDb() const { return m_loc.startsWith("db:") || m_loc.startsWith("sqlite:"); }
    FileView *view() const { return m_view; } DirModel *model() const { return m_model; }
    PathBar *pathBar() const { return m_path; } DbView *db() const { return m_db; }
    const GitInfo &git() const { return m_git; } bool gitKnown() const { return m_gitKnown; }
    void refreshGit();
    static bool showHidden;
    void setCompact() { m_compact = true; applyPrefs(); }
signals:
    void changed(); void selectionChanged(); void openFile(QString path); void openUri(QString uri);
    void menu(QPoint global); void switchPane(); void preview(); void searchEnded(); void escaped(); void loaded(); void renameWanted(); void gitChanged();
private:
    void load(bool keep); void openCurrent(); void updateFooter(); void applyFilter(const QString &f); void typed(const QString &f); void apply(Entries e, bool keep);
    QString m_loc, m_needle, m_want; QStringList m_back, m_fwd, m_wantSel;
    DirModel *m_model; FileView *m_view; PathBar *m_path; QLabel *m_foot; QStackedWidget *m_stack; DbView *m_db = nullptr; QString m_dbPw;
    QFileSystemWatcher *m_watch; QWidget *m_strip; QSet<QString> m_open; QString m_jump; QElapsedTimer m_jumpT; QTimer m_reload; Cancel m_cancel; GitInfo m_git; bool m_gitKnown = false; QString m_free;
    bool m_compact = false, m_truncated = false, m_busy = false; int m_gitSeq = 0;
};
