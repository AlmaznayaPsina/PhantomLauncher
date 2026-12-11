// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#pragma once

#include <QJsonObject>
#include <QSet>
#include <QWidget>

#include "modplatform/modrinth/DiscoverCatalog.h"

class QVBoxLayout;
class QComboBox;
class QFrame;
class QGridLayout;
class QLabel;
class QListView;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QStandardItemModel;

namespace PhantomVisuals {
class Banner;
}

class DiscoverPage final : public QWidget {
    Q_OBJECT

   public:
    explicit DiscoverPage(const QString& dataRoot, QWidget* parent = nullptr, Discover::Catalog* catalog = nullptr);

    void setVersions(const QList<QPair<QString, QString>>& versions);
    void setFullScreenBanner(bool fullScreen);
    void restoreFilters(const QJsonObject& saved);
    QJsonObject savedFilters() const;
    static bool usesCompactLayout(const QSize& size);

   signals:
    void filtersChanged(const QJsonObject& data);
    void installRequested(const Discover::Recommendation& result);

   protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

   private:
    void updateLayout();
    void refreshBanner();
    void setAdvanced(bool advanced, bool explicitChoice = false);
    void updateFilterSummary();
    Discover::Filters currentFilters() const;
    void request(int offset);
    void setBusy(bool busy);
    void addResults(const QList<Discover::Recommendation>& results, bool more, bool incomplete);
    void updateSelection();
    void loadVisibleCovers();

    QString m_dataRoot;
    Discover::Catalog* m_catalog;
    Discover::Filters m_query;
    QList<Discover::Recommendation> m_results;
    QSet<QString> m_seenProjects;
    QSet<QString> m_requestedCovers;
    NetJob::Ptr m_coverJob;
    QScrollArea* m_scroll;
    QGridLayout* m_grid;
    PhantomVisuals::Banner* m_banner;
    QFrame* m_filters;
    QFrame* m_resultsPanel;
    QFrame* m_requirements;
    QList<QPushButton*> m_preferences;
    QWidget* m_modes;
    QWidget* m_presentation;
    QWidget* m_searchColumn;
    QFrame* m_hardware;
    QWidget* m_actions;
    QVBoxLayout* m_bannerLayout;
    QComboBox* m_version;
    QComboBox* m_loader;
    QLabel* m_status;
    QLabel* m_details;
    QLabel* m_filterSummary;
    QListView* m_list;
    QStandardItemModel* m_model;
    QProgressBar* m_progress;
    QPushButton* m_quick;
    QPushButton* m_advanced;
    QPushButton* m_search;
    QPushButton* m_cancel;
    QPushButton* m_more;
    QPushButton* m_install;
    bool m_showResults = false;
    bool m_fullScreenBanner = false;
    bool m_resultsLayout = false;
    bool m_explicitMode = false;
    bool m_compact = false;
    bool m_layoutInitialized = false;
    bool m_busy = false;
    bool m_hasMore = false;
    int m_offset = 0;
    int m_requestedOffset = 0;
};
