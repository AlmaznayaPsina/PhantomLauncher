// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "DiscoverCatalog.h"
#include "ui/PreferenceScore.h"

#include <QCryptographicHash>
#include <QDateTime>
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
#include <QFutureWatcher>
#include <QtConcurrentRun>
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

bool usableFile(const ModPlatform::IndexedVersion& file, ModPlatform::ResourceProvider provider)
{
    const QUrl url(file.downloadUrl);
    const auto hash = QByteArray::fromHex(file.hash.toLatin1());
    const qsizetype size = file.hashType == "sha512" ? 64 : file.hashType == "sha1" ? 20 : 0;
    if (!url.isValid() || url.scheme() != "https" || url.port(443) != 443 || !url.userInfo().isEmpty() ||
        file.fileId.toString().isEmpty() || !size || hash.size() != size || file.hash.size() != size * 2)
        return false;
    if (provider == ModPlatform::ResourceProvider::FLAME)
        return file.hashType == "sha1" && url.host().endsWith(".forgecdn.net") && url.fileName().endsWith(".zip", Qt::CaseInsensitive) &&
               file.fileName.endsWith(".zip", Qt::CaseInsensitive);
    return url.host() == "cdn.modrinth.com" && file.fileName.endsWith(".mrpack", Qt::CaseInsensitive);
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

void extractEvidence(const QString& line, const QStringList& preferences, QHash<QString, QString>& evidence, QHash<QString, QString>& hints)
{
    using Rule = QPair<QString, QRegularExpression>;
    static const auto options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;
    static const QList<Rule> rules{
        { "rpg", QRegularExpression(QStringLiteral(R"(\b(?:rpg[ -](?:focused|style|modpack|pack|world|experience|exploration|progression|adventure)|(?:an? |medieval |survival |fantasy )rpg\b|mmorpg|action rpg|rpg with|role[ -]playing (?:adventure|modpack)|рпг|ролев\w* сборк\w*)\b)"), options) },
        { "technology", QRegularExpression(QStringLiteral(R"(\b(?:industrial(?:ization|isation| machines| automation)|factor(?:y|ies) (?:automation|building)|automated factories|technolog(?:ical|y) modpack|tech[ -](?:pack|based|focused|progression|modpack)|automation (?:gameplay|modpack|progression)|(?:focused on|designed for|focused around|built around|progress through) (?:\w+ )?automation|промышленност\w*)\b|\b(?:centered|centred|focused|built) (?:on|around) Create\b)"), options) },
        { "magic", QRegularExpression(QStringLiteral(R"(\b(?:magic(?:al)? (?:modpack|pack|adventure|world|realm|progression)|magic[ -](?:focused|centered)|(?:focus(?:es|ed|ing)?|centered) on magic|(?:built|based) around magic|master (?:the art of )?magic|become a wizard|магическ\w* (?:сборк\w*|мир)|заклинани\w*)\b)"), options) },
        { "hardcore", QRegularExpression(QStringLiteral(R"(\b(?:permadeath|hardcore[ -](?:mode|survival|experience|gameplay|one block)|хардкорн\w* выживани\w*)\b)"), options) },
        { "survival", QRegularExpression(QStringLiteral(R"(\b(?:hardcore[ -]survival|survival[ -](?:focused|modpack|experience|adventure)|выживани\w*)\b)"), options) },
        { "horror", QRegularExpression(QStringLiteral(R"(\b(?:horror[ -](?:survival|experience|gameplay|modpack|pack|adventure|focused|themed|elements)|survival horror|психологический хоррор|хоррор[ -]сборк\w*)\b)"), options) },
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
        { "adventure", QRegularExpression(QStringLiteral(R"(\b(?:adventure (?:pack|modpack|campaign)|приключенческ\w* сборк\w*)\b)"), options) },
        { "story", QRegularExpression(QStringLiteral(R"(\b(?:full story|полноценн\w* сюжет|основной сюжет)\b)"), options) },
        { "full-story", QRegularExpression(QStringLiteral(R"(\b(?:(?:complete|full) (?:story|campaign|storyline)|полноценн\w* сюжет|заверш[её]нн\w* сюжет)\b)"), options) },
        { "quest-chapters", QRegularExpression(QStringLiteral(R"(\b(?:quest chapters|chapters of quests|chapters (?:with |containing )?\d+ quests|chapters, \d+ quests|quest book with \d+ chapters|глав\w* квестов|квесты по главам)\b)"), options) },
        { "skills", QRegularExpression(QStringLiteral(R"(\b(?:skill trees?|unlock skills|skill system|дерев\w* навыков|систем\w* навыков)\b)"), options) },
        { "end-goal", QRegularExpression(QStringLiteral(R"(\b(?:final objective|end goal|конечн\w* цел\w*)\b)"), options) },
        { "open-progression", QRegularExpression(QStringLiteral(R"(\b(?:open[ -]ended progression|свободн\w* прогресси\w*)\b)"), options) },
        { "custom-map", QRegularExpression(QStringLiteral(R"(\b(?:custom[ -](?:built )?map|handcrafted map|авторск\w* карт\w*)\b)"), options) },
        { "worldgen", QRegularExpression(QStringLiteral(R"(\b(?:(?:new|custom|overhauled|revamped) (?:world ?gen(?:eration)?|terrain generation)|(?:нов\w*|измен[её]нн\w*) генераци\w* мира)\b)"), options) },
        { "dungeons", QRegularExpression(QStringLiteral(R"(\b(?:explore (?:new )?dungeons|new dungeons|нов\w* подземель\w*)\b)"), options) },
        { "skyblock", QRegularExpression(QStringLiteral(R"(\b(?:skyblock (?:pack|modpack|experience|island)|скайблок)\b)"), options) },
        { "post-apocalyptic", QRegularExpression(QStringLiteral(R"(\b(?:post[ -]?apocalyptic|постапокалип\w*)\b)"), options) },
        { "modern", QRegularExpression(QStringLiteral(R"(\b(?:modern (?:setting|era|world)|современн\w* мир)\b)"), options) },
        { "new-combat", QRegularExpression(QStringLiteral(R"(\b(?:(?:revamped|overhauled|new) combat|нов\w* боев\w* систем\w*)\b)"), options) },
        { "realistic-survival", QRegularExpression(QStringLiteral(R"(\b(?:realistic survival|реалистичн\w* выживани\w*)\b)"), options) },
        { "building", QRegularExpression(QStringLiteral(R"(\b(?:creative building|focus(?:ed)? on building|строительн\w* сборк\w*)\b)"), options) },
        { "easy", QRegularExpression(QStringLiteral(R"(\b(?:easy difficulty|л[её]гк\w* сложност\w*)\b)"), options) },
        { "challenging", QRegularExpression(QStringLiteral(R"(\b(?:hard difficulty|высок\w* сложност\w*)\b)"), options) },
        { "moderate-grind", QRegularExpression(QStringLiteral(R"(\b(?:moderate grind(?:ing)?|умеренн\w* гринд\w*)\b)"), options) },
        { "long-grind", QRegularExpression(QStringLiteral(R"(\b(?:long progression|долг\w* прогресси\w*)\b)"), options) },
        { "ru-quests", QRegularExpression(QStringLiteral(R"(\b(?:russian quests|quests in russian|квесты на русском|русские квесты)\b)"), options) },
        { "en-quests", QRegularExpression(QStringLiteral(R"(\b(?:english quests|quests (?:available )?in english|квесты на английском)\b)"), options) },
        { "technology", QRegularExpression(QStringLiteral(R"(\b(?:технологическ\w* сборк\w*|техническ\w* сборк\w*)\b)"), options) },
        { "horror", QRegularExpression(QStringLiteral(R"(\b(?:хоррорн\w* сборк\w*)\b)"), options) },
    };
    static const QRegularExpression boundaries(QStringLiteral(R"([.!;]\s+|,\s+(?:but|но|однако)\s+|\n)"));
    static const QRegularExpression caveat(QStringLiteral(R"(\b(?:never|not yet|missing|except|unavailable|inspired by|fans of|similar to|compatible with|для любителей|вдохновлен\w*|вдохновлён\w*|похож\w* на|no|not|without|doesn['’]t|removed|disabled|lack(?:s|ing)?|optional|partial(?:ly)?|wip|upcoming|soon|planned|in development|roadmap|нет|отсутству\w*|убран\w*|частичн\w*|в разработке|планир\w*|будут|unlike|instead of|coming soon|(?:in a |in the )?future (?:version|update)|will (?:add|include)|не|без|планируется|будет добавлен\w*)\b)"), options);
    static const QRegularExpression hardcoreContext(QStringLiteral(R"(\b(?:series|stream|quality of life|qol|easier|my smp|pro in|for hardcore|keep your world|recommended|recommend|compatible|supports)\b)"), options);
    for (const auto& sentence : line.split(boundaries, Qt::SkipEmptyParts)) {
        if (sentence.contains('?') || caveat.match(sentence).hasMatch())
            continue;
        static const QList<Rule> signalsByTheme{
            { "easy", QRegularExpression(R"(\b(cozy|casual|relaxing|peaceful|уютн\w*|расслабляющ\w*)\b)", options) },
            { "challenging", QRegularExpression(R"(\b(expert|hardcore|challenging|brutal|хардкор\w*)\b)", options) },
            { "low-grind", QRegularExpression(R"(\b(simplified progression|reduced grind(?:ing)?|simplified recipes|упрощ[её]нн\w* рецепты)\b)", options) },
            { "long-grind", QRegularExpression(R"(\b(gated progression|expert progression|expert recipes|endgame progression|progression gating)\b)", options) },
            { "end-goal", QRegularExpression(R"(\b(final boss|final chapter|endgame goal|финальн\w* (?:босс|глав\w*))\b)", options) },
            { "quest-chapters", QRegularExpression(R"(\b(quests?.{0,40} chapters|chapters of .{0,20}quests)\b)", options) },
            { "story", QRegularExpression(R"(\b(narrative|lore[ -]driven|story|сюжет)\b)", options) },
            { "post-apocalyptic", QRegularExpression(R"(\b(zombie apocalypse|post[ -]?apocalypse|зомби[ -]апокалипсис)\b)", options) },
            { "rpg", QRegularExpression(R"(\brpg\b)", options) },
            { "horror", QRegularExpression(R"(\bhorror\b)", options) },
        };
        for (const auto& [id, pattern] : signalsByTheme) {
            if (preferences.contains(id) && !hints.contains(id) && pattern.match(sentence).hasMatch())
                hints.insert(id, sentence.left(180));
        }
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
    static const QRegularExpression denial(
        QStringLiteral(R"(\b(?:no|without|нет|без|не содержит|не включает)\s+(?:any |a |никаких )?(end goal|final objective|full story|story|сюжета?|bosses|боссов|automation|автоматизации|magic|магии|horror|хоррора|rpg|quests|квестов|custom map|авторской карты)\b)"),
        QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::CaseInsensitiveOption);
    static const QHash<QString, QString> negatives{
        { "end goal", "end-goal" }, { "final objective", "end-goal" }, { "full story", "full-story" }, { "сюжет", "story" }, { "сюжета", "story" }, { "боссов", "bosses" },
        { "автоматизации", "automation" }, { "магии", "magic" }, { "хоррора", "horror" }, { "квестов", "quests" },
        { "custom map", "custom-map" }, { "авторской карты", "custom-map" }
    };
    bool deniedQuests = false;
    bool excluded = false;
    QHash<QString, QString> exclusive;
    QSet<QString> conflicts;
    QString memory;
    QString memoryAmount;
    bool memoryConflict = false;
    bool inCode = false;
    QStringList inspected = output.matchedPreferences;
    inspected.append(QStringList{ "easy", "medium", "challenging", "low-grind", "moderate-grind", "long-grind" });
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
        auto denials = denial.globalMatch(line);
        while (denials.hasNext()) {
            const auto term = denials.next().captured(1).toLower();
            output.contradicted.append(negatives.value(term, term));
        }
        deniedQuests |= noQuests.match(line).hasMatch();
        extractEvidence(line, inspected, evidence, output.hints);
        const auto plain = line.toLower();
        if (chapters.match(plain).hasMatch())
            evidence.insert("quest-chapters", quote);
        if (storylines.match(plain).hasMatch() || narrativeClaim.match(plain).hasMatch())
            evidence.insert("story", quote);
        const auto parts = linePattern.match(plain);
        if (!parts.hasMatch())
            continue;
        const auto field = parts.captured(1).trimmed();
        const auto value = parts.captured(2).trimmed();

        static const QRegularExpression capacity(QStringLiteral(R"(^(\d{1,3})\s*(?:gb|gib|гб|гиб)$)"));
        const int mib = capacity.match(value).captured(1).toInt() * 1024;
        if (field == "minimum system ram" || field == "минимум озу системы")
            output.requirements.totalMiB = mib;
        if (field == "minimum vram" || field == "минимум видеопамяти")
            output.requirements.videoMiB = mib;
        if (field == "minimum cpu" || field == "минимальный процессор")
            output.requirements.cpu = value;
        if (field == "minimum gpu" || field == "минимальная видеокарта")
            output.requirements.gpu = value;

        QString amount;
        if ((field == "minimum client ram" || field == "client java ram recommended" || field == "recommended client ram" ||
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
        output.contradicted.append("quests");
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
                               : QStringList{ "low-grind", "moderate-grind", "long-grind" };
        for (const auto& id : ids) {
            evidence.remove(id);
            output.matchedPreferences.removeAll(id);
        }
    }
    if (output.contradicted.contains("quests"))
        output.contradicted.append(QStringList{ "ru-quests", "en-quests", "quest-chapters" });
    if (output.contradicted.contains("story"))
        output.contradicted.append("full-story");
    for (const auto& id : std::as_const(output.contradicted)) {
        evidence.remove(id);
        output.matchedPreferences.removeAll(id);
    }
    output.contradicted.removeDuplicates();
    for (const auto& group : { QStringList{ "easy", "medium", "challenging" },
                               QStringList{ "low-grind", "moderate-grind", "long-grind" } }) {
        const bool difficult = group.contains("challenging") && output.project.categoryIds.contains("challenging") &&
                               !conflicts.contains("difficulty");
        if (difficult || std::any_of(group.begin(), group.end(), [&](const QString& id) { return evidence.contains(id); })) {
            for (const auto& id : group) {
                if (!evidence.contains(id) && !(difficult && id == "challenging") && output.matchedPreferences.removeAll(id))
                    output.contradicted.append(id);
            }
        }
    }
    if (!memoryConflict) {
        static const QRegularExpression lowerBound(QStringLiteral(R"(^(\d+(?:[.,]\d+)?))"));
        output.requirements.javaMiB = qRound(lowerBound.match(memoryAmount).captured(1).replace(',', '.').toDouble() * 1024);
        output.authorMemory = memory;
        output.authorMemoryAmount = memoryAmount;
    }
    for (const auto& id : std::as_const(output.matchedPreferences)) {
        if (evidence.contains(id))
            output.authorEvidence.insert(id, evidence.value(id));
    }
    for (const auto& id : { "easy", "medium", "challenging", "ru-quests", "en-quests" }) {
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

struct PreferenceGroup {
    int weight;
    QStringList ids;
    bool alternatives = false;
};

const QList<PreferenceGroup> groups{
    { primaryWeight, genres, true },
    { secondaryWeight, experiences },
    { 15, { "end-goal", "full-story", "quest-chapters", "skills", "open-progression" } },
    { detailWeight, { "easy", "medium", "challenging" }, true },
    { 8, { "bosses", "new-combat", "realistic-survival", "automation", "building" } },
    { 5, { "open-world", "custom-map", "worldgen", "dungeons", "skyblock" } },
    { 4, { "medieval", "fantasy", "post-apocalyptic", "modern" } },
    { 3, { "low-grind", "moderate-grind", "long-grind" }, true },
    { 3, { "ru-quests", "en-quests" } },
    { 1, { "mods-0", "mods-50", "mods-150", "mods-300" }, true }
};

// Compare only published requirements. A different model name says nothing about relative speed.
int compareHardware(Recommendation& candidate, const Hardware& pc)
{
    const auto& need = candidate.requirements;
    auto& notes = candidate.hardwareNotes;
    notes.clear();
    int known = 0;
    bool shortfall = false;
    auto capacity = [&](const QString& name, int have, int requested) {
        if (have <= 0 || requested <= 0)
            return;
        ++known;
        shortfall |= have < requested;
        notes.append(QObject::tr("%1 · %2 МиБ, автор указал %3 МиБ · %4")
                         .arg(name).arg(have).arg(requested).arg(have < requested ? QObject::tr("ниже") : QObject::tr("достаточно")));
    };
    capacity(QObject::tr("ОЗУ системы"), pc.totalMiB, need.totalMiB);
    capacity(QObject::tr("Доступно Java"), pc.javaMiB, need.javaMiB);
    capacity(QObject::tr("Выделенная видеопамять"), pc.videoMiB, need.videoMiB);
    for (const auto& model : { qMakePair(pc.cpu, need.cpu), qMakePair(pc.gpu, need.gpu) }) {
        if (!model.second.isEmpty() && model.first.simplified().compare(model.second.simplified(), Qt::CaseInsensitive) == 0) {
            ++known;
            notes.append(QObject::tr("Совпадает с моделью автора · %1").arg(model.first));
        }
    }
    if (known < 5)
        notes.append(QObject::tr("Для полной оценки ПК недостаточно сопоставимых данных."));
    return shortfall ? -100 : known * 20;
}

void score(Recommendation& candidate, const Filters& filters)
{
    auto& rank = candidate.relevance;
    if (!filters.text.isEmpty())
        return;
    rank = {};
    const auto& pc = filters.hardware;
    int fit = 0;
    if (pc.totalMiB || pc.javaMiB || pc.videoMiB || !pc.cpu.isEmpty() || !pc.gpu.isEmpty())
        fit = compareHardware(candidate, pc);
    if (filters.preferences.isEmpty()) {
        rank.weighted = qMin(0, fit * 20);
        rank.coverage = qMax(0, fit / 20);
        return;
    }

    candidate.confirmedPreferences.clear();
    candidate.unknown.clear();
    candidate.relatedThemes.clear();
    candidate.contradicted.removeIf([&](const QString& id) { return !filters.preferences.contains(id); });
    for (const auto& id : candidate.matchedPreferences) {
        if (candidate.authorEvidence.contains(id) || id.startsWith("mods-") ||
            (!genres.contains(id) && candidate.project.categoryIds.contains(id)))
            candidate.confirmedPreferences.append(id);
        else
            candidate.relatedThemes.append(id);
    }
    PreferenceScore preferenceScore;
    int active = 0;
    const bool hardcore = filters.preferences.contains("hardcore") && filters.preferences.contains("survival");
    for (const auto& group : groups) {
        int count = 0;
        int sum = 0;
        int best = -100;
        for (const auto& id : group.ids) {
            if (!filters.preferences.contains(id))
                continue;
            const int value = candidate.confirmedPreferences.contains(id) ? 100 :
                              candidate.relatedThemes.contains(id) ? 45 : candidate.contradicted.contains(id) ? -50 : 0;
            if (value == 0) {
                candidate.unknown.append(id);
                continue;
            }
            ++count;
            sum += value;
            best = qMax(best, value);
        }
        active += hasAny(filters.preferences, group.ids);
        if (!count)
            continue;
        const int value = group.alternatives && !(hardcore && group.ids == genres) ? best : sum / count;
        preferenceScore.add(group.weight, value);
        ++rank.coverage;
        rank.support += value == 100 ? 3 : value > 0 ? 1 : -2;
    }
    // Fit only uses known groups. Keep evidence strength and coverage separate.
    rank.weighted = preferenceScore.normalized();
    rank.coverage = active ? rank.coverage * 100 / active : 0;
    rank.weighted += qMin(0, fit * 20);
    rank.coverage += qMax(0, fit / 20);
    const auto& matched = candidate.matchedPreferences;
    const bool genreOK = !hasAny(filters.preferences, genres) ||
                         (hardcore ? candidate.authorEvidence.contains("hardcore") : hasAny(matched, genres));
    const auto confirmed = candidate.confirmedPreferences.size();
    const bool supported = confirmed >= 2 || (confirmed && (active == 1 || !candidate.relatedThemes.isEmpty()));
    if (!genreOK || matched.isEmpty() || !preferenceScore.positive() || rank.support <= 0)
        rank.tier = RelevanceTier::Unrelated;
    else if (supported && candidate.contradicted.isEmpty() && fit >= 0)
        rank.tier = RelevanceTier::Recommended;
    else
        rank.tier = RelevanceTier::Partial;
}

}  // namespace

namespace {
QStringList words(QString text)
{
    static const QRegularExpression separator(QStringLiteral(R"([^\p{L}\p{N}]+)"));
    return text.toCaseFolded().split(separator, Qt::SkipEmptyParts);
}

QString canonical(const QString& word)
{
    static const QHash<QString, QString> aliases{
        { "рпг", "rpg" }, { "ролевая", "rpg" }, { "квесты", "quests" }, { "квестами", "quests" },
        { "квестов", "quests" }, { "заданиями", "quests" }, { "quest", "quests" }, { "сюжет", "story" },
        { "сюжетом", "story" }, { "storyline", "story" }, { "магия", "magic" }, { "магией", "magic" },
        { "технологические", "technology" }, { "технологическая", "technology" }, { "технические", "technology" },
        { "сборка", "" }, { "prominense", "prominence" },
        { "технологии", "technology" }, { "техническая", "technology" }, { "tech", "technology" },
        { "автоматизация", "automation" }, { "выживание", "survival" }, { "хоррор", "horror" },
        { "ужасы", "horror" }, { "средневековье", "medieval" }, { "фэнтези", "fantasy" },
        { "приключения", "adventure" }, { "ваниль", "vanilla" }, { "зомби", "zombie" },
        { "атм", "atm" }, { "майнкрафт", "minecraft" }, { "криэйт", "create" },
        { "с", "" }, { "со", "" }, { "и", "" }, { "with", "" }, { "and", "" }, { "сборки", "" }
    };
    return aliases.value(word, word);
}

QStringList terms(const QString& text)
{
    QStringList result;
    for (const auto& word : words(text)) {
        const auto token = canonical(word);
        if (!token.isEmpty())
            result.append(token);
    }
    return result;
}

QString knownTitle(const QString& text)
{
    static const QHash<QString, QString> titles{
        { "atm", "All the Mods" }, { "атм", "All the Mods" }, { "all the mods", "All the Mods" },
        { "bmc", "Better Minecraft" }, { "better minecraft", "Better Minecraft" }, { "better mc", "Better Minecraft" },
        { "prominense", "Prominence" }, { "prominence", "Prominence" }
    };
    return titles.value(text.simplified().toCaseFolded());
}

QList<SearchRoute> textRoutes(const QString& text)
{
    QList<SearchRoute> routes;
    auto add = [&](const QString& query, const QStringList& cats = {}) {
        const SearchRoute route{ query, cats };
        if (!query.isEmpty() && !routes.contains(route))
            routes.append(route);
    };
    const auto tokens = terms(text);
    const auto title = knownTitle(text);
    if (!title.isEmpty()) {
        add(title);
        if (title == "Better Minecraft")
            add("Better MC");
        return routes;
    }
    add(text.simplified());
    add(tokens.join(' '));
    if (tokens.contains("quests") && tokens.size() > 1)
        add(tokens.first(), { "quests" });
    if (tokens.size() == 1) {
        const auto word = tokens.first();
        if (word == "technology")
            add("tech");
        if (word.size() >= 6)
            add(word.left(word.size() / 2 + 1));
    } else if (!tokens.isEmpty()) {
        add(tokens.first());
        add(tokens.last());
    }
    return routes;
}

// One insertion, deletion, substitution or adjacent transposition in a title word.
bool closeWord(QStringView a, QStringView b)
{
    if (a.size() < 4 || qAbs(a.size() - b.size()) > 1)
        return false;
    if (a.size() > b.size())
        std::swap(a, b);
    qsizetype i = 0;
    while (i < a.size() && a[i] == b[i])
        ++i;
    if (a.size() != b.size())
        return a.mid(i) == b.mid(i + 1);
    return i == a.size() || a.mid(i + 1) == b.mid(i + 1) ||
           (i + 1 < a.size() && a[i] == b[i + 1] && a[i + 1] == b[i] && a.mid(i + 2) == b.mid(i + 2));
}

int textScore(const ModPlatform::IndexedPack& pack, const QString& text, const QString& body)
{
    const auto title = words(pack.name);
    const auto known = knownTitle(text);
    const auto phrase = known.isEmpty() ? words(text).join(' ') : known.toCaseFolded();
    if (phrase.isEmpty())
        return 0;
    if (title.join(' ') == phrase)
        return 1000;
    // A mention, matching initials or an isolated acronym cannot identify a named series.
    if (!known.isEmpty()) {
        static const QHash<QString, QRegularExpression> editions{
            { "All the Mods", QRegularExpression("^all the mods [0-9]+$") },
            // Unrelated projects also use the bare title "Better MC".
            { "Better Minecraft", QRegularExpression("^better (?:mc|minecraft)(?: (?:forge|fabric|neoforge))? bmc[0-9]+$") },
            { "Prominence", QRegularExpression("^prominence(?: ii| i| 2)?(?: hasturian era| classic)?$") }
        };
        return editions.value(known).match(title.join(' ')).hasMatch() ? 925 : 0;
    }
    const bool abbreviation = text.trimmed().size() <= 4 && text == text.toUpper() && !text.contains(' ');
    if (title.contains(phrase))
        return 950;
    if (!abbreviation && title.join(' ').contains(phrase) && phrase.size() >= 3)
        return 900;
    const auto tokens = terms(text);
    if (tokens.isEmpty())
        return 0;
    QString initials;
    for (const auto& word : title)
        initials += word.front();
    if (abbreviation && phrase.size() >= 3 && initials == phrase)
        return 800;
    const auto names = terms(pack.name);
    const auto summary = terms(pack.description + " " + pack.categoryIds.join(' '));
    const auto details = tokens.size() > 1 ? terms(body.left(8192)) : QStringList{};
    int points = 0;
    for (const auto& word : tokens) {
        if (names.contains(word))
            points += 70;
        else if (std::any_of(title.begin(), title.end(), [&](const QString& part) { return closeWord(word, part); }))
            points += 55;
        else if (summary.contains(word))
            points += 35;
        else if (tokens.size() > 1 && word.size() >= 3 && details.contains(word))
            points += 10;
        else
            return 0;
    }
    return points / tokens.size();
}

QString broadTerms(const Filters& filters, QHash<QString, QString>& terms)
{
    // Select by importance, independently of the order in which chips were clicked.
    static const QList<QPair<QString, QString>> topics{
        { "rpg", "RPG" }, { "technology", "technology" }, { "horror", "horror" },
        { "vanilla-plus", "Vanilla+" }, { "magic", "magic" }, { "hardcore", "hardcore" }, { "survival", "survival" },
        { "story", "story" }, { "full-story", "story" }, { "quests", "quests" }, { "quest-chapters", "quests" },
        { "adventure", "adventure" }, { "sandbox", "sandbox" }, { "character-progression", "progression" },
        { "automation", "automation" }, { "bosses", "bosses" }, { "new-combat", "combat" },
        { "realistic-survival", "survival" }, { "building", "building" }, { "skills", "skills" },
        { "skyblock", "skyblock" }, { "dungeons", "dungeons" }, { "open-world", "open world" },
        { "custom-map", "custom map" }, { "worldgen", "worldgen" }, { "open-progression", "progression" },
        { "end-goal", "endgame" }, { "ru-quests", "quests" }, { "en-quests", "quests" },
        { "long-grind", "progression" }, { "low-grind", "Cozy" }
    };
    QStringList keywords;
    for (const auto& [id, term] : topics) {
        terms.insert(id, term);
        if (keywords.size() < 3 && filters.preferences.contains(id) && !keywords.contains(term))
            keywords.append(term);
    }
    if (keywords.removeAll("Cozy"))
        keywords.prepend("Cozy");
    // Keep a distinctive theme or difficulty ahead of generic progression.
    static const QList<QPair<QString, QString>> modifiers{
        { "post-apocalyptic", "Post apocalyptic" }, { "medieval", "Medieval" }, { "fantasy", "Fantasy" },
        { "challenging", "Expert" }, { "easy", "Cozy" }, { "modern", "Modern" }
    };
    for (const auto& [id, term] : modifiers)
        terms.insert(id, term);
    for (const auto& [id, term] : modifiers) {
        if (filters.preferences.contains(id) && !keywords.contains(term) &&
            (keywords.size() < 3 || keywords.last() == "endgame")) {
            keywords.prepend(term);
            break;
        }
    }
    // Generic quest/story keywords cannot specify language, chapters or completeness.
    for (const auto* id : { "ru-quests", "en-quests", "full-story", "quest-chapters", "low-grind", "long-grind", "new-combat", "realistic-survival", "open-progression" })
        terms.remove(id);
    return keywords.mid(0, 3).join(' ');
}
}  // namespace

CurseForgeSearch thematicSearch(const Filters& filters, bool refined)
{
    CurseForgeSearch result;
    if (!refined) {
        result.text = broadTerms(filters, result.termByPreference);
        return result;
    }

    result.version = filters.version;
    // IDs and slugs emitted by the public Minecraft Modpacks catalog.
    for (const auto& [loader, id] : QList<QPair<ModPlatform::ModLoaderType, QString>>{
             { ModPlatform::Forge, "1" }, { ModPlatform::Fabric, "4" },
             { ModPlatform::Quilt, "5" }, { ModPlatform::NeoForge, "6" } }) {
        if (filters.loader.testFlag(loader))
            result.loaderIds.append(id);
    }
    static const QList<QPair<QString, QString>> categories{
        { "rpg", "adventure-and-rpg" }, { "technology", "tech" }, { "vanilla-plus", "vanilla" },
        { "horror", "horror" }, { "magic", "magic" }, { "hardcore", "hardcore" },
        { "quests", "quests" }, { "adventure", "adventure-and-rpg" }, { "custom-map", "map-based" },
        { "skyblock", "skyblock" }, { "challenging", "expert" }
    };
    const auto& selected = filters.preferences;
    for (const auto& [id, category] : categories) {
        if (!selected.contains(id))
            continue;
        result.categoryByPreference.insert(id, category);
        // More simultaneous categories frequently yielded no packs. Offer the rest in preview.
        if (result.categories.size() < 2 && !result.categories.contains(category))
            result.categories.append(category);
    }

    // Keep phrases intact. Extra words also narrow the catalog even with matching tags.
    const bool skills = selected.contains("skills") && selected.contains("character-progression");
    const QList<QPair<QString, QString>> phrases{
        { "post-apocalyptic", "Post apocalyptic" }, { "medieval", "Medieval" }, { "fantasy", "fantasy" },
        { "modern", "Modern" }, { "easy", "Cozy" }, { "low-grind", "Cozy" }, { "challenging", "Expert" },
        { "rpg", "RPG" }, { "technology", "technology" }, { "vanilla-plus", "Vanilla+" },
        { "realistic-survival", "realistic survival" }, { "survival", "survival" }, { "horror", "horror" },
        { "magic", "magic" }, { "hardcore", "hardcore" }, { "skyblock", "skyblock" },
        { "story", "story" }, { "full-story", "story" }, { "adventure", "adventure" }, { "sandbox", "sandbox" },
        { "ru-quests", "Russian quests" }, { "en-quests", "English quests" },
        { "quests", "quests" }, { "quest-chapters", "quests" }, { "automation", "automation" },
        { "building", "building" }, { "bosses", "bosses" }, { "new-combat", "combat" },
        { "skills", skills ? "skill progression" : "skills" },
        { "character-progression", skills ? "skill progression" : "progression" },
        { "end-goal", "endgame" }, { "open-progression", "open progression" },
        { "open-world", "open world" }, { "dungeons", "dungeons" }, { "worldgen", "world generation" },
        { "custom-map", "custom map" }, { "long-grind", "progression" }
    };
    constexpr int wordLimit = 5;
    QStringList words;
    QStringList redundant;
    for (const auto& [id, term] : phrases) {
        if (!selected.contains(id))
            continue;
        result.termByPreference.insert(id, term);
        const auto parts = term.split(' ');
        if (words.size() + parts.size() > wordLimit || std::any_of(parts.begin(), parts.end(), [&](const QString& part) {
                return words.contains(part, Qt::CaseInsensitive);
            }))
            continue;
        // Reserve the last word for a feature not already covered by a category.
        if (words.size() == wordLimit - 1 && result.categories.contains(term.toLower())) {
            redundant.append(term);
            continue;
        }
        words.append(parts);
    }
    if (words.size() < wordLimit && !redundant.isEmpty())
        words.append(redundant.first());
    result.text = words.join(' ');
    // These are only approximations. A size band is not equivalent to a mod count either.
    for (const auto* id : { "full-story", "quest-chapters", "low-grind", "long-grind", "new-combat" })
        result.termByPreference.remove(id);
    return result;
}

QStringList CurseForgeSearch::omitted(const QStringList& preferences) const
{
    const QString padded = " " + text.simplified() + " ";
    QStringList missing;
    for (const auto& id : preferences) {
        const auto term = termByPreference.value(id);
        if (!categories.contains(categoryByPreference.value(id)) &&
            (term.isEmpty() || !padded.contains(" " + term + " ", Qt::CaseInsensitive)))
            missing.append(id);
    }
    return missing;
}

QUrl CurseForgeSearch::url() const
{
    QByteArray url("https://www.curseforge.com/minecraft/search?class=modpacks&page=1&pageSize=20&sortBy=relevancy");
    auto append = [&](const QByteArray& name, const QString& value) {
        if (!value.isEmpty())
            url += "&" + name + "=" + QUrl::toPercentEncoding(value);
    };
    append("search", text.trimmed());
    append("categories", categories.join(','));
    append("version", version);
    append("gameVersionTypeId", loaderIds.join(','));
    return QUrl::fromEncoded(url);
}

QUrl externalSearch(const Filters& filters, bool google)
{
    CurseForgeSearch search;
    search.text = filters.text.trimmed();
    if (search.text.isEmpty()) {
        search = thematicSearch(filters, false);
    } else {
        const auto title = knownTitle(search.text);
        // CurseForge indexes the numbered Better MC editions under BMC.
        if (title == "Better Minecraft" && !google)
            search.text = "BMC";
        else if (!title.isEmpty())
            search.text = title;
    }
    if (google)
        return QUrl::fromEncoded("https://www.google.com/search?q=" +
                                 QUrl::toPercentEncoding("site:curseforge.com/minecraft/modpacks " + search.text));
    return search.url();
}

QList<SearchRoute> searchPlan(const Filters& filters)
{
    QList<SearchRoute> routes;
    const auto& preferences = filters.preferences;
    if (!filters.text.isEmpty())
        return textRoutes(filters.text);
    if (preferences.contains("rpg")) {
        if (preferences.contains("end-goal")) {
            routes.append({ "rpg final boss", {}, false });
            routes.append({ "rpg campaign", { "quests" }, false });
        }
        if (preferences.contains("custom-map"))
            routes.append({ "rpg custom map", {}, false });
        if (preferences.contains("ru-quests"))
            routes.append({ "рпг квесты", {}, false });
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
        if (preferences.contains("quest-chapters"))
            routes.append({ "chapters", { genre }, false });
        if (preferences.contains("long-grind")) {
            routes.append({ "expert", { genre }, false });
            routes.append({ "progression", { genre }, false });
        }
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
        if (preferences.contains("easy")) {
            routes.append({ "cozy vanilla", {}, false });
            routes.append({ "relaxing vanilla", {}, false });
        }
        if (preferences.contains("low-grind"))
            routes.append({ "vanilla simplified", {}, false });
        routes.append({ "vanilla plus", {}, false });
        routes.append({ "vanilla+", {}, true });
    }
    if (preferences.contains("horror") && preferences.contains("post-apocalyptic")) {
        routes.append({ "apocalypse horror", {}, false });
        routes.append({ "post apocalyptic horror", {}, false });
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
    static const QList<QPair<QString, QString>> topics{
        { "full-story", "story campaign" }, { "worldgen", "world generation" }, { "custom-map", "custom map" },
        { "ru-quests", "квесты" }, { "en-quests", "quests" }, { "quest-chapters", "quest chapters" },
        { "long-grind", "progression" }, { "skills", "skill tree" }, { "open-progression", "open ended" },
        { "end-goal", "end goal" }, { "skyblock", "skyblock" }, { "new-combat", "combat" },
        { "realistic-survival", "realistic survival" }, { "post-apocalyptic", "apocalypse" }
    };
    for (const auto& [id, topic] : topics) {
        if (preferences.contains(id) && routes.size() < 5)
            routes.append({ topic, {}, true });
    }
    if (routes.isEmpty()) {
        for (const auto& id : preferences) {
            if (routes.size() < 4 && !id.startsWith("mods-"))
                routes.append({ QString(id).replace('-', ' '), {}, false });
        }
        if (routes.isEmpty())
            routes.append({ {}, {}, false });
        routes.append({ {}, {}, true });
    }
    if (preferences.contains("easy") && !preferences.contains("vanilla-plus"))
        routes.append({ "cozy", {}, false });
    if (preferences.contains("low-grind") && !hasAny(preferences, genres))
        routes.append({ "reduced grind", {}, false });
    if (preferences.contains("challenging"))
        routes.append({ "expert", { "challenging" }, false });
    if (std::all_of(routes.cbegin(), routes.cend(), [](const auto& route) { return route.recentlyUpdated; })) {
        auto relevant = routes.front();
        relevant.recentlyUpdated = false;
        routes.prepend(relevant);
    }
    if (routes.size() == 1 && !routes.first().recentlyUpdated) {
        auto recent = routes.first();
        recent.recentlyUpdated = true;
        routes.append(recent);
    }
    if (routes.size() > 8) {
        // Keep a route for each genre even when several RPG refinements were selected.
        QList<SearchRoute> balanced;
        for (const auto& genre : genres) {
            if (!preferences.contains(genre) || (genre == "survival" && preferences.contains("hardcore")))
                continue;
            const auto term = genre == "vanilla-plus" ? QStringLiteral("vanilla plus") : genre;
            const auto route = std::find_if(routes.begin(), routes.end(), [&](const auto& entry) {
                return entry.categories.contains(genre) || entry.query.contains(term);
            });
            if (route != routes.end())
                balanced.append(*route);
        }
        for (const auto& entry : std::as_const(routes)) {
            if (balanced.size() < 8 && !balanced.contains(entry))
                balanced.append(entry);
        }
        return balanced;
    }
    return routes;
}

int candidatesPerRoute(qsizetype routeCount)
{
    return routeCount == 0 ? ResourceAPI::SearchPageSize
                           : qMin(ResourceAPI::SearchPageSize, static_cast<int>(150 / routeCount));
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
    // Title hints can suggest a theme, never prove a difficulty, language or story.
    QHash<QString, QString> hints;
    extractEvidence(project.name.left(160) + " modpack", genres, hints, result.hints);
    for (const auto& pair : { QStringList{ "easy", "challenging" }, QStringList{ "low-grind", "long-grind" } }) {
        if (result.hints.contains(pair.first()) && result.hints.contains(pair.last())) {
            for (const auto& id : pair)
                result.hints.remove(id);
        }
    }

    if (!body.isEmpty())
        result.details = ProjectDetails{ body, {} };
    result.matchedPreferences.removeIf([&](const QString& id) {
        return !project.categoryIds.contains(id) && !result.authorEvidence.contains(id) && !hints.contains(id) && !result.hints.contains(id);
    });
    if (!filters.text.isEmpty()) {
        result.relevance.weighted = textScore(project, filters.text, body);
        if (!result.relevance.weighted)
            result.relevance.tier = RelevanceTier::Unrelated;
    } else {
        score(result, filters);
    }
    return result;
}

void shortlist(QList<Recommendation>& candidates, const Filters& filters)
{
    const bool compositionOnly = !filters.preferences.isEmpty() &&
        std::all_of(filters.preferences.cbegin(), filters.preferences.cend(), [](const QString& id) { return id.startsWith("mods-"); });
    if (!compositionOnly)
        candidates.removeIf([](const auto& candidate) { return candidate.relevance.tier == RelevanceTier::Unrelated; });
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const auto& a, const auto& b) { return a.relevance.score() > b.relevance.score(); });
    // Only five partial matches are displayed. Allow a few failed file checks.
    int partial = 0;
    candidates.removeIf([&](const auto& candidate) {
        return candidate.relevance.tier == RelevanceTier::Partial && ++partial > 8;
    });
    if (filters.text.isEmpty() && candidates.size() > ResourceAPI::SearchPageSize)
        candidates.resize(ResourceAPI::SearchPageSize);
}

void sortRecommendations(QList<Recommendation>& results)
{
    std::stable_sort(results.begin(), results.end(), [](const auto& a, const auto& b) {
        if (a.relevance.score() != b.relevance.score())
            return a.relevance.score() > b.relevance.score();
        return a.relevance.tier != RelevanceTier::Browse && a.file.date > b.file.date;
    });
    // A byte-identical release across providers is conclusive. Titles and slugs are not.
    QHash<QString, ModPlatform::ResourceProvider> origins;
    results.removeIf([&](const Recommendation& result) {
        const auto& file = result.file;
        if (!packHash.match(file.hash).hasMatch() || file.hashType != (file.hash.size() == 128 ? "sha512" : "sha1"))
            return false;
        const auto digest = file.hash.toLower();
        if (origins.contains(digest))
            return origins.value(digest) != result.project.provider;
        origins.insert(digest, result.project.provider);
        return false;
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
        if (!usableFile(file, project.provider) || file.addonId != project.addonId || file.mcVersion.isEmpty() ||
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
    if (useCache && project.provider == ModPlatform::ResourceProvider::MODRINTH)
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
        for (const auto& id : filters.preferences) {
            if (id.startsWith("mods-") && id != bucket)
                result.contradicted.append(id);
        }
        if (filters.preferences.contains(bucket) && !result.matchedPreferences.contains(bucket))
            result.matchedPreferences.append(bucket);
    }
    score(result, filters);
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
    m_running.reset();
    if (m_cancelled)
        m_cancelled->store(true);
    if (!m_job)
        return;
    disconnect(m_job.get(), nullptr, this, nullptr);
    m_job->abort();
    m_job.reset();
}

void Catalog::search(const Filters& filters, int offset)
{
    if (m_running && *m_running == filters && offset == m_requestedOffset)
        return;
    cancel();
    m_running = filters;
    m_requestedOffset = offset;
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    if (offset == 0) {
        m_inspected.clear();
        m_remaining.clear();
        m_nextOffset = 0;
        m_publishedProjects.clear();
    }
    m_pendingInspected.clear();
    m_batch.clear();
    m_batchProjects.clear();
    m_expansions = 0;
    m_incomplete = false;
    m_roundOffset = m_nextOffset;
    m_pendingRemaining = m_remaining;
    if (m_pendingRemaining.isEmpty()) {
        searchRound(filters, m_nextOffset);
    } else {
        // Resume the same merged text page before moving any remote cursor.
        m_roundOffset -= ResourceAPI::SearchPageSize;
        verify(std::exchange(m_pendingRemaining, {}), filters, m_remoteMore, false);
    }
}

void Catalog::searchRound(const Filters& filters, int offset)
{
    emit progress(tr("Ищем в Modrinth · этап %1 из 3").arg(m_expansions + 1));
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
        if (filters.order == Order::Downloads)
            args.sorting = ResourceAPI::SortingMethod{ 2, "downloads", {} };
        else if (route.recentlyUpdated || filters.order == Order::Updated)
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
            if (request.action->replyStatusCode() == 429) {
                failRound(tr("Достигнут лимит запросов Modrinth. Повторите поиск позже."));
                return;
            }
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
                if (id.isEmpty() || seen.contains(id) || m_inspected.contains(id) || m_pendingInspected.contains(id) ||
                    m_publishedProjects.contains(id) || m_batchProjects.contains(id))
                    continue;
                seen.insert(id);
                m_pendingInspected.insert(id);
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
    emit progress(tr("Сравниваем описания · %1 сборок").arg(projects.size()));
    QList<QPair<MetaEntryPtr, Net::Request::Ptr>> requests;
    m_job = makeShared<NetJob>(tr("Чтение описаний Modrinth"), APPLICATION->network());
    m_job->setAskRetry(false);
    for (qsizetype i = 0; i < ids.size(); i += 75) {
        const QUrl url(ModrinthAPI::getMultipleModInfoURL(ids.mid(i, 75)));
        auto entry = entryFor(url);
        auto action = Net::ApiRequest::makeCached(url, entry);
        m_job->addNetAction(action);
        requests.append(qMakePair(entry, action));
    }
    connect(m_job.get(), &Task::finished, this, [this, projects, filters, more, incomplete, requests] {
        QList<QByteArray> data;
        for (const auto& [entry, action] : requests) {
            if (action->replyStatusCode() == 429) {
                failRound(tr("Достигнут лимит запросов Modrinth. Повторите поиск позже."));
                return;
            }
            if (action->wasSuccessful())
                data.append(readEntry(entry));
        }
        using Batch = QPair<QList<Recommendation>, bool>;
        auto* watcher = new QFutureWatcher<Batch>(this);
        connect(watcher, &QFutureWatcher<Batch>::finished, this, [this, watcher, filters, more, incomplete, generation = m_searchGeneration] {
            watcher->deleteLater();
            if (generation != m_searchGeneration)
                return;
            auto batch = watcher->result();
            verify(std::move(batch.first), filters, more, incomplete || batch.second);
        });
        watcher->setFuture(QtConcurrent::run([projects, filters, data, cancelled = m_cancelled]() -> Batch {
            QHash<QString, ProjectDetails> details;
            QHash<QString, qint64> sortKeys;
            for (const auto& bytes : data) {
                for (const auto& record : QJsonDocument::fromJson(bytes).array()) {
                    if (cancelled->load())
                        return {};
                    const auto item = record.toObject();
                    const auto id = item.value("id").toString();
                    details.insert(id, readProjectDetails(item));
                    if (filters.order == Order::Downloads)
                        sortKeys.insert(id, item.value("downloads").toInteger());
                    if (filters.order == Order::Updated)
                        sortKeys.insert(id, QDateTime::fromString(item.value("updated").toString(), Qt::ISODate).toMSecsSinceEpoch());
                }
            }
            QList<Recommendation> candidates;
            for (const auto& project : projects) {
                if (cancelled->load())
                    return {};
                const auto found = details.constFind(project.addonId.toString());
                auto candidate = assessProject(project, filters, found != details.cend() ? found->body : QString());
                if (found != details.cend())
                    candidate.details = *found;
                candidate.relevance.sortKey = sortKeys.value(project.addonId.toString());
                candidates.append(std::move(candidate));
            }
            shortlist(candidates, filters);
            return { std::move(candidates), details.size() < projects.size() };
        }));
    });
    m_job->start();
}

void Catalog::verify(QList<Recommendation> candidates, const Filters& filters, bool more, bool incomplete)
{
    if (candidates.isEmpty()) {
        finishRound({}, filters, more, incomplete);
        return;
    }

    if (candidates.size() > ResourceAPI::SearchPageSize) {
        m_pendingRemaining = candidates.mid(ResourceAPI::SearchPageSize);
        candidates.resize(ResourceAPI::SearchPageSize);
    }
    emit progress(tr("Проверяем совместимость · %1 сборок").arg(candidates.size()));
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
        bool rateLimited = false;
        QList<Recommendation> results;
        for (auto& item : pending) {
            if (!item.action->wasSuccessful()) {
                rateLimited |= item.action->replyStatusCode() == 429;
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
            failRound(rateLimited ? tr("Достигнут лимит запросов Modrinth. Повторите поиск позже.")
                                  : tr("Не удалось проверить версии сборок Modrinth."));
            return;
        }
        if (rateLimited)
            m_expansions = 2; // Never auto-fetch another page after HTTP 429.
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
        return result.relevance.tier >= RelevanceTier::Recommended;
    });
    if (more && m_pendingRemaining.isEmpty() && m_expansions < 2 && (!filters.preferences.isEmpty() || !filters.text.isEmpty()) && confirmed < targetRecommendations) {
        ++m_expansions;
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
    if (!m_expansions || m_batch.isEmpty()) {
        m_running.reset();
        emit failed(message);
        return;
    }
    // Preserve the completed round and retry the failed offset on explicit continuation.
    m_nextOffset = m_roundOffset;
    publishResults(true, true);
}

void Catalog::publishResults(bool more, bool incomplete)
{
    m_remaining = std::move(m_pendingRemaining);
    m_remoteMore = more;
    m_inspected.unite(m_pendingInspected);
    sortRecommendations(m_batch);
    for (const auto& result : m_batch)
        m_publishedProjects.insert(result.project.addonId.toString());
    const auto results = std::exchange(m_batch, {});
    m_running.reset();
    emit pageReady(results, more || !m_remaining.isEmpty(), incomplete);
}

}  // namespace Discover
