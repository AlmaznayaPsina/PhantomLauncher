// Modified by Phantom Launcher on 2026-12-25.
// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "DiscoverPage.h"
#include "MapsPage.h"
#include "PhantomMotion.h"
#include "ServerDiscoverPage.h"
#include <QBoxLayout>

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
    auto* control = new PhantomMotion::Button(caption);
    control->setObjectName(role);
    return control;
}

QComboBox* field(QVBoxLayout* layout, const QString& caption)
{
    auto* control = new PhantomVisuals::ComboBox;
    control->setObjectName("phantomField");
    control->setMinimumWidth(220);
    control->setMaximumWidth(360);
    control->setAccessibleName(caption);
    auto* captionWidget = label(caption);
    captionWidget->setBuddy(control);
    layout->addWidget(captionWidget);
    layout->addWidget(control, 0, Qt::AlignLeft);
    return control;
}

QString tagName(const QString& tag)
{
    static const QHash<QString, const char*> names{
        { "adventure", QT_TRANSLATE_NOOP("QObject", "Исследование") },
        { "magic", QT_TRANSLATE_NOOP("QObject", "Магия") },
        { "technology", QT_TRANSLATE_NOOP("QObject", "Технологии") },
        { "quests", QT_TRANSLATE_NOOP("QObject", "Квесты") },
        { "challenging", QT_TRANSLATE_NOOP("QObject", "Высокая сложность") },
        { "combat", QT_TRANSLATE_NOOP("QObject", "Боевая система") },
        { "vanilla-plus", QT_TRANSLATE_NOOP("QObject", "Vanilla+") },
        { "rpg", QT_TRANSLATE_NOOP("QObject", "RPG") },
        { "survival", QT_TRANSLATE_NOOP("QObject", "Выживание") },
        { "hardcore", QT_TRANSLATE_NOOP("QObject", "Хардкор") },
        { "horror", QT_TRANSLATE_NOOP("QObject", "Хоррор") },
        { "story", QT_TRANSLATE_NOOP("QObject", "Сюжет") },
        { "sandbox", QT_TRANSLATE_NOOP("QObject", "Свободная игра") },
        { "character-progression", QT_TRANSLATE_NOOP("QObject", "Развитие персонажа") },
        { "easy", QT_TRANSLATE_NOOP("QObject", "Спокойная") },
        { "medium", QT_TRANSLATE_NOOP("QObject", "Средняя") },
        { "end-goal", QT_TRANSLATE_NOOP("QObject", "Конечная цель") },
        { "full-story", QT_TRANSLATE_NOOP("QObject", "Полный сюжет") },
        { "quest-chapters", QT_TRANSLATE_NOOP("QObject", "Главы квестов") },
        { "skills", QT_TRANSLATE_NOOP("QObject", "Навыки") },
        { "open-progression", QT_TRANSLATE_NOOP("QObject", "Свободная") },
        { "open-world", QT_TRANSLATE_NOOP("QObject", "Открытый") },
        { "custom-map", QT_TRANSLATE_NOOP("QObject", "Авторская карта") },
        { "worldgen", QT_TRANSLATE_NOOP("QObject", "Новая генерация") },
        { "dungeons", QT_TRANSLATE_NOOP("QObject", "Подземелья") },
        { "skyblock", QT_TRANSLATE_NOOP("QObject", "SkyBlock") },
        { "medieval", QT_TRANSLATE_NOOP("QObject", "Средневековье") },
        { "fantasy", QT_TRANSLATE_NOOP("QObject", "Фэнтези") },
        { "post-apocalyptic", QT_TRANSLATE_NOOP("QObject", "Постапокалипсис") },
        { "modern", QT_TRANSLATE_NOOP("QObject", "Современность") },
        { "bosses", QT_TRANSLATE_NOOP("QObject", "Боссы") },
        { "new-combat", QT_TRANSLATE_NOOP("QObject", "Новый бой") },
        { "realistic-survival", QT_TRANSLATE_NOOP("QObject", "Реалистичное выживание") },
        { "automation", QT_TRANSLATE_NOOP("QObject", "Автоматизация") },
        { "building", QT_TRANSLATE_NOOP("QObject", "Строительство") },
        { "low-grind", QT_TRANSLATE_NOOP("QObject", "Минимальный") },
        { "moderate-grind", QT_TRANSLATE_NOOP("QObject", "Умеренный") },
        { "long-grind", QT_TRANSLATE_NOOP("QObject", "Долгая прогрессия") },
        { "ru-quests", QT_TRANSLATE_NOOP("QObject", "Русский") },
        { "en-quests", QT_TRANSLATE_NOOP("QObject", "Английский") },
        { "mods-0", QT_TRANSLATE_NOOP("QObject", "До 50") },
        { "mods-50", QT_TRANSLATE_NOOP("QObject", "50–149") },
        { "mods-150", QT_TRANSLATE_NOOP("QObject", "150–299") },
        { "mods-300", QT_TRANSLATE_NOOP("QObject", "300+") },
    };
    const auto name = names.value(tag);
    return name ? QObject::tr(name) : tag;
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
        if (!APPLICATION_DYN || !url.isValid() || url.scheme() != "https" || url.port(443) != 443 || !url.userInfo().isEmpty() ||
            (url.host() != "cdn.modrinth.com" && !url.host().endsWith(".forgecdn.net"))) {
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
            auto job = makeShared<NetJob>(tr("Изображения Discover"), APPLICATION->network());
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
        : result(recommendation), cover(coverLabel()), details(button(DiscoverPage::tr("Подробнее"))),
          install(button(DiscoverPage::tr("Установить"), "phantomPrimary"))
    {
        setObjectName("discoverCard");
        setProperty("projectId", result.project.addonId.toString());
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
        cover->setProperty("coverProjectId", result.project.addonId.toString());
        details->setProperty("discoverAction", "details");
        details->setAccessibleName(DiscoverPage::tr("Подробнее о сборке «%1»").arg(result.project.name));
        install->setProperty("discoverAction", "install");
        install->setAccessibleName(DiscoverPage::tr("Установить сборку «%1»").arg(result.project.name));
        m_layout = new QBoxLayout(QBoxLayout::LeftToRight, this);
        constexpr int padding = PhantomVisuals::resultPadding;
        m_layout->setContentsMargins(padding, padding, padding, padding);
        m_layout->setSpacing(PhantomVisuals::resultGap);
        m_layout->addWidget(cover, 0, Qt::AlignTop);
        auto* content = new QVBoxLayout;
        content->setSpacing(4);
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
            notes << DiscoverPage::tr("Близкая тема: %1").arg(matchName(result.relatedThemes.first()));
        if (!result.unknown.isEmpty())
            notes << DiscoverPage::tr("В каталоге нет сведений по %1 из выбранных критериев.").arg(result.unknown.size());
        if (!result.contradicted.isEmpty())
            notes << DiscoverPage::tr("Не совпало критериев: %1.").arg(result.contradicted.size());
        if (!notes.isEmpty())
            content->addWidget(label(notes.join(QLatin1Char(' ')), "phantomMuted"));
        content->addStretch();
        auto* actions = new QHBoxLayout;
        actions->setSpacing(PhantomVisuals::resultGap);
        actions->addStretch(1);
        for (auto* action : { details, install }) {
            action->setFixedHeight(PhantomVisuals::resultButtonHeight);
            actions->addWidget(action);
        }
        content->addLayout(actions);
    }

    void setGridMode(bool grid)
    {
        m_layout->setDirection(grid ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        m_layout->setAlignment(cover, grid ? Qt::Alignment{} : Qt::AlignTop);
        cover->setSizePolicy(grid ? QSizePolicy::Ignored : QSizePolicy::Fixed, QSizePolicy::Fixed);
        cover->setMinimumSize(grid ? 0 : 72, grid ? 76 : 72);
        cover->setMaximumSize(grid ? QWIDGETSIZE_MAX : 72, grid ? 76 : 72);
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
    m_pages = new PhantomMotion::Stack;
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
    auto* body = new QVBoxLayout(contents);
    body->setContentsMargins(24, 12, 24, 12);
    body->setSpacing(12);
    m_scroll->setWidget(contents);
    outer->addWidget(m_scroll, 1);

    m_banner = new PhantomVisuals::Banner;
    m_banner->setProperty("discoverBanner", true);
    m_banner->setFixedHeight(58);
    auto* bannerLayout = new QVBoxLayout(m_banner);
    bannerLayout->setContentsMargins(16, 8, 16, 8);
    m_title = label(tr("Подбор сборок"), "discoverHeroTitle");
    m_title->setStyleSheet("color: #E0E0E8;");
    bannerLayout->addWidget(m_title);
    body->addWidget(m_banner);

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
        auto* combo = new PhantomVisuals::ComboBox;
        combo->setObjectName("phantomField");
        combo->setAccessibleName(name);
        combo->setToolTip(name);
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
    m_history = new PhantomVisuals::ComboBox;
    m_history->setObjectName("phantomField");
    m_history->setPlaceholderText(tr("Недавние запросы"));
    m_history->setAccessibleName(m_history->placeholderText());
    m_history->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_history->setMinimumContentsLength(16);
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

    m_personal = button(tr("Персональный подбор"), "phantomMode");
    m_personal->setProperty("discoverAction", "personal");
    for (auto* mode : { m_personal, m_normal }) {
        mode->setCheckable(true);
        modeGroup->addButton(mode);
        connect(mode, &QPushButton::clicked, this, [this] {
            updateMode();
            emit filtersChanged(savedFilters());
        });
        modes->addWidget(mode);
    }
    m_personal->setChecked(true);
    modes->addStretch();
    filters->setContentsMargins(16, 16, 16, 16);
    filters->setSpacing(10);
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
            connect(chip, &QPushButton::toggled, this, [this] {
                updateMoreCriteriaLabel();
                emit filtersChanged(savedFilters());
            });
            row->addWidget(chip);
        }
        layout->addLayout(row);
    };
    m_criteria = new QBoxLayout(QBoxLayout::LeftToRight);
    m_criteria->setSpacing(16);
    auto* playStyle = new QVBoxLayout;
    auto* challenge = new QVBoxLayout;
    m_criteria->addLayout(playStyle, 1);
    m_criteria->addLayout(challenge, 1);
    filters->addLayout(m_criteria);
    chips(playStyle, tr("Жанр"), { "vanilla-plus", "rpg", "survival", "hardcore", "technology", "magic", "horror" });
    chips(playStyle, tr("Игровой опыт"), { "story", "quests", "adventure", "sandbox", "character-progression" });
    chips(challenge, tr("Сложность"), { "easy", "medium", "challenging" });
    m_hardware = new PhantomVisuals::Chip(tr("Учитывать возможности ПК"));
    m_hardware->setChecked(true);
    challenge->addWidget(label(tr("Производительность"), "discoverGroupTitle"));
    challenge->addWidget(m_hardware);
    auto* hardwareHint = label(tr("По требованиям, которые указал автор сборки."), "phantomMuted");
    hardwareHint->setWordWrap(true);
    challenge->addWidget(hardwareHint);
    challenge->addStretch();
    connect(m_hardware, &QPushButton::toggled, this, [this] { emit filtersChanged(savedFilters()); });

    m_moreCriteria = button(tr("Больше предпочтений  ▾"), "phantomMode");
    m_moreCriteria->setCheckable(true);
    m_moreCriteria->setProperty("discoverAction", "morePreferences");
    auto* disclosureGroup = new QVBoxLayout;
    disclosureGroup->setSpacing(0);
    disclosureGroup->addWidget(m_moreCriteria, 0, Qt::AlignLeft);
    filters->addLayout(disclosureGroup);
    auto* preferencesPanel = new QWidget;
    m_advanced = new QBoxLayout(QBoxLayout::LeftToRight, preferencesPanel);
    m_advanced->setContentsMargins(0, 6, 0, 0);
    m_advanced->setSpacing(16);
    auto* contentCriteria = new QVBoxLayout;
    auto* gameplayCriteria = new QVBoxLayout;
    contentCriteria->setAlignment(Qt::AlignTop);
    gameplayCriteria->setAlignment(Qt::AlignTop);
    m_advanced->addLayout(contentCriteria, 1);
    m_advanced->addLayout(gameplayCriteria, 1);
    chips(contentCriteria, tr("Прогрессия"), { "end-goal", "full-story", "quest-chapters", "skills", "open-progression" });
    chips(contentCriteria, tr("Мир"), { "open-world", "custom-map", "worldgen", "dungeons", "skyblock" });
    chips(contentCriteria, tr("Атмосфера"), { "medieval", "fantasy", "post-apocalyptic", "modern" });
    chips(contentCriteria, tr("Язык квестов"), { "ru-quests", "en-quests" });
    chips(gameplayCriteria, tr("Механики"), { "bosses", "new-combat", "realistic-survival", "automation", "building" });
    chips(gameplayCriteria, tr("Гринд"), { "low-grind", "moderate-grind", "long-grind" });
    chips(gameplayCriteria, tr("Количество обязательных модов"), { "mods-0", "mods-50", "mods-150", "mods-300" });
    m_requirements = new PhantomMotion::Disclosure(preferencesPanel);
    disclosureGroup->addWidget(m_requirements);
    connect(m_moreCriteria, &QPushButton::toggled, this, [this](bool expanded) {
        m_requirements->setExpanded(expanded);
        updateMoreCriteriaLabel();
        emit filtersChanged(savedFilters());
    });
    m_compatibility = new QBoxLayout(QBoxLayout::LeftToRight);
    auto* versionColumn = new QVBoxLayout;
    auto* loaderColumn = new QVBoxLayout;
    m_compatibility->addLayout(versionColumn, 1);
    m_compatibility->addLayout(loaderColumn, 1);
    filters->addLayout(m_compatibility);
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
    auto* sourceHint = label(tr("Подбор использует данные Modrinth. Версия и загрузчик ограничивают выдачу, если их указать."), "phantomMuted");
    sourceHint->setWordWrap(true);
    filters->addWidget(sourceHint);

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
    for (auto* control : { m_listMode, m_gridMode, m_edit }) {
        control->setFixedHeight(PhantomVisuals::resultButtonHeight);
        toolbar->addWidget(control);
    }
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
    m_skeleton = PhantomMotion::skeleton(2, 134);
    results->insertWidget(3, m_skeleton);
    m_skeleton->hide();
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
    m_progress = new PhantomMotion::ProgressBar;
    m_progress->setObjectName("phantomProgress");
    m_progress->setAccessibleName(tr("Поиск и проверка файлов сборок"));
    m_progress->setAmount(0, 0);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(5);
    actions->addWidget(m_progress, 1);
    actions->addStretch();
    m_cancel = button(tr("Отменить поиск"));
    m_cancel->setProperty("discoverAction", "cancel");
    actions->addWidget(m_cancel);
    m_search = button(tr("Подобрать сборки"), "phantomPrimary");
    m_search->setProperty("discoverAction", "search");
    m_search->setMinimumWidth(184);
    actions->addWidget(m_search);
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
            m_personal->setFocus();
        m_scroll->verticalScrollBar()->setValue(0);
    });
    connect(m_search, &QPushButton::clicked, this, [this] { startSearch(currentFilters()); });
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
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, &DiscoverPage::scheduleCovers);
    connect(m_scroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, &DiscoverPage::scheduleCovers);
    body->addWidget(m_modes);
    body->addWidget(m_textPanel);
    body->addWidget(m_filters);
    body->addWidget(m_resultsPanel);
    body->addStretch();
    refreshBanner();
    updateLayout();
}

bool DiscoverPage::usesCompactLayout(const QSize& size)
{
    return size.width() < 1160 || size.height() < 620;
}

void DiscoverPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const bool compact = usesCompactLayout(event->size());
    if (m_compact != compact) {
        m_compact = compact;
        setProperty("compactLayout", compact);
        refreshBanner();
    }
    const auto direction = width() >= 720 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (m_criteria->direction() != direction) {
        m_criteria->setDirection(direction);
        m_compatibility->setDirection(direction);
        m_advanced->setDirection(direction);
    }
    if (m_showResults && m_gridMode->isChecked() && cardColumns() != m_cardColumns)
        layoutCards();
}

void DiscoverPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    scheduleCovers();
}

void DiscoverPage::updateLayout()
{
    m_resultsLayout = m_showResults;
    m_banner->setVisible(!m_resultsLayout);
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
    m_title->setText(m_normal->isChecked() ? tr("Поиск сборок") : tr("Подбор сборок"));
    m_textPanel->setVisible(!m_resultsLayout && m_normal->isChecked());
    m_filters->setVisible(picking);
    m_search->setVisible(picking);
    m_actions->setVisible(picking || m_busy);
}

void DiscoverPage::updateMoreCriteriaLabel()
{
    if (m_moreCriteria->isChecked()) {
        m_moreCriteria->setText(tr("Меньше предпочтений  ▴"));
        return;
    }
    const auto selected = std::count_if(m_preferences.cbegin(), m_preferences.cend(), [this](const auto* chip) {
        return chip->isChecked() && m_requirements->isAncestorOf(chip);
    });
    m_moreCriteria->setText(selected ? tr("Больше предпочтений · выбрано %1  ▾").arg(selected)
                                     : tr("Больше предпочтений  ▾"));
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
    if (m_maps)
        m_maps->setVersions(versions);
    if (m_serverDiscover)
        m_serverDiscover->setVersions(versions);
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

void DiscoverPage::showMaps()
{
    if (m_maps)
        m_categories->button(2)->setChecked(true);
}

void DiscoverPage::enableServers(PhantomServersPage* catalog)
{
    auto* root = qobject_cast<QVBoxLayout*>(layout());
    m_categories = new QButtonGroup(this);
    auto* categories = new PhantomMotion::Stack;
    categories->setObjectName("discoverCategories");
    auto* categoryRow = new QHBoxLayout;
    categoryRow->setContentsMargins(24, 0, 24, 0);
    categoryRow->setSpacing(6);
    auto addCategory = [&](const QString& id, const QString& title, QWidget* page) {
        auto* tab = button(title, "phantomMode");
        tab->setProperty("discoverCategory", id);
        tab->setCheckable(true);
        tab->setMinimumWidth(112);
        const int index = categories->addWidget(page);
        m_categories->addButton(tab, index);
        categoryRow->addWidget(tab);
    };
    root->removeWidget(m_pages);
    addCategory(QStringLiteral("packs"), tr("Сборки"), m_pages);
    m_serverDiscover = new ServerDiscoverPage(catalog);
    addCategory(QStringLiteral("servers"), tr("Серверы"), m_serverDiscover);
    m_maps = new MapsPage(this);
    connect(m_maps, &MapsPage::worldsRequested, this, &DiscoverPage::worldsRequested);
    addCategory(QStringLiteral("maps"), tr("Карты"), m_maps);
    m_categories->button(0)->setChecked(true);
    categoryRow->addStretch();
    root->addLayout(categoryRow);
    root->addWidget(categories, 1);
    connect(m_categories, &QButtonGroup::idToggled, this, [this, categories](int index, bool checked) {
        if (!checked)
            return;
        categories->showPage(categories->widget(index));
        emit filtersChanged(savedFilters());
    });
    connect(m_serverDiscover, &ServerDiscoverPage::changed, this, [this] { emit filtersChanged(savedFilters()); });
}

void DiscoverPage::restoreFilters(const QJsonObject& saved)
{
    const QSignalBlocker restoring(this);
    if (m_serverDiscover) {
        m_serverDiscover->restore(saved.value("servers").toObject());
        const auto category = saved.value("category").toString();
        m_categories->button(category == "maps" ? 2 : category == "servers" ? 1 : 0)->setChecked(true);
    }
    const auto mode = saved.value("packMode").toString();
    (mode == "normal" ? m_normal : m_personal)->setChecked(true);
    m_moreCriteria->setChecked(saved.value("morePreferences").toBool(mode == "advanced"));
    m_hardware->setChecked(saved.value("considerHardware").toBool(true));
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
    updateMoreCriteriaLabel();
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
    saved.insert("packMode", m_normal->isChecked() ? "normal" : "personal");
    saved.insert("morePreferences", m_moreCriteria->isChecked());
    saved.insert("considerHardware", m_hardware->isChecked());
    saved.insert("packSearch", QJsonObject{ {"version", m_textVersion->currentData().toString()},
                                          {"loader", m_textLoader->currentData().toInt()}, {"sort", m_order->currentIndex()} });
    if (m_serverDiscover) {
        saved.insert("servers", m_serverDiscover->settings());
        saved.insert("category", m_categories->checkedButton()->property("discoverCategory").toString());
    }
    return saved;
}

Discover::Filters DiscoverPage::currentFilters() const
{
    QStringList preferences;
    for (const auto* chip : m_preferences) {
        if (chip->isChecked())
            preferences.append(chip->property("preference").toString());
    }
    preferences.removeDuplicates();
    Discover::Hardware pc;
    if (m_hardware->isChecked() && APPLICATION_DYN && APPLICATION->settings()) {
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
    m_scroll->verticalScrollBar()->setValue(0);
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
    m_skeleton->setVisible(busy && m_cards.isEmpty());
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

    if (!m_detailPage && m_requestedOffset == 0 && isVisible())
        m_edit->setFocus();
}

int DiscoverPage::cardColumns() const
{
    // Use the page width and reserve the scrollbar even before it appears.
    const int scrollbar = m_scroll->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, m_scroll);
    return qBound(1, (width() - 80 - scrollbar) / 280, 5);
}

void DiscoverPage::layoutCards()
{
    const bool grid = m_gridMode->isChecked();
    const int columns = grid ? cardColumns() : 1;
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
    scheduleCovers();
}

void DiscoverPage::scheduleCovers()
{
    if (!isVisible() || m_coversQueued || !m_showResults || m_detailPage)
        return;
    m_coversQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_coversQueued = false;
        loadVisibleCovers();
    }, Qt::QueuedConnection);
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
    m_pages->showPage(m_detailPage, [back] { back->setFocus(); });
}

void DiscoverPage::closeDetails()
{
    auto* detail = m_detailPage;
    m_detailPage = nullptr;
    m_pages->showPage(m_pages->widget(0), [this] {
        if (m_detailsOpener)
            m_detailsOpener->setFocus();
        m_scroll->verticalScrollBar()->setValue(m_resultsScroll);
    });
    m_pages->removeWidget(detail);
    detail->deleteLater();
    scheduleCovers();
}
