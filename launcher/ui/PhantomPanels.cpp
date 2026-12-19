// Modified by Phantom Launcher on 2026-12-19.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomMotion.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSignalBlocker>
#include <QSlider>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QTreeView>
#include "Application.h"
#include "HardwareInfo.h"
#include "PhantomLibrary.h"
#include "PhantomVisuals.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "settings/SettingsObject.h"
#include "tasks/ConcurrentTask.h"
#include "ui/MultiDecorationItemDelegate.h"
#include "ui/dialogs/ProgressDialog.h"
#include "ui/dialogs/ResourceDownloadDialog.h"
#include "ui/dialogs/ResourceUpdateDialog.h"

namespace {
QString local(const char* ru, const char* en)
{
    return QString::fromUtf8(PhantomVisuals::russian() ? ru : en);
}

QPushButton* actionButton(QBoxLayout* row, const QString& text)
{
    auto* button = new PhantomMotion::Button(text);
    button->setObjectName("phantomSecondary");
    row->addWidget(button);
    return button;
}

void notice(QWidget* parent, const QString& text)
{
    PhantomVisuals::confirm(parent, "Phantom", text, "OK", false);
}

// Show file availability explicitly. In-game selection is owned by Minecraft.
class LibraryResources final : public QSortFilterProxyModel {
   public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    int kind = 0;
    QVariant data(const QModelIndex& idx, int role) const override
    {
        if (idx.column() == 0) {
            if (role == Qt::CheckStateRole)
                return {};
            if (role == Qt::DisplayRole) {
                auto* model = static_cast<ResourceFolderModel*>(sourceModel());
                return model->at(mapToSource(idx).row()).enabled() ? (kind ? local("Доступен", "Available") : local("Вкл.", "On"))
                                                                   : local("Выкл.", "Off");
            }
        }
        auto value=QSortFilterProxyModel::data(idx,role);
        if (role==Qt::DisplayRole && idx.column()>=2 && (value.toString()==QObject::tr("Unknown") || value.toString()=="Unknown"))
            return QString("—");
        return value;
    }
    Qt::ItemFlags flags(const QModelIndex& idx) const override
    {
        return QSortFilterProxyModel::flags(idx) & ~(Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
    }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
            if (section == 0)
                return local("Файл", "File");
            if (section == 1)
                return local("Название", "Name");
            if (section == 2)
                return local("Версия", "Version");
            return local("Источник", "Source");
        }
        return QSortFilterProxyModel::headerData(section, orientation, role);
    }
};

void catalog(QWidget* parent, MinecraftInstance* instance, ResourceFolderModel* model, int kind, bool update)
{
    using ResourceDownload::ResourceDownloadDialog;
    ConcurrentTask tasks(local("Загрузка", "Download"), APPLICATION->settings()->get("NumberOfConcurrentDownloads").toInt());
    if (!kind && !instance->getPackProfile()->getModLoaders().has_value()) {
        notice(parent, local("Сначала установите загрузчик модов в разделе версий.", "Install a mod loader in Versions first."));
        return;
    }
    if (update) {
        if (APPLICATION->settings()->get("ModMetadataDisabled").toBool()) {
            notice(parent, local("Для проверки нужны метаданные модов.", "Enable mod metadata to check for updates."));
            return;
        }
        auto resources = model->allResources();
        if (resources.empty()) {
            notice(parent, local("Нет файлов для проверки.", "No files to check."));
            return;
        }
        ResourceUpdateDialog dialog(parent, instance, model, resources, false,
                                    kind ? QList<ModPlatform::ModLoaderType>{} : instance->getPackProfile()->getModLoadersList());
        dialog.checkCandidates();
        if (dialog.aborted())
            return;
        if (dialog.noUpdates()) {
            notice(parent, local("Доступных обновлений не найдено.", "No updates found."));
            return;
        }
        if (!dialog.exec())
            return;
        for (const auto& task : dialog.getTasks())
            tasks.addTask(task);
    } else {
        std::unique_ptr<ResourceDownloadDialog> dialog(kind == 0   ? ResourceDownloadDialog::createMod(parent, model, instance)
                                                       : kind == 1 ? ResourceDownloadDialog::createShaderPack(parent, model, instance)
                                                                   : ResourceDownloadDialog::createResourcePack(parent, model, instance));
        if (!dialog->exec())
            return;
        for (const auto& task : dialog->getTasks())
            tasks.addTask(task);
    }
    ProgressDialog progress(parent);
    progress.execWithTask(&tasks);
    if (!tasks.wasSuccessful() && !tasks.failReason().isEmpty())
        notice(parent, tasks.failReason());
    if (!tasks.warnings().isEmpty())
        notice(parent, tasks.warnings().join('\n'));
    model->update();
}
}  // namespace

QWidget* PhantomLibrary::resourcePanel(MinecraftInstance* instance)
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* top = new QHBoxLayout;
    layout->addLayout(top);
    auto* type = new QComboBox;
    type->setObjectName("phantomField");
    type->addItems({ local("Моды", "Mods"), local("Шейдеры", "Shaders"), local("Ресурспаки", "Resource packs") });
    PhantomVisuals::prepareComboBox(type, true);
    top->addWidget(type);
    auto* search = new QLineEdit;
    search->setObjectName("phantomField");
    search->setPlaceholderText(local("Поиск по названию", "Search by name"));
    top->addWidget(search, 1);
    auto* add = actionButton(top, local("Добавить", "Add"));
    auto* more = actionButton(top, "•••");
    auto* menu = new QMenu(more);
    auto* import = menu->addAction(local("Импорт файла", "Import file"));
    auto* update = menu->addAction(local("Проверить обновления", "Check for updates"));
    auto* folder = menu->addAction(local("Открыть папку", "Open folder"));
    auto* reload = menu->addAction(local("Обновить список", "Refresh list"));
    PhantomVisuals::prepareMenu(menu);
    connect(more, &QPushButton::clicked, page, [=] { menu->popup(more->mapToGlobal(QPoint(0, more->height()))); });
    auto* hint = PhantomVisuals::label(
        local("Файл доступен для выбора. Активный набор выбирается в Minecraft.", "Available files can be selected in Minecraft."),
        "phantomMuted");
    layout->addWidget(hint);
    auto* tree = new QTreeView;
    tree->setObjectName("phantomFiles");
    tree->setRootIsDecorated(false);
    tree->setUniformRowHeights(true);
    tree->setMinimumHeight(100);
    tree->setMaximumHeight(140);
    tree->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tree->setItemDelegate(new MultiDecorationItemDelegate(tree));
    tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto* proxy = new LibraryResources(tree);
    tree->setModel(proxy);
    layout->addWidget(tree, 1);
    auto* bottom = new QHBoxLayout;
    layout->addLayout(bottom);
    auto* count = PhantomVisuals::label({}, "phantomMuted");
    bottom->addWidget(count, 1);
    auto* toggle = actionButton(bottom, local("Вкл. / выкл.", "Toggle"));
    auto* remove = actionButton(bottom, local("Удалить", "Delete"));
    auto model = [proxy] { return static_cast<ResourceFolderModel*>(proxy->sourceModel()); };
    auto index = [=] { return proxy->mapToSource(tree->currentIndex().siblingAtColumn(0)); };
    auto changed = [=] {
        count->setText(local("Файлов: %1", "Files: %1").arg(proxy->rowCount()));
        toggle->setEnabled(index().isValid());
        remove->setEnabled(index().isValid());
    };
    connect(tree->selectionModel(), &QItemSelectionModel::currentChanged, page, changed);
    connect(proxy, &QAbstractItemModel::modelReset, page, changed);
    connect(proxy, &QAbstractItemModel::rowsInserted, page, changed);
    connect(proxy, &QAbstractItemModel::rowsRemoved, page, changed);
    connect(search, &QLineEdit::textChanged, page, [=](const QString& text) {
        proxy->setFilterFixedString(text);
        changed();
    });
    auto bind = [=](int kind) {
        hint->setVisible(kind != 0);
        search->clear();
        proxy->kind = kind;
        {
            ResourceFolderModel* next = nullptr;
            switch(kind) {
                case 1: next=instance->shaderPackList(); break;
                case 2: next=instance->resourcePackList(); break;
                default: next=instance->loaderModList(); break;
            }
            if (next->startWatching())
                connect(page, &QObject::destroyed, next, [next] { next->stopWatching(); });
            proxy->setSourceModel(next);
            proxy->setFilterKeyColumn(1);
            proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
            tree->header()->setStretchLastSection(false);
            for (int i = 3; i < proxy->columnCount(); ++i)
                tree->setColumnHidden(i, i != (kind == 2 ? 5 : 4));
            tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
            tree->setColumnWidth(0, 86);
            tree->setColumnWidth(2, 106);
            proxy->sort(1);
        }
        changed();
    };
    connect(type, &QComboBox::currentIndexChanged, page, bind);
    bind(0);
    const QPointer<MinecraftInstance> guard(instance);
    auto allowed = [=] {
        if (!guard || guard->isRunning() || !model())
            return false;
        if (guard->isManagedPack() && !PhantomVisuals::confirm(page, local("Авторская сборка", "Managed pack"),
                                                               local("Изменения могут нарушить совместимость модов и сохранений.",
                                                                     "Changes may break compatibility with mods and saves."),
                                                               local("Продолжить", "Continue")))
            return false;
        return guard && !guard->isRunning();
    };
    connect(folder, &QAction::triggered, page, [=] {
        if (model())
            QDesktopServices::openUrl(QUrl::fromLocalFile(model()->dir().absolutePath()));
    });
    connect(reload, &QAction::triggered, page, [=] {
        if (model())
            model()->update();
    });
    connect(add, &QPushButton::clicked, page, [=] {
        if (allowed())
            catalog(page, instance, model(), type->currentIndex(), false);
    });
    connect(update, &QAction::triggered, page, [=] {
        if (allowed())
            catalog(page, instance, model(), type->currentIndex(), true);
    });
    connect(import, &QAction::triggered, page, [=, this] {
        if (!allowed())
            return;
        auto path = QFileDialog::getOpenFileName(page, import->text(), {}, type->currentIndex() == 0 ? "*.jar *.zip *.litemod" : "*.zip");
        if (path.isEmpty() || !guard || guard->isRunning())
            return;
        auto destination = model()->dir().filePath(QFileInfo(path).fileName());
        if (QFileInfo::exists(destination) || QFileInfo::exists(destination + ".disabled"))
            notice(page, local("Такой файл уже есть.", "File already exists."));
        else if (!model()->installResource(path))
            notice(page, local("Ошибка импорта.", "Import failed."));
        scanSizes();
    });
    toggle->setProperty("toggleResource",true);
    connect(toggle, &QPushButton::clicked, page, [=] {
        QPersistentModelIndex item(index());
        if (allowed() && item.isValid() && !model()->setResourceEnabled({ item }, EnableAction::TOGGLE))
            notice(page, local("Не удалось изменить состояние файла.", "Could not toggle file."));
    });
    connect(remove, &QPushButton::clicked, page, [=, this] {
        QPersistentModelIndex item(index());
        if (!allowed() || !item.isValid())
            return;
        const auto file = model()->at(item.row()).fileinfo();
        if (PhantomVisuals::confirm(page, remove->text(), local("Удалить файл «%1»?", "Delete file “%1”?").arg(file.fileName()),
                                    remove->text()) &&
            guard && !guard->isRunning() && item.isValid() && model()->at(item.row()).fileinfo() == file) {
            model()->deleteResources({ item });
            if (QFileInfo::exists(file.absoluteFilePath()))
                notice(page, local("Не удалось удалить файл.", "Could not delete file."));
            scanSizes();
        }
    });
    return page;
}

QWidget* PhantomLibrary::settingsPanel(MinecraftInstance* instance)
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* s = instance->settings();
    page->setObjectName("phantomInstanceSettings");
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(5);
    form->setHorizontalSpacing(10);
    layout->addLayout(form);
    auto* memory = new QHBoxLayout;
    auto* manual = new QCheckBox(local("Вручную", "Manual"));
    manual->setChecked(s->get("OverrideMemory").toBool());
    memory->addWidget(manual);
    auto* heap = new QSlider(Qt::Horizontal);
    heap->setObjectName("phantomHeap");
    heap->setRange(256, std::max({ 1024, int(HardwareInfo::totalRamMiB()), s->get("MaxMemAlloc").toInt() }));
    heap->setPageStep(256);
    heap->setValue(s->get("MaxMemAlloc").toInt());
    heap->setEnabled(manual->isChecked());
    memory->addWidget(heap, 1);
    auto* amount = PhantomVisuals::label({});
    memory->addWidget(amount);
    form->addRow(local("Выделенная память", "Allocated memory"), memory);
    auto describe = [=] { amount->setText(QString::number(heap->value()) + local(" МиБ", " MiB")); };
    describe();
    auto saveHeap = [=] {
        if (!manual->isChecked())
            return;
        s->set("MaxMemAlloc", heap->value());
        if (s->get("MinMemAlloc").toInt() > heap->value())
            s->set("MinMemAlloc", heap->value());
    };
    connect(heap, &QSlider::valueChanged, page, [=] {
        describe();
        if (!heap->isSliderDown())
            saveHeap();
    });
    connect(heap, &QSlider::sliderReleased, page, saveHeap);
    connect(manual, &QCheckBox::toggled, page, [=](bool enabled) {
        s->set("OverrideMemory", enabled);
        heap->setEnabled(enabled);
        if (enabled)
            saveHeap();
        else
            heap->setValue(s->get("MaxMemAlloc").toInt());
    });
    form->addRow(PhantomVisuals::label(local("Авто использует общие настройки. Процесс игры может занимать больше памяти, чем Java Heap.",
                                             "Auto uses global settings. Game process memory can exceed the Java heap limit."),
                                       "phantomMuted"));

    auto* java = new QHBoxLayout;
    auto* version = PhantomVisuals::label({});
    java->addWidget(version, 1);
    auto* choose = actionButton(java, local("Выбрать Java", "Choose Java"));
    auto* automatic = actionButton(java, local("Авто", "Auto"));
    form->addRow("Java", java);
    auto* path = new QLineEdit;
    path->setReadOnly(true);
    auto showJava = [=] {
        const bool pinned = s->get("OverrideJavaLocation").toBool() && !s->get("AutomaticJava").toBool();
        const auto v = s->get("JavaVersion").toString();
        version->setText((pinned ? local("Вручную", "Manual") : local("Авто", "Auto")) + " · " +
                         (v.isEmpty() ? local("проверка при запуске", "checked on launch") : v));
        path->setText(s->get("JavaPath").toString());
    };
    showJava();
    connect(choose, &QPushButton::clicked, page, [=] {
        auto file = QFileDialog::getOpenFileName(page, choose->text(), path->text(), "Java (java javaw java.exe javaw.exe)");
        if (file.isEmpty())
            return;
        if (!QFileInfo(file).isExecutable()) {
            notice(page, local("Выберите исполняемый файл Java.", "Select a Java executable."));
            return;
        }
        s->set("OverrideJavaLocation", true);
        s->set("AutomaticJava", false);
        s->set("JavaPath", file);
        s->set("JavaSignature", QString());
        s->set("JavaVersion", QString());
        showJava();
    });
    connect(automatic, &QPushButton::clicked, page, [=] {
        s->set("OverrideJavaLocation", false);
        s->set("AutomaticJava", true);
        showJava();
    });
    auto flag = [=](const QString& name, const QString& key, const QString& gate = QString()) {
        auto* box = new QCheckBox(name);
        box->setChecked(s->get(key).toBool());
        connect(box, &QCheckBox::toggled, page, [=](bool on) {
            if (!gate.isEmpty())
                s->set(gate, true);
            s->set(key, on);
        });
        return box;
    };
    auto* fullscreen = flag(local("На весь экран", "Full screen"), "PhantomFullscreen");
    fullscreen->setEnabled(!instance->isLegacy());
    auto* dimensions = new QHBoxLayout;
    dimensions->setSpacing(4);
    dimensions->addWidget(fullscreen);
    for (const auto& key : { QString("MinecraftWinWidth"), QString("MinecraftWinHeight") }) {
        if (key.endsWith("Height"))
            dimensions->addWidget(new QLabel("×"));
        auto* spin = new QSpinBox;
        spin->setObjectName("phantomField");
        spin->setFixedWidth(88);
        spin->setRange(120, 32768);
        spin->setValue(s->get(key).toInt());
        spin->setEnabled(!fullscreen->isChecked());
        connect(fullscreen, &QCheckBox::toggled, spin, &QWidget::setDisabled);
        connect(spin, &QSpinBox::editingFinished, page, [=] {
            if (spin->value() == s->get(key).toInt())
                return;
            s->set("OverrideWindow", true);
            s->set("LaunchMaximized", false);
            s->set(key, spin->value());
        });
        dimensions->addWidget(spin);
    }
    form->addRow(local("Окно игры", "Game window"), dimensions);
    form->addRow(local("Лаунчер", "Launcher"),
                 flag(local("Скрывать при запуске игры", "Hide on game launch"), "CloseAfterLaunch", "OverrideMiscellaneous"));
    form->addRow("", flag(local("Закрывать после игры", "Quit after the game exits"), "QuitAfterGameStop", "OverrideMiscellaneous"));
    form->addRow(local("Время игры", "Play time"),
                 flag(local("Записывать время", "Record play time"), "RecordGameTime", "OverrideGameTime"));
    form->addRow("", flag(local("Включать в общее время", "Include in total"), "CountGameTime"));
    auto* expand = actionButton(layout, local("Дополнительно", "Advanced"));
    expand->setCheckable(true);
    auto* advanced = new QWidget;
    advanced->hide();
    layout->addWidget(advanced);
    connect(expand, &QPushButton::toggled, advanced, &QWidget::setVisible);
    auto* extra = new QFormLayout(advanced);
    extra->setRowWrapPolicy(QFormLayout::WrapLongRows);
    extra->addRow("Java", path);
    auto* root = new QLineEdit(instance->instanceRoot());
    root->setReadOnly(true);
    extra->addRow(local("Папка сборки", "Instance folder"), root);
    auto entry = [=](const QString& label, const QString& key, const QString& gate) {
        auto* field = new QLineEdit(s->get(key).toString());
        field->setObjectName("phantomField");
        extra->addRow(label, field);
        connect(field, &QLineEdit::editingFinished, page, [=] {
            if (!field->isModified())
                return;
            if (key == "Env" && !field->text().isEmpty()) {
                auto doc = QJsonDocument::fromJson(field->text().toUtf8());
                if (!doc.isObject() || !std::ranges::all_of(doc.object(), [](const QJsonValue& value) { return value.isString(); })) {
                    notice(page, local("Ожидается объект JSON со строковыми значениями.", "Expected a JSON object with string values."));
                    field->setText(s->get(key).toString());
                    return;
                }
            }
            s->set(gate, true);
            s->set(key, field->text());
            field->setModified(false);
        });
    };
    entry(local("Аргументы JVM", "JVM arguments"), "JvmArgs", "OverrideJavaArgs");
    entry(local("До загрузки", "Before loading"), "PreLoadCommand", "OverrideCommands");
    entry(local("До запуска", "Before launch"), "PreLaunchCommand", "OverrideCommands");
    entry(local("Обёртка", "Wrapper"), "WrapperCommand", "OverrideCommands");
    entry(local("После игры", "After exit"), "PostExitCommand", "OverrideCommands");
    entry(local("Окружение (JSON)", "Environment (JSON)"), "Env", "OverrideEnv");
    extra->addRow(flag(local("Показывать консоль", "Show console"), "ShowConsole", "OverrideConsole"));
    layout->addStretch();
    return page;
}
