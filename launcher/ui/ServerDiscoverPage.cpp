// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomMotion.h"
#include "ServerDiscoverPage.h"
#include "PhantomServersPage.h"
#include "PhantomVisuals.h"
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <utility>

using namespace PhantomServers;

ServerDiscoverPage::ServerDiscoverPage(PhantomServersPage* catalog) : m_catalog(catalog)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("serverDiscoverScroll");
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setAccessibleName(tr("Подбор серверов"));
    layout->addWidget(m_scroll, 1);
    auto* canvas = new QWidget;
    canvas->setObjectName("discoverCanvas");
    auto* body = new QVBoxLayout(canvas);
    body->setContentsMargins(24, 12, 24, 12);
    body->setSpacing(12);
    m_scroll->setWidget(canvas);

    m_form = new QFrame;
    m_form->setObjectName("phantomPanel");
    auto* form = new QVBoxLayout(m_form);
    form->setContentsMargins(16, 16, 16, 16);
    form->setSpacing(10);
    form->addWidget(PhantomVisuals::label(tr("Подбор серверов"), "phantomTitle"));
    form->addWidget(PhantomVisuals::label(tr("Предпочтительные режимы игры"), "discoverGroupTitle"));
    auto* tags = new PhantomVisuals::ChipLayout;
    const QStringList modes{ "survival", "rpg", "anarchy", "minigames", "skyblock", "vanilla", "modded" };
    for (const auto& id : modes) {
        auto* chip = new PhantomVisuals::Chip(categoryName(id));
        chip->setProperty("modeId", id);
        m_tags.append(chip);
        tags->addWidget(chip);
        connect(chip, &QPushButton::toggled, this, &ServerDiscoverPage::changed);
    }
    form->addLayout(tags);

    m_fields = new QBoxLayout(QBoxLayout::LeftToRight);
    m_fields->setSpacing(12);
    auto* preferences = new QVBoxLayout;
    auto* details = new QVBoxLayout;
    m_fields->addLayout(preferences, 1);
    m_fields->addLayout(details, 1);
    form->addLayout(m_fields);
    auto combo = [this](QVBoxLayout* column, const QString& title, const QStringList& items) {
        auto* box = new PhantomVisuals::ComboBox;
        box->setObjectName("phantomField");
        box->setMinimumWidth(220);
        box->setMaximumWidth(360);
        box->setAccessibleName(title);
        box->addItems(items);
        auto* caption = PhantomVisuals::label(title, "discoverGroupTitle");
        caption->setBuddy(box);
        column->addWidget(caption);
        column->addWidget(box, 0, Qt::AlignLeft);
        connect(box, &QComboBox::currentIndexChanged, this, &ServerDiscoverPage::changed);
        return box;
    };
    m_band = combo(preferences, tr("Предпочтительный онлайн"),
                   { tr("Неважно"), tr("До 100 игроков"), tr("100–1000 игроков"), tr("Более 1000 игроков") });
    m_priority = combo(preferences, tr("Что для тебя важнее всего?"),
                       { tr("Всё одинаково важно"), tr("Подходящий режим игры"), tr("Количество игроков"), tr("Тематика") });
    m_theme = combo(details, tr("Тематика"), { tr("Любая") });
    for (const auto& theme : { "pvp", "towny", "economy", "parkour", "factions", "creative" })
        m_theme->addItem(themeName(QString::fromLatin1(theme)), QString::fromLatin1(theme));
    m_version = combo(details, tr("Версия Minecraft"), { tr("Любая") });
    m_version->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_version->setMinimumContentsLength(12);
    m_versionHint = PhantomVisuals::label(tr("Выбранная версия обязательна. Сверяемся с данными каталога и заявленной версией сервера. Совместимость клиента нужно проверить отдельно."), "phantomMuted");
    m_versionHint->setWordWrap(true);
    form->addWidget(m_versionHint);
    connect(m_version, &QComboBox::currentIndexChanged, this, [this](int index) { m_versionHint->setVisible(index > 0); });
    body->addWidget(m_form);
    m_results = new QFrame;
    m_results->setObjectName("phantomPanel");
    auto* results = new QVBoxLayout(m_results);
    results->setContentsMargins(16, 16, 16, 16);
    results->setSpacing(10);
    m_resultActions = new QHBoxLayout;
    m_resultActions->setSpacing(PhantomVisuals::resultGap);
    m_resultActions->addWidget(PhantomVisuals::label(tr("Результаты"), "phantomTitle"), 1);
    m_back = new PhantomMotion::Button(tr("Изменить фильтры"));
    m_back->setObjectName("phantomSecondary");
    m_back->setFixedHeight(PhantomVisuals::resultButtonHeight);
    m_resultActions->addWidget(m_back);
    results->addLayout(m_resultActions);
    m_resultCards = new QGridLayout;
    m_resultCards->setSpacing(PhantomVisuals::resultGap);
    results->addLayout(m_resultCards);
    body->addWidget(m_results);
    body->addStretch();
    m_summary = PhantomVisuals::label({}, "serverDiscoverStatus");
    body->insertWidget(0, m_summary);
    m_summary->hide();
    auto* footer = new QWidget;
    m_formActions = new QHBoxLayout(footer);
    m_formActions->setContentsMargins(24, 6, 24, 10);
    m_formActions->addStretch();
    m_search = new PhantomMotion::Button(tr("Подобрать серверы"));
    m_search->setObjectName("phantomPrimary");
    m_formActions->addWidget(m_search);
    layout->addWidget(footer);
    connect(m_back, &QPushButton::clicked, this, [this] { showForm(true); });
    connect(m_search, &QPushButton::clicked, this, [this] { if (m_job) cancel(); else start(); });
    restore({});
    showForm(true);
}

QJsonObject ServerDiscoverPage::settings() const
{
    QJsonArray tags;
    for (auto* chip : m_tags)
        if (chip->isChecked()) tags.append(chip->property("modeId").toString());
    QJsonObject saved{ { "schema", 2 }, { "modes", tags }, { "version", m_version->currentData().toString() },
                       { "band", m_band->currentIndex() }, { "theme", m_theme->currentIndex() },
                       { "priority", m_priority->currentIndex() } };
    if (!m_legacy.isEmpty())
        saved.insert("legacy", m_legacy);
    return saved;
}

void ServerDiscoverPage::restore(const QJsonObject& saved)
{
    const QSignalBlocker block(this);
    for (auto* chip : m_tags)
        chip->setChecked(saved["modes"].toArray().contains(chip->property("modeId").toString()));
    const auto version = saved["version"].toString();
    if (!version.isEmpty() && m_version->findData(version) < 0)
        m_version->addItem(version, version);
    m_version->setCurrentIndex(qMax(0, m_version->findData(version)));
    m_versionHint->setVisible(m_version->currentIndex() > 0);
    m_theme->setCurrentIndex(qBound(0, saved["theme"].toInt(), m_theme->count() - 1));
    m_legacy = saved["legacy"].toObject();
    int band = saved["band"].toInt();
    int priority = saved["priority"].toInt();
    if (!saved.isEmpty() && saved["schema"].toInt() < 2) {
        m_legacy = saved;
        // The old 50–199 band overlaps both new bands. Prefer the one containing most of it.
        constexpr int bands[]{ 0, 1, 2, 2, 3 };
        band = bands[qBound(0, band, 4)];
        if (band == 0 && saved["community"].toInt() > 0)
            band = saved["community"].toInt() == 1 ? 1 : 2;
        const int mode = saved["modeWeight"].toInt(2);
        const int online = saved["sizeWeight"].toInt(1);
        const int theme = saved["themeWeight"].toInt(0);
        priority = mode > qMax(online, theme) ? 1 : online > qMax(mode, theme) ? 2 : theme > qMax(mode, online) ? 3 : 0;
    }
    m_band->setCurrentIndex(qBound(0, band, m_band->count() - 1));
    m_priority->setCurrentIndex(qBound(0, priority, m_priority->count() - 1));
}

void ServerDiscoverPage::setVersions(const QList<QPair<QString, QString>>& versions)
{
    const auto selected = m_version->currentData().toString();
    const QSignalBlocker block(m_version);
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

Preferences ServerDiscoverPage::preferences() const
{
    Preferences p;
    for (auto* chip : m_tags)
        if (chip->isChecked()) p.modes.append(chip->property("modeId").toString());
    p.version = m_version->currentData().toString();
    p.onlineBand = m_band->currentIndex();
    p.theme = m_theme->currentData().toString();
    const int priority = m_priority->currentIndex();
    p.modeWeight = priority == 1 ? Discover::primaryWeight : Discover::secondaryWeight;
    p.sizeWeight = priority == 2 ? Discover::primaryWeight : Discover::secondaryWeight;
    p.themeWeight = priority == 3 ? Discover::primaryWeight : Discover::secondaryWeight;
    return p;
}

void ServerDiscoverPage::showForm(bool form)
{
    auto* actions = form ? m_formActions : m_resultActions;
    if (actions->indexOf(m_search) == -1)
        actions->addWidget(m_search);
    m_search->setMinimumWidth(form ? 184 : 0);
    m_search->setFixedHeight(form ? m_search->sizeHint().height() : PhantomVisuals::resultButtonHeight);
    m_search->show();
    m_form->setVisible(form);
    m_results->setVisible(!form);
    m_formActions->parentWidget()->setVisible(form);
    m_scroll->verticalScrollBar()->setValue(0);
    m_summary->hide();
}

void ServerDiscoverPage::start()
{
    m_job = new QObject(this);
    m_query = preferences();
    m_urls = recommendationPages(m_query);
    m_entries.clear();
    m_error.clear();
    m_form->setEnabled(false);
    m_back->setEnabled(false);
    m_summary->setText(tr("Подбираем серверы…"));
    m_summary->show();
    m_search->setText(tr("Отменить"));
    QTimer::singleShot(0, m_job, [this] { nextPage(); });
}

void ServerDiscoverPage::nextPage()
{
    if (m_urls.isEmpty()) {
        finish();
        return;
    }
    m_catalog->fetchPublic(m_urls.takeFirst(), 1, m_job, [this](PublicPage page, QString error) {
        m_entries.append(page.entries);
        m_error = error;
        if (!error.isEmpty()) m_urls.clear();
        QTimer::singleShot(0, m_job, [this] { nextPage(); });
    });
}

void ServerDiscoverPage::completeRequest()
{
    delete std::exchange(m_job, nullptr);
    m_form->setEnabled(true);
    m_back->setEnabled(true);
    m_search->setText(tr("Подобрать серверы"));
}

void ServerDiscoverPage::cancel()
{
    completeRequest();
    m_summary->setText(tr("Подбор отменён."));
}

void ServerDiscoverPage::hideEvent(QHideEvent* event)
{
    if (m_job)
        cancel();
    QWidget::hideEvent(event);
}

void ServerDiscoverPage::finish()
{
    completeRequest();
    qDeleteAll(m_cards);
    m_cards.clear();
    const auto matches = recommend(m_entries, m_query);
    for (const auto& match : matches)
        m_cards.append(m_catalog->card(match.entry, match.reason));
    layoutResults();
    showForm(false);
    QStringList messages;
    if (!m_error.isEmpty()) messages.append(m_error);
    if (matches.isEmpty() && m_error.isEmpty())
        messages.append(tr("Серверы не найдены. Попробуйте изменить критерии."));
    m_summary->setText(messages.join(' '));
    m_summary->setVisible(!messages.isEmpty());
}

void ServerDiscoverPage::layoutResults()
{
    m_columns = width() >= 1230 && m_cards.size() > 1 ? 2 : 1;
    m_resultCards->setColumnStretch(0, 1);
    m_resultCards->setColumnStretch(1, m_columns == 2 ? 1 : 0);
    for (auto* card : m_cards)
        m_resultCards->removeWidget(card);
    for (int i = 0; i < m_cards.size(); ++i)
        m_resultCards->addWidget(m_cards[i], i / m_columns, i % m_columns);
}

void ServerDiscoverPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_fields->setDirection(width() >= 720 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    if ((width() >= 1230 && m_cards.size() > 1 ? 2 : 1) != m_columns)
        layoutResults();
}
