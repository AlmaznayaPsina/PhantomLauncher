// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QImage>
#include <QLabel>
#include <QPointF>
#include <QWidget>

namespace PhantomVisuals {

inline constexpr int spacing = 12;
inline constexpr int gutter = 20;
inline constexpr int radius = 8;

QLabel* label(const QString& text, const QString& name = {});
QString styleSheet();

class Banner final : public QWidget {
   public:
    using QWidget::QWidget;
    void setSource(const QString& folder, const QString& name, bool compact = false);
    static QString imagePath(const QString& folder, const QString& name);
    static QRectF sourceRect(const QSize& image, const QSize& target, QPointF focus);

   protected:
    void paintEvent(QPaintEvent*) override;

   private:
    QString m_path;
    QImage m_image;
    QPointF m_focus{ 0.5, 0.5 };
};

}  // namespace PhantomVisuals
