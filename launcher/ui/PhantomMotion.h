// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#pragma once

#include "PhantomMotionCore.h"

#include <QImage>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyleOption>
#include <QToolButton>
#include <functional>
#include <type_traits>
#include <utility>

class QPainter;
class SettingsObject;

namespace PhantomMotion {

inline constexpr int press = 110;
inline constexpr int hover = 140;
inline constexpr int popup = 180;
inline constexpr int page = 235;
inline constexpr int selection = 170;
inline constexpr int notification = 200;

Mode storedMode(SettingsObject* settings);

class ButtonMotion final {
   public:
    explicit ButtonMotion(QWidget* button);
    ~ButtonMotion();
    bool paint(QStyle::State flags, const QString& text, const std::function<void(QPainter&, QStyle::State)>& draw);

   private:
    QImage frame() const;
    QWidget* m_button;
    Tween* m_motion;
    QImage m_from;
    QImage m_to;
    QSize m_size;
    QString m_text;
    QStyle::State m_flags;
    qreal m_amount = 1;
};

template<class Base, class Option, auto Control>
class ButtonWidget : public Base {
   public:
    template<class... Args>
    explicit ButtonWidget(Args&&... args) : Base(std::forward<Args>(args)...), m_motion(this) {}

   protected:
    void paintEvent(QPaintEvent* event) override
    {
        Option option;
        this->initStyleOption(&option);
        if (!m_motion.paint(option.state, option.text, [&](QPainter& painter, QStyle::State flags) {
            option.state = flags;
            if constexpr (std::is_same_v<Base, QPushButton>)
                this->style()->drawControl(Control, &option, &painter, this);
            else
                this->style()->drawComplexControl(Control, &option, &painter, this);
        }))
            Base::paintEvent(event);
    }

   private:
    ButtonMotion m_motion;
};

using Button = ButtonWidget<QPushButton, QStyleOptionButton, QStyle::CE_PushButton>;
using ToolButton = ButtonWidget<QToolButton, QStyleOptionToolButton, QStyle::CC_ToolButton>;

class Stack final : public QStackedWidget {
   public:
    explicit Stack(QWidget* parent = nullptr);
    void showPage(QWidget* widget, const std::function<void()>& prepare = {});

   protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    void finishTransition();
    QWidget* m_veil;
    Tween* m_transition;
    QPointer<QWidget> m_incoming;
};

class Notice final : public QLabel {
   public:
    explicit Notice(QWidget* parent = nullptr);
    void showMessage(const QString& message);

   private:
    Tween* m_motion;
};

class Disclosure final : public QWidget {
    Q_OBJECT

   public:
    explicit Disclosure(QWidget* content);
    void setExpanded(bool expanded);
    QSize sizeHint() const override;
    int heightForWidth(int width) const override;

   protected:
    void resizeEvent(QResizeEvent* event) override;

   private:
    int contentHeight(int width) const;
    void updateHeight();
    QWidget* m_content;
    Tween* m_motion;
    qreal m_fraction = 0;
};
QWidget* skeleton(int count, int height, QWidget* parent = nullptr);

}  // namespace PhantomMotion
