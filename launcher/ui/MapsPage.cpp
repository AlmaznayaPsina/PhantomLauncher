// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#include "MapsPage.h"
#include "Application.h"
#include "InstanceList.h"
#include "PhantomMotion.h"
#include "PhantomVisuals.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "modplatform/flame/Maps.h"
#include <QDesktopServices>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {
using PhantomVisuals::label;

QPushButton* action(const QString& caption, bool primary = false)
{
    auto* button = new PhantomMotion::Button(caption);
    button->setObjectName(primary ? "phantomPrimary" : "phantomSecondary");
    return button;
}

QComboBox* combo(const QString& caption)
{
    auto* box = new PhantomVisuals::ComboBox;
    box->setObjectName("phantomField");
    box->setAccessibleName(caption);
    return box;
}

QString gameVersion(MinecraftInstance* instance)
{
    if (!instance || instance->isRunning() || instance->launchController() || !instance->getPackProfile())
        return {};
    return instance->getPackProfile()->getComponentVersion("net.minecraft");
}

QGridLayout* panel(QVBoxLayout* root, const QString& title)
{
    auto* frame = new QFrame;
    frame->setObjectName("phantomPanel");
    auto* grid = new QGridLayout(frame);
    grid->setContentsMargins(20, 18, 20, 18);
    grid->setSpacing(12);
    grid->addWidget(label(title, "discoverPanelTitle"), 0, 0, 1, 3);
    root->addWidget(frame);
    return grid;
}
}

MapsPage::MapsPage(QWidget* parent) : QWidget(parent)
{
    setObjectName("mapsPage");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 16, 24, 16);
    root->setSpacing(16);
    auto* search = panel(root, tr("Поиск карт на CurseForge"));
    search->addWidget(label(tr("Результаты откроются в браузере по умолчанию."), "phantomMuted"), 1, 0, 1, 3);
    auto* text = new QLineEdit;
    text->setObjectName("phantomField");
    text->setPlaceholderText(tr("Название карты или ключевые слова"));
    text->setClearButtonEnabled(true);
    search->addWidget(text, 2, 0, 1, 2);
    auto* find = action(tr("Найти"), true);
    find->setProperty("discoverAction", "mapSearch");
    search->addWidget(find, 2, 2);
    m_version = combo("Minecraft");
    m_version->addItem(tr("Все версии"));
    auto* kind = combo(tr("Категория карты"));
    kind->addItem(tr("Все категории"));
    kind->addItem(tr("Выживание"), "survival");
    kind->addItem(tr("Приключения"), "adventure");
    kind->addItem(tr("Паркур"), "parkour");
    kind->addItem(tr("Головоломки"), "puzzle");
    kind->addItem(tr("Постройки"), "creation");
    kind->addItem(tr("Мини-игры"), "game-map");
    kind->addItem(tr("Миры с модами"), "modded-world");
    auto* sort = combo(tr("Сортировка"));
    sort->addItem(tr("По релевантности"), "relevancy");
    sort->addItem(tr("По скачиваниям"), "total downloads");
    search->addWidget(m_version, 3, 0);
    search->addWidget(kind, 3, 1);
    search->addWidget(sort, 3, 2);
    search->setColumnStretch(0, 1);
    search->setColumnStretch(1, 1);
    auto* error = label(tr("Не удалось открыть браузер. Проверьте настройки браузера по умолчанию."), "phantomMuted");
    search->addWidget(error, 4, 0, 1, 3);
    error->hide();
    connect(text, &QLineEdit::returnPressed, find, &QPushButton::click);
    connect(find, &QPushButton::clicked, this, [this, text, kind, sort, error] {
        const auto url = Maps::searchUrl(text->text(), m_version->currentData().toString(), kind->currentData().toString(),
                                         sort->currentData().toString());
        error->setVisible(!QDesktopServices::openUrl(url));
    });

    auto* local = panel(root, tr("Установка из ZIP"));
    local->addWidget(label(tr("Выберите архив карты, затем укажите экземпляр Minecraft. Существующие миры сохранятся."),
                           "phantomMuted"), 1, 0, 1, 3);
    m_install = action(tr("Выбрать ZIP"), true);
    auto* worlds = action(tr("Открыть миры установки"));
    local->addWidget(m_install, 2, 0);
    local->addWidget(worlds, 2, 1);
    local->setColumnStretch(2, 1);
    m_status = label({}, "phantomMuted");
    m_status->hide();
    local->addWidget(m_status, 3, 0, 1, 3);
    connect(m_install, &QPushButton::clicked, this, &MapsPage::chooseArchive);
    connect(worlds, &QPushButton::clicked, this, &MapsPage::worldsRequested);
    root->addStretch();
}

void MapsPage::setVersions(const QList<QPair<QString, QString>>& list)
{
    const auto selected = m_version->currentData();
    m_version->clear();
    m_version->addItem(tr("Все версии"));
    for (const auto& [version, type] : list)
        if (type == "release")
            m_version->addItem(version, version);
    m_version->setCurrentIndex(qMax(0, m_version->findData(selected)));
}

void MapsPage::chooseArchive()
{
    const auto path = QFileDialog::getOpenFileName(this, tr("Выберите карту"), {}, tr("Архивы карт (*.zip *.ZIP)"));
    if (path.isEmpty() || !APPLICATION_DYN)
        return;

    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("phantomWelcome");
    dialog->setStyleSheet(PhantomVisuals::styleSheet());
    dialog->setWindowTitle(tr("Установка карты"));
    dialog->setMinimumWidth(480);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(14);
    layout->addWidget(label(QFileInfo(path).fileName(), "discoverPanelTitle"));
    layout->addWidget(label(tr("Выберите экземпляр с подходящей версией Minecraft. Фильтры поиска не применяются к ZIP."),
                            "phantomMuted"));
    auto* instances = combo(tr("Экземпляр Minecraft"));
    auto* model = APPLICATION->instances();
    for (int i = 0; i < model->count(); ++i) {
        auto* instance = model->at(i);
        const auto version = gameVersion(instance);
        if (!version.isEmpty())
            instances->addItem(instance->name() + " · " + version, instance->id());
    }
    layout->addWidget(instances);
    if (!instances->count()) {
        dialog->deleteLater();
        m_status->setText(tr("Нет доступных экземпляров. Создайте экземпляр Minecraft или закройте игру."));
        m_status->show();
        return;
    }
    auto* add = action(tr("Установить"), true);
    layout->addWidget(add);
    connect(add, &QPushButton::clicked, dialog, [this, dialog, instances, path] {
        const auto id = instances->currentData().toString();
        dialog->accept();
        install(path, id);
    });
    dialog->open();
}

void MapsPage::install(const QString& path, const QString& id)
{
    auto* instance = APPLICATION->instances()->getInstanceById(id);
    m_status->show();
    if (gameVersion(instance).isEmpty()) {
        m_status->setText(tr("Экземпляр недоступен. Закройте игру и повторите установку."));
        return;
    }
    m_install->setEnabled(false);
    m_status->setText(tr("Распаковка и проверка мира…"));
    auto* worker = new QFutureWatcher<Maps::Result>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, name = instance->name()] {
        const auto result = worker->result();
        worker->deleteLater();
        m_install->setEnabled(true);
        m_status->setText(result.error.isEmpty() ? tr("Мир установлен в «%1» · saves/%2").arg(name, result.folder) : result.error);
    });
    worker->setFuture(QtConcurrent::run([path, saves = instance->worldDir()] { return Maps::install(path, saves); }));
}
