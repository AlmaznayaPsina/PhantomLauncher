// Modified by Phantom Launcher on 2026-12-13.
// SPDX-License-Identifier: GPL-3.0-only
#include "ui/PhantomSkinStore.h"
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class PhantomSkinStoreTest : public QObject {
    Q_OBJECT

    static QByteArray bytes(const QString& path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll();
    }

    static bool makeImage(const QString& path, int height, const char* format = "PNG")
    {
        QImage image(64, height, QImage::Format_ARGB32);
        image.fill(QColor(220, 100, 25, 127));
        image.setText("Description", "Metadata kept on export");
        return image.save(path, format);
    }

   private slots:
    void roundTrip()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto storeDir = root.filePath("skins");
        const auto normal = root.filePath("normal.png");
        const auto legacy = root.filePath("legacy.png");
        QVERIFY(makeImage(normal, 64));
        QVERIFY(makeImage(legacy, 32));
        const auto original = bytes(normal);
        const auto old = bytes(legacy);
        PhantomSkinStore store(storeDir);
        QVERIFY(store.load());
        QCOMPARE(store.selected(), -1);
        QVERIFY(store.importFiles({ legacy, normal }).isEmpty());
        QCOMPARE(store.selected(), 0);
        QCOMPARE(store.entries().at(0).image.size(), QSize(64, 32));
        QVERIFY(store.select(1));
        QVERIFY(store.setSlim(1, true));
        QVERIFY(!store.rename(1, " "));
        QVERIFY(store.rename(1, "  Новый скин  "));
        QCOMPARE(bytes(normal), original);
        QVERIFY(QFile::remove(normal));

        PhantomSkinStore restored(storeDir);
        QVERIFY(restored.load());
        QCOMPARE(restored.selected(), 1);
        QCOMPARE(restored.entries().at(1).name, QStringLiteral("Новый скин"));
        QVERIFY(restored.entries().at(1).slim);
        QVERIFY(restored.exportFile(1, normal));
        QCOMPARE(bytes(normal), original);
        QVERIFY(restored.exportFile(0, root.filePath("old.png")));
        QCOMPARE(bytes(root.filePath("old.png")), old);
        QVERIFY(restored.remove(0));
        QCOMPARE(restored.selected(), 0);
        QCOMPARE(restored.entries().first().png, original);
        QVERIFY(restored.remove(0));
        QVERIFY(store.load());
        QCOMPARE(store.selected(), -1);
        QVERIFY(store.entries().isEmpty());
        QCOMPARE(bytes(legacy), old);
        QCOMPARE(bytes(normal), original);
    }

    void validateBatch()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto wrong = root.filePath("wrong.png");
        const auto disguised = root.filePath("not.png");
        const auto broken = root.filePath("damaged.png");
        const auto good = root.filePath("valid.PNG");
        QVERIFY(makeImage(wrong, 128));
        QVERIFY(makeImage(disguised, 64, "BMP"));
        QVERIFY(makeImage(broken, 64));
        QVERIFY(QFile::resize(broken, 60));
        QVERIFY(makeImage(good, 64));
        PhantomSkinStore store(root.filePath("skins"));
        QVERIFY(store.load());
        QCOMPARE(store.importFiles({ wrong, disguised, good, broken }).size(), 3);
        QCOMPARE(store.entries().size(), 1);
        QCOMPARE(store.entries().first().name, QStringLiteral("valid"));
        QVERIFY(!store.select(-1));
        QVERIFY(!store.remove(1));
        QCOMPARE(store.selected(), 0);
    }

    void protectCollection()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto normal = root.filePath("normal.png");
        const auto index = root.filePath("collection.json");
        QVERIFY(makeImage(normal, 64));
        PhantomSkinStore store(root.path());
        QVERIFY(store.load());
        QVERIFY(store.importFile(normal));
        QVERIFY(!store.exportFile(0, index));
        QVERIFY(!store.exportFile(0, root.filePath(store.entries().first().id + ".png")));
        QVERIFY(QFile::resize(index, 4));
        const auto damaged = bytes(index);
        QVERIFY(!store.load());
        QVERIFY(!store.importFile(normal));
        QVERIFY(!store.remove(0));
        QCOMPARE(bytes(index), damaged);
    }
};

QTEST_GUILESS_MAIN(PhantomSkinStoreTest)
#include "PhantomSkinStore_test.moc"
