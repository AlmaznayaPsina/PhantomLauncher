// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include <algorithm>
#include <functional>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QLineEdit>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <io/stream_reader.h>
#include <io/stream_writer.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_primitive.h>
#include <tag_string.h>
#include <sstream>

#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/INISettingsObject.h"
#include "ui/PhantomHome.h"
#include "ui/PhantomServersPage.h"
#include "ui/pages/instance/McClient.h"

using namespace PhantomServers;

namespace {
QPushButton* findButton(QWidget* parent, const QString& text)
{
    for (auto* button : parent->findChildren<QPushButton*>()) {
        if (button->isVisible() && button->text() == text)
            return button;
    }
    return nullptr;
}

void useDialog(QWidget* parent, const std::function<void(QDialog*)>& action)
{
    QTimer::singleShot(0, parent, [action] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QTimer::singleShot(2500, dialog, &QDialog::reject);
        action(dialog);
    });
}

void enterServer(QDialog* dialog, const QString& name, const QString& address)
{
    const auto edits = dialog->findChildren<QLineEdit*>();
    QCOMPARE(edits.size(), 3);
    edits[0]->setText(name);
    edits[1]->setText(address);
    auto* save = findButton(dialog, QStringLiteral("Сохранить"));
    QVERIFY(save);
    save->click();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
}  // namespace

class PhantomServersTest : public QObject {
    Q_OBJECT

   private slots:
    void addresses()
    {
        QCOMPARE(parseAddress("  EXAMPLE.org.  ")->text(), QStringLiteral("example.org"));
        QCOMPARE(parseAddress("[2001:db8::1]:25570")->text(), QStringLiteral("[2001:db8::1]:25570"));
        QCOMPARE(parseAddress("2001:db8::1")->text(), QStringLiteral("[2001:db8::1]"));
        QCOMPARE(parseAddress("example.org:25565")->key(), parseAddress("example.org")->key());
        QCOMPARE(parseAddress("127.0.0.1:65535")->port, 65535);
        for (const auto* invalid : { "", "https://example.org", "foo:0", "foo:65536", "foo:", "foo:-1", "foo/abc", "user@foo",
                                      "foo?query", "foo#fragment", "bad host", "foo%20", "[123]", "a..b" })
            QVERIFY2(!parseAddress(QString::fromLatin1(invalid)), invalid);
    }

    void providerFilters()
    {
        const auto entries = readCatalog(R"({"schema":1,"servers":[
            {"name":"North","address":"north.example","versions":["1.21.1"],"categories":["survival"],"online":29,"maximum":100},
            {"name":"South","address":"south.example","versions":["1.21"],"categories":["skyblock"],"online":0,"popularity":18,"available":true},
            {"name":"West","address":"west.example","categories":["modded"],"online":-1},
            {"name":"Duplicate","address":"NORTH.example:25565"},
            {"address":"bad/path"}
        ]})");
        QVERIFY(entries);
        QCOMPARE(entries->size(), 3);
        QCOMPARE(filter(*entries, " NOR ", "1.21.1", "survival", Order::Online).first().name, QStringLiteral("North"));
        QVERIFY(filter(*entries, {}, "1.21.10", {}, Order::Default).isEmpty());
        QCOMPARE(filter(*entries, {}, {}, {}, Order::Popularity).first().name, QStringLiteral("South"));
        QCOMPARE(filter(*entries, {}, {}, {}, Order::Online).last().name, QStringLiteral("West"));
        QVERIFY(entries->last().requiresMods.value_or(false));
        QVERIFY(!entries->first().available.has_value());
        QCOMPARE(entries->at(1).online, 0);
        QVERIFY(!readCatalog(R"({"schema":2,"servers":[]})"));
        QVERIFY(!readCatalog(R"({"schema":1,"servers":[{"address":"bad/path"}]})"));
        QVERIFY(!readCatalog(QByteArray(maxCatalogBytes + 1, ' ')));

        const auto ping = withStatus(entries->at(2), QJsonObject{
            { "version", QJsonObject{ { "name", "1.21.4" } } }, { "players", QJsonObject{ { "max", 25 } } }
        });
        QVERIFY(ping.available.value_or(false));
        QCOMPARE(ping.online, -1);
        QCOMPARE(ping.maximum, 25);
        QVERIFY(matchesVersion(ping, "1.21.4"));
        QVERIFY(canDirectConnect("1.8.9"));
        QVERIFY(canDirectConnect("1.21.4"));
        QVERIFY(canDirectConnect("26.1"));
        QVERIFY(!canDirectConnect("1.6.4"));
        QVERIFY(!canDirectConnect("25w03a"));
    }

    void compatibleVersionAvailableBeforeMetadataResolution()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        INISettingsObject global(root.filePath("launcher.cfg"));
        for (const auto* key : { "ShowGameTime", "RecordGameTime", "PreLoadCommand", "PreLaunchCommand", "WrapperCommand",
                                 "PostExitCommand", "ShowConsole", "AutoCloseConsole", "ShowConsoleOnError", "LogPrePostOutput",
                                 "ConsoleMaxLines", "ConsoleOverflowStop" })
            global.registerSetting(key);
        const auto pack = root.filePath("mmc-pack.json");
        const QByteArray components = R"({"formatVersion":1,"components":[
          {"uid":"net.minecraft","version":"1.21.1","important":true},
          {"uid":"net.fabricmc.fabric-loader","version":"0.16.0"}
        ]})";
        QVERIFY(writeFile(pack, components));
        MinecraftInstance instance(&global, std::make_unique<INISettingsObject>(root.filePath("instance.cfg")), root.path());
        auto* profile = instance.getPackProfile();
        QVERIFY(profile->getComponentVersion("net.minecraft").isEmpty());
        QVERIFY(profile->loadComponentListIfNeeded());
        Entry entry;
        entry.versions = { "1.21.1" };
        QVERIFY(matchesVersion(entry, profile->getComponentVersion("net.minecraft")));
        QVERIFY(profile->getModLoaders().has_value());
        QVERIFY(!profile->getCurrentTask());
        QCOMPARE(readFile(pack), components);
    }

    void nbtAppendPreservesFields()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = QDir(root.path()).filePath("servers.dat");
        nbt::tag_compound server;
        server.insert("name", "Existing");
        server.insert("ip", "old.example");
        server.insert("acceptTextures", nbt::tag_byte(1));
        server.insert("unrecognizedField", "reserved");
        nbt::tag_list list;
        list.push_back(std::move(server));
        nbt::tag_compound input;
        input.insert("otherRootField", "value");
        input.insert("servers", std::move(list));
        std::ostringstream stream;
        nbt::io::write_tag("", input, stream);
        QVERIFY(writeFile(path, QByteArray::fromStdString(stream.str())));
        Entry entry;
        entry.address = "mc.example";
        entry.name = QStringLiteral("New \U0001F680");
        QCOMPARE(addToGame(root.path(), entry), SaveToGameResult::Added);
        const auto bytes = readFile(path);
        std::istringstream check(bytes.toStdString());
        auto [name, output] = nbt::io::read_compound(check);
        QVERIFY(name.empty());
        QCOMPARE(output->at("otherRootField").as<nbt::tag_string>().get(), std::string("value"));
        const auto& servers = output->at("servers").as<nbt::tag_list>();
        QCOMPARE(servers.size(), size_t(2));
        QCOMPARE(servers.at(0).as<nbt::tag_compound>().at("unrecognizedField").as<nbt::tag_string>().get(), std::string("reserved"));
        QCOMPARE(servers.at(0).as<nbt::tag_compound>().at("acceptTextures").as<nbt::tag_byte>().get(), 1);
        QCOMPARE(servers.at(1).as<nbt::tag_compound>().at("ip").as<nbt::tag_string>().get(), std::string("mc.example"));
        QCOMPARE(servers.at(1).as<nbt::tag_compound>().at("name").as<nbt::tag_string>().get(),
                 std::string("New \xED\xA0\xBD\xED\xBA\x80"));
        entry.address = "MC.example:25565";
        QCOMPARE(addToGame(root.path(), entry), SaveToGameResult::AlreadyPresent);
        QCOMPARE(readFile(path), bytes);
        QVERIFY(writeFile(path, "broken"));
        QCOMPARE(addToGame(root.path(), entry), SaveToGameResult::Unreadable);
        QCOMPARE(readFile(path), QByteArray("broken"));
    }

    void customCrudAndRestart()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto path = QDir(root.path()).filePath("phantom-servers.json");
        {
            PhantomServersPage page(root.path());
            page.resize(1024, 700);
            page.restore(QJsonArray{ QJsonObject{ { "address", "legacy.example" }, { "category", "survival" }, { "favorite", true } } });
            page.show();
            page.findChild<QTabBar*>("phantomServerTabs")->setCurrentIndex(1);
            QTRY_VERIFY(findButton(&page, QStringLiteral("Добавить сервер")));
            auto* add = findButton(&page, QStringLiteral("Добавить сервер"));
            useDialog(&page, [](QDialog* dialog) { enterServer(dialog, QStringLiteral("Original"), QStringLiteral("custom.example")); });
            add->click();
            auto state = loadState(path);
            QVERIFY(state);
            QCOMPARE(state->custom.size(), 2);
            QCOMPARE(state->custom.first().name, QStringLiteral("Original"));
            QVERIFY(state->custom.last().favorite);

            QTRY_VERIFY(findButton(&page, QStringLiteral("Подробнее")));
            useDialog(&page, [&page](QDialog* details) {
                useDialog(&page, [](QDialog* editor) { enterServer(editor, QStringLiteral("Renamed"), QStringLiteral("new.example:25570")); });
                auto* edit = findButton(details, QStringLiteral("Изменить"));
                QVERIFY(edit);
                edit->click();
            });
            auto* details = findButton(&page, QStringLiteral("Подробнее"));
            QVERIFY(details);
            details->click();
            state = loadState(path);
            QCOMPARE(state->custom.first().address, QStringLiteral("new.example:25570"));
            QCOMPARE(state->custom.first().name, QStringLiteral("Renamed"));
            page.recordLaunch(state->custom.first());
        }
        {
            PhantomServersPage reloaded(root.path());
            reloaded.restore({});
            reloaded.resize(1024, 700);
            reloaded.show();
            reloaded.findChild<QTabBar*>("phantomServerTabs")->setCurrentIndex(1);
            const auto state = loadState(path);
            QCOMPARE(state->recent.first().address, QStringLiteral("new.example:25570"));
            QTRY_VERIFY(findButton(&reloaded, QStringLiteral("Подробнее")));
            useDialog(&reloaded, [&reloaded](QDialog* details) {
                useDialog(&reloaded, [](QDialog* confirm) { confirm->reject(); });
                auto* remove = findButton(details, QStringLiteral("Удалить"));
                QVERIFY(remove);
                remove->click();
            });
            auto* details = findButton(&reloaded, QStringLiteral("Подробнее"));
            QVERIFY(details);
            details->click();
            QCOMPARE(loadState(path)->custom.size(), 2);
            QTRY_VERIFY(findButton(&reloaded, QStringLiteral("Подробнее")));
            useDialog(&reloaded, [&reloaded](QDialog* details) {
                useDialog(&reloaded, [](QDialog* confirm) {
                    auto* remove = findButton(confirm, QStringLiteral("Удалить"));
                    QVERIFY(remove);
                    remove->click();
                });
                auto* remove = findButton(details, QStringLiteral("Удалить"));
                QVERIFY(remove);
                remove->click();
            });
            details->click();
            QCOMPARE(loadState(path)->custom.size(), 1);
        }
    }

    void catalogFailureKeepsCustom()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        connect(&silent, &QTcpServer::newConnection, &silent, [&] { silent.nextPendingConnection()->disconnectFromHost(); });
        auto state = migrateLegacy(QJsonArray{ QJsonObject{ { "address", "saved.example" } } });
        state.source = QStringLiteral("https://127.0.0.1:%1").arg(silent.serverPort());
        QVERIFY(saveState(QDir(root.path()).filePath("phantom-servers.json"), state));

        PhantomServersPage page(root.path());
        page.restore({});
        page.resize(1024, 700);
        page.show();
        auto* status = page.findChild<QLabel*>("phantomMuted");
        QVERIFY(status);
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("Каталог недоступен")), 9000);
        page.findChild<QTabBar*>("phantomServerTabs")->setCurrentIndex(1);
        QTRY_VERIFY(findButton(&page, QStringLiteral("Играть")));
    }

    void statusPacket()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto* socket = server.nextPendingConnection();
            const auto send = [socket] {
                socket->readAll();
                const QByteArray json(R"({"players":{"online":2,"max":10}})");
                QByteArray packet;
                packet.append(char(json.size() + 2));
                packet.append(char(0));
                packet.append(char(json.size()));
                packet.append(json);
                socket->write(packet.first(1));
                socket->flush();
                QTimer::singleShot(20, socket, [socket, packet] { socket->write(packet.sliced(1)); });
            };
            connect(socket, &QTcpSocket::readyRead, socket, send);
        });
        McClient client(nullptr, "127.0.0.1", "127.0.0.1", server.serverPort());
        QSignalSpy good(&client, &McClient::succeeded);
        QSignalSpy bad(&client, &McClient::failed);
        client.getStatusData();
        QTRY_COMPARE(good.size(), 1);
        QCOMPARE(bad.size(), 0);
        QCOMPARE(good.first().first().toJsonObject()["players"].toObject()["online"].toInt(), 2);
    }

    void layout()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto folder = qEnvironmentVariable("PHANTOM_SERVERS_CAPTURES");
        PhantomHome home(new QWidget, root.path());
        home.setAnimationsEnabled(false);
        const QJsonArray custom{
            QJsonObject{ { "name", "Hypixel" }, { "address", "mc.hypixel.net" } },
            QJsonObject{ { "name", "Wynncraft" }, { "address", "play.wynncraft.com" }, { "category", "rpg" } }
        };
        if (!folder.isEmpty()) {
            // Public addresses and game modes from the server operators' websites. Live data is absent.
            auto state = migrateLegacy(custom);
            state.source = root.filePath("capture-catalog.json");
            const QJsonArray entries{
                QJsonObject{ { "name", "Hypixel" }, { "address", "mc.hypixel.net" }, { "description", "Bed Wars, SkyBlock" },
                             { "categories", QJsonArray{ "minigames", "skyblock" } }, { "website", "https://hypixel.net/play/" } },
                QJsonObject{ { "name", "Wynncraft" }, { "address", "play.wynncraft.com" }, { "description", "Minecraft MMORPG" },
                             { "categories", QJsonArray{ "rpg" } }, { "website", "https://wynncraft.com/help" } }
            };
            const QJsonDocument catalog(QJsonObject{ { "schema", 1 }, { "servers", entries } });
            QVERIFY(writeFile(state.source, catalog.toJson()));
            QVERIFY(saveState(root.filePath("phantom-servers.json"), state));
        }
        home.servers()->restore(custom);
        home.resize(1160, 740);
        home.show();
        home.showServers();
        auto* page = home.servers();
        auto* area = page->findChild<QScrollArea*>();
        auto* tabs = page->findChild<QTabBar*>("phantomServerTabs");
        QVERIFY(area);
        QVERIFY(tabs);
        const auto capture = [&](const QString& name) {
            if (!folder.isEmpty()) {
                QVERIFY(QDir().mkpath(folder));
                QVERIFY(home.grab().save(QDir(folder).filePath(name)));
            }
        };
        QCoreApplication::processEvents();
        capture("servers-catalog-windowed.png");
        tabs->setCurrentIndex(1);
        QCoreApplication::processEvents();
        QVERIFY(!area->horizontalScrollBar()->isVisible());
        const auto visibleCards = [area] {
            auto cards = area->findChildren<QFrame*>(QStringLiteral("phantomPanel"));
            cards.removeIf([](QFrame* panel) { return !panel->isVisible(); });
            return cards;
        };
        const auto first = visibleCards();
        QCOMPARE(first.size(), 2);
        QCOMPARE(first.first()->height(), first.last()->height());
        capture("servers-my-windowed.png");

        home.showFullScreen();
        QTRY_VERIFY(home.isFullScreen());
        QTRY_COMPARE(home.size(), home.screen()->geometry().size());
        QVERIFY(!area->horizontalScrollBar()->isVisible());
        QTRY_COMPARE(visibleCards().size(), 2);
        const auto full = visibleCards();
        QVERIFY(std::all_of(full.cbegin(), full.cend(), [area](QFrame* panel) {
            return area->viewport()->rect().contains(QRect(panel->mapTo(area->viewport(), QPoint()), panel->size()));
        }));
        capture("servers-my-fullscreen.png");
        tabs->setCurrentIndex(0);
        QCoreApplication::processEvents();
        capture("servers-catalog-fullscreen.png");
    }
};

QTEST_MAIN(PhantomServersTest)
#include "PhantomServers_test.moc"
