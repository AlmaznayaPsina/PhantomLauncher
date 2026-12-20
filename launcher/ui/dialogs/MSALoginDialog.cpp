// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "MSALoginDialog.h"
#include "Application.h"
#include "Handle.h"
#include "settings/SettingsObject.h"

#include "ui_MSALoginDialog.h"

#include "DesktopServices.h"
#include "minecraft/auth/AuthFlow.h"
#include "ui/PhantomVisuals.h"

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QLocale>
#include <QTime>
#include <QPainter>
#include <QPixmap>
#include <QSize>
#include <QUrl>
#include <QtWidgets/QPushButton>

#include "qrencode.h"

MSALoginDialog::MSALoginDialog(QWidget* parent) : QDialog(parent), ui(new Ui::MSALoginDialog)
{
    ui->setupUi(this);

    setWindowIcon(QIcon(QStringLiteral(":/phantom.svg")));
    ui->verticalLayout_6->setContentsMargins(20, 16, 20, 16);
    ui->verticalLayout_6->setSpacing(10);
    auto* heading = PhantomVisuals::label(tr("Sign in to Microsoft"), "phantomHeading");
    ui->verticalLayout_6->insertWidget(0, heading);
    ui->stackedWidget->setCurrentIndex(0);
    ui->stackedWidget2->setCurrentIndex(0);
    ui->stackedWidget->setProperty("phantomLoginSection", true);
    ui->stackedWidget2->setProperty("phantomLoginSection", true);
    ui->loginButton->setObjectName("phantomPrimary");
    ui->copyCode->setObjectName("phantomSecondary");
    ui->copyCode->setText(tr("Copy code"));
    ui->copyCode->setIcon({});
    ui->copyCode->setFlat(false);
    ui->qr->setAccessibleName(tr("Microsoft sign-in QR code"));
    for (auto* status : { ui->status, ui->status2 }) {
        status->clear();
        status->setTextFormat(Qt::PlainText);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    const auto light = PhantomVisuals::isLight();
    setStyleSheet(PhantomVisuals::styleSheet(light) + QStringLiteral(R"(
        QStackedWidget[phantomLoginSection="true"] { background: %1; border-radius: 10px; }
        QLabel#code { color: %2; }
        QLabel#status, QLabel#status2, QLabel#linkFeedback { color: %3; }
    )").arg(PhantomVisuals::tone(PhantomVisuals::surface, light), PhantomVisuals::tone(PhantomVisuals::textColor, light),
            PhantomVisuals::tone(PhantomVisuals::muted, light)));
    setObjectName("phantomWelcome");

    QFont font = ui->code->font();
    font.setFamily(APPLICATION->settings()->get("ConsoleFont").toString());
    font.setPointSize(21);
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    ui->code->setFont(font);

    auto* feedback = PhantomVisuals::label({}, "linkFeedback");
    feedback->setAlignment(Qt::AlignCenter);
    ui->verticalLayout_6->insertWidget(ui->verticalLayout_6->count() - 1, feedback);
    const auto showFeedback = [feedback](const QString& message) {
        feedback->setText(message);
        feedback->setAccessibleName(message);
    };
    connect(ui->copyCode, &QPushButton::clicked, this, [this, showFeedback] {
        QApplication::clipboard()->setText(ui->code->text());
        showFeedback(tr("Code copied."));
    });
    connect(ui->loginButton, &QPushButton::clicked, this, [this, showFeedback] {
        if (m_url.isValid() && !DesktopServices::openUrl(m_url)) {
            QApplication::clipboard()->setText(m_url.toString());
            showFeedback(tr("Could not open the browser. The sign-in link was copied."));
        }
    });
    auto* cancel = ui->buttonBox->button(QDialogButtonBox::Cancel);
    cancel->setObjectName("phantomSecondary");
    cancel->setText(tr("Cancel"));
    setTabOrder(ui->loginButton, ui->copyCode);
    setTabOrder(ui->copyCode, ui->qrMessage);
    setTabOrder(ui->qrMessage, cancel);

    m_codeExpiry.setSingleShot(true);
    connect(&m_codeExpiry, &QTimer::timeout, this, [this] {
        ui->qrMessage->setText(tr("The code has expired. Close this window and start sign-in again."));
        ui->copyCode->setEnabled(false);
        ui->qr->clear();
        ui->code->clear();
    });
}

int MSALoginDialog::exec()
{
    // Setup the login task and start it
    m_account = MinecraftAccount::createBlankMSA();
    m_authflow_task.reset(new AuthFlow(m_account->accountData(), AuthFlow::Action::Login));
    connect(m_authflow_task.get(), &Task::failed, this, &MSALoginDialog::onAuthFlowTaskFailed);
    connect(m_authflow_task.get(), &Task::succeeded, this, &QDialog::accept);
    connect(m_authflow_task.get(), &Task::aborted, this, &MSALoginDialog::reject);
    connect(m_authflow_task.get(), &Task::status, this, &MSALoginDialog::onAuthFlowStatus);
    connect(m_authflow_task.get(), &AuthFlow::authorizeWithBrowser, this, &MSALoginDialog::authorizeWithBrowser);
    connect(m_authflow_task.get(), &AuthFlow::authorizeWithBrowserWithExtra, this, &MSALoginDialog::authorizeWithBrowserWithExtra);
    connect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_authflow_task.get(), &Task::abort);

    m_devicecode_task.reset(new AuthFlow(m_account->accountData(), AuthFlow::Action::DeviceCode));
    connect(m_devicecode_task.get(), &Task::failed, this, &MSALoginDialog::onDeviceCodeTaskFailed);
    connect(m_devicecode_task.get(), &Task::succeeded, this, &QDialog::accept);
    connect(m_devicecode_task.get(), &Task::aborted, this, &MSALoginDialog::reject);
    connect(m_devicecode_task.get(), &Task::status, this, &MSALoginDialog::onDeviceFlowStatus);
    connect(m_devicecode_task.get(), &AuthFlow::authorizeWithBrowser, this, &MSALoginDialog::authorizeWithBrowser);
    connect(m_devicecode_task.get(), &AuthFlow::authorizeWithBrowserWithExtra, this, &MSALoginDialog::authorizeWithBrowserWithExtra);
    connect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_devicecode_task.get(), &Task::abort);
    QMetaObject::invokeMethod(m_authflow_task.get(), &Task::start, Qt::QueuedConnection);
    QMetaObject::invokeMethod(m_devicecode_task.get(), &Task::start, Qt::QueuedConnection);

    return QDialog::exec();
}

MSALoginDialog::~MSALoginDialog()
{
    delete ui;
}

void MSALoginDialog::onAuthFlowTaskFailed(QString reason)
{
    // Set message
    m_authflow_task->disconnect();
    ui->stackedWidget2->setCurrentIndex(0);
    ui->status2->setText(reason);
    ui->loadingLabel2->setText(m_authflow_task->getStatus());
    disconnect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_authflow_task.get(), &Task::abort);
    if (m_devicecode_task->getState() == Task::State::Failed) {
        disconnect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_devicecode_task.get(), &Task::abort);
        connect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, this, &MSALoginDialog::reject,
                Qt::UniqueConnection);
    }
}

void MSALoginDialog::onDeviceCodeTaskFailed(QString reason)
{
    // Set message
    m_codeExpiry.stop();
    m_devicecode_task->disconnect();
    ui->stackedWidget->setCurrentIndex(0);
    ui->status->setText(reason);
    ui->loadingLabel->setText(m_devicecode_task->getStatus());
    disconnect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_devicecode_task.get(), &Task::abort);
    if (m_authflow_task->getState() == Task::State::Failed) {
        disconnect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, m_authflow_task.get(), &Task::abort);
        connect(ui->buttonBox->button(QDialogButtonBox::Cancel), &QPushButton::clicked, this, &MSALoginDialog::reject,
                Qt::UniqueConnection);
    }
}

void MSALoginDialog::authorizeWithBrowser(const QUrl& url)
{
    ui->stackedWidget2->setCurrentIndex(1);
    ui->loginButton->setToolTip(QString("<div style='width: 200px;'>%1</div>").arg(url.toString()));
    m_url = url;
}

void paintQR(QPainter& painter, const QSize canvasSize, const QString& data, QColor fg)
{
    Handle<QRcode, QRcode_free> qr{ QRcode_encodeString(data.toUtf8().constData(), 0, QRecLevel::QR_ECLEVEL_M, QRencodeMode::QR_MODE_8,
                                                        1) };
    if (!qr) {
        qWarning() << "Unable to encode" << data << "as QR code";
        return;
    }

    painter.setPen(Qt::NoPen);
    painter.setBrush(fg);

    // Make sure the QR code fits in the canvas with some padding
    const auto qrSize = qr->width;
    const auto canvasWidth = canvasSize.width();
    const auto canvasHeight = canvasSize.height();
    const int scale = std::max(1, std::min(canvasWidth, canvasHeight) / (qrSize + 8));

    // Find an offset to center it in the canvas
    const auto offsetX = (canvasWidth - qrSize * scale) / 2;
    const auto offsetY = (canvasHeight - qrSize * scale) / 2;

    for (int y = 0; y < qrSize; y++) {
        for (int x = 0; x < qrSize; x++) {
            auto shouldFillIn = qr->data[y * qrSize + x] & 1;
            if (shouldFillIn) {
                QRectF r(offsetX + x * scale, offsetY + y * scale, scale, scale);
                painter.drawRects(&r, 1);
            }
        }
    }
}

void MSALoginDialog::authorizeWithBrowserWithExtra(QString url, QString code, int expiresIn)
{
    ui->stackedWidget->setCurrentIndex(1);

    const auto displayUrl = url;
    if (url == "https://www.microsoft.com/link" && !code.isEmpty()) {
        url += QString("?otc=%1").arg(code);
    }
    const auto linkString = QString("<a href=\"%1\">%2</a>").arg(url, displayUrl);
    ui->code->setText(code);

    const qreal scale = devicePixelRatioF();
    const QSize size = ui->qr->size() * scale;
    QPixmap pixmap(size);
    pixmap.fill(Qt::white);

    {
        QPainter painter(&pixmap);
        paintQR(painter, size, url, Qt::black);
    }
    pixmap.setDevicePixelRatio(scale);

    // Set the generated pixmap to the label
    ui->qr->setPixmap(pixmap);

    ui->copyCode->setEnabled(!code.isEmpty());
    auto message = tr("Open %1 or scan the QR code. Enter the code if prompted.").arg(linkString);
    if (expiresIn > 0) {
        const auto limit = QLocale().toString(QTime(0, 0).addSecs(expiresIn), QStringLiteral("mm:ss"));
        message += QStringLiteral("<br>") + tr("Code valid for %1 from issue.").arg(limit);
        m_codeExpiry.start(std::chrono::seconds(expiresIn));
    }
    ui->qrMessage->setText(message);
}

void MSALoginDialog::onDeviceFlowStatus(QString status)
{
    ui->stackedWidget->setCurrentIndex(0);
    ui->status->setText(status);
}

void MSALoginDialog::onAuthFlowStatus(QString status)
{
    ui->stackedWidget2->setCurrentIndex(0);
    ui->status2->setText(status);
}

// Public interface
MinecraftAccountPtr MSALoginDialog::newAccount(QWidget* parent)
{
    MSALoginDialog dlg(parent);
    if (dlg.exec() == QDialog::Accepted) {
        return dlg.m_account;
    }
    return nullptr;
}
