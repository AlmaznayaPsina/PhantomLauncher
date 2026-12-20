// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDirListing>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include "PhantomFiles.h"
#include "PhantomLibrary.h"
#include "PhantomVisuals.h"
#include "StringUtils.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/World.h"

namespace {
QString local(const char* ru, const char* en)
{
    return QString::fromUtf8(PhantomVisuals::russian() ? ru : en);
}

QPushButton* button(const QString& title)
{
    auto* b = new QPushButton(title);
    b->setObjectName("phantomSecondary");
    return b;
}

QByteArray checksum(const QString& path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha512);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || file.error() != QFile::NoError)
        return {};
    return hash.result();
}

bool linked(const QFileInfo& info)
{
    return info.isSymLink() || info.isJunction();
}

bool copyTree(const QDir& source, const QDir& destination)
{
    if (!source.isReadable())
        return false;
    for (const auto& entry : source.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        const auto target = destination.filePath(entry.fileName());
        if (linked(entry))
            return false;
        if (entry.isDir()) {
            if (!destination.mkdir(entry.fileName()) || !copyTree(QDir(entry.absoluteFilePath()), QDir(target)))
                return false;
        } else {
            if (!entry.isFile() || !QFile::copy(entry.absoluteFilePath(), target))
                return false;
            const auto digest = checksum(target);
            if (digest.isEmpty() || digest != checksum(entry.absoluteFilePath()))
                return false;
        }
    }
    return true;
}

QString mode(const World& world)
{
    switch (world.gameType().type) {
        case GameType::Creative:
            return local("Творческий", "Creative");
        case GameType::Survival:
            return local("Выживание", "Survival");
        case GameType::Adventure:
            return local("Приключение", "Adventure");
        case GameType::Spectator:
            return local("Наблюдатель", "Spectator");
        default:
            return "—";
    }
}
}  // namespace

// Publish the verified directory only when complete. Never merge with an existing save.
namespace PhantomSaves {
QString copy(const QString& source, const QString& parent)
{
    const QFileInfo root(source);
    if (linked(root) || !root.isDir() || !QDir().mkpath(parent))
        return {};
    const auto from = root.canonicalFilePath();
    const auto to = QFileInfo(parent).canonicalFilePath();
    if (from.isEmpty() || to.isEmpty() || (to + "/").startsWith(from + "/", Qt::CaseInsensitive))
        return {};
    QTemporaryDir staging(QDir(to).filePath(".phantom-XXXXXX"));
    if (!staging.isValid() || !copyTree(QDir(from), QDir(staging.path())))
        return {};
    World candidate{ QFileInfo(staging.path()) };
    candidate.loadMetadata();
    if (!candidate.isValid())
        return {};
    const auto name = root.fileName() + "-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz");
    const auto target = QDir(to).filePath(name);
    if (QFileInfo::exists(target) || !QDir().rename(staging.path(), target))
        return {};
    staging.setAutoRemove(false);
    return target;
}
}  // namespace PhantomSaves

QWidget* PhantomLibrary::worldPanel(MinecraftInstance* instance)
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto* add = button(local("Импорт папки", "Import folder"));
    auto* restore = button(local("Восстановить копию", "Restore backup"));
    auto* more = button(local("Действия", "Actions"));
    row->addWidget(add);
    row->addWidget(restore);
    row->addStretch();
    row->addWidget(more);
    auto* menu = new QMenu(more);
    auto* open = menu->addAction(local("Открыть папку", "Open folder"));
    auto* rename = menu->addAction(local("Переименовать", "Rename"));
    auto* save = menu->addAction(local("Резервная копия", "Back up"));
    auto* exportWorld = menu->addAction(local("Экспорт в папку", "Export to folder"));
    auto* remove = menu->addAction(local("Переместить в корзину", "Move to trash"));
    PhantomVisuals::prepareMenu(menu);
    connect(more, &QPushButton::clicked, page, [=] { menu->popup(more->mapToGlobal(QPoint(0, more->height()))); });
    auto* tree = new QTreeWidget;
    tree->setObjectName("phantomFiles");
    tree->setRootIsDecorated(false);
    tree->setHeaderLabels(
        { local("Мир", "World"), local("Режим", "Mode"), local("Последний запуск", "Last played"), local("Размер", "Size") });
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->setColumnWidth(1, 112);
    tree->setColumnWidth(2, 155);
    tree->setColumnWidth(3, 105);
    tree->setIconSize(QSize(32, 32));
    tree->setMinimumHeight(120);
    layout->addWidget(tree, 1);
    auto* info = PhantomVisuals::label({}, "phantomMuted");
    info->setAlignment(Qt::AlignCenter);
    layout->addWidget(info);
    const auto saves = instance->worldDir();
    const auto backups = QDir(instance->instanceRoot()).filePath("phantom-backups");
    const QPointer<MinecraftInstance> guard(instance);
    auto current = [=] { return tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString() : QString(); };
    connect(tree, &QTreeWidget::currentItemChanged, page, [=] { more->setEnabled(tree->currentItem()); });
    auto* scan = new QFutureWatcher<QList<World>>(page);
    connect(scan, &QFutureWatcherBase::finished, page, [=] {
        tree->clear();
        for (const auto& w : scan->result()) {
            auto* item = new QTreeWidgetItem(tree, { w.name().isEmpty() ? w.folderName() : w.name(), mode(w),
                                                     w.lastPlayed().isValid() ? w.lastPlayed().toString("dd.MM.yyyy HH:mm") : QString("—"),
                                                     StringUtils::humanReadableFileSize(double(w.bytes())) });
            if (!w.iconFile().isEmpty())
                item->setIcon(0, QIcon(w.iconFile()));
            item->setData(0, Qt::UserRole, w.container().absoluteFilePath());
            item->setToolTip(0, w.folderName());
        }
        const bool empty = tree->topLevelItemCount() == 0;
        tree->setVisible(!empty);
        info->setVisible(empty);
        info->setText(local("В этой сборке пока нет миров", "This instance has no worlds yet"));
        if (!empty)
            tree->setCurrentItem(tree->topLevelItem(0));
    });
    auto refreshWorlds = [=] {
        more->setEnabled(false);
        tree->hide();
        info->show();
        info->setText(local("Чтение миров…", "Reading worlds…"));
        scan->setFuture(QtConcurrent::run([saves] {
            QList<World> worlds;
            for (const auto& entry : QDir(saves).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                World w(entry);
                if (!w.isValid())
                    continue;
                w.loadMetadata();
                qint64 size = 0;
                using F = QDirListing::IteratorFlag;
                for (const auto& file : QDirListing(entry.absoluteFilePath(), F::Recursive | F::FilesOnly | F::IncludeHidden))
                    if (!file.isSymLink())
                        size += file.size();
                w.setSize(size);
                worlds.append(w);
            }
            return worlds;
        }));
    };
    refreshWorlds();
    connect(instance, &BaseInstance::runningStatusChanged, page, [=](bool running) {
        if (!running)
            refreshWorlds();
    });
    connect(open, &QAction::triggered, page, [=] {
        if (!current().isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(current()));
    });
    auto available = [=] { return guard && !guard->isRunning() && !guard->launchController(); };
    auto error = [=] {
        PhantomVisuals::confirm(page, local("Миры", "Worlds"),
                                local("Операция не выполнена. Проверьте файлы, ссылки и права доступа.",
                                      "Operation failed. Check files, links and permissions."),
                                "OK", false);
    };
    auto transfer = [=, this](const QString& source, const QString& destination) {
        if (source.isEmpty() || destination.isEmpty() || !available())
            return;
        auto* watcher = new QFutureWatcher<QString>(this);
        m_play->setDisabled(true);
        page->setDisabled(true);
        info->setText(local("Копирование и проверка…", "Copying and verifying…"));
        info->show();
        ++m_transfers;
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
            --m_transfers;
            refreshLaunch();
            scanSizes();
            watcher->deleteLater();
        });
        connect(watcher, &QFutureWatcherBase::finished, page, [=] {
            page->setEnabled(true);
            refreshWorlds();
            if (watcher->result().isEmpty())
                error();
            else
                PhantomVisuals::confirm(page, local("Копия создана", "Copy created"), QFileInfo(watcher->result()).fileName(), "OK", false);
        });
        watcher->setFuture(QtConcurrent::run([source, destination] { return PhantomSaves::copy(source, destination); }));
    };
    connect(add, &QPushButton::clicked, page, [=] { transfer(QFileDialog::getExistingDirectory(page, add->text()), saves); });
    connect(restore, &QPushButton::clicked, page, [=] {
        const auto source =
            QFileDialog::getExistingDirectory(page, local("Восстановить как отдельный мир", "Restore as a separate world"), backups);
        transfer(source, saves);
    });
    connect(save, &QAction::triggered, page, [=] { transfer(current(), backups); });
    connect(exportWorld, &QAction::triggered, page, [=] {
        const auto source = current();
        transfer(source, QFileDialog::getExistingDirectory(page, exportWorld->text()));
    });
    auto safe = [=](const QString& path) {
        if (path.isEmpty() || !available())
            return false;
        World world{ QFileInfo(path) };
        return world.isValid() && !linked(world.container()) && !linked(QFileInfo(saves)) &&
               !linked(QFileInfo(QDir(path).filePath("level.dat"))) && !world.isMoreThanOneHardLink();
    };
    connect(remove, &QAction::triggered, page, [=] {
        auto path = current();
        if (!PhantomVisuals::confirm(page, remove->text(),
                                     local("Переместить мир «%1» в корзину?", "Move world “%1” to trash?").arg(QFileInfo(path).fileName()),
                                     remove->text()))
            return;
        if (!safe(path) || !QFile::moveToTrash(path))
            error();
        refreshWorlds();
    });
    connect(rename, &QAction::triggered, page, [=] {
        auto path = current();
        if (!safe(path)) {
            error();
            return;
        }
        QDialog dialog(page);
        dialog.setObjectName("phantomWelcome");
        dialog.setStyleSheet(PhantomVisuals::styleSheet());
        dialog.setWindowTitle(rename->text());
        auto* body = new QVBoxLayout(&dialog);
        auto* text = new QLineEdit(tree->currentItem()->text(0));
        text->setObjectName("phantomField");
        body->addWidget(text);
        auto* apply = button(rename->text());
        apply->setObjectName("phantomPrimary");
        apply->setDefault(true);
        auto* cancel = button(QCoreApplication::translate("PhantomWorlds", "Cancel"));
        cancel->setObjectName("phantomSecondary");
        auto* actions = new QHBoxLayout;
        actions->addStretch();
        actions->addWidget(cancel);
        actions->addWidget(apply);
        body->addLayout(actions);
        connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(apply, &QPushButton::clicked, &dialog, &QDialog::accept);
        if (!dialog.exec() || text->text().trimmed().isEmpty())
            return;
        if (!safe(path) || !World(QFileInfo(path)).rename(text->text().trimmed(), false))
            error();
        refreshWorlds();
    });
    return page;
}

PhantomAudit::Result PhantomAudit::verify(const QString& root, const QJsonArray& files)
{
    Result result;
    const auto base = QFileInfo(root).canonicalFilePath();
    for (const auto& value : files) {
        const auto row = value.toObject();
        auto path = row["path"].toString().replace('\\', '/');
        auto requirement = row.contains("env") ? row["env"].toObject()["client"].toString() : QString("required");
        if (requirement == "unsupported") {
            ++result.excluded;
            continue;
        }
        if (requirement == "optional") {
            ++result.optional;
            continue;
        }
        ++result.required;
        const auto hash = row["hashes"].toObject()["sha512"].toString().toLatin1().toLower();
        if (requirement != "required" || path.isEmpty() || QDir::isAbsolutePath(path) || path.contains(':') ||
            path.split('/').contains("..") || hash.size() != 128 || QByteArray::fromHex(hash).toHex() != hash) {
            result.invalid << (path.isEmpty() ? QString("?") : path);
            continue;
        }
        const QFileInfo file(QDir(root).filePath(path));
        if (!file.isFile()) {
            if (QFileInfo(file.filePath() + ".disabled").isFile())
                result.disabled << path;
            else
                result.missing << path;
        } else if (base.isEmpty() || !file.canonicalFilePath().startsWith(base + "/"))
            result.invalid << path;
        else if (checksum(file.absoluteFilePath()).toHex() != hash)
            result.changed << path;
    }
    return result;
}

void PhantomLibrary::diagnostics()
{
    auto* instance = selected();
    if (!instance)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(local("Журнал и диагностика", "Log and diagnostics") + " · " + instance->name());
    dialog.resize(780, 480);
    auto* layout = new QVBoxLayout(&dialog);
    auto* tabs = new QTabWidget;
    tabs->setObjectName("phantomLibraryTabs");
    layout->addWidget(tabs);
    auto* log = new QPlainTextEdit;
    auto* report = new QPlainTextEdit;
    log->setReadOnly(true);
    report->setReadOnly(true);
    tabs->addTab(log, local("Последний журнал", "Latest log"));
    tabs->addTab(report, local("Проверка Modrinth", "Modrinth check"));
    const auto root = instance->gameRoot();
    const auto manifest = QDir(instance->instanceRoot()).filePath("mrpack/modrinth.index.json");
    auto* reload = button(local("Обновить журнал", "Refresh log"));
    layout->addWidget(reload);
    connect(reload, &QPushButton::clicked, log, [=] {
        QFile file(QDir(root).filePath("logs/latest.log"));
        if (!file.open(QIODevice::ReadOnly)) {
            log->setPlainText(local("Журнал отсутствует.", "No log available."));
            return;
        }
        file.seek(std::max<qint64>(0, file.size() - 256 * 1024));
        log->setPlainText(QString::fromUtf8(file.read(256 * 1024)));
        log->moveCursor(QTextCursor::End);
    });
    reload->click();
    auto* check = button(local("Сверить обязательные файлы", "Verify required files"));
    layout->addWidget(check);
    check->hide();
    connect(tabs, &QTabWidget::currentChanged, &dialog, [=](int tab) {
        reload->setVisible(!tab);
        check->setVisible(tab);
    });
    const auto components = QMap<QString, QString>{ { "minecraft", "net.minecraft" },
                                                    { "forge", "net.minecraftforge" },
                                                    { "neoforge", "net.neoforged" },
                                                    { "fabric-loader", "net.fabricmc.fabric-loader" },
                                                    { "quilt-loader", "org.quiltmc.quilt-loader" } };
    QFile index(manifest);
    const auto json = index.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(index.read(16 * 1024 * 1024)).object() : QJsonObject();
    const auto files = json["files"].toArray();
    const auto deps = json["dependencies"].toObject();
    QString summary;
    for (auto it = deps.begin(); it != deps.end(); ++it) {
        auto actual = instance->getPackProfile()->getComponentVersion(components.value(it.key()));
        summary += it.key() + "  " + it.value().toString() +
                   (actual == it.value().toString() ? QString("  ✓") : local("  · установлено: ", "  · installed: ") + actual) + "\n";
    }
    if (!json["files"].isArray() || deps.isEmpty()) {
        summary = local("Нет доступного манифеста Modrinth.", "No readable Modrinth manifest.");
        check->setEnabled(false);
    }
    report->setPlainText(summary);
    connect(check, &QPushButton::clicked, &dialog, [=] {
        check->setEnabled(false);
        report->setPlainText(summary + local("Проверка SHA-512…", "Checking SHA-512…"));
        auto* watcher = new QFutureWatcher<PhantomAudit::Result>(report);
        connect(watcher, &QFutureWatcherBase::finished, report, [=] {
            const auto result = watcher->result();
            auto text = summary + local("\nОбязательные: %1 · Необязательные: %2 · Не для клиента: %3\n",
                                        "\nRequired: %1 · Optional: %2 · Unsupported on client: %3\n")
                                      .arg(result.required)
                                      .arg(result.optional)
                                      .arg(result.excluded);
            auto add = [&](const QString& name, const QStringList& paths) {
                text += "\n" + name + " (" + QString::number(paths.size()) + ")\n" + paths.join('\n') + "\n";
            };
            add(local("Отсутствуют", "Missing"), result.missing);
            add(local("Отключены", "Disabled"), result.disabled);
            add(local("Изменены или не читаются", "Changed or unreadable"), result.changed);
            add(local("Ошибки манифеста или пути", "Invalid manifest entries or paths"), result.invalid);
            report->setPlainText(text);
            check->setEnabled(true);
            watcher->deleteLater();
        });
        watcher->setFuture(QtConcurrent::run([root, files] { return PhantomAudit::verify(root, files); }));
    });
    dialog.exec();
}
