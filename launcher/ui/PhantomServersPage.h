// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#pragma once

#include <QCache>
#include <QHash>
#include <QPixmap>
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

class PhantomServersPage : public QWidget {
    Q_OBJECT

   public:
    explicit PhantomServersPage(const QString& dataRoot, QWidget* parent = nullptr);
    void restore(const QJsonArray& legacy);
    void recordLaunch(const PhantomServers::Entry& entry);

   signals:
    void playRequested(const PhantomServers::Entry& entry);
    void saveToGameRequested(const PhantomServers::Entry& entry);

   protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    enum Tab { Catalog, Custom, Favorites, Recent };
    void chooseSource();
    void refreshCatalog();
    void catalogFinished(const QByteArray& payload);
    void rebuild();
    void replaceVersions(const QList<PhantomServers::Entry>& entries);
    void refreshSortOptions(const QList<PhantomServers::Entry>& entries);
    QList<PhantomServers::Entry> entriesForTab() const;
    QWidget* card(const PhantomServers::Entry& entry);
    void openDetails(const PhantomServers::Entry& entry);
    void edit(const QString& existing = {});
    void remove(const PhantomServers::Entry& entry);
    void toggleFavorite(const PhantomServers::Entry& entry);
    void ping(const PhantomServers::Entry& entry);
    void finishPing(const QString& key, const std::optional<QJsonObject>& result);
    bool commit(PhantomServers::State state);
    void showError(const QString& message);
    QPixmap icon(const PhantomServers::Entry& entry);
    QString categoryText(const PhantomServers::Entry& entry) const;

    QString m_path;
    PhantomServers::State m_state;
    QList<PhantomServers::Entry> m_catalog;
    QHash<QString, std::optional<QJsonObject>> m_status;
    QHash<QString, QObject*> m_activePings;
    QCache<QByteArray, QPixmap> m_icons{ 64 };
    QByteArray m_payload;
    QNetworkAccessManager* m_network;
    QNetworkReply* m_reply = nullptr;
    QString m_catalogMessage;
    QString m_notice;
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
    QScrollArea* m_scroll;
    QGridLayout* m_cards;
};
