// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#pragma once

namespace Discover {
inline constexpr int primaryWeight = 20;
inline constexpr int secondaryWeight = 15;
inline constexpr int detailWeight = 8;

// Evidence values are percentages, including negative values for contradictions.
class PreferenceScore {
public:
    void add(int weight, int evidence)
    {
        m_weight += weight;
        m_points += weight * evidence;
    }
    bool positive() const { return m_points > 0; }
    int normalized() const { return m_weight ? m_points * 100 / m_weight : 0; }

private:
    int m_weight = 0;
    int m_points = 0;
};
}
