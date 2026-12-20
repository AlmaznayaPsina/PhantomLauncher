// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-12.
#include "PhantomMotion.h"
#include <QStackedLayout>
#include "PhantomPackCatalog.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QSignalBlocker>
#include <QTextBrowser>
#include <QUrlQuery>
#include <QtConcurrentRun>

#include "Application.h"
#include "PhantomVisuals.h"
#include "modplatform/flame/FlameAPI.h"
#include "modplatform/modrinth/ModrinthAPI.h"
#include "net/ApiRequest.h"

namespace {
using namespace ModPlatform;

QString caption(const char* ru, const char* en)
{
    return QString::fromUtf8(PhantomVisuals::russian() ? ru : en);
}

QComboBox* field(const QString& name)
{
    auto* box = new PhantomVisuals::ComboBox;
    box->setObjectName("phantomField");
    box->setAccessibleName(name);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(8);
    return box;
}

QPushButton* button(const QString& text, bool primary = false)
{
    auto* control = new PhantomMotion::Button(text);
    control->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return control;
}

// Each operation belongs to a source, search or selected project. Disconnect
// before aborting: Request::abort can synchronously emit finished().
template<typename Callback>
void run(QObject* scope, Task::Ptr task, Callback callback)
{
    auto* context = new QObject(scope);
    QObject::connect(context, &QObject::destroyed, task.get(), [ptr = task.get(), context] {
        QObject::disconnect(ptr, nullptr, context, nullptr);
        if (ptr->isRunning())
            ptr->abort();
    });
    QObject::connect(task.get(), &Task::finished, context, [context, task, callback] {
        context->deleteLater();
        callback(task->wasSuccessful());
    });
    task->start();
}

QString failure(const Net::Request& request)
{
    const auto code = request.replyStatusCode();
    if ((code == 401 || code == 403) && request.url().host() == "api.curseforge.com")
        return caption("CurseForge отклонил запрос. Проверьте ключ и доступ приложения.",
                       "CurseForge denied access. Check the key and application permissions.");
    if (code == 429)
        return caption("Лимит запросов исчерпан. Повторите позже.", "Rate limit reached. Try again later.");
    return caption("Не удалось получить данные. Повторите поиск.", "Could not load data. Try searching again.") +
           (code > 0 ? QString(" (HTTP %1)").arg(code) : QString());
}

bool allowedCdn(const QUrl& url, bool flame)
{
    return url.isValid() && url.scheme() == "https" && url.port(443) == 443 && url.userInfo().isEmpty() &&
           (flame ? url.host().endsWith(".forgecdn.net") : url.host() == "cdn.modrinth.com");
}

QStringList loaders(const IndexedVersion& file)
{
    QStringList names;
    for (auto type : modLoaderTypesToList(file.loaders))
        names.append(getModLoaderAsString(type));
    return names;
}
} // namespace

PhantomPackCatalog::PhantomPackCatalog(QWidget* parent) : QWidget(parent)
{
    setObjectName("phantomPackCatalog");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 16, 24, 16);
    layout->setSpacing(12);
    auto* toolbar = new QHBoxLayout;
    auto* back = button(caption("‹ Моды", "‹ Mods"));
    m_source = field(caption("Источник сборок", "Modpack source"));
    m_source->addItems({ "Modrinth", "CurseForge" });
    m_source->setMinimumWidth(166);
    m_key = button(caption("Ключ API", "API key"));
    m_query = new QLineEdit;
    m_query->setObjectName("phantomField");
    m_query->setClearButtonEnabled(true);
    m_query->setPlaceholderText(caption("Название сборки", "Modpack name"));
    auto* find = button(caption("Найти", "Search"), true);
    toolbar->addWidget(back);
    toolbar->addWidget(m_source);
    toolbar->addWidget(m_key);
    toolbar->addWidget(m_query, 1);
    toolbar->addWidget(find);
    layout->addLayout(toolbar);

    auto* filters = new QHBoxLayout;
    m_minecraft = field("Minecraft");
    m_minecraft->addItem(caption("Все версии Minecraft", "All Minecraft versions"));
    m_loader = field(caption("Загрузчик", "Loader"));
    m_loader->addItem(caption("Все загрузчики", "All loaders"));
    for (auto name : { "Forge", "NeoForge", "Fabric", "Quilt" })
        m_loader->addItem(name, QString::fromLatin1(name).toLower());
    m_category = field(caption("Категория", "Category"));
    m_sort = field(caption("Сортировка", "Sort"));
    for (auto* box : { m_minecraft, m_loader, m_category, m_sort }) {
        filters->addWidget(box, 1);
        connect(box, &QComboBox::currentIndexChanged, this, [this] { search(); });
    }
    layout->addLayout(filters);
    m_status = PhantomVisuals::label({}, "phantomMuted");
    layout->addWidget(m_status);
    auto* columns = new QHBoxLayout;
    auto* list = new QVBoxLayout;
    m_results = new QListWidget;
    m_results->setObjectName("phantomPackResults");
    m_results->setIconSize(QSize(56, 56));
    m_results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto* listPanel = new QWidget;
    m_resultViews = new QStackedLayout(listPanel);
    m_resultViews->addWidget(m_results);
    m_resultViews->addWidget(PhantomMotion::skeleton(3, 68));
    list->addWidget(listPanel, 1);
    m_more = button(caption("Ещё сборки", "More modpacks"));
    list->addWidget(m_more);
    columns->addLayout(list, 2);

    auto* panel = new QFrame;
    panel->setObjectName("phantomPanel");
    auto* details = new QVBoxLayout(panel);
    m_title = PhantomVisuals::label({}, "discoverPanelTitle");
    m_title->setWordWrap(false);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    details->addWidget(m_title);
    m_description = new QTextBrowser;
    m_description->setObjectName("discoverAuthorText");
    // Remote project descriptions are always plain text. Only the local API help contains a link.
    m_description->setOpenExternalLinks(true);
    details->addWidget(m_description, 1);
    auto* row = new QHBoxLayout;
    m_versions = field(caption("Версия сборки", "Pack version"));
    m_older = button(caption("Ранние версии", "Older versions"));
    row->addWidget(m_versions, 1);
    row->addWidget(m_older);
    details->addLayout(row);
    m_fileInfo = PhantomVisuals::label({}, "phantomMuted");
    details->addWidget(m_fileInfo);
    m_install = button(caption("Установить", "Install"), true);
    m_install->setProperty("installPack", true);
    details->addWidget(m_install);
    columns->addWidget(panel, 3);
    layout->addLayout(columns, 1);

    connect(back, &QPushButton::clicked, this, [this] { emit backRequested(flame()); });
    connect(m_source, &QComboBox::currentIndexChanged, this, &PhantomPackCatalog::changeSource);
    connect(m_key, &QPushButton::clicked, this, [this] {
        if (!APPLICATION_DYN)
            return;
        bool ok = false;
        const auto key = QInputDialog::getText(this, "CurseForge API",
            caption("Ключ Phantom до закрытия лаунчера. Пустое поле отключит доступ.",
                    "Phantom key for this session. Leave blank to disable access."), QLineEdit::Password, {}, &ok);
        if (ok) {
            APPLICATION->setFlameSessionKey(key);
            changeSource();
        }
    });
    connect(find, &QPushButton::clicked, this, [this] { search(); });
    connect(m_query, &QLineEdit::returnPressed, find, &QPushButton::click);
    connect(m_query, &QLineEdit::textEdited, this, [this] {
        resetResults();
        m_status->setText(caption("Нажмите «Найти» для поиска.", "Press Search to load results."));
    });
    connect(m_more, &QPushButton::clicked, this, [this] { search(m_nextPage); });
    connect(m_results, &QListWidget::currentRowChanged, this, &PhantomPackCatalog::selectProject);
    connect(m_versions, &QComboBox::currentIndexChanged, this, &PhantomPackCatalog::selectVersion);
    connect(m_older, &QPushButton::clicked, this, [this] { loadVersions(m_nextVersion); });
    connect(m_install, &QPushButton::clicked, this, [this] {
        if (!authorized() || m_results->currentRow() < 0 || m_versions->currentIndex() < 0)
            return;
        auto project = m_projects.at(m_results->currentRow());
        auto file = m_files.at(m_versions->currentIndex());
        if (!validArchive(file, flame()))
            return;
        file.mcVersion.removeDuplicates();
        const auto types = loaders(file);
        emit installRequested(project, file, file.mcVersion.size() == 1 ? file.mcVersion.first() : m_minecraft->currentData().toString(),
                              types.size() == 1 ? types.first() : m_loader->currentData().toString());
    });
}

void PhantomPackCatalog::setVersions(const QList<QPair<QString, QString>>& versions)
{
    QSignalBlocker blocker(m_minecraft);
    const auto current = m_minecraft->currentData();
    while (m_minecraft->count() > 1)
        m_minecraft->removeItem(1);
    for (const auto& [version, kind] : versions)
        if (kind == "release")
            m_minecraft->addItem(version, version);
    m_minecraft->setCurrentIndex(qMax(0, m_minecraft->findData(current)));
    if (current != m_minecraft->currentData() && m_sourceScope)
        search();
}

bool PhantomPackCatalog::flame() const
{
    return m_source->currentIndex() == 1;
}

const ResourceAPI& PhantomPackCatalog::api() const
{
    if (flame())
        return FlameAPI::get();
    return ModrinthAPI::get();
}

bool PhantomPackCatalog::authorized() const
{
    return APPLICATION_DYN && (!flame() || APPLICATION->capabilities().testFlag(Application::SupportsFlame));
}

void PhantomPackCatalog::open(const QString& query, bool useFlame)
{
    const QSignalBlocker block(m_source);
    m_source->setCurrentIndex(useFlame ? 1 : 0);
    m_query->setText(query);
    changeSource();
}

void PhantomPackCatalog::changeSource()
{
    delete m_sourceScope;
    m_sourceScope = new QObject(this);
    m_key->setVisible(flame());
    const QSignalBlocker categories(m_category), sorting(m_sort);
    m_category->clear();
    m_category->addItem(caption("Все категории", "All categories"));
    m_sort->clear();
    for (const auto& method : api().getSortingMethods())
        m_sort->addItem(method.readableName);
    search();
    if (!authorized())
        return;

    auto [job, bytes] = flame() ? FlameAPI::getCategories(ResourceType::Modpack) : api().getModCategories();
    if (auto* net = qobject_cast<NetJob*>(job.get()))
        net->setAskRetry(false);
    run(m_sourceScope, job, [this, bytes](bool ok) {
        const auto cats = !ok ? QList<Category>() : flame() ? api().loadModCategories(*bytes)
                                                            : ModrinthAPI::loadCategories(*bytes, "modpack");
        if (cats.isEmpty())
            m_category->setItemText(0, caption("Категории недоступны", "Categories unavailable"));
        for (const auto& cat : cats)
            m_category->addItem(cat.name, cat.id);
    });
}

void PhantomPackCatalog::resetResults()
{
    delete m_searchScope;
    m_searchScope = new QObject(this);
    m_projects.clear();
    m_resultViews->setCurrentIndex(0);
    m_results->clear();
    selectProject(-1);
    m_more->hide();
    m_nextPage = 0;
}

void PhantomPackCatalog::search(int offset)
{
    if (!offset)
        resetResults();
    if (!authorized()) {
        if (flame()) {
            m_title->setText(caption("Доступ к CurseForge", "CurseForge access"));
            const auto help = caption(
                "Для Phantom нужен собственный ключ CurseForge. <a href='https://docs.curseforge.com/rest-api/#what-is-curseforge-for-studios'>"
                "Откройте документацию</a> и заполните заявку в разделе «Not a game developer?».<br><br>"
                "Кнопка «Ключ API» подключает ключ до закрытия лаунчера. Не публикуйте его и не отправляйте в чат.",
                "Phantom requires its own CurseForge key. <a href='https://docs.curseforge.com/rest-api/#what-is-curseforge-for-studios'>"
                "Open the documentation</a> and use the form under “Not a game developer?”.<br><br>"
                "Select API key to connect for this session. Keep the key private.");
            m_description->setHtml(help);
        }
        m_status->setText(flame() ? caption("Для поиска CurseForge нажмите «Ключ API» и введите ключ, выданный для Phantom.",
                                            "Select API key and enter a CurseForge key issued for Phantom.")
                                  : caption("Modrinth недоступен", "Modrinth unavailable"));
        return;
    }
    ResourceAPI::SearchArgs args{ .type = ResourceType::Modpack, .offset = offset };
    if (!m_query->text().trimmed().isEmpty())
        args.search = m_query->text().trimmed();
    args.sorting = api().getSortingMethods().at(m_sort->currentIndex());
    if (m_loader->currentIndex())
        args.loaders = getModLoaderFromString(m_loader->currentData().toString());
    if (m_minecraft->currentIndex())
        args.versions = std::vector<Version>{ Version(m_minecraft->currentData().toString()) };
    if (m_category->currentIndex())
        args.categoryIds = QStringList{ m_category->currentData().toString() };
    m_more->hide();
    m_status->setText(m_source->currentText() + caption(" · Поиск…", " · Searching…"));
    if (!offset)
        m_resultViews->setCurrentIndex(1);
    auto [request, results] = Net::RPC::make<QList<IndexedPack>>(api().searchProjects(args));
    run(m_searchScope, request, [this, request, results, offset](bool ok) {
        m_resultViews->setCurrentIndex(0);
        if (!ok) {
            m_status->setText(failure(*request));
            m_more->setVisible(offset > 0);
            return;
        }
        m_nextPage = offset + results->size();
        m_more->setVisible(results->size() == ResourceAPI::SearchPageSize && (!flame() || m_nextPage < 10000));
        for (const auto& pack : *results) {
            if (pack.resourceType != ResourceType::Modpack ||
                std::ranges::any_of(m_projects, [&pack](const auto& other) { return other.addonId == pack.addonId; }))
                continue;
            m_projects.append(pack);
            auto* item = new QListWidgetItem(PhantomVisuals::icon(PhantomVisuals::Icon::Item), pack.name, m_results);
            item->setToolTip(pack.description.toHtmlEscaped());
            item->setSizeHint(QSize(0, 68));
            loadCover(pack, m_searchScope, [item](const QPixmap& image) {
                if (!image.isNull())
                    item->setIcon(image);
            });
        }
        m_status->setText(m_source->currentText() + (m_projects.isEmpty() ? caption(" · Ничего не найдено", " · No results")
            : caption(" · Показано сборок: %1", " · Modpacks shown: %1").arg(m_projects.size())));
        if (m_results->currentRow() < 0 && !m_projects.isEmpty())
            m_results->setCurrentRow(0);
    });
}

void PhantomPackCatalog::selectProject(int row)
{
    delete m_projectScope;
    m_projectScope = new QObject(this);
    m_files.clear();
    m_versions->clear();
    m_older->hide();
    m_install->setEnabled(false);
    m_fileInfo->clear();
    m_title->clear();
    m_description->clear();
    if (row < 0 || row >= m_projects.size())
        return;

    const auto& pack = m_projects.at(row);
    m_title->setText(pack.name);
    m_description->setPlainText(pack.description);
    auto [job, project] = api().getProjectTask(pack.addonId.toString(), true, false);
    run(m_projectScope, job, [this, project, summary = pack.description](bool ok) {
        if (!ok || project->extraData.body.isEmpty())
            return;
        QTextDocument doc;
        if (flame())
            doc.setHtml(project->extraData.body);
        else
            doc.setMarkdown(project->extraData.body);
        m_description->setPlainText(summary + "\n\n" + doc.toPlainText());
    });
    loadVersions();
}

void PhantomPackCatalog::loadVersions(int offset)
{
    m_older->hide();
    if (!offset)
        m_fileInfo->setText(caption("Загрузка версий…", "Loading versions…"));
    const auto& pack = m_projects.at(m_results->currentRow());
    ResourceAPI::VersionSearchArgs args{ .pack = std::make_shared<IndexedPack>(pack), .resourceType = ResourceType::Modpack };
    const auto minecraft = m_minecraft->currentData().toString();
    const auto loader = getModLoaderFromString(m_loader->currentData().toString());
    if (!minecraft.isEmpty())
        args.mcVersions = std::vector<Version>{ Version(minecraft) };
    if (loader != ModPlatform::None)
        args.loaders = loader;

    QUrl url(api().getVersionsURL(args).value());
    if (flame()) {
        QUrlQuery query(url);
        query.removeAllQueryItems("pageSize");
        query.addQueryItem("pageSize", "50");
        query.addQueryItem("index", QString::number(offset));
        url.setQuery(query);
    }
    auto [request, bytes] = Net::ApiRequest::makeByteArray(url);
    run(m_projectScope, request, [this, request, bytes, offset, minecraft, loader, id = pack.addonId](bool ok) {
        const auto doc = QJsonDocument::fromJson(*bytes);
        if (!ok || (flame() ? !doc.object()["data"].isArray() : !doc.isArray())) {
            m_fileInfo->setText(failure(*request));
            m_older->setVisible(offset > 0);
            return;
        }
        const auto entries = flame() ? doc.object()["data"].toArray() : doc.array();
        const auto pagination = doc.object()["pagination"].toObject();
        m_nextVersion = offset + entries.size();
        m_older->setVisible(flame() && !entries.isEmpty() && m_nextVersion < 10000 && m_nextVersion < pagination["totalCount"].toInt());
        QList<IndexedVersion> files;
        for (const auto& entry : entries) {
            auto obj = entry.toObject();
            if (obj["isServerPack"].toBool() || !obj["isAvailable"].toBool(true))
                continue;
            auto file = api().loadIndexedPackVersion(obj, ResourceType::Modpack);
            if (!file || file->addonId != id || !file->fileId.isValid() || file->side == SideType::ServerSide ||
                (!minecraft.isEmpty() && !file->mcVersion.contains(minecraft)) ||
                (loader != ModPlatform::None && !file->loaders.testFlag(loader)))
                continue;
            if (file->fileName.endsWith(flame() ? ".zip" : ".mrpack", Qt::CaseInsensitive))
                files.append(*file);
        }
        std::ranges::sort(files, std::greater<>(), &IndexedVersion::date);
        const auto previous = m_files.size();
        const QSignalBlocker blocker(m_versions);
        for (const auto& file : files) {
            m_files.append(file);
            m_versions->addItem(file.getVersionDisplayString());
        }
        if (m_files.isEmpty()) {
            m_fileInfo->setText(caption("Совместимых клиентских версий нет.", "No compatible client releases."));
            return;
        }
        if (previous < m_files.size())
            m_versions->setCurrentIndex(previous);
        selectVersion(m_versions->currentIndex());
    });
}

bool PhantomPackCatalog::validArchive(const IndexedVersion& file, bool flame)
{
    const auto hashSize = file.hashType == "sha1" ? 40 : (!flame && file.hashType == "sha512") ? 128 : 0;
    const QUrl url(file.downloadUrl);
    const auto suffix = flame ? ".zip" : ".mrpack";
    return allowedCdn(url, flame) && url.fileName().endsWith(suffix, Qt::CaseInsensitive) &&
           file.fileName.endsWith(suffix, Qt::CaseInsensitive) && hashSize && file.hash.size() == hashSize &&
           QByteArray::fromHex(file.hash.toLatin1()).toHex() == file.hash.toLower().toLatin1();
}

void PhantomPackCatalog::selectVersion(int row)
{
    m_install->setEnabled(false);
    if (row < 0 || row >= m_files.size())
        return;
    const auto& file = m_files.at(row);
    const auto valid = validArchive(file, flame());
    auto versions = file.mcVersion;
    versions.removeDuplicates();
    const auto names = loaders(file);
    QStringList dependencies;
    for (const auto& dep : file.dependencies)
        dependencies << dep.type.toString() + " · " + (dep.addonId.toString().isEmpty() ? dep.version : dep.addonId.toString());
    const auto text = QString("Minecraft %1 · %2").arg(versions.mid(0, 3).join(", "),
        names.isEmpty() ? caption("Загрузчик не указан", "Loader unspecified") : names.join(", "));
    auto detail = flame() ? caption("При установке файлы будут выбраны по manifest.json.", "Installation uses files from manifest.json.")
                          : caption("При установке файлы будут выбраны по modrinth.index.json.", "Installation uses files from modrinth.index.json.");
    if (!dependencies.isEmpty())
        detail += caption(" Зависимости по данным API: %1", " API dependencies: %1").arg(dependencies.size());
    if (!valid)
        detail = caption("Нет ссылки или проверяемого архива. Используйте импорт ZIP / mrpack.",
                         "No verified download available. Use ZIP / mrpack import.");
    m_fileInfo->setText(text + '\n' + detail);
    m_fileInfo->setToolTip(dependencies.join('\n').toHtmlEscaped());
    m_install->setEnabled(valid);
}

void PhantomPackCatalog::loadCover(const IndexedPack& pack, QObject* scope, std::function<void(QPixmap)> callback)
{
    const QUrl url(pack.logoUrl);
    if (!APPLICATION_DYN || !allowedCdn(url, pack.provider == ResourceProvider::FLAME)) {
        callback({});
        return;
    }
    const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
    const auto entry = APPLICATION->metacache()->resolveEntry("general", "phantom/covers/" + key);
    auto request = Net::Request::makeCached(url, entry);
    run(scope, request, [scope, entry, callback](bool ok) {
        if (!ok) {
            callback({});
            return;
        }
        auto* watcher = new QFutureWatcher<QImage>(scope);
        QObject::connect(watcher, &QFutureWatcher<QImage>::finished, scope, [watcher, entry, callback] {
            const auto image = watcher->result();
            watcher->deleteLater();
            if (image.isNull()) {
                entry->setETag({});
                entry->setRemoteChangedTimestamp({});
                APPLICATION->metacache()->evictEntry(entry);
            }
            callback(QPixmap::fromImage(image));
        });
        watcher->setFuture(QtConcurrent::run([path = entry->getFullPath()] {
            QImageReader reader(path);
            const auto size = reader.size();
            if (size.isEmpty() || size.width() > 8192 || size.height() > 8192)
                return QImage();
            reader.setScaledSize(size.scaled(192, 192, Qt::KeepAspectRatio));
            return reader.read();
        }));
    });
}
