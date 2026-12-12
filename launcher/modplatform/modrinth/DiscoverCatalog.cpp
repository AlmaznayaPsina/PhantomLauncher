// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-12.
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
#include <utility>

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
    { "genre|жанр", "technology|tech|технологии", "technology" },
    { "genre|жанр", "magic|магия", "magic" },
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
    { "mechanics|механики", "bosses|boss (?:battles?|fights?)|боссы", "bosses" },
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

void extractEvidence(const QString& line, const QStringList& preferences, QHash<QString, QString>& evidence)
{
    using Rule = QPair<QString, QRegularExpression>;
    static const auto options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;
    static const QList<Rule> rules{
        { "rpg", QRegularExpression(QStringLiteral(R"(\b(?:rpg[ -](?:focused|style|modpack|pack|world|experience|exploration|progression|adventure)|(?:an? |medieval |survival |fantasy )rpg\b|mmorpg|action rpg|rpg with|role[ -]playing (?:adventure|modpack)|рпг|ролев\w* сборк\w*)\b)"), options) },
        { "technology", QRegularExpression(QStringLiteral(R"(\b(?:industrial(?:ization|isation| machines| automation)|factor(?:y|ies) (?:automation|building)|automated factories|technolog(?:ical|y) modpack|tech[ -](?:pack|based|focused|progression|modpack)|automation (?:gameplay|modpack|progression)|(?:focused on|designed for|focused around|built around|progress through) (?:\w+ )?automation|промышленност\w*)\b|\b(?:centered|centred|focused|built) (?:on|around) Create\b)"), options) },
        { "magic", QRegularExpression(QStringLiteral(R"(\b(?:magic(?:al)? (?:modpack|pack|adventure|world|realm|progression)|magic[ -](?:focused|centered)|(?:focus(?:es|ed|ing)?|centered) on magic|(?:built|based) around magic|master (?:the art of )?magic|become a wizard|магическ\w* (?:сборк\w*|мир)|заклинани\w*)\b)"), options) },
        { "hardcore", QRegularExpression(QStringLiteral(R"(\b(?:permadeath|hardcore[ -](?:mode|survival|experience|gameplay|one block)|хардкорн\w* выживани\w*)\b)"), options) },
        { "survival", QRegularExpression(QStringLiteral(R"(\b(?:hardcore[ -]survival|survival[ -](?:focused|modpack|experience|adventure)|выживани\w*)\b)"), options) },
        { "horror", QRegularExpression(QStringLiteral(R"(\b(?:horror|хоррор|ужасы)\b)"), options) },
        { "vanilla-plus", QRegularExpression(QStringLiteral(R"(\bvanilla\s*(?:\+|plus\b)(?! mods\b)|\bpreserv(?:e|es|ing) (?:the )?(?:game's |minecraft's )?original (?:feel|vibe)\b)"), options) },
        { "story", QRegularExpression(QStringLiteral(R"(\b(?:story[ -](?:driven|campaign|focused)|main story|story quests?|storylines?|сюжетная линия|narrative[ -]driven|сюжетн\w* (?:кампани\w*|сборк\w*))\b)"), options) },
        { "character-progression", QRegularExpression(QStringLiteral(R"(\b(?:skill[ -]trees?|level up your skills|skill points|skill level(?:ing|ling)|character development|прокачк\w* персонаж\w*|talent trees?|character progression|character level(?:ing|ling)|(?:robust |custom )level(?:ing|ling) systems?|unlock(?:able|ing) character classes|level up (?:your character|(?:your )?stats)|развити\w* персонаж\w*|дерев\w* навыков)\b)"), options) },
        { "sandbox", QRegularExpression(QStringLiteral(R"(\b(?:sandbox|open[ -]ended gameplay|песочница|свободная игра)\b)"), options) },
        { "full-story", QRegularExpression(QStringLiteral(R"(\b(?:full story campaign|полноценн\w* сюжетн\w* кампани\w*)\b)"), options) },
        { "open-world", QRegularExpression(QStringLiteral(R"(\b(?:open[ -]world|открыт\w* мир)\b)"), options) },
        { "medieval", QRegularExpression(QStringLiteral(R"(\b(?:medieval (?:fantasy|world|setting|theme|era|rpg|atmosphere|kingdom|adventure|style|modpack)|medieval[ -]themed|средневеков\w*)\b)"), options) },
        { "bosses", QRegularExpression(QStringLiteral(R"(\b(?:bosses|boss (?:battles?|fights?)|босс\w*)\b)"), options) },
        { "quests", QRegularExpression(QStringLiteral(R"(\b(?:quests|quest[ -](?:book|lines?|system|chains?)|квесты|квестов|цепочк\w* заданий)\b)"), options) },
        { "fantasy", QRegularExpression(QStringLiteral(R"(\b(?:fantasy|фэнтези)\b)"), options) },
        { "medium", QRegularExpression(QStringLiteral(R"(\b(?:medium difficulty|moderate difficulty|средн\w* сложност\w*)\b)"), options) },
        { "low-grind", QRegularExpression(QStringLiteral(R"(\b(?:(?:minimal|low) grind(?:ing)?|минимальн\w* гринд\w*)\b)"), options) },
        { "ru-quests", QRegularExpression(QStringLiteral(R"(\b(?:quests (?:are )?(?:fully )?(?:translated (?:in)?to|available in) russian|квесты (?:полностью )?переведены на русский)\b)"), options) },
        { "automation", QRegularExpression(QStringLiteral(R"(\b(?:automation|автоматизаци\w*)\b)"), options) },
    };
    static const QRegularExpression boundaries(QStringLiteral(R"([.!]\s+|\n)"));
    static const QRegularExpression caveat(QStringLiteral(R"(\b(?:no|not|without|doesn['’]t|removed|disabled|lack(?:s|ing)?|optional|partial(?:ly)?|wip|upcoming|soon|planned|in development|roadmap|нет|отсутству\w*|убран\w*|частичн\w*|в разработке|планир\w*|будут|unlike|instead of|coming soon|(?:in a |in the )?future (?:version|update)|will (?:add|include)|не|без|планируется|будет добавлен\w*)\b)"), options);
    static const QRegularExpression hardcoreContext(QStringLiteral(R"(\b(?:series|stream|quality of life|qol|easier|my smp|pro in|for hardcore|keep your world|recommended|recommend|compatible|supports)\b)"), options);
    for (const auto& sentence : line.split(boundaries, Qt::SkipEmptyParts)) {
        if (sentence.contains('?') || caveat.match(sentence).hasMatch())
            continue;
        for (const auto& [id, pattern] : rules) {
            if (!preferences.contains(id) || evidence.contains(id))
                continue;
            if (id == "hardcore" && hardcoreContext.match(sentence).hasMatch())
                continue;
            const auto match = pattern.match(sentence);
            if (match.hasMatch())
                evidence.insert(id, sentence.mid(qMax<qsizetype>(0, match.capturedStart() - 70), 180).trimmed());
        }
    }
}

void applyAuthorEvidence(Recommendation& output, const QString& body)
{
    static const auto linePattern = QRegularExpression(QStringLiteral(R"(^(?:[-+*]\s+)?([^:]{2,36}):\s*(.{1,140})$)"));
    static const auto durationPattern = QRegularExpression(QStringLiteral(R"(^(\d{1,3})(?:\s*[-–]\s*(\d{1,3}))?\s*(?:h|hours?|ч|час(?:а|ов)?)$)"));
    static const QRegularExpression storyTime(QStringLiteral(
        R"(^(?:the main story takes|main story duration:|основной сюжет занимает|длительность основного сюжета:) (?:over |более )?(\d{1,3})\+? (?:hours|часов)\.?$)"));
    static const auto memoryPattern = QRegularExpression(QStringLiteral(R"(^(?:\d{1,2}(?:[.,]\d)?)(?:\s*[-–]\s*\d{1,2}(?:[.,]\d)?)?\s*(?:gib|gb|гиб|гб)(?:\s*(?:ram|озу))?$)"));
    static const QRegularExpression allocation(QStringLiteral(
        R"(^(?:for optimal performance,\s*)?please allocate (?:a minimum of )?(\d{1,2}\s*(?:gib|gb)(?:\s+to\s+\d{1,2}\s*(?:gib|gb))?) of ram to your minecraft instance[.]?$)"));
    static const QRegularExpression chapters(QStringLiteral(
        R"(^(?:[-+]\s+)?(?:over\s+)?\d+ quests across (?:multiple|\d+) chapters\b)"));
    static const QRegularExpression storylines(QStringLiteral(
        R"(^(?:guide yourself through the mods with interactive quests[.]\s+)?explore (?:two|\d+) major storylines:)"));
    static const QRegularExpression narrativeClaim(QStringLiteral(
        R"(^(?:[-*+]\s+)?(?:this (?:pack|modpack) (?:features|includes|has)|(?:play|follow|experience)) (?:a |an |the )?(?:full |original |custom |unique )?(?:story campaign|storyline|main story)\b)"));

    QHash<QString, QString> evidence;
    static const QRegularExpression links(QStringLiteral(R"(!?\[([^\]]*)\]\([^)]*\)|https?://\S+|<[^>]*>|`[^`]*`)"));
    static const QRegularExpression excludedSection(QStringLiteral(
        R"(^#{1,6}\s*(?:roadmap|planned|future|todo|changelog|credits|faq|known issues|mod list|modlist|планы|в планах|список модов|список изменений)\b)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression utilityPack(QStringLiteral(
        R"(\b(?:qol|quality[ -]of[ -]life|client[ -]side|easier|optimization)\b)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression noQuests(QStringLiteral(
        R"(\b(?:no quests|without quests|без квестов|нет квестов|квестов нет)\b)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    bool deniedQuests = false;
    bool excluded = false;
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
        if (line.startsWith('#'))
            excluded = excludedSection.match(line).hasMatch();
        else if (line.endsWith(':') && excludedSection.match("# " + line).hasMatch())
            excluded = true;
        if (excluded || line.contains("~~"))
            continue;
        if (line.contains("\\_") || line.contains(".jar", Qt::CaseInsensitive))
            continue;
        line.replace(links, " ");
        deniedQuests |= noQuests.match(line).hasMatch();
        extractEvidence(line, output.matchedPreferences, evidence);
        const auto plain = line.toLower();
        if (chapters.match(plain).hasMatch())
            evidence.insert("quest-chapters", quote);
        if (storylines.match(plain).hasMatch() || narrativeClaim.match(plain).hasMatch())
            evidence.insert("story", quote);
        const auto duration = storyTime.match(plain);
        if (duration.hasMatch() && duration.captured(1).toInt() >= 100) {
            if (exclusive.contains("duration") && exclusive.value("duration") != "hours-100")
                conflicts.insert("duration");
            evidence.insert("hours-100", quote);
            exclusive.insert("duration", "hours-100");
        }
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
    if (output.project.categoryIds.contains("challenging") && (evidence.contains("medium") || evidence.contains("easy")))
        conflicts.insert("difficulty");
    if (deniedQuests) {
        evidence.remove("quests");
        output.matchedPreferences.removeAll("quests");
    }
    if (utilityPack.match(output.project.description).hasMatch() && !output.project.categoryIds.contains("challenging"))
        evidence.remove("hardcore");
    for (const auto& ids : { QStringList{ "easy", "medium", "challenging" }, QStringList{ "low-grind", "moderate-grind", "long-grind" } }) {
        if (std::count_if(ids.begin(), ids.end(), [&](const QString& id) { return evidence.contains(id); }) > 1)
            conflicts.insert(ids.contains("medium") ? "difficulty" : "grind");
    }
    for (const auto& group : conflicts) {
        const QStringList ids = group == "difficulty" ? QStringList{ "easy", "medium", "challenging" }
                               : group == "grind"     ? QStringList{ "low-grind", "moderate-grind", "long-grind" }
                                                      : QStringList{ "hours-0", "hours-20", "hours-50", "hours-100" };
        for (const auto& id : ids) {
            evidence.remove(id);
            output.matchedPreferences.removeAll(id);
        }
    }
    if (!memoryConflict) {
        output.authorMemory = memory;
        output.authorMemoryAmount = memoryAmount;
    }
    for (const auto& id : std::as_const(output.matchedPreferences)) {
        if (evidence.contains(id))
            output.authorEvidence.insert(id, evidence.value(id));
    }
    for (const auto& id : { "easy", "medium", "challenging", "hours-0", "hours-20", "hours-50", "hours-100", "ru-quests", "en-quests" }) {
        if (evidence.contains(id))
            output.authorFacts.insert(id, evidence.value(id));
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

namespace {

const QStringList genres{ "rpg", "technology", "magic", "hardcore", "vanilla-plus", "survival", "horror" };
const QStringList experiences{ "story", "quests", "adventure", "sandbox", "character-progression" };

bool hasAny(const QStringList& selected, const QStringList& group)
{
    return std::any_of(group.cbegin(), group.cend(), [&](const QString& id) { return selected.contains(id); });
}

void score(Recommendation& candidate, const Filters& filters)
{
    candidate.relevance = {};
    if (filters.preferences.isEmpty())
        return;

    auto& rank = candidate.relevance;
    for (const auto& id : candidate.matchedPreferences) {
        if (genres.contains(id)) {
            // Catalog genre tags can describe a single component of a mixed pack.
            if (candidate.authorEvidence.contains(id)) {
                ++rank.genres;
                const auto& quote = candidate.authorEvidence.value(id);
                rank.support += candidate.project.categoryIds.contains(id);
                rank.support += candidate.project.description.contains(quote);
                static const QRegularExpression technicalFocus(QStringLiteral(
                    R"(\b(?:automation|factories|industrial|tech|technology|автоматизаци\w*)\b)"),
                    QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
                if (id == "technology")
                    rank.support += technicalFocus.match(quote).hasMatch();
                if (id == "hardcore")
                    rank.support += candidate.project.categoryIds.contains("challenging");
                if (id == "magic")
                    rank.support += quote.contains("magic mod", Qt::CaseInsensitive);
            }
        } else if (experiences.contains(id)) {
            ++rank.experiences;
        } else {
            ++rank.refinements;
        }
    }

    const bool genreSelected = hasAny(filters.preferences, genres);
    const bool experienceSelected = hasAny(filters.preferences, experiences);
    const bool genreMatch = !genreSelected || rank.genres > 0;
    // Genre choices are alternatives, except that survival alone cannot establish hardcore.
    const bool hardcore = filters.preferences.contains("hardcore") && filters.preferences.contains("survival");
    const auto& matched = candidate.matchedPreferences;
    const bool complete = std::all_of(filters.preferences.cbegin(), filters.preferences.cend(), [&](const QString& id) {
        if (genres.contains(id))
            return !hardcore || (id != "hardcore" && id != "survival") || candidate.authorEvidence.contains(id);
        // Mutually exclusive buckets within one filter are alternatives.
        for (const auto& prefix : { QStringLiteral("mods-"), QStringLiteral("hours-") }) {
            if (id.startsWith(prefix))
                return std::any_of(matched.cbegin(), matched.cend(), [&](const QString& value) { return value.startsWith(prefix); });
        }
        static const QStringList difficulty{ "easy", "medium", "challenging" };
        static const QStringList grind{ "low-grind", "moderate-grind", "long-grind" };
        if (difficulty.contains(id))
            return hasAny(matched, difficulty);
        if (grind.contains(id))
            return hasAny(matched, grind);
        return matched.contains(id);
    });
    const bool main = (genreSelected || experienceSelected) && genreMatch && complete;
    bool partial = experienceSelected ? rank.experiences > 0 : rank.refinements > 0;
    if (genreSelected) {
        partial = hardcore ? candidate.authorEvidence.contains("hardcore") : hasAny(matched, genres);
        // A genre alone is too weak when several other attributes were requested.
        const auto details = std::count_if(filters.preferences.cbegin(), filters.preferences.cend(),
                                           [](const QString& id) { return !genres.contains(id); });
        if (details >= 2 && rank.experiences + rank.refinements == 0)
            partial = false;
    }
    rank.tier = main ? RelevanceTier::Recommended : partial ? RelevanceTier::Partial : RelevanceTier::Unrelated;
}

}  // namespace

QList<SearchRoute> searchPlan(const Filters& filters)
{
    QList<SearchRoute> routes;
    const auto& preferences = filters.preferences;
    if (preferences.contains("rpg")) {
        if (preferences.contains("story"))
            routes.append({ "rpg story", {}, false });
        if (preferences.contains("character-progression"))
            routes.append({ "rpg progression", {}, false });
        if (preferences.contains("medieval"))
            routes.append({ "medieval rpg", {}, false });
        if (preferences.contains("open-world"))
            routes.append({ "rpg open world", {}, false });
        if (preferences.contains("bosses"))
            routes.append({ "rpg bosses", preferences.contains("quests") ? QStringList{ "quests" } : QStringList{}, false });
        if (preferences.contains("character-progression"))
            routes.append({ "rpg skill", {}, false });
        if (preferences.contains("quests"))
            routes.append({ "rpg quests", {}, false });
        routes.append({ "rpg", {}, true });
    }
    for (const auto& genre : { QStringLiteral("technology"), QStringLiteral("magic") }) {
        if (!preferences.contains(genre))
            continue;
        const QString query = genre == "technology" ? "automation" : "magic";
        routes.append({ query, { genre }, false });
        if (genre == "technology")
            routes.append({ "tech", { genre }, false });
        else
            routes.append({ "spellcasting", {}, false });
        routes.append({ {}, { genre }, true });
    }
    if (preferences.contains("hardcore")) {
        routes.append({ "hardcore survival", {}, false });
        routes.append({ "permadeath", {}, false });
        routes.append({ "hardcore", { "challenging" }, true });
    }
    if (preferences.contains("vanilla-plus")) {
        routes.append({ "vanilla plus", {}, false });
        routes.append({ "vanilla+", {}, true });
    }
    for (const auto& genre : { QStringLiteral("survival"), QStringLiteral("horror") }) {
        if (preferences.contains(genre) && !(genre == "survival" && preferences.contains("hardcore")))
            routes.append({ genre, {}, false });
    }
    if (!hasAny(preferences, genres)) {
        QStringList categories;
        for (const auto& id : { QStringLiteral("quests"), QStringLiteral("adventure") }) {
            if (preferences.contains(id))
                categories.append(id);
        }
        if (!categories.isEmpty())
            routes.append({ {}, categories, true });
        if (preferences.contains("story"))
            routes.append({ "story driven", {}, false });
        if (preferences.contains("character-progression"))
            routes.append({ "skill tree", {}, false });
        if (preferences.contains("sandbox"))
            routes.append({ "sandbox", {}, false });
    }
    if (routes.isEmpty())
        routes.append({ {}, {}, false });
    return routes;
}

int candidatesPerRoute(qsizetype routeCount)
{
    return routeCount == 0 ? ResourceAPI::SearchPageSize
                           : qMin(ResourceAPI::SearchPageSize, static_cast<int>(75 / routeCount));
}

ProjectDetails readProjectDetails(const QJsonObject& project)
{
    ProjectDetails details;
    details.body = project.value("body").toString();
    for (const auto& entry : project.value("gallery").toArray()) {
        const auto image = entry.toObject();
        QUrl thumbnail(image.value("url").toString());
        QUrl original(image.value("raw_url").toString());
        const auto isCdnImage = [](const QUrl& url) {
            return url.isValid() && url.scheme() == "https" && url.host() == "cdn.modrinth.com" && url.userInfo().isEmpty();
        };
        if (!isCdnImage(original))
            original = thumbnail;
        if (!isCdnImage(original))
            continue;
        if (!isCdnImage(thumbnail))
            thumbnail = original;
        auto caption = image.value("title").toString().simplified();
        const auto description = image.value("description").toString().simplified();
        if (!description.isEmpty() && caption != description) {
            if (!caption.isEmpty())
                caption += QStringLiteral(" · ");
            caption += description;
        }
        details.gallery.append({ std::move(thumbnail), std::move(original), std::move(caption) });
    }
    return details;
}

Recommendation assessProject(const ModPlatform::IndexedPack& project, const Filters& filters, const QString& authorBody)
{
    Recommendation result{};
    result.project = project;
    for (const auto& id : filters.preferences) {
        if (!result.matchedPreferences.contains(id))
            result.matchedPreferences.append(id);
    }
    const auto& body = authorBody.isEmpty() ? project.extraData.body : authorBody;
    applyAuthorEvidence(result, body);
    if (!body.isEmpty())
        result.details = ProjectDetails{ body, {} };
    result.matchedPreferences.removeIf([&](const QString& id) {
        return !project.categoryIds.contains(id) && !result.authorEvidence.contains(id);
    });
    score(result, filters);
    return result;
}

void shortlist(QList<Recommendation>& candidates, const Filters& filters)
{
    const bool compositionOnly = !hasAny(filters.preferences, genres) && !hasAny(filters.preferences, experiences) &&
        std::any_of(filters.preferences.cbegin(), filters.preferences.cend(), [](const QString& id) { return id.startsWith("mods-"); });
    if (!compositionOnly)
        candidates.removeIf([](const auto& candidate) { return candidate.relevance.tier == RelevanceTier::Unrelated; });
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const auto& a, const auto& b) { return a.relevance.score() > b.relevance.score(); });
    if (candidates.size() > ResourceAPI::SearchPageSize)
        candidates.resize(ResourceAPI::SearchPageSize);
}

void sortRecommendations(QList<Recommendation>& results)
{
    std::stable_sort(results.begin(), results.end(), [](const auto& a, const auto& b) {
        if (a.relevance.score() != b.relevance.score())
            return a.relevance.score() > b.relevance.score();
        return a.relevance.tier != RelevanceTier::Browse && a.file.date > b.file.date;
    });
    constexpr int partialLimit = 5;
    int partial = 0;
    results.removeIf([&](const auto& result) {
        return result.relevance.tier == RelevanceTier::Partial && ++partial > partialLimit;
    });
}

namespace {

std::optional<Recommendation> verifyFile(Recommendation result,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters,
                                        std::optional<PackComposition> composition, bool useCache)
{
    const auto& project = result.project;
    if (project.addonId.toString().isEmpty())
        return {};
    const ModPlatform::IndexedVersion* best = nullptr;
    QList<ModPlatform::IndexedVersion> eligible;
    for (const auto& file : versions) {
        if (!usableFile(file) || file.addonId != project.addonId || file.mcVersion.isEmpty() ||
            (!filters.version.isEmpty() && !file.mcVersion.contains(filters.version)) ||
            (filters.loader != 0U && !(file.loaders & filters.loader)))
            continue;
        eligible.append(file);
        if (!best || file.date > best->date)
            best = &file;
    }
    if (!best)
        return {};

    const auto loaders = ModPlatform::modLoaderTypesToList(filters.loader);
    const auto loader = loaders.isEmpty() ? QString() : ModPlatform::getModLoaderAsString(loaders.first());
    result.file = *best;
    if (useCache)
        composition = cachedComposition(best->hash);
    result.requestedVersion = filters.version;
    result.requestedLoader = loader;
    const auto fileLoaders = ModPlatform::modLoaderTypesToList(best->loaders);
    if (composition && !filters.version.isEmpty() && composition->minecraft != filters.version)
        return {};
    if (composition && !loader.isEmpty() && loader.compare(composition->loader, Qt::CaseInsensitive) != 0)
        return {};
    if (composition && best->mcVersion.contains(composition->minecraft) &&
        std::any_of(fileLoaders.cbegin(), fileLoaders.cend(), [&](auto flag) {
            return ModPlatform::getModLoaderAsString(flag).compare(composition->loader, Qt::CaseInsensitive) == 0;
        })) {
        result.composition = composition;
        // The shipped table stays empty until reproducible measurements are available.
        result.estimatedMemoryMiB = memoryEstimate(*composition, {});
    }
    if (result.composition) {
        const auto count = result.composition->requiredMods;
        const QString bucket = count < 50 ? "mods-0" : count < 150 ? "mods-50" : count < 300 ? "mods-150" : "mods-300";
        if (filters.preferences.contains(bucket) && !result.matchedPreferences.contains(bucket))
            result.matchedPreferences.append(bucket);
    }
    score(result, filters);
    for (const auto& id : result.matchedPreferences) {
        if (!genres.contains(id) || result.authorEvidence.contains(id))
            result.confirmedPreferences.append(id);
    }
    QSet<QString> versionIds;
    for (const auto& file : std::as_const(eligible)) {
        const auto id = file.fileId.toString();
        if (versionIds.contains(id))
            continue;
        versionIds.insert(id);
        result.compatibleVersions.append(file);
    }
    std::stable_sort(result.compatibleVersions.begin(), result.compatibleVersions.end(), [](const auto& left, const auto& right) {
        return left.date > right.date;
    });
    return result;
}

}  // namespace

std::optional<Recommendation> recommend(const ModPlatform::IndexedPack& project,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters,
                                        const QString& authorBody,
                                        const std::optional<PackComposition>& composition)
{
    return verifyFile(assessProject(project, filters, authorBody), versions, filters, composition, false);
}

void Catalog::cancel()
{
    ++m_searchGeneration;
    if (!m_job)
        return;
    disconnect(m_job.get(), nullptr, this, nullptr);
    m_job->abort();
    m_job.reset();
}

void Catalog::search(const Filters& filters, int offset)
{
    cancel();
    if (offset == 0) {
        m_nextOffset = 0;
        m_publishedProjects.clear();
    }
    m_batch.clear();
    m_batchProjects.clear();
    m_expanded = false;
    m_incomplete = false;
    m_roundOffset = m_nextOffset;
    searchRound(filters, m_nextOffset);
}

void Catalog::searchRound(const Filters& filters, int offset)
{
    const auto routes = searchPlan(filters);
    const int limit = candidatesPerRoute(routes.size());
    struct SearchRequest {
        Net::RPC::Spec<QList<ModPlatform::IndexedPack>>::second_type parse;
        MetaEntryPtr entry;
        Net::Request::Ptr action;
    };

    QList<SearchRequest> requests;
    m_job = makeShared<NetJob>(tr("Поиск сборок Modrinth"), APPLICATION->network(), 4);
    m_job->setAskRetry(false);
    for (const auto& route : routes) {
        ResourceAPI::SearchArgs args{};
        args.type = ModPlatform::ResourceType::Modpack;
        args.offset = offset / ResourceAPI::SearchPageSize * limit;
        args.limit = limit;
        if (!route.query.isEmpty())
            args.search = route.query;
        args.anyCategoryIds = route.categories;
        if (route.recentlyUpdated)
            args.sorting = ResourceAPI::SortingMethod{ 5, "updated", {} };
        if (!filters.version.isEmpty())
            args.versions = std::vector<Version>{ Version(filters.version) };
        if (filters.loader != 0U)
            args.loaders = filters.loader;
        auto [request, parse] = ModrinthAPI::get().searchProjects(args);
        auto entry = entryFor(request.url);
        auto action = Net::ApiRequest::makeCached(request.url, entry);
        m_job->addNetAction(action);
        requests.append({ std::move(parse), std::move(entry), std::move(action) });
    }
    connect(m_job.get(), &Task::finished, this, [this, requests = std::move(requests), filters, limit] {
        QList<QList<ModPlatform::IndexedPack>> pages;
        bool more = false;
        for (const auto& request : requests) {
            if (!request.action->wasSuccessful())
                continue;
            if (auto projects = request.parse(readEntry(request.entry))) {
                more |= projects->size() == limit;
                pages.append(std::move(*projects));
            }
        }
        if (pages.isEmpty()) {
            failRound(tr("Не удалось прочитать ответ Modrinth."));
            return;
        }
        QList<ModPlatform::IndexedPack> projects;
        QSet<QString> seen;
        for (int row = 0; row < limit; ++row) {
            for (const auto& page : pages) {
                if (row >= page.size())
                    continue;
                const auto& project = page.at(row);
                const auto id = project.addonId.toString();
                if (id.isEmpty() || seen.contains(id) || m_publishedProjects.contains(id) || m_batchProjects.contains(id))
                    continue;
                seen.insert(id);
                projects.append(project);
            }
        }

        // Transition after signal delivery. The identity check also invalidates cancelled searches.
        QTimer::singleShot(0, this, [this, projects = std::move(projects), filters, more,
                                    incomplete = pages.size() < requests.size(), previous = m_job.toWeakRef()] {
            if (m_job && previous.lock() == m_job)
                describe(projects, filters, more, incomplete);
        });
    });
    m_job->start();
}

void Catalog::describe(const QList<ModPlatform::IndexedPack>& projects, const Filters& filters, bool more, bool incomplete)
{
    if (projects.isEmpty()) {
        finishRound({}, filters, more, incomplete);
        return;
    }
    QStringList ids;
    static const QRegularExpression projectId(QStringLiteral("^[a-zA-Z0-9]{1,32}$"));
    for (const auto& project : projects) {
        const auto id = project.addonId.toString();
        if (projectId.match(id).hasMatch())
            ids.append(id);
    }
    ids.sort();
    const QUrl url(ModrinthAPI::getMultipleModInfoURL(ids));
    const auto entry = entryFor(url);
    const auto action = Net::ApiRequest::makeCached(url, entry);
    m_job = makeShared<NetJob>(tr("Чтение описаний Modrinth"), APPLICATION->network());
    m_job->setAskRetry(false);
    m_job->addNetAction(action);
    connect(m_job.get(), &Task::finished, this, [this, projects, filters, more, incomplete, entry, action] {
        QHash<QString, ProjectDetails> details;
        if (action->wasSuccessful()) {
            const auto response = QJsonDocument::fromJson(readEntry(entry));
            for (const auto& record : response.array()) {
                const auto item = record.toObject();
                details.insert(item.value("id").toString(), readProjectDetails(item));
            }
        }

        QList<Recommendation> candidates;
        for (const auto& project : projects) {
            const auto found = details.constFind(project.addonId.toString());
            auto candidate = assessProject(project, filters, found != details.cend() ? found->body : QString());
            if (found != details.cend())
                candidate.details = *found;
            candidates.append(std::move(candidate));
        }
        shortlist(candidates, filters);

        QTimer::singleShot(0, this, [this, candidates = std::move(candidates), filters, more,
                                    missing = incomplete || details.size() < projects.size(), previous = m_job.toWeakRef()]() mutable {
            if (m_job && previous.lock() == m_job)
                verify(std::move(candidates), filters, more, missing);
        });
    });
    m_job->start();
}

void Catalog::verify(QList<Recommendation> candidates, const Filters& filters, bool more, bool incomplete)
{
    if (candidates.isEmpty()) {
        finishRound({}, filters, more, incomplete);
        return;
    }

    struct Pending {
        Recommendation candidate;
        Net::RPC::Spec<QList<ModPlatform::IndexedVersion>>::second_type parse;
        MetaEntryPtr entry;
        Net::Request::Ptr action;
    };

    QList<Pending> pending;
    m_job = makeShared<NetJob>(tr("Проверка версий сборок"), APPLICATION->network(), 4);
    m_job->setAskRetry(false);
    for (auto& candidate : candidates) {
        ResourceAPI::VersionSearchArgs args{};
        args.pack = std::make_shared<ModPlatform::IndexedPack>(candidate.project);
        args.resourceType = ModPlatform::ResourceType::Modpack;
        if (!filters.version.isEmpty())
            args.mcVersions = std::vector<Version>{ Version(filters.version) };
        if (filters.loader != 0U)
            args.loaders = filters.loader;
        auto [request, parse] = ModrinthAPI::get().discoverVersions(args);
        auto entry = entryFor(request.url);
        auto action = Net::ApiRequest::makeCached(request.url, entry);
        m_job->addNetAction(action);
        pending.append({ std::move(candidate), std::move(parse), std::move(entry), std::move(action) });
    }
    connect(m_job.get(), &Task::finished, this, [this, pending = std::move(pending), filters, more, incomplete]() mutable {
        bool missing = incomplete;
        int checked = 0;
        QList<Recommendation> results;
        for (auto& item : pending) {
            if (!item.action->wasSuccessful()) {
                missing = true;
                continue;
            }
            const auto files = item.parse(readEntry(item.entry));
            if (!files) {
                missing = true;
                continue;
            }
            ++checked;
            auto match = verifyFile(std::move(item.candidate), *files, filters, {}, true);
            if (match && match->relevance.tier != RelevanceTier::Unrelated)
                results.append(std::move(*match));
        }
        if (checked == 0) {
            failRound(tr("Не удалось проверить версии сборок Modrinth."));
            return;
        }
        finishRound(std::move(results), filters, more, missing);
    });
    m_job->start();
}

void Catalog::finishRound(QList<Recommendation> results, const Filters& filters, bool more, bool incomplete)
{
    m_incomplete |= incomplete;
    for (auto& result : results) {
        const auto id = result.project.addonId.toString();
        if (m_publishedProjects.contains(id) || m_batchProjects.contains(id))
            continue;
        m_batchProjects.insert(id);
        m_batch.append(std::move(result));
    }

    constexpr int targetRecommendations = 10;
    const auto confirmed = std::count_if(m_batch.cbegin(), m_batch.cend(), [](const auto& result) {
        return result.relevance.tier == RelevanceTier::Recommended;
    });
    if (more && !m_expanded && !filters.preferences.isEmpty() && confirmed < targetRecommendations) {
        m_expanded = true;
        QTimer::singleShot(0, this, [this, filters, generation = m_searchGeneration] {
            if (generation == m_searchGeneration) {
                m_roundOffset += ResourceAPI::SearchPageSize;
                searchRound(filters, m_roundOffset);
            }
        });
        return;
    }

    m_nextOffset = m_roundOffset + ResourceAPI::SearchPageSize;
    publishResults(more, m_incomplete);
}

void Catalog::failRound(const QString& message)
{
    if (!m_expanded || m_batch.isEmpty()) {
        emit failed(message);
        return;
    }
    // Preserve the completed round and retry the failed offset on explicit continuation.
    m_nextOffset = m_roundOffset;
    publishResults(true, true);
}

void Catalog::publishResults(bool more, bool incomplete)
{
    sortRecommendations(m_batch);
    for (const auto& result : m_batch)
        m_publishedProjects.insert(result.project.addonId.toString());
    const auto results = std::exchange(m_batch, {});
    emit pageReady(results, more, incomplete);
}

}  // namespace Discover
