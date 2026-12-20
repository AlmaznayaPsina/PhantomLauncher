// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomLibrary.h"
#include "PhantomPackCatalog.h"
#include "modplatform/flame/FlameAPI.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDesktopServices>
#include <QGridLayout>
#include "modplatform/modrinth/ModrinthAPI.h"
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDirListing>
#include <QLocale>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <numbers>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <utility>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "InstanceList.h"
#include "InstanceTask.h"
#include "LaunchController.h"
#include "PhantomVisuals.h"
#include "PhantomMotion.h"
#include "StringUtils.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/auth/AccountList.h"

// A single painter owns the track and fill. No native busy animation or
// QProgressBar style sheet is allowed to paint into the same backing store.
PhantomProgressBar::PhantomProgressBar() : m_motion(new PhantomMotion::Tween(this))
{
    setObjectName("phantomProgress");
    setFixedHeight(8);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        if (m_value < 0) {
            m_left = PhantomMotion::duration(PhantomMotion::progress)
                         ? 0.35 * (1 - std::cos(2 * std::numbers::pi * value.toReal()))
                         : 0.35;
            m_right = m_left + 0.30;
        } else {
            m_left = 0;
            m_right = value.toReal();
        }
        update();
    });
    connect(m_motion, &PhantomMotion::Tween::modeChanged, this, &PhantomProgressBar::sync);
}

void PhantomProgressBar::setValue(int value)
{
    value = std::clamp(value, -1, 1000);
    if (m_value == value)
        return;
    if (m_value < 0)
        m_right = 0;
    m_value = value;
    sync();
}

void PhantomProgressBar::showEvent(QShowEvent*)
{
    sync();
}

void PhantomProgressBar::hideEvent(QHideEvent*)
{
    m_motion->stop();
    m_left = 0;
    m_right = qMax(0, m_value) / 1000.0;
}

void PhantomProgressBar::sync()
{
    if (m_value < 0)
        m_motion->run(0.0, 1.0, 2400, true);
    else
        m_motion->run(m_right, m_value / 1000.0, PhantomMotion::progress);
}

void PhantomProgressBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto inset = 0.5 / devicePixelRatioF();
    const auto track = QRectF(rect()).adjusted(inset, inset, -inset, -inset);
    if (track.isEmpty())
        return;
    const auto radius = std::min(track.height(), track.width()) / 2;
    QPainterPath outline;
    outline.addRoundedRect(track, radius, radius);
    painter.fillPath(outline, QColor("#292832"));
    const auto length = track.width() * (m_right - m_left);
    if (length <= 0)
        return;
    // At very low percentages grow a round dot instead of drawing a tall
    // sliver with square corners. The parent supplies the transparent corners.
    const auto diameter = std::min(length, track.height());
    QRectF fill(track.left() + track.width() * m_left, track.center().y() - diameter / 2, length, diameter);
    painter.setClipPath(outline);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(PhantomVisuals::accent));
    painter.drawRoundedRect(fill, diameter / 2, diameter / 2);
}

namespace {

QString caption(const char* ru, const char* en)
{
    return QString::fromUtf8(PhantomVisuals::russian() ? ru : en);
}

bool downloadingArchive(const QString& status)
{
    const auto prefix = QCoreApplication::translate("InstanceImportTask", "Downloading modpack:\n%1").section("%1", 0, 0).trimmed();
    return !prefix.isEmpty() && status.startsWith(prefix);
}

QString installationStage(Task* task)
{
    const auto status = task->getStatus();
    if (task->getDetails() == QCoreApplication::translate("InstanceTask", "Downloading game files"))
        return caption("Загрузка файлов Minecraft", "Downloading Minecraft files");
    if (downloadingArchive(status))
        return caption("Загрузка архива сборки", "Downloading the modpack archive");
    if (status == QCoreApplication::translate("InstanceImportTask", "Verifying modpack archive") ||
        status == QCoreApplication::translate("InstanceImportTask", "Проверка контрольной суммы сборки Modrinth"))
        return caption("Проверка архива сборки", "Verifying the modpack archive");
    if (status == QCoreApplication::translate("InstanceImportTask", "Extracting modpack"))
        return caption("Распаковка сборки", "Extracting the modpack");
    if (status == QCoreApplication::translate("ModrinthCreationTask", "Downloading mods...") ||
        status == QCoreApplication::translate("FlameCreationTask", "Downloading mods..."))
        return caption("Загрузка модов", "Downloading mods");
    return caption("Подготовка установки", "Preparing the installation");
}

QString playTime(qint64 seconds)
{
    if (seconds < 60)
        return caption("%1 с", "%1 s").arg(QLocale().toString(qMax<qint64>(0, seconds)));
    if (seconds < 3600)
        return caption("%1 мин", "%1 min").arg(QLocale().toString(seconds / 60));
    return caption("%1 ч %2 мин", "%1 h %2 min").arg(QLocale().toString(seconds / 3600), QLocale().toString(seconds / 60 % 60));
}

QStringList readIds(const QVariant& setting)
{
    QStringList ids;
    for (const auto& value : QJsonDocument::fromJson(setting.toString().toUtf8()).array())
        ids.append(value.toString());
    return ids;
}

QString writeIds(const QStringList& ids)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(ids)).toJson(QJsonDocument::Compact));
}

QPushButton* button(const QString& title, bool primary = false)
{
    auto* widget = new PhantomMotion::Button(title);
    widget->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return widget;
}

QString coverFile(const MinecraftInstance& instance)
{
    return QDir(instance.instanceRoot()).filePath(".phantom-cover.png");
}

} // namespace

void PhantomLibrary::requestCover(MinecraftInstance* instance)
{
    const auto id = instance->getManagedPackID();
    const auto type = instance->getManagedPackType();
    const auto key = type + '/' + id;
    if (!m_loadCover || id.isEmpty() || (type != "modrinth" && type != "flame")
        || m_originals.contains(key) || m_pendingCovers.contains(key))
        return;
    if (type == "flame" && APPLICATION_DYN && !APPLICATION->capabilities().testFlag(Application::SupportsFlame))
        return;
    if (const auto* cooldown = m_coverFailures.object(key); cooldown && !cooldown->hasExpired())
        return;
    m_pendingCovers.insert(key);
    const auto complete = [this, key](const QPixmap& image) {
        m_pendingCovers.remove(key);
        if (image.isNull()) {
            m_coverFailures.insert(key, new QDeadlineTimer(5000));
            return;
        }
        m_coverFailures.remove(key);
        m_originals.insert(key, new QPixmap(image));
        for (int row = 0; row < m_list->count(); ++row) {
            auto* item = m_list->item(row);
            auto* installed = m_instances->getInstanceById(item->data(Qt::UserRole).toString());
            if (installed && installed->getManagedPackType() + '/' + installed->getManagedPackID() == key)
                item->setIcon(QIcon(cover(installed)));
        }
        if (auto* installed = selected(); installed && installed->getManagedPackType() + '/' + installed->getManagedPackID() == key)
            refreshDetails();
    };
    m_loadCover(type, id, [library = QPointer<PhantomLibrary>(this), complete](QPixmap image) {
        if (library)
            QTimer::singleShot(0, library.data(), [complete, image = std::move(image)] { complete(image); });
    });
}

QPixmap PhantomLibrary::cover(MinecraftInstance* instance)
{
    const auto path = coverFile(*instance);
    if (!m_custom.contains(path)) {
        QImageReader reader(path);
        if (reader.size().isValid())
            reader.setScaledSize(reader.size().scaled(256, 128, Qt::KeepAspectRatio));
        m_custom.insert(path, QPixmap::fromImage(reader.read()));
    }
    if (!m_custom.value(path).isNull())
        return m_custom.value(path);
    const auto key = instance->iconKey();
    if (APPLICATION_DYN && key != "default" && key != "grass" && key != "modrinth" && key != "flame" && APPLICATION->icons()->getIconIndex(key) >= 0)
        return APPLICATION->icons()->getIcon(key).pixmap(96,96);
    requestCover(instance);
    if (const auto* original = m_originals.object(instance->getManagedPackType() + '/' + instance->getManagedPackID()))
        return *original;
    const auto logo = QIcon(":/phantom.svg").pixmap(48,48);
    return logo.isNull() ? PhantomVisuals::icon(PhantomVisuals::Icon::Library).pixmap(48,48) : logo;
}

PhantomLibrary::PhantomLibrary(InstanceList* instances, SettingsObject* settings, QWidget* parent, CoverLoader coverLoader)
    : QWidget(parent), m_loadCover(std::move(coverLoader)), m_instances(instances), m_settings(settings)
{
    if (!m_loadCover && APPLICATION_DYN) {
        m_loadCover = [this](const QString& type, const QString& id, const std::function<void(QPixmap)>& complete) {
            auto [job, project] = type == "flame" ? FlameAPI::get().getProjectTask(id, false, false)
                                                  : ModrinthAPI::get().getProjectTask(id, false, false);
            auto* lifetime = new QObject(this);
            connect(job.get(), &Task::finished, lifetime, [this, lifetime, job, project, complete] {
                lifetime->deleteLater();
                if (job->wasSuccessful())
                    PhantomPackCatalog::loadCover(*project, this, complete);
                else
                    complete({});
            });
            job->start();
        };
    }
    setObjectName("phantomLibrary");
    m_favorites = readIds(settings->get("PhantomLibraryFavorites"));
    m_order = readIds(settings->get("PhantomLibraryOrder"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 10, 20, 10);
    root->addWidget(PhantomVisuals::label(caption("Библиотека", "Library"), "phantomTitle"));
    m_summary = PhantomVisuals::label({}, "phantomMuted");
    root->addWidget(m_summary);
    auto* columns = new QHBoxLayout;
    root->addLayout(columns, 1);
    auto* left = new QFrame;
    left->setObjectName("phantomPanel");
    auto* listColumn = new QVBoxLayout(left);
    m_search = new QLineEdit;
    m_search->setObjectName("phantomField");
    m_search->setPlaceholderText(caption("Поиск по библиотеке", "Search library"));
    m_search->setAccessibleName(m_search->placeholderText());
    listColumn->addWidget(m_search);
    auto* choices = new QHBoxLayout;
    m_filter = new PhantomVisuals::ComboBox;
    m_filter->setObjectName("phantomField");
    m_filter->addItems({ caption("Все", "All"), caption("Избранное", "Favorites"), caption("Модифицированные", "Modded"),
                         QStringLiteral("Vanilla") });
    m_filter->setAccessibleName(caption("Фильтр", "Filter"));
    m_sort = new PhantomVisuals::ComboBox;
    m_sort->setObjectName("phantomField");
    m_sort->addItems({ caption("Последний запуск", "Last played"), caption("Вручную", "Manual") });
    m_sort->setAccessibleName(caption("Сортировка", "Sort"));
    m_sort->setCurrentIndex(settings->get("PhantomLibraryManualSort").toBool() ? 1 : 0);
    for (auto* combo : { m_filter, m_sort }) {
        choices->addWidget(combo, 1);
    }
    listColumn->addLayout(choices);
    m_list = new QListWidget;
    m_list->setObjectName("phantomLibraryList");
    m_list->setIconSize(QSize(36, 36));
    m_list->setAccessibleName(caption("Установки Minecraft", "Minecraft installations"));
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setDragDropOverwriteMode(false);
    listColumn->addWidget(m_list, 1);
    columns->addWidget(left, 2);

    auto* right = new QFrame;
    right->setObjectName("phantomPanel");
    auto* details = new QVBoxLayout(right);
    auto* scroll = new QScrollArea;
    scroll->setObjectName("phantomLibraryDetailScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    details->addWidget(scroll, 1);
    auto* body = new QWidget;
    body->setObjectName("phantomLibraryDetails");
    auto* content = new QVBoxLayout(body);
    content->setContentsMargins(6,4,6,4);
    content->setSpacing(5);
    auto* heading = new QHBoxLayout;
    m_cover = new QLabel;
    m_cover->setObjectName("phantomLibraryCover");
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setFixedSize(74, 60);
    heading->addWidget(m_cover);
    m_title = PhantomVisuals::label({}, "phantomTitle");
    heading->addWidget(m_title, 1);
    m_folder = button(caption("Папка сборки", "Instance folder"));
    heading->addWidget(m_folder);
    connect(m_folder, &QPushButton::clicked, this, [this] {
        if (auto* inst = selected())
            QDesktopServices::openUrl(QUrl::fromLocalFile(inst->instanceRoot()));
    });
    m_emptyBanner = new PhantomVisuals::Banner;
    m_emptyBanner->setObjectName("phantomLibraryEmptyBanner");
    m_emptyBanner->setProperty("phantomLibraryEmpty", true);
    auto* emptyContent = new QVBoxLayout(m_emptyBanner);
    emptyContent->setContentsMargins(22, 18, 22, 22);
    emptyContent->addStretch();
    auto* emptyTitle = PhantomVisuals::label(caption("У вас пока нет сборок", "You have no modpacks yet"), "phantomTitle");
    emptyTitle->setStyleSheet("color: #E0E0E8;");
    emptyContent->addWidget(emptyTitle);
    auto* discover = button(caption("Перейти в Discover", "Open Discover"), true);
    emptyContent->addWidget(discover, 0, Qt::AlignLeft);
    connect(discover, &QPushButton::clicked, this, &PhantomLibrary::discoverRequested);
    content->addWidget(m_emptyBanner, 1);
    content->addLayout(heading);
    m_tabs = new QTabWidget;
    m_tabs->setObjectName("phantomLibraryTabs");
    auto* overview = new QWidget;
    auto* overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(4, 3, 4, 4);
    overviewLayout->setSpacing(4);
    m_meta = PhantomVisuals::label({}, "phantomMuted");
    overviewLayout->addWidget(m_meta);
    auto* stats = new QGridLayout;
    overviewLayout->addLayout(stats, 1);
    const QStringList titles{caption("Моды", "Mods"), caption("На диске", "On disk"), caption("Состояние", "Status"),
        caption("В игре", "Play time"), caption("Последний запуск", "Last played"), caption("Выделенная память", "Allocated memory")};
    for (int i = 0; i < titles.size(); ++i) {
        auto* card = new QFrame;
        card->setObjectName("phantomMetric");
        card->setMaximumHeight(78);
        auto* stack = new QVBoxLayout(card);
        stack->setContentsMargins(10, 7, 10, 7);
        stack->setSpacing(2);
        stack->addWidget(PhantomVisuals::label(titles.at(i), "phantomMuted"));
        auto* value = PhantomVisuals::label({}, "phantomMuted");
        value->setStyleSheet("font-weight:600; color:#B68BFF;");
        stack->addWidget(value);
        stats->addWidget(card, i/3, i%3);
        stats->setColumnStretch(i%3,1);
        m_stats << value;
    }
    m_tabs->addTab(overview, caption("Обзор", "Overview"));
    for (const auto& title : {caption("Моды", "Mods"), caption("Миры", "Worlds"), caption("Настройки", "Settings")})
        m_tabs->addTab(new QWidget, title);
    content->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this, scroll](int index) {
        scroll->verticalScrollBar()->setValue(0);
        scroll->setVerticalScrollBarPolicy(index == 1 ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
        if (!index) refreshDetails();
        else updatePanel();
    });
    scroll->setWidget(body);
    auto* progressLine = new QHBoxLayout;
    m_status = PhantomVisuals::label({}, "phantomMuted");
    m_status->setObjectName("phantomLaunchStatus");
    m_status->setWordWrap(false);
    progressLine->addWidget(m_status, 1);
    m_progressPercent = PhantomVisuals::label({}, "phantomMuted");
    m_progressPercent->setObjectName("phantomProgressPercent");
    m_progressPercent->setMinimumWidth(44);
    m_progressPercent->setWordWrap(false);
    auto percentPolicy = m_progressPercent->sizePolicy();
    percentPolicy.setRetainSizeWhenHidden(true);
    m_progressPercent->setSizePolicy(percentPolicy);
    m_progressPercent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    progressLine->addWidget(m_progressPercent);
    details->addLayout(progressLine);
    m_progress = new PhantomProgressBar;
    m_progress->hide();
    m_progressPercent->hide();
    details->addWidget(m_progress);
    auto* licensing = new QHBoxLayout;
    m_license = PhantomVisuals::label({}, "phantomMuted");
    licensing->addWidget(m_license, 1);
    m_connectAccount = button(caption("Открыть профиль", "Open profile"));
    licensing->addWidget(m_connectAccount);
    connect(m_connectAccount, &QPushButton::clicked, this, &PhantomLibrary::licenseRequested);
    details->addLayout(licensing);
    auto* controls = new QHBoxLayout;
    m_play = button(caption("Играть", "Play"), true);
    controls->addWidget(m_play, 1);
    m_cancel = button(caption("Остановить", "Stop"));
    controls->addWidget(m_cancel);
    m_favorite = button(caption("В избранное", "Favorite"));
    m_favorite->setCheckable(true);
    controls->addWidget(m_favorite);
    m_actionsButton = button(caption("Действия", "Actions"));
    m_actions = new QMenu(m_actionsButton);
    m_actions->setObjectName("phantomLibraryActions");
    m_actions->addAction(caption("Изменить обложку", "Change cover"), this, &PhantomLibrary::chooseCover);
    m_actions->addAction(caption("Восстановить обложку", "Restore cover"), this, [this] {
        const auto path = coverPath();
        if (!path.isEmpty() && QFile::exists(path) && !QFile::remove(path))
            m_status->setText(caption("Не удалось восстановить обложку.", "Could not restore the cover."));
        else {
            m_custom.remove(path);
            refresh();
        }
    });
    m_actions->addAction(caption("Журнал и диагностика", "Log and diagnostics"), this, &PhantomLibrary::diagnostics);
    auto* technical = m_actions->addMenu(caption("Расширенные инструменты Prism", "Advanced Prism tools"));
    for (const auto& link : QList<QPair<QString,QString>>{
        {caption("Версии и обновления", "Versions and updates"), "version"},
        {caption("Консоль", "Console"), "console"}, {caption("Параметры", "Settings"), "settings"},
        {caption("Миры и наборы данных", "Worlds and data packs"), "worlds"},
        {caption("Зависимости модов", "Mod dependencies"), "mods"}})
        technical->addAction(link.first, this, [this,page=link.second] {
            if (selected()) emit pageRequested(m_selectedId,page);
        });
    m_actions->addSeparator();
    PhantomVisuals::prepareMenu(m_actions);
    connect(m_actionsButton, &QPushButton::clicked, this, [this] {
        const auto position = QPoint(m_actionsButton->width() - m_actions->sizeHint().width(), m_actionsButton->height());
        m_actions->popup(m_actionsButton->mapToGlobal(position));
    });
    controls->addWidget(m_actionsButton);
    details->addLayout(controls);
    columns->addWidget(right, 3);

    connect(m_search, &QLineEdit::textChanged, this, &PhantomLibrary::refresh);
    connect(m_filter, &QComboBox::currentIndexChanged, this, &PhantomLibrary::refresh);
    connect(m_sort, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_settings->set("PhantomLibraryManualSort", index == 1);
        refresh();
    });
    connect(m_list, &QListWidget::currentItemChanged, this, [this](auto* current) {
        m_selectedId = current ? current->data(Qt::UserRole).toString() : QString();
        if (!m_selectedId.isEmpty())
            emit instanceSelected(m_selectedId);
        refreshDetails();
    });
    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, [this] {
        m_order.clear();
        for (int row = 0; row < m_list->count(); ++row)
            m_order.append(m_list->item(row)->data(Qt::UserRole).toString());
        m_settings->set("PhantomLibraryOrder", writeIds(m_order));
        QTimer::singleShot(0, this, &PhantomLibrary::refresh);
    });
    connect(m_play, &QPushButton::clicked, this, [this] {
        if (selected()) {
            m_launchMessage.clear();
            m_inFlightId = m_selectedId;
            emit playRequested(m_selectedId);
            if (!m_controller) m_inFlightId.clear();
            refreshDetails();
        }
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (m_installTask)
            m_installTask->abort();
        else
            emit cancelRequested(m_selectedId);
    });
    connect(m_favorite, &QPushButton::clicked, this, [this](bool checked) {
        if (!selected())
            return;
        m_favorites.removeAll(m_selectedId);
        if (checked)
            m_favorites.append(m_selectedId);
        m_settings->set("PhantomLibraryFavorites", writeIds(m_favorites));
        refresh();
    });
    const auto changed = [this] {
        m_libraryDirty = true;
        if (isVisible() && !m_refreshQueued) {
            m_refreshQueued = true;
            QTimer::singleShot(0, this, [this] {
                m_refreshQueued = false;
                if (isVisible() && m_libraryDirty)
                    refresh();
            });
        }
    };
    connect(instances, &QAbstractItemModel::dataChanged, this, changed);
    const auto listChanged = [this, changed] {
        changed();
        if (isVisible())
            scanSizes();
    };
    connect(instances, &QAbstractItemModel::rowsInserted, this, listChanged);
    connect(instances, &QAbstractItemModel::rowsRemoved, this, listChanged);
    connect(instances, &QAbstractItemModel::modelReset, this, listChanged);
    if (APPLICATION_DYN) {
        connect(APPLICATION, &Application::updateAllowedChanged, this, &PhantomLibrary::refreshLaunch);
        connect(APPLICATION->accounts(), &AccountList::listChanged, this, &PhantomLibrary::refreshLaunch);
        connect(APPLICATION->accounts(), &AccountList::defaultAccountChanged, this, &PhantomLibrary::refreshLaunch);
    }
    m_taskRefresh = new QTimer(this);
    m_taskRefresh->setInterval(1000);
    connect(m_taskRefresh, &QTimer::timeout, this, [this] {
        if (isVisible() && (!m_inFlightId.isEmpty() || m_installTask))
            refreshLaunch();
    });
}

void PhantomLibrary::addInstanceActions(const QList<QAction*>& actions)
{
    m_actions->addActions(actions);
    PhantomVisuals::prepareMenu(m_actions);
}

void PhantomLibrary::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_instances->count() == 0 && !m_bannerRoot.isEmpty())
        m_emptyBanner->setSource(m_bannerRoot, "library_empty", false, false);
    if (m_libraryDirty) {
        refresh();
        scanSizes();
    } else if (!m_coverFailures.isEmpty()) {
        refresh();
    } else {
        refreshLaunch();
    }
}

void PhantomLibrary::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_taskRefresh->stop();
}

void PhantomLibrary::setSelectedInstance(const QString& id)
{
    if (m_selectedId != id) {
        m_selectedId = id;
        m_libraryDirty = true;
        if (isVisible())
            refresh();
    }
}

MinecraftInstance* PhantomLibrary::selected() const
{
    return m_instances->getInstanceById(m_selectedId);
}

void PhantomLibrary::refresh()
{
    m_libraryDirty = false;
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    QList<MinecraftInstance*> entries;
    qint64 duration = 0;
    for (int i = 0; i < m_instances->count(); ++i) {
        auto* instance = m_instances->at(i);
        if (instance->countTimePlayed())
            duration += instance->totalTimePlayed();
        const auto game = instance->getPackProfile()->getComponentVersion("net.minecraft");
        const auto query = m_search->text().trimmed();
        if (!query.isEmpty() && !instance->name().contains(query, Qt::CaseInsensitive) && !game.contains(query, Qt::CaseInsensitive))
            continue;
        const auto* profile = instance->getPackProfile();
        const bool modded = instance->isManagedPack() || !profile->getComponentVersion("net.fabricmc.fabric-loader").isEmpty() ||
                            !profile->getComponentVersion("net.minecraftforge").isEmpty() ||
                            !profile->getComponentVersion("net.neoforged").isEmpty() ||
                            !profile->getComponentVersion("org.quiltmc.quilt-loader").isEmpty();
        const int filter = m_filter->currentIndex();
        if ((filter == 1 && !m_favorites.contains(instance->id())) || (filter == 2 && !modded) || (filter == 3 && modded))
            continue;
        entries.append(instance);
    }
    const bool manual = m_sort->currentIndex() == 1;
    std::stable_sort(entries.begin(), entries.end(), [this, manual](auto* a, auto* b) {
        const bool left = m_favorites.contains(a->id());
        const bool right = m_favorites.contains(b->id());
        if (left != right)
            return left;
        if (manual) {
            const auto first = m_order.indexOf(a->id());
            const auto second = m_order.indexOf(b->id());
            if (first != second)
                return first >= 0 && (second < 0 || first < second);
        }
        if (a->lastLaunch() != b->lastLaunch())
            return a->lastLaunch() > b->lastLaunch();
        return a->name().localeAwareCompare(b->name()) < 0;
    });
    m_list->setDragDropMode(manual && m_filter->currentIndex() == 0 && m_search->text().isEmpty()
                                ? QAbstractItemView::InternalMove : QAbstractItemView::NoDragDrop);
    for (auto* instance : entries) {
        const auto name = m_favorites.contains(instance->id()) ? QStringLiteral("★ ") + instance->name() : instance->name();
        const QIcon icon(cover(instance));
        auto* item = new QListWidgetItem(icon, name, m_list);
        item->setData(Qt::UserRole, instance->id());
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
        item->setSizeHint(QSize(0, 44));
        if (instance->id() == m_selectedId)
            m_list->setCurrentItem(item);
    }
    if (m_installTask) {
        const auto installIcon = APPLICATION_DYN && APPLICATION->icons()->getIconIndex(m_installIcon) >= 0
                                     ? APPLICATION->icons()->getIcon(m_installIcon)
                                     : QIcon::fromTheme("package-x-generic");
        auto* item = new QListWidgetItem(installIcon, m_installName, m_list);
        item->setData(Qt::UserRole, QString::fromLatin1(InstallSelectionId));
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
        item->setSizeHint(QSize(0, 44));
        item->setToolTip(caption("Выполняется установка", "Installation in progress"));
        if (m_selectedId == QString::fromLatin1(InstallSelectionId))
            m_list->setCurrentItem(item);
    }
    if (!m_list->currentItem() && m_list->count())
        m_list->setCurrentRow(0);
    const auto chosen = m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toString() : QString();
    if (chosen != m_selectedId) {
        m_selectedId = chosen;
        if (!chosen.isEmpty())
            emit instanceSelected(chosen);
    }
    qint64 bytes = 0;
    for (auto size : m_sizes)
        bytes += size;
    const auto disk = m_sizes.size() == m_instances->count() ? StringUtils::humanReadableFileSize(static_cast<double>(bytes))
                                                             : caption("подсчёт…", "calculating…");
    m_summary->setText(caption("Установки: %1   ·   В игре: %2   ·   На диске: %3",
                               "Installations: %1   ·   Play time: %2   ·   On disk: %3")
                           .arg(m_instances->count()).arg(playTime(duration), disk));
    refreshDetails();
}

void PhantomLibrary::refreshLaunch()
{
    const bool watch = isVisible() && (!m_inFlightId.isEmpty() || m_installTask);
    if (watch && !m_taskRefresh->isActive())
        m_taskRefresh->start();
    else if (!watch)
        m_taskRefresh->stop();

    auto* instance = selected();
    auto* active = instance;
    auto* task = active ? active->getLaunchTask() : nullptr;
    const bool running = task && task->pid() > 0;
    const bool tracking = m_inFlightId.isEmpty() || m_inFlightId == m_selectedId;
    auto* controller = active ? active->launchController() : nullptr;
    const bool launching = controller && controller->getState() == Task::State::Running && !running && !m_installTask;
    const bool showProgress = m_installTask || launching || (m_progressTask && tracking && !running);
    m_progress->setVisible(showProgress);
    m_progressPercent->setVisible(showProgress && !m_progressPercent->text().isEmpty());
    m_cancel->setVisible(controller != nullptr || m_installTask);
    m_cancel->setEnabled(m_installTask ? m_installTask->canAbort() : controller && controller->canAbort());
    m_cancel->setText(m_installTask ? m_installAction : running ? caption("Остановить", "Stop") : caption("Отменить", "Cancel"));
    bool verifyLicense = false;
    bool firstOfflineLaunch = false;
    if (instance && APPLICATION_DYN) {
        auto* accounts = APPLICATION->accounts();
        const auto account = LaunchController::selectedAccount(accounts, instance);
        const auto mode = LaunchController::initialLaunchMode(account, LaunchMode::Normal);
        verifyLicense = mode == LaunchMode::Demo;
        firstOfflineLaunch = mode == LaunchMode::Offline && instance->lastLaunch() <= 0;
    }
    m_license->setVisible(verifyLicense || firstOfflineLaunch);
    m_connectAccount->setVisible(verifyLicense || firstOfflineLaunch);
    if (verifyLicense)
        m_license->setText(caption("Выберите локальный профиль для установленной игры или подключите Microsoft с лицензией Minecraft.",
                                   "Choose a local profile for an installed game or connect a Microsoft account that owns Minecraft."));
    else if (firstOfflineLaunch)
        m_license->setText(caption("Локальный запуск использует готовые файлы игры. Для их загрузки войдите в Microsoft.",
                                   "Local play uses existing game files. Sign in with Microsoft to download them."));
    m_play->setEnabled(instance && instance->canLaunch() && APPLICATION_DYN && APPLICATION->updatesAreAllowed() && !verifyLicense &&
                       !m_installTask && !controller && !m_transfers);
    auto state = controller ? controller->getStatus() : (m_messageId.isEmpty() || m_messageId == m_selectedId ? m_launchMessage : QString());
    if (m_installTask)
        state = m_progressStatus.isEmpty() ? caption("Подготовка установки…", "Preparing installation…") : m_progressStatus;
    else if (running)
        state = caption("Игра запущена", "Game running");
    else if (launching)
        state = caption("Запуск игры…", "Launching game…");
    else if (m_progressTask && tracking && !m_progressStatus.isEmpty())
        state = m_progressStatus;
    else if (state.isEmpty() && (controller || (instance && instance->isRunning())))
        state = caption("Подготовка запуска…", "Preparing launch…");
    if (instance) {
        m_stats[2]->setText(running ? caption("В игре","Running") :
            controller || instance->isRunning() ? caption("Запуск…","Launching…") :
            instance->hasCrashed() ? caption("Ошибка","Error") :
            instance->canLaunch() ? caption("Готова","Ready") : caption("Недоступна","Unavailable"));
        m_stats[3]->setText(playTime(instance->totalTimePlayed()));
        for (int i=1;i<m_tabs->count();++i)
            m_tabs->widget(i)->setEnabled(!controller && !instance->isRunning() && !m_installTask && !m_transfers);
    }
    state = state.simplified();
    m_status->setVisible(!state.isEmpty());
    auto visibleState = state.section('\n', 0, 0);
    visibleState.remove(QRegularExpression(QStringLiteral("https?://\\S+|(?:[A-Za-z]:)?[/\\\\][^\\s]+\\.[A-Za-z0-9]{1,8}|\\b[^\\s/\\\\]+\\.(?:jar|zip|mrpack|json|exe|dll)\\b"), QRegularExpression::CaseInsensitiveOption));
    visibleState = visibleState.simplified();
    m_status->setToolTip(visibleState);
    m_status->setText(m_status->fontMetrics().elidedText(visibleState, Qt::ElideRight, qMax(180, m_status->width())));
}

bool PhantomLibrary::installationActive() const
{
    return !m_installTask.isNull();
}

void PhantomLibrary::startInstallation(Task* task, const QString& name, const QString& version, const QString& icon, InstanceTask* source)
{
    m_messageId.clear();
    m_installTask = task;
    m_installName = name.isEmpty() ? caption("Новая сборка", "New modpack") : name;
    m_installVersion = version;
    m_installIcon = icon;
    m_installGame.clear();
    m_installLoader.clear();
    m_selectedId = QString::fromLatin1(InstallSelectionId);
    task->setParent(this);
    m_launchMessage.clear();
    m_installAction = caption("Отменить", "Cancel");
    connect(task, &Task::abortButtonTextChanged, this, [this](const QString& text) {
        m_installAction = PhantomVisuals::cancelButtonText(text);
        refreshLaunch();
    });
    connect(task, &Task::abortStatusChanged, this, &PhantomLibrary::refreshLaunch);
    if (source) {
        connect(source, &InstanceTask::installationMetadataChanged, this, [this](const QString& game, const QString& loader) {
            m_installGame = game;
            m_installLoader = loader;
            refreshDetails();
        });
    }
    connect(task, &Task::finished, this, [this, task] {
        const bool installed = task->wasSuccessful();
        if (installed) {
            m_launchMessage.clear();
        } else if (task->getState() == Task::State::AbortedByUser) {
            m_launchMessage = caption("Установка отменена", "Installation cancelled");
        } else {
            m_launchMessage = caption("Ошибка установки: %1", "Installation error: %1").arg(task->failReason());
        }
        m_installTask.clear();
        m_installName.clear();
        m_installVersion.clear();
        m_installIcon.clear();
        m_installGame.clear();
        m_installLoader.clear();
        if (m_selectedId == QString::fromLatin1(InstallSelectionId)) {
            m_selectedId = InstanceList::committedInstanceId(task);
            if (!m_selectedId.isEmpty())
                emit instanceSelected(m_selectedId);
        }
        setProgressTask(nullptr);
        task->deleteLater();
        refresh();
    });
    setProgressTask(task);
    refresh();
    QMetaObject::invokeMethod(task, &Task::start, Qt::QueuedConnection);
}

void PhantomLibrary::watchLaunch(LaunchController* controller)
{
    if (m_controller)
        disconnect(m_controller,nullptr,this,nullptr);
    m_controller = controller;
    if (controller->instance())
        m_inFlightId = controller->id();
    m_messageId = m_inFlightId;
    m_launchMessage.clear();
    connect(controller, &LaunchController::progressTaskChanged, this, [this](Task* task) {
        if (!m_installTask) setProgressTask(task);
    });
    connect(controller, &Task::succeeded, this, [this] { m_launchMessage = caption("Игра завершена","Game closed"); });
    connect(controller, &Task::failed, this, [this](const QString& reason) {
        m_launchMessage = caption("Ошибка запуска: %1", "Launch error: %1").arg(reason);
    });
    connect(controller, &Task::aborted, this, [this] {
        m_launchMessage = caption("Запуск отменён", "Launch cancelled");
    });
    connect(controller, &Task::finished, this, [this] {
        m_inFlightId.clear();
        if (!m_installTask) setProgressTask(nullptr);
        QTimer::singleShot(0, this, [this] { refresh(); scanSizes(); });
    });
    connect(controller, &Task::status, this, &PhantomLibrary::refreshLaunch);
    connect(controller, &Task::abortStatusChanged, this, &PhantomLibrary::refreshLaunch);
    refreshLaunch();
}

void PhantomLibrary::setProgressTask(Task* task)
{
    if (m_progressTask)
        disconnect(m_progressTask, nullptr, this, nullptr);
    m_progressTask = task;
    m_stepProgress = false;
    m_progressStatus.clear();
    m_progress->setValue(-1);
    m_progressPercent->clear();
    const auto setAmount = [this](qint64 completed, qint64 total) {
        if (total <= 0 || completed >= total) {
            m_progress->setValue(-1);
            m_progressPercent->clear();
            return;
        }
        const auto ratio = std::clamp(static_cast<double>(completed) / static_cast<double>(total), 0.0, 1.0);
        m_progress->setValue(static_cast<int>(1000 * ratio));
        m_progressPercent->setText(QStringLiteral("%1%").arg(static_cast<int>(100 * ratio)));
    };
    if (task) {
        if (task == m_installTask) {
            const auto update = [this, task, setAmount](qint64 completed, qint64 total) {
                m_progressStatus = installationStage(task);
                setAmount(completed, total);
                refreshLaunch();
            };
            const auto describe = [this, task, update] {
                if (m_stepProgress && task->getDetails() == QCoreApplication::translate("InstanceTask", "Downloading game files"))
                    return;
                if (!m_progressStatus.startsWith(installationStage(task))) {
                    m_stepProgress = false;
                    update(0, 0);
                }
            };
            connect(task, &Task::status, this, describe);
            connect(task, &Task::details, this, [this, task, describe] {
                if (task->getDetails() == QCoreApplication::translate("InstanceTask", "Downloading game files"))
                    m_stepProgress = false;
                describe();
            });
            connect(task, &Task::progress, this, [this, update](qint64 completed, qint64 total) {
                if (!m_stepProgress)
                    update(completed, total);
            });
            connect(task, &Task::stepProgress, this, [this, task, update](const TaskStepProgress& step) {
                if (task->getDetails() == QCoreApplication::translate("InstanceTask", "Downloading game files")) {
                    QString stage;
                    if (step.status == QCoreApplication::translate("LibrariesTask", "Downloading required library files..."))
                        stage = caption("Библиотеки", "Libraries");
                    else if (step.status == QCoreApplication::translate("AssetUpdateTask", "Updating assets index..."))
                        stage = caption("Индекс ресурсов", "Asset index");
                    else if (step.status.startsWith(QCoreApplication::translate("AssetUpdateTask", "Getting the asset files from %1...").section("%1", 0, 0)))
                        stage = caption("Ресурсы", "Assets");
                    if (!stage.isEmpty() && step.state == TaskStepState::Running) {
                        m_stepProgress = true;
                        update(step.current, step.total);
                        m_progressStatus.replace(0, installationStage(task).size(), stage);
                        refreshLaunch();
                    }
                } else if (step.state == TaskStepState::Running && downloadingArchive(task->getStatus())) {
                    m_stepProgress = true;
                    update(step.current, step.total);
                }
            });
            update(0, 0);
            return;
        }
        connect(task, &Task::finished, this, [this,task] {
            if (m_progressTask == task) setProgressTask(nullptr);
        });
        const auto update = [this, setAmount](qint64 completed, qint64 total) {
            setAmount(completed, total);
            refreshLaunch();
        };
        const auto describe = [this, task] {
            const auto stage = task->getStatus().isEmpty() ? task->getDetails() : task->getStatus();
            m_progressStatus = stage.section('\n', 0, 0);
            m_progressStatus.remove(QRegularExpression(QStringLiteral("https?://\\S+|(?:[A-Za-z]:)?[/\\\\][^\\s]+\\.[A-Za-z0-9]{1,8}|\\b[^\\s/\\\\]+\\.(?:jar|zip|mrpack|json|exe|dll)\\b"), QRegularExpression::CaseInsensitiveOption));
            m_progressStatus = m_progressStatus.simplified();
            refreshLaunch();
        };
        connect(task, &Task::progress, this, [this, update](qint64 completed, qint64 total) {
            if (!m_stepProgress)
                update(completed, total);
        });
        connect(task, &Task::status, this, describe);
        connect(task, &Task::details, this, describe);
        connect(task, &Task::stepProgress, this, [this, update](const TaskStepProgress& step) {
            if (step.state != TaskStepState::Running)
                return;
            m_stepProgress = true;
            update(step.current, step.total);
            m_progressStatus = step.details.isEmpty() ? step.status : step.details;
            refreshLaunch();
        });
        if (task->getProgress() > 0)
            update(task->getProgress(), task->getTotalProgress());
        describe();
    } else {
        refreshLaunch();
    }
}

void PhantomLibrary::setBannerRoot(const QString& dataRoot)
{
    if (!dataRoot.isEmpty())
        m_bannerRoot = QDir(dataRoot).filePath("banners");
}

void PhantomLibrary::updatePanel()
{
    auto* instance = selected();
    if (m_bound != instance || !instance) {
        m_bound = instance;
        for (int i=1;i<m_tabs->count();++i) {
            auto* host = m_tabs->widget(i);
            if (!host->layout()) {
                auto* layout = new QVBoxLayout(host);
                layout->setContentsMargins(8,8,8,8);
            }
            if (auto* item = host->layout()->takeAt(0)) {
                item->widget()->hide();
                item->widget()->deleteLater();
                delete item;
            }
        }
    }
    int index = m_tabs->currentIndex();
    // Hidden settings must not force scrolling on the shorter pages.
    for (int i=0;i<m_tabs->count();++i)
        m_tabs->widget(i)->setSizePolicy(QSizePolicy::Ignored, i==index ? QSizePolicy::Preferred : QSizePolicy::Ignored);
    m_tabs->updateGeometry();
    if (!instance || index <= 0) return;
    auto* layout = m_tabs->currentWidget()->layout();
    if (layout && !layout->count())
        layout->addWidget(index == 1 ? resourcePanel(instance) : index == 2 ? worldPanel(instance) : settingsPanel(instance));
}

void PhantomLibrary::refreshDetails()
{
    refreshLaunch();
    auto* instance = selected();
    m_favorite->setEnabled(instance != nullptr);
    m_favorite->setChecked(m_favorites.contains(m_selectedId));
    m_favorite->setText(m_favorite->isChecked() ? caption("В избранном", "Favorited") : caption("В избранное", "Favorite"));
    const bool installing = m_installTask && m_selectedId == QString::fromLatin1(InstallSelectionId);
    m_tabs->setVisible(instance != nullptr || installing);
    if (installing && m_tabs->currentIndex() != 0)
        m_tabs->setCurrentIndex(0);
    for (int i = 1; i < m_tabs->count(); ++i)
        m_tabs->setTabEnabled(i, !installing);
    m_cover->setVisible(instance != nullptr || installing);
    m_actionsButton->setEnabled(instance != nullptr);
    const bool empty = m_instances->count() == 0 && !m_installTask;
    m_emptyBanner->setVisible(empty);
    m_folder->setVisible(instance);
    updatePanel();
    m_title->setVisible(!empty);
    if (empty && isVisible() && !m_bannerRoot.isEmpty())
        m_emptyBanner->setSource(m_bannerRoot, "library_empty", false, false);
    if (!instance && installing) {
        // The panel is shared with the last selected installed instance.
        for (auto* metric : m_stats)
            metric->setText(QStringLiteral("—"));
        m_stats[2]->setText(caption("Устанавливается", "Installing"));
        const auto installIcon = APPLICATION_DYN && APPLICATION->icons()->getIconIndex(m_installIcon) >= 0
                                     ? APPLICATION->icons()->getIcon(m_installIcon)
                                     : QIcon::fromTheme("package-x-generic");
        m_cover->setPixmap(installIcon.pixmap(74, 74));
        m_title->setText(m_installName);
        QStringList metadata;
        if (!m_installGame.isEmpty())
            metadata.append(QStringLiteral("Minecraft ") + m_installGame);
        if (!m_installLoader.isEmpty())
            metadata.append(m_installLoader);
        if (!m_installVersion.isEmpty())
            metadata.append(m_installVersion);
        metadata.append(caption("Устанавливается", "Installing"));
        m_meta->setText(metadata.join(QStringLiteral(" · ")));
        m_status->setVisible(true);
        return;
    }
    if (!instance) {
        m_cover->clear();
        m_title->setText(caption("Выбери установку", "Select an installation"));
        m_meta->clear();
        return;
    }
    auto cover = this->cover(instance);
    m_cover->setFixedWidth(cover.width() > cover.height()*2 ? 150 : 74);
    if (cover.width() > m_cover->width() || cover.height() > m_cover->height())
        cover = cover.scaled(m_cover->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_cover->setPixmap(cover);
    m_title->setText(instance->name());
    const auto* profile = instance->getPackProfile();
    QStringList components{ QStringLiteral("Minecraft ") + profile->getComponentVersion("net.minecraft") };
    for (const auto& pair : { qMakePair("Forge", "net.minecraftforge"), qMakePair("Fabric", "net.fabricmc.fabric-loader"),
                              qMakePair("NeoForge", "net.neoforged"), qMakePair("Quilt", "org.quiltmc.quilt-loader") }) {
        const auto version = profile->getComponentVersion(pair.second);
        if (!version.isEmpty())
            components.append(QString(pair.first) + " " + version);
    }
    const auto files = QDir(instance->modsRoot()).entryList({ "*.jar", "*.jar.disabled" }, QDir::Files).size();
    const auto last = instance->lastLaunch() > 0
        ? QLocale().toString(QDateTime::fromMSecsSinceEpoch(instance->lastLaunch()), QLocale::ShortFormat)
        : caption("ещё не запускалась", "never launched");
    const auto disk = m_sizes.contains(instance->id()) ? StringUtils::humanReadableFileSize(static_cast<double>(m_sizes.value(instance->id())))
                                                       : caption("подсчёт…", "calculating…");
    auto java = instance->settings()->get("JavaVersion").toString();
    if (java.isEmpty()) java = caption("версия не определена", "version unknown");
    m_meta->setText(components.join(QStringLiteral(" · ")) + "   ·   Java " + java);
    m_stats[0]->setText(QString::number(files));
    m_stats[1]->setText(disk);
    m_stats[4]->setText(last);
    m_stats[5]->setText(QString::number(instance->settings()->get("MaxMemAlloc").toInt()) + caption(" МиБ", " MiB"));
}

void PhantomLibrary::scanSizes()
{
    if (m_scanning) {
        m_scanAgain = true;
        return;
    }
    QHash<QString, QString> roots;
    for (int i = 0; i < m_instances->count(); ++i) {
        auto* instance = m_instances->at(i);
        roots.insert(instance->id(), instance->instanceRoot());
    }
    m_scanning = true;
    auto* watcher = new QFutureWatcher<QHash<QString, qint64>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        m_sizes = watcher->result();
        watcher->deleteLater();
        m_scanning = false;
        if (isVisible())
            refresh();
        if (std::exchange(m_scanAgain, false))
            scanSizes();
    });
    watcher->setFuture(QtConcurrent::run([roots] {
        QHash<QString, qint64> sizes;
        for (auto it = roots.cbegin(); it != roots.cend(); ++it) {
            qint64 bytes = 0;
            using Flag = QDirListing::IteratorFlag;
            for (const auto& entry : QDirListing(it.value(), Flag::FilesOnly | Flag::IncludeHidden | Flag::Recursive))
                if (!entry.isSymLink())
                    bytes += entry.size();
            sizes.insert(it.key(), bytes);
        }
        return sizes;
    }));
}

QString PhantomLibrary::coverPath() const
{
    const auto* instance = selected();
    return instance ? coverFile(*instance) : QString();
}

void PhantomLibrary::chooseCover()
{
    const auto target = coverPath();
    if (target.isEmpty())
        return;
    const auto source = QFileDialog::getOpenFileName(this, caption("Обложка установки", "Installation cover"), {},
                                                     "Images (*.png *.jpg *.jpeg *.webp)");
    if (source.isEmpty())
        return;
    QImageReader reader(source);
    reader.setAutoTransform(true);
    const auto original = reader.size();
    if (original.isValid())
        reader.setScaledSize(original.scaled(1600, 1600, Qt::KeepAspectRatio));
    const auto image = reader.read();
    if (image.isNull()) {
        m_status->setText(caption("Изображение не читается.", "Could not read the image."));
        return;
    }
    const auto crop = PhantomVisuals::Banner::sourceRect(image.size(), QSize(840, 272), { 0.5, 0.5 });
    const auto cover = image.copy(crop.toAlignedRect()).scaled(840, 272, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QDialog preview(this);
    preview.setWindowTitle(caption("Предпросмотр кадрирования", "Crop preview"));
    auto* layout = new QVBoxLayout(&preview);
    auto* shot = new QLabel;
    shot->setPixmap(QPixmap::fromImage(cover.scaled(540, 175, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    layout->addWidget(shot);
    auto* save = button(caption("Сохранить обложку", "Save cover"), true);
    layout->addWidget(save);
    connect(save, &QPushButton::clicked, &preview, &QDialog::accept);
    if (preview.exec() != QDialog::Accepted)
        return;
    QSaveFile output(target);
    if (output.open(QIODevice::WriteOnly) && cover.save(&output, "PNG") && output.commit()) {
        m_custom.remove(target);
        refresh();
    }
    else
        m_status->setText(caption("Не удалось сохранить обложку.", "Could not save the cover."));
}
