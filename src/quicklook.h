#pragma once
#include "dirmodel.h"
#include "marks.h"
#include <QAbstractScrollArea>
#include <QDialog>
#include <QHash>
#include <QImage>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
class Pane; class Player; class SeekBar; class QLabel; class QPlainTextEdit; class QStackedWidget; class QMovie; class Tool; class QLineEdit; class QPushButton;
class ImageView : public QWidget { // Zoom mit Mausrad, Verschieben mit der Maus
public:
    explicit ImageView(QWidget *p = nullptr) : QWidget(p) { setMinimumSize(1, 1); }
    void setImage(const QImage &i, bool icon = false) { m_img = i; m_icon = icon; m_zoom = 1; m_off = {}; update(); }
    void zoom(double f, QPointF at); double factor() const { return m_zoom; }
    void setMovie(const QString &path); bool moving() const { return m_movie; }
    void change(const QImage &i) { m_img = i; clamp(); update(); } // Ausschnitt bleibt
    QRectF target() const { const QSizeF s = fit() * m_zoom; return {(width() - s.width()) / 2 + m_off.x(), (height() - s.height()) / 2 + m_off.y(), s.width(), s.height()}; }
    std::function<void(QPainter &, const QRectF &)> overlay;
protected:
    void paintEvent(QPaintEvent *) override; void wheelEvent(QWheelEvent *e) override; void mousePressEvent(QMouseEvent *e) override { m_last = e->position(); } void mouseMoveEvent(QMouseEvent *e) override; void mouseDoubleClickEvent(QMouseEvent *e) override;
private:
    QSizeF fit() const; void clamp();
    QImage m_img; QMovie *m_movie = nullptr; bool m_icon = false; double m_zoom = 1; QPointF m_off, m_last;
};
struct PageRef { QString file; int n; QSizeF size; int id; bool operator==(const PageRef &o) const { return id == o.id; } };
class PdfView : public QAbstractScrollArea { // zeichnet nur die Seiten, die gerade zu sehen sind
    Q_OBJECT
public:
    explicit PdfView(QWidget *p = nullptr, bool thumbs = false);
    ~PdfView() override { *m_cancel = true; }
    const QList<PageRef> &refs() const { return m_refs; } void setRefs(const QList<PageRef> &r); void append(const QString &path); int indexOf(int id) const;
    int hit(QPointF at, QRectF *target) const; QRect rect(int n) const; void mark(int n) { if (m_now != n) { m_now = n; viewport()->update(); if (n < m_y.size() && (rect(n).top() < 0 || rect(n).bottom() > viewport()->height())) toPage(n); } }
    std::function<void(QPainter &, int id, const QRectF &)> overlay;
    void open(const QString &path); void close();
    int pages() const { return m_refs.size(); } int page() const; void toPage(int n);
    bool rendered(int n) const { return n < m_refs.size() && m_img.contains(m_refs[n].id); }
signals:
    void opened(bool ok); void pageChanged(); void moved(); void picked(int n);
protected:
    void paintEvent(QPaintEvent *) override; void resizeEvent(QResizeEvent *) override; void scrollContentsBy(int, int) override; void mousePressEvent(QMouseEvent *e) override;
private:
    void layoutPages(); void want(); void load(const QString &path, bool more);
    bool m_thumbs; int m_now = -1, m_ids = 0; QList<PageRef> m_refs; QList<int> m_y; int m_w = 0; QHash<int, QImage> m_img; QSet<int> m_busy; Cancel m_cancel; QTimer m_later;
};
class QuickLook : public QDialog { // Leertaste: schwebende Vorschau wie am Mac, folgt der Auswahl
    Q_OBJECT
public:
    static bool mayQuit(); // fragt nach, wenn etwas noch nicht gesichert ist
    static QuickLook *toggle(Pane *pane, QWidget *parent);
    Player *player() const { return m_player; } PdfView *pdf() const { return m_pdf; } ImageView *image() const { return m_image; }
    QString text() const; QString shown() const { return m_cur.name.isEmpty() ? QString() : m_cur.path(); }
    enum Page { Picture, Text, Pdf, Media }; int page() const;
    enum Pick { Hand, Pen, Marker, Arrow, Rect, Ellipse, Words, Crop }; void pick(int tool); void setColor(const QColor &c) { m_color = c; updateTools(); } void edit(bool on); bool editing() const;
    bool dirty() const { return !m_undo.isEmpty() || !m_values.isEmpty(); } void undo(); QString save(const QString &to = {}); void find(const QString &t); int hits() const { return m_hits.size(); } QString selection() const { return m_selText; }
    void rotate(int n); void flip(); void resizeImage(QSize s); void removePage(); void movePage(int by); void appendPdf(const QString &path); QList<QWidget *> fields() const { return m_fields; } SeekBar *volumeBar() const { return m_vol; } QImage current() const { return m_now; } QLineEdit *entry() const { return m_entry; }
signals:
    void openFile(QString path);
protected:
    void keyPressEvent(QKeyEvent *e) override; bool eventFilter(QObject *o, QEvent *e) override; void mousePressEvent(QMouseEvent *e) override; void reject() override; void wheelEvent(QWheelEvent *e) override;
private:
    QuickLook(Pane *pane, QWidget *parent);
    void follow(); void show(const Entry &e); void step(int by); void fitTo(QSize content); void setWish(QSize s); QSize m_was, m_wish; int m_wishId = 0; void info(const QString &extra = {}); void openCurrent(); void full(); void refreshMedia();
    bool leave(); void remember(); void addMark(const Mark &m); void replay(); void press(QPointF at); void drag(QPointF at); void drop(QPointF at); bool where(QPointF at, int *page, QRectF *on) const; void words(int page, QPointF a, QPointF b, bool mark); void startText(QPointF at); void askSize(); void exportAs(); void loadFields(); void placeFields(); void nextHit(int by); void updateTools(); void colorMenu();
    struct State { QList<Edit> edits; QList<Mark> marks; QList<PageRef> refs; }; struct Hit { int page; QRectF r; };
    QImage m_base, m_now; QList<Edit> m_edits; QList<Mark> m_marks; QList<State> m_undo; QJsonObject m_values; QList<QWidget *> m_fields; Mark m_draw; QRectF m_on; QPointF m_from; bool m_ready = false, m_drawing = false, m_asking = false, m_saving = false; int m_tool = Hand, m_size = 1, m_selPage = -1, m_hit = -1;
    QColor m_color{"#e5342b"}; QList<QRectF> m_sel; QString m_selText; QList<Hit> m_hits; bool m_selBusy = false; std::function<void()> m_selNext;
    QWidget *m_tools, *m_imgPill, *m_pdfPill, *m_findBar; QList<Tool *> m_picks; Tool *m_editBtn, *m_findBtn, *m_undoBtn, *m_colorBtn; QLineEdit *m_entry = nullptr, *m_findEdit; QLabel *m_findInfo; QPushButton *m_saveBtn; PdfView *m_thumbs;
    QPointer<Pane> m_pane; Entry m_cur; Entries m_many; int m_at = 0; Cancel m_cancel; QTimer m_wait; bool m_placed = false;
    QStackedWidget *m_stack; ImageView *m_image; QPlainTextEdit *m_text; PdfView *m_pdf; Player *m_player; QLabel *m_name, *m_info, *m_time; QWidget *m_bar, *m_ctrl; SeekBar *m_seek, *m_vol; void louder(int by); void setLoud(int v); void keepVolume(); Tool *m_play, *m_mute, *m_open, *m_fullBtn, *m_prev, *m_next;
};
