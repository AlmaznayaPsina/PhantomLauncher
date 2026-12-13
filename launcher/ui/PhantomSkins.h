// SPDX-License-Identifier: GPL-3.0-only
// Phantom Launcher, 2026-12-13.
#pragma once

#include <QWidget>
#include "PhantomSkinStore.h"

class PhantomSkinApply;
class PhantomSkinPreview;
class QComboBox;
class QLabel;
class QPushButton;
class QLineEdit;
class QListWidget;
class QStackedWidget;

class PhantomSkins final : public QWidget {
    Q_OBJECT
   public:
    explicit PhantomSkins(const QString& dataRoot, QWidget* parent = nullptr);
    void importFiles(const QStringList& paths);

   protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

   private:
    void rebuild();
    void filter();
    void refreshSelection();
    void report(const QString& error);

    PhantomSkinStore m_store;
    PhantomSkinPreview* m_preview;
    PhantomSkinApply* m_apply;
    QComboBox* m_model;
    QLabel* m_title;
    QPushButton* m_reset;
    QLabel* m_message;
    QLabel* m_count;
    QLineEdit* m_search;
    QListWidget* m_list;
    QStackedWidget* m_results;
    QWidget* m_actions;
    QWidget* m_empty;
};
