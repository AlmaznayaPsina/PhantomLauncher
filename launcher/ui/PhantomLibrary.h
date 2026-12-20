// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>

#include <QCache>
#include <QDeadlineTimer>
#include <QHash>
#include <QSet>
#include <QPointer>
#include <QPixmap>
#include <QStringList>
#include <QWidget>

namespace PhantomMotion { class Tween; }

class QTimer;
class QLabel;
class QListWidget;
class QLineEdit;
class QComboBox;
class QMenu;
class QPushButton;
class PhantomProgressBar final : public QWidget {
    Q_OBJECT

   public:
    PhantomProgressBar();
    void setValue(int value);
    int value() const { return m_value; }

   protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void paintEvent(QPaintEvent*) override;

   private:
    void sync();
    PhantomMotion::Tween* m_motion;
    int m_value = -1;
    qreal m_left = 0;
    qreal m_right = 0;
};

class QTabWidget;
class Task;
class LaunchController;
class InstanceList;
class SettingsObject;
class MinecraftInstance;
class InstanceTask;

namespace PhantomVisuals { class Banner; }

class PhantomLibrary final : public QWidget {
    Q_OBJECT

   public:
    using CoverLoader = std::function<void(const QString&, const QString&, std::function<void(QPixmap)>)>;
    PhantomLibrary(InstanceList* instances, SettingsObject* settings, QWidget* parent = nullptr, CoverLoader coverLoader = {});
    void setBannerRoot(const QString& dataRoot);
    void addInstanceActions(const QList<QAction*>& actions);
    void setSelectedInstance(const QString& id);
    void watchLaunch(LaunchController* controller);
    bool installationActive() const;
    void startInstallation(Task* task, const QString& name = {}, const QString& version = {}, const QString& icon = {}, InstanceTask* source = nullptr);

   signals:
    void discoverRequested();
    void instanceSelected(const QString& id);
    void pageRequested(const QString& id, const QString& page);
    void playRequested(const QString& id);
    void cancelRequested(const QString& id);
    void licenseRequested();

   protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    void refresh();
    void refreshDetails();
    void updatePanel();
    void requestCover(MinecraftInstance* instance);
    QPixmap cover(MinecraftInstance* instance);
    QWidget* resourcePanel(MinecraftInstance* instance);
    QWidget* worldPanel(MinecraftInstance* instance);
    QWidget* settingsPanel(MinecraftInstance* instance);
    void diagnostics();
    CoverLoader m_loadCover;
    QCache<QString, QPixmap> m_originals{ 128 };
    QSet<QString> m_pendingCovers;
    QCache<QString, QDeadlineTimer> m_coverFailures{ 128 };
    QHash<QString, QPixmap> m_custom;
    QPointer<MinecraftInstance> m_bound;
    QList<QLabel*> m_stats;
    QPushButton* m_folder;
    QString m_messageId;
    QPointer<LaunchController> m_controller;
    void refreshLaunch();
    void setProgressTask(Task* task);
    void scanSizes();
    void chooseCover();
    QString coverPath() const;
    MinecraftInstance* selected() const;

    InstanceList* m_instances;
    SettingsObject* m_settings;
    QListWidget* m_list;
    QComboBox* m_filter;
    QComboBox* m_sort;
    QLineEdit* m_search;
    QLabel* m_summary;
    QLabel* m_cover;
    QLabel* m_title;
    PhantomVisuals::Banner* m_emptyBanner;
    QString m_bannerRoot;
    QLabel* m_meta;
    QLabel* m_status;
    QLabel* m_progressPercent;
    QLabel* m_license;
    QPushButton* m_connectAccount;
    PhantomProgressBar* m_progress;
    QTabWidget* m_tabs;
    QPointer<Task> m_progressTask;
    QPointer<Task> m_installTask;
    QString m_installAction;
    QString m_launchMessage;
    QString m_progressStatus;
    QPushButton* m_play;
    QPushButton* m_cancel;
    QPushButton* m_favorite;
    QMenu* m_actions;
    QPushButton* m_actionsButton;
    QString m_selectedId;
    QString m_inFlightId;
    QStringList m_favorites;
    QStringList m_order;
    QHash<QString, qint64> m_sizes;
    int m_transfers = 0;
    bool m_scanning = false;
    bool m_scanAgain = false;
    bool m_refreshQueued = false;
    bool m_libraryDirty = true;
    QTimer* m_taskRefresh;
    bool m_stepProgress = false;
    QString m_installName;
    QString m_installVersion;
    QString m_installIcon;
    QString m_installGame;
    QString m_installLoader;
    static constexpr const char* InstallSelectionId = "__phantom_installing__";
};
