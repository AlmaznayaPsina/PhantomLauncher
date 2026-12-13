// Modified by Phantom Launcher on 2026-12-13.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#include "PhantomLibrary.h"
#include "PhantomHome.h"
#include "PhantomSkins.h"
#include "PhantomPackCatalog.h"
#include "DiscoverPage.h"
#include "PhantomVisuals.h"

#include <QAction>
#include <QCheckBox>
#include <QIcon>
#include <QPixmap>
#include <QButtonGroup>
#include <QFrame>
#include <QUrl>
#include <QComboBox>
#include <QDir>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

struct Category {
    QString id;
    QString title;
    QString description;
    QString search;
};

const QList<QList<Category>> categories{
    {
        { "minecraft", "Minecraft", "Выберите версию и запустите чистую установку Minecraft.", {} },
    },
    {
        { "vanilla-plus", "Vanilla+", "Улучшения знакомых механик и деталей оригинальной игры.", "vanilla plus" },
        { "rpg", "RPG", "Новые миры, задания и развитие персонажа.", "rpg" },
        { "survival", "Выживание", "Исследование мира, строительство и новые способы выжить.", "survival" },
        { "hardcore", "Хардкор", "Опасные противники и более сложные правила выживания.", "hardcore" },
        { "technology", "Технологии", "Автоматизация, производство и механизмы.", "technology" },
        { "magic", "Магия", "Заклинания, ритуалы и магические предметы.", "magic" },
        { "optimization", "Оптимизация", "Моды и сборки для плавной работы Minecraft.", "optimization" },
    },
    {
        { "survival", "Выживание", "Сохраняйте адреса серверов выживания.", {} },
        { "rpg", "RPG", "Храните адреса миров с ролями и заданиями.", {} },
        { "anarchy", "Анархия", "Сохраняйте серверы со свободными правилами.", {} },
        { "minigames", "Мини-игры", "Соберите адреса серверов с короткими игровыми режимами.", {} },
        { "skyblock", "SkyBlock", "Сохраняйте серверы с островами в небе.", {} },
        { "private", "Приватные серверы", "Сохраните адрес сервера друзей.", {} },
    },
    {
        { "skyblock", "SkyBlock", "Локальные карты с парящими островами.", {} },
        { "one-block", "One Block", "Миры, в которых всё начинается с одного блока.", {} },
        { "adventure", "Приключения", "Сюжетные карты и путешествия.", {} },
        { "horror", "Хоррор", "Карты с мрачной атмосферой.", {} },
        { "parkour", "Паркур", "Прыжки и трассы на время.", {} },
        { "puzzles", "Головоломки", "Миры с задачами и загадками.", {} },
        { "survival", "Выживание", "Карты с условиями для выживания.", {} },
    },
};

const QStringList sectionIds{ "vanilla", "mods", "servers", "maps" };
const QStringList sectionTitles{ "Vanilla", "Моды", "Серверы", "Карты" };

using PhantomVisuals::Banner;
using PhantomVisuals::label;

}  // namespace

int PhantomHome::versionKind(const QString& type)
{
    if (type == "release")
        return Releases;
    if (type == "snapshot" || type == "experiment")
        return Experimental;
    return Historical;
}

QString PhantomHome::bannerPath(const QString& root, const QString& section, const QString& category)
{
    return Banner::imagePath(QDir(root).filePath("banners/" + section), category);
}

PhantomHome::PhantomHome(QWidget* library, const QString& dataRoot, QWidget* parent, Discover::Catalog* catalog)
    : QWidget(parent), m_dataRoot(dataRoot), m_library(library)
{
    if (auto* phantomLibrary = qobject_cast<PhantomLibrary*>(library)) {
        phantomLibrary->setBannerRoot(dataRoot);
        connect(phantomLibrary, &PhantomLibrary::discoverRequested, this, &PhantomHome::showDiscover);
    }

    setObjectName("phantomHome");
    setStyleSheet(PhantomVisuals::styleSheet());

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* top = new QFrame;
    top->setObjectName("phantomTop");
    top->setFixedHeight(60);
    auto* header = new QHBoxLayout(top);
    header->setContentsMargins(24, 12, 24, 12);
    header->setSpacing(12);
    auto* mark = new QLabel;
    mark->setPixmap(QIcon(QStringLiteral(":/phantom.svg")).pixmap(32, 32));
    header->addWidget(mark);
    auto* wordmark = label("PHANTOM", "phantomBrand");
    auto wordmarkFont = wordmark->font();
    wordmarkFont.setLetterSpacing(QFont::AbsoluteSpacing, 3);
    wordmark->setFont(wordmarkFont);
    header->addWidget(wordmark);
    header->addStretch();
    m_windowMode = new QToolButton;
    m_windowMode->setObjectName("phantomHeaderAction");
    m_windowMode->setIcon(PhantomVisuals::icon(PhantomVisuals::Icon::Fullscreen));
    m_windowMode->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_windowMode->hide();
    header->addWidget(m_windowMode);
    m_account = new QToolButton;
    m_account->setObjectName("phantomHeaderAction");
    m_account->setText(tr("Гость"));
    m_account->setIcon(PhantomVisuals::icon(PhantomVisuals::Icon::Profile));
    m_account->setAccessibleName(tr("Личный профиль"));
    m_account->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_account, &QToolButton::clicked, this, &PhantomHome::showProfile);
    header->addWidget(m_account);
    m_utilities = new QToolButton;
    m_utilities->setObjectName("phantomHeaderAction");
    m_utilities->setIcon(PhantomVisuals::icon(PhantomVisuals::Icon::Menu));
    m_utilities->setAccessibleName(tr("Инструменты лаунчера"));
    m_utilities->setPopupMode(QToolButton::InstantPopup);
    header->addWidget(m_utilities);
    outer->addWidget(top);

    auto* navigation = new QFrame;
    navigation->setObjectName("phantomTop");
    navigation->setFixedHeight(61);
    auto* nav = new QHBoxLayout(navigation);
    nav->setContentsMargins(24, 12, 24, 12);
    nav->setSpacing(12);
    auto* tabs = new QButtonGroup(this);
    m_discoverTab = new QToolButton;
    m_discoverTab->setText(tr("Discover"));
    m_discoverTab->setProperty("phantomTab", true);
    m_discoverTab->setCheckable(true);
    tabs->addButton(m_discoverTab);
    nav->addWidget(m_discoverTab);
    connect(m_discoverTab, &QToolButton::clicked, this, &PhantomHome::showDiscover);
    for (int section = Vanilla; section <= Maps; ++section) {
        const auto sectionId = static_cast<Section>(section);
        auto* button = new QToolButton;
        button->setText(sectionTitles[section]);
        button->setObjectName("phantomTab_" + sectionIds[section]);
        button->setProperty("phantomTab", true);
        button->setCheckable(true);
        tabs->addButton(button);
        m_tabs.append(button);
        auto* menu = new QMenu(button);
        if (sectionId == Vanilla) {
            const QStringList kinds{ tr("Релизы"), tr("Снимки и эксперименты"), tr("Старые версии") };
            for (int kind = 0; kind < kinds.size(); ++kind) {
                menu->addAction(kinds[kind], this, [this, kind] {
                    m_versionKind->setCurrentIndex(kind);
                    selectCategory(Vanilla, 0);
                });
            }
        } else {
            for (int i = 0; i < categories[section].size(); ++i)
                menu->addAction(categories[section][i].title, this, [this, sectionId, i] { selectCategory(sectionId, i); });
        }
        PhantomVisuals::prepareMenu(menu);
        button->setMenu(menu);
        button->setPopupMode(QToolButton::InstantPopup);
        nav->addWidget(button);
    }
    nav->addStretch();
    outer->addWidget(navigation);

    m_pages = new QStackedWidget;
    m_discoverPage = new DiscoverPage(m_dataRoot, nullptr, catalog);
    m_pages->addWidget(m_discoverPage);
    m_packCatalog = new PhantomPackCatalog;
    m_pages->addWidget(m_packCatalog);
    connect(m_packCatalog, &PhantomPackCatalog::backRequested, this, [this](bool flame) {
        m_modSource->setCurrentIndex(flame ? 1 : 0);
        selectCategory(Mods, m_category);
    });
    m_categoriesPage = new QWidget;
    auto* body = new QVBoxLayout(m_categoriesPage);
    body->setContentsMargins(24, 22, 24, 22);
    body->setSpacing(16);
    m_banner = new Banner;
    m_banner->setMinimumHeight(190);
    m_banner->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* hero = new QVBoxLayout(m_banner);
    hero->setContentsMargins(30, 32, 30, 24);
    hero->addStretch();
    m_title = label({}, "phantomCategoryTitle");
    m_title->setStyleSheet("color: #E0E0E8;");
    hero->addWidget(m_title);
    m_opacity = new QGraphicsOpacityEffect(m_banner);
    m_opacity->setOpacity(1);
    m_banner->setGraphicsEffect(m_opacity);
    m_transition = new QPropertyAnimation(m_opacity, "opacity", this);
    m_transition->setDuration(155);
    m_transition->setStartValue(0.65);
    m_transition->setEndValue(1.0);
    m_transition->setEasingCurve(QEasingCurve::OutCubic);
    body->addWidget(m_banner, 1);

    auto* details = new QFrame;
    details->setObjectName("phantomPanel");
    auto* detailsLayout = new QHBoxLayout(details);
    detailsLayout->setContentsMargins(20, 14, 20, 14);
    detailsLayout->setSpacing(26);
    auto* copy = new QVBoxLayout;
    m_description = label({});
    m_instance = label({});
    copy->addWidget(m_description);
    copy->addWidget(m_instance);
    copy->addStretch();
    detailsLayout->addLayout(copy, 1);
    m_controls = new QStackedWidget;
    detailsLayout->addWidget(m_controls, 2);
    body->addWidget(details);
    m_pages->addWidget(m_categoriesPage);
    m_profile = new QWidget;
    auto* profileLayout = new QVBoxLayout(m_profile);
    profileLayout->setContentsMargins(PhantomVisuals::gutter, PhantomVisuals::gutter, PhantomVisuals::gutter, PhantomVisuals::gutter);
    profileLayout->addWidget(label(tr("Личный профиль"), "phantomTitle"));
    auto* profilePanel = new QFrame;
    profilePanel->setObjectName("phantomPanel");
    auto* profileContents = new QVBoxLayout(profilePanel);
    m_profileAccount = label({});
    profileContents->addWidget(label(tr("Аккаунт Minecraft"), "phantomHeading"));
    profileContents->addWidget(m_profileAccount);
    m_profileAccounts = new QToolButton;
    m_profileAccounts->setText(tr("Управление аккаунтами"));
    m_profileAccounts->setPopupMode(QToolButton::InstantPopup);
    profileContents->addWidget(m_profileAccounts, 0, Qt::AlignLeft);
    auto* preferences = new QPushButton(tr("Предпочтения Discover"));
    preferences->setObjectName("phantomSecondary");
    profileContents->addWidget(preferences, 0, Qt::AlignLeft);
    connect(preferences, &QPushButton::clicked, this, &PhantomHome::showDiscover);
    profileLayout->addWidget(profilePanel);
    profileLayout->addStretch();
    m_pages->addWidget(m_profile);
    m_pages->addWidget(library);
    outer->addWidget(m_pages, 1);

    auto* vanilla = new QWidget;
    auto* vanillaLayout = new QVBoxLayout(vanilla);
    auto* versionRow = new QHBoxLayout;
    m_versionKind = new QComboBox;
    m_versionKind->setObjectName("phantomVersionKind");
    m_versionKind->setAccessibleName(tr("Тип версии"));
    m_versionKind->addItems({ tr("Релизы"), tr("Снимки и эксперименты"), tr("Старые версии") });
    m_version = new QComboBox;
    m_version->setAccessibleName(tr("Версия Minecraft"));
    m_version->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_version->setMinimumContentsLength(12);
    versionRow->addWidget(m_versionKind);
    versionRow->addWidget(m_version, 1);
    vanillaLayout->addLayout(versionRow);
    auto* launchRow = new QHBoxLayout;
    m_play = new QPushButton(tr("Играть"));
    m_play->setObjectName("phantomPrimary");
    m_play->setProperty("vanillaPlay", true);
    m_retry = new QPushButton(tr("Повторить"));
    m_versionStatus = label({});
    launchRow->addWidget(m_versionStatus, 1);
    launchRow->addWidget(m_retry);
    launchRow->addWidget(m_play);
    vanillaLayout->addLayout(launchRow);
    m_controls->addWidget(vanilla);
    connect(m_versionKind, &QComboBox::currentIndexChanged, this, &PhantomHome::refreshVersions);
    connect(m_play, &QPushButton::clicked, this, [this] { emit playRequested(m_version->currentData().toString()); });
    connect(m_retry, &QPushButton::clicked, this, &PhantomHome::versionsRequested);

    auto* mods = new QWidget;
    auto* modsLayout = new QVBoxLayout(mods);
    modsLayout->addWidget(label(tr("Каталог использует тематический поиск Modrinth и CurseForge.")));
    auto* modsRow = new QHBoxLayout;
    m_modKind = new QComboBox;
    m_modKind->setObjectName("phantomModKind");
    m_modKind->setAccessibleName(tr("Тип содержимого"));
    m_modKind->addItems({ tr("Отдельные моды"), tr("Готовые сборки") });
    PhantomVisuals::prepareComboBox(m_modKind, false);
    m_modSource = new QComboBox;
    m_modSource->setObjectName("phantomModSource");
    m_modSource->setAccessibleName(tr("Источник сборок"));
    m_modSource->addItems({ QStringLiteral("Modrinth"), QStringLiteral("CurseForge") });
    m_modSource->setVisible(false);
    PhantomVisuals::prepareComboBox(m_modSource, false);
    auto* openCatalog = new QPushButton(tr("Открыть каталог"));
    openCatalog->setObjectName("phantomOpenCatalog");
    modsRow->addWidget(m_modKind, 1);
    modsRow->addWidget(m_modSource);
    modsRow->addWidget(openCatalog);
    modsLayout->addLayout(modsRow);
    m_controls->addWidget(mods);
    connect(openCatalog, &QPushButton::clicked, this, [this] {
        const auto& query = categories[Mods][m_category].search;
        if (m_modKind->currentIndex() == 0) {
            emit modCatalogRequested(query);
            return;
        }
        m_pages->setCurrentWidget(m_packCatalog);
        m_packCatalog->open(query, m_modSource->currentIndex() == 1);
    });
    connect(m_modKind, &QComboBox::currentIndexChanged, this, [this](int index) { m_modSource->setVisible(index == 1); });

    auto* servers = new QWidget;
    auto* serversLayout = new QVBoxLayout(servers);
    serversLayout->addWidget(label(tr("Личный список. Публичный каталог пока не подключён.")));
    m_servers = new QListWidget;
    m_servers->setAccessibleName(tr("Сохранённые серверы"));
    m_servers->setFixedHeight(86);
    serversLayout->addWidget(m_servers);
    auto* serverRow = new QHBoxLayout;
    m_favoritesOnly = new QCheckBox(tr("Избранное"));
    auto* add = new QPushButton(tr("Добавить"));
    auto* favorite = new QPushButton(tr("В избранное"));
    auto* join = new QPushButton(tr("Подключиться"));
    serverRow->addWidget(m_favoritesOnly);
    serverRow->addStretch();
    serverRow->addWidget(add);
    serverRow->addWidget(favorite);
    serverRow->addWidget(join);
    serversLayout->addLayout(serverRow);
    m_controls->addWidget(servers);
    connect(m_favoritesOnly, &QCheckBox::toggled, this, &PhantomHome::refreshServers);
    connect(add, &QPushButton::clicked, this, &PhantomHome::addServer);
    connect(m_servers, &QListWidget::currentItemChanged, this, [this, favorite, join](QListWidgetItem* item) {
        const bool starred = item && m_serverEntries[item->data(Qt::UserRole).toInt()].toObject()["favorite"].toBool();
        favorite->setText(starred ? tr("Из избранного") : tr("В избранное"));
        favorite->setEnabled(item != nullptr);
        join->setEnabled(item != nullptr);
    });
    favorite->setEnabled(false);
    join->setEnabled(false);
    connect(favorite, &QPushButton::clicked, this, [this] {
        const auto* item = m_servers->currentItem();
        if (!item)
            return;
        const int index = item->data(Qt::UserRole).toInt();
        auto entry = m_serverEntries[index].toObject();
        entry["favorite"] = !entry["favorite"].toBool();
        m_serverEntries.replace(index, entry);
        emit serverEntriesChanged(m_serverEntries);
        refreshServers();
    });
    connect(join, &QPushButton::clicked, this, [this] {
        if (const auto* item = m_servers->currentItem())
            emit serverRequested(item->text());
    });

    auto* maps = new QWidget;
    auto* mapsLayout = new QVBoxLayout(maps);
    mapsLayout->addWidget(label(tr("Откройте миры выбранной установки, чтобы добавить скачанную карту. Онлайн-каталог в разработке.")));
    auto* openMaps = new QPushButton(tr("Открыть миры установки"));
    mapsLayout->addWidget(openMaps, 0, Qt::AlignRight);
    m_controls->addWidget(maps);
    connect(openMaps, &QPushButton::clicked, this, &PhantomHome::worldsRequested);

    auto* bottom = new QFrame;
    bottom->setObjectName("phantomBottom");
    auto* footer = new QHBoxLayout(bottom);
    footer->setContentsMargins(24, 8, 24, 8);
    footer->setSpacing(10);
    auto addNav = [this, footer](const QString& name, PhantomVisuals::Icon glyph, void (PhantomHome::*signal)()) {
        auto* button = new QToolButton;
        button->setText(name);
        button->setAccessibleName(name);
        button->setProperty("phantomNav", true);
        button->setIcon(PhantomVisuals::icon(glyph));
        button->setIconSize(QSize(21, 21));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setMinimumHeight(57);
        footer->addWidget(button, 1);
        connect(button, &QToolButton::clicked, this, signal);
        return button;
    };
    using PhantomVisuals::Icon;
    m_libraryButton = addNav(tr("Библиотека"), Icon::Library, &PhantomHome::showLibrary);
    m_libraryButton->setCheckable(true);
    auto* skins = addNav(tr("Скины"), Icon::Skin, &PhantomHome::showSkins);
    skins->setCheckable(true);
    connect(m_pages, &QStackedWidget::currentChanged, this, [this, skins] {
        skins->setChecked(m_pages->currentWidget() == m_skins);
    });
    connect(skins, &QToolButton::clicked, this, [skins] { skins->setChecked(true); });
    addNav(tr("Загрузки"), Icon::Download, &PhantomHome::downloadsRequested);
    addNav(tr("Оформление"), Icon::Appearance, &PhantomHome::appearanceRequested);
    addNav(tr("Настройки"), Icon::Settings, &PhantomHome::settingsRequested);
    m_animations = new QAction(tr("Анимации"), this);
    m_animations->setCheckable(true);
    m_animations->setChecked(true);
    connect(m_animations, &QAction::toggled, this, [this](bool enabled) {
        if (!enabled) {
            m_transition->stop();
            m_opacity->setOpacity(1);
        }
        emit animationPreferenceChanged(enabled);
    });

    outer->addWidget(bottom);
    selectCategory(Vanilla, 0);
    m_transition->stop();
    m_opacity->setOpacity(1);
    setVersionStatus(tr("Загрузка версий…"), false);
    showDiscover();
}

void PhantomHome::setAccountMenu(QMenu* menu, const QString& label, const QString& accountType)
{
    PhantomVisuals::prepareMenu(menu);
    m_profileAccounts->setMenu(menu);
    m_account->setText(label.isEmpty() ? tr("Гость") : label);
    m_profileAccount->setText(label.isEmpty() ? tr("Вход не выполнен") : label + QStringLiteral(" · ") + accountType);
}

void PhantomHome::setUtilitiesMenu(QMenu* menu)
{
    for (auto* action : menu->actions()) {
        if (action->objectName() == "phantomFullScreen") {
            m_windowMode->setText(tr("Полноэкранный режим"));
            m_windowMode->show();
            connect(m_windowMode, &QToolButton::clicked, action, &QAction::trigger);
            connect(action, &QAction::toggled, m_windowMode, [this](bool full) {
                m_windowMode->setText(full ? tr("Оконный режим") : tr("Полноэкранный режим"));
                m_fullScreenBanner = full;
                m_discoverPage->setFullScreenBanner(full);
                refreshCategoryBanner();
            });
            break;
        }
    }
    menu->addSeparator();
    menu->addAction(tr("Новая установка"), this, &PhantomHome::newInstanceRequested);
    menu->addAction(m_animations);
    PhantomVisuals::prepareMenu(menu);
    m_utilities->setMenu(menu);
}

void PhantomHome::setSelectedInstance(const QString& name)
{
    m_instance->setText(name.isEmpty() ? tr("Установка не выбрана") : tr("Выбрана установка: %1").arg(name));
}

void PhantomHome::setAnimationsEnabled(bool enabled)
{
    m_animations->setChecked(enabled);
}

void PhantomHome::setVersions(const QList<QPair<QString, QString>>& versions)
{
    m_versions = versions;
    m_discoverPage->setVersions(versions);
    m_packCatalog->setVersions(versions);
    refreshVersions();
}

void PhantomHome::setVersionStatus(const QString& text, bool canRetry)
{
    m_versionStatus->setText(text);
    m_retry->setVisible(canRetry);
    m_play->setEnabled(m_version->count() > 0);
}

void PhantomHome::refreshVersions()
{
    const auto previous = m_version->currentData().toString();
    const QSignalBlocker blocker(m_version);
    m_version->clear();
    const int kind = m_versionKind->currentIndex();
    for (const auto& [version, type] : m_versions) {
        if (versionKind(type) == kind)
            m_version->addItem(version, version);
    }
    m_version->setCurrentIndex(qMax(0, m_version->findData(previous)));
    m_play->setEnabled(m_version->count() > 0);
}

void PhantomHome::selectCategory(Section section, int index)
{
    const bool wasLibrary = libraryVisible();
    m_section = section;
    m_category = index;
    m_tabs[section]->setChecked(true);
    m_libraryButton->setChecked(false);
    m_pages->setCurrentWidget(m_categoriesPage);
    m_controls->setCurrentIndex(section);
    if (section == Servers)
        refreshServers();
    const auto& category = categories[section][index];
    refreshCategoryBanner();
    m_title->setText(category.title);
    m_description->setText(category.description);
    if (m_animations->isChecked()) {
        m_transition->stop();
        m_transition->start();
    }
    if (wasLibrary)
        emit libraryVisibilityChanged(false);
}

void PhantomHome::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_pages->currentWidget() == m_categoriesPage && m_compactBanner != (width() < 1160))
        refreshCategoryBanner();
}

void PhantomHome::refreshCategoryBanner()
{
    m_compactBanner = width() < 1160;
    static_cast<Banner*>(m_banner)->setSource(QDir(m_dataRoot).filePath("banners/" + sectionIds[m_section]),
                                            categories[m_section][m_category].id, m_compactBanner, m_fullScreenBanner);
}

void PhantomHome::showDiscover()
{
    const bool wasLibrary = libraryVisible();
    m_pages->setCurrentWidget(m_discoverPage);
    m_libraryButton->setChecked(false);
    m_discoverTab->setChecked(true);
    if (wasLibrary)
        emit libraryVisibilityChanged(false);
}

void PhantomHome::showSkins()
{
    if (!m_skins) {
        m_skins = new PhantomSkins(m_dataRoot);
        m_pages->addWidget(m_skins);
    }
    const bool wasLibrary = libraryVisible();
    m_pages->setCurrentWidget(m_skins);
    m_libraryButton->setChecked(false);
    clearUpperSelection();
    if (wasLibrary)
        emit libraryVisibilityChanged(false);
}

void PhantomHome::showProfile()
{
    const bool wasLibrary = libraryVisible();
    m_pages->setCurrentWidget(m_profile);
    m_libraryButton->setChecked(false);
    clearUpperSelection();
    if (wasLibrary)
        emit libraryVisibilityChanged(false);
}

void PhantomHome::clearUpperSelection()
{
    auto* group = m_discoverTab->group();
    group->setExclusive(false);
    if (auto* checked = group->checkedButton())
        checked->setChecked(false);
    group->setExclusive(true);
}

void PhantomHome::showLibrary()
{
    m_pages->setCurrentWidget(m_library);
    clearUpperSelection();
    m_libraryButton->setChecked(true);
    emit libraryVisibilityChanged(true);
}

bool PhantomHome::libraryVisible() const
{
    return m_pages->currentWidget() == m_library;
}

void PhantomHome::setServerEntries(const QJsonArray& entries)
{
    m_serverEntries = entries;
    refreshServers();
}

void PhantomHome::refreshServers()
{
    if (m_section != Servers)
        return;

    m_servers->clear();
    const auto category = categories[Servers][m_category].id;
    for (int i = 0; i < m_serverEntries.size(); ++i) {
        const auto entry = m_serverEntries[i].toObject();
        if (entry["category"].toString() != category || (m_favoritesOnly->isChecked() && !entry["favorite"].toBool()))
            continue;
        auto* item = new QListWidgetItem(entry["address"].toString(), m_servers);
        item->setData(Qt::UserRole, i);
    }
    m_servers->setCurrentRow(0);
}

void PhantomHome::addServer()
{
    bool accepted = false;
    const auto address = QInputDialog::getText(this, tr("Добавить сервер"), tr("Адрес Minecraft (сервер или сервер:порт)"),
                                               QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted)
        return;
    const auto url = QUrl(QStringLiteral("minecraft://") + address, QUrl::StrictMode);
    if (address.isEmpty() || !url.isValid() || url.host().isEmpty() || !url.path().isEmpty() || url.hasQuery() ||
        url.hasFragment() || address.contains('@') || url.port(-1) == 0) {
        QMessageBox::information(this, tr("Некорректный адрес"), tr("Введите имя сервера или адрес вида сервер:порт."));
        return;
    }

    const auto category = categories[Servers][m_category].id;
    for (const auto& value : m_serverEntries) {
        const auto entry = value.toObject();
        if (entry["category"].toString() == category && entry["address"].toString().compare(address, Qt::CaseInsensitive) == 0)
            return;
    }
    m_serverEntries.append(QJsonObject{ { "address", address }, { "category", category }, { "favorite", false } });
    emit serverEntriesChanged(m_serverEntries);
    m_favoritesOnly->setChecked(false);
    refreshServers();
}
