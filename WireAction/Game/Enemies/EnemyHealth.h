#pragma once
#include <algorithm>
#include <cmath>

class EnemyHealth
{
public:
    static constexpr float Maximum = 200.f;
    float GetCurrent() const { return m_current; }
    bool IsDefeated() const { return m_current <= 0; }
    void Reset() { m_current = Maximum; }
    float ApplyDamage(float damage)
    {
        if (!std::isfinite(damage) || damage <= 0 || IsDefeated()) return 0;
        const float applied = (std::min)(m_current, damage);
        m_current -= applied;
        return applied;
    }
private:
    float m_current = Maximum;
};
