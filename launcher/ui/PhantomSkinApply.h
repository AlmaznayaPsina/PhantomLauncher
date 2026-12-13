// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#pragma once

#include <QSharedPointer>
#include <QWidget>

class QLabel;
class QPushButton;
namespace Net {
class Request;
}

class PhantomSkinApply final : public QWidget {
   public:
    explicit PhantomSkinApply(QWidget* parent = nullptr);
    void setSkin(const QByteArray& png, bool slim);

   private:
    void bindAccount();
    void updateAccount();
    void upload();
    void updateControls();

    QLabel* m_status;
    QPushButton* m_apply;
    QByteArray m_png;
    bool m_slim = false;
    bool m_allowed = false;
    QString m_accountId;
    QString m_hint;
    QString m_result;
    QSharedPointer<Net::Request> m_request;
};
