#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

struct Track
{
    QString title;
    QString artist;
    QString artUrl;
    qint64 length = 0;
};

class Mpris : public QObject
{
    Q_OBJECT

public:
    explicit Mpris(QObject *parent = nullptr);

    const Track &track() const { return m_track; }
    bool isPlaying() const { return m_status == QLatin1String("Playing"); }
    bool isActive() const;
    qint64 position() const;
    double volume() const { return m_volume; }
    bool hasVolume() const { return m_volume >= 0; }

    void playPause() { send(QStringLiteral("PlayPause")); }
    void next() { send(QStringLiteral("Next")); }
    void previous() { send(QStringLiteral("Previous")); }
    void seekTo(qint64 position);
    void setVolume(double volume);

signals:
    void changed();

private slots:
    void onPropertiesChanged(const QString &, const QVariantMap &, const QStringList &) { m_debounce.start(); }
    void onSeeked(qlonglong) { m_debounce.start(); }

private:
    void refresh();
    void send(const QString &method);
    QString pickPlayer() const;

    QString m_service;
    QString m_status;
    Track m_track;
    qint64 m_position = 0;
    double m_volume = -1;
    QElapsedTimer m_clock;
    QTimer m_debounce;
};
