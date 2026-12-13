// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "PhantomSkinApply.h"

#include <QTemporaryFile>
#include <memory>

#include "Application.h"
#include "PhantomVisuals.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/skins/SkinRequests.h"

void PhantomSkinApply::bindAccount()
{
    auto* app = APPLICATION_DYN;
    if (!app || !app->accounts())
        return;

    auto* accounts = app->accounts();
    connect(accounts, &AccountList::defaultAccountChanged, this, &PhantomSkinApply::updateAccount);
    connect(accounts, &AccountList::listChanged, this, &PhantomSkinApply::updateAccount);
    connect(accounts, &AccountList::listActivityChanged, this, &PhantomSkinApply::updateAccount);
    connect(m_apply, &QPushButton::clicked, this, &PhantomSkinApply::upload);
    updateAccount();
}

void PhantomSkinApply::updateAccount()
{
    const auto account = APPLICATION->accounts()->defaultAccount();
    const auto id = account ? account->internalId() : QString();
    if (id != m_accountId)
        m_result.clear();
    m_accountId = id;
    m_allowed = false;
    const bool ru = PhantomVisuals::russian();
    if (!account) {
        m_hint.clear();
    } else if (account->accountType() != AccountType::MSA) {
        m_hint = ru ? "Локальный профиль поддерживает только просмотр." : "Local profiles support preview only.";
    } else if (account->isActive()) {
        m_hint = ru ? "Проверка профиля…" : "Checking profile…";
    } else if (account->accountState() != AccountState::Online || account->accessToken().isEmpty()) {
        m_hint = ru ? "Обновите вход в Microsoft." : "Sign in to Microsoft again.";
    } else if (!account->hasProfile() || !account->ownsMinecraft()) {
        m_hint = ru ? "Нужен профиль Minecraft Java." : "A Minecraft Java profile is required.";
    } else {
        m_allowed = true;
        m_hint = QString(ru ? "Профиль Minecraft · %1" : "Minecraft profile · %1").arg(account->profileName());
    }
    updateControls();
}

void PhantomSkinApply::upload()
{
    updateAccount();
    if (!m_allowed || m_request || m_png.isEmpty())
        return;

    // Prism opens the file when constructing its multipart request. Keep a snapshot
    // owned by the request so editing or deleting the local skin cannot change it.
    auto snapshot = std::make_unique<QTemporaryFile>();
    if (!snapshot->open() || snapshot->write(m_png) != m_png.size() || !snapshot->flush()) {
        m_result = PhantomVisuals::russian() ? "Ошибка записи временного файла." : "Could not write temporary file.";
        updateControls();
        return;
    }
    snapshot->close();

    const auto account = APPLICATION->accounts()->defaultAccount();
    auto request = makeSkinUploadRequest(account->accessToken(), snapshot->fileName(), m_slim ? "SLIM" : "CLASSIC");
    snapshot.release()->setParent(request.get());
    m_request = request;
    m_result.clear();
    updateControls();

    connect(request.get(), &Task::finished, this, [this, account, png = m_png, slim = m_slim] {
        const auto code = m_request->replyStatusCode();
        const bool accepted = m_request->wasSuccessful() && code >= 200 && code < 300;
        m_request.clear();
        if (account == APPLICATION->accounts()->defaultAccount() && png == m_png && slim == m_slim) {
            const bool ru = PhantomVisuals::russian();
            if (accepted)
                m_result = QString(ru ? "Скин применён · %1" : "Skin applied · %1").arg(account->profileName());
            else if (code == 401 || code == 403)
                m_result = ru ? "Проверьте вход в Microsoft." : "Check your Microsoft sign-in.";
            else
                m_result = ru ? "Minecraft не подтвердил смену скина." : "Minecraft did not confirm the change.";
        }
        updateControls();
        if (accepted && !account->isInUse() && !account->isActive())
            APPLICATION->accounts()->requestRefresh(account->internalId());
    });
    request->start();
}
