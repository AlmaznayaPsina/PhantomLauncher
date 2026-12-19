// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#pragma once

#include "PhantomServerData.h"
#include "PreferenceScore.h"

namespace PhantomServers {
struct Preferences {
    QStringList modes;
    QString theme;
    QString version;
    int onlineBand = 0;
    int community = 0;
    int modeWeight = Discover::primaryWeight;
    int sizeWeight = Discover::secondaryWeight;
    int themeWeight = Discover::detailWeight;
};

struct Match {
    Entry entry;
    QString reason;
    int score;
};

QList<QUrl> recommendationPages(const Preferences& preferences);
QList<Match> recommend(const QList<Entry>& entries, const Preferences& preferences);
}
