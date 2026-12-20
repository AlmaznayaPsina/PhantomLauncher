// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomServersPage.h"
#include "PhantomMotion.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>

#include <algorithm>
#include <utility>
#include <QCryptographicHash>
#include <QBuffer>
#include <QClipboard>
#include <QDialog>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHostAddress>
#include <QImageReader>
#include <QInputDialog>
#include <QLineEdit>
#include <QLocale>
#include <QComboBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

#include "PhantomVisuals.h"
#include "ui/pages/instance/McClient.h"
#include "ui/pages/instance/McResolver.h"

using namespace PhantomServers;

namespace {
constexpr int pageSize = 24;
constexpr int maxPings = 3;
constexpr int timeoutMs = 7000;
constexpr int statusCacheSize = 100;
constexpr int cacheFreshSeconds = 60;
constexpr int maxIconBytes = 256 * 1024;
constexpr int maxIconRequests = 3;

QString keyFor(const QString& address)
{
    return parseAddress(address)->key();
}

auto findAddress(const QList<Entry>& entries, const QString& address)
{
    const auto key = keyFor(address);
    return std::find_if(entries.cbegin(), entries.cend(), [&key](const auto& entry) { return keyFor(entry.address) == key; });
}

QPushButton* button(const QString& text, bool primary = false)
{
    auto* widget = new PhantomMotion::Button(text);
    widget->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return widget;
}

bool safeLink(const QUrl& url)
{
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() && url.userInfo().isEmpty();
}

QString linkedText(const QString& text)
{
    static const QRegularExpression link(QStringLiteral(R"(https://[^\s<>"']+)"));
    QString html;
    qsizetype start = 0;
    for (const auto& match : link.globalMatch(text)) {
        html += text.mid(start, match.capturedStart() - start).toHtmlEscaped();
        const auto label = match.captured().toHtmlEscaped();
        const QUrl url(match.captured(), QUrl::StrictMode);
        html += safeLink(url) ? QStringLiteral("<a href=\"%1\">%2</a>").arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped(), label) : label;
        start = match.capturedEnd();
    }
    html += text.mid(start).toHtmlEscaped();
    return html.replace('\n', "<br>");
}

class CardLine : public QLabel {
   public:
    CardLine(const QString& text, const QString& style) : m_text(text.simplified())
    {
        setObjectName(style);
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setAccessibleName(m_text);
        setToolTip(text.toHtmlEscaped());
    }

   protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QLabel::resizeEvent(event);
        setText(fontMetrics().elidedText(m_text, Qt::ElideRight, contentsRect().width()));
    }

   private:
    QString m_text;
};
class CardCover final : public QLabel {
public:
    std::function<void()> requestIcon;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QLabel::paintEvent(event);
        if (auto request = std::exchange(requestIcon, {}))
            QTimer::singleShot(0, this, std::move(request));
    }
};
}  // namespace

PhantomServersPage::PhantomServersPage(const QString& dataRoot, QWidget* parent, QNetworkAccessManager* network)
    : QWidget(parent),
      m_path(QDir(dataRoot).filePath("phantom-servers.json")),
      m_catalogCache(QDir(dataRoot).filePath("phantom-server-catalog")),
      m_network(network ? network : new QNetworkAccessManager(this)),
      m_searchDelay(new QTimer(this))
{
    setObjectName("phantomServers");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 16, 24, 12);
    layout->setSpacing(10);

    auto* header = new QHBoxLayout;
    header->addWidget(PhantomVisuals::label(tr("Серверы Minecraft"), "phantomTitle"), 1);
    m_source = button(tr("Источник каталога"));
    m_action = button(tr("Обновить"));
    header->addWidget(m_source);
    header->addWidget(m_action);
    layout->addLayout(header);

    m_tabs = new QTabBar;
    m_tabs->setObjectName("phantomServerTabs");
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    for (const auto& title : { tr("Каталог"), tr("Мои серверы"), tr("Избранное"), tr("Недавние") })
        m_tabs->addTab(title);
    layout->addWidget(m_tabs);

    auto* filters = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setObjectName("phantomField");
    m_search->setAccessibleName(tr("Поиск по названию или адресу"));
    m_search->setPlaceholderText(tr("Поиск по названию или адресу"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaxLength(120);
    filters->addWidget(m_search, 1);

    m_version = new PhantomVisuals::ComboBox;
    m_category = new PhantomVisuals::ComboBox;
    m_order = new PhantomVisuals::ComboBox;
    for (auto* control : { m_version, m_category, m_order }) {
        control->setObjectName("phantomField");
        control->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        control->setMinimumContentsLength(12);
        filters->addWidget(control);
    }
    m_version->setAccessibleName(tr("Версия Minecraft"));
    m_category->setAccessibleName(tr("Категория сервера"));
    m_order->setAccessibleName(tr("Сортировка"));
    m_category->addItem(tr("Все категории"), QString());
    const QStringList categoryLabels{ tr("Выживание"), tr("Мини-игры"), tr("Анархия"), tr("RPG"), tr("SkyBlock"),
                                      tr("Ванильные"), tr("Модифицированные") };
    const auto categories = categoryIds();
    for (int i = 0; i < categories.size(); ++i)
        m_category->addItem(categoryLabels.at(i), categories.at(i));
    layout->addLayout(filters);

    m_summary = PhantomVisuals::label({}, "phantomMuted");
    m_summary->setTextFormat(Qt::PlainText);
    layout->addWidget(m_summary);
    m_notice = new PhantomMotion::Notice;
    layout->addWidget(m_notice);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("discoverScroll");
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* canvas = new QWidget;
    canvas->setObjectName("discoverCanvas");
    auto* content = new QVBoxLayout(canvas);
    content->setContentsMargins(0, 0, 0, 0);
    m_skeleton = PhantomMotion::skeleton(2, 130);
    content->addWidget(m_skeleton);
    m_skeleton->hide();
    m_cards = new QGridLayout;
    content->addLayout(m_cards);
    content->addStretch();

    m_cards->setAlignment(Qt::AlignTop);
    m_cards->setContentsMargins(0, 0, 4, 1);
    m_cards->setSpacing(12);
    m_scroll->setWidget(canvas);
    layout->addWidget(m_scroll, 1);
    m_pager = new QWidget;
    auto* pager = new QHBoxLayout(m_pager);
    pager->setContentsMargins(0, 0, 0, 0);
    m_previous = button(tr("Назад"));
    m_next = button(tr("Дальше"));
    m_pageNumber = PhantomVisuals::label({}, "phantomMuted");
    pager->addStretch();
    pager->addWidget(m_previous);
    pager->addWidget(m_pageNumber);
    pager->addWidget(m_next);
    pager->addStretch();
    layout->addWidget(m_pager);

    m_searchDelay->setSingleShot(true);
    m_searchDelay->setInterval(360);
    connect(m_searchDelay, &QTimer::timeout, this, [this] {
        if (isVisible() && publicCatalog())
            requestPublicPage(1);
    });
    connect(m_previous, &QPushButton::clicked, this, [this] { requestPublicPage(m_page - 1); });
    connect(m_next, &QPushButton::clicked, this, [this] { requestPublicPage(m_page + 1); });

    connect(m_source, &QPushButton::clicked, this, &PhantomServersPage::chooseSource);
    connect(m_action, &QPushButton::clicked, this, [this] {
        if (m_tabs->currentIndex() == Custom)
            edit();
        else
            refreshCatalog(true);
    });
    const auto reset = [this] {
        m_visibleLimit = pageSize;
        m_scroll->verticalScrollBar()->setValue(0);
        if (isVisible() && publicCatalog()) {
            m_searchDelay->start();
            m_previous->setEnabled(false);
            m_next->setEnabled(false);
        } else {
            rebuild();
        }
    };
    connect(m_tabs, &QTabBar::currentChanged, this, [this, reset] {
        const QSignalBlocker versionBlock(m_version);
        const QSignalBlocker categoryBlock(m_category);
        const QSignalBlocker searchBlock(m_search);
        const QSignalBlocker orderBlock(m_order);
        m_search->clear();
        m_version->setCurrentIndex(0);
        if (m_version->isEditable())
            m_version->setEditText(m_version->itemText(0));
        m_category->setCurrentIndex(0);
        m_order->setCurrentIndex(0);
        m_notice->showMessage({});
        m_searchDelay->stop();
        delete std::exchange(m_publicJob, nullptr);
        if (isVisible() && publicCatalog())
            requestPublicPage(1);
        else {
            if (publicCatalog())
                m_loaded = false;
            reset();
        }
    });
    connect(m_search, &QLineEdit::textChanged, this, reset);
    connect(m_version, &QComboBox::currentIndexChanged, this, reset);
    connect(m_version, &QComboBox::editTextChanged, this, reset);
    connect(m_category, &QComboBox::currentIndexChanged, this, reset);
    connect(m_order, &QComboBox::currentIndexChanged, this, reset);
    rebuild();
}

void PhantomServersPage::restore(const QJsonArray& legacy)
{
    if (auto state = loadState(m_path)) {
        m_state = std::move(*state);
    } else {
        m_stateReadable = !QFileInfo::exists(m_path);
        m_state = migrateLegacy(legacy);
    }
    rebuild();
}

bool PhantomServersPage::commit(State state)
{
    if (!m_stateReadable || !saveState(m_path, state)) {
        showError(tr("Не удалось сохранить список серверов. Проверьте файл phantom-servers.json и разрешения на запись."));
        return false;
    }
    m_state = std::move(state);
    emit favoritesChanged();
    rebuild();
    return true;
}

void PhantomServersPage::showError(const QString& message)
{
    PhantomVisuals::confirm(this, tr("Серверы Minecraft"), message, tr("Закрыть"), false);
}

void PhantomServersPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    const bool publicExpired = publicCatalog() &&
        (m_offlineFilter || QDateTime::currentSecsSinceEpoch() - m_publicLoadedAt >= cacheFreshSeconds);
    if (!m_loaded || publicExpired)
        refreshCatalog();
    else if (!m_iconFailures.isEmpty())
        rebuild();
    if (m_tabs->currentIndex() == Catalog && (m_reply || m_localJob))
        showLoading();
}

void PhantomServersPage::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (publicCatalog() && (m_publicJob || m_searchDelay->isActive()))
        m_loaded = false;
    m_searchDelay->stop();
    delete std::exchange(m_publicJob, nullptr);
    const bool hadPings = !m_activePings.isEmpty();
    m_skeleton->hide();
    for (auto* ping : std::as_const(m_activePings))
        ping->deleteLater();
    m_activePings.clear();
    if (hadPings)
        rebuild();
}

void PhantomServersPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int columns = event->size().width() >= 1230 ? 2 : 1;
    if (m_columns != columns) {
        m_columns = columns;
        layoutCards();
    }
}

void PhantomServersPage::chooseSource()
{
    QInputDialog dialog(this);
    dialog.setWindowTitle(tr("Источник каталога"));
    dialog.setLabelText(tr("Пустое поле — MinecraftServe.rs. Для своего каталога укажите HTTPS-адрес JSON или абсолютный путь."));
    dialog.setTextValue(m_state.source);
    dialog.resize(640, 160);
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto source = dialog.textValue().trimmed();
    const QUrl url(source, QUrl::StrictMode);
    if (!source.isEmpty() && !QDir::isAbsolutePath(source)
        && (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment())) {
        showError(tr("Укажите HTTPS-адрес или абсолютный путь к JSON-файлу."));
        return;
    }
    if (source.size() > 4096) {
        showError(tr("Адрес источника слишком длинный."));
        return;
    }
    auto state = m_state;
    state.source = source;
    if (!commit(std::move(state)))
        return;
    m_catalog.clear();
    m_catalogMessage.clear();
    refreshCatalog();
}

bool PhantomServersPage::publicCatalog() const
{
    return m_tabs->currentIndex() == Catalog && m_state.source.isEmpty();
}

QString PhantomServersPage::selectedVersion() const
{
    const auto selected = m_version->currentData().toString();
    if (!m_version->isEditable() || (m_version->currentIndex() >= 0
        && m_version->currentText() == m_version->itemText(m_version->currentIndex())))
        return selected;
    return m_version->currentText().trimmed();
}

void PhantomServersPage::refreshCatalog(bool force)
{
    delete std::exchange(m_publicJob, nullptr);
    m_loaded = true;
    if (publicCatalog()) {
        requestPublicPage(force && !m_searchDelay->isActive() ? m_page : 1, force);
        return;
    }
    if (m_reply) {
        auto* old = std::exchange(m_reply, nullptr);
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
    m_payload.clear();
    delete std::exchange(m_localJob, nullptr);
    if (m_state.source.isEmpty())
        return;
    if (QDir::isAbsolutePath(m_state.source)) {
        using LocalCatalog = QPair<bool, std::optional<QList<Entry>>>;
        auto* watcher = new QFutureWatcher<LocalCatalog>(this);
        m_localJob = watcher;
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
            auto [opened, entries] = watcher->result();
            m_localJob = nullptr;
            watcher->deleteLater();
            if (!opened) {
                m_catalogMessage = tr("Не удалось открыть файл каталога.");
                rebuild();
            } else {
                applyCatalog(std::move(entries));
            }
        });
        watcher->setFuture(QtConcurrent::run([path = m_state.source]() -> LocalCatalog {
            QFile file(path);
            if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly))
                return {};
            return { true, readCatalog(file.read(maxCatalogBytes + 1)) };
        }));
        m_catalogMessage = tr("Загрузка каталога…");
        showLoading();
        return;
    }
    const QUrl url(m_state.source, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment()) {
        m_catalogMessage = tr("Некорректный адрес источника.");
        rebuild();
        return;
    }

    m_catalogMessage = tr("Загрузка каталога…");
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "PhantomLauncher");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(timeoutMs);
    auto* reply = m_network->get(request);
    m_reply = reply;
    reply->setReadBufferSize(64 * 1024);
    const auto read = [this, reply] {
        m_payload.append(reply->read(maxCatalogBytes + 1 - m_payload.size()));
        if (m_payload.size() > maxCatalogBytes && !reply->isFinished())
            reply->abort();
    };
    connect(reply, &QNetworkReply::readyRead, this, read);
    connect(reply, &QNetworkReply::finished, this, [this, reply, read] {
        m_reply = nullptr;
        read();
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError && m_payload.size() <= maxCatalogBytes) {
            m_catalogMessage = m_catalog.isEmpty() ? tr("Каталог недоступен. Проверьте интернет или адрес источника.")
                                                   : tr("Не удалось обновить каталог. Показаны предыдущие данные.");
            rebuild();
        } else {
            catalogFinished(m_payload);
        }
        m_payload.clear();
    });
    QTimer::singleShot(timeoutMs, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    showLoading();
}

void PhantomServersPage::requestPublicPage(int page, bool force)
{
    if (force && m_publicJob)
        return;
    m_searchDelay->stop();
    if (m_reply) {
        auto* old = std::exchange(m_reply, nullptr);
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
    const auto url = publicCatalogUrl(m_search->text(), selectedVersion(), m_category->currentData().toString(),
                                      Order(m_order->currentData().toInt()), page);
    delete std::exchange(m_localJob, nullptr);
    delete m_publicJob;
    m_publicJob = new QObject(this);
    m_loaded = true;
    m_catalogMessage = tr("Загрузка каталога MinecraftServe.rs…");
    fetchPublic(url, page, m_publicJob, [this, page, force](PublicPage result, QString error) {
        std::exchange(m_publicJob, nullptr)->deleteLater();
        if (!error.isEmpty()) {
            if (force && !m_catalog.isEmpty()) {
                const auto updated = QDateTime::fromSecsSinceEpoch(m_publicLoadedAt);
                m_catalogMessage = error + tr(" Показаны предыдущие данные. Последнее обновление: %1.")
                                               .arg(QLocale().toString(updated, QLocale::ShortFormat));
                rebuild();
            } else if (result.stale) {
                const auto updated = QDateTime::fromSecsSinceEpoch(result.fetchedAt);
                m_catalogMessage = error + tr(" Показана сохранённая страница. Последнее обновление: %1.")
                                               .arg(QLocale().toString(updated, QLocale::ShortFormat));
                showPublicPage(std::move(result), page, false);
            } else {
                catalogError(error);
            }
            return;
        }
        m_catalogMessage.clear();
        showPublicPage(std::move(result), page, false);
    }, force);
    if (m_publicJob)
        showLoading();
}

void PhantomServersPage::fetchPublic(const QUrl& url, int page, QObject* job, PageCallback done, bool force)
{
    std::optional<PublicPage> saved;
    QFile cached(catalogCachePath(m_catalogCache, url));
    if (cached.open(QIODevice::ReadOnly)) {
        saved = readPublicPage(cached.read(maxCatalogBytes + 1), page);
        if (saved)
            saved->fetchedAt = QFileInfo(cached).lastModified().toSecsSinceEpoch();
        const auto age = saved ? QDateTime::currentSecsSinceEpoch() - saved->fetchedAt : cacheFreshSeconds;
        if (!force && saved && age >= 0 && age < cacheFreshSeconds) {
            done(std::move(*saved), {});
            return;
        }
    }
    const auto fail = [saved, done](QString message) {
        auto result = saved.value_or(PublicPage{});
        result.stale = saved.has_value();
        done(std::move(result), message);
    };
    if (!m_retryAfter.hasExpired()) {
        fail(tr("MinecraftServe.rs ограничил запросы. Повторите позже."));
        return;
    }
    if (force && !m_refreshCooldown.hasExpired()) {
        fail(tr("Повторите обновление через несколько секунд."));
        return;
    }
    if (force)
        m_refreshCooldown = QDeadlineTimer(3000);
    QNetworkRequest request(url);
    if (force)
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "PhantomLauncher");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(timeoutMs);
    auto* reply = m_network->get(request);
    reply->setParent(job);
    reply->setReadBufferSize(maxCatalogBytes + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > maxCatalogBytes && reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, job, [this, reply, url, page, done, fail] {
        const auto payload = reply->read(maxCatalogBytes + 1);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto retryAfter = reply->rawHeader("Retry-After");
        const bool ok = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (status == 429) {
            bool secondsValid = false;
            qint64 delay = retryAfter.toLongLong(&secondsValid);
            if (!secondsValid) {
                const auto date = QDateTime::fromString(QString::fromLatin1(retryAfter), Qt::RFC2822Date);
                delay = date.isValid() ? QDateTime::currentDateTimeUtc().secsTo(date) : cacheFreshSeconds;
            }
            m_retryAfter = QDeadlineTimer(1000 * qBound(qint64(1), delay, qint64(86400)));
            fail(tr("MinecraftServe.rs ограничил запросы. Повторите позже."));
        } else if (ok && status == 200) {
            if (auto result = readPublicPage(payload, page)) {
                result->fetchedAt = QDateTime::currentSecsSinceEpoch();
                cacheCatalog(m_catalogCache, url, payload);
                done(std::move(*result), {});
            } else {
                fail(tr("MinecraftServe.rs вернул некорректный ответ."));
            }
        } else {
            fail(tr("Каталог MinecraftServe.rs недоступен."));
        }
    });
    QTimer::singleShot(timeoutMs, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
}

void PhantomServersPage::catalogError(const QString& message)
{
    m_catalogMessage = message;
    QFile first(catalogCachePath(m_catalogCache, publicCatalogUrl()));
    if (first.open(QIODevice::ReadOnly)) {
        if (auto saved = readPublicPage(first.read(maxCatalogBytes + 1), 1)) {
            m_catalogMessage += tr(" Поиск и фильтры применены к сохранённой первой странице.");
            saved->fetchedAt = QFileInfo(first).lastModified().toSecsSinceEpoch();
            showPublicPage(std::move(*saved), 1, true);
            return;
        }
    }
    if (m_catalog.isEmpty())
        showPublicPage({}, 1, false);
    else {
        m_offlineFilter = true;
        rebuild();
    }
}

void PhantomServersPage::showPublicPage(PublicPage result, int page, bool offlineFilter)
{
    m_catalog = std::move(result.entries);
    m_publicLoadedAt = result.fetchedAt;
    m_page = page;
    m_pages = result.pages;
    m_total = result.total;
    m_offlineFilter = offlineFilter;
    m_scroll->verticalScrollBar()->setValue(0);
    rebuild();
}

void PhantomServersPage::catalogFinished(const QByteArray& payload)
{
    applyCatalog(readCatalog(payload));
}

void PhantomServersPage::applyCatalog(std::optional<QList<Entry>> entries)
{
    if (entries) {
        m_catalog = std::move(*entries);
        m_catalogMessage.clear();
    } else {
        m_catalogMessage = m_catalog.isEmpty() ? tr("Формат или размер каталога не поддерживается.")
                                               : tr("Ответ каталога некорректен. Показаны предыдущие данные.");
    }
    rebuild();
}

QList<Entry> PhantomServersPage::entriesForTab() const
{
    QList<Entry> entries;
    switch (m_tabs->currentIndex()) {
        case Custom:
            entries = m_state.custom;
            break;
        case Favorites:
            entries = m_state.favorites;
            for (const auto& entry : m_state.custom) {
                if (entry.favorite && findAddress(entries, entry.address) == entries.cend())
                    entries.append(entry);
            }
            break;
        case Recent:
            entries = m_state.recent;
            break;
        default:
            entries = m_catalog;
            break;
    }
    for (auto& entry : entries) {
        const auto custom = findAddress(m_state.custom, entry.address);
        if (m_tabs->currentIndex() != Custom) {
            if (const auto current = findAddress(m_catalog, entry.address); current != m_catalog.cend())
                entry = *current;
            if (custom != m_state.custom.cend())
                entry.name = custom->name;
        }
        if (const auto status = m_status.constFind(keyFor(entry.address)); status != m_status.cend()) {
            if (!status->has_value()) {
                entry.available = false;
                entry.online = -1;
                entry.maximum = -1;
            } else {
                entry = withStatus(std::move(entry), **status);
            }
        }
        entry.favorite = (custom != m_state.custom.cend() && custom->favorite) || findAddress(m_state.favorites, entry.address) != m_state.favorites.cend();
    }
    return entries;
}

void PhantomServersPage::replaceVersions(const QList<Entry>& entries)
{
    const bool remote = publicCatalog();
    const auto current = selectedVersion();
    const QSignalBlocker blocker(m_version);
    if (m_version->isEditable() != remote) {
        m_version->setEditable(remote);
        if (remote) {
            m_version->setInsertPolicy(QComboBox::NoInsert);
            m_version->lineEdit()->setMaxLength(48);
            m_version->lineEdit()->setAccessibleName(tr("Версия Minecraft"));
            m_version->lineEdit()->setPlaceholderText(tr("Все версии"));
        }
    }
    QSet<QString> unique;
    for (const auto& entry : entries) {
        for (const auto& version : entry.versions)
            unique.insert(version);
        if (remote && !entry.reportedVersion.isEmpty() && entry.reportedVersion.size() <= 48)
            unique.insert(entry.reportedVersion);
    }
    auto versions = unique.values();
    versions.sort();
    m_version->clear();
    m_version->addItem(tr("Все версии"), QString());
    for (const auto& version : versions)
        m_version->addItem(version, version);
    const int index = m_version->findData(current);
    m_version->setCurrentIndex(qMax(0, index));
    if (remote && index < 0 && !current.isEmpty())
        m_version->setEditText(current);
}

void PhantomServersPage::refreshSortOptions(const QList<Entry>& entries)
{
    const auto current = m_order->currentData();
    const QSignalBlocker blocker(m_order);
    m_order->clear();
    m_order->addItem(tr("По умолчанию"), int(Order::Default));
    if (publicCatalog() || std::any_of(entries.cbegin(), entries.cend(), [](const auto& entry) { return entry.online >= 0; }))
        m_order->addItem(tr("По онлайну"), int(Order::Online));
    if (publicCatalog() || std::any_of(entries.cbegin(), entries.cend(), [](const auto& entry) { return entry.popularity >= 0; }))
        m_order->addItem(tr("По популярности"), int(Order::Popularity));
    m_order->setCurrentIndex(qMax(0, m_order->findData(current)));
    m_order->setEnabled(m_order->count() > 1);
}

void PhantomServersPage::showLoading()
{
    m_summary->setText(m_catalogMessage);
    m_action->setEnabled(false);
    m_previous->setEnabled(false);
    m_next->setEnabled(false);
    m_skeleton->setVisible(isVisible() && m_catalog.isEmpty());
}

void PhantomServersPage::rebuild()
{
    const int scroll = m_scroll->verticalScrollBar()->value();
    m_cardWidgets.clear();
    m_showMore = nullptr;
    m_skeleton->setVisible(isVisible() && m_tabs->currentIndex() == Catalog && m_catalog.isEmpty()
                           && (m_reply || m_publicJob || m_localJob));
    while (auto* item = m_cards->takeAt(0)) {
        if (auto* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    const int tab = m_tabs->currentIndex();
    m_source->setVisible(tab == Catalog);
    m_action->setVisible(tab == Catalog || tab == Custom);
    m_action->setText(tab == Catalog ? tr("Обновить") : tr("Добавить сервер"));
    m_action->setEnabled(tab != Catalog || (!m_reply && !m_publicJob && !m_localJob));
    auto entries = entriesForTab();
    replaceVersions(entries);
    refreshSortOptions(entries);
    const bool remote = publicCatalog();
    if (!remote || m_offlineFilter)
        entries = filter(std::move(entries), m_search->text(), selectedVersion(),
                         m_category->currentData().toString(), Order(m_order->currentData().toInt()));
    m_pager->setVisible(remote && !m_offlineFilter && m_pages > 1);
    m_pageNumber->setText(tr("Страница %1 из %2").arg(m_page).arg(m_pages));
    m_previous->setEnabled(!m_reply && !m_publicJob && m_page > 1);
    m_next->setEnabled(!m_reply && !m_publicJob && m_page < m_pages);

    const QStringList emptyMessages{ tr("Серверы не найдены."), tr("Добавьте сервер по адресу Minecraft Java Edition."),
                                    tr("Здесь появятся серверы, отмеченные звёздочкой."), tr("Здесь появятся серверы, к которым вы запускали подключение.") };
    if (tab == Catalog && !m_catalogMessage.isEmpty())
        m_summary->setText(m_catalogMessage);
    else if (remote)
        m_summary->setText(entries.isEmpty() ? tr("MinecraftServe.rs · Серверы не найдены.")
                                             : tr("MinecraftServe.rs · Найдено серверов: %1").arg(m_total));
    else if (entries.isEmpty() && (!m_search->text().isEmpty() || m_version->currentIndex() > 0 || m_category->currentIndex() > 0))
        m_summary->setText(tr("Нет серверов по выбранным фильтрам."));
    else
        m_summary->setText(entries.isEmpty() ? emptyMessages.at(tab) : tr("Найдено серверов: %1").arg(entries.size()));

    const auto count = qMin(qsizetype(m_visibleLimit), entries.size());
    for (int i = 0; i < count; ++i)
        m_cardWidgets.append(card(entries.at(i)));
    if (entries.size() > count) {
        m_showMore = button(tr("Показать ещё"));
        connect(m_showMore, &QPushButton::clicked, this, [this] {
            m_visibleLimit += pageSize;
            rebuild();
        });
    }
    layoutCards();
    m_scroll->verticalScrollBar()->setValue(scroll);
    if (!m_iconQueue.isEmpty())
        QTimer::singleShot(0, this, &PhantomServersPage::fetchIcons);
}

void PhantomServersPage::layoutCards()
{
    m_cards->setColumnStretch(0, 1);
    m_cards->setColumnStretch(1, m_columns == 2 ? 1 : 0);
    for (int i = 0; i < m_cardWidgets.size(); ++i) {
        auto* widget = m_cardWidgets.at(i);
        m_cards->removeWidget(widget);
        m_cards->addWidget(widget, i / m_columns, i % m_columns);
    }
    if (m_showMore) {
        m_cards->removeWidget(m_showMore);
        const int row = int((m_cardWidgets.size() + m_columns - 1) / m_columns);
        m_cards->addWidget(m_showMore, row, 0, 1, m_columns, Qt::AlignHCenter);
    }
}

QPixmap PhantomServersPage::icon(const Entry& entry)
{
    const QByteArray id = entry.icon.toLatin1();
    if (!id.isEmpty()) {
        const auto hash = QCryptographicHash::hash(id, QCryptographicHash::Sha256);
        if (auto* cached = m_icons.object(hash))
            return *cached;
        QByteArray bytes = QByteArray::fromBase64(id.sliced(22));
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "png");
        const auto size = reader.size();
        if (size.isValid() && size.width() <= 512 && size.height() <= 512) {
            reader.setScaledSize(size.scaled(64, 64, Qt::KeepAspectRatio));
            const auto image = reader.read();
            if (!image.isNull()) {
                auto pixmap = QPixmap::fromImage(image);
                m_icons.insert(hash, new QPixmap(pixmap));
                return pixmap;
            }
        }
    }
    return PhantomVisuals::icon(PhantomVisuals::Icon::Item).pixmap(32, 32);
}

void PhantomServersPage::loadIcon(const QUrl& url, QLabel* label)
{
    if (url.isEmpty())
        return;
    if (const auto* cached = m_remoteIcons.object(url)) {
        label->setPixmap(*cached);
        return;
    }
    if (const auto* cooldown = m_iconFailures.object(url); cooldown && !cooldown->hasExpired())
        return;
    if (!m_iconLabels.contains(url)) {
        if (m_iconLabels.size() >= 64)
            return;
        m_iconQueue.enqueue(url);
    }
    auto& labels = m_iconLabels[url];
    labels.removeIf([](const auto& item) { return !item || (item->parentWidget() && item->parentWidget()->isHidden()); });
    labels.append(label);
}

void PhantomServersPage::fetchIcons()
{
    while (m_activeIcons < maxIconRequests && !m_iconQueue.isEmpty()) {
        const auto url = m_iconQueue.dequeue();
        const auto& labels = m_iconLabels[url];
        if (std::none_of(labels.cbegin(), labels.cend(), [](const auto& label) {
                return label && label->isVisible();
            })) {
            m_iconLabels.remove(url);
            continue;
        }
        ++m_activeIcons;
        QNetworkRequest request(url);
        request.setRawHeader("Accept", "image/png,image/webp,image/jpeg");
        request.setRawHeader("User-Agent", "PhantomLauncher");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        request.setTransferTimeout(timeoutMs);
        auto* reply = m_network->get(request);
        reply->setReadBufferSize(maxIconBytes + 1);
        connect(reply, &QNetworkReply::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > maxIconBytes)
                reply->abort();
        });
        QTimer::singleShot(timeoutMs, reply, [reply] {
            if (reply->isRunning())
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, url, reply] {
            QPixmap image;
            if (reply->error() == QNetworkReply::NoError && reply->bytesAvailable() <= maxIconBytes) {
                auto bytes = reply->read(maxIconBytes);
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::ReadOnly);
                QImageReader reader(&buffer);
                const auto size = reader.size();
                if (size.isValid() && size.width() <= 512 && size.height() <= 512) {
                    reader.setScaledSize(size.scaled(64, 64, Qt::KeepAspectRatio));
                    image = QPixmap::fromImage(reader.read());
                }
            }
            for (const auto& label : m_iconLabels.take(url)) {
                if (label && !image.isNull())
                    label->setPixmap(image);
            }
            if (image.isNull()) {
                m_iconFailures.insert(url, new QDeadlineTimer(5000));
            } else {
                m_iconFailures.remove(url);
                m_remoteIcons.insert(url, new QPixmap(image));
            }
            reply->deleteLater();
            --m_activeIcons;
            fetchIcons();
        });
    }
}

QString PhantomServersPage::categoryText(const Entry& entry) const
{
    QStringList names;
    for (const auto& category : entry.categories) {
        const int index = m_category->findData(category);
        if (index >= 0)
            names.append(m_category->itemText(index));
    }
    return names.isEmpty() ? tr("Категория неизвестна") : names.join(", ");
}

QWidget* PhantomServersPage::card(const Entry& original, const QString& reason)
{
    auto entry = original;
    const auto custom = findAddress(m_state.custom, entry.address);
    entry.favorite = findAddress(m_state.favorites, entry.address) != m_state.favorites.cend()
        || (custom != m_state.custom.cend() && custom->favorite);
    auto* panel = new QFrame;
    panel->setObjectName("phantomPanel");
    panel->setProperty("serverCard", true);
    panel->setProperty("discoverServerCard", !reason.isEmpty());
    panel->setSizePolicy(QSizePolicy::Expanding, reason.isEmpty() ? QSizePolicy::Fixed : QSizePolicy::Preferred);
    auto* layout = new QVBoxLayout(panel);
    if (reason.isEmpty()) {
        layout->setContentsMargins(10, 6, 10, 6);
        layout->setSpacing(5);
    } else {
        constexpr int padding = PhantomVisuals::resultPadding;
        layout->setContentsMargins(padding, padding, padding, padding);
        layout->setSpacing(PhantomVisuals::resultGap);
    }

    auto* content = new QHBoxLayout;
    auto* cover = new CardCover;
    cover->setObjectName("discoverImage");
    const int coverSize = reason.isEmpty() ? 48 : 72;
    cover->setFixedSize(coverSize, coverSize);
    cover->setAlignment(Qt::AlignCenter);
    cover->setPixmap(icon(entry));
    content->addWidget(cover, 0, Qt::AlignTop);
    auto* lines = new QVBoxLayout;
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(reason.isEmpty() ? 2 : 4);
    lines->addWidget(new CardLine(entry.name, "discoverPanelTitle"));
    lines->addWidget(new CardLine(entry.address, "phantomMuted"));
    if (reason.isEmpty()) {
        lines->addWidget(new CardLine(entry.description.isEmpty() ? tr("Описание отсутствует") : entry.description, "phantomMuted"));
        const auto versions = entry.versions.isEmpty() && !entry.reportedVersion.isEmpty()
            ? tr("Ответ сервера: %1").arg(entry.reportedVersion) : entry.versions.join(", ");
        lines->addWidget(new CardLine(tr("%1 · %2").arg(categoryText(entry), versions.isEmpty() ? tr("Версии неизвестны") : versions),
                                     "phantomMuted"));
    } else {
        const auto online = entry.online < 0 ? tr("Онлайн в каталоге неизвестен")
                                             : tr("Онлайн по данным MinecraftServe.rs: %1").arg(entry.online);
        lines->addWidget(PhantomVisuals::label(tr("%1 · %2").arg(online, categoryText(entry)), "discoverGroupTitle"));
        if (!entry.description.isEmpty())
            lines->addWidget(new CardLine(entry.description, "phantomMuted"));
        auto* explanation = PhantomVisuals::label(reason, "phantomMuted");
        explanation->setTextFormat(Qt::PlainText);
        explanation->setWordWrap(true);
        lines->addWidget(explanation);
    }
    content->addLayout(lines, 1);
    layout->addLayout(content);
    if (entry.icon.isEmpty() && !entry.remoteIcon.isEmpty()) {
        if (reason.isEmpty()) {
            loadIcon(entry.remoteIcon, cover);
        } else {
            // Recommendation results can include partial matches. Fetch icons as cards come into view.
            cover->requestIcon = [catalog = QPointer<PhantomServersPage>(this), cover, url = entry.remoteIcon] {
                if (catalog) {
                    catalog->loadIcon(url, cover);
                    catalog->fetchIcons();
                }
            };
        }
    }

    auto* actions = new QHBoxLayout;
    if (reason.isEmpty()) {
        const auto status = m_activePings.contains(keyFor(entry.address)) ? tr("Проверка…")
            : entry.available.has_value() ? (*entry.available ? tr("Доступен") : tr("Нет ответа")) : tr("Статус неизвестен");
        const auto count = [this](int value) { return value < 0 ? tr("—") : QString::number(value); };
        auto* online = PhantomVisuals::label(tr("%1 · %2 / %3").arg(status, count(entry.online), count(entry.maximum)), "phantomMuted");
        online->setWordWrap(false);
        online->setToolTip(tr("Доступность · текущий онлайн / вместимость"));
        actions->addWidget(online, 1);
    } else {
        actions->addStretch();
    }
    const auto favoriteText = [compact = reason.isEmpty()](bool selected) {
        if (compact)
            return selected ? tr("★") : tr("☆");
        return selected ? tr("В избранном") : tr("В избранное");
    };
    auto* favorite = button(favoriteText(entry.favorite));
    favorite->setAccessibleName(entry.favorite ? tr("Убрать из избранного") : tr("В избранное"));
    favorite->setToolTip(favorite->accessibleName());
    auto* details = button(tr("Подробнее"));
    auto* play = button(tr("Играть"), true);
    for (auto* action : { favorite, details, play }) {
        if (!reason.isEmpty())
            action->setFixedHeight(PhantomVisuals::resultButtonHeight);
        actions->addWidget(action);
    }
    layout->addLayout(actions);
    connect(favorite, &QPushButton::clicked, panel, [this, entry] { toggleFavorite(entry); });
    connect(this, &PhantomServersPage::favoritesChanged, panel, [this, entry, favorite, favoriteText]() mutable {
        const auto custom = findAddress(m_state.custom, entry.address);
        entry.favorite = findAddress(m_state.favorites, entry.address) != m_state.favorites.cend()
            || (custom != m_state.custom.cend() && custom->favorite);
        favorite->setText(favoriteText(entry.favorite));
        favorite->setAccessibleName(entry.favorite ? tr("Убрать из избранного") : tr("В избранное"));
        favorite->setToolTip(favorite->accessibleName());
    });
    connect(details, &QPushButton::clicked, this, [this, entry, reason] { openDetails(entry, reason); });
    connect(play, &QPushButton::clicked, this, [this, entry] { emit playRequested(entry); });
    return panel;
}

void PhantomServersPage::openDetails(const Entry& entry, const QString& reason)
{
    QDialog dialog(this);
    dialog.setObjectName("discoverZoom");
    dialog.setWindowTitle(tr("Сведения о сервере"));
    dialog.resize(610, 330);
    auto* layout = new QVBoxLayout(&dialog);
    auto* heading = PhantomVisuals::label(entry.name, "discoverPanelTitle");
    heading->setTextFormat(Qt::PlainText);
    layout->addWidget(heading);

    auto* addressRow = new QHBoxLayout;
    auto* address = new QLineEdit(entry.address);
    address->setObjectName("phantomField");
    address->setAccessibleName(tr("Адрес сервера"));
    address->setReadOnly(true);
    auto* copy = button(tr("Копировать"));
    addressRow->addWidget(address, 1);
    addressRow->addWidget(copy);
    layout->addLayout(addressRow);
    connect(copy, &QPushButton::clicked, &dialog, [this, copy, entry] {
        QGuiApplication::clipboard()->setText(entry.address);
        copy->setText(tr("Скопировано"));
    });

    auto* text = new QTextBrowser;
    text->setObjectName("discoverAuthorText");
    QStringList sections;
    const auto section = [&](const QString& name, const QString& value) {
        if (!value.isEmpty())
            sections.append(QStringLiteral("<p><b>%1</b><br>%2</p>").arg(name.toHtmlEscaped(), linkedText(value)));
    };
    section(tr("Почему рекомендован"), reason);
    section(tr("Описание"), entry.description);
    const auto online = entry.online < 0 ? tr("Онлайн неизвестен")
        : reason.isEmpty() ? tr("Онлайн · %1").arg(entry.online) : tr("Онлайн по данным MinecraftServe.rs: %1").arg(entry.online);
    QStringList facts{ categoryText(entry), online };
    if (!entry.reportedVersion.isEmpty())
        facts.append(tr("Ответ сервера · %1").arg(entry.reportedVersion));
    facts.append(entry.versions.isEmpty() ? tr("Совместимые версии клиента неизвестны")
                                         : tr("Совместимые версии · %1").arg(entry.versions.join(", ")));
    if (entry.requiresMods.has_value())
        facts.append(*entry.requiresMods ? tr("Источник указывает на клиентские моды") : tr("Клиентские моды не требуются"));
    section(tr("Параметры"), facts.join('\n'));
    section(tr("Сообщение сервера"), entry.details);
    if (safeLink(entry.website)) {
        const auto url = entry.website.toString(QUrl::FullyEncoded).toHtmlEscaped();
        sections.append(tr("<a href=\"%1\">Страница сервера · %2</a>").arg(url, entry.website.host().toHtmlEscaped()));
    }
    text->document()->setDefaultStyleSheet("p { margin: 0 0 5px; } a { color: #BF95F5; }");
    text->setHtml(sections.join(QString()));
    text->setOpenLinks(false);
    connect(text, &QTextBrowser::anchorClicked, &dialog, [](const QUrl& url) {
        if (safeLink(url))
            QDesktopServices::openUrl(url);
    });
    text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(text, 1);

    auto* controls = new QHBoxLayout;
    auto* check = button(tr("Проверить статус"));
    auto* save = button(tr("В список Minecraft"));
    controls->addWidget(check);
    controls->addWidget(save);
    connect(check, &QPushButton::clicked, &dialog, [this, &dialog, entry] {
        dialog.accept();
        ping(entry);
    });
    connect(save, &QPushButton::clicked, &dialog, [this, &dialog, entry] {
        dialog.accept();
        emit saveToGameRequested(entry);
    });
    if (isVisible() && m_tabs->currentIndex() == Custom) {
        auto* change = button(tr("Изменить"));
        auto* erase = button(tr("Удалить"));
        controls->addWidget(change);
        controls->addWidget(erase);
        connect(change, &QPushButton::clicked, &dialog, [this, &dialog, entry] {
            dialog.accept();
            edit(entry.address);
        });
        connect(erase, &QPushButton::clicked, &dialog, [this, &dialog, entry] {
            dialog.accept();
            remove(entry);
        });
    }
    controls->addStretch();
    layout->addLayout(controls);
    dialog.exec();
}

void PhantomServersPage::edit(const QString& existing)
{
    const auto previous = existing.isEmpty() ? m_state.custom.cend() : findAddress(m_state.custom, existing);
    if (previous == m_state.custom.cend() && m_state.custom.size() >= maxEntries) {
        showError(tr("Можно сохранить до %1 пользовательских серверов.").arg(maxEntries));
        return;
    }
    const Entry initial = previous == m_state.custom.cend() ? Entry() : *previous;
    QDialog dialog(this);
    dialog.setObjectName("discoverZoom");
    dialog.setWindowTitle(existing.isEmpty() ? tr("Добавить сервер") : tr("Изменить сервер"));
    dialog.resize(550, 250);
    auto* layout = new QFormLayout(&dialog);
    auto* name = new QLineEdit(initial.name);
    name->setObjectName("phantomField");
    name->setMaxLength(120);
    auto* address = new QLineEdit(initial.address);
    address->setObjectName("phantomField");
    address->setMaxLength(270);
    address->setPlaceholderText(tr("Имя хоста, IPv4 или [IPv6]:порт"));
    auto* category = new PhantomVisuals::ComboBox;
    category->setObjectName("phantomField");
    category->addItem(tr("Без категории"), QString());
    for (int i = 1; i < m_category->count(); ++i)
        category->addItem(m_category->itemText(i), m_category->itemData(i));
    category->setCurrentIndex(qMax(0, category->findData(initial.categories.value(0))));
    auto* versions = new QLineEdit(initial.versions.join(", "));
    versions->setMaxLength(1024);
    versions->setObjectName("phantomField");
    versions->setPlaceholderText(tr("Через запятую, если известны"));
    auto* error = PhantomVisuals::label({}, "phantomMuted");
    layout->addRow(tr("Название"), name);
    layout->addRow(tr("Адрес"), address);
    layout->addRow(tr("Категория"), category);
    layout->addRow(tr("Версии Minecraft"), versions);
    layout->addRow(error);

    auto* buttons = new QHBoxLayout;
    auto* save = button(tr("Сохранить"), true);
    auto* cancel = button(tr("Отмена"));
    save->setDefault(true);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addRow(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(save, &QPushButton::clicked, &dialog, [&, this] {
        const auto endpoint = parseAddress(address->text());
        if (!endpoint) {
            error->setText(tr("Проверьте адрес и порт Minecraft Java Edition."));
            return;
        }
        const auto duplicate = findAddress(m_state.custom, endpoint->text());
        if (duplicate != m_state.custom.cend() && duplicate->address != existing) {
            error->setText(tr("Такой адрес уже есть в списке."));
            return;
        }
        Entry entry = initial;
        entry.address = endpoint->text();
        entry.name = name->text().trimmed();
        if (entry.name.isEmpty())
            entry.name = entry.address;
        const auto id = category->currentData().toString();
        entry.categories = id.isEmpty() ? QStringList() : QStringList{ id };
        entry.versions.clear();
        for (auto version : versions->text().split(',', Qt::SkipEmptyParts)) {
            version = version.trimmed();
            if (!version.isEmpty() && version.size() <= 48 && !entry.versions.contains(version) && entry.versions.size() < 64)
                entry.versions.append(version);
        }

        auto state = m_state;
        if (previous == m_state.custom.cend())
            state.custom.prepend(entry);
        else
            state.custom[previous - m_state.custom.cbegin()] = entry;
        if (commit(std::move(state)))
            dialog.accept();
    });
    dialog.exec();
}

void PhantomServersPage::remove(const Entry& entry)
{
    if (!PhantomVisuals::confirm(this, tr("Удалить сервер"), tr("Удалить «%1» из списка «Мои серверы»?").arg(entry.name), tr("Удалить")))
        return;
    auto state = m_state;
    state.custom.removeIf([&](const auto& item) { return keyFor(item.address) == keyFor(entry.address); });
    commit(std::move(state));
}

void PhantomServersPage::toggleFavorite(const Entry& entry)
{
    const auto key = keyFor(entry.address);
    auto state = m_state;
    const auto custom = findAddress(state.custom, entry.address);
    const bool isCustom = custom != state.custom.cend();
    const bool wasFavorite = (isCustom && custom->favorite) || findAddress(state.favorites, entry.address) != state.favorites.cend();
    if (isCustom)
        state.custom[custom - state.custom.cbegin()].favorite = !wasFavorite;
    if (wasFavorite) {
        state.favorites.removeIf([&](const auto& item) { return keyFor(item.address) == key; });
    } else if (!isCustom) {
        if (state.favorites.size() >= maxEntries) {
            showError(tr("Можно сохранить до %1 избранных серверов.").arg(maxEntries));
            return;
        }
        state.favorites.prepend(entry);
    }
    commit(std::move(state));
}

void PhantomServersPage::recordLaunch(const Entry& entry)
{
    auto state = m_state;
    state.recent.removeIf([&](const auto& item) { return keyFor(item.address) == keyFor(entry.address); });
    state.recent.prepend(entry);
    if (state.recent.size() > maxHistory)
        state.recent.removeLast();
    commit(std::move(state));
}

void PhantomServersPage::ping(const Entry& entry)
{
    const auto address = parseAddress(entry.address);
    const auto key = address->key();
    if (m_activePings.contains(key))
        return;
    if (m_activePings.size() >= maxPings) {
        showError(tr("Уже выполняются три проверки. Повторите после их завершения."));
        return;
    }
    m_notice->showMessage({});
    auto* job = new QObject(this);
    m_activePings.insert(key, job);
    const auto done = [this, key, job](const std::optional<QJsonObject>& result) {
        if (m_activePings.value(key) == job)
            finishPing(key, result);
    };
    const auto request = [job, address, done](const QString& host, int port) {
        auto* client = new McClient(job, address->host, host, quint16(port));
        connect(client, &McClient::succeeded, job, [done](const QJsonObject& result) { done(result); });
        connect(client, &McClient::failed, job, [done] { done(std::nullopt); });
        client->getStatusData();
    };
    QTimer::singleShot(timeoutMs, job, [done] { done(std::nullopt); });
    QHostAddress literal;
    if (address->explicitPort || literal.setAddress(address->host)) {
        request(address->host, address->port);
    } else {
        auto* resolver = new McResolver(job, address->host, address->port);
        connect(resolver, &McResolver::succeeded, job, request);
        connect(resolver, &McResolver::failed, job, [done] { done(std::nullopt); });
        resolver->ping();
    }
    rebuild();
}

void PhantomServersPage::finishPing(const QString& key, const std::optional<QJsonObject>& result)
{
    m_activePings.take(key)->deleteLater();
    if (m_status.size() >= statusCacheSize && !m_status.contains(key))
        m_status.erase(m_status.begin());
    m_status.insert(key, result);
    m_notice->showMessage(result ? tr("Статус обновлён.") : tr("Сервер не ответил. Проверьте адрес и подключение к сети."));
    rebuild();
}
