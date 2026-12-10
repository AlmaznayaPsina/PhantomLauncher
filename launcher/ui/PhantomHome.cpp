// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomHome.h"

#include <QCheckBox>
#include <QButtonGroup>
#include <QFrame>
#include <QUrl>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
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

class Banner : public QWidget {
   public:
    using QWidget::QWidget;

    void setImage(const QString& path)
    {
        m_image = QPixmap(path);
        update();
    }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#1B1B23"));
        if (!m_image.isNull()) {
            const auto scaled = size().scaled(m_image.size(), Qt::KeepAspectRatio);
            const QRect source(QPoint((m_image.width() - scaled.width()) / 2, (m_image.height() - scaled.height()) / 2), scaled);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawPixmap(rect(), m_image, source);
            painter.fillRect(rect(), QColor(16, 16, 20, 72));
            return;
        }

        // Neutral placeholder for a locally supplied wide screenshot.
        painter.setPen(QPen(QColor("#30303B"), 1));
        const int right = width() - 34;
        const int bottom = height() - 34;
        for (int offset : { 0, 24, 48 }) {
            painter.drawLine(width() / 3 + offset, bottom, right, height() / 4 + offset);
        }
        painter.setPen(QPen(QColor("#9855ED"), 2));
        painter.drawLine(30, 30, 70, 30);
    }

   private:
    QPixmap m_image;
};

QLabel* textLabel(const QString& text, const QString& name = {})
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setObjectName(name);
    return label;
}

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
    const QDir folder(QDir(root).filePath("banners/" + section));
    for (const auto& extension : { ".png", ".jpg", ".jpeg", ".webp" }) {
        const auto candidate = folder.filePath(category + extension);
        if (QFileInfo(candidate).isFile())
            return candidate;
    }
    return {};
}

PhantomHome::PhantomHome(QWidget* library, const QString& dataRoot, QWidget* parent)
    : QWidget(parent), m_dataRoot(dataRoot), m_library(library)
{
    setObjectName("phantomHome");
    setStyleSheet(R"(
        QWidget#phantomHome { background: palette(window); }
        QFrame#phantomTop, QFrame#phantomBottom, QFrame#phantomPanel { background: palette(base); }
        QLabel#phantomBrand { font-size: 15px; font-weight: bold; }
        QLabel#phantomTitle { font-size: 28px; font-weight: bold; }
        QLabel#phantomSection { color: palette(link); font-weight: bold; }
        QToolButton[phantomTab="true"], QPushButton[phantomNav="true"] { border: 0; padding: 8px 12px; }
        QToolButton[phantomTab="true"]:checked, QPushButton[phantomNav="true"]:checked {
            border-bottom: 2px solid palette(highlight); font-weight: bold;
        }
        QToolButton[phantomTab="true"]:hover, QPushButton[phantomNav="true"]:hover { background: palette(alternate-base); }
        QPushButton#phantomPrimary { background: #9855ED; color: #101014; border: 1px solid #9855ED; padding: 9px; font-weight: bold; }
        QPushButton#phantomPrimary:hover { background: #AC77F1; }
        QPushButton#phantomPrimary:disabled { background: palette(button); color: palette(mid); border-color: palette(mid); }
        QPushButton#phantomPrimary:focus { border-color: palette(text); }
    )");

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* top = new QFrame;
    top->setObjectName("phantomTop");
    auto* header = new QHBoxLayout(top);
    header->setContentsMargins(20, 8, 20, 8);
    auto* mark = new QLabel;
    QPixmap monogram(24, 24);
    monogram.fill(Qt::transparent);
    {
        QPainter painter(&monogram);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath outline;
        outline.moveTo(6, 20);
        outline.lineTo(6, 4);
        outline.lineTo(16, 4);
        outline.lineTo(20, 8);
        outline.lineTo(16, 12);
        outline.lineTo(6, 12);
        painter.setPen(QPen(QColor("#9855ED"), 2.5));
        painter.drawPath(outline);
    }
    mark->setPixmap(monogram);
    header->addWidget(mark);
    header->addWidget(textLabel("Phantom Launcher", "phantomBrand"));
    header->addStretch();
    auto* tabs = new QButtonGroup(this);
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
        button->setMenu(menu);
        button->setPopupMode(QToolButton::InstantPopup);
        header->addWidget(button);
    }
    header->addStretch();
    m_account = new QToolButton;
    m_account->setPopupMode(QToolButton::InstantPopup);
    m_account->setToolButtonStyle(Qt::ToolButtonTextOnly);
    header->addWidget(m_account);
    m_utilities = new QToolButton;
    m_utilities->setText("⋯");
    m_utilities->setAccessibleName(tr("Инструменты лаунчера"));
    m_utilities->setPopupMode(QToolButton::InstantPopup);
    header->addWidget(m_utilities);
    outer->addWidget(top);

    m_pages = new QStackedWidget;
    m_discover = new QWidget;
    auto* body = new QVBoxLayout(m_discover);
    body->setContentsMargins(24, 22, 24, 22);
    body->setSpacing(16);
    m_banner = new Banner;
    m_banner->setMinimumHeight(190);
    m_banner->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* hero = new QVBoxLayout(m_banner);
    hero->setContentsMargins(30, 32, 30, 24);
    hero->addStretch();
    m_title = textLabel({}, "phantomTitle");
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
    m_description = textLabel({});
    m_instance = textLabel({});
    copy->addWidget(m_description);
    copy->addWidget(m_instance);
    copy->addStretch();
    detailsLayout->addLayout(copy, 1);
    m_controls = new QStackedWidget;
    detailsLayout->addWidget(m_controls, 2);
    body->addWidget(details);
    m_pages->addWidget(m_discover);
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
    m_retry = new QPushButton(tr("Повторить"));
    m_versionStatus = textLabel({});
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
    modsLayout->addWidget(textLabel(tr("Каталог использует тематический поиск Modrinth и CurseForge.")));
    auto* modsRow = new QHBoxLayout;
    m_modKind = new QComboBox;
    m_modKind->setObjectName("phantomModKind");
    m_modKind->setAccessibleName(tr("Тип содержимого"));
    m_modKind->addItems({ tr("Отдельные моды"), tr("Готовые сборки") });
    auto* openCatalog = new QPushButton(tr("Открыть каталог"));
    openCatalog->setObjectName("phantomOpenCatalog");
    modsRow->addWidget(m_modKind, 1);
    modsRow->addWidget(openCatalog);
    modsLayout->addLayout(modsRow);
    m_controls->addWidget(mods);
    connect(openCatalog, &QPushButton::clicked, this, [this] {
        emit modCatalogRequested(categories[Mods][m_category].search, m_modKind->currentIndex() == 1);
    });

    auto* servers = new QWidget;
    auto* serversLayout = new QVBoxLayout(servers);
    serversLayout->addWidget(textLabel(tr("Личный список. Публичный каталог пока не подключён.")));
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
    mapsLayout->addWidget(textLabel(tr("Откройте миры выбранной установки, чтобы добавить скачанную карту. Онлайн-каталог в разработке.")));
    auto* openMaps = new QPushButton(tr("Открыть миры установки"));
    mapsLayout->addWidget(openMaps, 0, Qt::AlignRight);
    m_controls->addWidget(maps);
    connect(openMaps, &QPushButton::clicked, this, &PhantomHome::worldsRequested);

    auto* bottom = new QFrame;
    bottom->setObjectName("phantomBottom");
    auto* footer = new QHBoxLayout(bottom);
    footer->setContentsMargins(16, 6, 16, 6);
    auto addNav = [this, footer](const QString& name, void (PhantomHome::*signal)()) {
        auto* button = new QPushButton(name);
        button->setProperty("phantomNav", true);
        footer->addWidget(button);
        connect(button, &QPushButton::clicked, this, signal);
        return button;
    };
    m_libraryButton = addNav(tr("Библиотека"), &PhantomHome::showLibrary);
    m_libraryButton->setCheckable(true);
    addNav(tr("Скины"), &PhantomHome::skinsRequested);
    addNav(tr("Загрузки"), &PhantomHome::downloadsRequested);
    addNav(tr("Оформление"), &PhantomHome::appearanceRequested);
    addNav(tr("Настройки"), &PhantomHome::settingsRequested);
    footer->addStretch();
    m_animations = new QCheckBox(tr("Анимации"));
    m_animations->setChecked(true);
    footer->addWidget(m_animations);
    connect(m_animations, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!enabled) {
            m_transition->stop();
            m_opacity->setOpacity(1);
        }
        emit animationPreferenceChanged(enabled);
    });
    addNav(tr("Новая установка"), &PhantomHome::newInstanceRequested);
    outer->addWidget(bottom);

    selectCategory(Vanilla, 0);
    m_transition->stop();
    m_opacity->setOpacity(1);
    setVersionStatus(tr("Загрузка версий…"), false);
}

void PhantomHome::setAccountMenu(QMenu* menu, const QString& label)
{
    m_account->setMenu(menu);
    m_account->setText(label.isEmpty() ? tr("Аккаунт") : label);
}

void PhantomHome::setUtilitiesMenu(QMenu* menu)
{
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
    m_pages->setCurrentWidget(m_discover);
    m_controls->setCurrentIndex(section);
    if (section == Servers)
        refreshServers();
    const auto& category = categories[section][index];
    static_cast<Banner*>(m_banner)->setImage(bannerPath(m_dataRoot, sectionIds[section], category.id));
    m_title->setText(category.title);
    m_description->setText(category.description);
    if (m_animations->isChecked()) {
        m_transition->stop();
        m_transition->start();
    }
    if (wasLibrary)
        emit libraryVisibilityChanged(false);
}

void PhantomHome::showLibrary()
{
    m_pages->setCurrentWidget(m_library);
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
