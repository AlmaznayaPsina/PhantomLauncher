// SPDX-License-Identifier: GPL-3.0-only
// Geometry and UV layout adapted from Prism Launcher's Scene and BoxGeometry.
// Copyright (c) 2024 Trial97 <alexandru.tripon97@gmail.com>
// Modified by Phantom Launcher on 2026-12-13.
#include "PhantomSkinPreview.h"

#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

#include "minecraft/skins/SkinTexture.h"

namespace {
struct Part {
    QVector3D center;
    int width, height, depth;
    QPoint base, overlay;
    float padding;
};

// A QWidget can be captured with grab() and works without an OpenGL context.
// In orthographic projection a textured plane maps exactly to a Qt affine transform.
void drawBox(QPainter& painter, const QMatrix4x4& view, const Part& part, QPoint uv, float padding, bool rear,
             const QImage& texture, const QImage& shaded)
{
    const int u = uv.x(), v = uv.y();
    const int w = part.width, h = part.height, d = part.depth;
    const QVector3D x(w + padding, 0, 0), y(0, h + padding, 0), z(0, 0, d + padding);
    auto face = [&](QVector3D outward, QVector3D right, QVector3D down, QRect source) {
        const auto normal = view.mapVector(outward);
        if (rear ? normal.z() >= -0.001f : normal.z() <= 0.001f)
            return;

        const auto origin = view.map(part.center + (outward - right - down) * 0.5f);
        const auto dx = view.mapVector(right) / source.width();
        const auto dy = view.mapVector(down) / source.height();
        painter.save();
        painter.setWorldTransform(QTransform(dx.x(), dx.y(), dy.x(), dy.y(), origin.x(), origin.y()), true);
        painter.drawImage(QRect(QPoint(), source.size()), normal.normalized().z() < 0.55f ? shaded : texture, source);
        painter.restore();
    };

    face(z, x, -y, { u + d, v + d, w, h });
    face(-z, -x, -y, { u + w + 2 * d, v + d, w, h });
    face(-x, z, -y, { u, v + d, d, h });
    face(x, -z, -y, { u + w + d, v + d, d, h });
    face(y, x, z, { u + d, v, w, d });
    face(-y, x, z, { u + w + d, v, w, d });
}
}  // namespace

PhantomSkinPreview::PhantomSkinPreview(QWidget* parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    resetView();
}

void PhantomSkinPreview::setSkin(const QImage& skin, bool slim)
{
    m_slim = slim;
    m_texture = SkinTexture::normalize(skin);
    if (m_texture.size() != QSize(64, 64))
        m_texture = {};
    m_shaded = m_texture;
    if (!m_texture.isNull()) {
        QPainter painter(&m_shaded);
        painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        painter.fillRect(m_shaded.rect(), QColor(0, 0, 0, 45));
    }
    setCursor(m_texture.isNull() ? Qt::ArrowCursor : Qt::OpenHandCursor);
    update();
}

void PhantomSkinPreview::resetView()
{
    m_yaw = -23;
    m_pitch = 10;
    update();
}

void PhantomSkinPreview::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || m_texture.isNull())
        return QWidget::mousePressEvent(event);
    m_lastPosition = event->position();
    setCursor(Qt::ClosedHandCursor);
}

void PhantomSkinPreview::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_texture.isNull())
        return;
    const auto delta = event->position() - m_lastPosition;
    m_lastPosition = event->position();
    m_yaw = std::fmod(m_yaw + float(delta.x()) * 0.75f, 360.f);
    m_pitch = std::clamp(m_pitch + float(delta.y()) * 0.5f, -80.f, 80.f);
    update();
}

void PhantomSkinPreview::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !m_texture.isNull())
        setCursor(Qt::OpenHandCursor);
}

void PhantomSkinPreview::paintEvent(QPaintEvent*)
{
    if (m_texture.isNull())
        return;
    QPainter painter(this);
    painter.translate(width() / 2., height() / 2.);
    const qreal scale = qMin(width() / 20., height() / 36.);
    painter.scale(scale, -scale);
    QMatrix4x4 view;
    view.rotate(m_pitch, 1, 0, 0);
    view.rotate(m_yaw, 0, 1, 0);

    const int arm = m_slim ? 3 : 4;
    const float shoulder = 4 + arm * 0.5f;
    Part parts[] = {
        { { 0, 12, 0 }, 8, 8, 8, { 0, 0 }, { 32, 0 }, 1 },
        { { 0, 2, 0 }, 8, 12, 4, { 16, 16 }, { 16, 32 }, .5f },
        { { -shoulder, 2, 0 }, arm, 12, 4, { 40, 16 }, { 40, 32 }, .5f },
        { { shoulder, 2, 0 }, arm, 12, 4, { 32, 48 }, { 48, 48 }, .5f },
        { { -2, -10, 0 }, 4, 12, 4, { 0, 16 }, { 0, 32 }, .5f },
        { { 2, -10, 0 }, 4, 12, 4, { 16, 48 }, { 0, 48 }, .5f },
    };
    // Stack rows far-to-near, then sort parts within each row by camera depth.
    std::sort(std::begin(parts), std::end(parts), [&](const Part& a, const Part& b) {
        if (a.center.y() != b.center.y())
            return m_pitch >= 0 ? a.center.y() < b.center.y() : a.center.y() > b.center.y();
        return view.map(a.center).z() < view.map(b.center).z();
    });

    for (const auto& part : parts) {
        drawBox(painter, view, part, part.overlay, part.padding, true, m_texture, m_shaded);
        drawBox(painter, view, part, part.base, 0, false, m_texture, m_shaded);
        drawBox(painter, view, part, part.overlay, part.padding, false, m_texture, m_shaded);
    }
}
