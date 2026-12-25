// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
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
        const QUrlQuery query(Maps::searchUrl("castle & park", "1.20.1", 42, 6, 25));
        QCOMPARE(query.queryItemValue("searchFilter", QUrl::FullyDecoded), "castle & park");
        QCOMPARE(query.queryItemValue("classId"), "17");
        QCOMPARE(query.queryItemValue("gameVersion"), "1.20.1");
        QCOMPARE(query.queryItemValue("categoryIds", QUrl::FullyDecoded), "[42]");
        QCOMPARE(query.queryItemValue("sortField"), "6");
        QCOMPARE(query.queryItemValue("index"), "25");
        QJsonObject page{ { "data", QJsonArray{ 1, 2 } }, { "pagination", QJsonObject{ { "totalCount", 4 } } } };
        QCOMPARE(Maps::nextOffset(page, 0), 2);
        QCOMPARE(Maps::nextOffset(page, 2), -1);
        QCOMPARE(Maps::nextOffset({}, 0), -1);
    }

    void networkFailure()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, &server, [&server] {
            auto* client = server.nextPendingConnection();
            client->abort();
        });
        QNetworkAccessManager network;
        network.setProxy(QNetworkProxy::NoProxy);
        auto* reply = network.get(QNetworkRequest(QUrl(QString("http://127.0.0.1:%1/").arg(server.serverPort()))));
        QTRY_VERIFY_WITH_TIMEOUT(reply->isFinished(), 5000);
        QVERIFY(reply->error() != QNetworkReply::NoError);
        const auto message = Maps::searchError(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
        QVERIFY(message.contains("сеть"));
        QVERIFY(Maps::searchError(403).contains("ключ"));
        QVERIFY(Maps::searchError(429).contains("Лимит"));
    }

    void compatibility()
    {
        QJsonObject file{ { "modId", 5 }, { "gameVersions", QJsonArray{ "1.20.1" } }, { "isAvailable", true },
                          { "fileName", "world.zip" }, { "downloadUrl", "https://mediafilez.forgecdn.net/world.zip" } };
        QVERIFY(Maps::compatibleFile({ file }, 5, "1.20").isEmpty());
        QCOMPARE(Maps::compatibleFile({ file }, 5, "1.20.1"), file);
        file["downloadUrl"] = "https://forgecdn.net.example/world.zip";
        QVERIFY(Maps::compatibleFile({ file }, 5, "1.20.1").isEmpty());
    }

    void nestedAndConflict()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("map.zip");
        const auto saves = tmp.filePath("saves");
        zip(path, { "wrap/world/level.dat", "wrap/world/region/a.mca", "wrap/readme" });
        QCOMPARE(Maps::install(path, saves, "Castle").folder, "Castle");
        QVERIFY(QFileInfo::exists(saves + "/Castle/region/a.mca"));
        QVERIFY(!QFileInfo::exists(saves + "/Castle/readme"));
        zip(path, { "level.dat" });
        QCOMPARE(Maps::install(path, saves, "Castle").folder, "Castle (2)");
        QVERIFY(QFileInfo::exists(saves + "/Castle/region/a.mca"));
        QVERIFY(QFileInfo::exists(saves + "/Castle (2)/level.dat"));
    }

    void unsafeOrCorrupt()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("map.zip");
        const auto saves = tmp.filePath("saves");
        for (const auto& bad : { "../escape", "..\\escape", "C:/escape", "/escape", "other/level.dat", "a:stream" }) {
            zip(path, { "level.dat", bad });
            QVERIFY(!Maps::install(path, saves, "Map").error.isEmpty());
            QVERIFY(!QFileInfo::exists(tmp.filePath("escape")));
        }
        zip(path, { "readme" });
        QVERIFY(!Maps::install(path, saves, "Map").error.isEmpty());
        QVERIFY(QFile::resize(path, 8));
        QVERIFY(!Maps::install(path, saves, "Map").error.isEmpty());
        QVERIFY(QDir(saves).isEmpty());
    }
};
QTEST_GUILESS_MAIN(MapsTest)
#include "Maps_test.moc"
