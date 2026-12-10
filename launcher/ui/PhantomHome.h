// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGraphicsOpacityEffect;
class QLabel;
class QListWidget;
class QMenu;
class QPropertyAnimation;
class QPushButton;
class QStackedWidget;
class QToolButton;

class PhantomHome : public QWidget {
    Q_OBJECT

   public:
    enum Section { Vanilla, Mods, Servers, Maps };
    enum VersionKind { Releases, Experimental, Historical };
    static int versionKind(const QString& type);
    static QString bannerPath(const QString& root, const QString& section, const QString& category);

    PhantomHome(QWidget* library, const QString& dataRoot, QWidget* parent = nullptr);
    void setAccountMenu(QMenu* menu, const QString& label);
    void setUtilitiesMenu(QMenu* menu);
    void setSelectedInstance(const QString& name);
    void setVersions(const QList<QPair<QString, QString>>& versions);
    void setVersionStatus(const QString& text, bool canRetry);
    void setServerEntries(const QJsonArray& entries);
    void setAnimationsEnabled(bool enabled);
    void showLibrary();
    bool libraryVisible() const;

   signals:
    void playRequested(const QString& version);
    void versionsRequested();
    void modCatalogRequested(const QString& search, bool packs);
    void serverRequested(const QString& address);
    void serverEntriesChanged(const QJsonArray& entries);
    void animationPreferenceChanged(bool enabled);
    void worldsRequested();
    void newInstanceRequested();
    void skinsRequested();
    void downloadsRequested();
    void appearanceRequested();
    void settingsRequested();
    void libraryVisibilityChanged(bool visible);

   private:
    void selectCategory(Section section, int index);
    void refreshVersions();
    void refreshServers();
    void addServer();

    QString m_dataRoot;
    QWidget* m_library;
    QWidget* m_discover;
    QStackedWidget* m_pages;
    QStackedWidget* m_controls;
    QWidget* m_banner;
    QGraphicsOpacityEffect* m_opacity;
    QPropertyAnimation* m_transition;
    QToolButton* m_account;
    QToolButton* m_utilities;
    QPushButton* m_libraryButton;
    QList<QToolButton*> m_tabs;
    QLabel* m_title;
    QLabel* m_description;
    QLabel* m_instance;
    QLabel* m_versionStatus;
    QComboBox* m_versionKind;
    QComboBox* m_version;
    QComboBox* m_modKind;
    QPushButton* m_play;
    QPushButton* m_retry;
    QCheckBox* m_animations;
    QListWidget* m_servers;
    QCheckBox* m_favoritesOnly;
    QJsonArray m_serverEntries;
    QList<QPair<QString, QString>> m_versions;
    Section m_section = Vanilla;
    int m_category = 0;
};
