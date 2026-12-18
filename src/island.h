#pragma once

#include "blob.h"
#include "spring.h"

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

#include <array>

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
    enum class Mode { Hidden, Compact, Expanded, Artwork };

    struct Ripple
    {
        QPointF center;
        qint64 born;
    };

    void tick();
    void wake();
    void updateMask(bool force = false);
    void scanDesktop();
    void playerChanged();
    void updateMode();
    void setMode(Mode mode);
    void glideTo(const QPoint &target, qreal response, qreal dampingRatio);
    QPoint anchorFor(QScreen *screen) const;
    int buttonAt(const QPointF &pos) const;
    void releaseButton();
    void click(const QPointF &pos);
    void loadArt(const QString &url);
    void setArt(const QPixmap &pixmap);

    QRectF pillRect() const;
    QRectF artRect(const QRectF &r) const;
    QTransform pressTransform() const;
    qreal expansion() const;
    void paintRipples(QPainter &p);
    void paintCompact(QPainter &p, const QRectF &r);
    void paintExpanded(QPainter &p, const QRectF &r);
    void paintControls(QPainter &p, const QRectF &r);
    void paintProgress(QPainter &p, const QRectF &r);
    void paintArt(QPainter &p, const QRectF &box, qreal radius);
    void paintBars(QPainter &p, const QRectF &box);
    void paintMarquee(QPainter &p, const QRectF &box, const QString &text, Qt::Alignment align = Qt::AlignLeft);

    Mpris *m_mpris;
    Mode m_mode = Mode::Hidden;

    Spring m_width;
    Spring m_height;
    Spring m_x;
    Spring m_y;
    Spring m_press;
    Spring m_artMorph;
    std::array<Spring, 3> m_buttons;
    Blob m_blob;
    QPainterPath m_shape;
    QList<Ripple> m_ripples;

    QTimer m_frame;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_clock;
    QElapsedTimer m_marqueeClock;
    QRegion m_mask;

    QTimer m_peek;
    QTimer m_collapse;
    QTimer m_volumeHud;
    QTimer m_scan;
    bool m_hovered = false;
    bool m_artOpen = false;

    QScreen *m_screen = nullptr;
    QList<QRect> m_docks;
    bool m_fullscreen = false;
    bool m_composited = false;

    QPoint m_pressGlobal;
    QPointF m_dragOffset;
    QPointF m_grab;
    QPointF m_cursor;
    int m_activeButton = -1;
    bool m_pressed = false;
    bool m_dragging = false;

    QNetworkAccessManager m_net;
    QString m_artUrl;
    QString m_title;
    QPixmap m_art;
    QPixmap m_thumb;
    QColor m_accent = Qt::white;
};
