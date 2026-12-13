// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "PhantomServersPage.h"

#include <algorithm>
#include <utility>
#include <QCryptographicHash>
#include <QBuffer>
#include <QClipboard>
#include <QDialog>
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
#include <QComboBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QResizeEvent>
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
    auto* widget = new QPushButton(text);
    widget->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return widget;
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
}  // namespace

PhantomServersPage::PhantomServersPage(const QString& dataRoot, QWidget* parent)
    : QWidget(parent), m_path(QDir(dataRoot).filePath("phantom-servers.json")), m_network(new QNetworkAccessManager(this))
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
    m_search->setAccessibleName(tr("Поиск по названию"));
    m_search->setPlaceholderText(tr("Поиск по названию"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaxLength(120);
    filters->addWidget(m_search, 1);

    m_version = new QComboBox;
    m_category = new QComboBox;
    m_order = new QComboBox;
    for (auto* control : { m_version, m_category, m_order }) {
        control->setObjectName("phantomField");
        control->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        control->setMinimumContentsLength(12);
        PhantomVisuals::prepareComboBox(control, true);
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
    m_scroll = new QScrollArea;
    m_scroll->setObjectName("discoverScroll");
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* canvas = new QWidget;
    canvas->setObjectName("discoverCanvas");
    m_cards = new QGridLayout(canvas);
    m_cards->setAlignment(Qt::AlignTop);
    m_cards->setContentsMargins(0, 0, 4, 1);
    m_cards->setSpacing(12);
    m_scroll->setWidget(canvas);
    layout->addWidget(m_scroll, 1);

    connect(m_source, &QPushButton::clicked, this, &PhantomServersPage::chooseSource);
    connect(m_action, &QPushButton::clicked, this, [this] {
        if (m_tabs->currentIndex() == Custom)
            edit();
        else
            refreshCatalog();
    });
    const auto reset = [this] {
        m_visibleLimit = pageSize;
        m_scroll->verticalScrollBar()->setValue(0);
        rebuild();
    };
    connect(m_tabs, &QTabBar::currentChanged, this, [this, reset] {
        const QSignalBlocker versionBlock(m_version);
        const QSignalBlocker categoryBlock(m_category);
        const QSignalBlocker searchBlock(m_search);
        const QSignalBlocker orderBlock(m_order);
        m_search->clear();
        m_version->setCurrentIndex(0);
        m_category->setCurrentIndex(0);
        m_order->setCurrentIndex(0);
        m_notice.clear();
        reset();
    });
    connect(m_search, &QLineEdit::textChanged, this, reset);
    connect(m_version, &QComboBox::currentIndexChanged, this, reset);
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
    if (!m_loaded)
        refreshCatalog();
    else
        rebuild();
}

void PhantomServersPage::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    for (auto* ping : std::as_const(m_activePings))
        ping->deleteLater();
    m_activePings.clear();
}

void PhantomServersPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int columns = event->size().width() >= 1230 ? 2 : 1;
    if (m_columns != columns) {
        m_columns = columns;
        rebuild();
    }
}

void PhantomServersPage::chooseSource()
{
    QInputDialog dialog(this);
    dialog.setWindowTitle(tr("Источник каталога"));
    dialog.setLabelText(tr("Введите HTTPS-адрес JSON-каталога или абсолютный путь к локальному файлу."));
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
    refreshCatalog();
}

void PhantomServersPage::refreshCatalog()
{
    m_loaded = true;
    if (m_reply) {
        auto* old = std::exchange(m_reply, nullptr);
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
    m_payload.clear();
    if (m_state.source.isEmpty()) {
        m_catalogMessage = tr("Публичный источник не настроен. Подключите JSON-каталог или добавьте адрес во вкладке «Мои серверы».");
        rebuild();
        return;
    }
    if (QDir::isAbsolutePath(m_state.source)) {
        QFile file(m_state.source);
        if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly)) {
            m_catalogMessage = tr("Не удалось открыть файл каталога.");
            rebuild();
            return;
        }
        catalogFinished(file.read(maxCatalogBytes + 1));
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
    rebuild();
}

void PhantomServersPage::catalogFinished(const QByteArray& payload)
{
    if (auto entries = readCatalog(payload)) {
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
    QSet<QString> unique;
    for (const auto& entry : entries) {
        for (const auto& version : entry.versions)
            unique.insert(version);
    }
    auto versions = unique.values();
    versions.sort();
    const auto current = m_version->currentData();
    const QSignalBlocker blocker(m_version);
    m_version->clear();
    m_version->addItem(tr("Все версии"), QString());
    for (const auto& version : versions)
        m_version->addItem(version, version);
    m_version->setCurrentIndex(qMax(0, m_version->findData(current)));
}

void PhantomServersPage::refreshSortOptions(const QList<Entry>& entries)
{
    const auto current = m_order->currentData();
    const QSignalBlocker blocker(m_order);
    m_order->clear();
    m_order->addItem(tr("По умолчанию"), int(Order::Default));
    if (std::any_of(entries.cbegin(), entries.cend(), [](const auto& entry) { return entry.online >= 0; }))
        m_order->addItem(tr("По онлайну"), int(Order::Online));
    if (std::any_of(entries.cbegin(), entries.cend(), [](const auto& entry) { return entry.popularity >= 0; }))
        m_order->addItem(tr("По популярности"), int(Order::Popularity));
    m_order->setCurrentIndex(qMax(0, m_order->findData(current)));
    m_order->setEnabled(m_order->count() > 1);
}

void PhantomServersPage::rebuild()
{
    const int scroll = m_scroll->verticalScrollBar()->value();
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
    m_action->setEnabled(tab != Catalog || (!m_state.source.isEmpty() && !m_reply));
    auto entries = entriesForTab();
    replaceVersions(entries);
    refreshSortOptions(entries);
    entries = filter(std::move(entries), m_search->text(), m_version->currentData().toString(),
                     m_category->currentData().toString(), Order(m_order->currentData().toInt()));

    const QStringList emptyMessages{ tr("Серверы не найдены."), tr("Добавьте сервер по адресу Minecraft Java Edition."),
                                    tr("Здесь появятся серверы, отмеченные звёздочкой."), tr("Здесь появятся серверы, к которым вы запускали подключение.") };
    if (tab == Catalog && !m_catalogMessage.isEmpty())
        m_summary->setText(m_catalogMessage);
    else if (!m_notice.isEmpty())
        m_summary->setText(m_notice);
    else if (entries.isEmpty() && (!m_search->text().isEmpty() || m_version->currentIndex() > 0 || m_category->currentIndex() > 0))
        m_summary->setText(tr("Нет серверов по выбранным фильтрам."));
    else
        m_summary->setText(entries.isEmpty() ? emptyMessages.at(tab) : tr("Найдено серверов: %1").arg(entries.size()));

    m_cards->setColumnStretch(0, 1);
    m_cards->setColumnStretch(1, m_columns == 2 ? 1 : 0);
    const auto count = qMin(qsizetype(m_visibleLimit), entries.size());
    for (int i = 0; i < count; ++i)
        m_cards->addWidget(card(entries.at(i)), i / m_columns, i % m_columns);
    if (entries.size() > count) {
        auto* more = button(tr("Показать ещё"));
        m_cards->addWidget(more, int((count + m_columns - 1) / m_columns), 0, 1, m_columns, Qt::AlignHCenter);
        connect(more, &QPushButton::clicked, this, [this] {
            m_visibleLimit += pageSize;
            rebuild();
        });
    }
    m_scroll->verticalScrollBar()->setValue(scroll);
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

QWidget* PhantomServersPage::card(const Entry& entry)
{
    auto* panel = new QFrame;
    panel->setObjectName("phantomPanel");
    panel->setProperty("serverCard", true);
    panel->setFixedHeight(154);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(5);

    auto* content = new QHBoxLayout;
    auto* cover = PhantomVisuals::label({}, "discoverImage");
    cover->setFixedSize(64, 64);
    cover->setAlignment(Qt::AlignCenter);
    cover->setPixmap(icon(entry));
    content->addWidget(cover, 0, Qt::AlignTop);
    auto* lines = new QVBoxLayout;
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(2);
    lines->addWidget(new CardLine(entry.name, "discoverPanelTitle"));
    lines->addWidget(new CardLine(entry.description.isEmpty() ? entry.address : entry.description, "phantomMuted"));
    const auto versions = entry.versions.isEmpty() ? entry.reportedVersion : entry.versions.join(", ");
    lines->addWidget(new CardLine(tr("%1 · %2").arg(categoryText(entry), versions.isEmpty() ? tr("Версии неизвестны") : versions),
                               "phantomMuted"));
    content->addLayout(lines, 1);
    layout->addLayout(content);

    auto* actions = new QHBoxLayout;
    const auto status = m_activePings.contains(keyFor(entry.address)) ? tr("Проверка…")
        : entry.available.has_value() ? (*entry.available ? tr("Доступен") : tr("Нет ответа")) : tr("Статус неизвестен");
    const auto count = [this](int value) { return value < 0 ? tr("—") : QString::number(value); };
    auto* online = PhantomVisuals::label(tr("%1 · %2 / %3").arg(status, count(entry.online), count(entry.maximum)), "phantomMuted");
    online->setWordWrap(false);
    online->setToolTip(tr("Доступность · текущий онлайн / вместимость"));
    actions->addWidget(online, 1);
    auto* favorite = button(entry.favorite ? tr("★") : tr("☆"));
    favorite->setAccessibleName(entry.favorite ? tr("Убрать из избранного") : tr("В избранное"));
    favorite->setToolTip(favorite->accessibleName());
    auto* details = button(tr("Подробнее"));
    auto* play = button(tr("Играть"), true);
    actions->addWidget(favorite);
    actions->addWidget(details);
    actions->addWidget(play);
    layout->addLayout(actions);
    connect(favorite, &QPushButton::clicked, this, [this, entry] { toggleFavorite(entry); });
    connect(details, &QPushButton::clicked, this, [this, entry] { openDetails(entry); });
    connect(play, &QPushButton::clicked, this, [this, entry] { emit playRequested(entry); });
    return panel;
}

void PhantomServersPage::openDetails(const Entry& entry)
{
    QDialog dialog(this);
    dialog.setObjectName("discoverZoom");
    dialog.setWindowTitle(tr("Сведения о сервере"));
    dialog.resize(640, 430);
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
    QStringList details{ categoryText(entry) };
    if (!entry.versions.isEmpty())
        details.append(tr("Поддерживаемые версии: %1").arg(entry.versions.join(", ")));
    if (!entry.reportedVersion.isEmpty())
        details.append(tr("Версия из ответа сервера: %1").arg(entry.reportedVersion));
    if (entry.requiresMods.value_or(false))
        details.append(tr("Для этого сервера могут понадобиться клиентские моды. Проверьте требования у владельца."));
    for (const auto& value : { entry.description, entry.details, entry.website.toDisplayString() }) {
        if (!value.isEmpty())
            details.append(value);
    }
    text->setPlainText(details.join("\n\n"));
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
    if (m_tabs->currentIndex() == Custom) {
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
    auto* category = new QComboBox;
    category->setObjectName("phantomField");
    category->addItem(tr("Без категории"), QString());
    for (int i = 1; i < m_category->count(); ++i)
        category->addItem(m_category->itemText(i), m_category->itemData(i));
    category->setCurrentIndex(qMax(0, category->findData(initial.categories.value(0))));
    PhantomVisuals::prepareComboBox(category, true);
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
        entry.requiresMods = id == "modded" ? std::optional<bool>(true) : std::nullopt;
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
    if (isCustom)
        state.custom[custom - state.custom.cbegin()].favorite = !entry.favorite;
    if (entry.favorite) {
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
    m_notice.clear();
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
    m_notice = result ? tr("Статус обновлён.") : tr("Сервер не ответил. Проверьте адрес и подключение к сети.");
    rebuild();
}
