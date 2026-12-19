// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QDesktopServices>
#include <QDialog>
#include <QScopeGuard>
#include <QUrlQuery>
#include <QJsonArray>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QTest>

#include "ui/DiscoverPage.h"
#include "ui/PhantomVisuals.h"
#include "modplatform/modrinth/ModrinthAPI.h"

namespace {

ModPlatform::IndexedPack project()
{
    ModPlatform::IndexedPack item{};
    item.addonId = QStringLiteral("project");
    item.name = "Example";
    item.description = "Author recommendation: 6 GiB RAM";
    item.categoryIds = { "magic", "quests" };
    return item;
}

ModPlatform::IndexedVersion file(QString id, QString minecraft, ModPlatform::ModLoaderTypes loader, QString date)
{
    ModPlatform::IndexedVersion result{};
    result.addonId = QStringLiteral("project");
    result.fileId = id;
    result.fileName = "example.mrpack";
    result.downloadUrl = "https://cdn.modrinth.com/data/project/versions/" + id + "/example.mrpack";
    result.mcVersion = { minecraft };
    result.loaders = loader;
    result.date = date;
    result.hashType = "sha512";
    result.hash = QString(128, QLatin1Char('a'));
    return result;
}

class FakeCatalog final : public Discover::Catalog {
   public:
    void search(const Discover::Filters& filters, int offset) override
    {
        query = filters;
        requestedOffset = offset;
    }

    void cancel() override { cancelled = true; }

    Discover::Filters query;
    int requestedOffset = -1;
    bool cancelled = false;
};

QPushButton* action(const DiscoverPage& page, const QString& id)
{
    for (auto* button : page.findChildren<QPushButton*>()) {
        if (button->property("discoverAction").toString() == id)
            return button;
    }
    return nullptr;
}

}  // namespace

class BrowserProbe : public QObject {
    Q_OBJECT
   public:
    QList<QUrl> opened;
   public slots:
    void open(const QUrl& url) { opened.append(url); }
};

class DiscoverTest : public QObject {
    Q_OBJECT

   private slots:
    void exactFile()
    {
        const auto pack = project();
        const auto newFile = file("recent", "1.21.1", ModPlatform::Fabric, "2026-05-01");
        const auto selected = file("selected", "1.20.1", ModPlatform::Forge, "2026-03-01");
        const auto older = file("older", "1.20.1", ModPlatform::Forge, "2026-02-01");
        const auto wrongLoader = file("fabric", "1.20.1", ModPlatform::Fabric, "2026-04-01");
        const auto result = Discover::recommend(pack, { older, newFile, selected, selected, wrongLoader },
                                                { "1.20.1", ModPlatform::Forge, { "quests", "magic", "adventure" } });
        QVERIFY(result.has_value());
        QCOMPARE(result->file.fileId.toString(), QString("selected"));
        QCOMPARE(result->matchedPreferences, (QStringList{ "quests", "magic" }));
        QCOMPARE(result->confirmedPreferences, QStringList{ "quests" });
        QCOMPARE(result->requestedLoader, QString("forge"));
        QCOMPARE(result->compatibleVersions.size(), 2);
        QCOMPARE(result->compatibleVersions.at(0).fileId.toString(), QString("selected"));
        QCOMPARE(result->compatibleVersions.at(1).fileId.toString(), QString("older"));
        QVERIFY(!Discover::recommend(pack, { newFile, selected }, { "1.21.1", ModPlatform::Forge, {} }));

        auto unsafe = selected;
        unsafe.downloadUrl = "https://example.invalid/example.mrpack";
        QVERIFY(!Discover::recommend(pack, { unsafe }, {}));
        unsafe = selected;
        unsafe.hash.clear();
        QVERIFY(!Discover::recommend(pack, { unsafe }, {}));
    }

    void relevanceUsesGenreThenExperience()
    {
        const Discover::Filters query{ {}, {}, { "rpg", "character-progression", "medieval", "open-world", "bosses" } };
        auto candidate = project();
        candidate.categoryIds = { "optimization" };
        candidate.description = "Better graphics and higher performance.";
        QCOMPARE(Discover::assessProject(candidate, query).relevance.tier, Discover::RelevanceTier::Unrelated);
        candidate.categoryIds = { "adventure" };
        QCOMPARE(Discover::assessProject(candidate, query).relevance.tier, Discover::RelevanceTier::Unrelated);
        candidate.description = "No RPG mechanics. Features bosses in an open world.";
        QCOMPARE(Discover::assessProject(candidate, query).relevance.tier, Discover::RelevanceTier::Unrelated);
        candidate.description = "An RPG modpack in a medieval open world with bosses.";
        const auto genreOnly = Discover::assessProject(candidate, query);
        QCOMPARE(genreOnly.relevance.tier, Discover::RelevanceTier::Recommended);
        candidate.description = "Medieval RPG modpack with a talent tree, bosses and an open world.";
        const auto withExperience = Discover::assessProject(candidate, query);
        QCOMPARE(withExperience.relevance.tier, Discover::RelevanceTier::Recommended);
        QVERIFY(withExperience.relevance.score() > genreOnly.relevance.score());
        QCOMPARE(Discover::searchPlan(query).front().query, QString("rpg progression"));
        QVERIFY(Discover::searchPlan(query).back().recentlyUpdated);
        QList<Discover::Recommendation> mixed(10, genreOnly);
        mixed.append(withExperience);
        Discover::sortRecommendations(mixed);
        QCOMPARE(mixed.size(), 11);
        QCOMPARE(mixed.front().relevance.tier, Discover::RelevanceTier::Recommended);

        const Discover::Filters tech{ {}, {}, { "technology" } };
        candidate.categoryIds = { "technology" };
        candidate.description = "Shadows and shaders";
        QCOMPARE(Discover::assessProject(candidate, tech).relevance.tier, Discover::RelevanceTier::Partial);
        candidate.description = "Progress through factory automation.";
        QCOMPARE(Discover::assessProject(candidate, tech).relevance.tier, Discover::RelevanceTier::Recommended);
    }

    void evidenceAndCoverage()
    {
        auto pack = project();
        pack.description = "RPG modpack.";
        const Discover::Filters query{ {}, {}, { "rpg", "story", "quests", "bosses" } };
        const auto sparse = Discover::assessProject(pack, query);
        QCOMPARE(sparse.relevance.tier, Discover::RelevanceTier::Recommended);
        QCOMPARE(sparse.unknown, (QStringList{ "story", "bosses" }));
        const auto match = Discover::assessProject(pack, query, "A story-driven campaign with boss fights.");
        QCOMPARE(match.relevance.tier, Discover::RelevanceTier::Recommended);
        QVERIFY(match.authorEvidence.value("bosses").contains("boss fights"));
        const auto denied = Discover::assessProject(pack, query,
            "No quests. Without bosses.\n# Roadmap\nStory-driven campaign\n\x60\x60\x60\nBosses\n\x60\x60\x60");
        QCOMPARE(denied.matchedPreferences, QStringList{ "rpg" });

        const Discover::Filters advanced{ {}, {}, { "rpg", "medium", "low-grind", "ru-quests", "mods-300" } };
        const auto partial = Discover::assessProject(pack, advanced,
            "Средняя сложность. Минимальный гринд. Квесты переведены на русский.\nThe main story takes over 120 hours.\n350 mods");
        QCOMPARE(partial.matchedPreferences, (QStringList{ "rpg", "medium", "low-grind", "ru-quests" }));
        QCOMPARE(partial.relevance.tier, Discover::RelevanceTier::Recommended);
        const auto uncertain = Discover::assessProject(pack, advanced,
            "Russian wiki. 120 hours of development. Quests partially translated to Russian.\nDifficulty: medium\nDifficulty: hard");
        QCOMPARE(uncertain.matchedPreferences, QStringList{ "rpg" });
        auto version = file("known", "1.20.1", ModPlatform::Forge, "2026-03-01");
        version.mcVersion.append("1.21.1");
        const Discover::PackComposition composition{ "1.20.1", "forge", 320 };
        QVERIFY(!Discover::recommend(pack, { version }, { "1.21.1", ModPlatform::Forge, {} }, {}, composition));
    }

    void weightedPreferences()
    {
        auto pack = project();
        pack.categoryIds.clear();
        const Discover::Filters query{ {}, {}, { "rpg", "story", "quests", "full-story" } };
        pack.description = "RPG modpack. Full story campaign with quests.";
        const auto full = Discover::assessProject(pack, query);
        QCOMPARE(full.relevance.weighted, 10000);
        pack.description = "RPG modpack with quests.";
        const auto partial = Discover::assessProject(pack, query);
        QCOMPARE(partial.relevance.weighted, full.relevance.weighted);
        QVERIFY(partial.relevance.coverage < full.relevance.coverage);
        QVERIFY(partial.relevance.score() < full.relevance.score());
        QVERIFY(partial.unknown.contains("story"));
        pack.description = "RPG modpack. No quests. Without story.";
        const auto negative = Discover::assessProject(pack, query);
        QVERIFY(negative.contradicted.contains("full-story"));
        QCOMPARE(negative.relevance.tier, Discover::RelevanceTier::Unrelated);
        QCOMPARE(Discover::assessProject(pack, {}).relevance.tier, Discover::RelevanceTier::Browse);
        pack.description = "Tech modpack with automation and long progression.";
        QCOMPARE(Discover::assessProject(pack, { {}, {}, { "technology", "automation", "long-grind" } }).relevance.weighted, 10000);
        pack.description = "Horror modpack with custom world generation.";
        QCOMPARE(Discover::assessProject(pack, { {}, {}, { "horror", "worldgen" } }).relevance.weighted, 10000);
        pack.description = "For fans of horror. No custom world generation.";
        QCOMPARE(Discover::assessProject(pack, { {}, {}, { "horror", "worldgen" } }).relevance.tier, Discover::RelevanceTier::Unrelated);
        pack.description = "Авторская карта. Квесты на русском.";
        QCOMPARE(Discover::assessProject(pack, { {}, {}, { "custom-map", "ru-quests" } }).relevance.weighted, 10000);
        pack.description = "No custom map. Russian wiki. 300 mods.";
        QList<Discover::Recommendation> empty{ Discover::assessProject(pack, { {}, {}, { "custom-map", "ru-quests" } }) };
        Discover::shortlist(empty, { {}, {}, { "custom-map", "ru-quests" } });
        QVERIFY(empty.isEmpty());
    }

    void hardwareEvidence()
    {
        auto pack = project();
        pack.description = "Vanilla+ optimized for low-end PCs";
        const Discover::Filters query{ {}, {}, { "vanilla-plus" }, { 8192, 4096, 2048, "CPU A", "GPU B" } };
        const auto unknown = Discover::assessProject(pack, query);
        const auto fits = Discover::assessProject(pack, query,
            "Recommended client RAM: 3 GB\nMinimum system RAM: 8 GB\nMinimum VRAM: 2 GB\nMinimum CPU: CPU A\nMinimum GPU: GPU B");
        const auto heavy = Discover::assessProject(pack, query, "Recommended client RAM: 8 GB");
        QCOMPARE(fits.relevance.weighted, 10000);
        QVERIFY(fits.relevance.score() > unknown.relevance.score());
        QVERIFY(unknown.relevance.score() > heavy.relevance.score());
        QCOMPARE(heavy.relevance.tier, Discover::RelevanceTier::Partial);
        QVERIFY(!heavy.hardwareNotes.isEmpty());
        auto hardwareOnly = query;
        hardwareOnly.preferences.clear();
        const auto heavyWithoutGenre = Discover::assessProject(pack, hardwareOnly, "Recommended client RAM: 8 GB");
        QCOMPARE(heavyWithoutGenre.relevance.tier, Discover::RelevanceTier::Browse);
        QVERIFY(heavyWithoutGenre.relevance.score() < Discover::assessProject(pack, hardwareOnly).relevance.score());
    }

    void isolatedProviderFixtures()
    {
        auto pack = project();
        pack.description = "Magic modpack with quests";
        const Discover::Filters query{ {}, {}, { "magic", "quests" } };
        auto first = Discover::assessProject(pack, query);
        pack.provider = ModPlatform::ResourceProvider::FLAME;
        pack.addonId = 123;
        auto archive = file("321", "1.20.1", ModPlatform::Forge, "2026-03-01");
        archive.addonId = pack.addonId;
        archive.fileName = "fixture.zip";
        archive.downloadUrl = "https://edge.forgecdn.net/files/fixture.zip";
        archive.hashType = "sha1";
        archive.hash = QString(40, 'a');
        const auto verified = Discover::recommend(pack, { archive }, query);
        QVERIFY(verified);
        QVERIFY(!Discover::recommend(pack, { archive }, { "1.20.1", ModPlatform::Fabric, {} }));
        archive.downloadUrl.clear();
        QVERIFY(!Discover::recommend(pack, { archive }, query));
        auto second = *verified;
        QCOMPARE(first.relevance.weighted, second.relevance.weighted);
        first.file.hashType = second.file.hashType = "sha1";
        first.file.hash = second.file.hash = QString(40, 'a');
        QList<Discover::Recommendation> results{ first, second };
        Discover::sortRecommendations(results);
        QCOMPARE(results.size(), 1);
        second.file.hash = QString(40, 'b');
        results.append(second);
        Discover::sortRecommendations(results);
        QCOMPARE(results.size(), 2);
    }

    void unavailableCatalogAndRestart()
    {
        class OfflineCatalog final : public Discover::Catalog {
           public:
            using Catalog::finishRound;
            void searchRound(const Discover::Filters&, int) override {}
        } catalog;
        const Discover::Filters query{ {}, {}, { "quests" } };
        catalog.search(query, 0);
        catalog.finishRound({}, query, true, false);
        catalog.cancel();
        QList<Discover::Recommendation> received;
        int emitted = 0;
        connect(&catalog, &Discover::Catalog::pageReady, this, [&](const QList<Discover::Recommendation>& page, bool, bool incomplete) {
            QVERIFY(incomplete);
            received = page;
            ++emitted;
        });
        catalog.search({}, 0);
        auto available = Discover::assessProject(project(), {});
        catalog.finishRound({ available }, {}, false, true);
        QCoreApplication::processEvents();
        QCOMPARE(emitted, 1);
        QCOMPARE(received.size(), 1);
        QCOMPARE(received.first().project.provider, ModPlatform::ResourceProvider::MODRINTH);
    }

    void liveRelevanceAudit()
    {
        const QString path = qEnvironmentVariable("PHANTOM_RELEVANCE_AUDIT");
        if (path.isEmpty())
            QSKIP("Live Modrinth audit data was not requested.");
        QFile source(path);
        QVERIFY(source.open(QIODevice::ReadOnly));
        const auto snapshot = QJsonDocument::fromJson(source.readAll()).object();
        const auto scenarios = snapshot.value("scenarios").toObject();
        QCOMPARE(scenarios.size(), 7);
        const auto bodies = snapshot.value("bodies").toObject();
        const auto versions = snapshot.value("versions").toObject();
        const auto parser = ModrinthAPI::get().searchProjects({}).second;

        for (auto scenario = scenarios.constBegin(); scenario != scenarios.constEnd(); ++scenario) {
            const auto definition = scenario.value().toObject();
            Discover::Filters filters{};
            for (const auto& entry : definition.value("preferences").toArray())
                filters.preferences.append(entry.toString());
            const auto routes = Discover::searchPlan(filters);
            const auto capturedRoutes = definition.value("routes").toArray();
            const auto pages = definition.value("pages").toArray();
            QCOMPARE(routes.size(), capturedRoutes.size());
            QCOMPARE(routes.size() * 2, pages.size());
            const int limit = Discover::candidatesPerRoute(routes.size());
            QCOMPARE(limit, definition.value("limit").toInt());
            QHash<QString, QJsonObject> hits;
            QSet<QString> seen;
            QList<Discover::Recommendation> results;
            qsizetype pool = 0;
            for (qsizetype start = 0; start < pages.size(); start += routes.size()) {
                QList<QList<ModPlatform::IndexedPack>> pagesParsed;
                for (qsizetype lane = 0; lane < routes.size(); ++lane) {
                    const auto expected = capturedRoutes.at(lane).toArray();
                    QCOMPARE(routes.at(lane).query, expected.at(0).toString());
                    QStringList categories;
                    for (const auto& category : expected.at(1).toArray())
                        categories.append(category.toString());
                    QCOMPARE(routes.at(lane).categories, categories);
                    QCOMPARE(routes.at(lane).recentlyUpdated, expected.at(2).toBool());
                    const auto page = pages.at(start + lane).toObject();
                    const auto parsed = parser(QJsonDocument(page).toJson());
                    QVERIFY(parsed);
                    pagesParsed.append(*parsed);
                    for (const auto& hit : page.value("hits").toArray()) {
                        const auto projectHit = hit.toObject();
                        hits.insert(projectHit.value("project_id").toString(), projectHit);
                    }
                }

                QList<Discover::Recommendation> candidates;
                for (int row = 0; row < limit; ++row) {
                    for (const auto& page : pagesParsed) {
                        if (row >= page.size())
                            continue;
                        const auto& item = page.at(row);
                        const auto id = item.addonId.toString();
                        if (seen.contains(id))
                            continue;
                        seen.insert(id);
                        candidates.append(Discover::assessProject(item, filters, bodies.value(id).toString()));
                    }
                }
                pool += candidates.size();
                Discover::shortlist(candidates, filters);
                for (const auto& candidate : candidates) {
                    const auto id = candidate.project.addonId.toString();
                    const auto versionId = hits.value(id).value("latest_version").toString();
                    const auto record = versions.value(versionId).toObject();
                    const auto indexed = Modrinth::loadIndexedPackVersion(record, "sha512", ".mrpack");
                    if (!indexed)
                        continue;
                    const auto result = Discover::recommend(candidate.project, { *indexed }, filters, bodies.value(id).toString());
                    if (result && result->relevance.tier != Discover::RelevanceTier::Unrelated)
                        results.append(*result);
                }
                if (std::count_if(results.cbegin(), results.cend(), [](const auto& item) {
                        return item.relevance.tier == Discover::RelevanceTier::Recommended;
                    }) >= 10)
                    break;
            }
            Discover::sortRecommendations(results);
            QVERIFY2(!results.isEmpty(), qPrintable(scenario.key()));
            // The live catalog may have only partial matches, especially with uncached manifests.
            for (const auto& result : results) {
                if (result.relevance.tier == Discover::RelevanceTier::Recommended) {
                    QVERIFY(!result.confirmedPreferences.isEmpty());
                    QVERIFY(result.contradicted.isEmpty());
                }
            }
            const auto mains = std::count_if(results.cbegin(), results.cend(), [](const auto& result) {
                return result.relevance.tier == Discover::RelevanceTier::Recommended;
            });
            qInfo().noquote() << "DISCOVER_POOL" << scenario.key() << pool << mains << results.size();
            for (const auto& result : results.mid(0, 10)) {
                const auto hit = hits.value(result.project.addonId.toString());
                const QJsonObject report{
                    { "scenario", scenario.key() }, { "slug", result.project.slug }, { "downloads", hit.value("downloads") },
                    { "main", result.relevance.tier == Discover::RelevanceTier::Recommended },
                    { "matches", QJsonArray::fromStringList(result.matchedPreferences) },
                    { "title", result.project.name }, { "summary", result.project.description },
                };
                qInfo().noquote() << "DISCOVER_TOP" << QJsonDocument(report).toJson(QJsonDocument::Compact);
            }
        }
    }

    void preserveState()
    {
        DiscoverPage page({});
        const QJsonObject filters{ { "genre", "magic" }, { "experience", "quests" }, { "version", "1.20.1" },
                                   { "loader", static_cast<int>(ModPlatform::Forge) } };
        page.restoreFilters(filters);
        page.setVersions({ { "1.21.1", "release" }, { "1.20.1", "release" } });
        page.resize(1150, 580);
        page.show();
        QCoreApplication::processEvents();
        QVERIFY(page.property("compactLayout").toBool());
        page.resize(1600, 880);
        QCoreApplication::processEvents();
        QVERIFY(!page.property("compactLayout").toBool());
        QCOMPARE(page.savedFilters().value("preferences").toArray(), (QJsonArray{ "magic", "quests" }));
        QCOMPARE(page.savedFilters().value("version"), filters.value("version"));
        QCOMPARE(page.savedFilters().value("loader"), filters.value("loader"));
    }

    void authorPreferences()
    {
        const auto candidate = file("pinned", "1.20.1", ModPlatform::Forge, "2026-03-01");
        const QString body = QStringLiteral(
            "**Genre:** RPG\nDifficulty: relaxed\nСложность: высокая\n"
            "World: custom map\nAtmosphere: medieval\nProgression: quest chapters\n"
            "> Mechanics: automation\nMechanics: no bosses\n"
            "Main story duration: 22–35 hours\nGrind: moderate\n"
            "Quest language: Russian\nRecommended client RAM: 6 GiB\nServer RAM: 16 GiB");
        const Discover::Filters query{ "1.20.1", ModPlatform::Forge,
            { "rpg", "easy", "challenging", "custom-map", "medieval", "quest-chapters", "automation",
              "bosses", "moderate-grind", "ru-quests", "en-quests" } };
        const auto pick = Discover::recommend(project(), { candidate }, query, body);
        QVERIFY(pick.has_value());
        QCOMPARE(pick->matchedPreferences,
                 (QStringList{ "rpg", "custom-map", "medieval", "quest-chapters", "moderate-grind", "ru-quests" }));
        QCOMPARE(pick->authorEvidence.value("rpg"), QString("**Genre:** RPG"));
        QCOMPARE(pick->authorMemory, QString("Recommended client RAM: 6 GiB"));
        QVERIFY(!pick->estimatedMemoryMiB);
        const auto published = Discover::recommend(project(), { candidate }, query,
            "* **Recommended Allocation:** For optimal performance, please allocate a minimum of **6GB to 8GB of RAM** to your Minecraft instance.\n"
            "- Over 200 quests across multiple chapters, now with a proper progression path alongside some optional quests.");
        QVERIFY(published);
        QCOMPARE(published->authorMemoryAmount, QString("6gb to 8gb"));
        QCOMPARE(published->matchedPreferences, QStringList{ "quest-chapters" });
        const auto unknown = Discover::recommend(project(), { candidate }, query);
        QVERIFY(unknown && unknown->matchedPreferences.isEmpty());
    }

    void compositionAndCalibration()
    {
        const QByteArray manifest = R"({
            "formatVersion": 1, "game": "minecraft",
            "dependencies": {"minecraft": "1.20.1", "forge": "47.4.0"},
            "files": [
                {"path": "mods/one.jar"},
                {"path": "mods/two.jar", "env": {"client": "optional"}},
                {"path": "mods/server.jar", "env": {"client": "unsupported"}},
                {"path": "resourcepacks/textures.zip"}
            ]
        })";
        const auto composition = Discover::readComposition(manifest, { "mods/one.jar", "mods/Three.jar", "datapacks/present" });
        QVERIFY(composition);
        QCOMPARE(composition->requiredMods, 2);
        QCOMPARE(composition->optionalMods, 1);
        QVERIFY(!Discover::readComposition("broken", {}));
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto cachePath = directory.filePath("discover/composition.json");
        QVERIFY(!Discover::loadComposition(cachePath));
        QVERIFY(Discover::saveComposition(cachePath, *composition));
        const auto cached = Discover::loadComposition(cachePath);
        QVERIFY(cached);
        QCOMPARE(cached->requiredMods, composition->requiredMods);
        QCOMPARE(cached->optionalMods, composition->optionalMods);
        auto corruptedCache = QFile(cachePath);
        QVERIFY(corruptedCache.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(corruptedCache.write("{}"), 2);
        corruptedCache.close();
        QVERIFY(!Discover::loadComposition(cachePath));
        QVERIFY(!Discover::memoryEstimate(*composition, {}));
        const Discover::MemoryCalibration fixture{ "1.20.1", "forge", 1, 3, true, true, 2048, 4096 };
        QCOMPARE(Discover::memoryEstimate(*composition, { fixture }).value(), (QPair{ 2048, 4096 }));
        auto different = *composition;
        different.loader = "fabric";
        QVERIFY(!Discover::memoryEstimate(different, { fixture }));
        const auto version = file("known", "1.20.1", ModPlatform::Forge, "2026-03-01");
        const auto pick = Discover::recommend(project(), { version }, { {}, ModPlatform::Forge, { "mods-0", "mods-50" } },
                                               {}, composition);
        QVERIFY(pick && pick->composition);
        QCOMPARE(pick->matchedPreferences, (QStringList{ "mods-0" }));
        QVERIFY(!pick->estimatedMemoryMiB);
    }

    void crop()
    {
        using PhantomVisuals::Banner;
        const auto left = Banner::sourceRect({ 1920, 1080 }, { 500, 500 }, { 0, 0.5 });
        const auto right = Banner::sourceRect({ 1920, 1080 }, { 500, 500 }, { 1, 0.5 });
        QCOMPARE(left.size(), QSizeF(1080, 1080));
        QCOMPARE(left.left(), 0.0);
        QCOMPARE(right.right(), 1920.0);
    }

    void vectorIconTransparency()
    {
        const auto image = PhantomVisuals::icon(PhantomVisuals::Icon::Download).pixmap(32, 32).toImage();
        QVERIFY(image.hasAlphaChannel());
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        QVERIFY(image.pixelColor(16, 16).alpha() > 0);
    }

    void chipSelectionAndResultSummary()
    {
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        page.resize(1100, 580);
        page.show();
        QCoreApplication::processEvents();
        QPushButton* magic = nullptr;
        QPushButton* quests = nullptr;
        for (auto* chip : page.findChildren<QPushButton*>()) {
            if (!magic && chip->property("preference") == QStringLiteral("magic"))
                magic = chip;
            if (chip->property("preference") == QStringLiteral("quests"))
                quests = chip;
        }
        auto* search = action(page, "search");
        auto* edit = action(page, "edit");
        QVERIFY(magic && quests && search && edit);
        const auto initialSize = magic->sizeHint();
        const auto neighbor = quests->geometry();
        magic->setFocus();
        QTest::keyClick(magic, Qt::Key_Space);
        quests->click();
        QCoreApplication::processEvents();
        QVERIFY(magic->isChecked() && quests->isChecked());
        QCOMPARE(magic->sizeHint(), initialSize);
        QCOMPARE(quests->geometry(), neighbor);

        search->click();
        const auto recommendation = Discover::recommend(project(), { file("pinned", "1.20.1", ModPlatform::Forge, "2026-03-01") }, catalog->query);
        QVERIFY(recommendation.has_value());
        emit catalog->pageReady({ *recommendation }, false, false);
        QVERIFY(!magic->isVisible());
        QVERIFY(edit->isVisible());
        for (const auto* label : page.findChildren<QLabel*>()) {
            if (label->property("discoverSummary").toBool()) {
                QVERIFY(label->isVisible());
                QVERIFY(label->text().contains("Магия"));
                QVERIFY(label->text().contains("Квесты"));
            }
        }
        edit->click();
        QVERIFY(magic->isVisible());
        QVERIFY(magic->isChecked() && quests->isChecked());
    }

    void requestStates()
    {
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        auto* search = action(page, "search");
        auto* cancel = action(page, "cancel");
        auto* edit = action(page, "edit");
        auto* status = page.findChild<QLabel*>("phantomDiscoverStatus");
        QVERIFY(search && cancel && edit && status);
        search->click();
        QCOMPARE(catalog->requestedOffset, 0);
        QVERIFY(!search->isEnabled());
        emit catalog->pageReady({}, false, false);
        QVERIFY(search->isEnabled());
        QVERIFY(!action(page, "install"));
        QVERIFY(status->text().contains("не найдены"));

        edit->click();
        search->click();
        emit catalog->failed("Unavailable");
        QVERIFY(search->isEnabled());
        QVERIFY(status->text().contains("недоступен"));

        edit->click();
        search->click();
        cancel->click();
        QVERIFY(catalog->cancelled);
        QVERIFY(search->isEnabled());

        edit->click();
        search->click();
        int installRequests = 0;
        QString selectedFile;
        connect(&page, &DiscoverPage::installRequested, this, [&](const Discover::Recommendation& result) {
            ++installRequests;
            selectedFile = result.file.fileId.toString();
        });
        auto recommendation = Discover::recommend(project(), { file("pinned", "1.20.1", ModPlatform::Forge, "2026-03-01") }, {});
        QVERIFY(recommendation.has_value());
        emit catalog->pageReady({ *recommendation }, true, false);
        auto* install = action(page, "install");
        QVERIFY(install && install->isEnabled());
        bool authorCopyVisible = false;
        for (const auto* label : page.findChildren<QLabel*>())
            authorCopyVisible |= label->text().contains("Author recommendation: 6 GiB RAM");
        QVERIFY(authorCopyVisible);
        install->click();
        QCOMPARE(installRequests, 1);
        QCOMPARE(selectedFile, QString("pinned"));
    }

    void adaptiveContinuation()
    {
        class MockRounds final : public Discover::Catalog {
           public:
            using Catalog::finishRound;
            QList<int> offsets;
           protected:
            void searchRound(const Discover::Filters&, int offset) override { offsets.append(offset); }
        } catalog;
        const Discover::Filters filters{ {}, ModPlatform::Forge, { "quests" } };
        auto item = Discover::assessProject(project(), filters);
        QList<Discover::Recommendation> shown;
        int published = 0;
        connect(&catalog, &Discover::Catalog::pageReady, this, [&](const QList<Discover::Recommendation>& results, bool, bool) {
            shown = results;
            ++published;
        });
        const int stride = ResourceAPI::SearchPageSize;
        catalog.search(filters, 0);
        catalog.search(filters, 0);
        QCOMPARE(catalog.offsets.size(), 1);
        catalog.finishRound({ item }, filters, true, false);
        QTRY_COMPARE(catalog.offsets, (QList<int>{ 0, stride }));
        QCOMPARE(published, 0);
        catalog.finishRound({ item }, filters, true, false);
        QTRY_COMPARE(catalog.offsets.back(), 2 * stride);
        QCOMPARE(published, 0);
        catalog.finishRound({ item }, filters, true, false);
        QCOMPARE(published, 1);
        QCOMPARE(shown.size(), 1);

        catalog.search(filters, stride);
        QCOMPARE(catalog.offsets.back(), 3 * stride);
        catalog.finishRound({ item }, filters, true, false);
        catalog.cancel();
        QCoreApplication::processEvents();
        QCOMPARE(catalog.offsets.back(), 3 * stride);
        QCOMPARE(published, 1);
        catalog.search(filters, stride);
        QCOMPARE(catalog.offsets.back(), 3 * stride);
        catalog.finishRound({ item }, filters, false, false);
        QCOMPARE(published, 2);
        QVERIFY(shown.isEmpty());
    }

    void indirectSignals()
    {
        auto pack = project();
        pack.categoryIds.clear();
        const Discover::Filters query{ {}, {}, { "vanilla-plus", "easy", "low-grind" } };
        pack.description = "Vanilla+ farming, QoL and automation.";
        const auto plain = Discover::assessProject(pack, query);
        QCOMPARE(plain.unknown, (QStringList{ "easy", "low-grind" }));
        const auto probable = Discover::assessProject(pack, query, "Cozy world. Simplified recipes.");
        QCOMPARE(probable.relatedThemes, plain.unknown);
        QCOMPARE(probable.confirmedPreferences, QStringList{ "vanilla-plus" });
        QVERIFY(probable.relevance.score() > plain.relevance.score());
        const auto hard = Discover::assessProject(pack, query, "Difficulty: hard");
        QVERIFY(hard.contradicted.contains("easy"));
        const Discover::Filters expert{ {}, {}, { "challenging", "end-goal", "long-grind" } };
        const auto inferred = Discover::assessProject(pack, expert, "Expert recipes. Defeat the final boss.");
        QCOMPARE(inferred.relatedThemes, expert.preferences);
        QVERIFY(inferred.confirmedPreferences.isEmpty());
    }

    void externalBrowserOnlyOnClick()
    {
        BrowserProbe probe;
        QDesktopServices::setUrlHandler("https", &probe, "open");
        const auto reset = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        page.restoreFilters({ { "genre", "rpg" }, { "experience", "story" } });
        auto* edit = page.findChild<QLineEdit*>("phantomField");
        QVERIFY(edit);
        edit->setText("A&B");
        QVERIFY(probe.opened.isEmpty());
        action(page, "normal")->click();
        action(page, "externalText")->click();
        action(page, "personal")->click();
        action(page, "externalPreferences")->click();
        QCOMPARE(probe.opened.size(), 1);
        auto* preview = page.findChild<QDialog*>("phantomWelcome");
        QVERIFY(preview);
        action(page, "openBroad")->click();
        QCOMPARE(probe.opened.size(), 2);
        QCOMPARE(QUrlQuery(probe.opened.first()).queryItemValue("search", QUrl::FullyDecoded),
                 QString("A&B"));
        QCOMPARE(QUrlQuery(probe.opened.last()).queryItemValue("search", QUrl::FullyDecoded),
                 QString("RPG story"));
        QCOMPARE(catalog->requestedOffset, -1);
    }

    void editThematicSearch()
    {
        BrowserProbe probe;
        QDesktopServices::setUrlHandler("https", &probe, "open");
        const auto reset = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        page.restoreFilters({ { "preferences", QJsonArray{ "rpg", "quests", "custom-map", "mods-300" } },
                              { "version", "1.20.1" }, { "loader", static_cast<int>(ModPlatform::Forge) } });
        auto saved = page.savedFilters();
        saved.insert("packMode", "advanced");
        saved.remove("morePreferences");
        page.restoreFilters(saved);
        QVERIFY(action(page, "morePreferences")->isChecked());
        saved = page.savedFilters();
        QCOMPARE(saved["packMode"].toString(), QString("personal"));
        action(page, "externalPreferences")->click();
        auto* dialog = page.findChild<QDialog*>("phantomWelcome");
        QVERIFY(dialog);
        auto* broad = action(page, "openBroad")->parentWidget()->findChild<QLineEdit*>();
        auto* refined = action(page, "openRefined")->parentWidget()->findChild<QLineEdit*>();
        QVERIFY(broad && refined);
        broad->setText("wide draft");
        action(page, "refined")->click();
        refined->setText("A+B & RPG #1");
        QPushButton* map = nullptr;
        for (auto* chip : dialog->findChildren<QPushButton*>("discoverChip")) {
            if (chip->property("category").toString() == "map-based")
                map = chip;
        }
        QVERIFY(map && !map->isChecked());
        map->click();
        action(page, "broad")->click();
        QCOMPARE(broad->text(), QString("wide draft"));
        action(page, "refined")->click();
        QVERIFY(probe.opened.isEmpty());
        action(page, "openRefined")->click();
        QCOMPARE(probe.opened.size(), 1);
        const QUrlQuery url(probe.opened.first());
        QCOMPARE(url.queryItemValue("search", QUrl::FullyDecoded), QString("A+B & RPG #1"));
        QCOMPARE(url.queryItemValue("categories", QUrl::FullyDecoded), QString("adventure-and-rpg,map-based,quests"));
        QCOMPARE(url.queryItemValue("version"), QString("1.20.1"));
        QCOMPARE(url.queryItemValue("gameVersionTypeId"), QString("1"));
        QCOMPARE(page.savedFilters(), saved);
        QCOMPARE(catalog->requestedOffset, -1);
        action(page, "externalPreferencesGoogle")->click();
        QCOMPARE(probe.opened.size(), 2);
        QCOMPARE(probe.opened.last().host(), QString("www.google.com"));
    }

    void refinedQueries()
    {
        const Discover::Filters request{ "1.20.1", ModPlatform::Fabric,
            { "rpg", "story", "quests", "character-progression", "end-goal", "full-story", "quest-chapters", "skills",
              "open-world", "custom-map", "worldgen", "medieval", "fantasy", "bosses", "new-combat", "mods-300", "ru-quests" } };
        const auto broad = Discover::thematicSearch(request, false);
        QCOMPARE(broad.text, QString("RPG story quests"));
        QVERIFY(!QUrlQuery(broad.url()).hasQueryItem("categories"));
        QVERIFY(!QUrlQuery(broad.url()).hasQueryItem("version"));
        auto refined = Discover::thematicSearch(request, true);
        QCOMPARE(refined.text, QString("Medieval fantasy RPG story bosses"));
        QCOMPARE(refined.categories, (QStringList{ "adventure-and-rpg", "quests" }));
        QCOMPARE(QUrlQuery(refined.url()).queryItemValue("gameVersionTypeId"), QString("4"));
        const auto missing = refined.omitted(request.preferences);
        QVERIFY(missing.size() < broad.omitted(request.preferences).size());
        QVERIFY(missing.contains("mods-300") && missing.contains("ru-quests") && missing.contains("custom-map"));
        QVERIFY(!missing.contains("quests") && !missing.contains("bosses"));
        refined.text = "RPG";
        QVERIFY(refined.omitted(request.preferences).contains("bosses"));

        const auto query = [](const QStringList& preferences) {
            return Discover::thematicSearch({ {}, {}, preferences }, true).text;
        };
        QCOMPARE(query({ "automation", "quests", "challenging", "technology", "long-grind" }),
                 QString("Expert technology quests automation progression"));
        QCOMPARE(query({ "easy", "vanilla-plus", "low-grind" }), QString("Cozy Vanilla+"));
        QCOMPARE(query({ "horror", "post-apocalyptic", "survival" }), QString("Post apocalyptic survival horror"));
        QCOMPARE(query({ "skills", "character-progression", "quests", "quest-chapters" }), QString("quests skill progression"));
        QCOMPARE(query({ "quests", "ru-quests" }), QString("Russian quests"));
    }

    void textSearch()
    {
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        page.restoreFilters({ { "genre", "magic" }, { "version", "1.20.1" } });
        auto* edit = page.findChild<QLineEdit*>("phantomField");
        QVERIFY(edit);
        action(page, "normal")->click();
        edit->setText("RPG с квестами");
        action(page, "textSearch")->click();
        QVERIFY(catalog->query.preferences.isEmpty());
        QVERIFY(catalog->query.version.isEmpty());
        QCOMPARE(catalog->query.text, edit->text());
        auto pack = project();
        pack.name = "Ancient RPG";
        QVERIFY(Discover::assessProject(pack, catalog->query).relevance.weighted > 0);
        pack.name = "Ancient";
        catalog->query.text = "Ancinet";
        const auto typo = Discover::assessProject(pack, catalog->query);
        QVERIFY(typo.relevance.weighted > 0);
        catalog->query.text = "Ancient";
        QVERIFY(Discover::assessProject(pack, catalog->query).relevance.score() > typo.relevance.score());
        pack.name = "Atmospheric Adventure";
        catalog->query.text = "ATM";
        QCOMPARE(Discover::assessProject(pack, catalog->query).relevance.tier, Discover::RelevanceTier::Unrelated);
        pack.name = "All The Mods 10";
        QVERIFY(Discover::assessProject(pack, catalog->query).relevance.weighted > 0);
        catalog->query.text = "A&B + #1";
        const auto url = Discover::externalSearch(catalog->query);
        QCOMPARE(url.host(), QString("www.curseforge.com"));
        QCOMPARE(url.path(), QString("/minecraft/search"));
        QCOMPARE(QUrlQuery(url).queryItemValue("class"), QString("modpacks"));
        QVERIFY(url.toEncoded().contains("A%26B%20%2B%20%231"));
        QCOMPARE(QUrlQuery(url).queryItemValue("search", QUrl::FullyDecoded), QString("A&B + #1"));
        const auto fallback = Discover::externalSearch(catalog->query, true);
        QCOMPARE(fallback.host(), QString("www.google.com"));
        QCOMPARE(QUrlQuery(fallback).queryItemValue("q", QUrl::FullyDecoded), QString("site:curseforge.com/minecraft/modpacks A&B + #1"));
    }

    void shortExternalQueries()
    {
        const auto query = [](const QStringList& tags) {
            const auto url = Discover::externalSearch({ "1.20.1", ModPlatform::Fabric, tags });
            return QUrlQuery(url).queryItemValue("search", QUrl::FullyDecoded);
        };
        QCOMPARE(query({ "end-goal", "challenging", "character-progression", "rpg", "story" }), QString("RPG story progression"));
        QCOMPARE(query({ "quests", "story", "rpg", "long-grind", "mods-300" }), QString("RPG story quests"));
        QCOMPARE(query({ "challenging", "technology", "quests" }), QString("Expert technology quests"));
        QCOMPARE(query({ "easy", "vanilla-plus" }), QString("Cozy Vanilla+"));
        QCOMPARE(query({ "horror", "post-apocalyptic" }), QString("Post apocalyptic horror"));
        QCOMPARE(query({ "medieval", "rpg", "character-progression" }), QString("Medieval RPG progression"));
    }

    void namedPacks()
    {
        auto pack = project();
        pack.description = "ATM BMC Better Minecraft All the Mods Prominence";
        const auto matches = [&](const QString& name, const QString& text) {
            pack.name = name;
            Discover::Filters query{};
            query.text = text;
            return Discover::assessProject(pack, query).relevance.weighted;
        };
        QVERIFY(!matches("ATM", "ATM"));
        QVERIFY(!matches("Better MC", "BMC"));
        QVERIFY(!matches("BMC Remix", "BMC"));
        QVERIFY(!matches("All the Mods 10", "BMC"));
        QVERIFY(!matches("Better Minecraft unofficial", "Better Minecraft"));
        QVERIFY(matches("Better MC [Forge] BMC4", "bmc"));
        QVERIFY(matches("Prominence II", "Prominense"));
        QVERIFY(matches("Factory Tech", "Технологические сборки"));
        QVERIFY(matches("Create", "Create") > matches("Create Craft", "Create"));
        Discover::Filters query{};
        query.text = "ATM";
        QCOMPARE(Discover::searchPlan(query).first().query, QString("All the Mods"));
        query.text = "BMC";
        QCOMPARE(Discover::searchPlan(query).first().query, QString("Better Minecraft"));
        QCOMPARE(QUrlQuery(Discover::externalSearch(query)).queryItemValue("search"), QString("BMC"));
    }

    void modesAndHistory()
    {
        auto* catalog = new FakeCatalog;
        DiscoverPage page({}, nullptr, catalog);
        page.restoreFilters({ { "preferences", QJsonArray{ "rpg", "medieval" } } });
        page.resize(1150, 580);
        page.show();
        auto* edit = page.findChild<QLineEdit*>("phantomField");
        QVERIFY(!edit->isVisible());
        action(page, "normal")->click();
        QVERIFY(edit->isVisible());
        QVERIFY(!action(page, "search")->isVisible());
        edit->setText("Prominense");
        action(page, "personal")->click();
        QVERIFY(!edit->isVisible());
        QVERIFY(action(page, "search")->isVisible());
        action(page, "search")->click();
        QCOMPARE(catalog->query.preferences, (QStringList{ "rpg", "medieval" }));
        emit catalog->pageReady({}, false, false);
        action(page, "edit")->click();
        page.restoreFilters({ { "packMode", "quick" }, { "preferences", QJsonArray{ "rpg" } } });
        action(page, "search")->click();
        QCOMPARE(catalog->query.preferences, QStringList{ "rpg" });
        emit catalog->pageReady({}, false, false);
        action(page, "edit")->click();
        page.restoreFilters({});
        action(page, "search")->click();
        QVERIFY(catalog->query.preferences.isEmpty());
        emit catalog->pageReady({}, false, false);
        action(page, "edit")->click();
        action(page, "normal")->click();
        QCOMPARE(edit->text(), QString("Prominense"));
        for (int i = 0; i < 10; ++i) {
            edit->setText(QString::number(i));
            action(page, "textSearch")->click();
            emit catalog->pageReady({}, false, false);
            QVERIFY(action(page, "externalResults")->isVisible());
            action(page, "edit")->click();
        }
        const auto saved = page.savedFilters();
        QCOMPARE(saved.value("history").toArray().size(), 8);
        QCOMPARE(saved.value("history").toArray().first().toString(), QString("9"));
        DiscoverPage restored({});
        restored.restoreFilters(saved);
        QCOMPARE(restored.savedFilters(), saved);
        action(restored, "clearHistory")->click();
        QVERIFY(restored.savedFilters().value("history").toArray().isEmpty());
    }

    void authorCurrentProgression()
    {
        auto candidate = project();
        const Discover::Filters filters{ {}, {}, { "rpg", "character-progression" } };
        candidate.description = "RPG modpack featuring a custom leveling system and customizable character classes.";
        QCOMPARE(Discover::assessProject(candidate, filters).relevance.tier, Discover::RelevanceTier::Recommended);
        candidate.description = "RPG modpack. Customize your starting class. A skill tree is planned for a future update.";
        QCOMPARE(Discover::assessProject(candidate, filters).relevance.tier, Discover::RelevanceTier::Partial);
    }
};

QTEST_MAIN(DiscoverTest)
#include "Discover_test.moc"
