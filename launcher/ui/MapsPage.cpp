// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#include "MapsPage.h"
#include "Application.h"
#include "BuildConfig.h"
#include "CatalogRequest.h"
#include "DiscoverPage.h"
#include "InstanceList.h"
#include "PhantomMotion.h"
#include "PhantomVisuals.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "modplatform/flame/FlameAPI.h"
#include "modplatform/flame/Maps.h"
#include "net/ApiRequest.h"
#include "net/ChecksumValidator.h"
#include <QDialog>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextDocumentFragment>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {
using PhantomVisuals::label;

QPushButton* action(const QString& caption, bool primary = false)
{
    auto* button = new PhantomMotion::Button(caption);
    button->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return button;
}

QComboBox* combo(const QString& caption)
{
    auto* box = new PhantomVisuals::ComboBox;
    box->setObjectName("phantomField");
    box->setAccessibleName(caption);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(12);
    return box;
}

QString versions(const QJsonObject& project)
{
    QStringList list;
    for (const auto& item : project["latestFilesIndexes"].toArray())
        list << item.toObject()["gameVersion"].toString();
    for (const auto& file : project["latestFiles"].toArray())
        for (const auto& value : file.toObject()["gameVersions"].toArray())
            list << value.toString();
    list.removeAll(QString());
    list.removeDuplicates();
    return list.isEmpty() ? QObject::tr("версии не указаны") : list.join(", ");
}

QString gameVersion(MinecraftInstance* instance)
{
    if (!instance || instance->isRunning() || instance->launchController() || !instance->getPackProfile())
        return {};
    return instance->getPackProfile()->getComponentVersion("net.minecraft");
}

QDialog* sheet(QWidget* parent, const QString& title)
{
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->setObjectName("phantomWelcome");
    dialog->setStyleSheet(PhantomVisuals::styleSheet());
    dialog->setMinimumWidth(480);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(14);
    layout->addWidget(label(title, "phantomTitle"));
    return dialog;
}
}

MapsPage::MapsPage(DiscoverPage* discover) : m_discover(discover)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 12, 24, 16);
    m_controls = new QFrame;
    m_controls->setObjectName("phantomPanel");
    auto* grid = new QGridLayout(m_controls);
    grid->addWidget(label(tr("Карты · CurseForge"), "phantomTitle"), 0, 0, 1, 3);
    auto* key = action(tr("Ключ API"));
    grid->addWidget(key, 0, 3);
    m_text = new QLineEdit;
    m_text->setObjectName("phantomField");
    m_text->setPlaceholderText(tr("Название карты или ключевые слова"));
    grid->addWidget(m_text, 1, 0, 1, 3);
    auto* find = action(tr("Найти"), true);
    grid->addWidget(find, 1, 3);
    m_version = combo("Minecraft");
    m_version->addItem(tr("Все версии"));
    m_kind = combo(tr("Категория карты"));
    m_kind->addItem(tr("Все категории"));
    m_sort = combo(tr("Сортировка"));
    m_sort->addItem(tr("Популярные"), 2);
    m_sort->addItem(tr("Обновлённые"), 3);
    m_sort->addItem(tr("По скачиваниям"), 6);
    grid->addWidget(m_version, 2, 0);
    grid->addWidget(m_kind, 2, 1);
    grid->addWidget(m_sort, 2, 2, 1, 2);
    grid->setColumnStretch(1, 1);
    root->addWidget(m_controls);
    auto* row = new QHBoxLayout;
    m_status = label({}, "phantomMuted");
    row->addWidget(m_status, 1);
    m_prev = action(tr("Назад"));
    m_next = action(tr("Далее"));
    row->addWidget(m_prev);
    row->addWidget(m_next);
    root->addLayout(row);
    m_progress = new PhantomMotion::ProgressBar;
    m_progress->setObjectName("phantomProgress");
    m_progress->setFixedHeight(6);
    root->addWidget(m_progress);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("mapsScroll");
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    root->addWidget(m_scroll, 1);
    busy(false, tr("Для поиска укажите ключ API CurseForge для Phantom. Он действует до закрытия лаунчера."));
    connect(key, &QPushButton::clicked, this, [this] {
        if (!APPLICATION_DYN)
            return;
        auto* dialog = sheet(this, tr("Ключ CurseForge для Phantom"));
        auto* input = new QLineEdit;
        input->setObjectName("phantomField");
        input->setEchoMode(QLineEdit::Password);
        dialog->layout()->addWidget(input);
        dialog->layout()->addWidget(label(tr("Только на этот сеанс. Пустое поле отключит доступ.")));
        auto* save = action(tr("Применить"), true);
        dialog->layout()->addWidget(save);
        connect(save, &QPushButton::clicked, dialog, [this, dialog, input] {
            APPLICATION->setFlameSessionKey(input->text());
            dialog->accept();
            m_connected = false;
            connectSource();
        });
        dialog->open();
    });
    connect(find, &QPushButton::clicked, this, [this] {
        if (m_connected)
            search(0);
        else
            connectSource();
    });
    connect(m_text, &QLineEdit::returnPressed, find, &QPushButton::click);
    connect(m_prev, &QPushButton::clicked, this, [this] { search(qMax(0, m_offset - ResourceAPI::SearchPageSize)); });
    connect(m_next, &QPushButton::clicked, this, [this] { search(m_more); });
    auto resetPage = [this] {
        m_offset = 0;
        m_more = -1;
        busy(false, tr("Нажмите «Найти», чтобы обновить результаты."));
    };
    connect(m_text, &QLineEdit::textEdited, this, resetPage);
    for (auto* filter : { m_version, m_sort, m_kind })
        connect(filter, &QComboBox::activated, this, resetPage);
}

void MapsPage::setVersions(const QList<QPair<QString, QString>>& list)
{
    const auto selected = m_version->currentData();
    m_version->clear();
    m_version->addItem(tr("Все версии"));
    for (const auto& [version, type] : list)
        if (type == "release")
            m_version->addItem(version, version);
    m_version->setCurrentIndex(qMax(0, m_version->findData(selected)));
}

void MapsPage::busy(bool active, const QString& message)
{
    m_status->setText(message);
    m_controls->setEnabled(!active);
    m_prev->setEnabled(!active && m_offset > 0);
    m_next->setEnabled(!active && m_more >= 0);
    if (m_scroll->widget())
        m_scroll->widget()->setEnabled(!active);
    m_progress->setAmount(0, active ? 0 : 1);
}

void MapsPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!m_connected)
        connectSource();
}

void MapsPage::connectSource()
{
    if (!APPLICATION_DYN || !APPLICATION->capabilities().testFlag(Application::SupportsFlame)) {
        busy(false, tr("Для поиска укажите ключ API CurseForge для Phantom. Он действует до закрытия лаунчера."));
        return;
    }
    busy(true, tr("Загрузка категорий…"));
    auto [job, bytes] = FlameAPI::getCategories(ModPlatform::ResourceType::World);
    if (auto* networkJob = qobject_cast<NetJob*>(job.get()))
        networkJob->setAskRetry(false);
    CatalogRequest::run(this, job, [this, bytes](bool ok) {
        const auto items = QJsonDocument::fromJson(*bytes).object()["data"].toArray();
        m_connected = ok && !items.isEmpty();
        m_kind->clear();
        m_kind->addItem(tr("Все категории"));
        for (const auto& item : items)
            m_kind->addItem(item.toObject()["name"].toString(), item.toObject()["id"].toInt());
        search(0);
    });
}

void MapsPage::search(int offset)
{
    if (!APPLICATION_DYN || !APPLICATION->capabilities().testFlag(Application::SupportsFlame)) {
        connectSource();
        return;
    }
    busy(true, tr("Поиск карт…"));
    auto [request, bytes] = Net::ApiRequest::makeByteArray(Maps::searchUrl(m_text->text(), m_version->currentData().toString(),
        m_kind->currentData().toInt(), m_sort->currentData().toUInt(), offset));
    CatalogRequest::run(this, request, [this, request, bytes, offset](bool ok) {
        const auto response = QJsonDocument::fromJson(*bytes).object();
        if (!ok || !response["data"].isArray()) {
            busy(false, Maps::searchError(request->replyStatusCode()));
            return;
        }
        auto* page = new QWidget;
        page->setObjectName("discoverCanvas");
        auto* list = new QVBoxLayout(page);
        list->setContentsMargins(0, 0, 0, 0);
        for (const auto& item : response["data"].toArray())
            if (item.toObject()["classId"].toInt() == 17 && item.toObject()["id"].toInt() > 0)
                list->addWidget(card(item.toObject()));
        const auto count = list->count();
        list->addStretch();
        m_scroll->setWidget(page);
        m_offset = offset;
        m_more = Maps::nextOffset(response, offset);
        auto message = count ? tr("Карты %1–%2").arg(offset + 1).arg(offset + count) : tr("Карты не найдены.");
        if (!m_connected)
            message += tr(" Категории недоступны.");
        busy(false, message);
    });
}

QWidget* MapsPage::card(const QJsonObject& project)
{
    auto* frame = new QFrame;
    frame->setObjectName("discoverCard");
    frame->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
    auto* row = new QHBoxLayout(frame);
    constexpr int pad = PhantomVisuals::resultPadding;
    row->setContentsMargins(pad, pad, pad, pad);
    row->setSpacing(PhantomVisuals::resultGap);
    auto* cover = new QLabel;
    cover->setObjectName("discoverImage");
    cover->setFixedSize(112, 112);
    cover->setAlignment(Qt::AlignCenter);
    row->addWidget(cover);
    m_discover->loadPackCover(QUrl(project["logo"]["thumbnailUrl"].toString()), cover, [cover](const QPixmap& image) {
        if (!image.isNull())
            cover->setPixmap(image.scaled(cover->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    });
    auto* info = new QVBoxLayout;
    row->addLayout(info, 1);
    info->addWidget(label(project["name"].toString(), "discoverPanelTitle"));
    info->addWidget(label(project["summary"].toString(), "phantomMuted"));
    const auto supported = versions(project);
    auto* metadata = label(tr("%L1 скачиваний · Minecraft %2").arg(project["downloadCount"].toInteger())
        .arg(supported.size() > 90 ? supported.left(87) + "…" : supported), "phantomMuted");
    metadata->setToolTip(supported);
    info->addWidget(metadata);
    auto* actions = new QVBoxLayout;
    row->addLayout(actions);
    auto* more = action(tr("Подробнее"));
    auto* add = action(tr("Установить"), true);
    actions->addWidget(more);
    actions->addWidget(add);
    connect(more, &QPushButton::clicked, frame, [this, project] { details(project); });
    connect(add, &QPushButton::clicked, frame, [this, project] { chooseInstance(project); });
    return frame;
}

void MapsPage::details(const QJsonObject& project)
{
    auto* dialog = sheet(this, project["name"].toString());
    dialog->resize(720, 520);
    QStringList tags;
    for (const auto& author : project["authors"].toArray())
        tags << author.toObject()["name"].toString();
    for (const auto& category : project["categories"].toArray())
        tags << category.toObject()["name"].toString();
    dialog->layout()->addWidget(label(tags.join(" · "), "phantomMuted"));
    dialog->layout()->addWidget(label("Minecraft " + versions(project)));
    auto* body = new QTextBrowser;
    body->setObjectName("discoverAuthorText");
    body->setReadOnly(true);
    body->setPlainText(project["summary"].toString() + tr("\n\nЗагрузка описания…"));
    dialog->layout()->addWidget(body);
    auto* add = action(tr("Установить"), true);
    dialog->layout()->addWidget(add);
    connect(add, &QPushButton::clicked, dialog, [this, dialog, project] {
        dialog->accept();
        chooseInstance(project);
    });
    dialog->open();
    auto [request, bytes] = Net::ApiRequest::makeByteArray(QUrl(BuildConfig.FLAME_BASE_URL +
        QString("/mods/%1/description").arg(project["id"].toInt())));
    CatalogRequest::run(dialog, request, [body, bytes, project](bool ok) {
        const auto html = QJsonDocument::fromJson(*bytes).object()["data"].toString();
        body->setPlainText(ok && !html.isEmpty() ? QTextDocumentFragment::fromHtml(html).toPlainText()
            : project["summary"].toString() + tr("\n\nНе удалось получить полное описание."));
    });
}

void MapsPage::chooseInstance(const QJsonObject& project)
{
    auto* dialog = sheet(this, project["name"].toString());
    auto* instances = combo(tr("Экземпляр Minecraft"));
    auto* model = APPLICATION->instances();
    for (int i = 0; i < model->count(); ++i) {
        auto* instance = model->at(i);
        const auto version = gameVersion(instance);
        if (!version.isEmpty())
            instances->addItem(instance->name() + " · " + version, instance->id());
    }
    dialog->layout()->addWidget(label(tr("Выберите экземпляр Minecraft. При совпадении имён будет создана отдельная копия.")));
    dialog->layout()->addWidget(instances);
    auto* add = action(tr("Проверить версию и установить"), true);
    dialog->layout()->addWidget(add);
    if (!instances->count()) {
        dialog->deleteLater();
        busy(false, tr("Нет доступных экземпляров. Создайте экземпляр Minecraft или закройте игру."));
        return;
    }
    connect(add, &QPushButton::clicked, dialog, [this, dialog, instances, project] {
        const auto id = instances->currentData().toString();
        dialog->accept();
        install(project, id, gameVersion(APPLICATION->instances()->getInstanceById(id)));
    });
    dialog->open();
}

void MapsPage::install(const QJsonObject& project, QString id, QString version, int offset)
{
    if (version.isEmpty()) {
        busy(false, tr("Экземпляр недоступен. Закройте игру и повторите установку."));
        return;
    }
    busy(true, tr("Проверка совместимости с Minecraft %1…").arg(version));
    const auto projectId = project["id"].toInt();
    QUrl url(BuildConfig.FLAME_BASE_URL + QString("/mods/%1/files").arg(projectId));
    QUrlQuery query;
    query.addQueryItem("gameVersion", version);
    query.addQueryItem("index", QString::number(offset));
    query.addQueryItem("pageSize", QString::number(ResourceAPI::SearchPageSize));
    url.setQuery(query);
    auto [request, bytes] = Net::ApiRequest::makeByteArray(url);
    CatalogRequest::run(this, request, [this, bytes, projectId, project, version, id, offset](bool ok) {
        const auto response = QJsonDocument::fromJson(*bytes).object();
        if (!ok || !response["data"].isArray()) {
            busy(false, tr("Не удалось получить файлы CurseForge. Проверьте сеть и ключ API."));
            return;
        }
        const auto file = Maps::compatibleFile(response["data"].toArray(), projectId, version);
        if (file.isEmpty()) {
            const int next = Maps::nextOffset(response, offset);
            if (next >= 0)
                return install(project, id, version, next);
            busy(false, tr("Нет доступного ZIP для Minecraft %1. Выберите другой экземпляр.").arg(version));
            return;
        }
        auto temp = std::make_shared<QTemporaryDir>();
        if (!temp->isValid()) {
            busy(false, tr("Не удалось создать временную папку."));
            return;
        }
        busy(true, tr("Скачивание карты…"));
        const auto path = temp->filePath("map.zip");
        auto download = Net::Request::makeFile(QUrl(file["downloadUrl"].toString()), path);
        for (const auto& hash : file["hashes"].toArray())
            if (hash.toObject()["algo"].toInt() == 1)
                download->addValidator(new Net::ChecksumValidator(QCryptographicHash::Sha1, hash.toObject()["value"].toString()));
        connect(download.get(), &Task::progress, m_progress, &PhantomMotion::ProgressBar::setAmount);
        CatalogRequest::run(this, download, [this, id, version, temp, path, project](bool success) {
            if (!success) {
                busy(false, tr("Скачивание или проверка целостности не удались. Повторите установку."));
                return;
            }
            auto* instance = APPLICATION->instances()->getInstanceById(id);
            if (gameVersion(instance) != version) {
                busy(false, tr("Экземпляр изменён или запущен. Повторите установку."));
                return;
            }
            busy(true, tr("Распаковка и проверка мира…"));
            auto* worker = new QFutureWatcher<Maps::Result>(this);
            connect(worker, &QFutureWatcherBase::finished, this, [this, worker] {
                const auto result = worker->result();
                worker->deleteLater();
                busy(false, result.error.isEmpty() ? tr("Мир установлен в saves/%1").arg(result.folder) : result.error);
            });
            worker->setFuture(QtConcurrent::run([temp, path, saves = instance->worldDir(), title = project["name"].toString()] {
                return Maps::install(path, saves, title);
            }));
        });
    });
}
