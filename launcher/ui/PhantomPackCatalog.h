// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-12.
#pragma once

#include <QWidget>
#include "modplatform/ResourceAPI.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedLayout;
class QPushButton;
class QTextBrowser;

class PhantomPackCatalog final : public QWidget {
    Q_OBJECT

   public:
    explicit PhantomPackCatalog(QWidget* parent = nullptr);
    void open(const QString& query, bool flame);
    void setVersions(const QList<QPair<QString, QString>>& versions);
    static bool validArchive(const ModPlatform::IndexedVersion& file, bool flame);
    static void loadCover(const ModPlatform::IndexedPack& pack, QObject* scope, std::function<void(QPixmap)> callback);

   signals:
    void backRequested(bool flame);
    void installRequested(ModPlatform::IndexedPack project, ModPlatform::IndexedVersion file, QString minecraft, QString loader);

   private:
    bool flame() const;
    const ResourceAPI& api() const;
    void changeSource();
    void search(int offset = 0);
    void selectProject(int row);
    void loadVersions(int offset = 0);
    void selectVersion(int row);
    void resetResults();
    bool authorized() const;

    QObject* m_sourceScope = nullptr;
    QObject* m_searchScope = nullptr;
    QObject* m_projectScope = nullptr;
    QComboBox* m_source;
    QLineEdit* m_query;
    QPushButton* m_key;
    QComboBox* m_minecraft;
    QComboBox* m_loader;
    QComboBox* m_category;
    QComboBox* m_sort;
    QLabel* m_status;
    QListWidget* m_results;
    QStackedLayout* m_resultViews;
    QPushButton* m_more;
    QLabel* m_title;
    QTextBrowser* m_description;
    QComboBox* m_versions;
    QPushButton* m_older;
    QLabel* m_fileInfo;
    QPushButton* m_install;
    QList<ModPlatform::IndexedPack> m_projects;
    QList<ModPlatform::IndexedVersion> m_files;
    int m_nextPage = 0;
    int m_nextVersion = 0;
};
