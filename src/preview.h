#pragma once
#include "dirmodel.h"
#include <QImage>
#include <QWidget>
class QLabel; class QPlainTextEdit; class QStackedWidget;
class Preview : public QWidget {
    Q_OBJECT
public:
    explicit Preview(QWidget *p = nullptr);
    void show(const Entry *e, int count, qint64 size);
    QString text() const;
    void applyPrefs();
    struct Result { QImage img; QString text, extra; };
    static Result make(const Entry &e, const Cancel &c, bool wanted = true); // laeuft im Hintergrund, auch fuer die Schnellvorschau
    bool hasImage() const { return !m_img.isNull(); }
protected:
    void resizeEvent(QResizeEvent *) override { place(); }
private:
    void place();
    QStackedWidget *m_stack; QLabel *m_image, *m_name = nullptr, *m_info = nullptr; QPlainTextEdit *m_text;
    QImage m_img; Entry m_cur; Cancel m_cancel;
};
