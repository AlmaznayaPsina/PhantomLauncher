// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomServerData.h"
#include <QCoreApplication>
#include <QHash>
#include <QObject>

#include <algorithm>
#include <sstream>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrlQuery>
#include <QVersionNumber>
#include <io/stream_reader.h>
#include <io/stream_writer.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_string.h>

namespace PhantomServers {
namespace {
constexpr int maxStateBytes = 8 * 1024 * 1024;

QString textField(const QJsonObject& object, const char* field, int limit)
{
    return object[field].toString().trimmed().left(limit);
}

QString iconField(const QString& icon)
{
    return icon.size() <= 65536 && icon.startsWith("data:image/png;base64,") ? icon : QString();
}

int metric(const QJsonValue& value)
{
    const int number = value.toInt(-1);
    return number >= 0 ? number : -1;
}

QStringList strings(const QJsonValue& value, int limit)
{
    QStringList result;
    for (const auto& item : value.toArray()) {
        const auto text = item.toString();
        if (result.size() >= limit)
            break;
        if (!text.isEmpty() && text.size() <= 48 && !result.contains(text))
            result.append(text);
    }
    return result;
}

bool releaseVersion(const QString& version)
{
    static const QRegularExpression release(QStringLiteral(R"(^(?:1\.\d{1,2}(?:\.\d{1,2})?|\d{2}\.\d{1,2}(?:\.\d{1,2})?)$)"));
    return release.match(version).hasMatch();
}

std::optional<Entry> readEntry(const QJsonObject& object)
{
    const auto address = parseAddress(object["address"].toString());
    if (!address)
        return std::nullopt;
    Entry entry;
    entry.address = address->text();
    entry.name = textField(object, "name", 120);
    if (entry.name.isEmpty())
        entry.name = entry.address;
    entry.description = textField(object, "description", 400);
    entry.details = textField(object, "details", 3000);
    entry.versions = strings(object["versions"], 64);
    const auto allowed = categoryIds();
    for (const auto& category : strings(object["categories"], 7)) {
        if (allowed.contains(category))
            entry.categories.append(category);
    }
    const auto legacyCategory = object["category"].toString();
    if (allowed.contains(legacyCategory) && !entry.categories.contains(legacyCategory))
        entry.categories.append(legacyCategory);
    const QUrl website(textField(object, "website", 2048), QUrl::StrictMode);
    if (website.isValid() && website.scheme() == "https" && !website.host().isEmpty() && website.userInfo().isEmpty())
        entry.website = website;
    entry.icon = iconField(object["icon"].toString());
    entry.online = metric(object["online"]);
    entry.maximum = metric(object["maximum"]);
    entry.popularity = metric(object["popularity"]);
    if (object["available"].isBool())
        entry.available = object["available"].toBool();
    if (object["requiresMods"].isBool())
        entry.requiresMods = object["requiresMods"].toBool();
    entry.favorite = object["favorite"].toBool();
    return entry;
}

QList<Entry> readEntries(const QJsonArray& array, int limit)
{
    QList<Entry> result;
    QSet<QString> seen;
    for (const auto& raw : array) {
        if (result.size() >= limit)
            break;
        if (auto entry = readEntry(raw.toObject())) {
            const auto key = parseAddress(entry->address)->key();
            if (seen.contains(key)) {
                if (entry->favorite) {
                    const auto previous = std::find_if(result.begin(), result.end(), [&key](const auto& item) {
                        return parseAddress(item.address)->key() == key;
                    });
                    previous->favorite = true;
                }
                continue;
            }
            seen.insert(key);
            result.append(std::move(*entry));
        }
    }
    return result;
}

std::string javaNbtString(const QString& text)
{
    // Java Edition's NBT strings use DataInput.readUTF, including surrogate pairs encoded as two units.
    std::string bytes;
    for (const auto character : text) {
        const auto value = character.unicode();
        if (value > 0 && value <= 0x7F) {
            bytes.push_back(char(value));
        } else if (value <= 0x7FF) {
            bytes.push_back(char(0xC0 | (value >> 6)));
            bytes.push_back(char(0x80 | (value & 0x3F)));
        } else {
            bytes.push_back(char(0xE0 | (value >> 12)));
            bytes.push_back(char(0x80 | ((value >> 6) & 0x3F)));
            bytes.push_back(char(0x80 | (value & 0x3F)));
        }
    }
    return bytes;
}

QJsonArray writeEntries(const QList<Entry>& entries)
{
    QJsonArray result;
    for (const auto& entry : entries) {
        // Live status, images and ranking belong to their provider and may have expired by the next session.
        QJsonObject object{ { "address", entry.address }, { "name", entry.name }, { "description", entry.description },
                            { "details", entry.details }, { "versions", QJsonArray::fromStringList(entry.versions) },
                            { "categories", QJsonArray::fromStringList(entry.categories) }, { "website", entry.website.toString() },
                            { "favorite", entry.favorite } };
        if (entry.requiresMods.has_value())
            object["requiresMods"] = *entry.requiresMods;
        result.append(object);
    }
    return result;
}
}  // namespace

QString Address::text() const
{
    const auto hostname = host.contains(':') ? '[' + host + ']' : host;
    return explicitPort ? hostname + ':' + QString::number(port) : hostname;
}

QString Address::key() const
{
    auto endpoint = *this;
    // An explicitly selected non-default port is a separate endpoint.
    endpoint.explicitPort = endpoint.port != 25565;
    return endpoint.text();
}

std::optional<Address> parseAddress(QString input)
{
    input = input.trimmed();
    if (input.isEmpty() || input.size() > 270)
        return std::nullopt;
    static const QRegularExpression forbidden(QStringLiteral(R"([\s/@%?#\\])"));
    if (input.contains(forbidden))
        return std::nullopt;
    QHostAddress literal;
    if (input.count(':') > 1 && !input.startsWith('[') && literal.setAddress(input))
        return Address{ literal.toString() };

    const QUrl url(QStringLiteral("minecraft://") + input, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || input.endsWith(':') || url.port() == 0)
        return std::nullopt;
    auto host = url.host();
    if (literal.setAddress(host)) {
        host = literal.toString();
    } else {
        static const QRegularExpression domain(QStringLiteral(R"(^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)*[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$)"));
        host = QString::fromLatin1(QUrl::toAce(host)).toLower();
        if (host.endsWith('.'))
            host.chop(1);
        if (host.size() > 253 || !domain.match(host).hasMatch())
            return std::nullopt;
    }
    return Address{ host, quint16(url.port(25565)), url.port() != -1 };
}

QStringList categoryIds()
{
    return { "survival", "minigames", "anarchy", "rpg", "skyblock", "vanilla", "modded" };
}

QString categoryName(const QString& id)
{
    const QStringList names{ QObject::tr("Выживание"), QObject::tr("Мини-игры"), QObject::tr("Анархия"),
                             QObject::tr("RPG"), QObject::tr("SkyBlock"), QObject::tr("Ваниль"), QObject::tr("С модами") };
    return names.value(categoryIds().indexOf(id), id);
}

QString themeName(const QString& id)
{
    static const QHash<QString, const char*> names{
        { "pvp", QT_TRANSLATE_NOOP("ServerThemes", "PvP") },
        { "towny", QT_TRANSLATE_NOOP("ServerThemes", "Towny") },
        { "economy", QT_TRANSLATE_NOOP("ServerThemes", "Economy") },
        { "parkour", QT_TRANSLATE_NOOP("ServerThemes", "Parkour") },
        { "factions", QT_TRANSLATE_NOOP("ServerThemes", "Factions") },
        { "creative", QT_TRANSLATE_NOOP("ServerThemes", "Creative") },
    };
    if (const auto name = names.value(id.toLower()))
        return QCoreApplication::translate("ServerThemes", name);
    return id;
}

std::optional<QList<Entry>> readCatalog(const QByteArray& data)
{
    if (data.size() > maxCatalogBytes)
        return std::nullopt;
    const auto object = QJsonDocument::fromJson(data).object();
    const auto entries = object["servers"];
    if (object["schema"].toInt(-1) != 1 || !entries.isArray())
        return std::nullopt;
    auto result = readEntries(entries.toArray(), maxEntries);
    if (result.isEmpty() && !entries.toArray().isEmpty())
        return std::nullopt;
    return result;
}

bool matchesVersion(const Entry& entry, const QString& version)
{
    return entry.versions.contains(version);
}

QUrl publicCatalogUrl(const QString& query, const QString& version, const QString& category, Order order, int page)
{
    QUrl url(QStringLiteral("https://minecraftserve.rs/api/servers"));
    QUrlQuery parameters;
    parameters.addQueryItem("edition", "java");
    parameters.addQueryItem("per", QString::number(publicPageSize));
    parameters.addQueryItem("page", QString::number(page));
    if (!query.trimmed().isEmpty())
        parameters.addQueryItem("q", QString::fromLatin1(QUrl::toPercentEncoding(query.trimmed())));
    if (!version.isEmpty())
        parameters.addQueryItem("version", QString::fromLatin1(QUrl::toPercentEncoding(version)));
    if (categoryIds().contains(category))
        parameters.addQueryItem("tag", category == "rpg" ? QStringLiteral("roleplay") : category);
    if (order != Order::Default)
        parameters.addQueryItem("sort", order == Order::Online ? "players" : "votes");
    url.setQuery(parameters);
    return url;
}

std::optional<PublicPage> readPublicPage(const QByteArray& payload, int page)
{
    if (payload.size() > maxCatalogBytes)
        return std::nullopt;
    const auto object = QJsonDocument::fromJson(payload).object();
    const auto servers = object["servers"];
    const int total = metric(object["total"]);
    const int pages = metric(object["pages"]);
    if (object.contains("error") || !servers.isArray() || total < 0 || pages < 0
        || object["page"].toInt(-1) != page || total < servers.toArray().size() || (total > 0 && pages == 0))
        return std::nullopt;
    PublicPage result{ {}, total, pages };
    QSet<QString> seen;
    for (const auto& item : servers.toArray()) {
        if (result.entries.size() >= publicPageSize)
            break;
        const auto row = item.toObject();
        const auto host = textField(row, "host", 253);
        const int port = row["port"].toInt(-1);
        if (row["edition"].toString() != "java" || host.isEmpty() || port < 1 || port > 65535)
            continue;
        const auto address = parseAddress(Address{host, quint16(port), port != 25565}.text());
        if (!address || seen.contains(address->key()))
            continue;
        auto tags = strings(row["tags"], 20);
        tags.replaceInStrings(QRegularExpression(QStringLiteral("^roleplay$")), QStringLiteral("rpg"));
        const auto categories = categoryIds();
        tags.removeIf([&categories](const QString& tag) { return !categories.contains(tag); });
        QJsonObject fields{
            { "address", address->text() }, { "name", row["name"] }, { "description", row["tagline"] },
            { "details", row["motd"] }, { "categories", QJsonArray::fromStringList(tags) }, { "website", row["url"] },
            { "online", row["players"].toObject()["online"] }, { "maximum", row["players"].toObject()["max"] },
            { "popularity", row["votes"].toObject()["month"] }, { "available", row["online"] },
        };
        // Keep the ping version separate from the versions confirmed compatible with Prism.
        auto entry = readEntry(fields);
        if (!entry)
            continue;
        entry->sourceTags = strings(row["tags"], 20);
        const auto reported = textField(row, "version", 140);
        static const QRegularExpression minecraftVersion(QStringLiteral(R"(\b(?:1|[2-9]\d)\.\d{1,2}(?:\.\d{1,2})?\b)"));
        if (minecraftVersion.match(reported).hasMatch())
            entry->reportedVersion = reported;
        const QUrl iconUrl(textField(row, "icon", 2048), QUrl::StrictMode);
        if (iconUrl.isValid() && iconUrl.scheme() == "https" && iconUrl.host() == "minecraftserve.rs"
            && iconUrl.port(443) == 443 && iconUrl.userInfo().isEmpty() && iconUrl.path().startsWith("/uploads/"))
            entry->remoteIcon = iconUrl;
        seen.insert(address->key());
        result.entries.append(std::move(*entry));
    }
    if (result.entries.isEmpty() && !servers.toArray().isEmpty())
        return std::nullopt;
    return result;
}

QString catalogCachePath(const QString& directory, const QUrl& url)
{
    const auto key = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex();
    return QDir(directory).filePath(QString::fromLatin1(key) + ".json");
}

bool cacheCatalog(const QString& directory, const QUrl& url, const QByteArray& payload)
{
    if (payload.size() > maxCatalogBytes || !QDir().mkpath(directory))
        return false;
    QSaveFile file(catalogCachePath(directory, url));
    if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit())
        return false;
    const auto keep = QFileInfo(catalogCachePath(directory, publicCatalogUrl())).fileName();
    const auto files = QDir(directory).entryInfoList({ "*.json" }, QDir::Files, QDir::Time);
    int retained = QFileInfo(file.fileName()).fileName() == keep ? 1 : 2;
    for (const auto& candidate : files) {
        if (candidate.fileName() == keep || candidate.absoluteFilePath() == file.fileName())
            continue;
        if (retained < 12)
            ++retained;
        else
            QFile::remove(candidate.absoluteFilePath());
    }
    return true;
}

bool canDirectConnect(const QString& version)
{
    if (!releaseVersion(version))
        return false;
    const auto number = QVersionNumber::fromString(version);
    return number.majorVersion() >= 26 || (number.majorVersion() == 1 && number.minorVersion() >= 7);
}

QList<Entry> filter(QList<Entry> entries, const QString& query, const QString& version, const QString& category, Order order)
{
    const auto name = query.trimmed();
    entries.removeIf([&](const Entry& entry) {
        return (!entry.name.contains(name, Qt::CaseInsensitive) && !entry.address.contains(name, Qt::CaseInsensitive))
               || (!version.isEmpty() && !matchesVersion(entry, version) && !entry.reportedVersion.startsWith(version))
               || (!category.isEmpty() && !entry.categories.contains(category));
    });
    if (order != Order::Default) {
        std::stable_sort(entries.begin(), entries.end(), [order](const Entry& a, const Entry& b) {
            return order == Order::Online ? a.online > b.online : a.popularity > b.popularity;
        });
    }
    return entries;
}

Entry withStatus(Entry entry, const QJsonObject& response)
{
    const auto players = response["players"].toObject();
    entry.online = metric(players["online"]);
    entry.maximum = metric(players["max"]);
    entry.available = true;
    entry.reportedVersion = textField(response["version"].toObject(), "name", 140);
    if (response.contains("modinfo") || response.contains("forgeData"))
        entry.requiresMods = true;
    const auto icon = iconField(response["favicon"].toString());
    if (!icon.isEmpty())
        entry.icon = icon;
    return entry;
}

std::optional<State> loadState(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxStateBytes)
        return std::nullopt;
    const auto object = QJsonDocument::fromJson(file.read(maxStateBytes + 1)).object();
    if (object["schema"].toInt(-1) != 1 || !object["custom"].isArray() || !object["favorites"].isArray() || !object["recent"].isArray())
        return std::nullopt;
    return State{ readEntries(object["custom"].toArray(), maxEntries), readEntries(object["favorites"].toArray(), maxEntries),
                  readEntries(object["recent"].toArray(), maxHistory), textField(object, "source", 4096) };
}

State migrateLegacy(const QJsonArray& entries)
{
    return State{ .custom = readEntries(entries, maxEntries), .favorites = {}, .recent = {}, .source = {} };
}

bool saveState(const QString& path, const State& state)
{
    QSaveFile file(path);
    const QJsonObject object{ { "schema", 1 }, { "custom", writeEntries(state.custom) }, { "favorites", writeEntries(state.favorites) },
                              { "recent", writeEntries(state.recent) }, { "source", state.source } };
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return bytes.size() <= maxStateBytes && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

SaveToGameResult addToGame(const QString& gameRoot, const Entry& server)
{
    const auto address = parseAddress(server.address);
    if (!address || !QDir().mkpath(gameRoot))
        return SaveToGameResult::WriteFailed;
    const auto path = QDir(gameRoot).filePath("servers.dat");
    QLockFile lock(path + ".phantom-lock");
    if (!lock.tryLock(0))
        return SaveToGameResult::WriteFailed;
    const QFileInfo original(path);
    if (original.isSymLink())
        return SaveToGameResult::Unreadable;

    QByteArray originalBytes;
    nbt::tag_compound root;
    std::string rootName;
    try {
        if (original.exists()) {
            constexpr int maxFileSize = 32 * 1024 * 1024;
            QFile input(path);
            if (!input.open(QIODevice::ReadOnly) || input.size() > maxFileSize)
                return SaveToGameResult::Unreadable;
            originalBytes = input.read(maxFileSize + 1);
            if (input.error() != QFileDevice::NoError || originalBytes.size() > maxFileSize)
                return SaveToGameResult::Unreadable;
            std::istringstream stream(originalBytes.toStdString());
            auto [name, existing] = nbt::io::read_compound(stream);
            if (!existing || stream.peek() != std::char_traits<char>::eof() || !existing->has_key("servers", nbt::tag_type::List))
                return SaveToGameResult::Unreadable;
            rootName = std::move(name);
            root = std::move(*existing);
        } else {
            root.insert("servers", nbt::tag_list());
        }

        auto& list = root.at("servers").as<nbt::tag_list>();
        for (const auto& value : list) {
            const auto& item = value.as<nbt::tag_compound>();
            if (!item.has_key("ip", nbt::tag_type::String))
                return SaveToGameResult::Unreadable;
            const auto stored = parseAddress(QString::fromStdString(item.at("ip").as<nbt::tag_string>().get()));
            if (stored && stored->key() == address->key())
                return SaveToGameResult::AlreadyPresent;
        }
        nbt::tag_compound item;
        item.insert("name", javaNbtString(server.name.left(120)));
        item.insert("ip", address->text().toUtf8().toStdString());
        list.push_back(std::move(item));

        std::ostringstream stream;
        nbt::io::write_tag(rootName, root, stream);
        const auto bytes = QByteArray::fromStdString(stream.str());
        QSaveFile output(path);
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size())
            return SaveToGameResult::WriteFailed;
        QFile check(path);
        if (QFileInfo(path).isSymLink() || (original.exists() ? !check.open(QIODevice::ReadOnly)
                                               || check.read(originalBytes.size() + 1) != originalBytes : check.exists()))
            return SaveToGameResult::WriteFailed;
        check.close();
        return output.commit() ? SaveToGameResult::Added : SaveToGameResult::WriteFailed;
    } catch (const std::exception&) {
        return SaveToGameResult::Unreadable;
    }
}

}  // namespace PhantomServers
