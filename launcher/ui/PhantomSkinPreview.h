// SPDX-License-Identifier: GPL-3.0-only
// Phantom Launcher, 2026-12-13.
#pragma once

#include <QImage>
#include <QWidget>

class PhantomSkinPreview final : public QWidget {
   public:
    explicit PhantomSkinPreview(QWidget* parent = nullptr);
    void setSkin(const QImage& skin, bool slim);
    void resetView();

   protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

   private:
    QImage m_texture;
    QImage m_shaded;
    bool m_slim = false;
    QPointF m_lastPosition;
    float m_yaw = 0;
    float m_pitch = 0;
};
