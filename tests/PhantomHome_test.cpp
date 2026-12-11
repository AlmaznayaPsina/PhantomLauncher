// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-10.
#include <QComboBox>
#include <QFile>
#include <QPixmap>
#include <QDir>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include "PhantomDataPaths.h"
#include "ui/DiscoverPage.h"
#include "ui/themes/DarkTheme.h"
#include <QApplication>
#include <QFontDatabase>
#include <QMenu>
#include "ui/PhantomHome.h"

class PhantomHomeTest : public QObject {
    Q_OBJECT

   private slots:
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
        PhantomHome home(new QWidget, {});
        auto* tools = new QMenu(&home);
        tools->addAction("Fullscreen")->setObjectName("phantomFullScreen");
        home.setUtilitiesMenu(tools);
        home.setAnimationsEnabled(false);
        home.resize(size);
        home.show();
        QCoreApplication::processEvents();

        const auto* banner = home.discover()->findChild<QLabel*>("phantomTitle");
        QVERIFY(banner && banner->isVisible());
        QCOMPARE(home.size(), size);
        QVERIFY(home.rect().contains(QRect(banner->mapTo(&home, QPoint()), banner->size())));

        QVERIFY(home.discover()->isVisible());
        if (!captureDir.isEmpty()) {
            QVERIFY(QDir().mkpath(captureDir));
            const auto target = QDir(captureDir).filePath(QString("qt-%1x%2.png").arg(size.width()).arg(size.height()));
            QVERIFY(home.grab().save(target));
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
        openCatalog->click();
        QCOMPARE(catalog.size(), 1);
        QCOMPARE(catalog.first().at(0).toString(), QString("rpg"));
        QVERIFY(catalog.first().at(1).toBool());
    }
};

QTEST_MAIN(PhantomHomeTest)
#include "PhantomHome_test.moc"
