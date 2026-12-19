// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#include "ServerDiscoverPage.h"
#include "PhantomServersPage.h"
#include "PhantomVisuals.h"
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QFrame>
#include <QResizeEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTimer>
#include <QSignalBlocker>
#include <utility>

using namespace PhantomServers;

ServerDiscoverPage::ServerDiscoverPage(PhantomServersPage* catalog) : m_catalog(catalog)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 8, 24, 12);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("serverDiscoverScroll");
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_scroll, 1);
    auto* canvas = new QWidget;
    canvas->setObjectName("discoverCanvas");
    auto* body = new QVBoxLayout(canvas);
    m_scroll->setWidget(canvas);
    auto* panel = new QFrame;
    panel->setObjectName("phantomPanel");
    panel->setMaximumWidth(1050);
    m_form = panel;
    auto* form = new QVBoxLayout(m_form);
    form->setContentsMargins(18, 14, 18, 14);
    form->setSpacing(9);
    form->addWidget(PhantomVisuals::label(tr("Подбор серверов"), "phantomTitle"));
    m_modes = new QTabBar;
    m_modes->setObjectName("phantomServerTabs");
    m_modes->addTab(tr("Быстрый"));
    m_modes->addTab(tr("Расширенный"));
    m_modes->setExpanding(false);
    m_modes->setDrawBase(false);
    form->addWidget(m_modes);
    form->addWidget(PhantomVisuals::label(tr("Предпочтительные режимы игры"), "discoverPanelTitle"));
    auto* tags = new QGridLayout;
    const QStringList names{ tr("Выживание"), tr("Мини-игры"), tr("Анархия"), tr("RPG"), tr("SkyBlock"), tr("Ваниль"), tr("С модами") };
    for (int i = 0; i < names.size(); ++i) {
        auto* chip = new QPushButton(names[i]);
        chip->setObjectName("phantomMode");
        chip->setCheckable(true);
        chip->setProperty("modeId", categoryIds()[i]);
        m_tags.append(chip);
        tags->addWidget(chip, i / 4, i % 4);
        connect(chip, &QPushButton::toggled, this, &ServerDiscoverPage::changed);
    }
    form->addLayout(tags);
    auto* fields = new QFormLayout;
    auto combo = [this](QFormLayout* rows, const QString& title, const QStringList& items) {
        auto* box = new QComboBox;
        box->setObjectName("phantomField");
        box->setAccessibleName(title);
        box->addItems(items);
        PhantomVisuals::prepareComboBox(box, true);
        auto* label = PhantomVisuals::label(title, "phantomMuted");
        label->setBuddy(box);
        rows->addRow(label, box);
        connect(box, &QComboBox::currentIndexChanged, this, &ServerDiscoverPage::changed);
        return box;
    };
    m_band = combo(fields, tr("Предпочтительный онлайн"), { tr("Любой"), tr("До 50"), "50–199", "200–1000", tr("Более 1000") });
    m_version = new QLineEdit;
    m_version->setObjectName("phantomField");
    m_version->setMaxLength(32);
    m_version->setAccessibleName(tr("Версия Minecraft"));
    m_version->setPlaceholderText(tr("Любая"));
    auto* versionLabel = PhantomVisuals::label(tr("Версия Minecraft"), "phantomMuted");
    versionLabel->setBuddy(m_version);
    fields->addRow(versionLabel, m_version);
    connect(m_version, &QLineEdit::textChanged, this, &ServerDiscoverPage::changed);
    form->addLayout(fields);
    auto* hint = PhantomVisuals::label(tr("Указанная версия обязательна для выдачи. Версия из ответа сервера не гарантирует совместимость клиента."), "phantomMuted");
    hint->setWordWrap(true);
    form->addWidget(hint);
    m_advanced = new QWidget;
    auto* advanced = new QFormLayout(m_advanced);
    m_community = combo(advanced, tr("Сообщество по онлайну"), { tr("Любое"), tr("Небольшое · до 50"), tr("Крупное · от 200") });
    m_theme = combo(advanced, tr("Тематика"), { tr("Любая"), "PvP", "Towny", "Economy", "Parkour", "Factions", "Creative" });
    const QStringList weights{ tr("Низкий"), tr("Средний"), tr("Высокий") };
    m_modeWeight = combo(advanced, tr("Приоритет режимов"), weights);
    m_sizeWeight = combo(advanced, tr("Приоритет онлайна"), weights);
    m_themeWeight = combo(advanced, tr("Приоритет темы"), weights);
    auto* metadata = PhantomVisuals::label(tr("Язык, способ входа и требования к клиентским модам неизвестны."), "phantomMuted");
    metadata->setWordWrap(true);
    advanced->addRow(metadata);
    form->addWidget(m_advanced);
    body->addWidget(m_form);
    m_results = new QWidget;
    auto* grid = new QGridLayout(m_results);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(8);
    body->addWidget(m_results);
    body->addStretch();
    m_summary = PhantomVisuals::label({}, "phantomMuted");
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);
    layout->addWidget(m_summary);
    auto* actions = new QHBoxLayout;
    actions->addStretch();
    m_back = new QPushButton(tr("Изменить критерии"));
    m_back->setObjectName("phantomSecondary");
    m_search = new QPushButton(tr("Подобрать серверы"));
    m_search->setObjectName("phantomPrimary");
    actions->addWidget(m_back);
    actions->addWidget(m_search);
    layout->addLayout(actions);
    connect(m_modes, &QTabBar::currentChanged, this, [this](int index) {
        m_advanced->setVisible(index == 1);
        emit changed();
    });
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
    return { {"modes", tags}, {"advanced", m_modes->currentIndex() == 1}, {"version", m_version->text()}, {"band", m_band->currentIndex()},
             {"community", m_community->currentIndex()}, {"theme", m_theme->currentIndex()}, {"modeWeight", m_modeWeight->currentIndex()},
             {"sizeWeight", m_sizeWeight->currentIndex()}, {"themeWeight", m_themeWeight->currentIndex()} };
}

void ServerDiscoverPage::restore(const QJsonObject& saved)
{
    const QSignalBlocker block(this);
    for (auto* chip : m_tags)
        chip->setChecked(saved["modes"].toArray().contains(chip->property("modeId").toString()));
    m_version->setText(saved["version"].toString());
    m_modes->setCurrentIndex(saved["advanced"].toBool() ? 1 : 0);
    m_advanced->setVisible(m_modes->currentIndex() == 1);
    auto restoreBox = [&](QComboBox* box, const char* key, int fallback = 0) {
        box->setCurrentIndex(qBound(0, saved[key].toInt(fallback), box->count() - 1));
    };
    restoreBox(m_band, "band");
    restoreBox(m_theme, "theme");
    restoreBox(m_community, "community");
    restoreBox(m_modeWeight, "modeWeight", 2);
    restoreBox(m_sizeWeight, "sizeWeight", 1);
    restoreBox(m_themeWeight, "themeWeight");
}

Preferences ServerDiscoverPage::preferences() const
{
    Preferences p;
    for (auto* chip : m_tags)
        if (chip->isChecked()) p.modes.append(chip->property("modeId").toString());
    p.version = m_version->text().trimmed();
    p.onlineBand = m_band->currentIndex();
    if (m_modes->currentIndex() == 1) {
        p.community = m_community->currentIndex();
        if (m_theme->currentIndex()) p.theme = m_theme->currentText().toLower();
        constexpr int weights[]{Discover::detailWeight, Discover::secondaryWeight, Discover::primaryWeight};
        p.modeWeight = weights[m_modeWeight->currentIndex()];
        p.sizeWeight = weights[m_sizeWeight->currentIndex()];
        p.themeWeight = weights[m_themeWeight->currentIndex()];
    }
    return p;
}

void ServerDiscoverPage::showForm(bool form)
{
    m_form->setVisible(form);
    m_results->setVisible(!form);
    m_back->setVisible(!form);
    m_scroll->verticalScrollBar()->setValue(0);
    if (form)
        m_summary->setText(tr("MinecraftServe.rs · до трёх выборок за подбор"));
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
    m_summary->setText(tr("Получение данных MinecraftServe.rs…"));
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

void ServerDiscoverPage::cancel()
{
    delete std::exchange(m_job, nullptr);
    m_form->setEnabled(true);
    m_back->setEnabled(true);
    m_search->setText(tr("Подобрать серверы"));
    m_summary->setText(tr("Подбор отменён."));
}

void ServerDiscoverPage::hideEvent(QHideEvent* event)
{
    if (m_job) cancel();
    QWidget::hideEvent(event);
}

void ServerDiscoverPage::finish()
{
    cancel();
    qDeleteAll(m_cards);
    m_cards.clear();
    const auto matches = recommend(m_entries, m_query);
    for (const auto& match : matches)
        m_cards.append(m_catalog->card(match.entry, match.reason));
    layoutResults();
    showForm(false);
    QStringList messages;
    if (!m_error.isEmpty()) messages.append(m_error);
    messages.append(tr("В выборке найдено: %1.").arg(matches.size()));
    if (matches.size() < 3)
        messages.append(tr("Можно изменить предпочтения режима, темы или онлайна."));
    m_summary->setText(messages.join(' '));
}

void ServerDiscoverPage::layoutResults()
{
    auto* grid = qobject_cast<QGridLayout*>(m_results->layout());
    m_columns = width() >= 1230 ? 2 : 1;
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, m_columns == 2 ? 1 : 0);
    for (int i = 0; i < m_cards.size(); ++i)
        grid->addWidget(m_cards[i], i / m_columns, i % m_columns);
}

void ServerDiscoverPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if ((width() >= 1230 ? 2 : 1) != m_columns)
        layoutResults();
}
