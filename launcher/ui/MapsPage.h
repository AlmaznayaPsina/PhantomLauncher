// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

class MapsPage final : public QWidget {
    Q_OBJECT

   public:
    explicit MapsPage(QWidget* parent = nullptr);
    void setVersions(const QList<QPair<QString, QString>>& versions);

   signals:
    void worldsRequested();

   private:
    void chooseArchive();
    void install(const QString& path, const QString& id);

    QComboBox* m_version;
    QLabel* m_status;
    QPushButton* m_install;
};
