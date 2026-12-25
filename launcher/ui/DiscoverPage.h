// Modified by Phantom Launcher on 2026-12-25.
// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#pragma once

#include <functional>
#include <QJsonObject>
#include <QSet>
#include <QPointer>
#include <QWidget>

#include "modplatform/modrinth/DiscoverCatalog.h"

class QVBoxLayout;
class QComboBox;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
namespace PhantomMotion { class Stack; class ProgressBar; class Disclosure; }
class QBoxLayout;
class QButtonGroup;
class MapsPage;
class ServerDiscoverPage;
class PhantomServersPage;
class DiscoverImageLoader;
class DiscoverResultCard;

namespace PhantomVisuals {
class Banner;
}

class DiscoverPage final : public QWidget {
    Q_OBJECT

   public:
    explicit DiscoverPage(const QString& dataRoot, QWidget* parent = nullptr, Discover::Catalog* catalog = nullptr);

    void loadPackCover(const QUrl& url, QWidget* target, std::function<void(const QPixmap&)> callback);
    void showMaps();
    void enableServers(PhantomServersPage* catalog);
    void setVersions(const QList<QPair<QString, QString>>& versions);
    void setFullScreenBanner(bool fullScreen);
    void restoreFilters(const QJsonObject& saved);
    QJsonObject savedFilters() const;
    static bool usesCompactLayout(const QSize& size);

   signals:
    void worldsRequested();
    void filtersChanged(const QJsonObject& data);
    void installRequested(const Discover::Recommendation& result);

   protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

   private:
    void updateLayout();
    void refreshBanner();
    void updateMode();
    void updateMoreCriteriaLabel();
    void rememberQuery(const QString& text);
    void updateFilterSummary();
    Discover::Filters currentFilters() const;
    void startSearch(const Discover::Filters& filters);
    void request(int offset);
    void setBusy(bool busy);
    void addResults(const QList<Discover::Recommendation>& results, bool more, bool incomplete);
    int cardColumns() const;
    void layoutCards();
    void scheduleCovers();
    void showDetails(const Discover::Recommendation& result, QPushButton* opener, const QPixmap& cover);
    void closeDetails();
    void loadVisibleCovers();

    QButtonGroup* m_categories = nullptr;
    MapsPage* m_maps = nullptr;
    ServerDiscoverPage* m_serverDiscover = nullptr;
    QString m_dataRoot;
    Discover::Catalog* m_catalog;
    Discover::Filters m_query;
    QList<DiscoverResultCard*> m_cards;
    QSet<QString> m_seenProjects;
    DiscoverImageLoader* m_images;
    PhantomMotion::Stack* m_pages;
    QWidget* m_detailPage = nullptr;
    QPointer<QPushButton> m_detailsOpener;
    int m_resultsScroll = 0;
    QScrollArea* m_scroll;
    QBoxLayout* m_criteria;
    QBoxLayout* m_advanced;
    QBoxLayout* m_compatibility;
    PhantomVisuals::Banner* m_banner;
    QFrame* m_filters;
    QFrame* m_resultsPanel;
    QWidget* m_skeleton;
    PhantomMotion::Disclosure* m_requirements;
    QList<QPushButton*> m_preferences;
    QWidget* m_modes;
    QPushButton* m_hardware;
    QWidget* m_actions;
    QWidget* m_textPanel;
    QComboBox* m_textVersion;
    QComboBox* m_textLoader;
    QComboBox* m_order;
    QLineEdit* m_text;
    QComboBox* m_version;
    QComboBox* m_loader;
    QLabel* m_title;
    QLabel* m_status;
    QLabel* m_partialHint;
    QLabel* m_filterSummary;
    QWidget* m_recommendations;
    QWidget* m_partial;
    QGridLayout* m_recommendedCards;
    QGridLayout* m_partialCards;
    QPushButton* m_listMode;
    QPushButton* m_gridMode;
    QPushButton* m_edit;
    int m_cardColumns = 0;
    bool m_gridCards = false;
    bool m_coversQueued = false;
    PhantomMotion::ProgressBar* m_progress;
    QPushButton* m_normal;
    QWidget* m_historyRow;
    QComboBox* m_history;
    QWidget* m_externalResults;
    QPushButton* m_personal;
    QPushButton* m_moreCriteria;
    QPushButton* m_search;
    QPushButton* m_cancel;
    QPushButton* m_more;

    bool m_showResults = false;
    bool m_fullScreenBanner = false;
    bool m_resultsLayout = false;
    bool m_compact = false;
    bool m_busy = false;
    bool m_hasMore = false;
    int m_offset = 0;
    int m_requestedOffset = 0;
};
