// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QUrlQuery>
#include <archive.h>
#include <archive_entry.h>
#include "modplatform/flame/Maps.h"

class MapsTest : public QObject {
    Q_OBJECT

    static void zip(const QString& path, const QStringList& entries)
    {
        auto* writer = archive_write_new();
        archive_write_set_format_zip(writer);
        QCOMPARE(archive_write_open_filename_w(writer, path.toStdWString().c_str()), ARCHIVE_OK);
        for (const auto& name : entries) {
            auto* entry = archive_entry_new();
            archive_entry_set_pathname(entry, name.toUtf8().constData());
            archive_entry_set_size(entry, 4);
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, 0644);
            QCOMPARE(archive_write_header(writer, entry), ARCHIVE_OK);
            QCOMPARE(archive_write_data(writer, "test", 4), 4);
            archive_entry_free(entry);
        }
        QCOMPARE(archive_write_free(writer), ARCHIVE_OK);
    }

   private slots:
    void search()
    {
        const auto url = Maps::searchUrl("  Крепость & C++ #1 ", "1.20.1", "survival", "total downloads");
        QCOMPARE(url.scheme(), "https");
        QCOMPARE(url.host(), "www.curseforge.com");
        QCOMPARE(url.path(), "/minecraft/search");
        const QUrlQuery query(url);
        QCOMPARE(query.queryItemValue("class"), "worlds");
        QCOMPARE(query.queryItemValue("search", QUrl::FullyDecoded), "Крепость & C++ #1");
        QVERIFY(url.toEncoded().contains("C%2B%2B"));
        QCOMPARE(query.queryItemValue("version"), "1.20.1");
        QCOMPARE(query.queryItemValue("categories"), "survival");
        QCOMPARE(query.queryItemValue("sortBy", QUrl::FullyDecoded), "total downloads");
        const QUrlQuery empty(Maps::searchUrl(" ", {}, {}, "relevancy"));
        QVERIFY(!empty.hasQueryItem("search"));
        QVERIFY(!empty.hasQueryItem("version"));
        QVERIFY(!empty.hasQueryItem("categories"));
    }

    void nestedAndConflict()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("Castle.zip");
        const auto saves = tmp.filePath("saves");
        zip(path, { "wrap/world/level.dat", "wrap/world/region/a.mca", "wrap/readme" });
        QCOMPARE(Maps::install(path, saves).folder, "Castle");
        QVERIFY(QFileInfo::exists(saves + "/Castle/region/a.mca"));
        QVERIFY(!QFileInfo::exists(saves + "/Castle/readme"));
        zip(path, { "level.dat" });
        QCOMPARE(Maps::install(path, saves).folder, "Castle (2)");
        QVERIFY(QFileInfo::exists(saves + "/Castle/region/a.mca"));
        QVERIFY(QFileInfo::exists(saves + "/Castle (2)/level.dat"));
    }

    void unsafeOrCorrupt()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("Castle.zip");
        const auto saves = tmp.filePath("saves");
        for (const auto& bad : { "../escape", "..\\escape", "C:/escape", "/escape", "other/level.dat", "a:stream" }) {
            zip(path, { "level.dat", bad });
            QVERIFY(!Maps::install(path, saves).error.isEmpty());
            QVERIFY(!QFileInfo::exists(tmp.filePath("escape")));
        }
        zip(path, { "readme" });
        QVERIFY(!Maps::install(path, saves).error.isEmpty());
        QVERIFY(QFile::resize(path, 8));
        QVERIFY(!Maps::install(path, saves).error.isEmpty());
        QVERIFY(QDir(saves).isEmpty());
    }
};
QTEST_GUILESS_MAIN(MapsTest)
#include "Maps_test.moc"
