#include "mpris.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDBusVariant>

#include <algorithm>

namespace {

const QString kPrefix = QStringLiteral("org.mpris.MediaPlayer2.");
const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");

QDBusConnection bus()
{
    return QDBusConnection::sessionBus();
}

QDBusMessage callProps(const QString &service, const QString &method, const QVariantList &args)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kPath, kProps, method);
    msg.setArguments(args);
    return bus().call(msg, QDBus::Block, 300);
}

}

Mpris::Mpris(QObject *parent)
    : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(50);
    connect(&m_debounce, &QTimer::timeout, this, &Mpris::refresh);

    auto *watcher = new QDBusServiceWatcher(kPrefix + QLatin1Char('*'), bus(),
                                            QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, &m_debounce, qOverload<>(&QTimer::start));

    bus().connect(QString(), kPath, kProps, QStringLiteral("PropertiesChanged"),
                  this, SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    bus().connect(QString(), kPath, kPlayer, QStringLiteral("Seeked"),
                  this, SLOT(onSeeked(qlonglong)));

    refresh();
}

bool Mpris::isActive() const
{
    return !m_track.title.isEmpty() && m_status != QLatin1String("Stopped");
}

qint64 Mpris::position() const
{
    qint64 pos = m_position;
    if (isPlaying())
        pos += m_clock.nsecsElapsed() / 1000;
    return m_track.length > 0 ? std::min(pos, m_track.length) : pos;
}

void Mpris::refresh()
{
    m_service = pickPlayer();
    m_track = {};
    m_status.clear();
    m_position = 0;
    m_volume = -1;

    if (!m_service.isEmpty()) {
        const QDBusMessage reply = callProps(m_service, QStringLiteral("GetAll"), {kPlayer});
        const auto props = qdbus_cast<QVariantMap>(reply.arguments().value(0));
        const auto meta = qdbus_cast<QVariantMap>(props.value(QStringLiteral("Metadata")));

        m_track.title = meta.value(QStringLiteral("xesam:title")).toString();
        m_track.artist = meta.value(QStringLiteral("xesam:artist")).toStringList().join(QStringLiteral(", "));
        m_track.artUrl = meta.value(QStringLiteral("mpris:artUrl")).toString();
        m_track.length = meta.value(QStringLiteral("mpris:length")).toLongLong();
        m_status = props.value(QStringLiteral("PlaybackStatus")).toString();
        m_position = props.value(QStringLiteral("Position")).toLongLong();

        const QVariant volume = props.value(QStringLiteral("Volume"));
        if (volume.isValid())
            m_volume = volume.toDouble();
    }

    m_clock.restart();
    emit changed();
}

void Mpris::send(const QString &method)
{
    if (!m_service.isEmpty())
        bus().send(QDBusMessage::createMethodCall(m_service, kPath, kPlayer, method));
}

void Mpris::seekTo(qint64 position)
{
    if (m_service.isEmpty())
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(m_service, kPath, kPlayer, QStringLiteral("Seek"));
    msg << qlonglong(position - this->position());
    bus().send(msg);

    m_position = position;
    m_clock.restart();
    emit changed();
}

void Mpris::setVolume(double volume)
{
    if (m_service.isEmpty() || !hasVolume())
        return;

    m_volume = std::clamp(volume, 0.0, 1.0);

    QDBusMessage msg = QDBusMessage::createMethodCall(m_service, kPath, kProps, QStringLiteral("Set"));
    msg << kPlayer << QStringLiteral("Volume") << QVariant::fromValue(QDBusVariant(m_volume));
    bus().send(msg);

    emit changed();
}

QString Mpris::pickPlayer() const
{
    QString current;
    QString fallback;

    const QStringList names = bus().interface()->registeredServiceNames().value();
    for (const QString &name : names) {
        if (!name.startsWith(kPrefix))
            continue;

        const QDBusMessage reply = callProps(name, QStringLiteral("Get"), {kPlayer, QStringLiteral("PlaybackStatus")});
        const QString status = reply.arguments().value(0).value<QDBusVariant>().variant().toString();
        if (status == QLatin1String("Playing"))
            return name;

        if (name == m_service)
            current = name;
        else if (fallback.isEmpty())
            fallback = name;
    }

    return current.isEmpty() ? fallback : current;
}
