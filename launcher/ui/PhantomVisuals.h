// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#pragma once

#include <QColor>
#include <QComboBox>
#include <QIcon>
#include <QImage>
#include <QLayout>
#include <QPushButton>
#include <QLabel>
#include <QPointF>
#include <QWidget>

class QMenu;
class QPainter;

namespace PhantomMotion { class Tween; }

namespace PhantomVisuals {

inline constexpr int spacing = 12;
inline constexpr int gutter = 20;
inline constexpr int radius = 10;
inline constexpr int controlHeight = 38;
inline constexpr int resultPadding = 12;
inline constexpr int resultGap = 8;
inline constexpr int resultButtonHeight = 34;
inline constexpr auto canvas = "#101014";
inline constexpr auto surface = "#1B1B23";
inline constexpr auto accent = "#9855ED";
inline constexpr auto primary = "#8544D0";
inline constexpr auto textColor = "#E0E0E8";
inline constexpr auto muted = "#A5A5B6";
inline constexpr auto focusColor = "#AD91CD";

enum class Icon { Library, Skin, Download, Appearance, Settings, Profile, Menu, Fullscreen, Chevron, Check, Item };

QIcon icon(Icon shape);
void initializePopupEffects();
void prepareMenu(QMenu* menu);
class Popup;

class ComboBox final : public QComboBox {
   public:
    explicit ComboBox(QWidget* parent = nullptr);
    void showPopup() override;

   private:
    Popup* m_popup;
};
bool russian();
QString cancelButtonText(const QString& text);
bool confirm(QWidget* parent, const QString& heading, const QString& message, const QString& acceptLabel, bool showCancel = true);

class Chip final : public QPushButton {
   public:
    explicit Chip(const QString& caption, QWidget* parent = nullptr);
    ~Chip() override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

   protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

   private:
    PhantomMotion::Tween* m_motion;
    QColor m_fill;
    int m_appearance = 0;
};

class ChipLayout final : public QLayout {
   public:
    ChipLayout();
    ~ChipLayout() override;
    void addItem(QLayoutItem* item) override;
    int count() const override { return static_cast<int>(m_items.size()); }
    QLayoutItem* itemAt(int index) const override;
    QLayoutItem* takeAt(int index) override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    void setGeometry(const QRect& rect) override;

   private:
    int layoutItems(const QRect& rect, bool apply) const;
    QList<QLayoutItem*> m_items;
};

QLabel* label(const QString& text, const QString& name = {});
bool isLight();
QString tone(const char* dark, bool light = isLight());
QString styleSheet(bool light = isLight());

class Banner final : public QWidget {
   public:
    using QWidget::QWidget;
    void setSource(const QString& folder, const QString& name, bool compact = false, bool fullScreen = false);
    static QString imagePath(const QString& folder, const QString& name);
    static QString bannerPath(const QString& folder, const QString& name, bool compact, bool fullScreen);
    static QRectF sourceRect(const QSize& image, const QSize& target, QPointF focus);

   protected:
    void paintEvent(QPaintEvent*) override;

   private:
    QString m_source;
    QString m_path;
    quint64 m_request = 0;
    QImage m_image;
    QPointF m_focus{ 0.5, 0.5 };
};

}  // namespace PhantomVisuals
