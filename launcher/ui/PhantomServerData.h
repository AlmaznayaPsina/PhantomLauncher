// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#pragma once

#include <optional>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QUrl>

namespace PhantomServers {

struct Address {
    QString host;
    quint16 port = 25565;
    bool explicitPort = false;

    QString text() const;
    QString key() const;
};

std::optional<Address> parseAddress(QString input);

struct Entry {
    QString address;
    QString name;
    QString description;
    QString details;
    QStringList versions;
    QStringList categories;
    QStringList sourceTags;
    QUrl website;
    QUrl remoteIcon;
    QString icon;
    QString reportedVersion;
    int online = -1;
    int maximum = -1;
    int popularity = -1;
    std::optional<bool> available;
    std::optional<bool> requiresMods;
    bool favorite = false;
};

struct State {
    QList<Entry> custom;
    QList<Entry> favorites;
    QList<Entry> recent;
    QString source;
};

enum class Order { Default, Online, Popularity };
struct PublicPage {
    QList<Entry> entries;
    int total = 0;
    int pages = 0;
    bool stale = false;
    qint64 fetchedAt = 0;
};
inline constexpr int publicPageSize = 24;
QUrl publicCatalogUrl(const QString& query = {}, const QString& version = {}, const QString& category = {},
                      Order order = Order::Default, int page = 1);
std::optional<PublicPage> readPublicPage(const QByteArray& payload, int page);
QString catalogCachePath(const QString& directory, const QUrl& url);
bool cacheCatalog(const QString& directory, const QUrl& url, const QByteArray& payload);
inline constexpr int maxEntries = 250;
inline constexpr int maxCatalogBytes = 2 * 1024 * 1024;
inline constexpr int maxHistory = 30;

QStringList categoryIds();
QString categoryName(const QString& id);
QString themeName(const QString& id);
std::optional<QList<Entry>> readCatalog(const QByteArray& data);
QList<Entry> filter(QList<Entry> entries, const QString& query, const QString& version, const QString& category, Order order);
bool matchesVersion(const Entry& entry, const QString& version);
bool canDirectConnect(const QString& version);
Entry withStatus(Entry entry, const QJsonObject& response);
std::optional<State> loadState(const QString& path);
State migrateLegacy(const QJsonArray& entries);
bool saveState(const QString& path, const State& state);

enum class SaveToGameResult { Added, AlreadyPresent, Unreadable, WriteFailed };
SaveToGameResult addToGame(const QString& gameRoot, const Entry& server);

}  // namespace PhantomServers
