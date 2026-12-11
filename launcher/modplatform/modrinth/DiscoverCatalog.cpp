// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#include "DiscoverCatalog.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimer>
#include <algorithm>

#include "Application.h"
#include "modplatform/modrinth/ModrinthAPI.h"
#include "net/ApiRequest.h"

namespace Discover {
namespace {

MetaEntryPtr entryFor(const QUrl& url)
{
    const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
    return APPLICATION->metacache()->resolveEntry("general", "discover/" + key + ".json");
}

QByteArray readEntry(const MetaEntryPtr& entry)
{
    QFile file(entry->getFullPath());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024)
        return {};
    return file.readAll();
}

bool usableFile(const ModPlatform::IndexedVersion& file)
{
    const QUrl url(file.downloadUrl);
    const auto hash = QByteArray::fromHex(file.hash.toLatin1());
    const qsizetype size = file.hashType == "sha512" ? 64 : file.hashType == "sha1" ? 20 : 0;
    return url.scheme() == "https" && url.host() == "cdn.modrinth.com" && url.userInfo().isEmpty() &&
           !file.fileId.toString().isEmpty() && file.fileName.endsWith(".mrpack", Qt::CaseInsensitive) &&
           size > 0 && hash.size() == size && file.hash.size() == size * 2;
}

const QRegularExpression packHash(QStringLiteral(R"(\A(?:[a-fA-F0-9]{128}|[a-fA-F0-9]{40})\z)"));
const QRegularExpression modPath(QStringLiteral(R"(\Amods/[^/\\]+\.jar\z)"), QRegularExpression::CaseInsensitiveOption);

MetaEntryPtr compositionEntry(const QString& hash)
{
    return APPLICATION->metacache()->resolveEntry("general", "discover/composition-v1-" + hash.toLower() + ".json");
}

std::optional<PackComposition> cachedComposition(const QString& hash)
{
    if (!packHash.match(hash).hasMatch())
        return {};
    return loadComposition(compositionEntry(hash)->getFullPath());
}

struct AuthorRule {
    const char* labels;
    const char* values;
    const char* id;
};

const AuthorRule authorRules[] = {
    { "genre|жанр", "vanilla\\+|vanilla plus", "vanilla-plus" },
    { "genre|жанр", "rpg|рпг", "rpg" },
    { "genre|жанр", "survival|выживание", "survival" },
    { "genre|жанр", "hardcore|хардкор", "hardcore" },
    { "genre|жанр", "horror|хоррор|ужасы", "horror" },
    { "experience|игровой опыт", "story-driven|сюжет|сюжетная игра", "story" },
    { "experience|игровой опыт", "sandbox|free play|свободная игра|песочница", "sandbox" },
    { "experience|игровой опыт", "character progression|развитие персонажа", "character-progression" },
    { "difficulty|сложность", "relaxed|easy|спокойная|лёгкая|легкая", "easy" },
    { "difficulty|сложность", "medium|normal|средняя|обычная", "medium" },
    { "difficulty|сложность", "hard|challenging|высокая|сложная", "challenging" },
    { "progression|прогрессия", "end goal|конечная цель", "end-goal" },
    { "progression|прогрессия", "full story|полный сюжет", "full-story" },
    { "progression|прогрессия", "quest chapters|главы квестов", "quest-chapters" },
    { "progression|прогрессия", "skills|навыки", "skills" },
    { "progression|прогрессия", "open-ended|свободная", "open-progression" },
    { "world|world type|мир|тип мира", "open world|открытый(?: мир)?", "open-world" },
    { "world|world type|мир|тип мира", "custom map|авторская карта", "custom-map" },
    { "world|world type|мир|тип мира", "custom world generation|новая генерация", "worldgen" },
    { "world|world type|мир|тип мира", "dungeons|подземелья", "dungeons" },
    { "world|world type|мир|тип мира", "skyblock", "skyblock" },
    { "theme|atmosphere|атмосфера|тематика", "medieval|средневековье", "medieval" },
    { "theme|atmosphere|атмосфера|тематика", "fantasy|фэнтези", "fantasy" },
    { "theme|atmosphere|атмосфера|тематика", "post[ -]apocalyptic|постапокалипсис", "post-apocalyptic" },
    { "theme|atmosphere|атмосфера|тематика", "modern|современность", "modern" },
    { "mechanics|механики", "bosses|боссы", "bosses" },
    { "mechanics|механики", "overhauled combat|новый бой", "new-combat" },
    { "mechanics|механики", "realistic survival|реалистичное выживание", "realistic-survival" },
    { "mechanics|механики", "automation|автоматизация", "automation" },
    { "mechanics|механики", "building|строительство", "building" },
    { "grind|гринд", "minimal|low|минимальный", "low-grind" },
    { "grind|гринд", "moderate|умеренный", "moderate-grind" },
    { "grind|гринд", "long progression|долгая прогрессия", "long-grind" },
    { "quest language|quest translation|язык квестов|перевод квестов", "russian|русский", "ru-quests" },
    { "quest language|quest translation|язык квестов|перевод квестов", "english|английский", "en-quests" },
};

void applyAuthorEvidence(Recommendation& output, const QString& body)
{
    static const auto linePattern = QRegularExpression(QStringLiteral(R"(^(?:[-+*]\s+)?([^:]{2,36}):\s*(.{1,140})$)"));
    static const auto durationPattern = QRegularExpression(QStringLiteral(R"(^(\d{1,3})(?:\s*[-–]\s*(\d{1,3}))?\s*(?:h|hours?|ч|час(?:а|ов)?)$)"));
    static const auto memoryPattern = QRegularExpression(QStringLiteral(R"(^(?:\d{1,2}(?:[.,]\d)?)(?:\s*[-–]\s*\d{1,2}(?:[.,]\d)?)?\s*(?:gib|gb|гиб|гб)(?:\s*(?:ram|озу))?$)"));
    static const QRegularExpression allocation(QStringLiteral(
        R"(^(?:for optimal performance,\s*)?please allocate (?:a minimum of )?(\d{1,2}\s*(?:gib|gb)(?:\s+to\s+\d{1,2}\s*(?:gib|gb))?) of ram to your minecraft instance[.]?$)"));
    static const QRegularExpression chapters(QStringLiteral(
        R"(^(?:[-+]\s+)?(?:over\s+)?\d+ quests across (?:multiple|\d+) chapters\b)"));
    static const QRegularExpression storylines(QStringLiteral(
        R"(^(?:guide yourself through the mods with interactive quests[.]\s+)?explore (?:two|\d+) major storylines:)"));

    QHash<QString, QString> evidence;
    QHash<QString, QString> exclusive;
    QSet<QString> conflicts;
    QString memory;
    QString memoryAmount;
    bool memoryConflict = false;
    bool inCode = false;
    const auto lines = (output.project.description.left(2048) + '\n' + body.left(48 * 1024)).split('\n');
    for (auto line : lines) {
        line = line.trimmed();
        if (line.startsWith("```") || line.startsWith("~~~")) {
            inCode = !inCode;
            continue;
        }
        if (inCode || line.startsWith('>') || line.startsWith('<'))
            continue;
        const QString quote = line.left(180);
        line.replace("**", "").replace("__", "");
        const auto plain = line.toLower();
        if (chapters.match(plain).hasMatch())
            evidence.insert("quest-chapters", quote);
        if (storylines.match(plain).hasMatch())
            evidence.insert("story", quote);
        const auto parts = linePattern.match(plain);
        if (!parts.hasMatch())
            continue;
        const auto field = parts.captured(1).trimmed();
        const auto value = parts.captured(2).trimmed();

        QString amount;
        if ((field == "client java ram recommended" || field == "recommended client ram" ||
             field == "память java для клиента (рекомендуется)" || field == "рекомендуемая озу клиента") &&
            memoryPattern.match(value).hasMatch())
            amount = parts.captured(2).trimmed();
        else if (field == "recommended allocation")
            amount = allocation.match(value).captured(1);
        if (!amount.isEmpty()) {
            memoryConflict |= !memoryAmount.isEmpty() && memoryAmount.compare(amount, Qt::CaseInsensitive) != 0;
            memory = quote;
            memoryAmount = amount;
        }
        if (field == "main story duration" || field == "длительность основного сюжета") {
            const auto time = durationPattern.match(value);
            if (time.hasMatch()) {
                const int low = time.captured(1).toInt();
                const int high = time.captured(2).isEmpty() ? low : time.captured(2).toInt();
                const auto bucket = [](int hours) { return hours < 20 ? "hours-0" : hours < 50 ? "hours-20" : hours < 100 ? "hours-50" : "hours-100"; };
                if (low > 0 && low <= high && QString(bucket(low)) == bucket(high)) {
                    const QString id = bucket(low);
                    if (exclusive.contains("duration") && exclusive.value("duration") != id)
                        conflicts.insert("duration");
                    evidence.insert(id, quote);
                    exclusive.insert("duration", id);
                }
            }
        }

        for (const auto& rule : authorRules) {
            if (!QString::fromUtf8(rule.labels).split('|').contains(field))
                continue;
            const QRegularExpression pattern(QStringLiteral("^(?:%1)$").arg(QString::fromUtf8(rule.values)));
            if (!pattern.match(value).hasMatch())
                continue;
            const QString id = QString::fromUtf8(rule.id);
            if (field == "difficulty" || field == "сложность" || field == "grind" || field == "гринд") {
                const QString group = field == "difficulty" || field == "сложность" ? "difficulty" : "grind";
                if (exclusive.contains(group) && exclusive.value(group) != id)
                    conflicts.insert(group);
                exclusive.insert(group, id);
            }
            evidence.insert(id, quote);
        }
    }
    for (const auto& group : conflicts) {
        const QStringList ids = group == "difficulty" ? QStringList{ "easy", "medium", "challenging" }
                               : group == "grind"     ? QStringList{ "low-grind", "moderate-grind", "long-grind" }
                                                      : QStringList{ "hours-0", "hours-20", "hours-50", "hours-100" };
        for (const auto& id : ids)
            evidence.remove(id);
    }
    if (!memoryConflict) {
        output.authorMemory = memory;
        output.authorMemoryAmount = memoryAmount;
    }
    for (const auto& id : output.matchedPreferences) {
        if (evidence.contains(id))
            output.authorEvidence.insert(id, evidence.value(id));
    }
    output.project.extraData.body.clear();
}

}  // namespace

std::optional<PackComposition> readComposition(const QByteArray& manifest, const QStringList& bundledPaths)
{
    const auto root = QJsonDocument::fromJson(manifest).object();
    if (root.value("formatVersion").toInt() != 1 || root.value("game").toString() != "minecraft" || !root.value("files").isArray())
        return {};
    const auto dependencies = root.value("dependencies").toObject();
    PackComposition result{};
    result.minecraft = dependencies.value("minecraft").toString();
    for (const auto& loader : { "forge", "neoforge", "fabric-loader", "quilt-loader" }) {
        if (dependencies.value(loader).toString().isEmpty())
            continue;
        if (!result.loader.isEmpty())
            return {};
        result.loader = QString(loader).remove("-loader");
    }
    if (result.minecraft.isEmpty() || result.loader.isEmpty())
        return {};

    QSet<QString> required, optional;
    for (const auto& record : root.value("files").toArray()) {
        const auto item = record.toObject();
        auto path = item.value("path").toString().replace('\\', '/');
        if (path.isEmpty())
            return {};
        if (!modPath.match(path).hasMatch())
            continue;
        const QString side = item.value("env").toObject().value("client").toString(item.contains("env") ? "unsupported" : "required");
        if (side == "required")
            required.insert(path.toCaseFolded());
        else if (side == "optional")
            optional.insert(path.toCaseFolded());
        else if (side != "unsupported")
            return {};
    }
    for (const auto& bundled : bundledPaths) {
        if (modPath.match(bundled).hasMatch()) {
            result.bundledMods = true;
            required.insert(bundled.toCaseFolded());
        }
        result.bundledDataPacks |= bundled.startsWith("datapacks/", Qt::CaseInsensitive);
    }
    result.requiredMods = static_cast<int>(required.size());
    result.optionalMods = static_cast<int>(optional.subtract(required).size());
    return result;
}

void recordComposition(const QString& hash, const QString& manifestPath, const QString& extractedRoot)
{
    if (!packHash.match(hash).hasMatch())
        return;
    QFile file(manifestPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024)
        return;
    QStringList bundledPaths;
    for (const auto* overrides : { "overrides", "client-overrides" }) {
        const QDir root(QDir(extractedRoot).filePath(overrides));
        const QDir mods(root.filePath("mods"));
        for (const auto& name : mods.entryList(QDir::Files | QDir::NoSymLinks))
            bundledPaths.append("mods/" + name);
        if (!QDir(root.filePath("datapacks")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty())
            bundledPaths.append("datapacks/present");
    }
    const auto profile = readComposition(file.readAll(), bundledPaths);
    if (!profile)
        return;
    saveComposition(compositionEntry(hash)->getFullPath(), *profile);
}

std::optional<PackComposition> loadComposition(const QString& path)
{
    QFile cache(path);
    if (!cache.open(QIODevice::ReadOnly) || cache.size() > 4096)
        return {};
    const auto json = QJsonDocument::fromJson(cache.readAll()).object();
    const QString minecraft = json.value("minecraft").toString();
    const QString loader = json.value("loader").toString();
    const int required = json.value("required").toInt(-1);
    const int optional = json.value("optional").toInt(-1);
    if (minecraft.isEmpty() || loader.isEmpty() || required < 0 || optional < 0 || required > 10000 || optional > 10000)
        return {};
    return PackComposition{ minecraft, loader, required, optional, json.value("bundledMods").toBool(),
                            json.value("bundledDataPacks").toBool() };
}

bool saveComposition(const QString& path, const PackComposition& profile)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile cache(path);
    if (!cache.open(QIODevice::WriteOnly))
        return false;
    const auto json = QJsonDocument(QJsonObject{ { "minecraft", profile.minecraft }, { "loader", profile.loader },
        { "required", profile.requiredMods }, { "optional", profile.optionalMods }, { "bundledMods", profile.bundledMods },
        { "bundledDataPacks", profile.bundledDataPacks } }).toJson(QJsonDocument::Compact);
    return cache.write(json) == json.size() && cache.commit();
}

std::optional<QPair<int, int>> memoryEstimate(const PackComposition& pack, const QList<MemoryCalibration>& measurements)
{
    for (const auto& sample : measurements) {
        if (sample.minecraft == pack.minecraft && sample.loader == pack.loader && sample.bundledMods == pack.bundledMods &&
            sample.bundledDataPacks == pack.bundledDataPacks && pack.requiredMods >= sample.lowestModCount &&
            pack.requiredMods + pack.optionalMods <= sample.highestModCount && sample.minimumMiB > 0 &&
            sample.recommendedMiB >= sample.minimumMiB)
            return QPair{ sample.minimumMiB, sample.recommendedMiB };
    }
    return {};
}

std::optional<Recommendation> recommend(const ModPlatform::IndexedPack& project,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters,
                                        const QString& authorBody,
                                        const std::optional<PackComposition>& composition)
{
    if (project.addonId.toString().isEmpty())
        return {};
    const ModPlatform::IndexedVersion* best = nullptr;
    for (const auto& file : versions) {
        if (!usableFile(file) || file.addonId != project.addonId || file.mcVersion.isEmpty() ||
            (!filters.version.isEmpty() && !file.mcVersion.contains(filters.version)) ||
            (filters.loader != 0U && !(file.loaders & filters.loader)))
            continue;
        if (!best || file.date > best->date)
            best = &file;
    }
    if (!best)
        return {};

    const auto loaders = ModPlatform::modLoaderTypesToList(filters.loader);
    const auto loader = loaders.isEmpty() ? QString() : ModPlatform::getModLoaderAsString(loaders.first());
    Recommendation result{ project, *best, {}, filters.version, loader, {}, {}, {}, {}, {} };
    const auto fileLoaders = ModPlatform::modLoaderTypesToList(best->loaders);
    if (composition && best->mcVersion.contains(composition->minecraft) &&
        (loader.isEmpty() || loader.compare(composition->loader, Qt::CaseInsensitive) == 0) &&
        std::any_of(fileLoaders.cbegin(), fileLoaders.cend(), [&](auto flag) {
            return ModPlatform::getModLoaderAsString(flag).compare(composition->loader, Qt::CaseInsensitive) == 0;
        })) {
        result.composition = composition;
        // The shipped table stays empty until reproducible measurements are available.
        result.estimatedMemoryMiB = memoryEstimate(*composition, {});
    }
    for (const auto& id : filters.preferences) {
        if (!result.matchedPreferences.contains(id))
            result.matchedPreferences.append(id);
    }
    applyAuthorEvidence(result, authorBody.isEmpty() ? project.extraData.body : authorBody);
    result.matchedPreferences.removeIf([&](const QString& id) {
        if (project.categoryIds.contains(id) || result.authorEvidence.contains(id))
            return false;
        if (!result.composition)
            return true;
        const auto count = result.composition->requiredMods;
        const auto bucket = count < 50 ? "mods-0" : count < 150 ? "mods-50" : count < 300 ? "mods-150" : "mods-300";
        return id != bucket;
    });
    return result;
}

void Catalog::cancel()
{
    if (!m_job)
        return;
    disconnect(m_job.get(), nullptr, this, nullptr);
    m_job->abort();
    m_job.reset();
}

void Catalog::search(const Filters& filters, int offset)
{
    cancel();
    ResourceAPI::SearchArgs args{};
    args.type = ModPlatform::ResourceType::Modpack;
    args.offset = offset;
    if (!filters.version.isEmpty())
        args.versions = std::vector<Version>{ Version(filters.version) };
    if (filters.loader != 0U)
        args.loaders = filters.loader;
    const auto [request, parse] = ModrinthAPI::get().searchProjects(args);
    const auto entry = entryFor(request.url);
    m_job = makeShared<NetJob>(tr("Поиск сборок Modrinth"), APPLICATION->network());
    m_job->setAskRetry(false);
    m_job->addNetAction(Net::ApiRequest::makeCached(request.url, entry));
    connect(m_job.get(), &Task::failed, this, &Catalog::failed);
    connect(m_job.get(), &Task::succeeded, this, [this, entry, parse, filters] {
        auto projects = parse(readEntry(entry));
        if (!projects) {
            emit failed(tr("Не удалось прочитать ответ Modrinth."));
            return;
        }

        // A separate event avoids destroying a job during its own signal delivery.
        QTimer::singleShot(0, this, [this, projects = std::move(*projects), filters, previous = m_job.toWeakRef()] {
            if (m_job && previous.lock() == m_job)
                verify(projects, filters);
        });
    });
    m_job->start();
}

void Catalog::verify(const QList<ModPlatform::IndexedPack>& projects, const Filters& filters)
{
    const bool more = projects.size() == ResourceAPI::SearchPageSize;
    if (projects.isEmpty()) {
        emit pageReady({}, more, false);
        return;
    }

    struct Pending {
        ModPlatform::IndexedPack project;
        Net::RPC::Spec<QList<ModPlatform::IndexedVersion>>::second_type parse;
        MetaEntryPtr entry;
        Net::Request::Ptr action;
    };

    QList<Pending> pending;
    m_job = makeShared<NetJob>(tr("Проверка версий сборок"), APPLICATION->network(), 4);
    m_job->setAskRetry(false);
    QStringList ids;
    static const QRegularExpression projectId(QStringLiteral("^[a-zA-Z0-9]{1,32}$"));
    for (const auto& project : projects) {
        const auto id = project.addonId.toString();
        if (projectId.match(id).hasMatch())
            ids.append(id);
    }
    ids.removeDuplicates();
    ids.sort();
    MetaEntryPtr descriptions;
    Net::Request::Ptr descriptionRequest;
    if (!ids.isEmpty()) {
        const QUrl url(ModrinthAPI::getMultipleModInfoURL(ids));
        descriptions = entryFor(url);
        descriptionRequest = Net::ApiRequest::makeCached(url, descriptions);
        m_job->addNetAction(descriptionRequest);
    }
    for (const auto& project : projects) {
        ResourceAPI::VersionSearchArgs args{};
        args.pack = std::make_shared<ModPlatform::IndexedPack>(project);
        args.resourceType = ModPlatform::ResourceType::Modpack;
        if (!filters.version.isEmpty())
            args.mcVersions = std::vector<Version>{ Version(filters.version) };
        if (filters.loader != 0U)
            args.loaders = filters.loader;
        auto [request, parse] = ModrinthAPI::get().discoverVersions(args);
        auto entry = entryFor(request.url);
        auto action = Net::ApiRequest::makeCached(request.url, entry);
        m_job->addNetAction(action);
        pending.push_back({ project, std::move(parse), std::move(entry), std::move(action) });
    }
    connect(m_job.get(), &Task::finished, this, [this, pending = std::move(pending), filters, more, descriptions, descriptionRequest] {
        QHash<QString, QString> bodies;
        if (descriptionRequest && descriptionRequest->wasSuccessful()) {
            const auto response = QJsonDocument::fromJson(readEntry(descriptions));
            for (const auto& record : response.array()) {
                const auto item = record.toObject();
                bodies.insert(item.value("id").toString(), item.value("body").toString().left(48 * 1024));
            }
        }
        bool incomplete = descriptionRequest && bodies.size() < pending.size();
        int checked = 0;
        QList<Recommendation> results;
        for (const auto& item : pending) {
            if (!item.action->wasSuccessful()) {
                incomplete = true;
                continue;
            }
            const auto files = item.parse(readEntry(item.entry));
            if (!files) {
                incomplete = true;
                continue;
            }
            ++checked;
            const auto body = bodies.value(item.project.addonId.toString());
            if (auto match = recommend(item.project, *files, filters, body)) {
                if (const auto profile = cachedComposition(match->file.hash))
                    match = recommend(item.project, *files, filters, body, profile);
                results.push_back(std::move(*match));
            }
        }
        if (checked == 0) {
            emit failed(tr("Не удалось проверить версии сборок Modrinth."));
            return;
        }
        std::stable_sort(results.begin(), results.end(),
                         [](const auto& a, const auto& b) { return a.matchedPreferences.size() > b.matchedPreferences.size(); });
        emit pageReady(results, more, incomplete);
    });
    m_job->start();
}

}  // namespace Discover
