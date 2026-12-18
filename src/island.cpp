#include "island.h"
#include "mpris.h"

#include <QApplication>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>

#include <algorithm>
#include <cmath>

namespace {

const QSizeF kCompact(200, 36);
const QSizeF kExpanded(400, 172);
constexpr int kMargin = 24;
constexpr int kArtSize = 128;

QString formatTime(qint64 us)
{
    const qint64 s = std::max<qint64>(us, 0) / 1000000;
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QPainterPath triangle(qreal x, qreal cy, qreal w, qreal h)
{
    QPainterPath path;
    path.moveTo(x, cy - h / 2);
    path.lineTo(x + w, cy);
    path.lineTo(x, cy + h / 2);
    path.closeSubpath();
    return path;
}

QRectF controlRect(const QRectF &pill, int index)
{
    const QPointF c(pill.center().x() + (index - 1) * 64, pill.bottom() - 32);
    return QRectF(c.x() - 18, c.y() - 18, 36, 36);
}

QPainterPath controlIcon(int index, const QPointF &c, bool playing)
{
    QPainterPath path;
    if (index == 1 && playing) {
        path.addRoundedRect(QRectF(c.x() - 8, c.y() - 10, 6, 20), 2, 2);
        path.addRoundedRect(QRectF(c.x() + 2, c.y() - 10, 6, 20), 2, 2);
    } else if (index == 1) {
        path.addPath(triangle(c.x() - 7, c.y(), 17, 20));
    } else {
        const qreal dir = index == 0 ? -1 : 1;
        path.addPath(triangle(c.x() - 11 * dir, c.y(), 11 * dir, 14));
        path.addPath(triangle(c.x(), c.y(), 11 * dir, 14));
    }
    return path;
}

QColor accentOf(const QPixmap &pixmap)
{
    const QColor avg = pixmap.toImage()
                           .scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                           .pixelColor(0, 0);
    return QColor::fromHsv(avg.hsvHue(), avg.hsvSaturation(), std::max(avg.value(), 210));
}

}

Island::Island(Mpris *mpris)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                           | Qt::X11BypassWindowManagerHint | Qt::WindowDoesNotAcceptFocus)
    , m_mpris(mpris)
    , m_anim(this, "pillSize")
    , m_snap(this, "pos")
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    resize(int(kExpanded.width()) + kMargin * 2, int(kExpanded.height()) + kMargin);

    QEasingCurve snapCurve(QEasingCurve::OutBack);
    snapCurve.setOvershoot(0.8);
    m_snap.setEasingCurve(snapCurve);
    m_snap.setDuration(350);

    const QString saved = QSettings().value(QStringLiteral("screen")).toString();
    QScreen *initial = QGuiApplication::primaryScreen();
    for (QScreen *s : QGuiApplication::screens()) {
        if (s->name() == saved)
            initial = s;
    }
    placeOn(initial, false);

    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *s) {
        if (s == m_screen)
            placeOn(QGuiApplication::primaryScreen(), false);
    });

    connect(&m_anim, &QPropertyAnimation::finished, this, [this] {
        if (m_mode == Mode::Hidden)
            hide();
    });

    m_peek.setSingleShot(true);
    connect(&m_peek, &QTimer::timeout, this, &Island::updateMode);

    m_collapse.setSingleShot(true);
    m_collapse.setInterval(250);
    connect(&m_collapse, &QTimer::timeout, this, &Island::updateMode);

    m_frame.setInterval(33);
    connect(&m_frame, &QTimer::timeout, this, [this] { update(); });
    m_clock.start();

    connect(mpris, &Mpris::changed, this, &Island::playerChanged);
    playerChanged();
}

void Island::placeOn(QScreen *screen, bool animated)
{
    m_screen = screen;
    const QRect area = screen->availableGeometry();
    const QPoint target(area.center().x() - width() / 2, area.top() + 8);

    m_snap.stop();
    if (!animated) {
        move(target);
        return;
    }
    m_snap.setStartValue(pos());
    m_snap.setEndValue(target);
    m_snap.start();
}

void Island::setPillSize(const QSizeF &size)
{
    m_size = size;
    const QRect r = pillRect().toAlignedRect();
    setMask(r.isEmpty() ? QRegion(width() / 2, 0, 1, 1) : QRegion(r));
    update();
}

void Island::playerChanged()
{
    const Track &track = m_mpris->track();

    if (track.artUrl != m_artUrl)
        loadArt(track.artUrl);

    if (!track.title.isEmpty() && track.title != m_title)
        m_peek.start(3500);
    m_title = track.title;

    if (m_mpris->isPlaying())
        m_frame.start();
    else
        m_frame.stop();

    updateMode();
    update();
}

void Island::updateMode()
{
    if (!m_mpris->isActive())
        setMode(Mode::Hidden);
    else if (m_hovered || m_peek.isActive())
        setMode(Mode::Expanded);
    else
        setMode(Mode::Compact);
}

void Island::setMode(Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;

    QEasingCurve curve(QEasingCurve::OutBack);
    curve.setOvershoot(1.2);
    QSizeF target = kCompact;
    int duration = 380;

    if (mode == Mode::Expanded) {
        target = kExpanded;
        duration = 480;
    } else if (mode == Mode::Hidden) {
        target = QSizeF(0, 0);
        curve = QEasingCurve(QEasingCurve::InBack);
        duration = 300;
    }

    m_anim.stop();
    m_anim.setDuration(duration);
    m_anim.setEasingCurve(curve);
    m_anim.setEndValue(target);
    m_anim.start();
    show();
}

void Island::loadArt(const QString &url)
{
    m_artUrl = url;
    setArt({});

    const QUrl u(url);
    if (u.isLocalFile()) {
        setArt(QPixmap(u.toLocalFile()));
    } else if (u.scheme().startsWith(QLatin1String("http"))) {
        QNetworkReply *reply = m_net.get(QNetworkRequest(u));
        connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
            reply->deleteLater();
            if (url != m_artUrl)
                return;
            QPixmap pixmap;
            pixmap.loadFromData(reply->readAll());
            setArt(pixmap);
        });
    }
}

void Island::setArt(const QPixmap &pixmap)
{
    if (pixmap.isNull()) {
        m_art = {};
        m_accent = Qt::white;
    } else {
        const QPixmap scaled = pixmap.scaled(kArtSize, kArtSize, Qt::KeepAspectRatioByExpanding,
                                             Qt::SmoothTransformation);
        m_art = scaled.copy((scaled.width() - kArtSize) / 2, (scaled.height() - kArtSize) / 2,
                            kArtSize, kArtSize);
        m_accent = accentOf(m_art);
    }
    update();
}

QRectF Island::pillRect() const
{
    return QRectF((width() - m_size.width()) / 2, 0, m_size.width(), m_size.height());
}

qreal Island::expansion() const
{
    const qreal t = (m_size.height() - kCompact.height()) / (kExpanded.height() - kCompact.height());
    return std::clamp(t, 0.0, 1.0);
}

void Island::enterEvent(QEnterEvent *)
{
    m_hovered = true;
    updateMode();
}

void Island::leaveEvent(QEvent *)
{
    m_hovered = false;
    m_collapse.start();
}

void Island::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;

    m_pressed = true;
    m_dragging = false;
    m_pressGlobal = event->globalPosition().toPoint();
    m_dragOffset = m_pressGlobal - pos();
    m_snap.stop();
}

void Island::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_pressed)
        return;

    const QPoint global = event->globalPosition().toPoint();
    if (!m_dragging && (global - m_pressGlobal).manhattanLength() < QApplication::startDragDistance())
        return;

    m_dragging = true;
    move(global - m_dragOffset);
}

void Island::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_pressed)
        return;
    m_pressed = false;

    if (m_dragging) {
        QScreen *target = QGuiApplication::screenAt(event->globalPosition().toPoint());
        if (target)
            QSettings().setValue(QStringLiteral("screen"), target->name());
        placeOn(target ? target : m_screen, true);
        return;
    }

    if (m_mode != Mode::Expanded)
        return;

    const QRectF r = pillRect();
    const QPointF pos = event->position();

    if (controlRect(r, 0).contains(pos))
        m_mpris->previous();
    else if (controlRect(r, 1).contains(pos))
        m_mpris->playPause();
    else if (controlRect(r, 2).contains(pos))
        m_mpris->next();
}

void Island::paintEvent(QPaintEvent *)
{
    const QRectF r = pillRect();
    if (r.isEmpty())
        return;

    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    const qreal radius = std::min(r.height() / 2, 34.0);
    QPainterPath shape;
    shape.addRoundedRect(r, radius, radius);
    p.fillPath(shape, Qt::black);
    p.setClipPath(shape);
    p.setPen(Qt::NoPen);

    const qreal presence = std::min(1.0, r.width() / kCompact.width());
    const qreal t = expansion();

    if (t < 0.5) {
        p.setOpacity(presence * (1 - t * 2));
        paintCompact(p, r);
    } else {
        p.setOpacity(t * 2 - 1);
        paintExpanded(p, r);
    }
}

void Island::paintCompact(QPainter &p, const QRectF &r)
{
    paintArt(p, QRectF(r.left() + 7, r.top() + 6, 24, 24), 7);
    paintBars(p, QRectF(r.right() - 36, r.top() + 10, 22, 16));
}

void Island::paintExpanded(QPainter &p, const QRectF &r)
{
    const Track &track = m_mpris->track();
    const qreal pad = 20;

    const QRectF art(r.left() + pad, r.top() + pad, 60, 60);
    paintArt(p, art, 12);
    paintBars(p, QRectF(r.right() - pad - 22, art.top() + 8, 22, 18));

    const qreal textLeft = art.right() + 14;
    const qreal textWidth = r.right() - pad - 36 - textLeft;

    QFont font = this->font();
    font.setPixelSize(15);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(QRectF(textLeft, art.top() + 8, textWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(font).elidedText(track.title, Qt::ElideRight, int(textWidth)));

    font.setPixelSize(13);
    font.setWeight(QFont::Normal);
    p.setFont(font);
    p.setPen(QColor(150, 150, 150));
    p.drawText(QRectF(textLeft, art.top() + 32, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(font).elidedText(track.artist, Qt::ElideRight, int(textWidth)));

    const qint64 pos = m_mpris->position();
    const qint64 len = track.length;
    const qreal barY = art.bottom() + 20;

    font.setPixelSize(11);
    p.setFont(font);
    p.drawText(QRectF(r.left() + pad, barY - 8, 40, 16), Qt::AlignLeft | Qt::AlignVCenter,
               formatTime(pos));
    if (len > 0)
        p.drawText(QRectF(r.right() - pad - 40, barY - 8, 40, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QLatin1Char('-') + formatTime(len - pos));

    const QRectF bar(r.left() + pad + 44, barY - 2, r.width() - 2 * pad - 88, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 60));
    p.drawRoundedRect(bar, 2, 2);
    if (len > 0) {
        QRectF done = bar;
        done.setWidth(bar.width() * std::clamp(double(pos) / len, 0.0, 1.0));
        p.setBrush(Qt::white);
        p.drawRoundedRect(done, 2, 2);
    }

    p.setBrush(Qt::white);
    for (int i = 0; i < 3; ++i)
        p.drawPath(controlIcon(i, controlRect(r, i).center(), m_mpris->isPlaying()));
}

void Island::paintArt(QPainter &p, const QRectF &box, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(box, radius, radius);

    if (m_art.isNull()) {
        p.fillPath(path, QColor(45, 45, 45));
        return;
    }

    p.save();
    p.setClipPath(path, Qt::IntersectClip);
    p.drawPixmap(box, m_art, m_art.rect());
    p.restore();
}

void Island::paintBars(QPainter &p, const QRectF &box)
{
    constexpr int count = 4;
    const qreal w = box.width() / (count * 2 - 1);
    const qreal t = m_clock.elapsed() / 1000.0;

    p.setPen(Qt::NoPen);
    p.setBrush(m_accent);

    for (int i = 0; i < count; ++i) {
        qreal level = 0.2;
        if (m_mpris->isPlaying())
            level = 0.25 + 0.75 * std::abs(std::sin(t * (4.0 + i * 1.3) + i * 1.7)
                                           * std::cos(t * (1.5 + i * 0.4)));
        const qreal h = std::max(w, box.height() * level);
        p.drawRoundedRect(QRectF(box.left() + i * 2 * w, box.center().y() - h / 2, w, h), w / 2, w / 2);
    }
}
