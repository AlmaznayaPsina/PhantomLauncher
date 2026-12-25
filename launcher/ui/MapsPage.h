// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
#include <QJsonObject>
#include <QUrl>

class DiscoverPage;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
namespace PhantomMotion { class ProgressBar; }

class MapsPage final : public QWidget {
    Q_OBJECT

   public:
    explicit MapsPage(DiscoverPage* discover);
    void setVersions(const QList<QPair<QString, QString>>& versions);

   protected:
    void showEvent(QShowEvent* event) override;

   private:
    void connectSource();
    void search(int offset);
    QWidget* card(const QJsonObject& project);
    void details(const QJsonObject& project);
    void chooseInstance(const QJsonObject& project);
    void install(const QJsonObject& project, QString id, QString version, int offset = 0);
    void busy(bool active, const QString& message);

    DiscoverPage* m_discover;
    QWidget* m_controls;
    QLineEdit* m_text;
    QComboBox* m_version;
    QComboBox* m_kind;
    QComboBox* m_sort;
    QLabel* m_status;
    PhantomMotion::ProgressBar* m_progress;
    QScrollArea* m_scroll;
    QPushButton* m_prev;
    QPushButton* m_next;
    int m_offset = 0;
    int m_more = -1;
    bool m_connected = false;
};
