// SPDX-License-Identifier: GPL-3.0-only
// Phantom Launcher, 2026-12-13.
#include "PhantomSkins.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStackedWidget>

#include "PhantomSkinApply.h"
#include "PhantomSkinPreview.h"
#include "PhantomVisuals.h"
#include "minecraft/skins/SkinTexture.h"

namespace {
QPushButton* button(const QString& caption, bool primary = false)
{
    auto* b = new QPushButton(caption);
    b->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    b->setMinimumHeight(PhantomVisuals::controlHeight);
    return b;
}

QVBoxLayout* panel(QBoxLayout* parent, int stretch)
{
    auto* frame = new QFrame;
    frame->setObjectName("phantomPanel");
    parent->addWidget(frame, stretch);
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(PhantomVisuals::spacing);
    return layout;
}

QPixmap portrait(const QImage& image)
{
    const auto texture = SkinTexture::normalize(image);
    QPixmap icon(64, 64);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.drawImage(QRect(4, 4, 56, 56), texture, QRect(8, 8, 8, 8));
    painter.drawImage(icon.rect(), texture, QRect(40, 8, 8, 8));
    return icon;
}

QStringList localPaths(const QMimeData* data)
{
    QStringList paths;
    for (const auto& url : data->urls()) {
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    }
    return paths;
}
}  // namespace

PhantomSkins::PhantomSkins(const QString& dataRoot, QWidget* parent)
    : QWidget(parent), m_store(QDir(dataRoot).filePath("phantom-skins"))
{
    using namespace PhantomVisuals;
    setAcceptDrops(true);
    auto* columns = new QHBoxLayout(this);
    columns->setContentsMargins(24, 12, 24, 16);
    columns->setSpacing(16);
    auto* left = panel(columns, 5);
    auto* header = new QHBoxLayout;
    m_title = label({}, "phantomHeading");
    m_title->setWordWrap(false);
    m_title->setMinimumWidth(90);
    m_title->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    header->addWidget(m_title, 1);
    m_model = new QComboBox;
    m_model->setObjectName("phantomField");
    m_model->setAccessibleName(tr("Модель рук"));
    m_model->addItems({ "Steve", "Alex" });
    m_model->setToolTip(tr("Steve — классические руки, Alex — тонкие"));
    prepareComboBox(m_model);
    header->addWidget(m_model);
    m_reset = button(tr("Сбросить вид"));
    header->addWidget(m_reset);
    left->addLayout(header);
    m_preview = new PhantomSkinPreview;
    m_preview->setToolTip(tr("Потяните мышью, чтобы повернуть модель"));
    left->addWidget(m_preview, 1);
    m_empty = new QWidget;
    auto* intro = new QVBoxLayout(m_empty);
    intro->addStretch();
    auto* glyph = label({});
    glyph->setPixmap(PhantomVisuals::icon(Icon::Skin).pixmap(64, 64));
    intro->addWidget(glyph, 0, Qt::AlignCenter);
    auto* invitation = label(tr("Импортируйте первый скин"), "phantomHeading");
    auto* formats = label(tr("Перетащите сюда PNG 64×64 или 64×32"), "phantomMuted");
    for (auto* line : { invitation, formats }) {
        line->setWordWrap(false);
        line->setAlignment(Qt::AlignCenter);
        intro->addWidget(line);
    }
    intro->addStretch();
    left->addWidget(m_empty, 1);
    m_apply = new PhantomSkinApply;
    left->addWidget(m_apply);
    connect(m_reset, &QPushButton::clicked, m_preview, &PhantomSkinPreview::resetView);
    connect(m_model, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!m_store.setSlim(m_store.selected(), index == 1))
            report(m_store.error());
        refreshSelection();
    });

    auto* right = new QVBoxLayout;
    right->setSpacing(16);
    columns->addLayout(right, 6);
    auto* collection = panel(right, 1);
    auto* row = new QHBoxLayout;
    m_count = label({}, "phantomHeading");
    row->addWidget(m_count, 1);
    auto* add = button(tr("Импорт PNG"), true);
    row->addWidget(add);
    collection->addLayout(row);
    connect(add, &QPushButton::clicked, this, [this] {
        importFiles(QFileDialog::getOpenFileNames(this, tr("Импорт скинов"), {}, "PNG (*.png *.PNG)"));
    });
    m_search = new QLineEdit;
    m_search->setObjectName("phantomField");
    m_search->setPlaceholderText(tr("Поиск по названию"));
    m_search->setClearButtonEnabled(true);
    m_search->setAcceptDrops(false);
    collection->addWidget(m_search);
    m_results = new QStackedWidget;
    m_list = new QListWidget;
    m_list->setAccessibleName(tr("Мои скины"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setIconSize({ 58, 58 });
    m_list->setGridSize({ 112, 100 });
    m_list->setUniformItemSizes(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget {background:transparent; color:%1; border:none; outline:none;}"
        "QListWidget::item {border-radius:9px; padding:6px; border:1px solid transparent;}"
        "QListWidget::item:hover {background:%2;}"
        "QListWidget::item:selected {color:%1; background:%3; border-color:%4;}")
        .arg(tone(textColor), tone("#2C2C38"), tone("#30213F"), tone(accent)));
    m_results->addWidget(m_list);
    m_message = label({}, "phantomMuted");
    m_message->setAlignment(Qt::AlignCenter);
    m_results->addWidget(m_message);
    collection->addWidget(m_results, 1);
    connect(m_search, &QLineEdit::textChanged, this, &PhantomSkins::filter);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int index) {
        if (index < 0)
            return;
        if (!m_store.select(index)) {
            report(m_store.error());
            rebuild();
            return;
        }
        refreshSelection();
    });

    m_actions = new QWidget;
    auto* actions = new QHBoxLayout(m_actions);
    actions->setContentsMargins(0, 0, 0, 0);
    auto* rename = button(tr("Переименовать"));
    auto* save = button(tr("Экспорт PNG"));
    auto* remove = button(tr("Удалить"));
    actions->addWidget(rename);
    actions->addWidget(save);
    actions->addStretch();
    actions->addWidget(remove);
    collection->addWidget(m_actions);
    connect(rename, &QPushButton::clicked, this, [this] {
        const int index = m_store.selected();
        bool ok = false;
        const auto name = QInputDialog::getText(this, tr("Переименовать скин"), tr("Название"), QLineEdit::Normal,
                                                m_store.entries().at(index).name, &ok);
        if (ok) {
            if (!m_store.rename(index, name))
                report(m_store.error());
            rebuild();
        }
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const int index = m_store.selected();
        auto name = m_store.entries().at(index).name.left(100);
        name.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
        QFileDialog dialog(this, tr("Экспорт скина"), name + ".png", "PNG (*.png)");
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("png");
        if (dialog.exec() && !m_store.exportFile(index, dialog.selectedFiles().first()))
            report(m_store.error());
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int index = m_store.selected();
        const auto name = fontMetrics().elidedText(m_store.entries().at(index).name, Qt::ElideRight, 280);
        if (PhantomVisuals::confirm(this, tr("Удалить скин?"), tr("Удалить «%1» из коллекции?").arg(name), tr("Удалить"))) {
            if (!m_store.remove(index))
                report(m_store.error());
            rebuild();
        }
    });

    auto* links = panel(right, 0);
    links->addWidget(label(tr("Сайты со скинами"), "phantomHeading"));
    auto* sites = new QGridLayout;
    links->addLayout(sites);
    auto link = [this, sites](int index, const QString& name, const QString& address) {
        auto* card = button(name + "   ↗");
        card->setToolTip(address);
        sites->addWidget(card, index / 2, index % 2);
        connect(card, &QPushButton::clicked, this, [this, address] {
            if (!QDesktopServices::openUrl(QUrl(address)))
                report(tr("Не удалось открыть браузер."));
        });
    };
    link(0, "NameMC", "https://namemc.com/minecraft-skins");
    link(1, "The Skindex", "https://www.minecraftskins.com/");
    link(2, "Planet Minecraft", "https://www.planetminecraft.com/skins/");
    link(3, "MinecraftSkins.net", "https://www.minecraftskins.net/");

    if (!m_store.load()) {
        add->setEnabled(false);
        setAcceptDrops(false);
        m_message->setText(m_store.error());
    }
    rebuild();
}

void PhantomSkins::importFiles(const QStringList& paths)
{
    if (paths.isEmpty())
        return;
    const auto errors = m_store.importFiles(paths);
    m_search->clear();
    rebuild();
    if (!errors.isEmpty())
        report(errors.mid(0, 5).join('\n') + (errors.size() > 5 ? tr("\nЕщё ошибок: %1").arg(errors.size() - 5) : QString()));
}

void PhantomSkins::rebuild()
{
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    for (const auto& entry : m_store.entries()) {
        const auto pixels = portrait(entry.image);
        QIcon face(pixels);
        face.addPixmap(pixels, QIcon::Selected);
        auto* item = new QListWidgetItem(face, fontMetrics().elidedText(entry.name, Qt::ElideRight, 88), m_list);
        item->setToolTip(entry.name.toHtmlEscaped());
        item->setData(Qt::UserRole, entry.name);
    }
    m_count->setText(tr("Моя коллекция · %1").arg(m_list->count()));
    m_list->setCurrentRow(m_store.selected());
    filter();
    if (m_list->currentItem())
        m_list->scrollToItem(m_list->currentItem());
    refreshSelection();
}

void PhantomSkins::filter()
{
    const auto query = m_search->text().trimmed();
    bool found = false;
    for (int i = 0; i < m_list->count(); ++i) {
        auto* item = m_list->item(i);
        const bool match = item->data(Qt::UserRole).toString().contains(query, Qt::CaseInsensitive);
        item->setHidden(!match);
        found |= match;
    }
    if (acceptDrops())
        m_message->setText(m_list->count() ? tr("Совпадений нет") : tr("Здесь появятся ваши скины"));
    m_results->setCurrentIndex(found ? 0 : 1);
}

void PhantomSkins::refreshSelection()
{
    const auto index = m_store.selected();
    const bool active = index >= 0;
    const auto entry = active ? m_store.entries().at(index) : PhantomSkinStore::Entry{};
    m_empty->setVisible(!active);
    m_preview->setVisible(active);
    m_reset->setEnabled(active);
    m_preview->setSkin(entry.image, entry.slim);
    m_title->setText(active ? fontMetrics().elidedText(entry.name, Qt::ElideRight, 210) : tr("Предпросмотр"));
    m_title->setToolTip(entry.name.toHtmlEscaped());
    m_actions->setEnabled(active);
    m_search->setEnabled(active);
    m_apply->setSkin(entry.png, entry.slim);
    const QSignalBlocker blocker(m_model);
    m_model->setEnabled(active);
    m_model->setCurrentIndex(entry.slim ? 1 : 0);
}

void PhantomSkins::report(const QString& error)
{
    QMessageBox box(QMessageBox::Warning, tr("Скины"), {}, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.setText(error);
    box.exec();
}

void PhantomSkins::dragEnterEvent(QDragEnterEvent* event)
{
    if (!localPaths(event->mimeData()).isEmpty() && event->possibleActions().testFlag(Qt::CopyAction)) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void PhantomSkins::dropEvent(QDropEvent* event)
{
    const auto paths = localPaths(event->mimeData());
    if (!paths.isEmpty() && event->possibleActions().testFlag(Qt::CopyAction)) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
        importFiles(paths);
    }
}
