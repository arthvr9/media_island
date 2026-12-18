#include "island.h"
#include "mpris.h"
#include "x11.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QScreen>
#include <QSettings>

#include <algorithm>
#include <cmath>

namespace {

const QSizeF kCompact(200, 36);
const QSizeF kExpanded(400, 172);
const QSizeF kArtwork(320, 372);
constexpr int kMargin = 100;
constexpr int kGap = 8;
constexpr qreal kPad = 20;
constexpr int kArtSize = 512;
constexpr int kThumbSize = 128;
constexpr qreal kRippleMs = 650;
const QString kScreenKey = QStringLiteral("screen");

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

QRectF progressRect(const QRectF &pill)
{
    return QRectF(pill.left() + kPad + 44, pill.top() + 98, pill.width() - 2 * kPad - 88, 4);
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

QPainterPath speakerIcon(const QPointF &c)
{
    QPainterPath path;
    path.addRect(QRectF(c.x() - 6, c.y() - 3, 4, 6));
    path.moveTo(c.x() - 2, c.y() - 3);
    path.lineTo(c.x() + 4, c.y() - 7);
    path.lineTo(c.x() + 4, c.y() + 7);
    path.lineTo(c.x() - 2, c.y() + 3);
    path.closeSubpath();
    return path;
}

QColor accentOf(const QPixmap &pixmap)
{
    const QColor avg = pixmap.toImage()
                           .scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                           .pixelColor(0, 0);
    return QColor::fromHsv(avg.hsvHue(), avg.hsvSaturation(), std::max(avg.value(), 210));
}

QScreen *savedScreen()
{
    const QString name = QSettings().value(kScreenKey).toString();
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == name)
            return screen;
    }
    return QGuiApplication::primaryScreen();
}

}

Island::Island(Mpris *mpris)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                           | Qt::X11BypassWindowManagerHint | Qt::WindowDoesNotAcceptFocus)
    , m_mpris(mpris)
    , m_screen(savedScreen())
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    resize(int(std::max(kExpanded.width(), kArtwork.width())) + kMargin * 2,
           int(std::max(kExpanded.height(), kArtwork.height())) + kMargin * 2);
    for (Spring &button : m_buttons)
        button.reset(1);

    m_frame.setTimerType(Qt::PreciseTimer);
    m_frame.setInterval(16);
    connect(&m_frame, &QTimer::timeout, this, &Island::tick);
    m_frameClock.start();
    m_clock.start();
    m_marqueeClock.start();

    m_peek.setSingleShot(true);
    connect(&m_peek, &QTimer::timeout, this, &Island::updateMode);

    m_collapse.setSingleShot(true);
    m_collapse.setInterval(250);
    connect(&m_collapse, &QTimer::timeout, this, &Island::updateMode);

    m_volumeHud.setSingleShot(true);
    connect(&m_volumeHud, &QTimer::timeout, this, &Island::wake);

    m_scan.setInterval(500);
    connect(&m_scan, &QTimer::timeout, this, &Island::scanDesktop);
    m_scan.start();
    scanDesktop();
    updateMask(true);
    x11::markAsDock(winId());

    const QPoint anchor = anchorFor(m_screen);
    m_x.reset(anchor.x());
    m_y.reset(anchor.y());
    move(anchor);

    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        if (screen == m_screen) {
            m_screen = QGuiApplication::primaryScreen();
            glideTo(anchorFor(m_screen), 0.5, 0.8);
        }
    });

    connect(mpris, &Mpris::changed, this, &Island::playerChanged);
    playerChanged();
}

void Island::tick()
{
    const qreal dt = std::min(m_frameClock.restart() / 1000.0, 0.05);
    for (Spring *spring : {&m_width, &m_height, &m_x, &m_y, &m_press, &m_artMorph})
        spring->step(dt);
    for (Spring &button : m_buttons)
        button.step(dt);

    const QPointF windowPos(m_x.value(), m_y.value());
    move(windowPos.toPoint());

    BlobForces forces;
    forces.rest = pillRect();
    forces.velocity = QPointF(m_x.velocity(), m_y.velocity());
    forces.growth = QSizeF(m_width.velocity(), m_height.velocity());
    forces.grab = m_grab;
    forces.poke = m_grab;
    if (m_dragging)
        forces.pull = m_cursor - (windowPos + m_grab);
    else
        forces.pokeDepth = 7 * m_press.value();
    const QRect before = m_mask.boundingRect();
    if (m_blob.step(dt, forces)) {
        m_shape = m_blob.path();
        updateMask();
    } else if (!m_press.isSettled()) {
        updateMask();
    }

    const qint64 now = m_clock.elapsed();
    m_ripples.removeIf([now](const Ripple &ripple) { return now - ripple.born > kRippleMs; });
    repaint((before | m_mask.boundingRect()).adjusted(-2, -2, 2, 2));

    const bool buttonsSettled = std::all_of(m_buttons.begin(), m_buttons.end(),
                                            [](const Spring &s) { return s.isSettled(); });
    const bool settled = m_width.isSettled() && m_height.isSettled() && m_x.isSettled() && m_y.isSettled()
                         && m_press.isSettled() && m_artMorph.isSettled() && buttonsSettled
                         && m_blob.isSettled() && m_ripples.isEmpty();
    m_frame.setInterval(settled ? 33 : 16);
    if (!settled)
        return;

    if (m_mode == Mode::Hidden) {
        hide();
        m_frame.stop();
    } else if (!m_dragging && m_mode == Mode::Compact && !m_mpris->isPlaying()) {
        m_frame.stop();
    }
}

void Island::updateMask(bool force)
{
    QRegion region;
    if (!pillRect().isEmpty())
        region = QRegion(pressTransform().map(m_shape).toFillPolygon().toPolygon(), Qt::WindingFill);

    if (region == m_mask && !force)
        return;
    m_mask = region;

    x11::setInputShape(winId(), region);
    if (m_composited)
        clearMask();
    else
        setMask(region.isEmpty() ? QRegion(width() / 2, kMargin, 1, 1) : region);
}

void Island::wake()
{
    if (!m_frame.isActive()) {
        m_frameClock.restart();
        m_frame.start();
    }
}

void Island::scanDesktop()
{
    const bool composited = x11::hasCompositor();
    if (composited != m_composited) {
        m_composited = composited;
        updateMask(true);
        update();
    }

    const QList<x11::Client> clients = x11::visibleClients();
    const QPoint center = m_screen->geometry().center();

    m_docks.clear();
    bool fullscreen = false;
    for (const x11::Client &client : clients) {
        if (client.dock)
            m_docks.append(client.rect);
        else if (client.rect.contains(center))
            fullscreen = client.fullscreen;
    }

    if (!m_pressed) {
        const QPoint anchor = anchorFor(m_screen);
        if (anchor != QPoint(qRound(m_x.target()), qRound(m_y.target())))
            glideTo(anchor, 0.5, 0.8);
    }

    if (fullscreen != m_fullscreen) {
        m_fullscreen = fullscreen;
        updateMode();
    }
}

void Island::playerChanged()
{
    const Track &track = m_mpris->track();

    if (track.artUrl != m_artUrl)
        loadArt(track.artUrl);

    if (!track.title.isEmpty() && track.title != m_title) {
        m_peek.start(3500);
        m_marqueeClock.restart();
    }
    m_title = track.title;

    updateMode();
    wake();
}

void Island::updateMode()
{
    const bool open = m_hovered || m_peek.isActive();
    if (!open)
        m_artOpen = false;

    if (!m_mpris->isActive() || m_fullscreen)
        setMode(Mode::Hidden);
    else if (open && m_artOpen)
        setMode(Mode::Artwork);
    else if (open)
        setMode(Mode::Expanded);
    else
        setMode(Mode::Compact);
}

void Island::setMode(Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;

    QSizeF size = kCompact;
    qreal response = 0.42;
    qreal damping = 0.72;

    if (mode == Mode::Expanded) {
        size = kExpanded;
        response = 0.5;
        damping = 0.68;
        m_marqueeClock.restart();
    } else if (mode == Mode::Artwork) {
        size = kArtwork;
        response = 0.55;
        damping = 0.7;
    } else if (mode == Mode::Hidden) {
        size = QSizeF(0, 0);
        response = 0.3;
        damping = 1.0;
    }

    m_width.setTarget(size.width(), response, damping);
    m_height.setTarget(size.height(), response * 1.15, damping);
    m_artMorph.setTarget(mode == Mode::Artwork ? 1 : 0, 0.5, 0.72);

    if (mode != Mode::Hidden && !isVisible()) {
        show();
        x11::markAsDock(winId());
    }
    wake();
}

void Island::glideTo(const QPoint &target, qreal response, qreal dampingRatio)
{
    m_x.setTarget(target.x(), response, dampingRatio);
    m_y.setTarget(target.y(), response, dampingRatio);
    wake();
}

QPoint Island::anchorFor(QScreen *screen) const
{
    const QRect area = screen->geometry();
    QRect band(area.center().x() - int(kExpanded.width()) / 2, area.top() + kGap,
               int(kExpanded.width()), int(kExpanded.height()));

    for (const QRect &dock : m_docks) {
        if (dock.intersects(band))
            band.moveTop(std::max(band.top(), dock.bottom() + 1 + kGap));
    }
    return {area.center().x() - width() / 2, band.top() - kMargin};
}

int Island::buttonAt(const QPointF &pos) const
{
    if (m_mode != Mode::Expanded)
        return -1;

    const QRectF r = pillRect();
    for (int i = 0; i < 3; ++i) {
        if (controlRect(r, i).contains(pos))
            return i;
    }
    return -1;
}

void Island::releaseButton()
{
    if (m_activeButton >= 0)
        m_buttons[m_activeButton].setTarget(1, 0.45, 0.3);
    m_activeButton = -1;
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
        m_thumb = {};
        m_accent = Qt::white;
    } else {
        const int side = std::min({pixmap.width(), pixmap.height(), kArtSize});
        const QPixmap scaled = pixmap.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        m_art = scaled.copy((scaled.width() - side) / 2, (scaled.height() - side) / 2, side, side);
        m_thumb = m_art.scaled(kThumbSize, kThumbSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_accent = accentOf(m_thumb);
    }
    update();
}

QRectF Island::pillRect() const
{
    const qreal w = std::max(0.0, m_width.value());
    const qreal h = std::max(0.0, m_height.value());
    return QRectF((width() - w) / 2, kMargin, w, h);
}

QRectF Island::artRect(const QRectF &r) const
{
    const qreal a = m_artMorph.value();
    const QRectF small(r.left() + kPad, r.top() + kPad, 60, 60);
    const QRectF large(r.center().x() - 140, r.top() + kPad, 280, 280);
    return QRectF(small.topLeft() + (large.topLeft() - small.topLeft()) * a,
                  small.size() + (large.size() - small.size()) * a);
}

QTransform Island::pressTransform() const
{
    const QPointF c = pillRect().center();
    const qreal s = 1 - 0.035 * m_press.value();
    return QTransform::fromTranslate(c.x(), c.y()).scale(s, s).translate(-c.x(), -c.y());
}

qreal Island::expansion() const
{
    const qreal t = (m_height.value() - kCompact.height()) / (kExpanded.height() - kCompact.height());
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
    m_cursor = event->globalPosition();
    m_grab = event->position();
    m_dragOffset = event->globalPosition() - QPointF(m_x.value(), m_y.value());

    m_press.setTarget(1, 0.15, 0.7);
    m_ripples.append({m_grab, m_clock.elapsed()});

    m_activeButton = buttonAt(m_grab);
    if (m_activeButton >= 0)
        m_buttons[m_activeButton].setTarget(0.78, 0.12, 0.8);
    wake();
}

void Island::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_pressed)
        return;

    m_cursor = event->globalPosition();
    if (!m_dragging && (m_cursor.toPoint() - m_pressGlobal).manhattanLength() < QApplication::startDragDistance())
        return;

    if (!m_dragging) {
        m_dragging = true;
        m_press.setTarget(0, 0.4, 0.35);
        releaseButton();
    }
    glideTo((m_cursor - m_dragOffset).toPoint(), 0.32, 0.8);
}

void Island::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_pressed)
        return;
    m_pressed = false;
    m_press.setTarget(0, 0.45, 0.3);
    releaseButton();
    wake();

    if (!m_dragging) {
        click(event->position());
        return;
    }
    m_dragging = false;

    const QPoint global = event->globalPosition().toPoint();
    const QPoint thrown = global + (QPointF(m_x.velocity(), m_y.velocity()) * 0.2).toPoint();

    QScreen *target = QGuiApplication::screenAt(thrown);
    if (!target)
        target = QGuiApplication::screenAt(global);
    if (target) {
        m_screen = target;
        QSettings().setValue(kScreenKey, target->name());
    }
    glideTo(anchorFor(m_screen), 0.55, 0.7);
}

void Island::wheelEvent(QWheelEvent *event)
{
    if (!m_mpris->hasVolume())
        return;

    m_mpris->setVolume(m_mpris->volume() + event->angleDelta().y() / 120.0 * 0.05);
    m_volumeHud.start(1500);
    wake();
}

void Island::click(const QPointF &pos)
{
    if (m_mode == Mode::Artwork) {
        m_artOpen = false;
        updateMode();
        return;
    }
    if (m_mode != Mode::Expanded)
        return;

    const QRectF r = pillRect();
    if (artRect(r).contains(pos)) {
        m_artOpen = true;
        updateMode();
        return;
    }

    const QRectF bar = progressRect(r);

    if (bar.adjusted(-4, -10, 4, 10).contains(pos)) {
        const qreal fraction = std::clamp((pos.x() - bar.left()) / bar.width(), 0.0, 1.0);
        if (m_volumeHud.isActive()) {
            m_mpris->setVolume(fraction);
            m_volumeHud.start(1500);
        } else if (m_mpris->track().length > 0) {
            m_mpris->seekTo(qint64(fraction * m_mpris->track().length));
        }
        return;
    }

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
    p.setTransform(pressTransform());

    p.fillPath(m_shape, Qt::black);
    p.setClipPath(m_shape);
    p.setPen(Qt::NoPen);
    paintRipples(p);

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
    const qreal morph = std::clamp(m_artMorph.value(), 0.0, 1.0);
    const qreal opacity = p.opacity();

    const QRectF art = artRect(r);
    paintArt(p, art, 12 + 6 * morph);

    QFont title = font();
    title.setPixelSize(15);
    title.setWeight(QFont::DemiBold);
    QFont subtitle = font();
    subtitle.setPixelSize(13);

    p.setOpacity(opacity * std::clamp(1 - morph * 2, 0.0, 1.0));
    if (p.opacity() > 0) {
        const qreal top = r.top() + kPad;
        paintBars(p, QRectF(r.right() - kPad - 22, top + 8, 22, 18));

        const qreal textLeft = r.left() + kPad + 74;
        const qreal textWidth = r.right() - kPad - 36 - textLeft;

        p.setFont(title);
        p.setPen(Qt::white);
        paintMarquee(p, QRectF(textLeft, top + 8, textWidth, 20), track.title);

        p.setFont(subtitle);
        p.setPen(QColor(150, 150, 150));
        paintMarquee(p, QRectF(textLeft, top + 32, textWidth, 18), track.artist);

        QFont small = font();
        small.setPixelSize(11);
        p.setFont(small);
        paintProgress(p, r);
        paintControls(p, r);
    }

    p.setOpacity(opacity * std::clamp(morph * 2 - 1, 0.0, 1.0));
    if (p.opacity() > 0) {
        const qreal textWidth = r.width() - 2 * kPad;

        p.setFont(title);
        p.setPen(Qt::white);
        paintMarquee(p, QRectF(r.left() + kPad, art.bottom() + 14, textWidth, 20), track.title, Qt::AlignHCenter);

        p.setFont(subtitle);
        p.setPen(QColor(150, 150, 150));
        paintMarquee(p, QRectF(r.left() + kPad, art.bottom() + 36, textWidth, 18), track.artist, Qt::AlignHCenter);
    }
}

void Island::paintControls(QPainter &p, const QRectF &r)
{
    p.setPen(Qt::NoPen);

    for (int i = 0; i < 3; ++i) {
        const QPointF c = controlRect(r, i).center();
        const qreal scale = m_buttons[i].value();

        const qreal glow = std::clamp((1 - scale) / 0.22, 0.0, 1.0);
        if (glow > 0) {
            p.setBrush(QColor(255, 255, 255, int(38 * glow)));
            p.drawEllipse(c, 22 * scale, 22 * scale);
        }

        const QTransform t = QTransform::fromTranslate(c.x(), c.y()).scale(scale, scale).translate(-c.x(), -c.y());
        p.setBrush(Qt::white);
        p.drawPath(t.map(controlIcon(i, c, m_mpris->isPlaying())));
    }
}

void Island::paintRipples(QPainter &p)
{
    const qint64 now = m_clock.elapsed();

    for (const Ripple &ripple : m_ripples) {
        const qreal t = std::clamp((now - ripple.born) / kRippleMs, 0.0, 1.0);
        const qreal radius = 10 + (1 - std::pow(1 - t, 3)) * 160;
        const int alpha = int(60 * (1 - t));

        QRadialGradient gradient(ripple.center, radius);
        gradient.setColorAt(0, Qt::transparent);
        gradient.setColorAt(0.7, QColor(255, 255, 255, alpha / 5));
        gradient.setColorAt(0.93, QColor(255, 255, 255, alpha));
        gradient.setColorAt(1, Qt::transparent);

        p.setBrush(gradient);
        p.drawEllipse(ripple.center, radius, radius);
    }
}

void Island::paintProgress(QPainter &p, const QRectF &r)
{
    const QRectF bar = progressRect(r);
    const QRectF left(r.left() + kPad, bar.center().y() - 8, 40, 16);
    const QRectF right(r.right() - kPad - 40, bar.center().y() - 8, 40, 16);

    QColor fillColor = Qt::white;
    qreal fill = 0;

    if (m_volumeHud.isActive()) {
        fill = m_mpris->volume();
        fillColor = m_accent;
        p.fillPath(speakerIcon(QPointF(left.left() + 8, left.center().y())), p.pen().color());
        p.drawText(right, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1%").arg(qRound(fill * 100)));
    } else {
        const qint64 pos = m_mpris->position();
        const qint64 len = m_mpris->track().length;
        p.drawText(left, Qt::AlignLeft | Qt::AlignVCenter, formatTime(pos));
        if (len > 0) {
            fill = double(pos) / len;
            p.drawText(right, Qt::AlignRight | Qt::AlignVCenter, QLatin1Char('-') + formatTime(len - pos));
        }
    }

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 60));
    p.drawRoundedRect(bar, 2, 2);

    QRectF done = bar;
    done.setWidth(bar.width() * std::clamp(fill, 0.0, 1.0));
    p.setBrush(fillColor);
    p.drawRoundedRect(done, 2, 2);
}

void Island::paintMarquee(QPainter &p, const QRectF &box, const QString &text, Qt::Alignment align)
{
    const qreal textWidth = QFontMetricsF(p.font()).horizontalAdvance(text);
    if (textWidth <= box.width()) {
        p.drawText(box, align | Qt::AlignVCenter, text);
        return;
    }

    constexpr qreal gap = 40;
    constexpr qreal speed = 30;
    constexpr qreal pause = 2.0;
    const qreal loop = textWidth + gap;
    const qreal t = std::fmod(m_marqueeClock.elapsed() / 1000.0, pause + loop / speed);
    const qreal offset = std::max(0.0, t - pause) * speed;

    p.save();
    p.setClipRect(box, Qt::IntersectClip);
    for (qreal x : {box.left() - offset, box.left() - offset + loop})
        p.drawText(QRectF(x, box.top(), textWidth + 1, box.height()), Qt::AlignLeft | Qt::AlignVCenter, text);
    p.restore();
}

void Island::paintArt(QPainter &p, const QRectF &box, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(box, radius, radius);

    if (m_art.isNull()) {
        p.fillPath(path, QColor(45, 45, 45));
        return;
    }

    const QPixmap &pixmap = box.width() > kThumbSize ? m_art : m_thumb;
    p.save();
    p.setClipPath(path, Qt::IntersectClip);
    p.drawPixmap(box, pixmap, pixmap.rect());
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
