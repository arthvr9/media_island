#include "blob.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr qreal kMaxRadius = 34;
constexpr qreal kStiffness = 500;
constexpr qreal kDamping = 15;
constexpr qreal kInertia = 1.5;
constexpr qreal kMaxPull = 90;
constexpr qreal kMaxOffset = 95;

qreal length(const QPointF &p)
{
    return std::hypot(p.x(), p.y());
}

QPointF limit(const QPointF &p, qreal max)
{
    const qreal len = length(p);
    return len > max ? p * (max / len) : p;
}

qreal falloff(const QPointF &d, qreal sigma)
{
    return std::exp(-QPointF::dotProduct(d, d) / (2 * sigma * sigma));
}

QPointF outlinePoint(const QRectF &r, qreal radius, qreal s)
{
    constexpr qreal quarter = std::numbers::pi / 2;
    const qreal straightW = r.width() - 2 * radius;
    const qreal straightH = r.height() - 2 * radius;
    const qreal arc = quarter * radius;
    const qreal hw = straightW / 2;
    const qreal cx = r.center().x();

    auto corner = [&](qreal x, qreal y, qreal start, qreal t) {
        const qreal angle = start + t * quarter;
        return QPointF(x + std::cos(angle) * radius, y + std::sin(angle) * radius);
    };

    qreal d = s * (2 * straightW + 2 * straightH + 4 * arc);

    if (d < hw)
        return {cx + d, r.top()};
    d -= hw;
    if (d < arc)
        return corner(cx + hw, r.top() + radius, -quarter, d / arc);
    d -= arc;
    if (d < straightH)
        return {r.right(), r.top() + radius + d};
    d -= straightH;
    if (d < arc)
        return corner(cx + hw, r.bottom() - radius, 0, d / arc);
    d -= arc;
    if (d < straightW)
        return {cx + hw - d, r.bottom()};
    d -= straightW;
    if (d < arc)
        return corner(cx - hw, r.bottom() - radius, quarter, d / arc);
    d -= arc;
    if (d < straightH)
        return {r.left(), r.bottom() - radius - d};
    d -= straightH;
    if (d < arc)
        return corner(cx - hw, r.top() + radius, 2 * quarter, d / arc);
    d -= arc;
    return {cx - hw + d, r.top()};
}

}

bool Blob::step(qreal dt, const BlobForces &f)
{
    const bool still = f.velocity.isNull() && f.growth.isNull() && f.pull.isNull() && f.pokeDepth == 0;
    if (dt <= 0 || (m_settled && still && f.rest == m_rest))
        return false;

    m_rest = f.rest;
    const QRectF &r = f.rest;
    const qreal radius = std::min({r.width() / 2, r.height() / 2, kMaxRadius});
    const QPointF center = r.center();

    const qreal pullLength = length(f.pull);
    const QPointF pull = pullLength > 0 ? f.pull * (kMaxPull * std::tanh(pullLength / kMaxPull) / pullLength)
                                        : QPointF();

    const int substeps = std::max(1, int(std::ceil(dt * 240)));
    const qreal h = dt / substeps;

    m_settled = true;
    for (int i = 0; i < kCount; ++i) {
        Point &pt = m_points[i];
        pt.rest = outlinePoint(r, radius, qreal(i) / kCount);

        const qreal u = r.width() > 0 ? (pt.rest.x() - center.x()) / (r.width() / 2) : 0;
        const qreal v = r.height() > 0 ? (pt.rest.y() - center.y()) / (r.height() / 2) : 0;
        const QPointF carrier = f.velocity + QPointF(u * f.growth.width() / 2, (v + 1) * f.growth.height() / 2);
        const QPointF accel = limit((carrier - pt.carrier) / dt, 30000);
        pt.carrier = carrier;

        QPointF target = pull * falloff(pt.rest - f.grab, 70);
        const QPointF toPoke = f.poke - pt.rest;
        const qreal pokeDistance = length(toPoke);
        if (f.pokeDepth != 0 && pokeDistance > 0)
            target += toPoke / pokeDistance * f.pokeDepth * falloff(toPoke, 60);

        for (int s = 0; s < substeps; ++s) {
            const QPointF force = kStiffness * (target - pt.offset) - kDamping * pt.velocity - kInertia * accel;
            pt.velocity += force * h;
            pt.offset = limit(pt.offset + pt.velocity * h, kMaxOffset);
        }

        if (length(pt.offset) > 0.05 || length(pt.velocity) > 1)
            m_settled = false;
    }
    return true;
}

QPainterPath Blob::path() const
{
    if (m_settled) {
        const qreal radius = std::min({m_rest.width() / 2, m_rest.height() / 2, kMaxRadius});
        QPainterPath path;
        path.addRoundedRect(m_rest, radius, radius);
        return path;
    }

    auto at = [this](int i) {
        const Point &p = m_points[(i + kCount) % kCount];
        return p.rest + p.offset;
    };

    QPainterPath path;
    path.moveTo(at(0));
    for (int i = 0; i < kCount; ++i) {
        const QPointF p0 = at(i - 1);
        const QPointF p1 = at(i);
        const QPointF p2 = at(i + 1);
        const QPointF p3 = at(i + 2);
        path.cubicTo(p1 + (p2 - p0) / 6, p2 - (p3 - p1) / 6, p2);
    }
    path.closeSubpath();
    return path;
}
