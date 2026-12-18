#pragma once

#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <array>

struct BlobForces
{
    QRectF rest;
    QPointF velocity;
    QSizeF growth;
    QPointF grab;
    QPointF pull;
    QPointF poke;
    qreal pokeDepth = 0;
};

class Blob
{
public:
    bool step(qreal dt, const BlobForces &forces);
    QPainterPath path() const;
    bool isSettled() const { return m_settled; }

private:
    struct Point
    {
        QPointF rest;
        QPointF offset;
        QPointF velocity;
        QPointF carrier;
    };

    static constexpr int kCount = 96;
    std::array<Point, kCount> m_points;
    QRectF m_rest;
    bool m_settled = true;
};
