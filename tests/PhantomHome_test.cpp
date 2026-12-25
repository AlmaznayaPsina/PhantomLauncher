// Modified by Phantom Launcher on 2026-12-25.
// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// Modified by Phantom Launcher on 2026-12-13.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-12.
#include <QDesktopServices>
#include <QProgressBar>
#include "meta/BaseEntity.h"
#include <QMimeData>
#include <QComboBox>
#include <QListWidget>
#include <QUrlQuery>
#include "ui/PhantomPackCatalog.h"
#include "modplatform/flame/FlameAPI.h"
#include "modplatform/flame/PackManifest.h"
#include "net/ApiHeaderProxy.h"
#include <QSlider>
#include <QLineEdit>
#include "minecraft/mod/ModFolderModel.h"
#include <QCheckBox>
#include "ui/PhantomFiles.h"
#include "minecraft/World.h"
#include <QCryptographicHash>
#include <QDialog>
#include <QFrame>
#include <QScrollBar>
#include <QTextBrowser>
#include <QFile>
#include <QFileInfo>
#include <QPixmap>
#include <QDir>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <algorithm>

#include "PhantomDataPaths.h"
#include "ui/DiscoverPage.h"
#include "modplatform/modrinth/ModrinthAPI.h"
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include "ui/themes/DarkTheme.h"
#include <QApplication>
#include <QScreen>
#include <QFontDatabase>
#include "ui/PhantomHome.h"
#include "ui/PhantomMotion.h"
#include "ui/PhantomServersPage.h"
#include <QElapsedTimer>
#include <QScreen>
#include <QWindow>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QTabBar>
#include "ui/PhantomSkinPreview.h"
#include "ui/PhantomSkins.h"
#include "ui/PhantomLibrary.h"
#include "InstanceList.h"
#include "InstanceTask.h"
#include "minecraft/update/LibrariesTask.h"
#include "minecraft/AssetsUtils.h"
#include "LaunchController.h"
#include "minecraft/Component.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/PackProfile.h"
#include "minecraft/VersionFile.h"
#include "settings/INISettingsObject.h"
#include <QScrollArea>
#include "ui/PhantomVisuals.h"
#include "translations/POTranslator.h"
#include "StringUtils.h"

namespace {

// Original pixel-art fixtures. Include a hat brim and scarf on the second layer.
QImage explorerSkin(QColor coat, QColor hair, QColor face)
{
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    const QColor ink("#252138"), trim("#FFD47A"), boots("#40384F");
    p.fillRect(0, 0, 32, 16, hair);
    p.fillRect(8, 10, 8, 6, face);
    p.fillRect(9, 10, 2, 1, hair);
    p.fillRect(14, 10, 2, 2, hair);
    p.fillRect(9, 12, 6, 1, Qt::white);
    p.fillRect(11, 12, 2, 1, face);
    for (int x : { 10, 13 })
        p.fillRect(x, 12, 1, 2, ink);
    p.fillRect(11, 14, 2, 1, face.darker(130));
    p.fillRect(40, 0, 8, 8, coat);
    p.fillRect(32, 8, 32, 2, coat);
    p.fillRect(32, 9, 32, 1, coat.lighter(140));
    p.fillRect(45, 8, 2, 2, trim);
    p.fillRect(16, 16, 24, 16, coat);
    p.fillRect(22, 20, 4, 10, ink);
    p.fillRect(16, 29, 24, 2, boots);
    p.fillRect(23, 29, 2, 2, trim);
    p.fillRect(16, 36, 24, 2, trim);
    p.fillRect(21, 38, 2, 4, trim.darker(115));
    for (int side : { 0, 1 }) {
        const int arm = side ? 32 : 40, leg = side ? 16 : 0, y = side ? 48 : 16;
        p.fillRect(arm, y, 16, 16, coat.darker(115));
        p.fillRect(arm, y + 6, 16, 1, coat.lighter(145));
        p.fillRect(arm, y + 12, 16, 1, trim);
        p.fillRect(arm, y + 13, 16, 3, face);
        p.fillRect(leg, y, 16, 16, ink);
        p.fillRect(leg, y + 11, 16, 4, boots);
        p.fillRect(leg, y + 15, 16, 1, coat.lighter(140));
    }
    p.end();
    return image;
}

class SampleProgressTask final : public Task {
   public:
    void complete() { emitSucceeded(); }
    void interrupt() { emitFailed("Connection lost"); }

   private:
    void executeTask() override {}
};

class InstallationCardProbe final : public Task {
   public:
    void finish() { emitSucceeded(); }
   private:
    void executeTask() override
    {
        setAbortable(true);
        setAbortButtonText(QStringLiteral("Cancel"));
        emit progress(97, 100);
    }
};

void registerInstanceSettings(INISettingsObject& settings)
{
    for (const auto* setting : { "ShowGameTime", "RecordGameTime", "PreLoadCommand", "PreLaunchCommand", "WrapperCommand",
                                 "PostExitCommand", "ShowConsole", "AutoCloseConsole", "ShowConsoleOnError", "LogPrePostOutput",
                                 "ConsoleMaxLines", "ConsoleOverflowStop", "JavaPath", "JvmArgs", "IgnoreJavaCompatibility",
                                 "JavaSignature", "JavaArchitecture", "JavaRealArchitecture", "JavaVersion", "JavaVendor",
                                 "LaunchMaximized", "MinecraftWinWidth", "MinecraftWinHeight", "MinMemAlloc", "PermGen",
                                 "LowMemWarning", "UseNativeOpenAL", "CustomOpenALPath", "UseNativeGLFW", "CustomGLFWPath",
                                 "UseNativeSDL", "CustomSDLPath", "EnableFeralGamemode", "EnableMangoHud", "UseDiscreteGpu",
                                 "UseZink", "CloseAfterLaunch", "QuitAfterGameStop", "OnlineFixes", "Env" })
        settings.registerSetting(setting);
    settings.registerSetting("MaxMemAlloc", 4096);
}

class StagedInstallationProbe final : public InstanceTask {
   public:
    void finish()
    {
        QFile config(QDir(m_stagingPath).filePath("instance.cfg"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        QVERIFY(config.write("name=Duplicate\n") > 0);
        config.close();
        emitSucceeded();
    }

    bool abort() override
    {
        emitAborted();
        return true;
    }

   private:
    void executeTask() override { setAbortable(true); }
};

class PreparationProbe final : public InstanceTask {
   public:
    shared_qobject_ptr<SampleProgressTask> download = makeShared<SampleProgressTask>();
    void executeTask() override
    {
        setAbortable(true);
        download->setAbortable(true);
        startPreparation(download);
    }
};

class CaptureCatalog final : public Discover::Catalog {
   public:
    explicit CaptureCatalog(const QJsonObject& snapshot) : m_snapshot(snapshot) {}

    void search(const Discover::Filters& filters, int) override
    {
        ResourceAPI::SearchArgs args{};
        args.type = ModPlatform::ResourceType::Modpack;
        const auto parser = ModrinthAPI::get().searchProjects(args).second;
        const auto projects = parser(QJsonDocument(m_snapshot.value("search").toObject()).toJson(QJsonDocument::Compact));
        QList<Discover::Recommendation> matches;
        const auto details = m_snapshot.value("details").toObject();
        if (projects) {
            for (const auto& project : *projects) {
                const auto versions = m_snapshot.value("versions").toObject().value(project.addonId.toString()).toArray();
                QList<ModPlatform::IndexedVersion> candidates;
                for (const auto& version : versions) {
                    const auto indexed = Modrinth::loadIndexedPackVersion(version.toObject(), "sha512", ".mrpack");
                    if (indexed)
                        candidates.append(*indexed);
                }
                const auto data = details.value(project.addonId.toString());
                const auto presentation = Discover::readProjectDetails(data.toObject());
                if (auto recommendation = Discover::recommend(project, candidates, filters, presentation.body)) {
                    if (data.isObject())
                        recommendation->details = presentation;
                    matches.append(*recommendation);
                }
            }
        }
        emit pageReady(matches, false, false);
    }

   private:
    QJsonObject m_snapshot;
};

QPushButton* findAction(QWidget* widget, const QString& id)
{
    for (auto* candidate : widget->findChildren<QPushButton*>()) {
        if (candidate->property("discoverAction").toString() == id && candidate->isVisible())
            return candidate;
    }
    return nullptr;
}

bool roundedPopupRegion(QWidget* popup)
{
    auto* handle = popup->windowHandle();
    if (!handle || !handle->mask().contains(popup->rect().center()) || handle->mask().contains(QPoint(0, 0))
        || handle->mask().contains(popup->rect().bottomRight()))
        return false;
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        const HRGN region = CreateRectRgn(0, 0, 0, 0);
        const auto release = qScopeGuard([region] { DeleteObject(region); });
        const auto center = popup->rect().center() * popup->devicePixelRatioF();
        return GetWindowRgn(reinterpret_cast<HWND>(popup->winId()), region) == COMPLEXREGION
               && !PtInRegion(region, 0, 0) && PtInRegion(region, center.x(), center.y());
    }
#endif
    return true;
}

class PagedCatalog final : public Discover::Catalog {
   public:
    void search(const Discover::Filters& filters, int offset) override
    {
        offsets.append(offset);
        if (deferNext)
            return;
        if (failNext) {
            failNext = false;
            emit failed("Modrinth unavailable");
            return;
        }

        auto partial = sample(0, Discover::RelevanceTier::Partial, filters);
        QList<Discover::Recommendation> results{ partial };
        if (offset > 0) {
            for (int i = 1; i < 10; ++i)
                results.append(sample(i, Discover::RelevanceTier::Recommended, filters));
        }
        emit pageReady(results, offset == 0, false);
    }

    static Discover::Recommendation sample(int number, Discover::RelevanceTier tier, const Discover::Filters& filters)
    {
        Discover::Recommendation result{};
        result.project.addonId = QString("pack%1").arg(number);
        result.project.slug = result.project.addonId.toString();
        result.project.name = QString("Pack %1").arg(number);
        result.project.description = QStringLiteral("Long player-facing description with an update. ").repeated(200);
        result.requestedVersion = filters.version;
        result.requestedLoader = "Fabric";
        result.file.addonId = result.project.addonId;
        result.file.fileId = "current";
        result.file.versionNumber = "2.0";
        result.file.mcVersion = { "1.21.1" };
        result.file.loaders = ModPlatform::Fabric;
        result.file.fileName = "current.mrpack";
        auto older = result.file;
        older.fileId = "older";
        older.versionNumber = "1.0";
        result.compatibleVersions = { result.file, older };
        result.relevance.tier = tier;
        result.confirmedPreferences = { "quests" };
        result.details = Discover::ProjectDetails{ QStringLiteral("# Guide\n\nFollow the quest book.\n\n").repeated(250), {} };
        if (number == 1) {
            result.details->gallery.append({ QUrl("https://cdn.modrinth.com/thumbnail.png"),
                                             QUrl("https://cdn.modrinth.com/original.png"), "Quest hub" });
        }
        return result;
    }

    QList<int> offsets;
    bool failNext = false;
    bool deferNext = false;
};

}  // namespace

class MapBrowserProbe : public QObject {
    Q_OBJECT
   public:
    QUrl opened;
   public slots:
    void receive(const QUrl& url) { opened = url; }
};

class PhantomHomeTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase()
    {
        PhantomVisuals::initializePopupEffects();
        Q_INIT_RESOURCE(multimc);
        Q_INIT_RESOURCE(phantom);
        Q_INIT_RESOURCE(prismlauncher);
        QVERIFY(QFile::exists(":/icons/multimc/scalable/phantom-chevron-down.svg"));
    }

    void coldOfflineMetadata()
    {
        struct Entry final : Meta::BaseEntity {
            QString localFilename() const override { return QStringLiteral("component.json"); }
            Result<> parse(const QJsonObject& obj) override
            {
                version = obj["version"].toString();
                return {};
            }
            QString version;
        };
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto previous = QDir::currentPath();
        const auto restore = qScopeGuard([previous] { QDir::setCurrent(previous); });
        QVERIFY(QDir::setCurrent(root.path()));
        QVERIFY(QDir().mkpath("meta"));
        Entry entry;
        auto missing = entry.loadTask(Net::Mode::Offline);
        missing->start();
        QCOMPARE(missing->getState(), Task::State::Failed);
        QFile file("meta/component.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"version":"1.20.1"})");
        file.close();
        auto local = entry.loadTask(Net::Mode::Offline);
        local->start();
        QVERIFY(local->wasSuccessful());
        QCOMPARE(entry.version, QStringLiteral("1.20.1"));
        QVERIFY(!entry.isLoaded()); // still needs online freshness validation
        entry.setSha256(QString(64, QLatin1Char('0')));
        auto mismatch = entry.loadTask(Net::Mode::Offline);
        mismatch->start();
        QCOMPARE(mismatch->getState(), Task::State::Failed);
    }

    void packEndpoints()
    {
        ResourceAPI::SearchArgs args{ .type = ModPlatform::ResourceType::Modpack, .offset = 25 };
        args.search = "RPG & C++ #1";
        args.versions = std::vector<Version>{ Version("1.20.1") };
        args.loaders = ModPlatform::Fabric;
        args.categoryIds = QStringList{ "4475" };
        const auto flame = FlameAPI::get().searchProjects(args).first.url;
        const QUrlQuery query(flame);
        QVERIFY(Net::ApiHeaderProxy::isFlameEndpoint(flame));
        QCOMPARE(query.queryItemValue("classId"), "4471");
        QCOMPARE(query.queryItemValue("gameId"), "432");
        QCOMPARE(query.queryItemValue("index"), "25");
        QCOMPARE(query.queryItemValue("searchFilter", QUrl::FullyDecoded), args.search.value());
        QCOMPARE(query.queryItemValue("gameVersion"), "1.20.1");
        QCOMPARE(query.queryItemValue("modLoaderTypes", QUrl::FullyDecoded), "[4]");
        QCOMPARE(query.queryItemValue("categoryIds", QUrl::FullyDecoded), "[4475]");
        args.categoryIds = QStringList{ "adventure" };
        const auto mr = ModrinthAPI::get().searchProjects(args).first.url;
        QVERIFY(!Net::ApiHeaderProxy::isFlameEndpoint(mr));
        QVERIFY(!Net::ApiHeaderProxy::isFlameEndpoint(QUrl("https://edge.forgecdn.net/files/")));
        QVERIFY(!Net::ApiHeaderProxy::isFlameEndpoint(QUrl("http://api.curseforge.com/v1/mods")));
        QVERIFY(!Net::ApiHeaderProxy::isFlameEndpoint(QUrl("https://api.curseforge.com:8443/v1/mods")));
        const auto facets = QUrlQuery(mr).queryItemValue("facets", QUrl::FullyDecoded);
        QVERIFY(facets.contains("project_type:modpack"));
        QVERIFY(facets.contains("categories:adventure"));
        QVERIFY(facets.contains("categories:fabric"));
        QVERIFY(facets.contains("versions:1.20.1"));
        Flame::Minecraft target{};
        target.modLoaders = { { "neoforge-21.1.1", true }, { "forge-47.4.0", false } };
        QCOMPARE(Flame::selectedLoader(target), "neoforge-21.1.1");
    }

    void progressFrames()
    {
        QWidget panel;
        panel.setStyleSheet("QWidget#testTrack {background: #101014;}");
        panel.setObjectName("testTrack");
        panel.resize(348, 20);
        PhantomProgressBar bar;
        bar.setParent(&panel);
        bar.setGeometry(6, 6, 336, 8);
        bar.setValue(0);
        panel.show();
        auto pixels = [&panel, &bar] {
            const auto frame = panel.grab().toImage();
            const auto scale = frame.devicePixelRatio();
            int filled = 0;
            for (int x = 0; x < frame.width(); ++x) {
                for (int y = 0; y < frame.height(); ++y) {
                    const auto pixel = frame.pixelColor(x, y);
                    if (pixel.blue() < 130 || pixel.blue() - pixel.green() < 60)
                        continue;
                    const QPointF point((x + 0.5) / scale, (y + 0.5) / scale);
                    const QRectF track(bar.geometry());
                    if (!track.contains(point) || (qMin(point.x() - track.left(), track.right() - point.x()) < 1 &&
                                                   qMin(point.y() - track.top(), track.bottom() - point.y()) < 1))
                        return -1;
                    ++filled;
                }
            }
            return filled;
        };
        QCOMPARE(pixels(), 0);
        bar.setValue(1000);
        QTRY_VERIFY(pixels() > 1900);
        const int full = pixels();
        bar.setValue(10);
        QVERIFY(pixels() > full / 2);
        QTRY_VERIFY(pixels() > 0 && pixels() < full / 30);
        bar.setValue(-1);
        QTRY_VERIFY(pixels() > full / 5);
        const auto first = panel.grab().toImage();
        for (int i = 0; i < 12; ++i) {
            QTest::qWait(25);
            QVERIFY(pixels() > 0);
        }
        QVERIFY(panel.grab().toImage() != first);
        bar.hide();
        QCOMPARE(pixels(), 0);
    }

    void motionPreferences()
    {
        const auto previous = PhantomMotion::mode();
        const auto restore = qScopeGuard([previous] { PhantomMotion::setMode(previous); });
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = root.filePath("launcher.cfg");
        {
            INISettingsObject settings(path);
            settings.registerSetting("PhantomAnimations", true);
            settings.registerSetting("PhantomMotion", -1);
            QCOMPARE(PhantomMotion::storedMode(&settings), PhantomMotion::Standard);
            settings.set("PhantomAnimations", false);
            QCOMPARE(PhantomMotion::storedMode(&settings), PhantomMotion::Off);
            settings.set("PhantomMotion", static_cast<int>(PhantomMotion::Fast));
        }
        INISettingsObject settings(path);
        settings.registerSetting("PhantomAnimations", true);
        settings.registerSetting("PhantomMotion", -1);
        QCOMPARE(PhantomMotion::storedMode(&settings), PhantomMotion::Fast);
        PhantomMotion::setMode(PhantomMotion::storedMode(&settings));
        QCOMPARE(PhantomMotion::duration(150), 90);

        QWidget observed;
        observed.show();
        auto* motion = new PhantomMotion::Tween(&observed);
        QSignalSpy values(motion, &QVariantAnimation::valueChanged);
        motion->run(0.0, 1.0, 150);
        QCOMPARE(motion->duration(), 90);
        QCOMPARE(motion->state(), QAbstractAnimation::Running);
        PhantomMotion::setMode(PhantomMotion::Off);
        QCOMPARE(motion->state(), QAbstractAnimation::Stopped);
        QCOMPARE(values.last().first().toReal(), 1.0);
    }

    void motionNavigation_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1280x720") << QSize(1280, 720);
        QTest::newRow("1920x1080") << QSize(1920, 1080);
    }

    void motionNavigation()
    {
        QFETCH(QSize, size);
        const auto previous = PhantomMotion::mode();
        const auto restore = qScopeGuard([previous] { PhantomMotion::setMode(previous); });
        PhantomMotion::setMode(PhantomMotion::Standard);
        const auto captureDir = qEnvironmentVariable("PHANTOM_MOTION_CAPTURES");
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto* catalog = new PagedCatalog;
        auto* library = new QWidget;
        QElapsedTimer startup;
        startup.start();
        PhantomHome home(library, root.path(), nullptr, catalog);
        home.setStyleSheet(PhantomVisuals::styleSheet(false));
        home.resize(size);
        home.show();
        QCoreApplication::processEvents();
        if (!captureDir.isEmpty())
            qInfo() << "motion shell and first Discover event pass (us)" << startup.nsecsElapsed() / 1000;

        auto* pages = home.findChild<QStackedWidget*>("phantomPages");
        QVERIFY(pages);
        auto* veil = pages->findChild<QWidget*>("phantomPageVeil", Qt::FindDirectChildrenOnly);
        QVERIFY(veil && !veil->isVisible());
        const auto nav = home.findChildren<QFrame*>("phantomTop");
        const auto footer = home.findChild<QFrame*>("phantomBottom");
        QVERIFY(nav.size() == 2 && footer);
        const auto headerBounds = nav.last()->geometry();
        const auto footerBounds = footer->geometry();
        auto* serverTabs = home.servers()->findChild<QTabBar*>("phantomServerTabs");
        QVERIFY(serverTabs);
        serverTabs->setCurrentIndex(1);  // Local category keeps this timing independent of a public API.

        const auto switchCategory = [&home](const char* name) {
            auto* control = home.findChild<QToolButton*>(QStringLiteral("phantomTab_") + QString::fromLatin1(name));
            if (control && control->menu() && !control->menu()->actions().isEmpty())
                control->menu()->actions().first()->trigger();
        };
        const QList<std::pair<QString, std::function<void()>>> routes{
            { "vanilla", [&] { switchCategory("vanilla"); } },
            { "mods", [&] { switchCategory("mods"); } },
            { "servers", [&] { home.showServers(); } },
            { "maps", [&] { home.discover()->showMaps(); home.showDiscover(); } },
            { "library", [&] { home.showLibrary(); } },
            { "skins", [&] { home.showSkins(); } },
            { "discover", [&] { home.showDiscover(); } },
        };
        const auto rss = [] {
            QFile status(QStringLiteral("/proc/self/status"));
            if (status.open(QIODevice::ReadOnly)) {
                while (!status.atEnd()) {
                    const auto line = status.readLine();
                    if (line.startsWith("VmRSS:"))
                        return QString::fromLatin1(line.sliced(6).simplified());
                }
            }
            return QString();
        };
        const auto beforeRoutes = captureDir.isEmpty() ? QString() : rss();
        for (const auto& [name, open] : routes) {
            QElapsedTimer clock;
            clock.start();
            open();
            auto* page = pages->currentWidget();
            QVERIFY(page && page->isVisible());
            const auto firstGeometry = page->geometry();
            QCoreApplication::processEvents();
            const auto first = clock.nsecsElapsed();
            QCOMPARE(page->geometry(), firstGeometry);
            // Return to a different route before reopening, including Discover itself.
            if (page == home.discover())
                home.showLibrary();
            else
                home.showDiscover();
            clock.restart();
            open();
            QCoreApplication::processEvents();
            const auto repeat = clock.nsecsElapsed();
            QCOMPARE(pages->currentWidget(), page);
            QCOMPARE(footer->geometry(), footerBounds);
            QCOMPARE(nav.last()->geometry(), headerBounds);
            if (!captureDir.isEmpty())
                qInfo().noquote() << "motion route" << name << size << "first/repeat (us)" << first / 1000 << repeat / 1000;
        }

        if (!captureDir.isEmpty()) {
            const auto afterRoutes = rss();
            if (!beforeRoutes.isEmpty() && !afterRoutes.isEmpty())
                qInfo().noquote() << "motion process RSS before/after route sweep" << beforeRoutes << afterRoutes;
            QElapsedTimer postedClock;
            postedClock.start();
            qint64 dispatched = -1;
            QMetaObject::invokeMethod(&home, [&] { dispatched = postedClock.nsecsElapsed(); }, Qt::QueuedConnection);
            for (const auto& route : routes)
                route.second();
            QCoreApplication::processEvents();
            QVERIFY(dispatched >= 0);
            qInfo() << "motion switch burst then dispatch (us)" << dispatched / 1000;
        }

        for (const auto& [text, signal] : QList<std::pair<QString, void (PhantomHome::*)()>>{
                 { "Загрузки", &PhantomHome::downloadsRequested },
                 { "Оформление", &PhantomHome::appearanceRequested },
                 { "Настройки", &PhantomHome::settingsRequested } }) {
            QSignalSpy activated(&home, signal);
            const auto controls = home.findChildren<QToolButton*>();
            const auto found = std::find_if(controls.cbegin(), controls.cend(), [&text](const auto* control) {
                return control->text() == text && control->property("phantomNav").toBool();
            });
            QVERIFY(found != controls.cend());
            QTest::mouseClick(*found, Qt::LeftButton);
            QCOMPARE(activated.count(), 1);
        }

        auto* categories = home.findChild<QStackedWidget*>("discoverCategories");
        QVERIFY(categories);
        auto* categoryVeil = categories->findChild<QWidget*>("phantomPageVeil", Qt::FindDirectChildrenOnly);
        QVERIFY(categoryVeil);
        QPushButton* serverCategory = nullptr;
        QPushButton* packCategory = nullptr;
        for (auto* candidate : home.discover()->findChildren<QPushButton*>()) {
            const auto category = candidate->property("discoverCategory").toString();
            if (category == "servers")
                serverCategory = candidate;
            if (category == "packs")
                packCategory = candidate;
        }
        QVERIFY(serverCategory && packCategory);
        QTest::mouseClick(serverCategory, Qt::LeftButton);
        QCOMPARE(categories->currentIndex(), 1);
        QVERIFY(categoryVeil->isVisible());
        QTest::mouseClick(packCategory, Qt::LeftButton);
        QCOMPARE(categories->currentIndex(), 0);

        auto* disclosureButton = findAction(home.discover(), "morePreferences");
        auto* disclosure = home.discover()->findChild<PhantomMotion::Disclosure*>();
        QVERIFY(disclosureButton && disclosure && disclosure->isHidden());
        disclosureButton->click();
        QVERIFY(!disclosure->isHidden());
        QTRY_COMPARE(disclosure->maximumHeight(), QWIDGETSIZE_MAX);
        QVERIFY(disclosure->height() > 0);
        disclosureButton->click();
        QTRY_VERIFY(disclosure->isHidden());

        catalog->deferNext = true;
        auto* search = findAction(home.discover(), "search");
        QVERIFY(search);
        search->click();
        auto* placeholder = home.discover()->findChild<QWidget*>("phantomCatalogPlaceholder");
        QVERIFY(placeholder && placeholder->isVisible());
        home.showLibrary();
        QVERIFY(!placeholder->isVisible());
        for (const auto* motion : home.discover()->findChildren<PhantomMotion::Tween*>())
            QCOMPARE(motion->state(), QAbstractAnimation::Stopped);
        emit catalog->pageReady({ PagedCatalog::sample(1, Discover::RelevanceTier::Recommended, {}) }, false, false);
        home.showDiscover();
        QVERIFY(!placeholder->isVisible());
        QVERIFY(findAction(home.discover(), "details"));

        home.resize(size - QSize(70, 30));
        QTRY_VERIFY(!veil->isVisible());
        home.showLibrary();
        home.showFullScreen();
        QTRY_VERIFY(home.isFullScreen());
        home.showNormal();
        QTRY_VERIFY(!home.isFullScreen());
        home.resize(size);

        PhantomMotion::setMode(PhantomMotion::Fast);
        home.showSkins();
        QVERIFY(veil->isVisible());
        auto* tween = pages->findChild<PhantomMotion::Tween*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(tween);
        QCOMPARE(tween->duration(), PhantomMotion::duration(PhantomMotion::page));
        PhantomMotion::setMode(PhantomMotion::Off);
        QVERIFY(!veil->isVisible());
        home.showLibrary();
        QVERIFY(!veil->isVisible());

        if (!captureDir.isEmpty()) {
            const auto folder = QDir(captureDir).filePath(QStringLiteral("%1x%2").arg(size.width()).arg(size.height()));
            QVERIFY(QDir().mkpath(folder));
            PhantomMotion::setMode(PhantomMotion::Standard);
            QList<QPixmap> frames{ home.grab() };
            home.showDiscover();
            QElapsedTimer transitionClock;
            transitionClock.start();
            QList<qint64> times{ 0 };
            for (int i = 0; i < 10; ++i) {
                QTest::qWait(16);
                times.append(transitionClock.elapsed());
                frames.append(home.grab());
            }
            QTRY_VERIFY(!veil->isVisible());
            frames.append(home.grab());
            times.append(transitionClock.elapsed());
            for (int i = 0; i < frames.size(); ++i)
                QVERIFY(frames.at(i).save(QDir(folder).filePath(QStringLiteral("frame-%1.png").arg(i, 2, 10, QLatin1Char('0')))));
            qInfo() << "motion frame timestamps (ms)" << times;
        }
    }

    void localizedFileSizeUnits()
    {
        const auto previous = QLocale();
        QLocale::setDefault(QLocale(QStringLiteral("ru_RU")));
        QCOMPARE(StringUtils::humanReadableFileSize(1024), QStringLiteral("1.00 КиБ"));
        QCOMPARE(StringUtils::humanReadableFileSize(1024.0 * 1024.0), QStringLiteral("1.00 МиБ"));
        QLocale::setDefault(previous);
    }

    void localizedInstallCancel()
    {
        POTranslator english(":/phantom/i18n/en.po");
        QVERIFY(QCoreApplication::installTranslator(&english));
        QCOMPARE(DiscoverPage::tr("Изменить фильтры"), QStringLiteral("Edit filters"));
        QCOMPARE(PhantomHome::tr("Прыжки и трассы на время."), QStringLiteral("Jumps and timed courses."));
        QCoreApplication::removeTranslator(&english);

        POTranslator russian(":/phantom/i18n/ru.po");
        QVERIFY(QCoreApplication::installTranslator(&russian));
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&russian); });
        QCOMPARE(PhantomVisuals::cancelButtonText(QStringLiteral("Cancel")), QStringLiteral("Отменить"));
        QCOMPARE(PhantomVisuals::cancelButtonText(QStringLiteral("Повторить")), QStringLiteral("Повторить"));
    }

    void installationCardAppearsBeforeCompletion()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        INISettingsObject settings(root.filePath("launcher.cfg"));
        settings.registerSetting("PhantomLibraryFavorites", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryOrder", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryManualSort", false);
        InstanceList instances(&settings, { root.path() });
        QCOMPARE(instances.loadList(), InstanceList::NoError);
        PhantomLibrary library(&instances, &settings);
        library.resize(1680, 1050);
        library.show();
        auto* task = new InstallationCardProbe;
        library.startInstallation(task, QStringLiteral("Visible pack"), QStringLiteral("1.20.1"), QStringLiteral("default"));
        QTRY_VERIFY(library.installationActive());
        auto* list = library.findChild<QListWidget*>("phantomLibraryList");
        QVERIFY(list);
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Visible pack"));
        auto* percent = library.findChild<QLabel*>("phantomProgressPercent");
        QVERIFY(percent);
        // startInstallation queues Task::start; installationActive() is true
        // before executeTask emits the first progress signal.
        QTRY_COMPARE(percent->text(), QStringLiteral("97%"));
        const auto titles = library.findChildren<QLabel*>("phantomTitle");
        QVERIFY(std::any_of(titles.cbegin(), titles.cend(), [](const auto* label) { return label->text() == QStringLiteral("Visible pack"); }));
        auto* emptyBanner = library.findChild<QWidget*>("phantomLibraryEmptyBanner");
        QVERIFY(emptyBanner && !emptyBanner->isVisible());
        task->finish();
        QTRY_VERIFY(!library.installationActive());
        QTRY_VERIFY(emptyBanner->isVisible());
    }

    void installationUsesCommittedId_data()
    {
        QTest::addColumn<bool>("changeSelection");
        QTest::addColumn<bool>("cancel");
        QTest::newRow("duplicate display name") << false << false;
        QTest::newRow("selection changes during install") << true << false;
        QTest::newRow("cancel") << true << true;
    }

    void installationUsesCommittedId()
    {
        QFETCH(bool, changeSelection);
        QFETCH(bool, cancel);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        for (const auto& id : { QStringLiteral("Duplicate"), QStringLiteral("other") }) {
            QVERIFY(QDir(root.path()).mkdir(id));
            QFile config(root.filePath(id + "/instance.cfg"));
            QVERIFY(config.open(QIODevice::WriteOnly));
            QVERIFY(config.write("name=Duplicate\n") > 0);
        }
        INISettingsObject settings(root.filePath("launcher.cfg"));
        settings.registerSetting("PhantomLibraryFavorites", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryOrder", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryManualSort", false);
        registerInstanceSettings(settings);
        InstanceList instances(&settings, { root.path() });
        QCOMPARE(instances.loadList(), InstanceList::NoError);
        QCOMPARE(instances.count(), 2);

        PhantomLibrary library(&instances, &settings);
        library.show();
        auto* creation = new StagedInstallationProbe;
        creation->setName("Duplicate");
        auto* task = instances.wrapInstanceTask(creation);
        QString committedId;
        connect(task, &Task::succeeded, &library, [&] { committedId = InstanceList::committedInstanceId(task); });
        library.startInstallation(task, "Duplicate");
        QTRY_VERIFY(creation->isRunning());
        if (changeSelection)
            library.setSelectedInstance("other");
        if (cancel)
            QVERIFY(task->abort());
        else
            creation->finish();
        QTRY_VERIFY(!library.installationActive());
        if (cancel) {
            QVERIFY(committedId.isEmpty());
            QCOMPARE(instances.count(), 2);
        } else {
            QCOMPARE(committedId, QStringLiteral("Duplicate(1)"));
            QCOMPARE(instances.count(), 3);
            QVERIFY(instances.getInstanceById(committedId));
        }
        auto* list = library.findChild<QListWidget*>("phantomLibraryList");
        QVERIFY(list && list->currentItem());
        QCOMPARE(list->currentItem()->data(Qt::UserRole).toString(), changeSelection ? QStringLiteral("other") : committedId);
    }

    void libraryCoverRecovers()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir("pack"));
        QFile config(root.filePath("pack/instance.cfg"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        QVERIFY(config.write("name=Pack\nManagedPack=true\nManagedPackType=modrinth\nManagedPackID=pack-id\n") > 0);
        config.close();
        INISettingsObject settings(root.filePath("launcher.cfg"));
        settings.registerSetting("PhantomLibraryFavorites", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryOrder", QStringLiteral("[]"));
        settings.registerSetting("PhantomLibraryManualSort", false);
        registerInstanceSettings(settings);
        InstanceList instances(&settings, { root.path() });
        QCOMPARE(instances.loadList(), InstanceList::NoError);
        int requests = 0;
        PhantomLibrary library(&instances, &settings, nullptr,
                               [&](const QString& provider, const QString& id, const std::function<void(QPixmap)>& done) {
            QCOMPARE(provider, QStringLiteral("modrinth"));
            QCOMPARE(id, QStringLiteral("pack-id"));
            ++requests;
            QPixmap image;
            if (requests > 1) {
                image = QPixmap(24, 24);
                image.fill(Qt::red);
            }
            done(image);
        });
        library.show();
        QCoreApplication::processEvents();
        QCOMPARE(requests, 1);
        library.hide();
        library.show();
        QCOMPARE(requests, 1);
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            library.hide();
            library.show();
            return requests == 2;
        })(), 7000);
        auto* list = library.findChild<QListWidget*>("phantomLibraryList");
        QVERIFY(list && list->item(0));
        QTRY_COMPARE(list->item(0)->icon().pixmap(24, 24).toImage().pixelColor(12, 12), QColor(Qt::red));
        library.hide();
        library.show();
        QCOMPARE(requests, 2);
    }

    void worldSafety()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto source = root.filePath("saves/Test");
        QVERIFY(QDir().mkpath(source));
        QFile level(source + "/level.dat");
        QVERIFY(level.open(QIODevice::WriteOnly));
        // Minimal gzip NBT containing Data.LevelName and Data.GameType.
        const auto bytes = QByteArray::fromHex("1f8b0800000000000203e36260e0626071492c49e460e0f4492d4bcdf14bcc4d656009492d2e6166e0700772422a0b5219181818191800b2ca80b42d000000");
        QCOMPARE(level.write(bytes), bytes.size());
        level.close();
        const auto backup = PhantomSaves::copy(source, root.filePath("backups"));
        QVERIFY(!backup.isEmpty());
        QVERIFY(PhantomSaves::copy(source, source).isEmpty());
        auto restored = PhantomSaves::copy(backup, root.filePath("saves"));
        QVERIFY(!restored.isEmpty() && restored != source);
        World copy{QFileInfo(restored)};
        copy.loadMetadata();
        QCOMPARE(copy.name(),QString("Test"));
        QVERIFY(copy.rename("Restored",false));
        World renamed{QFileInfo(restored)};
        renamed.loadMetadata();
        QCOMPARE(renamed.name(),QString("Restored"));
        QVERIFY(level.open(QIODevice::ReadOnly));
        QCOMPARE(level.readAll(),bytes);
        level.close();
        QFile corrupt(restored + "/level.dat");
        QVERIFY(corrupt.open(QIODevice::WriteOnly));
        corrupt.write("bad data");
        corrupt.close();
        QVERIFY(PhantomSaves::copy(restored, root.filePath("backups")).isEmpty());
    }

    void clientManifest()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto entry=[](QString path, QString state="required"){
            const auto digest=QCryptographicHash::hash("valid",QCryptographicHash::Sha512).toHex();
            return QJsonObject{{"path",path},{"env",QJsonObject{{"client",state}}},
                {"hashes",QJsonObject{{"sha512",QString::fromLatin1(digest)}}}};
        };
        for (auto path:{"a.jar","b.jar.disabled","c.zip"}) {
            QFile f(root.filePath(path));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(path==QString("c.zip")?"changed":"valid");
        }
        auto report=PhantomAudit::verify(root.path(),{entry("a.jar"),entry("b.jar"),entry("c.zip"),entry("d.jar"),
            entry("server.jar","unsupported"),entry("opt.jar","optional"),entry("../bad")});
        QCOMPARE(report.required,5);
        QCOMPARE(report.optional,1);
        QCOMPARE(report.excluded,1);
        QCOMPARE(report.missing,QStringList{"d.jar"});
        QCOMPARE(report.disabled,QStringList{"b.jar"});
        QCOMPARE(report.changed,QStringList{"c.zip"});
        QCOMPARE(report.invalid,QStringList{"../bad"});
    }

    void portableIsolation()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir directory(root.path());
        QVERIFY(directory.mkdir("UserData"));
        QFile legacy(directory.filePath("prismlauncher.cfg"));
        QVERIFY(legacy.open(QIODevice::WriteOnly));
        legacy.close();
        QVERIFY(PhantomDataPaths::portableDirectory(root.path()).isEmpty());

        QFile marker(directory.filePath("portable.txt"));
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        QCOMPARE(PhantomDataPaths::portableDirectory(root.path()), directory.filePath("PhantomData"));
        QVERIFY(legacy.exists());
        QVERIFY(directory.exists("UserData"));
    }

    void bannerResolution()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir directory(root.path());
        QVERIFY(directory.mkpath("banners/mods"));
        QVERIFY(PhantomHome::bannerPath(root.path(), "mods", "magic").isEmpty());
        QFile image(directory.filePath("banners/mods/magic.jpg"));
        QVERIFY(image.open(QIODevice::WriteOnly));
        image.close();
        QCOMPARE(PhantomHome::bannerPath(root.path(), "mods", "magic"), image.fileName());
        QVERIFY(PhantomHome::bannerPath(root.path(), "mods", "technology").isEmpty());
        const auto folder = directory.filePath("banners/mods");
        QFile windowed(QDir(folder).filePath("magic-windowed.png"));
        QFile fullScreen(QDir(folder).filePath("minecraft-fullscreen.webp"));
        QVERIFY(windowed.open(QIODevice::WriteOnly));
        QVERIFY(fullScreen.open(QIODevice::WriteOnly));
        QCOMPARE(PhantomVisuals::Banner::bannerPath(folder, "magic", false, false), windowed.fileName());
        QCOMPARE(PhantomVisuals::Banner::bannerPath(folder, "magic", true, true), image.fileName());
        QCOMPARE(PhantomVisuals::Banner::bannerPath(folder, "technology", true, true), fullScreen.fileName());
    }

    void transitionFrames()
    {
        const auto previous = PhantomMotion::mode();
        const auto restore = qScopeGuard([previous] { PhantomMotion::setMode(previous); });
        PhantomMotion::setMode(PhantomMotion::Standard);
        PhantomMotion::Stack stack;
        stack.resize(430, 250);
        stack.setPalette(DarkTheme().colorScheme());
        stack.setAutoFillBackground(true);
        auto* first = new QWidget;
        first->setStyleSheet("background: #101014;");
        stack.addWidget(first);
        auto* page = new QWidget;
        page->setStyleSheet("background: #101014;");
        auto* stripe = new QWidget(page);
        stripe->setStyleSheet("background: #ffffff;");
        stripe->setGeometry(40, 30, 200, 30);
        stack.addWidget(page);
        stack.show();
        QVERIFY(QTest::qWaitForWindowExposed(&stack));
        stack.showPage(page);
        auto* tween = stack.findChild<PhantomMotion::Tween*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(tween && tween->state() == QAbstractAnimation::Running);
        QCOMPARE(tween->duration(), PhantomMotion::page);
        const auto initial = stack.grab().toImage();
        QTRY_VERIFY(tween->currentTime() > 0);
        tween->setCurrentTime(80);
        const auto intermediate = stack.grab().toImage();
        tween->setCurrentTime(PhantomMotion::page);
        const auto finalFrame = stack.grab().toImage();
        const auto sample = [](const QImage& image, int y) {
            return image.pixelColor(QPoint(70, y) * image.devicePixelRatio()).red();
        };
        QVERIFY(sample(initial, 34) < sample(finalFrame, 34));
        QVERIFY(sample(intermediate, 50) > sample(initial, 50));
        QVERIFY(sample(intermediate, 50) < sample(finalFrame, 50));
        QCOMPARE(sample(initial, 64), sample(finalFrame, 64));
        stack.showPage(first);
        tween->setCurrentTime(80);
        const auto beforeReverse = stack.grab().toImage();
        stack.showPage(page);
        QCOMPARE(sample(stack.grab().toImage(), 50), sample(beforeReverse, 50));
        tween->setCurrentTime(PhantomMotion::page);

        auto* transparent = new QWidget;
        auto light = transparent->palette();
        light.setColor(QPalette::Window, Qt::white);
        transparent->setPalette(light);
        stack.addWidget(transparent);
        stack.showPage(transparent);
        tween->setCurrentTime(PhantomMotion::page - 1);
        const auto transparentTransition = stack.grab().toImage();
        tween->setCurrentTime(PhantomMotion::page);
        QCOMPARE(sample(transparentTransition, 110), sample(stack.grab().toImage(), 110));
        QCOMPARE(tween->state(), QAbstractAnimation::Stopped);

        const auto path = qEnvironmentVariable("PHANTOM_NATIVE_CAPTURES");
        if (!path.isEmpty()) {
            QVERIFY(QDir().mkpath(path));
            QVERIFY(initial.save(QDir(path).filePath("page-0.png")));
            QVERIFY(intermediate.save(QDir(path).filePath("page-80.png")));
            QVERIFY(finalFrame.save(QDir(path).filePath("page-235.png")));
        }
    }

    void popupShape()
    {
        const auto previous = PhantomMotion::mode();
        const auto restore = qScopeGuard([previous] { PhantomMotion::setMode(previous); });
        PhantomMotion::setMode(PhantomMotion::Off);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        PhantomHome home(new QWidget, root.path(), nullptr, new PagedCatalog);
        home.setStyleSheet(PhantomVisuals::styleSheet(false));
        home.resize(950, 690);
        home.show();
        QVERIFY(QTest::qWaitForWindowExposed(&home));
        auto* vanilla = home.findChild<QToolButton*>("phantomTab_vanilla");
        QVERIFY(vanilla && vanilla->menu());
        auto* menu = vanilla->menu();
        menu->popup(vanilla->mapToGlobal(QPoint(0, vanilla->height())));
        QTRY_VERIFY(roundedPopupRegion(menu));
        QVERIFY(menu->windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(menu->testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(menu->styleSheet().contains(QStringLiteral("border: 0")));
        const auto menuPixels = menu->grab();
        menu->hide();

        for (auto* category : home.discover()->findChildren<QPushButton*>()) {
            if (category->property("discoverCategory").toString() == "servers")
                category->click();
        }
        QComboBox* priority = nullptr;
        for (auto* combo : home.discover()->findChildren<QComboBox*>()) {
            if (combo->accessibleName() == QStringLiteral("Что для тебя важнее всего?"))
                priority = dynamic_cast<PhantomVisuals::ComboBox*>(combo);
        }
        QVERIFY(priority && priority->isVisible());
        priority->showPopup();
        auto* container = priority->view()->window();
        QVERIFY(roundedPopupRegion(container));
        QCOMPARE(priority->view()->frameShape(), QFrame::NoFrame);
        QCOMPARE(priority->view()->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
        const auto firstGeometry = container->geometry();
        const auto firstViewport = priority->view()->viewport()->geometry();
        QVERIFY(!firstViewport.isEmpty());
        QVERIFY(priority->view()->visualRect(priority->view()->currentIndex()).isValid());
        const auto comboPixels = container->grab();
        for (const auto& pixels : { menuPixels, comboPixels }) {
            const auto image = pixels.toImage();
            QVERIFY(image.hasAlphaChannel());
            const auto bounds = image.rect();
            for (const auto& corner : { bounds.topLeft(), bounds.topRight(), bounds.bottomLeft(), bounds.bottomRight() })
                QCOMPARE(image.pixelColor(corner).alpha(), 0);
            QCOMPARE(image.pixelColor(bounds.center()).alpha(), 255);
        }
        QCoreApplication::processEvents();
        QCOMPARE(container->geometry(), firstGeometry);
        QCOMPARE(priority->view()->viewport()->geometry(), firstViewport);
        QCOMPARE(priority->view()->currentIndex().row(), priority->currentIndex());
        priority->hidePopup();

        const auto path = qEnvironmentVariable("PHANTOM_NATIVE_CAPTURES");
        if (!path.isEmpty()) {
            QVERIFY(QDir().mkpath(path));
            QVERIFY(menuPixels.save(QDir(path).filePath("vanilla-menu.png")));
            QVERIFY(comboPixels.save(QDir(path).filePath("discover-priority.png")));
        }

        if (QGuiApplication::platformName() != QStringLiteral("windows"))
            return;
        QVERIFY(!QApplication::isEffectEnabled(Qt::UI_AnimateMenu));
        QVERIFY(!QApplication::isEffectEnabled(Qt::UI_AnimateCombo));
        PhantomMotion::setMode(PhantomMotion::Standard);
        home.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&home));
        priority->showPopup();
        auto* opening = container->findChild<PhantomMotion::Tween*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(opening && opening->state() == QAbstractAnimation::Running);
        QCOMPARE(opening->duration(), PhantomMotion::popup);
        QVERIFY(container->windowOpacity() < 0.4);
        opening->setCurrentTime(65);
        QVERIFY(container->windowOpacity() > 0.5 && container->windowOpacity() < 0.95);
        QVERIFY(roundedPopupRegion(container));
        if (!path.isEmpty())
            QVERIFY(priority->screen()->grabWindow(container->winId()).save(QDir(path).filePath("discover-priority-opening.png")));
        opening->setCurrentTime(PhantomMotion::popup);
        QCOMPARE(container->windowOpacity(), 1.0);
        priority->hidePopup();
        QVERIFY(!container->isVisible());
        const auto windows = QApplication::topLevelWidgets();
        const auto closing = std::find_if(windows.cbegin(), windows.cend(), [](const QWidget* widget) {
            return widget->objectName() == "phantomClosingPopup" && widget->isVisible();
        });
        QVERIFY(closing != windows.cend());
        QVERIFY((*closing)->windowFlags().testFlag(Qt::WindowTransparentForInput));
        auto* dimming = (*closing)->findChild<PhantomMotion::Tween*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(dimming && dimming->state() == QAbstractAnimation::Running);
        dimming->setCurrentTime(90);
        QVERIFY((*closing)->windowOpacity() > 0.15 && (*closing)->windowOpacity() < 0.4);
        if (!path.isEmpty())
            QVERIFY(priority->screen()->grabWindow((*closing)->winId()).save(QDir(path).filePath("discover-priority-closing.png")));
        const qreal reversingOpacity = (*closing)->windowOpacity();
        priority->showPopup();
        QCOMPARE(container->windowOpacity(), reversingOpacity);
        QCOMPARE((*closing)->windowOpacity(), 0.0);
        opening->setCurrentTime(PhantomMotion::popup);
        QTest::keyClick(priority->view(), Qt::Key_Escape);
        QTRY_VERIFY(!container->isVisible());
        PhantomMotion::setMode(PhantomMotion::Off);
        QVERIFY(!(*closing)->isVisible());
    }

    void nativeMotionFrames_data()
    {
        QTest::addColumn<bool>("fullscreen");
        QTest::newRow("windowed") << false;
        QTest::newRow("fullscreen") << true;
    }

    void nativeMotionFrames()
    {
        if (QGuiApplication::platformName() != QStringLiteral("windows"))
            QSKIP("Requires the native Windows platform plugin");
        QFETCH(bool, fullscreen);
        const auto previous = PhantomMotion::mode();
        const auto restore = qScopeGuard([previous] { PhantomMotion::setMode(previous); });
        PhantomMotion::setMode(PhantomMotion::Standard);
        const auto rootPath = qEnvironmentVariable("PHANTOM_NATIVE_CAPTURES");
        const QString mode = fullscreen ? QStringLiteral("fullscreen") : QStringLiteral("windowed");
        const QDir output(QDir(rootPath).filePath(mode));
        QVERIFY(rootPath.isEmpty() || QDir().mkpath(output.path()));

        QTemporaryDir root;
        QVERIFY(root.isValid());
        PhantomHome home(new QWidget, root.path(), nullptr, new PagedCatalog);
        home.setStyleSheet(PhantomVisuals::styleSheet(false));
        home.resize(1280, 720);
        if (fullscreen)
            home.showFullScreen();
        else
            home.show();
        QVERIFY(QTest::qWaitForWindowExposed(&home));
        home.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&home));
        QCOMPARE(home.isFullScreen(), fullscreen);
        qInfo() << "Native Windows window/screen/DPR" << home.size() << home.screen()->geometry().size() << home.devicePixelRatioF();

        using Frames = QList<std::pair<qint64, QPixmap>>;
        const auto capture = [&](int count, Frames& frames, const std::function<void()>& action) {
            if (rootPath.isEmpty()) {
                action();
                return;
            }
            QElapsedTimer clock;
            clock.start();
            auto* screen = home.screen();
            const auto area = QRect(home.mapToGlobal(QPoint()), home.size()).intersected(screen->geometry());
            const auto offset = area.topLeft() - screen->geometry().topLeft();
            frames.append({ 0, screen->grabWindow(0, offset.x(), offset.y(), area.width(), area.height()) });
            clock.restart();
            action();
            // The first post-input sample should come from the compositor,
            // rather than the desktop buffer from before input was processed.
            for (int i = 0; i < count; ++i) {
                QTest::qWait(i == 0 ? 8 : 16);
                frames.append({ clock.elapsed(), screen->grabWindow(0, offset.x(), offset.y(), area.width(), area.height()) });
            }
        };
        const auto save = [&](const QString& name, const Frames& frames) {
            for (qsizetype i = 0; i < frames.size(); ++i) {
                const auto& [time, pixels] = frames[i];
                const auto file = QStringLiteral("%1-%2-%3ms.png").arg(name).arg(i, 2, 10, QLatin1Char('0')).arg(time);
                QVERIFY(pixels.save(output.filePath(file)));
            }
        };

        auto* vanilla = home.findChild<QToolButton*>("phantomTab_vanilla");
        QVERIFY(vanilla && vanilla->menu());
        auto* menu = vanilla->menu();
        const auto point = vanilla->mapToGlobal(QPoint(0, vanilla->height()));
        QTest::qWait(100);
        Frames openingMenu;
        capture(12, openingMenu, [&] { menu->popup(point); });
        QTRY_VERIFY(roundedPopupRegion(menu));
        QTRY_COMPARE(menu->windowOpacity(), 1.0);
        const QRect menuBounds = menu->geometry();
        Frames closingMenu;
        capture(12, closingMenu, [&] { QTest::keyClick(menu, Qt::Key_Escape); });
        QVERIFY(!menu->isVisible());
        menu->popup(point);
        QCoreApplication::processEvents();
        QTest::keyClick(menu, Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible());
        menu->popup(point);
        QTRY_COMPARE(menu->geometry(), menuBounds);
        QTRY_COMPARE(menu->windowOpacity(), 1.0);
        menu->hide();

        QPushButton* packs = nullptr;
        for (auto* category : home.discover()->findChildren<QPushButton*>()) {
            const auto id = category->property("discoverCategory").toString();
            if (id == "servers")
                category->click();
            else if (id == "packs")
                packs = category;
        }
        PhantomVisuals::ComboBox* priority = nullptr;
        for (auto* combo : home.discover()->findChildren<QComboBox*>()) {
            if (combo->isVisible() && combo->accessibleName() == QStringLiteral("Что для тебя важнее всего?")) {
                priority = dynamic_cast<PhantomVisuals::ComboBox*>(combo);
                break;
            }
        }
        QVERIFY(priority && priority->isVisible() && packs);
        QTest::qWait(PhantomMotion::page + 32);
        priority->setFocus();
        Frames openingCombo;
        capture(12, openingCombo, [&] { QTest::keyClick(priority, Qt::Key_F4); });
        auto* popup = priority->view()->window();
        QVERIFY(popup->isVisible());
        QTRY_COMPARE(popup->windowOpacity(), 1.0);
        const auto bounds = popup->geometry();
        Frames closingCombo;
        capture(12, closingCombo, [&] { QTest::keyClick(priority->view(), Qt::Key_Escape); });
        QVERIFY(!popup->isVisible());
        QTRY_COMPARE(QApplication::focusWidget(), static_cast<QWidget*>(priority));
        priority->showPopup();
        priority->hidePopup();
        priority->showPopup();
        QTRY_COMPARE(popup->geometry(), bounds);
        priority->hidePopup();
        packs->click();

        auto* toggle = findAction(home.discover(), "morePreferences");
        auto* disclosure = home.discover()->findChild<PhantomMotion::Disclosure*>();
        QVERIFY(toggle && disclosure && disclosure->isHidden());
        auto* motion = disclosure->findChild<PhantomMotion::Tween*>();
        auto* filterScroll = home.discover()->findChild<QScrollArea*>("discoverScroll");
        QVERIFY(motion && filterScroll);
        filterScroll->ensureWidgetVisible(toggle, 0, 170);
        QTest::qWait(PhantomMotion::page + 32);

        Frames expanding;
        capture(12, expanding, [&] { toggle->click(); });
        QTRY_COMPARE(disclosure->maximumHeight(), QWIDGETSIZE_MAX);
        Frames collapsing;
        capture(12, collapsing, [&] { toggle->click(); });
        QTRY_VERIFY(disclosure->isHidden());

        toggle->click();
        motion->setCurrentTime(75);
        toggle->click();
        const int before = disclosure->maximumHeight();
        QVERIFY(before > 0 && !disclosure->isHidden());
        toggle->click();
        QCOMPARE(disclosure->maximumHeight(), before);
        toggle->click();
        QTRY_VERIFY(disclosure->isHidden());

        Frames navigation;
        capture(15, navigation, [&] { home.showLibrary(); });
        save("menu-open", openingMenu);
        save("menu-close", closingMenu);
        save("combo-open", openingCombo);
        save("combo-close", closingCombo);
        save("filters-open", expanding);
        save("filters-close", collapsing);
        save("page", navigation);
    }

    void preparationOutcomes()
    {
        PreparationProbe failed;
        QSignalSpy success(&failed, &Task::succeeded);
        failed.start();
        failed.download->interrupt();
        QCOMPARE(failed.getState(), Task::State::Failed);
        QVERIFY(failed.failReason().contains("Connection lost"));
        QCOMPARE(success.count(), 0);

        PreparationProbe cancelled;
        cancelled.start();
        QVERIFY(cancelled.abort());
        QCOMPARE(cancelled.getState(), Task::State::AbortedByUser);

        PreparationProbe retry;
        retry.start();
        retry.download->complete();
        QVERIFY(retry.wasSuccessful());
    }

    void cachedAssetWithoutNetwork()
    {
        QTemporaryDir cache;
        QVERIFY(cache.isValid());
        const auto original = QDir::currentPath();
        const auto restore = qScopeGuard([original] { QDir::setCurrent(original); });
        QVERIFY(QDir::setCurrent(cache.path()));
        AssetObject asset;
        asset.hash = QStringLiteral("a9993e364706816aba3e25717850c26c9cd0d89d");
        asset.size = 3;
        QVERIFY(QDir().mkpath(QFileInfo(asset.getLocalPath()).path()));
        QFile file(asset.getLocalPath());
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("abc"), qint64(3));
        file.close();
        QVERIFY(!asset.getDownloadAction());
    }

    void sharedLibraryCache()
    {
        QTemporaryDir cache;
        QVERIFY(cache.isValid());
        QFile client(cache.filePath("client.jar"));
        QFile library(cache.filePath("library.jar"));
        const QStringList paths{ client.fileName(), library.fileName() };
        QVERIFY(!LibrariesTask::filesPresent(paths));
        for (auto* file : { &client, &library }) {
            QVERIFY(file->open(QIODevice::WriteOnly));
            QCOMPARE(file->write("data"), qint64(4));
            file->close();
        }
        QVERIFY(LibrariesTask::filesPresent(paths));
        QVERIFY(LibrariesTask::filesPresent(paths));
        QVERIFY(library.remove());
        QVERIFY(!LibrariesTask::filesPresent(paths));
        QVERIFY(library.open(QIODevice::WriteOnly));
        QVERIFY(!LibrariesTask::filesPresent(paths));
        QCOMPARE(library.write("data"), qint64(4));
        library.close();
        QVERIFY(LibrariesTask::filesPresent(paths));
    }

    void cachedOwnership()
    {
        AccountList accounts;
        const auto local = MinecraftAccount::createOffline("PhantomTest");
        accounts.addAccount(local);
        accounts.setDefaultAccount(local);
        QVERIFY(!local->ownsMinecraft());
        QCOMPARE(LaunchController::initialLaunchMode(nullptr, LaunchMode::Normal), LaunchMode::Demo);
        QCOMPARE(LaunchController::initialLaunchMode(local, LaunchMode::Demo), LaunchMode::Demo);
        QCOMPARE(LaunchController::initialLaunchMode(local, LaunchMode::Offline), LaunchMode::Offline);
        const auto restored = MinecraftAccount::loadFromJsonV3(local->saveToJson());
        QVERIFY(restored);
        auto session = std::make_shared<AuthSession>();
        session->launchMode = LaunchController::initialLaunchMode(restored, LaunchMode::Normal);
        restored->fillSession(session);
        QCOMPARE(session->launchMode, LaunchMode::Offline);
        QCOMPARE(session->player_name, QStringLiteral("PhantomTest"));
        QCOMPARE(session->uuid, local->profileId());
        QVERIFY(!session->uuid.isEmpty());
        QCOMPARE(session->access_token, QStringLiteral("0"));
        QCOMPARE(session->user_type, QStringLiteral("offline"));

        auto microsoftData = local->saveToJson();
        microsoftData.insert("type", "MSA");
        microsoftData.remove("entitlement");
        const auto legacy = MinecraftAccount::loadFromJsonV3(microsoftData);
        QVERIFY(legacy);
        QVERIFY(!legacy->hasRecordedOwnership());
        QVERIFY(!legacy->saveToJson().contains("entitlement"));

        microsoftData.insert("entitlement", QJsonObject{{ "ownsMinecraft", true }, { "canPlayMinecraft", true }});
        const auto owner = MinecraftAccount::loadFromJsonV3(microsoftData);
        QVERIFY(owner);
        QVERIFY(owner->hasRecordedOwnership());
        QCOMPARE(LaunchController::initialLaunchMode(owner, LaunchMode::Normal), LaunchMode::Normal);
        QCOMPARE(LaunchController::initialLaunchMode(owner, LaunchMode::Offline), LaunchMode::Offline);
        microsoftData.insert("entitlement", QJsonObject{{ "ownsMinecraft", false }, { "canPlayMinecraft", false }});
        const auto unlicensed = MinecraftAccount::loadFromJsonV3(microsoftData);
        QVERIFY(unlicensed);
        QCOMPARE(LaunchController::initialLaunchMode(unlicensed, LaunchMode::Normal), LaunchMode::Demo);
    }

    void discoverResultsAndDetails()
    {
        auto* catalog = new PagedCatalog;
        DiscoverPage discover({}, nullptr, catalog);
        discover.setStyleSheet(PhantomVisuals::styleSheet(false));
        discover.resize(1280, 720);
        discover.show();
        discover.restoreFilters({ { "preferences", QJsonArray{ "quests", "magic" } }, { "version", "1.21.1" }, { "view", "grid" } });

        QList<Discover::Recommendation> installs;
        connect(&discover, &DiscoverPage::installRequested, &discover, [&installs](const auto& selection) {
            installs.append(selection);
        });
        auto* search = findAction(&discover, "search");
        QVERIFY(search);
        search->click();
        QCoreApplication::processEvents();
        QVERIFY(findAction(&discover, "grid")->isChecked());
        findAction(&discover, "list")->click();
        QCOMPARE(discover.savedFilters().value("view").toString(), "list");

        auto* partial = discover.findChild<QFrame*>("discoverCard");
        QVERIFY(partial && partial->isVisible());
        const auto hints = discover.findChildren<QLabel*>("phantomMuted");
        QVERIFY(std::any_of(hints.cbegin(), hints.cend(), [](const auto* hint) {
            return hint->isVisible() && hint->text().startsWith(QStringLiteral("Полных совпадений"));
        }));
        auto* cover = partial->findChild<QLabel*>("discoverImage");
        QVERIFY(cover && cover->pixmap().isNull());
        auto* cardTitle = partial->findChild<QLabel*>("discoverPanelTitle");
        QVERIFY(cardTitle && !cardTitle->geometry().intersects(cover->geometry()));
        findAction(partial, "install")->click();
        QCOMPARE(installs.size(), 1);
        QCOMPARE(installs.last().file.fileId.toString(), "current");

        findAction(partial, "details")->click();
        auto* tabs = discover.findChild<QTabWidget*>("discoverTabs");
        QVERIFY(tabs && tabs->isVisible());
        auto* projectTitle = tabs->parentWidget()->findChild<QLabel*>("discoverProjectTitle");
        QVERIFY(projectTitle);
        auto* headerCover = projectTitle->parentWidget()->findChild<QLabel*>("discoverImage");
        QVERIFY(headerCover && !projectTitle->geometry().intersects(headerCover->geometry()));
        findAction(&discover, "detailsInstall")->click();
        QCOMPARE(installs.size(), 2);
        findAction(&discover, "authorDescription")->click();
        auto* author = tabs->findChild<QTextBrowser*>("discoverAuthorText");
        QVERIFY(author && author->isVisible());
        QVERIFY(author->toPlainText().trimmed().endsWith(QStringLiteral("Follow the quest book.")));
        tabs->setCurrentIndex(1);
        QVERIFY(!findAction(tabs, "preview"));
        tabs->setCurrentIndex(2);
        auto* versions = tabs->findChild<QTreeWidget*>("discoverVersions");
        QVERIFY(versions);
        QCOMPARE(versions->topLevelItemCount(), 2);
        versions->setCurrentItem(versions->topLevelItem(1));
        findAction(tabs, "installVersion")->click();
        QCOMPARE(installs.size(), 3);
        QCOMPARE(installs.last().file.fileId.toString(), "older");
        QCOMPARE(installs.last().requestedVersion, "1.21.1");
        QCOMPARE(installs.last().requestedLoader, "Fabric");
        findAction(&discover, "back")->click();

        catalog->failNext = true;
        auto* more = findAction(&discover, "more");
        QVERIFY(more);
        more->click();
        const auto* status = discover.findChild<QLabel*>("phantomDiscoverStatus");
        QVERIFY(status->isVisible() && status->text().contains("Modrinth"));
        QCOMPARE(discover.findChildren<QFrame*>("discoverCard").size(), 1);
        QVERIFY(more->isEnabled());
        more->click();
        QCOMPARE(catalog->offsets, (QList{ 0, ResourceAPI::SearchPageSize, ResourceAPI::SearchPageSize }));
        QVERIFY(partial->isVisible());
        QCOMPARE(discover.findChildren<QFrame*>("discoverCard").size(), 10);
        findAction(&discover, "grid")->click();
        auto* scroll = discover.findChild<QScrollArea*>("discoverScroll");
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
        auto* recommended = findAction(&discover, "details");
        for (auto* card : discover.findChildren<QFrame*>("discoverCard")) {
            if (card->property("projectId").toString() == "pack1")
                recommended = findAction(card, "details");
        }
        QVERIFY(recommended);
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum() / 2);
        const auto position = scroll->verticalScrollBar()->value();
        const auto filters = discover.savedFilters();
        recommended->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* gallery = discover.findChild<QTabWidget*>("discoverTabs");
        QVERIFY(gallery && gallery->isVisible());
        gallery->setCurrentIndex(1);
        auto* preview = findAction(gallery, "preview");
        QVERIFY(preview);
        preview->click();
        auto* zoom = discover.findChild<QDialog*>("discoverZoom");
        QVERIFY(zoom && zoom->isVisible());
        zoom->close();
        findAction(&discover, "back")->click();
        QCoreApplication::processEvents();
        QCOMPARE(scroll->verticalScrollBar()->value(), position);
        QCOMPARE(discover.savedFilters(), filters);
    }

    void skinPreview()
    {
        PhantomSkinPreview preview;
        preview.resize(300, 450);
        const auto texture = explorerSkin(QColor("#7951D6"), QColor("#513449"), QColor("#F6BD95"));
        preview.setSkin(texture, false);
        const auto initial = preview.grab().toImage();
        const QPoint start(50, 100), end(200, 125);
        QMouseEvent press(QEvent::MouseButtonPress, start, preview.mapToGlobal(start), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent drag(QEvent::MouseMove, end, preview.mapToGlobal(end), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, end, preview.mapToGlobal(end), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&preview, &press);
        QApplication::sendEvent(&preview, &drag);
        QApplication::sendEvent(&preview, &release);
        QVERIFY(preview.grab().toImage() != initial);
        preview.resetView();
        QCOMPARE(preview.grab().toImage(), initial);
        preview.setSkin(texture, true);
        QVERIFY(preview.grab().toImage() != initial);

        auto noHat = texture;
        QPainter cover(&noHat);
        cover.setCompositionMode(QPainter::CompositionMode_Source);
        cover.fillRect(32, 0, 32, 16, Qt::transparent);
        cover.end();
        preview.setSkin(noHat, false);
        QVERIFY(preview.grab().toImage() != initial);
    }

    void layout_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1280x720") << QSize(1280, 720);
        QTest::newRow("1680x1050") << QSize(1680, 1050);
        QTest::newRow("1920x1080") << QSize(1920, 1080);
    }

    void layout()
    {
        QFETCH(QSize, size);
        const auto previousLocale = QLocale();
        const auto restoreLocale = qScopeGuard([previousLocale] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale(QLocale::Russian));
        const auto captureDir = qEnvironmentVariable("PHANTOM_VISUAL_CAPTURES");
        if (!captureDir.isEmpty()) {
            const QDir fonts(qEnvironmentVariable("QT_QPA_FONTDIR"));
            for (const auto* filename : { "segoeui.ttf", "segoeuib.ttf", "seguisym.ttf" }) {
                const auto fontPath = fonts.filePath(filename);
                if (QFile::exists(fontPath))
                    QFontDatabase::addApplicationFont(fontPath);
            }
            QApplication::setFont(QFont(QStringLiteral("Segoe UI")));
            QApplication::setStyle("Fusion");
            QApplication::setPalette(DarkTheme().colorScheme());
        }
        QJsonObject snapshot;
        const auto snapshotPath = qEnvironmentVariable("PHANTOM_MODRINTH_SNAPSHOT");
        if (!captureDir.isEmpty() && !snapshotPath.isEmpty()) {
            QFile snapshotFile(snapshotPath);
            QVERIFY2(snapshotFile.open(QIODevice::ReadOnly), qPrintable(snapshotFile.errorString()));
            snapshot = QJsonDocument::fromJson(snapshotFile.readAll()).object();
            QVERIFY(!snapshot.isEmpty());
        }
        auto* captureCatalog = snapshot.isEmpty() ? nullptr : new CaptureCatalog(snapshot);
        QTemporaryDir libraryRoot;
        QVERIFY(libraryRoot.isValid());
        INISettingsObject librarySettings(libraryRoot.filePath("launcher.cfg"));
        librarySettings.registerSetting("PhantomLibraryFavorites", QStringLiteral("[]"));
        librarySettings.registerSetting("PhantomLibraryOrder", QStringLiteral("[]"));
        librarySettings.registerSetting("PhantomLibraryManualSort", false);
        registerInstanceSettings(librarySettings);
        librarySettings.set("JavaPath",QStringLiteral("C:/private/javaw.exe"));
        librarySettings.set("JavaVersion",QStringLiteral("21.0.5"));
        librarySettings.set("MinecraftWinWidth",854);
        librarySettings.set("MinecraftWinHeight",480);
        QDir root(libraryRoot.path());
        for (const auto* id : { "vanilla-test", "fabric-test" }) {
            QVERIFY(root.mkpath(id));
            QFile config(root.filePath(QString(id) + "/instance.cfg"));
            QVERIFY(config.open(QIODevice::WriteOnly));
            config.write(id == QStringLiteral("fabric-test") ? "name=Fabric test installation\nlastLaunchTime=1767600000000\ntotalTimePlayed=3720\n"
                                                             : "name=Vanilla test installation\n");
        }
        InstanceList instances(&librarySettings, { root.absolutePath() });
        QCOMPARE(instances.loadList(), InstanceList::NoError);
        QCOMPARE(instances.count(), 2);
        for (int i = 0; i < instances.count(); ++i) {
            auto* installed = instances.at(i);
            installed->settings();
            auto* profile = installed->getPackProfile();
            const auto addComponent = [profile](const QString& id, const QString& version) {
                auto file = std::make_shared<VersionFile>();
                file->uid = id;
                file->version = version;
                profile->appendComponent(makeShared<Component>(profile, id, file));
            };
            addComponent("net.minecraft", "1.21.1");
            if (installed->id() == QStringLiteral("fabric-test"))
                addComponent("net.fabricmc.fabric-loader", "0.16.0");
        }
        auto* fabric = instances.getInstanceById("fabric-test");
        QVERIFY(fabric);
        auto* profile = fabric->getPackProfile();
        QVERIFY(profile->setComponentVersion("net.neoforged", "21.1.1", false));
        QCOMPARE(profile->getComponentVersion("net.neoforged"), QStringLiteral("21.1.1"));
        QVERIFY(QDir().mkpath(fabric->modsRoot()));
        const auto jar = QDir(fabric->modsRoot()).filePath("example.jar");
        QFile fixture(jar);
        QVERIFY(fixture.open(QIODevice::WriteOnly));
        // ZIP with just a fabric.mod.json, no executable code.
        fixture.write(QByteArray::fromBase64("UEsDBBQAAAAAALh+jF0S4TVzRQAAAEUAAAAPAAAAZmFicmljLm1vZC5qc29ueyJzY2hlbWFWZXJzaW9uIjoxLCJpZCI6ImV4YW1wbGUiLCJ2ZXJzaW9uIjoiMS4wLjAiLCJuYW1lIjoiRXhhbXBsZSJ9UEsBAhQDFAAAAAAAuH6MXRLhNXNFAAAARQAAAA8AAAAAAAAAAAAAAIABAAAAAGZhYnJpYy5tb2QuanNvblBLBQYAAAAAAQABAD0AAAByAAAAAAA="));
        fixture.close();
        auto* library = new PhantomLibrary(&instances, &librarySettings);
        library->setSelectedInstance(QStringLiteral("fabric-test"));
        QTemporaryDir skinRoot;
        QVERIFY(skinRoot.isValid());
        PhantomHome home(library, skinRoot.path(), nullptr, captureCatalog);
        auto* tools = new QMenu(&home);
        auto* mode = tools->addAction("Fullscreen");
        mode->setObjectName("phantomFullScreen");
        mode->setCheckable(true);
        home.setUtilitiesMenu(tools);
        const auto previousMotion = PhantomMotion::mode();
        const auto restoreMotion = qScopeGuard([previousMotion] { PhantomMotion::setMode(previousMotion); });
        PhantomMotion::setMode(PhantomMotion::Off);
        home.resize(size);
        home.show();
        QCoreApplication::processEvents();

        const QLabel* banner = nullptr;
        for (auto* title : home.discover()->findChildren<QLabel*>("discoverHeroTitle")) {
            if (title->isVisible()) {
                banner = title;
                break;
            }
        }
        QVERIFY(banner && banner->isVisible());
        QCOMPARE(home.size(), size);
        QVERIFY(home.rect().contains(QRect(banner->mapTo(&home, QPoint()), banner->size())));

        QVERIFY(home.discover()->isVisible());
        QVERIFY(!home.findChild<QToolButton*>("phantomTab_maps"));
        home.discover()->showMaps();
        auto* mapPage = home.discover()->findChild<QWidget*>("mapsPage");
        QVERIFY(mapPage && mapPage->isVisible());
        auto* query = mapPage->findChild<QLineEdit*>();
        auto* findMaps = findAction(mapPage, "mapSearch");
        QVERIFY(query && findMaps);
        {
            MapBrowserProbe probe;
            QDesktopServices::setUrlHandler("https", &probe, "receive");
            const auto cleanup = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
            query->setText("Skyblock & Parkour");
            findMaps->click();
            QCOMPARE(probe.opened.host(), "www.curseforge.com");
            QCOMPARE(QUrlQuery(probe.opened).queryItemValue("search", QUrl::FullyDecoded), query->text());
            query->clear();
        }
        home.discover()->restoreFilters({});
        if (!captureDir.isEmpty()) {
            QVERIFY(QDir().mkpath(captureDir));
            const bool compact = DiscoverPage::usesCompactLayout(home.discover()->size());
            mode->setChecked(!compact);
            const auto suffix = QString("%1x%2-%3.png").arg(size.width()).arg(size.height()).arg(compact ? "windowed" : "wide");
            const auto capture = [&](const QString& name, const QPixmap& pixels) {
                return pixels.save(QDir(captureDir).filePath(name + "-" + suffix));
            };

            auto* discover = home.discover();
            discover->setVersions({ { "1.20.1", "release" } });
            discover->restoreFilters({ { "preferences", snapshot.value("preferences").toArray() },
                                       { "version", snapshot.value("minecraft").toString() },
                                       { "loader", static_cast<int>(ModPlatform::Forge) } });
            QCoreApplication::processEvents();
            QVERIFY(capture("personal", home.grab()));
            auto* mods = home.findChild<QToolButton*>("phantomTab_mods");
            QVERIFY(mods && mods->menu());
            auto* popup = mods->menu();
            popup->popup(mods->mapToGlobal(QPoint(0, mods->height() + 4)));
            QCoreApplication::processEvents();
            popup->setActiveAction(popup->actions().constFirst());
            auto popupShot = home.grab();
            {
                QPainter painter(&popupShot);
                painter.drawPixmap(home.mapFromGlobal(popup->mapToGlobal(QPoint())), popup->grab());
            }
            QVERIFY(capture("menu", popupShot));
            popup->hide();

            const auto captureModes = [&](const QString& window) {
                const auto saved = discover->savedFilters();
                discover->showMaps();
                QCoreApplication::processEvents();
                QVERIFY(mapPage->isVisible());
                QCOMPARE(mapPage->findChildren<QComboBox*>().size(), 3);
                QVERIFY(!mapPage->findChild<QProgressBar*>());
                QVERIFY(!mapPage->findChild<QScrollArea*>());
                for (auto* control : mapPage->findChildren<QWidget*>()) {
                    if (!control->isVisible())
                        continue;
                    if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control) ||
                        qobject_cast<QLineEdit*>(control) || qobject_cast<QLabel*>(control))
                        QVERIFY(home.rect().contains(QRect(control->mapTo(&home, QPoint()), control->size())));
                    if (auto* line = qobject_cast<QLabel*>(control))
                        QVERIFY(line->height() >= line->heightForWidth(line->width()));
                }
                QVERIFY(capture("maps-" + window, home.grab()));
                discover->restoreFilters(saved);
                QCoreApplication::processEvents();
                auto* scroll = discover->findChild<QScrollArea*>("discoverScroll");
                QVERIFY(scroll);
                auto* bar = scroll->verticalScrollBar();
                for (const auto& id : { "normal", "personal" }) {
                    auto* toggle = findAction(discover, id);
                    QVERIFY(toggle);
                    toggle->click();
                    QCoreApplication::processEvents();
                    bar->setValue(0);
                    QVERIFY(capture(QString(id) + "-" + window, home.grab()));
                    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
                    QVERIFY(scroll->viewport()->rect().contains(QRect(toggle->mapTo(scroll->viewport(), QPoint()), toggle->size())));
                    if (QString(id) == "normal")
                        continue;
                    auto* submit = findAction(discover, "search");
                    QVERIFY(submit);
                    QVERIFY(scroll->mapTo(discover, QPoint(0, scroll->height())).y() <= submit->mapTo(discover, QPoint()).y());
                    bar->setValue(bar->maximum());
                    QCoreApplication::processEvents();
                    auto* external = findAction(discover, "externalPreferences");
                    QVERIFY(external);
                    QVERIFY(scroll->viewport()->rect().contains(QRect(external->mapTo(scroll->viewport(), QPoint()), external->size())));
                    QVERIFY(capture(QString(id) + "-bottom-" + window, home.grab()));
                    bar->setValue(0);
                }
            };
            mode->setChecked(false);
            captureModes("windowed");
            home.showFullScreen();
            QTRY_VERIFY(home.isFullScreen());
            mode->setChecked(true);
            captureModes("fullscreen");
            home.showNormal();
            QTRY_VERIFY(!home.isFullScreen());
            mode->setChecked(!compact);

            if (captureCatalog) {
                auto* search = findAction(discover, "search");
                QVERIFY(search && search->isEnabled());
                search->click();
                const QDir assets(QFileInfo(qEnvironmentVariable("PHANTOM_MODRINTH_SNAPSHOT")).absolutePath());
                const auto fillCovers = [&] {
                    for (auto* cover : discover->findChildren<QLabel*>("discoverImage")) {
                        const auto id = cover->property("coverProjectId").toString();
                        if (id.isEmpty())
                            continue;
                        const QPixmap pixels(assets.filePath(id + ".cover"));
                        if (!pixels.isNull())
                            cover->setPixmap(pixels.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    }
                };
                const auto captureDiscover = [&](const QString& modeName) {
                    const auto save = [&](const QString& view) {
                        QCoreApplication::processEvents();
                        return home.grab().save(QDir(captureDir).filePath(
                            view + "-" + QString::number(size.width()) + "x" + QString::number(size.height()) + "-" + modeName + ".png"));
                    };
                    findAction(discover, "list")->click();
                    fillCovers();
                    for (const auto& action : { "details", "install" }) {
                        auto* control = findAction(discover, action);
                        QVERIFY(control);
                        QTRY_VERIFY(control->height() >= PhantomVisuals::controlHeight);
                    }
                    QVERIFY(save("discover-list"));
                    findAction(discover, "grid")->click();
                    QVERIFY(save("discover-grid"));
                    auto* details = findAction(discover, "details");
                    QVERIFY(details);
                    QVERIFY(home.rect().contains(QRect(details->mapTo(&home, QPoint()), details->size())));
                    details->click();
                    auto* tabs = discover->findChild<QTabWidget*>("discoverTabs");
                    QVERIFY(tabs && tabs->isVisible());
                    QVERIFY(save("discover-overview"));
                    tabs->setCurrentIndex(1);
                    for (auto* preview : tabs->findChildren<QPushButton*>()) {
                        if (preview->property("discoverAction").toString() != "preview")
                            continue;
                        const auto url = preview->property("galleryUrl").toUrl();
                        const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
                        const QPixmap pixels(assets.filePath(key + ".gallery"));
                        if (!pixels.isNull()) {
                            preview->setIcon(QIcon(pixels));
                            preview->setText({});
                        }
                    }
                    QVERIFY(save("discover-gallery"));
                    tabs->setCurrentIndex(2);
                    QVERIFY(save("discover-versions"));
                    findAction(discover, "back")->click();
                    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                };
                QVERIFY(!banner->isVisible());
                mode->setChecked(false);
                captureDiscover("windowed");
                mode->setChecked(true);
                QCOMPARE(QApplication::primaryScreen()->size(), size);
                home.showFullScreen();
                QTRY_VERIFY(home.isFullScreen());
                QTRY_COMPARE(home.size(), size);
                captureDiscover("fullscreen");
                home.showNormal();
                QTRY_VERIFY(!home.isFullScreen());
                mode->setChecked(!compact);
            }
        }
        auto* vanillaTab = home.findChild<QToolButton*>("phantomTab_vanilla");
        QVERIFY(vanillaTab && vanillaTab->menu());
        vanillaTab->menu()->actions().at(0)->trigger();
        QPushButton* play = nullptr;
        for (auto* candidate : home.findChildren<QPushButton*>()) {
            if (candidate->property("vanillaPlay").toBool())
                play = candidate;
        }
        QVERIFY(play && !play->isEnabled());
        home.setVersions({ { "release-test", "release" }, { "snapshot-test", "snapshot" }, { "alpha-test", "alpha" },
                           { "experiment-test", "experiment" } });
        QSignalSpy launches(&home, &PhantomHome::playRequested);
        play->click();
        QCOMPARE(launches.size(), 1);
        QCOMPARE(launches.takeFirst().at(0).toString(), QString("release-test"));

        vanillaTab->menu()->actions().at(1)->trigger();
        play->click();
        QCOMPARE(launches.size(), 1);
        QCOMPARE(launches.takeFirst().at(0).toString(), QString("snapshot-test"));
        vanillaTab->menu()->actions().at(2)->trigger();
        play->click();
        QCOMPARE(launches.size(), 1);
        QCOMPARE(launches.takeFirst().at(0).toString(), QString("alpha-test"));

        home.showLibrary();
        QVERIFY(home.libraryVisible());
        QCoreApplication::processEvents();
        const auto* list = library->findChild<QListWidget*>("phantomLibraryList");
        const auto* details = library->findChild<QScrollArea*>();
        QVERIFY(list && details && list->isVisible() && details->isVisible());
        QCOMPARE(list->count(), 2);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Fabric test installation"));
        auto* libraryTabs = library->findChild<QTabWidget*>("phantomLibraryTabs");
        QVERIFY(libraryTabs && libraryTabs->isVisible());
        QCOMPARE(libraryTabs->count(), 4);
        QCOMPARE(libraryTabs->tabText(0), QStringLiteral("Обзор"));
        bool showsPlayTime = false;
        bool showsVersions = false;
        bool showsNeoForge = false;
        for (const auto* label : library->findChildren<QLabel*>("phantomMuted")) {
            showsPlayTime |= label->text().contains(QStringLiteral("1 ч 2 мин"));
            showsVersions |= label->text().contains(QStringLiteral("Minecraft 1.21.1 · Fabric 0.16.0"));
            showsNeoForge |= label->text().contains(QStringLiteral("NeoForge 21.1.1"));
        }
        QVERIFY(showsPlayTime);
        QVERIFY(showsVersions);
        QVERIFY(showsNeoForge);
        for (const auto* label : libraryTabs->widget(0)->findChildren<QLabel*>())
            QVERIFY(!label->text().contains("javaw.exe"));
        QSignalSpy opened(library,&PhantomLibrary::pageRequested);
        auto libraryShots = qEnvironmentVariable("PHANTOM_LIBRARY_CAPTURES",captureDir);
        const auto visitTabs = [&](const QString& modeName){
            for (int i=0;i<4;++i) {
                libraryTabs->setCurrentIndex(i);
                QCoreApplication::processEvents();
                QVERIFY(libraryTabs->currentWidget()->isVisible());
                if (i==1) {
                    auto* view=libraryTabs->currentWidget()->findChild<QTreeView*>("phantomFiles");
                    QVERIFY(view);
                    QTRY_COMPARE(view->model()->rowCount(),1);
                    QTRY_VERIFY(!fabric->loaderModList()->hasPendingParseTasks());
                    auto* filter=libraryTabs->currentWidget()->findChild<QLineEdit*>("phantomField");
                    QVERIFY(filter);
                    filter->setText("no match");
                    QCOMPARE(view->model()->rowCount(),0);
                    filter->clear();
                    QCOMPARE(view->model()->rowCount(),1);
                    view->setCurrentIndex(view->model()->index(0,1));
                    QPushButton* toggle=nullptr;
                    for (auto* b:libraryTabs->currentWidget()->findChildren<QPushButton*>())
                        if (b->property("toggleResource").toBool()) toggle=b;
                    QVERIFY(toggle && toggle->isEnabled());
                    QVERIFY(toggle->mapTo(libraryTabs->currentWidget(), QPoint(0, toggle->height())).y() <= libraryTabs->currentWidget()->height());
                    auto* detailsScroll = library->findChild<QScrollArea*>("phantomLibraryDetailScroll");
                    QVERIFY(detailsScroll);
                    QCOMPARE(detailsScroll->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
                    QCOMPARE(view->verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
                    toggle->click();
                    QTRY_VERIFY(QFile::exists(jar+".disabled"));
                    toggle->click();
                    QTRY_VERIFY(QFile::exists(jar));
                }
                if (i==2) {
                    auto* info=libraryTabs->currentWidget()->findChild<QLabel*>("phantomMuted");
                    QVERIFY(info);
                    QTRY_COMPARE(info->text(),QStringLiteral("В этой сборке пока нет миров"));
                }
                if (!libraryShots.isEmpty()) {
                    QVERIFY(QDir().mkpath(libraryShots));
                    QTest::qWait(60);
                    const auto name=QString("library-%1-%2x%3-%4.png").arg(i).arg(size.width()).arg(size.height()).arg(modeName);
                    QVERIFY(home.grab().save(QDir(libraryShots).filePath(name)));
                }
            }
        };
        mode->setChecked(false);
        visitTabs("windowed");
        if (!libraryShots.isEmpty()) {
            mode->setChecked(true);
            home.showFullScreen();
            QTRY_COMPARE(home.size(),size);
            visitTabs("fullscreen");
            home.showNormal();
            QTRY_VERIFY(!home.isFullScreen());
            mode->setChecked(!DiscoverPage::usesCompactLayout(home.discover()->size()));
        }
        QCOMPARE(opened.count(),0);
        auto* heap=libraryTabs->findChild<QSlider*>("phantomHeap");
        QVERIFY(heap && !heap->isEnabled());
        auto* manual=libraryTabs->widget(3)->findChild<QCheckBox*>();
        QVERIFY(manual);
        manual->click();
        QVERIFY(heap->isEnabled());
        heap->setValue(3072);
        QCOMPARE(instances.getInstanceById("fabric-test")->settings()->get("MaxMemAlloc").toInt(),3072);
        QCOMPARE(librarySettings.get("MaxMemAlloc").toInt(),4096);
        manual->click();
        QCOMPARE(heap->value(),4096);
        libraryTabs->setCurrentIndex(0);
        const auto previousTime = fabric->totalTimePlayed();
        fabric->settings()->set("OverrideGameTime",true);
        fabric->settings()->set("RecordGameTime",false);
        fabric->setMinecraftRunning(true);
        fabric->setMinecraftRunning(false);
        QCOMPARE(fabric->totalTimePlayed(),previousTime);
        QVERIFY(fabric->lastLaunch()>1767600000000LL);
        const auto* launchStatus = library->findChild<QLabel*>("phantomLaunchStatus");
        QVERIFY(launchStatus);
        LaunchController progressController;
        SampleProgressTask sample;
        library->watchLaunch(&progressController);
        emit progressController.progressTaskChanged(&sample);
        sample.setProgress(3'000'000'000LL, 4'000'000'000LL);
        const auto* progressBar = library->findChild<PhantomProgressBar*>("phantomProgress");
        QVERIFY(progressBar && progressBar->isVisible());
        QCOMPARE(progressBar->value(), 750);
        sample.start();
        sample.setProgress(100,100);
        sample.complete();
        QVERIFY(!progressBar->isVisible());
        emit progressController.progressTaskChanged(nullptr);
        QVERIFY(!progressBar->isVisible());
        auto* install = new SampleProgressTask;
        library->startInstallation(install);
        QTRY_VERIFY(install->isRunning());
        QVERIFY(library->installationActive());
        const auto metrics = library->findChildren<QFrame*>("phantomMetric");
        QCOMPARE(metrics.size(), 6);
        int installingCount = 0;
        for (auto* metric : metrics) {
            const auto labels = metric->findChildren<QLabel*>();
            QCOMPARE(labels.size(), 2);
            const auto value = labels.last()->text();
            if (value == QStringLiteral("Устанавливается"))
                ++installingCount;
            else
                QCOMPARE(value, QStringLiteral("—"));
        }
        QCOMPARE(installingCount, 1);
        install->setStatus(QStringLiteral("Downloading modpack:\nhttps://example.invalid/pack.mrpack"));
        TaskStepProgress transfer;
        transfer.status = QStringLiteral("pack.mrpack");
        transfer.details = QStringLiteral("512 KiB / 1 MiB\n128 KiB /s (4s)");
        transfer.update(524288, 1048576);
        emit install->stepProgress(transfer);
        QCOMPARE(progressBar->value(), 500);
        QCOMPARE(launchStatus->toolTip(), QStringLiteral("Загрузка архива сборки"));
        QCOMPARE(library->findChild<QLabel*>("phantomProgressPercent")->text(), QStringLiteral("50%"));
        QVERIFY(!launchStatus->toolTip().contains(QStringLiteral("example.invalid")));
        QVERIFY(!launchStatus->toolTip().contains(QStringLiteral(".mrpack")));
        if (!captureDir.isEmpty() && size.width() == 1280) {
            // Capture the rendered half-full bar after the transition, not just its target value.
            QTest::qWait(550);
            QVERIFY(home.grab().save(QDir(captureDir).filePath("library-installation-progress.png")));
        }
        install->setDetails(QStringLiteral("Downloading game files"));
        install->setProgress(20, 40);
        QCOMPARE(progressBar->value(), 500);
        QCOMPARE(launchStatus->toolTip(), QStringLiteral("Загрузка файлов Minecraft"));
        QCOMPARE(library->findChild<QLabel*>("phantomProgressPercent")->text(), QStringLiteral("50%"));
        transfer.status = QStringLiteral("Downloading required library files...");
        transfer.update(3, 4);
        emit install->stepProgress(transfer);
        install->setProgress(2, 5);
        QCOMPARE(progressBar->value(), 750);
        QCOMPARE(launchStatus->toolTip(), QStringLiteral("Библиотеки"));
        QCOMPARE(library->findChild<QLabel*>("phantomProgressPercent")->text(), QStringLiteral("75%"));
        transfer.status = QStringLiteral("Getting the asset files from Mojang...");
        transfer.update(1, 10);
        emit install->stepProgress(transfer);
        QCOMPARE(progressBar->value(), 100);
        QCOMPARE(launchStatus->toolTip(), QStringLiteral("Ресурсы"));
        QCOMPARE(library->findChild<QLabel*>("phantomProgressPercent")->text(), QStringLiteral("10%"));
        install->complete();
        QVERIFY(!library->installationActive());
        QVERIFY(!progressBar->isVisible());
        QVERIFY(list->mapTo(library, QPoint()).x() < details->mapTo(library, QPoint()).x());
        if (!captureDir.isEmpty()) {
            const bool compact = DiscoverPage::usesCompactLayout(home.discover()->size());
            const auto shotName = QString("library-%1x%2-%3.png").arg(size.width()).arg(size.height())
                                      .arg(compact ? "windowed" : "wide");
            QVERIFY(home.grab().save(QDir(captureDir).filePath(shotName)));
            if (compact) {
                auto* filter = library->findChild<QComboBox*>("phantomField");
                QVERIFY(filter);
                filter->showPopup();
                QCoreApplication::processEvents();
                auto* popup = filter->view()->window();
                QVERIFY(popup->isVisible());
                QVERIFY(roundedPopupRegion(popup));
                const auto* view = filter->view();
                const auto current = view->currentIndex().isValid() ? view->currentIndex() : view->model()->index(filter->currentIndex(), 0);
                const auto row = view->visualRect(current);
                const auto pixels = view->viewport()->grab().toImage();
                QVERIFY(row.isValid());
                const auto point = QPoint(row.center().x(), row.center().y()) * pixels.devicePixelRatio();
                QCOMPARE(pixels.pixelColor(point), QColor("#30243F"));
                QVERIFY(popup->grab().save(QDir(captureDir).filePath("library-filter-popup.png")));
                filter->hidePopup();

                auto* menu = library->findChild<QMenu*>("phantomLibraryActions");
                QVERIFY(menu);
                auto* actions = qobject_cast<QPushButton*>(menu->parentWidget());
                QVERIFY(actions);
                QTest::mouseClick(actions, Qt::LeftButton);
                QTRY_VERIFY(menu->isVisible());
                QVERIFY(menu->grab().save(QDir(captureDir).filePath("library-actions-menu.png")));
                menu->hide();

                InstanceList emptyInstances(&librarySettings, {});
                auto* emptyLibrary = new PhantomLibrary(&emptyInstances, &librarySettings);
                PhantomHome emptyHome(emptyLibrary, {}, nullptr);
                emptyHome.resize(size);
                emptyHome.show();
                emptyHome.showLibrary();
                QCoreApplication::processEvents();
                const auto emptyTitles = emptyLibrary->findChildren<QLabel*>("phantomTitle");
                QVERIFY(std::any_of(emptyTitles.cbegin(), emptyTitles.cend(), [](const auto* title) {
                    return title->text() == QStringLiteral("У вас пока нет сборок");
                }));
                QVERIFY(emptyHome.grab().save(QDir(captureDir).filePath("library-empty.png")));
            }
        }
        auto* modTab = home.findChild<QToolButton*>("phantomTab_mods");
        QVERIFY(modTab && modTab->menu());
        modTab->menu()->actions().at(1)->trigger();
        QVERIFY(!home.libraryVisible());
        QCOMPARE(home.findChild<QLabel*>("phantomCategoryTitle")->text(), QString("RPG"));
        auto* modKind = home.findChild<QComboBox*>("phantomModKind");
        auto* openCatalog = home.findChild<QPushButton*>("phantomOpenCatalog");
        QVERIFY(modKind && openCatalog);
        QSignalSpy catalog(&home, &PhantomHome::modCatalogRequested);
        modKind->setCurrentIndex(1);
        auto* modSource = home.findChild<QComboBox*>("phantomModSource");
        QVERIFY(modSource && modSource->isVisible());
        modSource->setCurrentIndex(1);
        openCatalog->click();
        QCOMPARE(catalog.size(), 0);
        auto* page = home.packCatalog();
        QVERIFY(page->isVisible());
        QCOMPARE(page->findChild<QLineEdit*>("phantomField")->text(), QString("rpg"));
        auto* source = page->findChild<QComboBox*>("phantomField");
        QVERIFY(source);
        QCOMPARE(source->currentText(), "CurseForge");
        auto* results = page->findChild<QListWidget*>("phantomPackResults");
        QVERIFY(results && results->count() == 0);
        auto* description = page->findChild<QTextBrowser*>();
        QVERIFY(description->toPlainText().contains("CurseForge"));
        QPushButton* installButton = nullptr;
        for (auto* button : page->findChildren<QPushButton*>())
            if (button->property("installPack").toBool())
                installButton = button;
        QVERIFY(installButton && !installButton->isEnabled());
        if (!captureDir.isEmpty())
            QVERIFY(home.grab().save(QDir(captureDir).filePath("catalog-key-%1.png").arg(size.width())));
        source->setCurrentIndex(0);
        QCOMPARE(source->currentText(), "Modrinth");
        QVERIFY(description->toPlainText().isEmpty());
        QVERIFY(!installButton->isEnabled());
        QCOMPARE(results->count(), 0);
        source->setCurrentIndex(1);
        QCOMPARE(source->currentText(), "CurseForge");
        QCOMPARE(results->count(), 0);

        mode->setChecked(false);
        home.showSkins();
        auto* skins = home.findChild<PhantomSkins*>();
        QVERIFY(skins && skins->isVisible());
        auto* collection = skins->findChild<QListWidget*>();
        QVERIFY(collection);
        QCOMPARE(collection->count(), 0);
        const auto inspectSkins = [&](const QString& state) {
            for (const bool full : { false, true }) {
                if (full) {
                    if (captureDir.isEmpty())
                        break;  // Only the capture job configures the offscreen display size.
                    home.showFullScreen();
                    mode->setChecked(true);
                    QTRY_VERIFY(home.isFullScreen());
                }
                QCoreApplication::processEvents();
                QTRY_COMPARE(home.size(), size);
                for (auto* line : skins->findChildren<QLabel*>()) {
                    if (line->isVisible() && !line->wordWrap() && !line->text().isEmpty()) {
                        const int available = line->contentsRect().width();
                        const int required = line->fontMetrics().horizontalAdvance(line->text());
                        QVERIFY2(available >= required, qPrintable(QStringLiteral("%1 (%2): %3 px available, %4 px required")
                            .arg(line->objectName(), QString::fromLatin1(line->text().toUtf8().toHex())).arg(available).arg(required)));
                    }
                }
                QList<QRect> controls;
                for (auto* button : skins->findChildren<QPushButton*>()) {
                    if (!button->isVisible())
                        continue;
                    const QRect bounds(button->mapTo(skins, QPoint()), button->size());
                    QVERIFY2(skins->rect().contains(bounds), qPrintable(button->text()));
                    for (const auto& other : controls)
                        QVERIFY2(!other.intersects(bounds), qPrintable(button->text()));
                    controls.append(bounds);
                }
                QVERIFY(!controls.isEmpty());
                int verticalBars = 0;
                for (auto* bar : skins->findChildren<QScrollBar*>()) {
                    if (bar->isVisible()) {
                        QCOMPARE(bar->orientation(), Qt::Vertical);
                        ++verticalBars;
                    }
                }
                QVERIFY(verticalBars <= 1);
                if (!captureDir.isEmpty()) {
                    const auto file = QString("skins-%1-%2-%3x%4.png")
                                          .arg(state, full ? QStringLiteral("fullscreen") : QStringLiteral("windowed"))
                                          .arg(size.width()).arg(size.height());
                    QVERIFY(home.grab().save(QDir(captureDir).filePath(file)));
                }
                if (full) {
                    home.showNormal();
                    mode->setChecked(false);
                    QTRY_VERIFY(!home.isFullScreen());
                }
            }
        };
        inspectSkins("empty");
        const QStringList pngs{ skinRoot.filePath("Aurora.png"), skinRoot.filePath("Ember.png"), skinRoot.filePath("Lagoon.png") };
        QVERIFY(explorerSkin(QColor("#7951D6"), QColor("#513449"), QColor("#F6BD95")).save(pngs.at(0)));
        QVERIFY(explorerSkin(QColor("#CE503D"), QColor("#362538"), QColor("#BD7E63")).save(pngs.at(1)));
        QVERIFY(explorerSkin(QColor("#198C86"), QColor("#D98E58"), QColor("#FFCEAF")).copy(0, 0, 64, 32).save(pngs.at(2)));
        QMimeData files;
        files.setUrls({ QUrl::fromLocalFile(pngs.at(0)), QUrl::fromLocalFile(pngs.at(1)), QUrl::fromLocalFile(pngs.at(2)) });
        const QPoint target = skins->rect().center();
        QDragEnterEvent enter(target, Qt::CopyAction, &files, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(skins, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(target, Qt::CopyAction, &files, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(skins, &drop);
        QVERIFY(drop.isAccepted());
        QCOMPARE(collection->count(), 3);
        QVERIFY(collection->isVisible());
        inspectSkins("filled");
        auto* search = skins->findChild<QLineEdit*>();
        auto* model = skins->findChild<QComboBox*>();
        QVERIFY(search && model);
        search->setText("eMbEr");
        QCoreApplication::processEvents();
        int matches = 0;
        for (int i = 0; i < collection->count(); ++i)
            matches += !collection->item(i)->isHidden();
        QCOMPARE(matches, 1);
        search->clear();
        collection->setCurrentRow(0);
        QCOMPARE(model->count(), 2);
        model->setCurrentIndex(1);
        collection->setCurrentRow(1);
        QCOMPARE(model->currentIndex(), 0);
        collection->setCurrentRow(0);
        QCOMPARE(model->currentIndex(), 1);
    }
};

QTEST_MAIN(PhantomHomeTest)
#include "PhantomHome_test.moc"
