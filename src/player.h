#pragma once
#include <QImage>
#include <QTransform>
#include <QWidget>
#include <atomic>
// Spielt Video und Ton mit libmpv ab. Die Bibliothek wird erst beim ersten Abspielen geladen und ist kein Muss.
class Player : public QWidget {
    Q_OBJECT
public:
    explicit Player(QWidget *p = nullptr);
    ~Player() override;
    static bool available();
    bool play(const QString &path, bool paused, bool muted);
    void stop();
    void setPaused(bool on); bool paused() const { return m_paused; }
    void setMuted(bool on); bool muted() const { return m_muted; }
    void setVolume(int percent); int volume() const { return m_vol; } // 0 bis 100, bleibt auch zwischen zwei Dateien
    void seek(double seconds); void skip(double by) { seek(m_pos + by); }
    double position() const { return m_pos; } double duration() const { return m_len; }
    bool hasFrame() const { return !m_frame.isNull(); } QImage frame() const { return m_turn ? m_frame.transformed(QTransform().rotate(m_turn)) : m_frame; }
    QImage cover; // bei Musik statt eines Videobilds
signals:
    void changed(); void sized(QSize video); void failed();
protected:
    void paintEvent(QPaintEvent *) override; void resizeEvent(QResizeEvent *) override; void mousePressEvent(QMouseEvent *e) override;
private:
    void events(); void render();
    void *m_mpv = nullptr, *m_ctx = nullptr; QImage m_frame; QSize m_video; int m_turn = 0; QByteArray m_curve; void curve(const QByteArray &c); QSize upright() const { return m_turn % 180 ? m_video.transposed() : m_video; } double m_pos = 0, m_len = 0; int m_vol = 100; bool m_paused = false, m_muted = false, m_end = false;
    std::atomic<bool> m_evt{false}, m_draw{false};
};
class SeekBar : public QWidget {
    Q_OBJECT
public:
    explicit SeekBar(QWidget *p = nullptr);
    void setValue(double v) { if (!m_drag && v != m_v) { m_v = v; update(); } }
    QSize sizeHint() const override { return {200, 26}; }
signals:
    void moved(double value);
protected:
    void paintEvent(QPaintEvent *) override; void mousePressEvent(QMouseEvent *e) override; void mouseMoveEvent(QMouseEvent *e) override; void mouseReleaseEvent(QMouseEvent *) override { m_drag = false; update(); }
private:
    void at(double x); double m_v = 0; bool m_drag = false;
};
