// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#include "PhantomSkinApply.h"

#include <QHBoxLayout>

#include "PhantomVisuals.h"

PhantomSkinApply::PhantomSkinApply(QWidget* parent) : QWidget(parent)
{
    const bool ru = PhantomVisuals::russian();
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(PhantomVisuals::spacing);
    m_status = PhantomVisuals::label({}, "phantomMuted");
    m_apply = new QPushButton(ru ? "Применить" : "Apply");
    m_apply->setObjectName("phantomPrimary");
    row->addWidget(m_status, 1);
    row->addWidget(m_apply);
    bindAccount();
    updateControls();
}

void PhantomSkinApply::setSkin(const QByteArray& png, bool slim)
{
    if (m_png != png || m_slim != slim)
        m_result.clear();
    m_png = png;
    m_slim = slim;
    updateControls();
}

void PhantomSkinApply::updateControls()
{
    const bool ru = PhantomVisuals::russian();
    m_apply->setEnabled(m_allowed && !m_png.isEmpty() && !m_request);
    if (m_request)
        m_status->setText(ru ? "Отправка скина…" : "Uploading skin…");
    else if (!m_result.isEmpty())
        m_status->setText(m_result);
    else if (!m_hint.isEmpty())
        m_status->setText(m_hint);
    else
        m_status->setText(ru ? "Для применения войдите в Microsoft." : "Sign in with Microsoft to apply.");
}
