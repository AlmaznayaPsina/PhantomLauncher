// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-18.
#pragma once
#include <QWidget>
#include "ServerRecommendations.h"

class PhantomServersPage;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QTabBar;
class QVBoxLayout;

class ServerDiscoverPage final : public QWidget {
    Q_OBJECT
public:
    explicit ServerDiscoverPage(PhantomServersPage* catalog);
    QJsonObject settings() const;
    void restore(const QJsonObject& settings);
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
    void cancel();
    void showForm(bool form);

    PhantomServersPage* m_catalog;
    QTabBar* m_modes;
    QList<QPushButton*> m_tags;
    QComboBox *m_band, *m_community, *m_theme, *m_modeWeight, *m_sizeWeight, *m_themeWeight;
    QLineEdit* m_version;
    QWidget *m_form, *m_advanced, *m_results;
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
