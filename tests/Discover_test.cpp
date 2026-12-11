// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#include <QComboBox>
#include <QLabel>
#include <QJsonArray>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include "ui/DiscoverPage.h"
#include "ui/PhantomVisuals.h"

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

class DiscoverTest : public QObject {
    Q_OBJECT

   private slots:
    void exactFile()
    {
        const auto pack = project();
        const auto newFile = file("recent", "1.21.1", ModPlatform::Fabric, "2026-05-01");
        const auto selected = file("selected", "1.20.1", ModPlatform::Forge, "2026-03-01");
        const auto result = Discover::recommend(pack, { newFile, selected },
                                                { "1.20.1", ModPlatform::Forge, { "quests", "magic", "adventure" } });
        QVERIFY(result.has_value());
        QCOMPARE(result->file.fileId.toString(), QString("selected"));
        QCOMPARE(result->matchedPreferences, (QStringList{ "quests", "magic" }));
        QCOMPARE(result->requestedLoader, QString("forge"));
        QVERIFY(!Discover::recommend(pack, { newFile, selected }, { "1.21.1", ModPlatform::Forge, {} }));

        auto unsafe = selected;
        unsafe.downloadUrl = "https://example.invalid/example.mrpack";
        QVERIFY(!Discover::recommend(pack, { unsafe }, {}));
        unsafe = selected;
        unsafe.hash.clear();
        QVERIFY(!Discover::recommend(pack, { unsafe }, {}));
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
        auto* install = action(page, "install");
        auto* status = page.findChild<QLabel*>("phantomDiscoverStatus");
        QVERIFY(search && cancel && install && status);
        search->click();
        QCOMPARE(catalog->requestedOffset, 0);
        QVERIFY(!search->isEnabled());
        emit catalog->pageReady({}, false, false);
        QVERIFY(search->isEnabled());
        QVERIFY(!install->isEnabled());
        QVERIFY(status->text().contains("не найдены"));

        search->click();
        emit catalog->failed("Unavailable");
        QVERIFY(search->isEnabled());
        QVERIFY(status->text().contains("недоступен"));

        search->click();
        cancel->click();
        QVERIFY(catalog->cancelled);
        QVERIFY(search->isEnabled());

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
        QVERIFY(install->isEnabled());
        bool authorCopyVisible = false;
        for (const auto* label : page.findChildren<QLabel*>())
            authorCopyVisible |= label->text().contains("Author recommendation: 6 GiB RAM");
        QVERIFY(authorCopyVisible);
        install->click();
        QCOMPARE(installRequests, 1);
        QCOMPARE(selectedFile, QString("pinned"));
    }
};

QTEST_MAIN(DiscoverTest)
#include "Discover_test.moc"
