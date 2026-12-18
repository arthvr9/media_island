#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QTimer>
#include <QWidget>

class Mpris;

class Island : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(QSizeF pillSize READ pillSize WRITE setPillSize)

public:
    explicit Island(Mpris *mpris);

    QSizeF pillSize() const { return m_size; }
    void setPillSize(const QSizeF &size);

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    enum class Mode { Hidden, Compact, Expanded };

    void placeOn(QScreen *screen, bool animated);
    void playerChanged();
    void updateMode();
    void setMode(Mode mode);
    void loadArt(const QString &url);
    void setArt(const QPixmap &pixmap);

    QRectF pillRect() const;
    qreal expansion() const;
    void paintCompact(QPainter &p, const QRectF &r);
    void paintExpanded(QPainter &p, const QRectF &r);
    void paintArt(QPainter &p, const QRectF &box, qreal radius);
    void paintBars(QPainter &p, const QRectF &box);

    Mpris *m_mpris;
    QPropertyAnimation m_anim;
    QPropertyAnimation m_snap;
    QScreen *m_screen = nullptr;
    QPoint m_pressGlobal;
    QPoint m_dragOffset;
    bool m_pressed = false;
    bool m_dragging = false;
    QSizeF m_size;
    Mode m_mode = Mode::Hidden;
    bool m_hovered = false;
    QTimer m_peek;
    QTimer m_collapse;
    QTimer m_frame;
    QElapsedTimer m_clock;
    QNetworkAccessManager m_net;
    QString m_artUrl;
    QString m_title;
    QPixmap m_art;
    QColor m_accent = Qt::white;
};
