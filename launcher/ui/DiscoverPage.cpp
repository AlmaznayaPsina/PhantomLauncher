// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#include "DiscoverPage.h"

#include <QButtonGroup>
#include <QAbstractItemView>
#include <QJsonArray>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFrame>
#include <QGridLayout>
#include <QImageReader>
#include <QListView>
#include <QLocale>
#include <QPainter>
#include <QIcon>
#include <QPixmap>
#include <QStyle>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

#include "Application.h"
#include "HardwareInfo.h"
#include "PhantomVisuals.h"

using PhantomVisuals::label;

namespace {

constexpr auto matchRole = Qt::UserRole + 2;
constexpr auto versionRole = Qt::UserRole + 3;

class ResultCard final : public QStyledItemDelegate {
   public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return { 300, 124 }; }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect card = option.rect.adjusted(0, 3, -1, -3);
        const bool active = option.state.testFlag(QStyle::State_Selected);
        const bool focused = option.state.testFlag(QStyle::State_HasFocus);
        painter->setBrush(QColor(PhantomVisuals::tone(active ? "#30243F" : "#24242E")));
        painter->setPen(focused ? QPen(QColor(PhantomVisuals::tone(PhantomVisuals::focusColor)), 1) : QPen(Qt::NoPen));
        painter->drawRoundedRect(card, PhantomVisuals::radius, PhantomVisuals::radius);

        const auto icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        if (!icon.isNull())
            icon.paint(painter, QRect(card.right() - 56, card.y() + 14, 42, 42));

        const int x = card.x() + 16;
        const int width = qMax(0, card.width() - (icon.isNull() ? 32 : 78));
        QFont font = option.font;
        font.setBold(true);
        painter->setFont(font);
        painter->setPen(QColor(PhantomVisuals::tone(PhantomVisuals::textColor)));
        painter->drawText(QRect(x, card.y() + 9, width, 23), Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, width));
        painter->setFont(option.font);
        painter->setPen(QColor(PhantomVisuals::tone(PhantomVisuals::muted)));
        painter->drawText(QRect(x, card.y() + 35, width, 19), Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(index.data(matchRole).toString(), Qt::ElideRight, width));
        const auto version = index.data(versionRole).toString();
        painter->drawText(QRect(x, card.y() + 58, width, 18), Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(version, Qt::ElideRight, width));
        const auto details = QObject::tr("Подробнее");
        const QRect detailButton(x, card.y() + 82, painter->fontMetrics().horizontalAdvance(details) + 28, 29);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(PhantomVisuals::tone(active ? "#3B2E4C" : "#30303B")));
        painter->drawRoundedRect(detailButton, 6, 6);
        painter->setPen(QColor(PhantomVisuals::tone(PhantomVisuals::textColor)));
        painter->drawText(detailButton, Qt::AlignCenter, details);
        painter->restore();
    }
};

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
    PhantomVisuals::roundPopup(control->view()->window(), 8);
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
        { "hours-0", QObject::tr("До 20 ч") },
        { "hours-20", QObject::tr("20–49 ч") },
        { "hours-50", QObject::tr("50–99 ч") },
        { "hours-100", QObject::tr("100+ ч") },
        { "mods-0", QObject::tr("До 50") },
        { "mods-50", QObject::tr("50–149") },
        { "mods-150", QObject::tr("150–299") },
        { "mods-300", QObject::tr("300+") },
    };
    return names.value(tag, tag);
}

QString recommendationReason(const Discover::Recommendation& result)
{
    QStringList names;
    for (const auto& tag : result.matchedPreferences)
        names.append(tagName(tag));
    if (result.relevance.tier == Discover::RelevanceTier::Partial) {
        for (const auto& tag : result.relatedThemes)
            names.append(tagName(tag));
        return QObject::tr("Частичное совпадение: %1").arg(names.join(", "));
    }
    if (names.isEmpty())
        return QObject::tr("Сборка из каталога Modrinth");
    return QObject::tr("Совпали предпочтения: %1").arg(names.join(", "));
}

QString versionDetails(const Discover::Recommendation& result)
{
    QStringList loaders;
    for (const auto flag : ModPlatform::modLoaderTypesToList(result.file.loaders))
        loaders.append(ModPlatform::getModLoaderAsString(flag));
    QStringList versions = result.file.mcVersion;
    versions.removeDuplicates();
    return QObject::tr("Minecraft %1 · %2").arg(versions.join(", "),
                                                loaders.isEmpty() ? QObject::tr("загрузчик не указан") : loaders.join(", "));
}

}  // namespace

DiscoverPage::DiscoverPage(const QString& dataRoot, QWidget* parent, Discover::Catalog* catalog)
    : QWidget(parent), m_dataRoot(dataRoot), m_catalog(catalog ? catalog : new Discover::Catalog)
{
    m_catalog->setParent(this);
    setObjectName("phantomDiscover");
    auto* outer = new QVBoxLayout(this);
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

    m_filters = panel();
    m_filters->setProperty("discoverFilters", true);
    m_filters->setFocusPolicy(Qt::StrongFocus);
    auto* filters = new QVBoxLayout(m_filters);
    m_modes = new QWidget;
    auto* modes = new QHBoxLayout(m_modes);
    modes->setContentsMargins(0, 0, 0, 0);
    modes->setSpacing(10);
    auto* history = new QButtonGroup(this);
    m_quick = button(tr("Быстрый поиск"), "phantomMode");
    m_advanced = button(tr("Расширенный поиск"), "phantomMode");
    for (auto* mode : { m_quick, m_advanced }) {
        mode->setCheckable(true);
        history->addButton(mode);
        modes->addWidget(mode);
    }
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
    chips(criteria, tr("Основной сюжет · время"), { "hours-0", "hours-20", "hours-50", "hours-100" });
    chips(criteria, tr("Гринд"), { "low-grind", "moderate-grind", "long-grind" });
    chips(criteria, tr("Обязательные файлы модов"), { "mods-0", "mods-50", "mods-150", "mods-300" });
    chips(criteria, tr("Язык квестов"), { "ru-quests", "en-quests" });
    criteria->addWidget(label(tr("Строгие требования"), "phantomHeading"));
    m_version = field(criteria, tr("Версия Minecraft"));
    m_version->setProperty("discoverCriterion", "version");
    m_version->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_version->setMinimumContentsLength(12);
    m_version->addItem(tr("Любая"), QString());
    m_loader = field(criteria, tr("Загрузчик"));
    m_loader->addItem(tr("Любой"), 0);
    for (const auto loader : { ModPlatform::Forge, ModPlatform::Fabric, ModPlatform::NeoForge, ModPlatform::Quilt })
        m_loader->addItem(ModPlatform::getModLoaderAsString(loader), static_cast<int>(loader));
    filters->addWidget(m_requirements);
    filters->addWidget(label(tr("Все параметры необязательны."), "phantomMuted"));

    m_resultsPanel = panel();
    auto* results = new QVBoxLayout(m_resultsPanel);
    auto* resultTools = new QHBoxLayout;
    resultTools->addWidget(label(tr("Результаты"), "phantomHeading"), 1);
    auto* edit = button(tr("Изменить фильтры"));
    edit->setProperty("discoverAction", "edit");
    resultTools->addWidget(edit);
    results->addLayout(resultTools);
    m_filterSummary = label({}, "phantomMuted");
    m_filterSummary->setProperty("discoverSummary", true);
    m_filterSummary->hide();
    results->addWidget(m_filterSummary);
    m_status = label(tr("Выберите предпочтения и нажмите «Подобрать сборки»."), "phantomMuted");
    m_status->setObjectName("phantomDiscoverStatus");
    results->addWidget(m_status);
    m_list = new QListView;
    m_list->setObjectName("phantomDiscoverResults");
    m_list->setAccessibleName(tr("Рекомендованные сборки"));
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setUniformItemSizes(true);
    m_list->setMinimumHeight(232);
    m_model = new QStandardItemModel(m_list);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new ResultCard(m_list));
    results->addWidget(m_list);
    m_details = label({});
    m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_details->hide();
    results->addWidget(m_details);
    auto* resultActions = new QHBoxLayout;
    m_more = button(tr("Найти ещё сборки"));
    m_more->setProperty("discoverAction", "more");
    m_more->hide();
    resultActions->addWidget(m_more);
    resultActions->addStretch();
    m_install = button(tr("Установить сборку"), "phantomPrimary");
    m_install->setProperty("discoverAction", "install");
    m_install->setEnabled(false);
    resultActions->addWidget(m_install);
    results->addLayout(resultActions);

    auto* bottom = new QFrame;
    m_actions = bottom;
    bottom->setObjectName("discoverActions");
    auto* actions = new QHBoxLayout(bottom);
    actions->setContentsMargins(0, 10, 0, 0);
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
    filters->addWidget(bottom);
    setBusy(false);
    m_resultsPanel->hide();

    connect(m_quick, &QPushButton::clicked, this, [this] { setAdvanced(false, true); });
    connect(m_advanced, &QPushButton::clicked, this, [this] { setAdvanced(true, true); });
    for (auto* combo : { m_version, m_loader })
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { emit filtersChanged(savedFilters()); });
    connect(edit, &QPushButton::clicked, this, [this] {
        m_showResults = false;
        updateLayout();
        m_scroll->ensureWidgetVisible(m_filters);
        (m_advanced->isChecked() ? m_advanced : m_quick)->setFocus();
    });
    connect(m_search, &QPushButton::clicked, this, [this] {
        m_showResults = false;
        updateLayout();
        m_query = currentFilters();
        m_results.clear();
        m_seenProjects.clear();
        m_requestedCovers.clear();
        m_model->clear();
        updateSelection();
        m_hasMore = false;
        request(0);
    });
    connect(m_more, &QPushButton::clicked, this, [this] { request(m_offset + ResourceAPI::SearchPageSize); });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_catalog->cancel();
        setBusy(false);
        m_status->setText(tr("Поиск отменён."));
    });
    connect(m_catalog, &Discover::Catalog::pageReady, this, &DiscoverPage::addResults);
    connect(m_catalog, &Discover::Catalog::failed, this, [this](const QString&) {
        setBusy(false);
        m_status->setText(tr("Modrinth недоступен или вернул неполные данные. Повторите поиск позже."));
        m_scroll->ensureWidgetVisible(m_status);
    });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &DiscoverPage::updateSelection);
    connect(m_list->verticalScrollBar(), &QScrollBar::valueChanged, this, &DiscoverPage::loadVisibleCovers);
    connect(m_install, &QPushButton::clicked, this, [this] {
        const auto row = m_list->currentIndex().row();
        if (row >= 0 && row < m_results.size()) {
            const auto result = m_results.at(row);
            emit installRequested(result);
        }
    });
    m_searchColumn = new QWidget;
    auto* column = new QVBoxLayout(m_searchColumn);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(12);
    column->addWidget(m_modes);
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
    m_grid->setColumnStretch(0, compact ? 1 : 75);
    m_grid->setColumnStretch(1, compact ? 0 : 140);
    m_grid->setRowStretch(0, m_resultsLayout && !compact ? 1 : 0);
    m_grid->setRowStretch(1, m_resultsLayout && compact ? 1 : 0);
    m_grid->setRowStretch(4, m_resultsLayout ? 0 : 1);
    m_searchColumn->layout()->setSpacing(compact ? 6 : 12);
    m_searchColumn->layout()->setAlignment(m_resultsLayout ? Qt::Alignment{} : Qt::AlignTop);
    m_filters->layout()->setContentsMargins(compact ? 10 : 16, compact ? 10 : 16, compact ? 10 : 16, compact ? 10 : 16);
    m_grid->addWidget(m_presentation, 0, 0, 1, compact ? 2 : 1, Qt::AlignTop);
    m_grid->addWidget(m_searchColumn, compact ? 1 : 0, compact ? 0 : 1, 1, compact ? 2 : 1);
    m_presentation->setVisible(!compact || !m_resultsLayout);
    m_modes->setVisible(!m_resultsLayout);
    m_filters->setVisible(!m_resultsLayout);
    m_filterSummary->setVisible(m_resultsLayout);
    if (m_resultsLayout)
        updateFilterSummary();
    setAdvanced(m_explicitMode && m_advanced->isChecked());
}

void DiscoverPage::setAdvanced(bool advanced, bool explicitChoice)
{
    m_explicitMode |= explicitChoice;
    m_quick->setChecked(!advanced);
    m_advanced->setChecked(advanced);
    m_requirements->setVisible(advanced);
    const bool stickyActions = advanced || m_compact || m_resultsLayout;
    if (stickyActions)
        static_cast<QVBoxLayout*>(layout())->addWidget(m_actions);
    else
        static_cast<QVBoxLayout*>(m_filters->layout())->addWidget(m_actions);
    const int padding = stickyActions ? 24 : 0;
    m_actions->layout()->setContentsMargins(padding, 4, padding, stickyActions ? 8 : 0);
    m_search->setVisible(!m_resultsLayout);
    m_actions->setVisible(!m_resultsLayout || m_busy);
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

void DiscoverPage::restoreFilters(const QJsonObject& saved)
{
    const QSignalBlocker versionBlock(m_version);
    const QSignalBlocker loaderBlock(m_loader);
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
}

QJsonObject DiscoverPage::savedFilters() const
{
    QJsonArray tags;
    for (auto* chip : m_preferences) {
        const auto id = chip->property("preference").toString();
        if (chip->isChecked() && !tags.contains(QJsonValue(id)))
            tags.append(id);
    }
    return { { "preferences", tags },
             { "version", m_version->currentData().toString() },
             { "loader", m_loader->currentData().toInt() } };
}

Discover::Filters DiscoverPage::currentFilters() const
{
    QStringList preferences;
    for (const auto& tag : savedFilters().value("preferences").toArray())
        preferences.append(tag.toString());
    return { m_version->currentData().toString(),
             static_cast<ModPlatform::ModLoaderType>(m_loader->currentData().toInt()), preferences };
}

void DiscoverPage::request(int offset)
{
    m_resultsPanel->show();
    setBusy(true);
    m_status->setText(tr("Подбираем сборки и проверяем файлы…"));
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
    m_actions->setVisible(!m_resultsLayout || busy);
    updateSelection();
}

void DiscoverPage::addResults(const QList<Discover::Recommendation>& results, bool more, bool incomplete)
{
    int firstNewRow = -1;
    for (const auto& item : results) {
        const auto id = item.project.addonId.toString();
        if (m_seenProjects.contains(id) || item.relevance.tier == Discover::RelevanceTier::Unrelated)
            continue;
        m_seenProjects.insert(id);
        const auto position = std::find_if(m_results.cbegin(), m_results.cend(), [&](const auto& shown) {
            return shown.relevance.tier < item.relevance.tier;
        });
        const int rowIndex = static_cast<int>(std::distance(m_results.cbegin(), position));
        if (firstNewRow < 0 || rowIndex < firstNewRow)
            firstNewRow = rowIndex;
        m_results.insert(rowIndex, item);
        auto* row = new QStandardItem(item.project.name);
        row->setEditable(false);
        row->setToolTip(item.project.description);
        row->setData(recommendationReason(item), matchRole);
        auto cardDetails = versionDetails(item);
        if (item.composition)
            cardDetails += tr(" · Файлы модов: %1").arg(item.composition->requiredMods);
        if (!item.authorMemory.isEmpty())
            cardDetails += tr(" · ОЗУ по данным автора: %1").arg(item.authorMemoryAmount);
        row->setData(cardDetails, versionRole);
        row->setAccessibleDescription(recommendationReason(item) + ". " + versionDetails(item));
        m_model->insertRow(rowIndex, row);
    }
    m_offset = m_requestedOffset;
    m_hasMore = more;
    setBusy(false);
    if (m_results.isEmpty()) {
        m_status->setText(more ? tr("В проверенных результатах совпадений нет. Можно продолжить поиск.")
                               : tr("Подходящие сборки не найдены. Попробуйте изменить фильтры."));
    } else {
        const auto partial = std::count_if(m_results.cbegin(), m_results.cend(), [](const auto& row) {
            return row.relevance.tier == Discover::RelevanceTier::Partial;
        });
        if (!m_query.preferences.isEmpty() && partial)
            m_status->setText(tr("Рекомендации: %1 · Частичные совпадения: %2").arg(m_results.size() - partial).arg(partial));
        else
            m_status->setText(tr("Показано сборок: %1").arg(m_results.size()));
    }
    if (incomplete)
        m_status->setText(m_status->text() + " " + tr("Часть данных Modrinth недоступна."));
    if (firstNewRow >= 0) {
        const auto first = m_model->index(firstNewRow, 0);
        m_list->setCurrentIndex(first);
        m_list->scrollTo(first);
    }
    m_showResults = !m_results.isEmpty();
    updateLayout();
    if (isVisible()) {
        if (m_resultsLayout)
            m_scroll->verticalScrollBar()->setValue(0);
        else
            m_scroll->ensureWidgetVisible(m_status);
        m_list->setFocus();
    }
    QTimer::singleShot(0, this, &DiscoverPage::loadVisibleCovers);
}

void DiscoverPage::updateSelection()
{
    const int row = m_list->currentIndex().row();
    const bool selected = row >= 0 && row < m_results.size();
    m_install->setEnabled(selected && !m_busy);
    m_details->setVisible(selected);
    if (!selected)
        return;
    const auto& item = m_results.at(row);
    QStringList details{ item.project.name, item.project.description, versionDetails(item), tr("Файл: %1").arg(item.file.fileName) };
    for (const auto& preference : item.matchedPreferences) {
        const auto evidence = item.authorEvidence.value(preference);
        if (!evidence.isEmpty() && !details.contains(evidence))
            details.append(tr("По описанию автора: %1").arg(evidence));
    }
    if (item.composition) {
        details.append(tr("Моды в архиве: %1 обязательных файлов, %2 необязательных")
                           .arg(item.composition->requiredMods).arg(item.composition->optionalMods));
    }
    if (!item.authorMemory.isEmpty())
        details.append(tr("Рекомендация автора по памяти: %1").arg(item.authorMemory));
    if (item.estimatedMemoryMiB)
        details.append(tr("Оценка Phantom для Java: %1–%2 МиБ")
                           .arg(item.estimatedMemoryMiB->first).arg(item.estimatedMemoryMiB->second));
    m_details->setText(details.join('\n'));
}

void DiscoverPage::loadVisibleCovers()
{
    if (!APPLICATION_DYN || !isVisible() || m_results.isEmpty() || (m_coverJob && m_coverJob->isRunning()))
        return;
    const auto first = m_list->indexAt(QPoint(2, 5));
    const auto last = m_list->indexAt(QPoint(2, qMax(5, m_list->viewport()->height() - 5)));
    if (!first.isValid())
        return;

    auto job = makeShared<NetJob>(tr("Обложки Modrinth"), APPLICATION->network(), 3);
    job->setAskRetry(false);
    const int end = last.isValid() ? last.row() : static_cast<int>(m_results.size()) - 1;
    for (int row = first.row(); row <= end; ++row) {
        const auto& project = m_results.at(row).project;
        const QUrl url(project.logoUrl);
        const auto id = project.addonId.toString();
        if (url.scheme() != "https" || url.host() != "cdn.modrinth.com" || m_requestedCovers.contains(id))
            continue;
        m_requestedCovers.insert(id);
        const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
        const auto entry = APPLICATION->metacache()->resolveEntry("general", "discover/covers/" + key);
        const auto action = Net::Request::makeCached(url, entry);
        const QPersistentModelIndex index(m_model->index(row, 0));
        connect(action.get(), &Task::succeeded, this, [this, entry, index] {
            if (!index.isValid())
                return;
            QImageReader reader(entry->getFullPath());
            const auto size = reader.size();
            if (!size.isValid())
                return;
            reader.setScaledSize(size.scaled(128, 128, Qt::KeepAspectRatio));
            const auto image = reader.read();
            if (!image.isNull())
                m_model->itemFromIndex(index)->setIcon(QIcon(QPixmap::fromImage(image)));
        });
        job->addNetAction(action);
    }
    if (job->size() == 0)
        return;
    m_coverJob = job;
    connect(job.get(), &Task::finished, this, [this] { QTimer::singleShot(0, this, &DiscoverPage::loadVisibleCovers); });
    job->start();
}
