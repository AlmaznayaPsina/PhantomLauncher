// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#pragma once

#include <functional>
#include <QCache>
#include <QDeadlineTimer>
#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QQueue>
#include <QWidget>

#include "PhantomServerData.h"

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QScrollArea;
class QTabBar;
class QTimer;

namespace PhantomMotion { class Notice; }

class PhantomServersPage : public QWidget {
    Q_OBJECT

   public:
    explicit PhantomServersPage(const QString& dataRoot, QWidget* parent = nullptr, QNetworkAccessManager* network = nullptr);
    void restore(const QJsonArray& legacy);
    void recordLaunch(const PhantomServers::Entry& entry);

    using PageCallback = std::function<void(PhantomServers::PublicPage, QString)>;
    void fetchPublic(const QUrl& url, int page, QObject* job, PageCallback done, bool force = false);
    QWidget* card(const PhantomServers::Entry& entry, const QString& reason = {});

   signals:
    void favoritesChanged();
    void playRequested(const PhantomServers::Entry& entry);
    void saveToGameRequested(const PhantomServers::Entry& entry);

   protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    enum Tab { Catalog, Custom, Favorites, Recent };
    void chooseSource();
    void refreshCatalog(bool force = false);
    void requestPublicPage(int page, bool force = false);
    void showPublicPage(PhantomServers::PublicPage result, int page, bool offlineFilter);
    void catalogError(const QString& message);
    bool publicCatalog() const;
    QString selectedVersion() const;
    void catalogFinished(const QByteArray& payload);
    void rebuild();
    void layoutCards();
    void showLoading();
    void applyCatalog(std::optional<QList<PhantomServers::Entry>> entries);
    void replaceVersions(const QList<PhantomServers::Entry>& entries);
    void refreshSortOptions(const QList<PhantomServers::Entry>& entries);
    QList<PhantomServers::Entry> entriesForTab() const;
    void openDetails(const PhantomServers::Entry& entry, const QString& reason = {});
    void edit(const QString& existing = {});
    void remove(const PhantomServers::Entry& entry);
    void toggleFavorite(const PhantomServers::Entry& entry);
    void ping(const PhantomServers::Entry& entry);
    void finishPing(const QString& key, const std::optional<QJsonObject>& result);
    bool commit(PhantomServers::State state);
    void showError(const QString& message);
    QPixmap icon(const PhantomServers::Entry& entry);
    void loadIcon(const QUrl& url, QLabel* label);
    void fetchIcons();
    QString categoryText(const PhantomServers::Entry& entry) const;

    QString m_path;
    QString m_catalogCache;
    PhantomServers::State m_state;
    QList<PhantomServers::Entry> m_catalog;
    QHash<QString, std::optional<QJsonObject>> m_status;
    QHash<QString, QObject*> m_activePings;
    QCache<QByteArray, QPixmap> m_icons{ 64 };
    QCache<QUrl, QPixmap> m_remoteIcons{ 64 };
    QCache<QUrl, QDeadlineTimer> m_iconFailures{ 128 };
    QHash<QUrl, QList<QPointer<QLabel>>> m_iconLabels;
    QQueue<QUrl> m_iconQueue;
    int m_activeIcons = 0;
    QByteArray m_payload;
    QNetworkAccessManager* m_network;
    QNetworkReply* m_reply = nullptr;
    QObject* m_publicJob = nullptr;
    QTimer* m_searchDelay;
    QDeadlineTimer m_retryAfter;
    QDeadlineTimer m_refreshCooldown;
    int m_page = 1;
    int m_pages = 0;
    int m_total = 0;
    bool m_offlineFilter = false;
    QString m_catalogMessage;
    PhantomMotion::Notice* m_notice;
    QWidget* m_skeleton;
    QObject* m_localJob = nullptr;
    bool m_loaded = false;
    bool m_stateReadable = true;
    int m_columns = 1;
    int m_visibleLimit = 24;
    QTabBar* m_tabs;
    QLineEdit* m_search;
    QComboBox* m_version;
    QComboBox* m_category;
    QComboBox* m_order;
    QPushButton* m_source;
    QPushButton* m_action;
    QLabel* m_summary;
    QWidget* m_pager;
    QPushButton* m_previous;
    QPushButton* m_next;
    QLabel* m_pageNumber;
    QScrollArea* m_scroll;
    QGridLayout* m_cards;
    QList<QWidget*> m_cardWidgets;
    QPushButton* m_showMore = nullptr;
    qint64 m_publicLoadedAt = 0;
};
