// Modified by Phantom Launcher on 2026-12-13.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#pragma once

#include <QStringList>
#include <QWidget>

class DiscoverPage;
class PhantomPackCatalog;
class PhantomServersPage;
class QAction;
class QComboBox;
class QGraphicsOpacityEffect;
class QLabel;
class QMenu;
class QPropertyAnimation;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace Discover {
class Catalog;
}

class PhantomHome : public QWidget {
    Q_OBJECT

   public:
    enum Section { Vanilla, Mods, Servers, Maps };
    enum VersionKind { Releases, Experimental, Historical };
    static int versionKind(const QString& type);
    static QString bannerPath(const QString& root, const QString& section, const QString& category);

    PhantomHome(QWidget* library, const QString& dataRoot, QWidget* parent = nullptr, Discover::Catalog* catalog = nullptr);
    void setAccountMenu(QMenu* menu, const QString& label, const QString& accountType = {});
    void setUtilitiesMenu(QMenu* menu);
    void setSelectedInstance(const QString& name);
    void setVersions(const QList<QPair<QString, QString>>& versions);
    void setVersionStatus(const QString& text, bool canRetry);
    void setAnimationsEnabled(bool enabled);
    void showLibrary();
    void showSkins();
    void showDiscover();
    void showServers();
    PhantomServersPage* servers() const { return m_serversPage; }
    DiscoverPage* discover() const { return m_discoverPage; }
    PhantomPackCatalog* packCatalog() const { return m_packCatalog; }
    bool libraryVisible() const;

   signals:
    void playRequested(const QString& version);
    void versionsRequested();
    void modCatalogRequested(const QString& search);
    void animationPreferenceChanged(bool enabled);
    void worldsRequested();
    void newInstanceRequested();
    void downloadsRequested();
    void appearanceRequested();
    void settingsRequested();
    void libraryVisibilityChanged(bool visible);

   protected:
    void resizeEvent(QResizeEvent* event) override;

   private:
    void selectCategory(Section section, int index);
    void refreshCategoryBanner();
    void refreshVersions();
    void showProfile();
    void clearUpperSelection();

    QString m_dataRoot;
    QWidget* m_library;
    DiscoverPage* m_discoverPage;
    PhantomServersPage* m_serversPage;
    PhantomPackCatalog* m_packCatalog;
    QWidget* m_categoriesPage;
    QWidget* m_profile;
    QWidget* m_skins = nullptr;
    QStackedWidget* m_pages;
    QStackedWidget* m_controls;
    QWidget* m_banner;
    QGraphicsOpacityEffect* m_opacity;
    QPropertyAnimation* m_transition;
    QToolButton* m_account;
    QToolButton* m_windowMode;
    QToolButton* m_discoverTab;
    QToolButton* m_profileAccounts;
    QLabel* m_profileAccount;
    QToolButton* m_utilities;
    QToolButton* m_libraryButton;
    QList<QToolButton*> m_tabs;
    QLabel* m_title;
    QLabel* m_description;
    QLabel* m_instance;
    QLabel* m_versionStatus;
    QComboBox* m_versionKind;
    QComboBox* m_version;
    QComboBox* m_modKind;
    QComboBox* m_modSource;
    QPushButton* m_play;
    QPushButton* m_retry;
    QAction* m_animations;
    QList<QPair<QString, QString>> m_versions;
    Section m_section = Vanilla;
    bool m_compactBanner = false;
    bool m_fullScreenBanner = false;
    int m_category = 0;
};
