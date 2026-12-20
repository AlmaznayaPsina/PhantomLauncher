// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#pragma once
#include <QJsonObject>
#include <QWidget>
#include "ServerRecommendations.h"

class PhantomServersPage;
class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QBoxLayout;
class QGridLayout;

class ServerDiscoverPage final : public QWidget {
    Q_OBJECT
public:
    explicit ServerDiscoverPage(PhantomServersPage* catalog);
    QJsonObject settings() const;
    void restore(const QJsonObject& settings);
    void setVersions(const QList<QPair<QString, QString>>& versions);
signals:
    void changed();
protected:
    void resizeEvent(QResizeEvent* event) override;
    void hideEvent(QHideEvent* event) override;
private:
    PhantomServers::Preferences preferences() const;
    void layoutResults();
    void start();
    void nextPage();
    void finish();
    void completeRequest();
    void cancel();
    void showForm(bool form);

    PhantomServersPage* m_catalog;
    QList<QPushButton*> m_tags;
    QComboBox *m_band, *m_theme, *m_priority, *m_version;
    QBoxLayout* m_fields;
    QBoxLayout* m_formActions;
    QBoxLayout* m_resultActions;
    QGridLayout* m_resultCards;
    QWidget *m_form, *m_results;
    QLabel* m_versionHint;
    QJsonObject m_legacy;
    QScrollArea* m_scroll;
    QLabel* m_summary;
    QPushButton *m_search, *m_back;
    QObject* m_job = nullptr;
    PhantomServers::Preferences m_query;
    QList<QUrl> m_urls;
    QList<PhantomServers::Entry> m_entries;
    QString m_error;
    QList<QWidget*> m_cards;
    int m_columns = 0;
};
