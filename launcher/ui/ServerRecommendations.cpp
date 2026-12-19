// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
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
                reasons.append(QObject::tr("Версия %1 указана в каталоге").arg(p.version));
            else if (version.match(entry.reportedVersion).hasMatch())
                reasons.append(QObject::tr("Сервер сообщает версию %1").arg(p.version));
            else
                continue;
        }
        Discover::PreferenceScore score;
        if (!p.modes.isEmpty()) {
            QStringList matchingModes;
            for (const auto& mode : p.modes) {
                if (entry.categories.contains(mode))
                    matchingModes.append(categoryName(mode));
            }
            score.add(p.modeWeight, matchingModes.isEmpty() ? 0 : 100);
            if (!matchingModes.isEmpty())
                reasons.append(QObject::tr("Подходящий режим: %1").arg(matchingModes.join(", ")));
            else if (entry.categories.isEmpty())
                reasons.append(QObject::tr("В каталоге нет данных о режиме"));
            else
                reasons.append(QObject::tr("В каталоге нет выбранных режимов"));
        }
        if (p.onlineBand != 0) {
            const int online = entry.online;
            const int band = online < 0 ? 0 : online < 100 ? 1 : online <= 1000 ? 2 : 3;
            score.add(p.sizeWeight, band == p.onlineBand ? 100 : 0);
            if (band == 0)
                reasons.append(QObject::tr("Онлайн в каталоге неизвестен"));
            else if (band == p.onlineBand)
                reasons.append(QObject::tr("Онлайн в каталоге подходит"));
            else if (band < p.onlineBand)
                reasons.append(QObject::tr("Онлайн в каталоге ниже предпочтительного"));
            else
                reasons.append(QObject::tr("Онлайн в каталоге выше предпочтительного"));
        }
        if (!p.theme.isEmpty()) {
            const bool matched = entry.sourceTags.contains(p.theme);
            score.add(p.themeWeight, matched ? 100 : 0);
            const auto name = themeName(p.theme);
            reasons.append(matched ? QObject::tr("Подходящая тематика: %1").arg(name)
                                   : QObject::tr("Тематика %1 не указана в каталоге").arg(name));
        }
        if (reasons.isEmpty())
            reasons.append(QObject::tr("Сервер Java из каталога MinecraftServe.rs"));
        Match match{entry, reasons.join(QStringLiteral(". ")) + QStringLiteral("."), score.normalized()};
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
