// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#include "ServerRecommendations.h"
#include "PreferenceScore.h"

#include <algorithm>
#include <utility>
#include <QObject>
#include <QRegularExpression>
#include <QHash>

namespace PhantomServers {
QList<QUrl> recommendationPages(const Preferences& p)
{
    QList<QUrl> urls;
    // Broad selections use an unfiltered sample so later choices are represented too.
    if (p.modes.isEmpty() || p.modes.size() > 3)
        return { publicCatalogUrl({}, p.version) };
    for (const auto& mode : p.modes)
        urls.append(publicCatalogUrl({}, p.version, mode));
    return urls;
}

QList<Match> recommend(const QList<Entry>& entries, const Preferences& p)
{
    QList<Match> matches;
    QHash<QString, qsizetype> positions;
    const QRegularExpression version(QStringLiteral(R"((?<![\d.])%1(?![\d.]))").arg(QRegularExpression::escape(p.version)));
    for (const auto& entry : entries) {
        const auto address = parseAddress(entry.address);
        if (!address)
            continue;
        QStringList reasons;
        if (!p.version.isEmpty()) {
            if (matchesVersion(entry, p.version))
                reasons.append(QObject::tr("Версия указана в каталоге"));
            else if (version.match(entry.reportedVersion).hasMatch())
                reasons.append(QObject::tr("Версия %1 в ответе сервера").arg(p.version));
            else
                continue;
        }
        Discover::PreferenceScore score;
        bool active = false;
        bool matched = false;
        auto preference = [&](bool requested, bool hit, int weight, const QString& reason) {
            if (!requested)
                return;
            active = true;
            score.add(weight, hit ? 100 : 0);
            if (hit) {
                matched = true;
                reasons.append(reason);
            }
        };
        QStringList modes;
        for (const auto& mode : p.modes) {
            if (entry.categories.contains(mode))
                modes.append(mode);
        }
        preference(!p.modes.isEmpty(), !modes.isEmpty(), p.modeWeight, QObject::tr("Режим: %1").arg(modes.join(", ")));
        const int n = entry.online;
        const int band = n < 0 ? 0 : n < 50 ? 1 : n < 200 ? 2 : n <= 1000 ? 3 : 4;
        preference(p.onlineBand != 0, band == p.onlineBand, p.sizeWeight, QObject::tr("Подходящий онлайн: %1").arg(n));
        preference(p.community != 0, n >= 0 && (p.community == 1 ? n < 50 : n >= 200), p.sizeWeight,
                   QObject::tr("Размер по текущему онлайну: %1").arg(n));
        preference(!p.theme.isEmpty(), entry.sourceTags.contains(p.theme), p.themeWeight, QObject::tr("Тема: %1").arg(p.theme));
        if (active && !matched)
            continue;
        if (reasons.isEmpty())
            reasons.append(QObject::tr("Сервер Java из каталога MinecraftServe.rs"));
        Match match{entry, reasons.join(" · "), score.normalized()};
        const auto key = address->key();
        const auto previous = positions.constFind(key);
        if (previous == positions.cend()) {
            positions.insert(key, matches.size());
            matches.append(std::move(match));
        } else if (match.score > matches[*previous].score) {
            matches[*previous] = std::move(match);
        }
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Match& a, const Match& b) { return a.score > b.score; });
    return matches;
}
}
