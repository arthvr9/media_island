#pragma once

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <numbers>

class Spring
{
public:
    qreal value() const { return m_value; }
    qreal velocity() const { return m_velocity; }
    qreal target() const { return m_target; }
    bool isSettled() const { return m_value == m_target && m_velocity == 0; }

    void reset(qreal value)
    {
        m_value = m_target = value;
        m_velocity = 0;
    }

    void setTarget(qreal target, qreal response, qreal dampingRatio)
    {
        const qreal omega = 2 * std::numbers::pi / response;
        m_target = target;
        m_stiffness = omega * omega;
        m_damping = 2 * dampingRatio * omega;
    }

    void step(qreal dt)
    {
        constexpr qreal maxStep = 1.0 / 240;
        for (; dt > 0 && !isSettled(); dt -= maxStep) {
            const qreal h = std::min(dt, maxStep);
            const qreal force = -m_stiffness * (m_value - m_target) - m_damping * m_velocity;
            m_velocity += force * h;
            m_value += m_velocity * h;

            if (std::abs(m_value - m_target) < 0.05 && std::abs(m_velocity) < 1)
                reset(m_target);
        }
    }

private:
    qreal m_value = 0;
    qreal m_velocity = 0;
    qreal m_target = 0;
    qreal m_stiffness = 0;
    qreal m_damping = 0;
};
