// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomLibrary.h"

#include <QAbstractItemView>
#include <QComboBox>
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
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <utility>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "InstanceList.h"
#include "LaunchController.h"
#include "MMCTime.h"
#include "PhantomVisuals.h"
#include "StringUtils.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"

namespace {

QString caption(const char* ru, const char* en)
{
    const bool russian = APPLICATION_DYN ? APPLICATION->settings()->get("Language").toString().startsWith("ru")
                                        : QLocale::system().language() == QLocale::Russian;
    return QString::fromUtf8(russian ? ru : en);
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
    auto* widget = new QPushButton(title);
    widget->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return widget;
}

QString coverFile(const MinecraftInstance& instance)
{
    return QDir(instance.instanceRoot()).filePath(".phantom-cover.png");
}

QPixmap coverPixmap(const MinecraftInstance& instance)
{
    QImageReader reader(coverFile(instance));
    const auto picture = reader.read();
    return picture.isNull() ? APPLICATION->icons()->getIcon(instance.iconKey()).pixmap(96, 96) : QPixmap::fromImage(picture);
}

}  // namespace

PhantomLibrary::PhantomLibrary(InstanceList* instances, SettingsObject* settings, QWidget* parent)
    : QWidget(parent), m_instances(instances), m_settings(settings)
{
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
    m_filter = new QComboBox;
    m_filter->setObjectName("phantomField");
    m_filter->addItems({ caption("Все", "All"), caption("Избранное", "Favorites"), caption("Модифицированные", "Modded"),
                         QStringLiteral("Vanilla") });
    m_filter->setAccessibleName(caption("Фильтр", "Filter"));
    m_sort = new QComboBox;
    m_sort->setObjectName("phantomField");
    m_sort->addItems({ caption("Последний запуск", "Last played"), caption("Вручную", "Manual") });
    m_sort->setAccessibleName(caption("Сортировка", "Sort"));
    m_sort->setCurrentIndex(settings->get("PhantomLibraryManualSort").toBool() ? 1 : 0);
    for (auto* combo : { m_filter, m_sort }) {
        PhantomVisuals::roundPopup(combo->view()->window(), 8);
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
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    details->addWidget(scroll, 1);
    auto* body = new QWidget;
    body->setObjectName("phantomLibraryDetails");
    auto* content = new QVBoxLayout(body);
    m_cover = new QLabel;
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setMinimumHeight(136);
    content->addWidget(m_cover);
    m_title = PhantomVisuals::label({}, "phantomTitle");
    content->addWidget(m_title);
    m_meta = PhantomVisuals::label({}, "phantomMuted");
    content->addWidget(m_meta);
    m_detailActions = new QWidget;
    auto* tabs = new QVBoxLayout(m_detailActions);
    tabs->setContentsMargins(0, 0, 0, 0);
    const auto addPage = [&](const QString& name, const QString& page) {
        auto* open = button(name);
        tabs->addWidget(open);
        connect(open, &QPushButton::clicked, this, [this, page] {
            if (selected())
                emit pageRequested(m_selectedId, page);
        });
    };
    addPage(caption("Моды", "Mods"), "mods");
    addPage(caption("Шейдеры", "Shaders"), "shaderpacks");
    addPage(caption("Ресурс-паки", "Resource packs"), "resourcepacks");
    addPage(caption("Миры", "Worlds"), "worlds");
    addPage(caption("Настройки установки", "Instance settings"), "settings");
    content->addWidget(m_detailActions);
    content->addStretch();
    scroll->setWidget(body);
    m_status = PhantomVisuals::label({}, "phantomMuted");
    details->addWidget(m_status);
    auto* controls = new QHBoxLayout;
    m_play = button(caption("Играть", "Play"), true);
    controls->addWidget(m_play, 1);
    m_cancel = button(caption("Остановить", "Stop"));
    controls->addWidget(m_cancel);
    m_favorite = button(caption("В избранное", "Favorite"));
    m_favorite->setCheckable(true);
    controls->addWidget(m_favorite);
    auto* extra = button(caption("Действия", "Actions"));
    m_actions = new QMenu(extra);
    m_actions->addAction(caption("Изменить обложку", "Change cover"), this, &PhantomLibrary::chooseCover);
    m_actions->addAction(caption("Восстановить обложку", "Restore cover"), this, [this] {
        const auto path = coverPath();
        if (!path.isEmpty() && QFile::exists(path) && !QFile::remove(path))
            m_status->setText(caption("Не удалось восстановить обложку.", "Could not restore the cover."));
        else
            refreshDetails();
    });
    m_actions->addAction(caption("Версии и обновления", "Versions and updates"), this, [this] {
        if (selected())
            emit pageRequested(m_selectedId, "version");
    });
    m_actions->addAction(caption("Журнал и диагностика", "Log and diagnostics"), this, [this] {
        if (selected())
            emit pageRequested(m_selectedId, "console");
    });
    m_actions->addSeparator();
    extra->setMenu(m_actions);
    controls->addWidget(extra);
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
            m_inFlightId = m_selectedId;
            emit playRequested(m_selectedId);
            refreshDetails();
        }
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] { emit cancelRequested(m_inFlightId); });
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
        if (isVisible() && !m_refreshQueued) {
            m_refreshQueued = true;
            QTimer::singleShot(0, this, [this] {
                m_refreshQueued = false;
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
    if (APPLICATION_DYN)
        connect(APPLICATION, &Application::updateAllowedChanged, this, &PhantomLibrary::refreshLaunch);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible() && !m_inFlightId.isEmpty())
            refreshLaunch();
    });
    timer->start(1000);
}

void PhantomLibrary::addInstanceActions(const QList<QAction*>& actions)
{
    m_actions->addActions(actions);
    PhantomVisuals::prepareMenu(m_actions);
}

void PhantomLibrary::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
    scanSizes();
}

void PhantomLibrary::setSelectedInstance(const QString& id)
{
    if (m_selectedId != id) {
        m_selectedId = id;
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
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    QList<MinecraftInstance*> entries;
    qint64 duration = 0;
    for (int i = 0; i < m_instances->count(); ++i) {
        auto* instance = m_instances->at(i);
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
        auto* item = new QListWidgetItem(APPLICATION->icons()->getIcon(instance->iconKey()), name, m_list);
        item->setData(Qt::UserRole, instance->id());
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
        item->setSizeHint(QSize(0, 44));
        if (instance->id() == m_selectedId)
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
                           .arg(m_instances->count()).arg(Time::humanReadableDuration(static_cast<double>(duration)), disk));
    refreshDetails();
}

void PhantomLibrary::refreshLaunch()
{
    auto* instance = selected();
    auto* active = m_instances->getInstanceById(m_inFlightId);
    auto* controller = active ? active->launchController() : nullptr;
    m_cancel->setVisible(controller != nullptr);
    m_cancel->setEnabled(controller && controller->canAbort());
    m_play->setEnabled(instance && instance->canLaunch() && APPLICATION_DYN && APPLICATION->updatesAreAllowed());
    if (!controller)
        m_inFlightId.clear();
    auto* task = active ? active->getLaunchTask() : (instance ? instance->getLaunchTask() : nullptr);
    auto state = controller ? controller->getStatus() : QString();
    if (task && task->pid() > 0)
        state = caption("Игра запущена", "Game running");
    else if (state.isEmpty() && (controller || (instance && instance->isRunning())))
        state = caption("Подготовка запуска…", "Preparing launch…");
    m_status->setText(state);
}

void PhantomLibrary::refreshDetails()
{
    refreshLaunch();
    auto* instance = selected();
    m_favorite->setEnabled(instance != nullptr);
    m_favorite->setChecked(m_favorites.contains(m_selectedId));
    m_favorite->setText(m_favorite->isChecked() ? caption("В избранном", "Favorited") : caption("В избранное", "Favorite"));
    m_detailActions->setVisible(instance != nullptr);
    m_actions->setEnabled(instance != nullptr);
    if (!instance) {
        m_cover->clear();
        m_title->setText(caption("Выбери установку", "Select an installation"));
        m_meta->clear();
        return;
    }
    m_cover->setPixmap(coverPixmap(*instance).scaled(qMax(100, m_cover->width()), 136, Qt::KeepAspectRatio, Qt::SmoothTransformation));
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
    m_meta->setText(components.join(QStringLiteral(" · ")) + "\n" +
                    caption("Файлы модов: %1  ·  На диске: %2\nВ игре: %3  ·  Последний запуск: %4\nПамять: до %5 МиБ\nJava: %6",
                            "Mod files: %1  ·  On disk: %2\nPlay time: %3  ·  Last played: %4\nMemory: up to %5 MiB\nJava: %6")
                        .arg(files).arg(disk, Time::humanReadableDuration(static_cast<double>(instance->totalTimePlayed())), last)
                        .arg(instance->settings()->get("MaxMemAlloc").toInt())
                        .arg(instance->settings()->get("JavaPath").toString().isEmpty() ? caption("Автовыбор", "Automatic")
                                                                                       : instance->settings()->get("JavaPath").toString()));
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
    if (output.open(QIODevice::WriteOnly) && cover.save(&output, "PNG") && output.commit())
        refreshDetails();
    else
        m_status->setText(caption("Не удалось сохранить обложку.", "Could not save the cover."));
}
