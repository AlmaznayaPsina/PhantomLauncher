// SPDX-License-Identifier: GPL-3.0-only
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <algorithm>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include "PhantomDataPaths.h"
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
        QTest::newRow("1680x1050") << QSize(1680, 1050);
        QTest::newRow("1920x1080") << QSize(1920, 1080);
    }

    void layout()
    {
        QFETCH(QSize, size);
        PhantomHome home(new QWidget, {});
        home.setAnimationsEnabled(false);
        home.resize(size);
        home.show();
        QCoreApplication::processEvents();

        const auto* banner = home.findChild<QLabel*>("phantomTitle");
        QVERIFY(banner && banner->isVisible());
        QCOMPARE(home.size(), size);
        QVERIFY(home.rect().contains(QRect(banner->mapTo(&home, QPoint()), banner->size())));

        auto* play = home.findChild<QPushButton*>("phantomPrimary");
        QVERIFY(play && !play->isEnabled());
        home.setVersions({ { "release-test", "release" }, { "snapshot-test", "snapshot" }, { "alpha-test", "alpha" },
                           { "experiment-test", "experiment" } });
        QSignalSpy launches(&home, &PhantomHome::playRequested);
        play->click();
        QCOMPARE(launches.takeFirst().at(0).toString(), QString("release-test"));

        for (auto* combo : home.findChildren<QComboBox*>()) {
            if (combo->count() == 3) {
                combo->setCurrentIndex(1);
                play->click();
                QCOMPARE(launches.takeFirst().at(0).toString(), QString("snapshot-test"));
                combo->setCurrentIndex(2);
                play->click();
                QCOMPARE(launches.takeFirst().at(0).toString(), QString("alpha-test"));
                break;
            }
        }

        home.showLibrary();
        QVERIFY(home.libraryVisible());
        const auto tabs = home.findChildren<QToolButton*>();
        auto modTab = std::find_if(tabs.begin(), tabs.end(), [](const QToolButton* tab) {
            return tab->property("phantomTab").toBool() && tab->menu() && tab->menu()->actions().size() == 7;
        });
        QVERIFY(modTab != tabs.end());
        (*modTab)->menu()->actions().at(1)->trigger();
        QVERIFY(!home.libraryVisible());
        QCOMPARE(banner->text(), QString("RPG"));
    }
};

QTEST_MAIN(PhantomHomeTest)
#include "PhantomHome_test.moc"
