// Modified by Phantom Launcher on 2026-12-18.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "DiscoverPage.h"
#include "ServerDiscoverPage.h"
#include <QTabBar>

#include <QButtonGroup>
#include <QCache>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFrame>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QGridLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QQueue>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <algorithm>
#include <utility>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include "Application.h"
#include "HardwareInfo.h"
#include "settings/SettingsObject.h"
#include "PhantomVisuals.h"

using PhantomVisuals::label;

namespace {

QFrame* panel()
{
    auto* frame = new QFrame;
    frame->setObjectName("phantomPanel");
    return frame;
}

QPushButton* button(const QString& caption, const QString& role = "phantomSecondary")
{
    auto* control = new QPushButton(caption);
    control->setObjectName(role);
    return control;
}

QComboBox* field(QVBoxLayout* layout, const QString& caption)
{
    auto* control = new QComboBox;
    control->setObjectName("phantomField");
    control->setAccessibleName(caption);
    PhantomVisuals::prepareComboBox(control);
    auto* captionWidget = label(caption);
    captionWidget->setBuddy(control);
    layout->addWidget(captionWidget);
    layout->addWidget(control);
    return control;
}

QString tagName(const QString& tag)
{
    static const QHash<QString, QString> names{
        { "adventure", QObject::tr("Исследование") },
        { "magic", QObject::tr("Магия") },
        { "technology", QObject::tr("Технологии") },
        { "quests", QObject::tr("Квесты") },
        { "challenging", QObject::tr("Высокая сложность") },
        { "combat", QObject::tr("Боевая система") },
        { "vanilla-plus", QObject::tr("Vanilla+") },
        { "rpg", QObject::tr("RPG") },
        { "survival", QObject::tr("Выживание") },
        { "hardcore", QObject::tr("Хардкор") },
        { "horror", QObject::tr("Хоррор") },
        { "story", QObject::tr("Сюжет") },
        { "sandbox", QObject::tr("Свободная игра") },
        { "character-progression", QObject::tr("Развитие персонажа") },
        { "easy", QObject::tr("Спокойная") },
        { "medium", QObject::tr("Средняя") },
        { "end-goal", QObject::tr("Конечная цель") },
        { "full-story", QObject::tr("Полный сюжет") },
        { "quest-chapters", QObject::tr("Главы квестов") },
        { "skills", QObject::tr("Навыки") },
        { "open-progression", QObject::tr("Свободная") },
        { "open-world", QObject::tr("Открытый") },
        { "custom-map", QObject::tr("Авторская карта") },
        { "worldgen", QObject::tr("Новая генерация") },
        { "dungeons", QObject::tr("Подземелья") },
        { "skyblock", QObject::tr("SkyBlock") },
        { "medieval", QObject::tr("Средневековье") },
        { "fantasy", QObject::tr("Фэнтези") },
        { "post-apocalyptic", QObject::tr("Постапокалипсис") },
        { "modern", QObject::tr("Современность") },
        { "bosses", QObject::tr("Боссы") },
        { "new-combat", QObject::tr("Новый бой") },
        { "realistic-survival", QObject::tr("Реалистичное выживание") },
        { "automation", QObject::tr("Автоматизация") },
        { "building", QObject::tr("Строительство") },
        { "low-grind", QObject::tr("Минимальный") },
        { "moderate-grind", QObject::tr("Умеренный") },
        { "long-grind", QObject::tr("Долгая прогрессия") },
        { "ru-quests", QObject::tr("Русский") },
        { "en-quests", QObject::tr("Английский") },
        { "mods-0", QObject::tr("До 50") },
        { "mods-50", QObject::tr("50–149") },
        { "mods-150", QObject::tr("150–299") },
        { "mods-300", QObject::tr("300+") },
    };
    return names.value(tag, tag);
}

QString matchName(const QString& id)
{
    if (id == "open-world")
        return QObject::tr("Открытый мир");
    if (id == "open-progression")
        return QObject::tr("Свободная прогрессия");
    if (id.endsWith("-grind"))
        return QObject::tr("Гринд · %1").arg(tagName(id));
    if (id.endsWith("-quests") && (id.startsWith("ru-") || id.startsWith("en-")))
        return QObject::tr("Язык квестов · %1").arg(tagName(id));
    if (id.startsWith("mods-"))
        return QObject::tr("Файлы модов · %1").arg(tagName(id));
    if (id == "easy" || id == "medium")
        return QObject::tr("Сложность · %1").arg(tagName(id));
    return tagName(id);
}

QString loaderDetails(const ModPlatform::IndexedVersion& file)
{
    QStringList loaders;
    for (const auto flag : ModPlatform::modLoaderTypesToList(file.loaders))
        loaders.append(ModPlatform::getModLoaderAsString(flag));
    return loaders.isEmpty() ? QObject::tr("Загрузчик не указан") : loaders.join(", ");
}

QString minecraftVersions(const ModPlatform::IndexedVersion& file)
{
    QStringList versions = file.mcVersion;
    versions.removeDuplicates();
    return versions.join(", ");
}

QString versionDetails(const ModPlatform::IndexedVersion& file)
{
    return QObject::tr("Minecraft %1 · %2").arg(minecraftVersions(file), loaderDetails(file));
}

QString packVersion(const ModPlatform::IndexedVersion& file)
{
    return file.versionNumber.isEmpty() ? file.version : file.versionNumber;
}

QString summary(const QString& description)
{
    const auto text = description.simplified();
    return text.isEmpty() ? QObject::tr("Краткое описание отсутствует.") : text;
}

QLabel* coverLabel()
{
    auto* cover = label(QObject::tr("Нет обложки"), "discoverImage");
    cover->setAlignment(Qt::AlignCenter);
    cover->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return cover;
}

QScrollArea* detailTab(QTabWidget* tabs, const QString& title, QVBoxLayout*& layout)
{
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = panel();
    layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    scroll->setWidget(content);
    tabs->addTab(scroll, title);
    return scroll;
}

class AuthorDescription final : public QTextBrowser {
   public:
    using QTextBrowser::QTextBrowser;

   protected:
    QVariant loadResource(int, const QUrl&) override { return {}; }
};

void openWebLink(const QUrl& url)
{
    if (url.isValid() && url.scheme() == "https" && !url.host().isEmpty() && url.userInfo().isEmpty())
        QDesktopServices::openUrl(url);
}

void previewCurseForge(QWidget* parent, const Discover::Filters& filters)
{
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QObject::tr("Поиск сборок на CurseForge"));
    dialog->setObjectName("phantomWelcome");
    dialog->setStyleSheet(PhantomVisuals::styleSheet());
    dialog->setFixedWidth(640);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    auto* modes = new QHBoxLayout;
    auto* group = new QButtonGroup(dialog);
    auto* pages = new QStackedWidget;
    layout->addLayout(modes);
    layout->addWidget(pages);
    layout->addWidget(label(QObject::tr("CurseForge ищет по словам и не гарантирует совпадения всех условий. "
                                        "Если сборок мало, попробуйте широкий поиск."), "phantomMuted"));

    for (bool refined : { false, true }) {
        auto* mode = button(refined ? QObject::tr("Уточнённый поиск") : QObject::tr("Широкий поиск"), "phantomMode");
        mode->setProperty("discoverAction", refined ? "refined" : "broad");
        mode->setCheckable(true);
        mode->setAutoDefault(false);
        group->addButton(mode);
        modes->addWidget(mode);
        auto* pane = new QWidget;
        pages->addWidget(pane);
        QObject::connect(mode, &QPushButton::clicked, dialog, [pages, pane] { pages->setCurrentWidget(pane); });
        mode->setChecked(!refined);

        auto* column = new QVBoxLayout(pane);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(10);
        const auto initial = Discover::thematicSearch(filters, refined);
        auto* editor = new QLineEdit(initial.text);
        editor->setObjectName("phantomField");
        editor->setAccessibleName(QObject::tr("Запрос CurseForge"));
        editor->setPlaceholderText(QObject::tr("Введите запрос или оставьте поле пустым для просмотра каталога"));
        editor->setMaxLength(240);
        editor->setClearButtonEnabled(true);
        column->addWidget(editor);
        column->addWidget(label(refined ? QObject::tr("Запрос можно изменить. Выбранные категории сужают выдачу.")
                                        : QObject::tr("Короткий запрос без фильтров каталога. Текст можно изменить."), "phantomMuted"));

        QStringList compatibility;
        if (!filters.version.isEmpty())
            compatibility << "Minecraft " + filters.version;
        for (auto loader : ModPlatform::modLoaderTypesToList(filters.loader))
            compatibility << ModPlatform::getModLoaderAsString(loader);
        if (refined && !compatibility.isEmpty())
            column->addWidget(label(QObject::tr("Версия и загрузчик · %1").arg(compatibility.join(" · "))));

        QList<QPushButton*> chips;
        if (!initial.categoryByPreference.isEmpty()) {
            column->addWidget(label(QObject::tr("Категории CurseForge · нажмите для переключения")));
            auto* row = new PhantomVisuals::ChipLayout;
            QStringList slugs = initial.categoryByPreference.values();
            slugs.removeDuplicates();
            slugs.sort();
            for (const auto& slug : slugs) {
                QString name = slug;
                name.replace('-', ' ');
                if (slug == "adventure-and-rpg")
                    name = "Adventure and RPG";
                if (slug == "vanilla")
                    name = "Vanilla+";
                name[0] = name.at(0).toUpper();
                auto* chip = new PhantomVisuals::Chip(name);
                chip->setProperty("category", slug);
                chip->setChecked(initial.categories.contains(slug));
                chip->setAutoDefault(false);
                row->addWidget(chip);
                chips.append(chip);
            }
            column->addLayout(row);
        }
        const auto current = [initial, editor, chips] {
            auto query = initial;
            query.text = editor->text();
            query.categories.clear();
            for (const auto* chip : chips) {
                if (chip->isChecked())
                    query.categories.append(chip->property("category").toString());
            }
            return query;
        };
        auto* omitted = label({}, "phantomMuted");
        omitted->setProperty("externalOmissions", true);
        column->addWidget(omitted);
        const auto refresh = [current, omitted, filters, refined, compatibility] {
            QStringList missing;
            if (!refined)
                missing = compatibility;
            for (const auto& id : current().omitted(filters.preferences))
                missing.append(matchName(id));
            omitted->setText(missing.isEmpty() ? QString() :
                QObject::tr("Не передаются отдельно · %1").arg(missing.join(", ")));
            omitted->setVisible(!missing.isEmpty());
        };
        QObject::connect(editor, &QLineEdit::textChanged, dialog, refresh);
        for (auto* chip : chips)
            QObject::connect(chip, &QPushButton::toggled, dialog, refresh);
        refresh();
        column->addStretch();
        auto* actions = new QHBoxLayout;
        auto* cancel = button(QObject::tr("Отмена"));
        auto* open = button(QObject::tr("Открыть в браузере ↗"), "phantomPrimary");
        open->setAutoDefault(false);
        cancel->setAutoDefault(false);
        open->setProperty("discoverAction", refined ? "openRefined" : "openBroad");
        QObject::connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
        QObject::connect(editor, &QLineEdit::returnPressed, open, &QPushButton::click);
        QObject::connect(open, &QPushButton::clicked, dialog, [dialog, current] {
            openWebLink(current().url());
            dialog->accept();
        });
        actions->addStretch();
        actions->addWidget(cancel);
        actions->addWidget(open);
        column->addLayout(actions);
    }
    dialog->open();
}

}  // namespace

class DiscoverImageLoader final : public QObject {
   public:
    using QObject::QObject;

    void load(const QUrl& url, int size, QWidget* target, std::function<void(const QPixmap&)> callback)
    {
        if (!APPLICATION_DYN || !url.isValid() || url.scheme() != "https" || url.host() != "cdn.modrinth.com" ||
            !url.userInfo().isEmpty()) {
            callback({});
            return;
        }

        const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
        const auto imageKey = key + '/' + QString::number(size);
        if (const auto* cached = m_decoded.object(imageKey)) {
            callback(*cached);
            return;
        }
        auto& pending = m_requests[url];
        if (pending.isEmpty())
            m_queue.enqueue(url);
        pending.append({ imageKey, size, target, std::move(callback) });
        startNext();
    }

   private:
    struct ImageRequest {
        QString imageKey;
        int size;
        QPointer<QWidget> target;
        std::function<void(const QPixmap&)> callback;
    };

    void startNext()
    {
        while (m_jobs.size() < 4 && !m_queue.isEmpty()) {
            const auto url = m_queue.dequeue();
            auto& requests = m_requests[url];
            requests.removeIf([](const ImageRequest& request) { return request.target.isNull(); });
            if (requests.isEmpty()) {
                m_requests.remove(url);
                continue;
            }
            const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
            const auto entry = APPLICATION->metacache()->resolveEntry("general", "discover/images/" + key);
            const auto action = Net::Request::makeCached(url, entry);
            auto job = makeShared<NetJob>(tr("Изображения Modrinth"), APPLICATION->network());
            job->setAskRetry(false);
            job->addNetAction(action);
            auto* jobId = job.get();
            connect(jobId, &Task::finished, this, [this, jobId, action, entry, url] {
                QTimer::singleShot(0, this, [this, jobId, action, entry, url] {
                    m_jobs.remove(jobId);
                    const auto requests = m_requests.take(url);
                    for (const auto& request : requests) {
                        if (!request.target)
                            continue;
                        if (action->wasSuccessful())
                            decode(entry->getFullPath(), request);
                        else
                            request.callback({});
                    }
                    startNext();
                });
            });
            m_jobs.insert(jobId, job);
            job->start();
        }
    }

    void decode(const QString& path, const ImageRequest& request)
    {
        auto* watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, request] {
            const auto image = watcher->result();
            watcher->deleteLater();
            const auto pixmap = QPixmap::fromImage(image);
            if (!pixmap.isNull())
                m_decoded.insert(request.imageKey, new QPixmap(pixmap), static_cast<qsizetype>(image.sizeInBytes()));
            if (request.target)
                request.callback(pixmap);
        });
        watcher->setFuture(QtConcurrent::run([path, size = request.size] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const auto original = reader.size();
            if (!original.isValid())
                return QImage{};
            if (original.width() > size || original.height() > size)
                reader.setScaledSize(original.scaled(size, size, Qt::KeepAspectRatio));
            return reader.read();
        }));
    }

    QQueue<QUrl> m_queue;
    QHash<QUrl, QList<ImageRequest>> m_requests;
    QHash<NetJob*, NetJob::Ptr> m_jobs;
    QCache<QString, QPixmap> m_decoded{ 32 * 1024 * 1024 };
};

class DiscoverResultCard final : public QFrame {
   public:
    explicit DiscoverResultCard(const Discover::Recommendation& recommendation)
        : result(recommendation), cover(coverLabel()), details(button(tr("Подробнее"))),
          install(button(tr("Установить"), "phantomPrimary"))
    {
        setObjectName("discoverCard");
        setProperty("projectId", result.project.addonId.toString());
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
        cover->setProperty("coverProjectId", result.project.addonId.toString());
        details->setProperty("discoverAction", "details");
        details->setAccessibleName(tr("Подробнее о сборке «%1»").arg(result.project.name));
        install->setProperty("discoverAction", "install");
        install->setAccessibleName(tr("Установить сборку «%1»").arg(result.project.name));
        m_layout = new QBoxLayout(QBoxLayout::LeftToRight, this);
        m_layout->setContentsMargins(14, 14, 14, 14);
        m_layout->setSpacing(14);
        m_layout->addWidget(cover, 0, Qt::AlignTop);
        auto* content = new QVBoxLayout;
        content->setSpacing(6);
        m_layout->addLayout(content, 1);
        content->addWidget(label(result.project.name, "discoverPanelTitle"));
        content->addWidget(label(versionDetails(result.file), "phantomMuted"));
        const auto description = summary(result.project.description);
        content->addWidget(label(description.size() > 260 ? description.left(257).trimmed() + QStringLiteral("…") : description, "phantomMuted"));
        if (!result.confirmedPreferences.isEmpty()) {
            auto* chips = new PhantomVisuals::ChipLayout;
            for (const auto& preference : result.confirmedPreferences)
                chips->addWidget(label(matchName(preference), "discoverMatch"));
            content->addLayout(chips);
        }
        QStringList notes;
        if (!result.relatedThemes.isEmpty())
            notes << tr("Вероятно · %1").arg(matchName(result.relatedThemes.first()));
        if (!result.unknown.isEmpty())
            notes << tr("Нет данных · %1").arg(result.unknown.size());
        if (!result.contradicted.isEmpty())
            notes << tr("Расхождения · %1").arg(result.contradicted.size());
        if (!notes.isEmpty())
            content->addWidget(label(notes.join("   "), "phantomMuted"));
        content->addStretch();
        auto* actions = new QHBoxLayout;
        actions->addWidget(details);
        actions->addWidget(install);
        actions->addStretch(1);
        content->addLayout(actions);
    }

    void setGridMode(bool grid)
    {
        // Grid and list have different height-for-width constraints. Recompute
        // after reparenting and reserve the styled button height in both modes.
        for (auto* action : { details, install }) {
            action->ensurePolished();
            action->setMinimumHeight(qMax(PhantomVisuals::controlHeight, action->sizeHint().height()));
        }
        m_layout->setDirection(grid ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        m_layout->setAlignment(cover, grid ? Qt::Alignment{} : Qt::AlignTop);
        cover->setSizePolicy(grid ? QSizePolicy::Expanding : QSizePolicy::Fixed, QSizePolicy::Fixed);
        cover->setMinimumSize(grid ? 0 : 104, grid ? 124 : 104);
        cover->setMaximumSize(grid ? QWIDGETSIZE_MAX : 104, grid ? 124 : 104);
        m_layout->invalidate();
        updateGeometry();
        if (!m_pixmap.isNull())
            setCover(m_pixmap);
    }

    void setCover(const QPixmap& pixmap)
    {
        if (pixmap.isNull())
            return;
        m_pixmap = pixmap;
        const int extent = cover->minimumHeight() - 8;
        cover->setPixmap(pixmap.scaled(extent, extent, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }

    Discover::Recommendation result;
    QLabel* cover;
    QPushButton* details;
    QPushButton* install;
    bool coverRequested = false;

   private:
    QBoxLayout* m_layout;
    QPixmap m_pixmap;
};

void DiscoverPage::loadPackCover(const QUrl& url, QWidget* target, std::function<void(const QPixmap&)> callback)
{
    m_images->load(url, 256, target, std::move(callback));
}

DiscoverPage::DiscoverPage(const QString& dataRoot, QWidget* parent, Discover::Catalog* catalog)
    : QWidget(parent), m_dataRoot(dataRoot), m_catalog(catalog ? catalog : new Discover::Catalog)
{
    m_catalog->setParent(this);
    setObjectName("phantomDiscover");
    m_images = new DiscoverImageLoader(this);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    m_pages = new QStackedWidget;
    root->addWidget(m_pages);
    auto* searchPage = new QWidget;
    m_pages->addWidget(searchPage);
    auto* outer = new QVBoxLayout(searchPage);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("discoverScroll");
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* contents = new QWidget;
    contents->setObjectName("discoverCanvas");
    m_grid = new QGridLayout(contents);
    m_grid->setContentsMargins(PhantomVisuals::gutter, PhantomVisuals::gutter, PhantomVisuals::gutter, PhantomVisuals::gutter);
    m_grid->setSpacing(PhantomVisuals::spacing);
    m_scroll->setWidget(contents);
    outer->addWidget(m_scroll, 1);

    m_presentation = new QWidget;
    auto* presentation = new QVBoxLayout(m_presentation);
    presentation->setContentsMargins(0, 0, 0, 0);
    presentation->setSpacing(12);
    m_banner = new PhantomVisuals::Banner;
    m_banner->setProperty("discoverBanner", true);
    presentation->addWidget(m_banner);
    m_hardware = panel();
    auto* hardware = new QHBoxLayout(m_hardware);
    hardware->setContentsMargins(15, 8, 15, 8);
    auto* hardwareIcon = new QLabel;
    hardwareIcon->setPixmap(PhantomVisuals::icon(PhantomVisuals::Icon::Settings).pixmap(20, 20));
    hardware->addWidget(hardwareIcon);
    auto* hardwareCopy = new QVBoxLayout;
    hardwareCopy->setSpacing(3);
    hardwareCopy->addWidget(label(tr("Твой компьютер"), "discoverPanelTitle"));
    const auto ram = HardwareInfo::totalRamMiB();
    hardwareCopy->addWidget(label(ram ? tr("ОЗУ: %1 ГиБ").arg(locale().toString(static_cast<double>(ram) / 1024.0, 'f', 1))
                                      : tr("Не удалось определить объём ОЗУ."), "phantomMuted"));
    hardware->addLayout(hardwareCopy, 1);
    presentation->addWidget(m_hardware);
    auto* bannerLayout = m_bannerLayout = new QVBoxLayout(m_banner);
    bannerLayout->setContentsMargins(24, 24, 24, 18);
    bannerLayout->addStretch();
    auto* bannerTitle = label(tr("Phantom Discover"), "phantomTitle");
    bannerTitle->setStyleSheet("color: #E0E0E8;");
    bannerLayout->addWidget(bannerTitle);
    auto* tagline = label(tr("Подбор сборок под ваш стиль игры"));
    tagline->setStyleSheet("color: #E0E0E8;");
    bannerLayout->addWidget(tagline);

    m_textPanel = panel();
    auto* textLayout = new QVBoxLayout(m_textPanel);
    auto* searchRow = new QHBoxLayout;
    m_text = new QLineEdit;
    m_text->setObjectName("phantomField");
    m_text->setPlaceholderText(tr("Название, описание или тема сборки"));
    m_text->setAccessibleName(tr("Поиск сборок"));
    m_text->setMaxLength(120);
    m_text->setClearButtonEnabled(true);
    searchRow->addWidget(m_text, 1);
    auto* find = button(tr("Найти"), "phantomPrimary");
    find->setProperty("discoverAction", "textSearch");
    find->setEnabled(false);
    searchRow->addWidget(find);
    textLayout->addLayout(searchRow);
    auto* options = new QHBoxLayout;
    auto option = [&](const QString& name) {
        auto* combo = new QComboBox;
        combo->setObjectName("phantomField");
        combo->setAccessibleName(name);
        combo->setToolTip(name);
        PhantomVisuals::prepareComboBox(combo);
        options->addWidget(combo, 1);
        return combo;
    };
    m_textVersion = option(tr("Версия Minecraft"));
    m_textVersion->addItem(tr("Все версии"), QString());
    m_textLoader = option(tr("Загрузчик"));
    m_textLoader->addItem(tr("Все загрузчики"), 0);
    m_order = option(tr("Сортировка"));
    m_order->addItems({ tr("По релевантности"), tr("По популярности"), tr("По обновлению") });
    textLayout->addLayout(options);
    m_historyRow = new QWidget;
    auto* recent = new QHBoxLayout(m_historyRow);
    recent->setContentsMargins(0, 0, 0, 0);
    m_history = new QComboBox;
    m_history->setObjectName("phantomField");
    m_history->setPlaceholderText(tr("Недавние запросы"));
    m_history->setAccessibleName(m_history->placeholderText());
    m_history->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_history->setMinimumContentsLength(16);
    PhantomVisuals::prepareComboBox(m_history);
    recent->addWidget(m_history, 1);
    auto* clear = button(tr("Очистить историю"));
    clear->setProperty("discoverAction", "clearHistory");
    recent->addWidget(clear);
    textLayout->addWidget(m_historyRow);
    m_historyRow->hide();
    connect(clear, &QPushButton::clicked, this, [this] {
        m_history->clear();
        m_historyRow->hide();
        emit filtersChanged(savedFilters());
    });
    connect(m_history, &QComboBox::activated, this, [this](int index) {
        m_text->setText(m_history->itemText(index));
        m_history->setCurrentIndex(-1);
        m_text->setFocus();
    });
    auto external = [this](QVBoxLayout* layout, const char* action, auto filters) {
        auto* group = new QWidget;
        auto* row = new QHBoxLayout(group);
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(label(tr("В браузере"), "phantomMuted"));
        for (bool google : { false, true }) {
            auto* link = button(google ? tr("Через Google ↗") : tr("CurseForge ↗"));
            link->setProperty("discoverAction", QString::fromLatin1(action) + (google ? "Google" : ""));
            link->setToolTip(google ? tr("Если в каталоге мало результатов, искать сборки CurseForge через Google")
                                    : tr("Открыть каталог сборок CurseForge во внешнем браузере"));
            row->addWidget(link);
            connect(link, &QPushButton::clicked, this, [this, filters, google] {
                const auto query = filters();
                if (!google && query.text.isEmpty()) {
                    previewCurseForge(this, query);
                    return;
                }
                rememberQuery(query.text);
                openWebLink(Discover::externalSearch(query, google));
            });
        }
        row->addStretch();
        layout->addWidget(group);
        return group;
    };
    auto textFilters = [this] {
        Discover::Filters filters{};
        filters.text = m_text->text().trimmed();
        filters.version = m_textVersion->currentData().toString();
        filters.loader = static_cast<ModPlatform::ModLoaderType>(m_textLoader->currentData().toInt());
        filters.order = static_cast<Discover::Order>(m_order->currentIndex());
        return filters;
    };
    auto* web = external(textLayout, "externalText", textFilters);
    web->setEnabled(false);
    connect(m_text, &QLineEdit::textChanged, this, [find, web](const QString& value) {
        find->setEnabled(!value.trimmed().isEmpty());
        web->setEnabled(find->isEnabled());
    });
    connect(m_text, &QLineEdit::returnPressed, find, &QPushButton::click);
    connect(find, &QPushButton::clicked, this, [this, textFilters] { startSearch(textFilters()); });

    m_filters = panel();
    m_filters->setProperty("discoverFilters", true);
    m_filters->setFocusPolicy(Qt::StrongFocus);
    auto* filters = new QVBoxLayout(m_filters);
    m_modes = new QWidget;
    auto* modes = new QHBoxLayout(m_modes);
    modes->setContentsMargins(0, 0, 0, 0);
    modes->setSpacing(10);
    auto* modeGroup = new QButtonGroup(this);
    m_normal = button(tr("Обычный поиск"), "phantomMode");
    m_normal->setProperty("discoverAction", "normal");

    m_quick = button(tr("Быстрый подбор"), "phantomMode");
    m_advanced = button(tr("Расширенный подбор"), "phantomMode");
    m_quick->setProperty("discoverAction", "quick");
    m_advanced->setProperty("discoverAction", "advanced");
    for (auto* mode : { m_normal, m_quick, m_advanced }) {
        mode->setCheckable(true);
        modeGroup->addButton(mode);
        connect(mode, &QPushButton::clicked, this, [this] {
            updateMode();
            emit filtersChanged(savedFilters());
        });
        modes->addWidget(mode);
    }
    m_quick->setChecked(true);
    modes->addStretch();
    filters->setContentsMargins(16, 16, 16, 16);
    filters->setSpacing(6);
    auto chips = [this](QVBoxLayout* layout, const QString& heading,
                        std::initializer_list<const char*> options) {
        layout->addSpacing(5);
        layout->addWidget(label(heading, "discoverGroupTitle"));
        auto* row = new PhantomVisuals::ChipLayout;
        for (const auto* preference : options) {
            const QString id = QString::fromLatin1(preference);
            auto* chip = new PhantomVisuals::Chip(tagName(id));
            chip->setProperty("preference", id);
            m_preferences.append(chip);
            connect(chip, &QPushButton::toggled, this, [this, chip, id](bool checked) {
                for (auto* peer : m_preferences) {
                    if (peer != chip && peer->property("preference").toString() == id) {
                        const QSignalBlocker blocker(peer);
                        peer->setChecked(checked);
                    }
                }
                emit filtersChanged(savedFilters());
            });
            row->addWidget(chip);
        }
        layout->addLayout(row);
    };
    chips(filters, tr("Жанр"), { "vanilla-plus", "rpg", "survival", "hardcore", "technology", "magic", "horror" });
    chips(filters, tr("Игровой опыт"), { "story", "quests", "adventure", "sandbox", "character-progression" });
    chips(filters, tr("Сложность"), { "easy", "medium", "challenging" });

    m_requirements = new QFrame;
    auto* criteria = new QVBoxLayout(m_requirements);
    criteria->setContentsMargins(0, 8, 0, 0);
    chips(criteria, tr("Прогрессия"), { "end-goal", "full-story", "quest-chapters", "skills", "open-progression" });
    chips(criteria, tr("Мир"), { "open-world", "custom-map", "worldgen", "dungeons", "skyblock" });
    chips(criteria, tr("Атмосфера"), { "medieval", "fantasy", "post-apocalyptic", "modern" });
    chips(criteria, tr("Механики"), { "bosses", "new-combat", "realistic-survival", "automation", "building", "magic" });
    chips(criteria, tr("Гринд"), { "low-grind", "moderate-grind", "long-grind" });
    chips(criteria, tr("Обязательные файлы модов"), { "mods-0", "mods-50", "mods-150", "mods-300" });
    chips(criteria, tr("Язык квестов"), { "ru-quests", "en-quests" });
    filters->addWidget(m_requirements);
    auto* compatibility = new QHBoxLayout;
    auto* versionColumn = new QVBoxLayout;
    auto* loaderColumn = new QVBoxLayout;
    compatibility->addLayout(versionColumn, 1);
    compatibility->addLayout(loaderColumn, 1);
    filters->addLayout(compatibility);
    m_version = field(versionColumn, tr("Версия Minecraft"));
    m_version->setProperty("discoverCriterion", "version");
    m_version->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_version->setMinimumContentsLength(12);
    m_version->addItem(tr("Любая"), QString());
    m_loader = field(loaderColumn, tr("Загрузчик"));
    m_loader->addItem(tr("Любой"), 0);
    for (const auto loader : { ModPlatform::Forge, ModPlatform::Fabric, ModPlatform::NeoForge, ModPlatform::Quilt })
        m_loader->addItem(ModPlatform::getModLoaderAsString(loader), static_cast<int>(loader));
    for (int i = 1; i < m_loader->count(); ++i)
        m_textLoader->addItem(m_loader->itemText(i), m_loader->itemData(i));
    filters->addWidget(label(tr("Все параметры необязательны."), "phantomMuted"));

    m_resultsPanel = panel();
    auto* results = new QVBoxLayout(m_resultsPanel);
    results->setContentsMargins(16, 16, 16, 16);
    results->setSpacing(10);
    auto* resultModes = new QButtonGroup(this);
    m_listMode = button(tr("Список"), "discoverViewMode");
    m_gridMode = button(tr("Сетка"), "discoverViewMode");
    m_listMode->setProperty("discoverAction", "list");
    m_gridMode->setProperty("discoverAction", "grid");
    for (auto* mode : { m_listMode, m_gridMode }) {
        mode->setCheckable(true);
        resultModes->addButton(mode);
        connect(mode, &QPushButton::clicked, this, [this] {
            layoutCards();
            emit filtersChanged(savedFilters());
        });
    }
    m_listMode->setChecked(true);
    m_edit = button(tr("Изменить фильтры"));
    m_edit->setProperty("discoverAction", "edit");
    auto* tools = new QWidget;
    auto* toolbar = new QHBoxLayout(tools);
    toolbar->setContentsMargins(0, 0, 0, 0);
    toolbar->addWidget(label(tr("Результаты"), "phantomTitle"), 1);
    for (auto* control : { m_listMode, m_gridMode, m_edit })
        toolbar->addWidget(control);
    results->addWidget(tools);

    m_filterSummary = label({}, "phantomMuted");
    m_filterSummary->setProperty("discoverSummary", true);
    results->addWidget(m_filterSummary);

    auto makeSection = [results](const QString& name, QWidget*& section, QGridLayout*& cards) {
        section = new QWidget;
        auto* column = new QVBoxLayout(section);
        column->setContentsMargins(0, 6, 0, 0);
        auto* title = label(name, "phantomHeading");
        column->addWidget(title);
        cards = new QGridLayout;
        cards->setSpacing(10);
        column->addLayout(cards);
        results->addWidget(section);
        section->hide();
        return column;
    };
    makeSection(tr("Рекомендации"), m_recommendations, m_recommendedCards);
    auto* partial = makeSection(tr("Частичные совпадения"), m_partial, m_partialCards);
    m_partialHint = label({}, "phantomMuted");
    partial->insertWidget(1, m_partialHint);

    m_status = label({}, "phantomMuted");
    m_status->setObjectName("phantomDiscoverStatus");
    results->insertWidget(2, m_status);
    m_externalResults = external(results, "externalResults", [this] { return m_query; });
    m_externalResults->hide();
    m_more = button(tr("Найти ещё сборки"));
    m_more->setProperty("discoverAction", "more");
    results->addWidget(m_more, 0, Qt::AlignLeft);
    results->addStretch(1);

    auto* bottom = new QFrame;
    m_actions = bottom;
    bottom->setObjectName("discoverActions");
    auto* actions = new QHBoxLayout(bottom);
    actions->setContentsMargins(24, 6, 24, 10);
    m_progress = new QProgressBar;
    m_progress->setObjectName("phantomProgress");
    m_progress->setAccessibleName(tr("Поиск и проверка файлов сборок"));
    m_progress->setRange(0, 0);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(5);
    actions->addWidget(m_progress);
    m_cancel = button(tr("Отменить поиск"));
    m_cancel->setProperty("discoverAction", "cancel");
    actions->addWidget(m_cancel);
    m_search = button(tr("Подобрать сборки"), "phantomPrimary");
    m_search->setProperty("discoverAction", "search");
    actions->addWidget(m_search, 1);
    external(filters, "externalPreferences", [this] { return currentFilters(); });
    outer->addWidget(bottom);
    setBusy(false);
    m_resultsPanel->hide();

    for (auto* combo : { m_version, m_loader, m_textVersion, m_textLoader, m_order })
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { emit filtersChanged(savedFilters()); });
    connect(m_edit, &QPushButton::clicked, this, [this] {
        m_showResults = false;
        updateLayout();
        if (m_normal->isChecked())
            m_text->setFocus();
        else
            (m_advanced->isChecked() ? m_advanced : m_quick)->setFocus();
        m_scroll->verticalScrollBar()->setValue(0);
    });
    connect(m_search, &QPushButton::clicked, this, [this] { startSearch(currentFilters()); });
    connect(m_catalog, &Discover::Catalog::progress, m_status, &QLabel::setText);
    connect(m_more, &QPushButton::clicked, this, [this] { request(m_offset + ResourceAPI::SearchPageSize); });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_catalog->cancel();
        setBusy(false);
        m_status->setText(tr("Поиск отменён."));
        m_status->show();
    });
    connect(m_catalog, &Discover::Catalog::pageReady, this, &DiscoverPage::addResults);
    connect(m_catalog, &Discover::Catalog::failed, this, [this](const QString&) {
        setBusy(false);
        m_status->setText(tr("Modrinth недоступен или вернул неполные данные. Повторите поиск позже."));
        m_status->show();
        if (!m_detailPage)
            m_scroll->ensureWidgetVisible(m_status);
    });
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, &DiscoverPage::loadVisibleCovers);
    connect(m_scroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, &DiscoverPage::loadVisibleCovers);
    m_searchColumn = new QWidget;
    auto* column = new QVBoxLayout(m_searchColumn);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(12);
    column->addWidget(m_modes);
    column->addWidget(m_textPanel);
    column->addWidget(m_filters);
    column->addWidget(m_resultsPanel);
    updateLayout();
}

bool DiscoverPage::usesCompactLayout(const QSize& size)
{
    return size.width() < 1160 || size.height() < 620;
}

void DiscoverPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateLayout();
    if (m_showResults)
        QTimer::singleShot(0, this, &DiscoverPage::layoutCards);
}

void DiscoverPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updateLayout();
    QTimer::singleShot(0, this, &DiscoverPage::loadVisibleCovers);
}

void DiscoverPage::updateLayout()
{
    const bool compact = usesCompactLayout(size());
    if (m_layoutInitialized && m_compact == compact && m_resultsLayout == m_showResults)
        return;

    m_compact = compact;
    m_resultsLayout = m_showResults;
    m_layoutInitialized = true;
    setProperty("compactLayout", compact);
    for (auto* child : { m_presentation, m_searchColumn })
        m_grid->removeWidget(child);

    const int padding = compact ? 12 : 24;
    m_grid->setContentsMargins(padding, padding, padding, padding);
    m_grid->setHorizontalSpacing(compact ? 8 : 20);
    m_grid->setVerticalSpacing(compact ? 8 : 12);
    m_bannerLayout->setContentsMargins(compact ? 14 : 24, 14, compact ? 14 : 24, compact ? 14 : 24);
    m_banner->setFixedHeight(compact ? 94 : 430);
    m_presentation->layout()->setSpacing(compact ? 8 : 12);
    refreshBanner();
    m_grid->setColumnStretch(0, compact || m_resultsLayout ? 1 : 75);
    m_grid->setColumnStretch(1, compact || m_resultsLayout ? 0 : 140);
    m_grid->setRowStretch(0, m_resultsLayout ? 1 : 0);
    m_grid->setRowStretch(4, m_resultsLayout ? 0 : 1);
    m_searchColumn->layout()->setSpacing(compact ? 6 : 12);
    m_searchColumn->layout()->setAlignment(m_resultsLayout ? Qt::Alignment{} : Qt::AlignTop);
    m_filters->layout()->setContentsMargins(compact ? 10 : 16, compact ? 10 : 16, compact ? 10 : 16, compact ? 10 : 16);
    m_grid->addWidget(m_presentation, 0, 0, 1, compact ? 2 : 1, Qt::AlignTop);
    if (m_resultsLayout)
        m_grid->addWidget(m_searchColumn, 0, 0, 1, 2);
    else
        m_grid->addWidget(m_searchColumn, compact ? 1 : 0, compact ? 0 : 1, 1, compact ? 2 : 1);
    m_presentation->setVisible(!m_resultsLayout);
    m_resultsPanel->setVisible(m_resultsLayout);
    m_modes->setVisible(!m_resultsLayout);
    m_filterSummary->setVisible(m_resultsLayout);
    if (m_resultsLayout)
        updateFilterSummary();
    updateMode();
}

void DiscoverPage::updateMode()
{
    const bool picking = !m_resultsLayout && !m_normal->isChecked();
    m_textPanel->setVisible(!m_resultsLayout && m_normal->isChecked());
    m_filters->setVisible(picking);
    m_requirements->setVisible(m_advanced->isChecked());
    m_search->setVisible(picking);
    m_actions->setVisible(picking || m_busy);
}

void DiscoverPage::rememberQuery(const QString& text)
{
    if (text.isEmpty())
        return;
    const int index = m_history->findText(text, Qt::MatchFixedString);
    if (index >= 0)
        m_history->removeItem(index);
    m_history->insertItem(0, text);
    if (m_history->count() > 8)
        m_history->removeItem(8);
    m_history->setCurrentIndex(-1);
    m_historyRow->show();
    emit filtersChanged(savedFilters());
}

void DiscoverPage::setFullScreenBanner(bool fullScreen)
{
    m_fullScreenBanner = fullScreen;
    refreshBanner();
}

void DiscoverPage::refreshBanner()
{
    m_banner->setSource(QDir(m_dataRoot).filePath("banners/discover"), "minecraft", m_compact, m_fullScreenBanner);
}

void DiscoverPage::updateFilterSummary()
{
    QStringList filters;
    if (!m_query.text.isEmpty())
        filters << tr("«%1»").arg(m_query.text) << m_order->currentText();
    for (const auto& preference : m_query.preferences)
        filters.append(tagName(preference));
    if (!m_query.version.isEmpty())
        filters.append(tr("Minecraft %1").arg(m_query.version));
    for (const auto loader : ModPlatform::modLoaderTypesToList(m_query.loader))
        filters.append(ModPlatform::getModLoaderAsString(loader));
    m_filterSummary->setText(filters.isEmpty() ? tr("Все сборки · без фильтров") : filters.join(QStringLiteral("  ·  ")));
}

void DiscoverPage::setVersions(const QList<QPair<QString, QString>>& versions)
{
    const QSignalBlocker textBlock(m_textVersion);
    const auto textVersion = m_textVersion->currentData().toString();
    m_textVersion->clear();
    m_textVersion->addItem(tr("Все версии"), QString());
    for (const auto& [version, type] : versions) {
        if (type == "release")
            m_textVersion->addItem(version, version);
    }
    if (!textVersion.isEmpty() && m_textVersion->findData(textVersion) < 0)
        m_textVersion->addItem(textVersion, textVersion);
    m_textVersion->setCurrentIndex(qMax(0, m_textVersion->findData(textVersion)));
    const auto selected = m_version->currentData().toString();
    const QSignalBlocker blocker(m_version);
    m_version->clear();
    m_version->addItem(tr("Любая"), QString());
    for (const auto& [version, type] : versions) {
        if (type == "release")
            m_version->addItem(version, version);
    }
    if (!selected.isEmpty() && m_version->findData(selected) < 0)
        m_version->addItem(selected, selected);
    m_version->setCurrentIndex(qMax(0, m_version->findData(selected)));
}

void DiscoverPage::enableServers(PhantomServersPage* catalog)
{
    auto* root = qobject_cast<QVBoxLayout*>(layout());
    m_categories = new QTabBar;
    m_categories->setObjectName("phantomServerTabs");
    m_categories->setAccessibleName(tr("Категория Discover"));
    m_categories->setExpanding(false);
    m_categories->setDrawBase(false);
    auto* categories = new QStackedWidget;
    auto addCategory = [&](const QString& id, const QString& title, QWidget* page) {
        const int index = m_categories->addTab(title);
        m_categories->setTabData(index, id);
        categories->addWidget(page);
    };
    root->removeWidget(m_pages);
    addCategory(QStringLiteral("packs"), tr("Сборки"), m_pages);
    m_serverDiscover = new ServerDiscoverPage(catalog);
    addCategory(QStringLiteral("servers"), tr("Серверы"), m_serverDiscover);
    auto* categoryRow = new QHBoxLayout;
    categoryRow->setContentsMargins(24, 0, 24, 0);
    categoryRow->addWidget(m_categories);
    root->addLayout(categoryRow);
    root->addWidget(categories, 1);
    connect(m_categories, &QTabBar::currentChanged, categories, &QStackedWidget::setCurrentIndex);
    connect(m_categories, &QTabBar::currentChanged, this, [this] { emit filtersChanged(savedFilters()); });
    connect(m_serverDiscover, &ServerDiscoverPage::changed, this, [this] { emit filtersChanged(savedFilters()); });
}

void DiscoverPage::restoreFilters(const QJsonObject& saved)
{
    const QSignalBlocker restoring(this);
    if (m_serverDiscover) {
        m_serverDiscover->restore(saved.value("servers").toObject());
        const auto id = saved.value("category").toString("packs");
        int selected = 0;
        for (int i = 0; i < m_categories->count(); ++i)
            if (m_categories->tabData(i).toString() == id) selected = i;
        m_categories->setCurrentIndex(selected);
    }
    const auto mode = saved.value("packMode").toString("quick");
    (mode == "normal" ? m_normal : mode == "advanced" ? m_advanced : m_quick)->setChecked(true);
    updateMode();
    const auto normal = saved.value("packSearch").toObject();
    const auto textVersion = normal.value("version").toString();
    if (!textVersion.isEmpty() && m_textVersion->findData(textVersion) < 0)
        m_textVersion->addItem(textVersion, textVersion);
    m_textVersion->setCurrentIndex(qMax(0, m_textVersion->findData(textVersion)));
    m_textLoader->setCurrentIndex(qMax(0, m_textLoader->findData(normal.value("loader").toInt())));
    m_order->setCurrentIndex(qBound(0, normal.value("sort").toInt(), m_order->count() - 1));
    const QSignalBlocker versionBlock(m_version);
    const QSignalBlocker loaderBlock(m_loader);
    m_history->clear();
    for (const auto& entry : saved.value("history").toArray()) {
        const auto text = entry.toString().trimmed().left(120);
        if (!text.isEmpty() && m_history->count() < 8)
            m_history->addItem(text);
    }
    m_history->setCurrentIndex(-1);
    m_historyRow->setVisible(m_history->count() > 0);
    const auto tags = saved.value("preferences").toArray();
    for (auto* chip : m_preferences) {
        const QSignalBlocker blocker(chip);
        const auto id = chip->property("preference").toString();
        chip->setChecked(tags.contains(QJsonValue(id)) || id == saved.value("genre").toString() ||
                         id == saved.value("experience").toString());
    }
    const auto version = saved.value("version").toString();
    if (!version.isEmpty() && m_version->findData(version) < 0)
        m_version->addItem(version, version);
    m_version->setCurrentIndex(qMax(0, m_version->findData(version)));
    m_loader->setCurrentIndex(qMax(0, m_loader->findData(saved.value("loader").toInt())));
    (saved.value("view").toString() == "grid" ? m_gridMode : m_listMode)->setChecked(true);
    if (m_showResults)
        layoutCards();
}

QJsonObject DiscoverPage::savedFilters() const
{
    QJsonArray tags;
    for (auto* chip : m_preferences) {
        const auto id = chip->property("preference").toString();
        if (chip->isChecked() && !tags.contains(QJsonValue(id)))
            tags.append(id);
    }
    QJsonArray history;
    for (int i = 0; i < m_history->count(); ++i)
        history.append(m_history->itemText(i));
    QJsonObject saved{ { "preferences", tags }, { "history", history },
             { "version", m_version->currentData().toString() },
             { "loader", m_loader->currentData().toInt() },
             { "view", m_gridMode->isChecked() ? QStringLiteral("grid") : QStringLiteral("list") } };
    saved.insert("packMode", m_normal->isChecked() ? "normal" : m_advanced->isChecked() ? "advanced" : "quick");
    saved.insert("packSearch", QJsonObject{ {"version", m_textVersion->currentData().toString()},
                                          {"loader", m_textLoader->currentData().toInt()}, {"sort", m_order->currentIndex()} });
    if (m_serverDiscover) {
        saved.insert("servers", m_serverDiscover->settings());
        saved.insert("category", m_categories->tabData(m_categories->currentIndex()).toString());
    }
    return saved;
}

Discover::Filters DiscoverPage::currentFilters() const
{
    QStringList preferences;
    const bool advanced = m_advanced->isChecked();
    for (const auto* chip : m_preferences) {
        if (chip->isChecked() && (advanced || !m_requirements->isAncestorOf(chip)))
            preferences.append(chip->property("preference").toString());
    }
    preferences.removeDuplicates();
    Discover::Hardware pc;
    if (!preferences.isEmpty() && APPLICATION_DYN && APPLICATION->settings()) {
        pc.totalMiB = static_cast<int>(HardwareInfo::totalRamMiB());
        pc.javaMiB = APPLICATION->settings()->get("MaxMemAlloc").toInt();
        const auto available = HardwareInfo::availableRamMiB();
        if (available && pc.javaMiB > 0)
            pc.javaMiB = static_cast<int>(qMin<quint64>(available, pc.javaMiB));
        pc.cpu = HardwareInfo::cpuInfo();
#ifdef Q_OS_WINDOWS
        const auto adapter = HardwareInfo::preferredAdapter();
        pc.gpu = adapter.first;
        pc.videoMiB = adapter.second;
#endif
    }
    return { m_version->currentData().toString(),
             static_cast<ModPlatform::ModLoaderType>(m_loader->currentData().toInt()), preferences, pc };
}

void DiscoverPage::startSearch(const Discover::Filters& filters)
{
    rememberQuery(filters.text);
    m_query = filters;
    qDeleteAll(std::exchange(m_cards, {}));
    m_seenProjects.clear();
    m_recommendations->hide();
    m_partial->hide();
    m_hasMore = false;
    request(0);
}

void DiscoverPage::request(int offset)
{
    if (!m_showResults) {
        m_showResults = true;
        updateLayout();
        m_scroll->verticalScrollBar()->setValue(0);
    }
    setBusy(true);
    m_status->setText(tr("Подбираем сборки и проверяем файлы…"));
    m_status->show();
    // Only advance pagination after a response. Retry/Cancel leaves the previous page intact.
    m_requestedOffset = offset;
    m_catalog->search(m_query, offset);
}

void DiscoverPage::setBusy(bool busy)
{
    m_busy = busy;
    m_search->setEnabled(!busy);
    m_more->setVisible(m_hasMore);
    m_more->setEnabled(!busy);
    m_cancel->setVisible(busy);
    m_progress->setVisible(busy);
    m_actions->setVisible((!m_resultsLayout && !m_normal->isChecked()) || busy);
    m_externalResults->setVisible(m_resultsLayout && !busy && m_cards.isEmpty());
    m_edit->setEnabled(!busy);
}

void DiscoverPage::addResults(const QList<Discover::Recommendation>& results, bool more, bool incomplete)
{
    for (const auto& item : results) {
        const auto id = item.project.addonId.toString();
        if (id.isEmpty() || m_seenProjects.contains(id) || item.relevance.tier == Discover::RelevanceTier::Unrelated)
            continue;
        m_seenProjects.insert(id);
        auto* card = new DiscoverResultCard(item);
        connect(card->details, &QPushButton::clicked, this, [this, card] {
            showDetails(card->result, card->details, card->cover->pixmap());
        });
        connect(card->install, &QPushButton::clicked, this, [this, card] {
            const auto selected = card->result;
            emit installRequested(selected);
        });
        m_cards.append(card);
    }
    if (!m_query.text.isEmpty() && m_requestedOffset > 0) {
        std::stable_sort(m_cards.begin(), m_cards.end(), [](const auto* a, const auto* b) {
            return a->result.relevance.score() > b->result.relevance.score();
        });
        m_cardColumns = 0;
    }
    m_offset = m_requestedOffset;
    m_hasMore = more;
    setBusy(false);
    layoutCards();

    QString status;
    if (m_cards.isEmpty())
        status = more ? tr("В проверенных результатах совпадений пока нет. Можно продолжить поиск.")
                      : tr("Подходящие сборки не найдены. Попробуйте изменить фильтры.");
    if (m_cards.isEmpty() && !m_query.text.isEmpty())
        status += tr(" Попробуйте поиск на CurseForge в браузере.");
    if (incomplete) {
        if (!status.isEmpty())
            status += ' ';
        status += tr("Часть данных Modrinth недоступна.");
    }
    m_status->setText(status);
    m_status->setVisible(!status.isEmpty());

    if (!m_detailPage) {
        m_edit->setFocus();
        m_scroll->verticalScrollBar()->setValue(0);
        if (m_requestedOffset == 0) {
            QTimer::singleShot(0, this, [this] {
                if (m_showResults && !m_detailPage)
                    m_scroll->verticalScrollBar()->setValue(0);
            });
        }
    }
}

void DiscoverPage::layoutCards()
{
    const bool grid = m_gridMode->isChecked();
    const int columns = grid ? qBound(1, (m_scroll->viewport()->width() - 50) / 280, 5) : 1;
    const bool changed = columns != m_cardColumns || m_gridCards != grid;
    m_cardColumns = columns;
    m_gridCards = grid;

    int recommended = 0;
    int partial = 0;
    for (auto* card : m_cards) {
        const bool isPartial = card->result.relevance.tier == Discover::RelevanceTier::Partial;
        auto* target = isPartial ? m_partialCards : m_recommendedCards;
        const int index = isPartial ? partial++ : recommended++;
        if (changed || target->indexOf(card) == -1) {
            target->removeWidget(card);
            target->addWidget(card, index / columns, index % columns);
            card->setGridMode(grid);
        }
    }
    for (auto* section : { m_recommendedCards, m_partialCards }) {
        for (int column = 0; column < 5; ++column)
            section->setColumnStretch(column, column < columns ? 1 : 0);
    }
    m_recommendations->setVisible(recommended > 0);
    m_partial->setVisible(partial > 0);
    m_partialHint->setText(recommended == 0
                               ? tr("Полных совпадений не найдено. Ниже сборки с частью совпадений или близкими темами.")
                               : tr("Совпала часть предпочтений или найдены близкие темы."));
    QTimer::singleShot(0, this, &DiscoverPage::loadVisibleCovers);
}

void DiscoverPage::loadVisibleCovers()
{
    if (!m_showResults || m_detailPage || !isVisible())
        return;

    const auto viewport = m_scroll->viewport();
    const auto visible = viewport->rect().adjusted(0, -180, 0, 180);
    for (auto* card : m_cards) {
        if (card->coverRequested || !card->isVisible() || !visible.intersects(QRect(card->mapTo(viewport, QPoint()), card->size())))
            continue;
        card->coverRequested = true;
        m_images->load(QUrl(card->result.project.logoUrl), 256, card, [card](const QPixmap& pixmap) {
            card->setCover(pixmap);
        });
    }
}

void DiscoverPage::showDetails(const Discover::Recommendation& result, QPushButton* opener, const QPixmap& thumbnail)
{
    m_resultsScroll = m_scroll->verticalScrollBar()->value();
    m_detailsOpener = opener;
    m_detailPage = new QWidget;
    auto* page = new QVBoxLayout(m_detailPage);
    page->setContentsMargins(PhantomVisuals::gutter, 12, PhantomVisuals::gutter, 12);
    page->setSpacing(10);
    auto* back = button(tr("← К результатам"));
    back->setProperty("discoverAction", "back");
    page->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &DiscoverPage::closeDetails);

    auto* header = panel();
    auto* headerRow = new QHBoxLayout(header);
    headerRow->setContentsMargins(14, 12, 14, 12);
    headerRow->setSpacing(16);
    auto* cover = coverLabel();
    cover->setFixedSize(104, 104);
    if (!thumbnail.isNull())
        cover->setPixmap(thumbnail.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_images->load(QUrl(result.project.logoUrl), 256, cover, [cover](const QPixmap& pixmap) {
        if (!pixmap.isNull())
            cover->setPixmap(pixmap.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    });
    headerRow->addWidget(cover, 0, Qt::AlignTop);
    auto* title = new QVBoxLayout;
    title->addWidget(label(result.project.name, "discoverProjectTitle"));
    title->addWidget(label(versionDetails(result.file), "phantomMuted"));
    auto* headerActions = new PhantomVisuals::ChipLayout;
    auto* install = button(tr("Установить сборку"), "phantomPrimary");
    install->setProperty("discoverAction", "detailsInstall");
    headerActions->addWidget(install);
    connect(install, &QPushButton::clicked, this, [this, result] {
        const auto selected = result;
        emit installRequested(selected);
    });
    auto* original = button(tr("Проект на Modrinth"));
    const auto slug = result.project.slug.isEmpty() ? result.project.addonId.toString() : result.project.slug;
    QUrl projectUrl(QStringLiteral("https://modrinth.com"));
    projectUrl.setPath(QStringLiteral("/modpack/") + slug);
    connect(original, &QPushButton::clicked, this, [projectUrl] { openWebLink(projectUrl); });
    headerActions->addWidget(original);
    title->addLayout(headerActions);
    headerRow->addLayout(title, 1);
    page->addWidget(header);

    auto* tabs = new QTabWidget;
    tabs->setObjectName("discoverTabs");
    page->addWidget(tabs, 1);
    QVBoxLayout* overview;
    detailTab(tabs, tr("Обзор"), overview);
    const auto description = summary(result.project.description);
    overview->addWidget(label(tr("О сборке"), "phantomHeading"));
    auto* descriptionLabel = label(description);
    descriptionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    overview->addWidget(descriptionLabel);
    if (!m_query.preferences.isEmpty()) {
        overview->addWidget(label(tr("Почему тебе подходит"), "phantomHeading"));
        if (!result.confirmedPreferences.isEmpty()) {
            QStringList matches;
            for (const auto& id : result.confirmedPreferences)
                matches.append(matchName(id));
            overview->addWidget(label(tr("Совпали с твоими предпочтениями · %1").arg(matches.join(QStringLiteral(" · ")))));
        } else {
            overview->addWidget(label(tr("Ни одно из выбранных предпочтений не подтверждено."), "phantomMuted"));
        }
        auto explain = [&](const QString& heading, const QStringList& ids) {
            QStringList names;
            for (const auto& id : ids)
                names.append(matchName(id));
            if (!names.isEmpty())
                overview->addWidget(label(heading.arg(names.join(QStringLiteral(" · "))), "phantomMuted"));
        };
        explain(tr("Предположительно подходит · %1"), result.relatedThemes);
        explain(tr("Не совпадает · %1"), result.contradicted);
        explain(tr("Недостаточно данных · %1"), result.unknown);
        for (const auto& id : result.relatedThemes) {
            if (result.hints.contains(id))
                overview->addWidget(label(tr("%1 · «%2»").arg(matchName(id), result.hints.value(id)), "phantomMuted"));
        }
        for (const auto& note : result.hardwareNotes)
            overview->addWidget(label(note, "phantomMuted"));
    }

    auto* facts = new QWidget;
    auto* factLayout = new PhantomVisuals::ChipLayout;
    facts->setLayout(factLayout);
    auto addFact = [factLayout](const QString& name, const QString& value, const QString& source = {}) {
        auto* tile = new QFrame;
        tile->setObjectName("discoverCard");
        auto* content = new QVBoxLayout(tile);
        content->setContentsMargins(12, 8, 12, 8);
        content->setSpacing(4);
        content->addWidget(label(name, "phantomMuted"));
        content->addWidget(label(value));
        tile->setToolTip(source.toHtmlEscaped());
        factLayout->addWidget(tile);
    };
    if (result.composition) {
        addFact(tr("Файлы модов в проверенной версии"),
                tr("%1 обязательных · %2 необязательных").arg(result.composition->requiredMods).arg(result.composition->optionalMods));
    }
    const QList<QPair<QString, QStringList>> authorFields{
        { tr("Сложность"), { "easy", "medium", "challenging" } },
        { tr("Язык квестов"), { "ru-quests", "en-quests" } },
    };
    for (const auto& [name, ids] : authorFields) {
        QStringList values;
        QStringList sources;
        for (const auto& id : ids) {
            if (result.authorFacts.contains(id)) {
                values.append(tagName(id));
                sources.append(result.authorFacts.value(id));
            }
        }
        if (!values.isEmpty())
            addFact(name, values.join(QStringLiteral(" · ")), sources.join('\n'));
    }
    if (!result.authorMemoryAmount.isEmpty())
        addFact(tr("ОЗУ для игры · совет автора"), result.authorMemoryAmount, result.authorMemory);
    if (result.estimatedMemoryMiB)
        addFact(tr("ОЗУ для игры · оценка Phantom"),
                tr("%1–%2 МиБ").arg(result.estimatedMemoryMiB->first).arg(result.estimatedMemoryMiB->second));
    if (factLayout->count() > 0) {
        overview->addWidget(label(tr("Характеристики"), "phantomHeading"));
        overview->addWidget(facts);
    } else {
        delete facts;
    }

    if (result.details && !result.details->body.trimmed().isEmpty()) {
        auto* toggle = button(tr("Оригинальное описание автора"));
        toggle->setProperty("discoverAction", "authorDescription");
        toggle->setCheckable(true);
        overview->addWidget(toggle, 0, Qt::AlignLeft);
        auto* body = new AuthorDescription;
        body->setObjectName("discoverAuthorText");
        body->setMinimumHeight(280);
        body->setOpenLinks(false);
        body->hide();
        const auto markdown = result.details->body;
        connect(toggle, &QPushButton::toggled, body, [body, markdown](bool expanded) {
            if (expanded && body->document()->isEmpty()) {
                auto formatting = QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub);
                formatting.setFlag(QTextDocument::MarkdownNoHTML);
                body->document()->setMarkdown(markdown, formatting);
                body->moveCursor(QTextCursor::Start);
            }
            body->setVisible(expanded);
        });
        connect(body, &QTextBrowser::anchorClicked, this, &openWebLink);
        overview->addWidget(body);
    }
    overview->addStretch(1);

    QVBoxLayout* gallery;
    detailTab(tabs, tr("Скриншоты"), gallery);
    if (!result.details) {
        gallery->addWidget(label(tr("Галерея Modrinth сейчас недоступна. Повторите поиск позже."), "phantomMuted"));
    } else if (result.details->gallery.isEmpty()) {
        gallery->addWidget(label(tr("Автор не добавил скриншоты в галерею Modrinth."), "phantomMuted"));
    } else {
        auto* images = new PhantomVisuals::ChipLayout;
        images->setSpacing(12);
        gallery->addLayout(images);
        QList<QPair<QPushButton*, QUrl>> thumbnails;
        for (const auto& entry : result.details->gallery) {
            auto* preview = button(tr("Нет изображения"));
            preview->setProperty("discoverAction", "preview");
            preview->setProperty("galleryUrl", entry.thumbnail);
            preview->setToolTip(entry.caption.toHtmlEscaped());
            preview->setAccessibleName(entry.caption.isEmpty() ? tr("Увеличить скриншот") : entry.caption);
            preview->setFixedSize(220, 136);
            preview->setIconSize(QSize(192, 112));
            images->addWidget(preview);
            thumbnails.append({ preview, entry.thumbnail });
            connect(preview, &QPushButton::clicked, this, [this, entry, preview] {
                auto* zoom = new QDialog(m_detailPage);
                zoom->setAttribute(Qt::WA_DeleteOnClose);
                zoom->setWindowTitle(tr("Скриншот Modrinth"));
                zoom->setObjectName("discoverZoom");
                auto* column = new QVBoxLayout(zoom);
                auto* image = coverLabel();
                image->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
                image->setText(tr("Загружаем скриншот…"));
                const auto initial = preview->icon().pixmap(preview->iconSize());
                if (!initial.isNull())
                    image->setPixmap(initial);
                column->addWidget(image, 1);
                if (!entry.caption.isEmpty())
                    column->addWidget(label(entry.caption));
                auto* close = button(tr("Закрыть"));
                column->addWidget(close, 0, Qt::AlignRight);
                connect(close, &QPushButton::clicked, zoom, &QDialog::close);
                zoom->resize(qBound(320, width() - 96, 1260), qBound(240, height() - 64, 820));
                zoom->open();
                m_images->load(entry.original, 1440, image, [image, initial](const QPixmap& pixmap) {
                    if (!pixmap.isNull())
                        image->setPixmap(pixmap.scaled(image->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    else if (initial.isNull())
                        image->setText(tr("Скриншот не удалось загрузить."));
                });
            });
        }
        connect(tabs, &QTabWidget::currentChanged, this, [this, thumbnails, loaded = false](int index) mutable {
            if (index != 1 || loaded)
                return;
            loaded = true;
            for (const auto& [preview, url] : thumbnails) {
                preview->setText(tr("Загружаем…"));
                m_images->load(url, 384, preview, [preview](const QPixmap& pixmap) {
                    preview->setText(pixmap.isNull() ? tr("Изображение недоступно") : QString());
                    if (!pixmap.isNull())
                        preview->setIcon(QIcon(pixmap));
                });
            }
        });
    }
    gallery->addStretch(1);

    QVBoxLayout* versions;
    detailTab(tabs, tr("Версии"), versions);
    auto* versionList = new QTreeWidget;
    versionList->setObjectName("discoverVersions");
    versionList->setAccessibleName(tr("Совместимые версии сборки"));
    versionList->setHeaderLabels({ tr("Версия сборки"), tr("Minecraft"), tr("Загрузчик") });
    versionList->setRootIsDecorated(false);
    versionList->setUniformRowHeights(true);
    versionList->setMinimumHeight(140);
    versionList->header()->setSectionResizeMode(QHeaderView::Stretch);
    versions->addWidget(versionList, 1);
    auto* installVersion = button(tr("Установить эту версию"), "phantomPrimary");
    installVersion->setProperty("discoverAction", "installVersion");
    versions->addWidget(installVersion, 0, Qt::AlignLeft);

    const auto compatible = result.compatibleVersions.isEmpty() ? QList{ result.file } : result.compatibleVersions;
    int recommended = 0;
    for (const auto& file : compatible) {
        if (file.fileId == result.file.fileId)
            recommended = versionList->topLevelItemCount();
        auto* row = new QTreeWidgetItem(versionList, { packVersion(file), minecraftVersions(file), loaderDetails(file) });
        row->setSizeHint(0, QSize(0, versionList->fontMetrics().height() + 10));
        row->setToolTip(0, packVersion(file).toHtmlEscaped());
        row->setToolTip(1, minecraftVersions(file).toHtmlEscaped());
    }
    versionList->setCurrentItem(versionList->topLevelItem(recommended));
    connect(installVersion, &QPushButton::clicked, this, [this, versionList, result, compatible] {
        const auto row = versionList->indexOfTopLevelItem(versionList->currentItem());
        if (row < 0)
            return;
        auto selected = result;
        selected.file = compatible.at(row);
        if (selected.file.fileId != result.file.fileId) {
            selected.composition.reset();
            selected.estimatedMemoryMiB.reset();
        }
        emit installRequested(selected);
    });

    m_pages->addWidget(m_detailPage);
    m_pages->setCurrentWidget(m_detailPage);
    back->setFocus();
}

void DiscoverPage::closeDetails()
{
    auto* detail = m_detailPage;
    m_detailPage = nullptr;
    m_pages->setCurrentIndex(0);
    m_pages->removeWidget(detail);
    detail->deleteLater();
    if (m_detailsOpener)
        m_detailsOpener->setFocus();
    m_scroll->verticalScrollBar()->setValue(m_resultsScroll);
    QTimer::singleShot(0, this, &DiscoverPage::loadVisibleCovers);
}
