// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include <algorithm>
#include <functional>
#include <QApplication>
#include <QBuffer>
#include <QDialog>
#include <QDateTime>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QLineEdit>
#include <QJsonDocument>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QScopeGuard>
#include <QTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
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
#include "ui/PhantomMotion.h"
#include "ui/DiscoverPage.h"
#include "ui/ServerDiscoverPage.h"
#include "ui/ServerRecommendations.h"
#include <QTextBrowser>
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

QByteArray providerResponse(int page, bool empty = false, bool withIcon = false)
{
    QJsonArray rows = empty ? QJsonArray{} : QJsonArray{ QJsonObject{
        { "name", page == 1 ? "North" : "South" }, { "host", page == 1 ? "north.example" : "south.example" },
        { "port", 25566 }, { "edition", "java" }, { "tagline", "A test description" }, { "online", true },
        { "tags", QJsonArray{ "towny", "roleplay", "survival" } }, { "version", "1.21.4" },
        { "players", QJsonObject{ { "online", 4 } } }, { "votes", QJsonObject{ { "month", 0 } } },
    } };
    if (withIcon && !rows.isEmpty()) {
        auto row = rows.first().toObject();
        row.insert("icon", "https://minecraftserve.rs/uploads/test.png");
        rows[0] = row;
    }
    return QJsonDocument(QJsonObject{ { "page", page }, { "pages", empty ? 0 : 2 },
                                      { "total", empty ? 0 : 25 }, { "servers", rows } }).toJson();
}

class CatalogReply final : public QNetworkReply {
   public:
    CatalogReply(const QNetworkRequest& request, int code, const QByteArray& response, QObject* parent, int delay)
        : QNetworkReply(parent), m_response(response)
    {
        setRequest(request);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, code);
        if (code == 429)
            setRawHeader("Retry-After", "90");
        open(QIODevice::ReadOnly);
        QTimer::singleShot(delay, this, [this, code] {
            if (isFinished())
                return;
            if (code != 200)
                setError(QNetworkReply::UnknownContentError, QStringLiteral("Simulated catalogue error"));
            setFinished(true);
            emit readyRead();
            emit finished();
        });
    }

    void abort() override
    {
        if (isFinished())
            return;
        setError(QNetworkReply::OperationCanceledError, QStringLiteral("Cancelled"));
        setFinished(true);
        emit finished();
    }

    qint64 bytesAvailable() const override
    {
        return m_response.size() - m_offset + QNetworkReply::bytesAvailable();
    }

   protected:
    qint64 readData(char* destination, qint64 length) override
    {
        const auto count = qMin(length, qint64(m_response.size()) - m_offset);
        if (count <= 0)
            return -1;
        std::copy_n(m_response.constData() + m_offset, count, destination);
        m_offset += count;
        return count;
    }

   private:
    QByteArray m_response;
    qint64 m_offset = 0;
};

class CatalogNetwork final : public QNetworkAccessManager {
   public:
    QList<QUrl> requests;
    int status = 200;
    bool malformed = false;
    int delay = 0;
    bool withIcon = false;
    int iconStatus = 503;
    int iconResponses = 0;
    QList<QNetworkRequest> iconRequests;
    QList<QNetworkRequest> catalogRequests;

   protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice*) override
    {
        requests.append(request.url());
        if (request.url().path().startsWith("/uploads/")) {
            iconRequests.append(request);
            QImage image(24, 24, QImage::Format_RGB32);
            image.fill(Qt::red);
            QByteArray png;
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "PNG");
            auto* reply = new CatalogReply(request, iconStatus, png, this, delay);
            connect(reply, &QNetworkReply::finished, this, [this] { ++iconResponses; });
            return reply;
        }
        catalogRequests.append(request);
        const QUrlQuery query(request.url());
        const auto page = query.queryItemValue("page").toInt();
        const bool empty = query.queryItemValue("q") == "nonexistent" || query.queryItemValue("tag") == "skyblock";
        const auto response = malformed ? QByteArrayLiteral("{\"error\":\"invalid\"}") : providerResponse(page, empty, withIcon);
        return new CatalogReply(request, status, response, this, delay);
    }
};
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
        QVERIFY(!entries->last().requiresMods.has_value());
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
        QVERIFY(!matchesVersion(ping, "1.21.4"));
        QCOMPARE(ping.reportedVersion, QStringLiteral("1.21.4"));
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

    void publicCatalogMapping()
    {
        const auto parsed = readPublicPage(providerResponse(1), 1);
        QVERIFY(parsed);
        QCOMPARE(parsed->total, 25);
        QCOMPARE(parsed->pages, 2);
        const auto entry = parsed->entries.first();
        QCOMPARE(entry.address, QStringLiteral("north.example:25566"));
        QCOMPARE(entry.reportedVersion, QStringLiteral("1.21.4"));
        QVERIFY(entry.versions.isEmpty());
        QCOMPARE(entry.categories, QStringList({ "rpg", "survival" }));
        QCOMPARE(entry.online, 4);
        QCOMPARE(entry.maximum, -1);
        QCOMPARE(entry.popularity, 0);
        auto invalidVersion = providerResponse(1);
        invalidVersion.replace("1.21.4", "24h 59m 53s 330/500");
        QVERIFY(readPublicPage(invalidVersion, 1)->entries.first().reportedVersion.isEmpty());
        QCOMPARE(filter(parsed->entries, "NORTH.example", "1.21", "rpg", Order::Online).size(), 1);
        QVERIFY(!readPublicPage(providerResponse(1), 2));
        QVERIFY(!readPublicPage(R"({"page":1,"pages":0,"total":0,"servers":[],"error":"failed"})", 1));
        const auto empty = readPublicPage(providerResponse(1, true), 1);
        QVERIFY(empty && empty->entries.isEmpty());
        const QUrl url = publicCatalogUrl("a&b+%c", "1.20", "rpg", Order::Online, 2);
        const QUrlQuery query(url);
        QCOMPARE(query.queryItemValue("q", QUrl::FullyDecoded), QStringLiteral("a&b+%c"));
        QVERIFY(url.toEncoded().contains("q=a%26b%2B%25c"));
        QCOMPARE(query.queryItemValue("tag"), QStringLiteral("roleplay"));
        QCOMPARE(query.queryItemValue("sort"), QStringLiteral("players"));
    }

    void publicCatalogFetchAndOffline()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto cache = root.filePath("phantom-server-catalog");
        const auto initial = catalogCachePath(cache, publicCatalogUrl());
        CatalogNetwork network;
        {
            PhantomServersPage page(root.path(), nullptr, &network);
            page.resize(1280, 720);
            page.show();
            auto* summary = page.findChild<QLabel*>("phantomMuted");
            QVERIFY(summary);
            QTRY_VERIFY(summary->text().contains("25"));
            QVERIFY(QFileInfo::exists(initial));
            auto* next = findButton(&page, QStringLiteral("Дальше"));
            QVERIFY(next && next->isEnabled());
            next->click();
            QTRY_COMPARE(QUrlQuery(network.requests.last()).queryItemValue("page"), QStringLiteral("2"));
            QTRY_VERIFY(findButton(&page, QStringLiteral("Назад")) && findButton(&page, QStringLiteral("Назад"))->isEnabled());
            auto* version = page.findChildren<QComboBox*>().at(0);
            QVERIFY(version->isEditable());
            version->setEditText("1.21");
            auto* category = page.findChildren<QComboBox*>().at(1);
            category->setCurrentIndex(category->findData("rpg"));
            auto* search = page.findChild<QLineEdit*>("phantomField");
            QVERIFY(search);
            search->setText("nonexistent");
            QTRY_VERIFY(summary->text().contains(QStringLiteral("Серверы не найдены")));
            const QUrlQuery filtered(network.requests.last());
            QCOMPARE(filtered.queryItemValue("q"), QStringLiteral("nonexistent"));
            QCOMPARE(filtered.queryItemValue("version"), QStringLiteral("1.21"));
            QCOMPARE(filtered.queryItemValue("tag"), QStringLiteral("roleplay"));
        }

        QFile old(initial);
        QVERIFY(old.open(QIODevice::ReadWrite));
        QVERIFY(old.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-300), QFileDevice::FileModificationTime));
        old.close();
        network.status = 503;
        PhantomServersPage reopened(root.path(), nullptr, &network);
        reopened.resize(1280, 720);
        reopened.show();
        auto* summary = reopened.findChild<QLabel*>("phantomMuted");
        QTRY_VERIFY(summary->text().contains(QStringLiteral("недоступен")) && summary->text().contains(QStringLiteral("сохранённая страница")));
        QTRY_VERIFY(findButton(&reopened, QStringLiteral("Играть")));
        auto* search = reopened.findChild<QLineEdit*>("phantomField");
        network.status = 200;
        network.malformed = true;
        search->setText("broken");
        QTRY_VERIFY(summary->text().contains(QStringLiteral("некорректный ответ")));
        network.malformed = false;
        network.status = 429;
        search->setText("north.example");
        QTRY_VERIFY(summary->text().contains(QStringLiteral("ограничил запросы")));
        QTRY_VERIFY(findButton(&reopened, QStringLiteral("Играть")));
        const auto count = network.requests.size();
        search->setText("offline filter");
        QTRY_VERIFY(!findButton(&reopened, QStringLiteral("Играть")));
        QCOMPARE(network.requests.size(), count);
    }

    void manualRefreshBypassesCacheAndHonorsRateLimit()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto cache = root.filePath("phantom-server-catalog");
        QVERIFY(cacheCatalog(cache, publicCatalogUrl(), providerResponse(1)));
        CatalogNetwork network;
        PhantomServersPage page(root.path(), nullptr, &network);
        page.resize(1280, 720);
        page.show();
        QTRY_VERIFY(findButton(&page, QStringLiteral("Играть")));
        QCOMPARE(network.catalogRequests.size(), 0);

        network.status = 429;
        auto* refresh = findButton(&page, QStringLiteral("Обновить"));
        QVERIFY(refresh && refresh->isEnabled());
        refresh->click();
        auto* summary = page.findChild<QLabel*>("phantomMuted");
        QTRY_VERIFY(summary->text().contains(QStringLiteral("ограничил запросы")));
        QVERIFY(summary->text().contains(QStringLiteral("Последнее обновление")));
        QCOMPARE(network.catalogRequests.size(), 1);
        QCOMPARE(network.catalogRequests.first().attribute(QNetworkRequest::CacheLoadControlAttribute).toInt(),
                 int(QNetworkRequest::AlwaysNetwork));
        QTRY_VERIFY(findButton(&page, QStringLiteral("Играть")));
        QCOMPARE(readFile(catalogCachePath(cache, publicCatalogUrl())), providerResponse(1));

        network.status = 200;
        refresh->click();
        QCOMPARE(network.catalogRequests.size(), 1);
        QTRY_VERIFY(findButton(&page, QStringLiteral("Играть")));
    }

    void serverIconRecovers()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        CatalogNetwork network;
        network.withIcon = true;
        PhantomServersPage page(root.path(), nullptr, &network);
        page.resize(1280, 720);
        page.show();
        QTRY_COMPARE(network.iconResponses, 1);
        page.hide();
        page.show();
        QCoreApplication::processEvents();
        QCOMPARE(network.iconRequests.size(), 1);
        network.iconStatus = 200;
        QTest::qWait(5200);
        page.hide();
        page.show();
        QTRY_COMPARE(network.iconRequests.size(), 2);
        const auto hasIcon = [&] {
            const auto labels = page.findChildren<QLabel*>("discoverImage");
            return std::any_of(labels.cbegin(), labels.cend(), [](const auto* label) {
                const auto image = label->pixmap().toImage();
                return label->isVisible() && !image.isNull() && image.pixelColor(image.width() / 2, image.height() / 2) == Qt::red;
            });
        };
        QTRY_VERIFY(hasIcon());
        page.hide();
        page.show();
        QVERIFY(hasIcon());
        QCOMPARE(network.iconRequests.size(), 2);
    }

    void recommendations()
    {
        Entry north, south, unknown;
        north.address = "north.example";
        north.categories = { "rpg" };
        north.online = 504;
        north.reportedVersion = "Paper 1.21.4";
        south.address = "south.example";
        south.online = 1200;
        south.sourceTags = { "towny" };
        unknown.address = "unknown.example";
        unknown.popularity = 100000;
        Preferences p;
        p.modes = { "rpg", "skyblock" };
        p.onlineBand = 3;
        auto duplicate = north;
        duplicate.address = "NORTH.example:25565";
        const QList<Entry> entries{ south, unknown, north, duplicate };
        QCOMPARE(recommendationPages(p).size(), 2);
        QCOMPARE(QUrlQuery(recommendationPages(p).first()).queryItemValue("tag"), "roleplay");
        auto matches = recommend(entries, p);
        QCOMPARE(matches.size(), 3);
        QCOMPARE(matches.first().entry.address, north.address);
        QVERIFY(matches.first().reason.contains(QStringLiteral("Подходящий режим: RPG")));
        QVERIFY(matches.first().reason.contains(QStringLiteral("ниже предпочтительного")));
        QVERIFY(matches.last().reason.contains(QStringLiteral("Онлайн в каталоге неизвестен")));
        p.theme = "towny";
        matches = recommend(entries, p);
        QCOMPARE(matches.first().entry.address, south.address);
        QVERIFY(matches.first().reason.contains("Towny"));
        p.modeWeight = 30;
        QCOMPARE(recommend(entries, p).first().entry.address, north.address);
        p.version = "1.21.4";
        QCOMPARE(recommend(entries, p).size(), 1);
        p.version = "1.21";
        QVERIFY(recommend(entries, p).isEmpty());
        p.modes = categoryIds();
        QCOMPARE(recommendationPages(p).size(), 1);
        QCOMPARE(recommend(entries, {}).size(), 3);
    }

    void discoverRequests()
    {
        QTemporaryDir root;
        CatalogNetwork network;
        PhantomServersPage catalog(root.path(), nullptr, &network);
        ServerDiscoverPage discover(&catalog);
        const QJsonObject old{ { "advanced", true }, { "band", 4 }, { "theme", 2 }, { "version", "1.20.1" },
                               { "modeWeight", 0 }, { "sizeWeight", 2 }, { "themeWeight", 1 } };
        discover.restore(old);
        discover.setVersions({ { "1.21.4", "release" }, { "1.20.1", "release" } });
        const auto migrated = discover.settings();
        QCOMPARE(migrated["version"].toString(), QString("1.20.1"));
        QCOMPARE(migrated["band"].toInt(), 3);
        QCOMPARE(migrated["priority"].toInt(), 2);
        QCOMPARE(migrated["legacy"].toObject(), old);
        discover.restore(migrated);
        QCOMPARE(discover.settings(), migrated);
        discover.restore({ {"modes", QJsonArray{"rpg", "survival"}}, {"advanced", true}, {"theme", 2} });
        discover.resize(1000, 620);
        discover.show();
        auto* submit = findButton(&discover, QStringLiteral("Подобрать серверы"));
        QVERIFY(submit);
        submit->click();
        submit->click();
        QCoreApplication::processEvents();
        QCOMPARE(network.requests.size(), 0);
        network.delay = 5000;
        submit->click();
        QTRY_COMPARE(network.requests.size(), 1);
        submit->click();
        QCOMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        network.requests.clear();
        network.delay = 0;
        submit->click();
        QTRY_VERIFY(findButton(&discover, QStringLiteral("Подробнее")));
        QCOMPARE(network.requests.size(), 2);
        auto panels = discover.findChildren<QFrame*>("phantomPanel");
        panels.removeIf([](QFrame* panel) { return !panel->property("serverCard").toBool(); });
        QCOMPARE(panels.size(), 1);
        auto* favorite = findButton(&discover, QStringLiteral("В избранное"));
        QVERIFY(favorite);
        favorite->click();
        QVERIFY(loadState(root.filePath("phantom-servers.json"))->favorites.size() == 1);
        submit->click();
        QTRY_COMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        QCOMPARE(network.requests.size(), 2);
        QVERIFY(findButton(&discover, QStringLiteral("В избранном")));
        findButton(&discover, QStringLiteral("Изменить критерии"))->click();
        discover.restore({ { "modes", QJsonArray{ "rpg" } } });
        submit->click();
        QTRY_COMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        QVERIFY(findButton(&discover, QStringLiteral("В избранном")));
        QCOMPARE(network.requests.size(), 2);
        findButton(&discover, QStringLiteral("Изменить критерии"))->click();
        discover.restore({ {"modes", QJsonArray{"skyblock"}} });
        submit->click();
        QTRY_COMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        QVERIFY(!findButton(&discover, QStringLiteral("Подробнее")));
        const auto* status = discover.findChild<QLabel*>("serverDiscoverStatus");
        QVERIFY(status && status->text().contains(QStringLiteral("Серверы не найдены")));
        findButton(&discover, QStringLiteral("Изменить критерии"))->click();
        discover.restore({ {"modes", QJsonArray{"anarchy"}} });
        network.status = 429;
        submit->click();
        QTRY_COMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        QVERIFY(!findButton(&discover, QStringLiteral("Подробнее")));
        QCOMPARE(network.requests.size(), 4);
        submit->click();
        QTRY_COMPARE(submit->text(), QStringLiteral("Подобрать серверы"));
        QCOMPARE(network.requests.size(), 4);
    }

    void catalogScenarios()
    {
        auto dir = qEnvironmentVariable("PHANTOM_SERVER_SCENARIOS");
        if (dir.isEmpty())
            dir = QFINDTESTDATA("testdata/ServerScenarios");
        QVERIFY(!dir.isEmpty());
        for (const auto& tag : QStringList{ "survival", "roleplay", "skyblock" }) {
            const auto page = readPublicPage(readFile(QDir(dir).filePath(tag + ".json")), 1);
            QVERIFY(page);
            Preferences p;
            p.modes = { tag == "roleplay" ? QStringLiteral("rpg") : tag };
            p.onlineBand = tag == "survival" ? 1 : tag == "roleplay" ? 2 : 3;
            const auto result = recommend(page->entries, p);
            QVERIFY(!result.isEmpty());
            const auto first = result.first();
            QVERIFY(first.entry.categories.contains(p.modes.first()));
            QVERIFY(!first.reason.isEmpty());
            qInfo().noquote() << tag << first.entry.name << first.reason;
        }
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
        const auto snapshotFile = qEnvironmentVariable("PHANTOM_SERVERS_SNAPSHOT");
        const auto dimensions = qEnvironmentVariable("PHANTOM_SERVERS_WINDOW_SIZE").split('x');
        const auto window = dimensions.size() == 2 ? QSize(dimensions[0].toInt(), dimensions[1].toInt()) : QSize(1160, 740);
        PhantomHome home(new QWidget, root.path());
        const auto previousMotion = PhantomMotion::mode();
        const auto restoreMotion = qScopeGuard([previousMotion] { PhantomMotion::setMode(previousMotion); });
        PhantomMotion::setMode(PhantomMotion::Off);
        const QJsonArray custom{
            QJsonObject{ { "name", "Hypixel" }, { "address", "mc.hypixel.net" } },
            QJsonObject{ { "name", "Wynncraft" }, { "address", "play.wynncraft.com" }, { "category", "rpg" } }
        };
        if (!snapshotFile.isEmpty()) {
            const auto payload = readFile(snapshotFile);
            const auto snapshot = readPublicPage(payload, 1);
            QVERIFY(snapshot && snapshot->entries.size() > 2);
            QVERIFY(cacheCatalog(root.filePath("phantom-server-catalog"), publicCatalogUrl(), payload));
        } else {
            // Public addresses and game modes from the server operators' websites. Live data is absent.
            auto state = migrateLegacy(custom);
            state.source = root.filePath("capture-catalog.json");
            const QJsonArray entries{
                QJsonObject{ { "name", "Hypixel" }, { "address", "mc.hypixel.net" }, { "description", "Bed Wars, SkyBlock" },
                             { "categories", QJsonArray{ "minigames", "skyblock" } }, { "website", "https://hypixel.net/play/" } },
                QJsonObject{ { "name", "Wynncraft" }, { "address", "play.wynncraft.com" }, { "description", "Minecraft MMORPG" },
                             { "categories", QJsonArray{ "rpg" } }, { "website", "https://wynncraft.com/help" } }
            };
            const QJsonDocument catalog(QJsonObject{ { "schema", 1 }, { "servers", folder.isEmpty() ? QJsonArray{} : entries } });
            QVERIFY(writeFile(state.source, catalog.toJson()));
            QVERIFY(saveState(root.filePath("phantom-servers.json"), state));
        }
        home.servers()->restore(custom);
        home.resize(window);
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
        if (!snapshotFile.isEmpty()) {
            QTRY_VERIFY(page->findChild<QLabel*>("phantomMuted")->text().startsWith("MinecraftServe.rs"));
            QTRY_VERIFY(findButton(page, QStringLiteral("Играть")));
            QTRY_COMPARE(home.size(), window);
            QVERIFY(!area->horizontalScrollBar()->isVisible());
            QTest::qWait(1500);  // Give the asynchronous icons a chance to appear in the capture.
        }
        QTRY_VERIFY(!page->findChild<QWidget*>("phantomCatalogPlaceholder")->isVisible());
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
        for (auto* panel : full) {
            const auto cardFits = [&] {
                area->ensureWidgetVisible(panel, 0, 0);
                return area->viewport()->rect().contains(QRect(panel->mapTo(area->viewport(), QPoint()), panel->size()));
            };
            const auto geometry = [&] {
                const auto point = panel->mapTo(area->viewport(), QPoint());
                return QStringLiteral("Card %1×%2 at %3,%4 in viewport %5×%6")
                    .arg(panel->width()).arg(panel->height()).arg(point.x()).arg(point.y())
                    .arg(area->viewport()->width()).arg(area->viewport()->height());
            };
            QTRY_VERIFY2(cardFits(), qPrintable(geometry()));
        }
        area->verticalScrollBar()->setValue(0);
        capture("servers-my-fullscreen.png");
        tabs->setCurrentIndex(0);
        QCoreApplication::processEvents();
        capture("servers-catalog-fullscreen.png");
        home.showNormal();
        home.resize(window);
        home.showDiscover();
        auto* discover = home.discover();
        const QJsonObject packSettings{ {"preferences", QJsonArray{"magic"}}, {"history", QJsonArray{"Better MC"}} };
        discover->restoreFilters(packSettings);
        auto* packCategory = findButton(discover, QStringLiteral("Сборки"));
        auto* serverCategory = findButton(discover, QStringLiteral("Серверы"));
        QVERIFY(packCategory && serverCategory);
        serverCategory->click();
        auto* servers = discover->findChild<ServerDiscoverPage*>();
        QVERIFY(servers && servers->isVisible());
        const QJsonObject criteria{ { "schema", 2 }, { "band", 3 }, { "theme", 1 }, { "priority", 2 } };
        servers->restore(criteria);
        const auto saved = discover->savedFilters();
        packCategory->click();
        QCOMPARE(discover->savedFilters()["preferences"], packSettings["preferences"]);
        QCOMPARE(discover->savedFilters()["history"], packSettings["history"]);
        discover->restoreFilters(saved);
        QVERIFY(serverCategory->isChecked());
        QCOMPARE(discover->savedFilters(), saved);
        auto* scroll = servers->findChild<QScrollArea*>();
        auto* submit = findButton(servers, QStringLiteral("Подобрать серверы"));
        QVERIFY(scroll && submit);
        QCoreApplication::processEvents();
        capture("discover-servers-windowed-before.png");
        const auto position = submit->mapTo(&home, QPoint());
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        QCoreApplication::processEvents();
        QCOMPARE(submit->mapTo(&home, QPoint()), position);
        QVERIFY(home.rect().contains(QRect(position, submit->size())));
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        scroll->verticalScrollBar()->setValue(0);
        QCoreApplication::processEvents();
        home.showFullScreen();
        QTRY_VERIFY(home.isFullScreen());
        capture("discover-servers-fullscreen-before.png");
        home.showNormal();
        home.resize(window);
        const auto payload = snapshotFile.isEmpty() ? providerResponse(1) : readFile(snapshotFile);
        QVERIFY(cacheCatalog(root.filePath("phantom-server-catalog"), publicCatalogUrl(), payload));
        submit->click();
        QTRY_VERIFY(findButton(servers, QStringLiteral("Подробнее")));
        if (!snapshotFile.isEmpty())
            QTest::qWait(500);  // Allow visible cards to receive their catalogue icons.
        capture("discover-servers-windowed-results.png");
        home.showFullScreen();
        QTRY_VERIFY(home.isFullScreen());
        capture("discover-servers-fullscreen-results.png");
        home.showNormal();
        home.resize(window);
        useDialog(servers, [&](QDialog* details) {
            if (!folder.isEmpty())
                QVERIFY(details->grab().save(QDir(folder).filePath("discover-server-details.png")));
            QVERIFY(details->findChild<QTextBrowser*>());
            details->accept();
        });
        findButton(servers, QStringLiteral("Подробнее"))->click();

    }
};

QTEST_MAIN(PhantomServersTest)
#include "PhantomServers_test.moc"
