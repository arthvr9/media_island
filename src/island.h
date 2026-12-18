#pragma once

#include "spring.h"

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

class Mpris;

class Island : public QWidget
{
    Q_OBJECT

public:
    explicit Island(Mpris *mpris);

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    enum class Mode { Hidden, Compact, Expanded };

    void tick();
    void wake();
    void scanDesktop();
    void playerChanged();
    void updateMode();
    void setMode(Mode mode);
    void glideTo(const QPoint &target, qreal response, qreal dampingRatio);
    QPoint anchorFor(QScreen *screen) const;
    void click(const QPointF &pos);
    void loadArt(const QString &url);
    void setArt(const QPixmap &pixmap);

    QRectF pillRect() const;
    qreal expansion() const;
    void paintCompact(QPainter &p, const QRectF &r);
    void paintExpanded(QPainter &p, const QRectF &r);
    void paintProgress(QPainter &p, const QRectF &r);
    void paintArt(QPainter &p, const QRectF &box, qreal radius);
    void paintBars(QPainter &p, const QRectF &box);
    void paintMarquee(QPainter &p, const QRectF &box, const QString &text);

    Mpris *m_mpris;
    Mode m_mode = Mode::Hidden;

    Spring m_width;
    Spring m_height;
    Spring m_x;
    Spring m_y;
    QTimer m_frame;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_clock;
    QElapsedTimer m_marqueeClock;
    QRect m_maskRect;

    QTimer m_peek;
    QTimer m_collapse;
    QTimer m_volumeHud;
    QTimer m_scan;
    bool m_hovered = false;

    QScreen *m_screen = nullptr;
    QList<QRect> m_docks;
    bool m_fullscreen = false;

    QPoint m_pressGlobal;
    QPointF m_dragOffset;
    bool m_pressed = false;
    bool m_dragging = false;

    QNetworkAccessManager m_net;
    QString m_artUrl;
    QString m_title;
    QPixmap m_art;
    QColor m_accent = Qt::white;
};
