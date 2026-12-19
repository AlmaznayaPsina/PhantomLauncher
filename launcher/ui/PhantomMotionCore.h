// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#pragma once

#include <QProgressBar>
#include <QVariantAnimation>

namespace PhantomMotion {

enum Mode { Off, Fast, Standard };
inline constexpr int progress = 175;
inline constexpr int reveal = 180;

Mode mode();
void setMode(Mode mode);
int duration(int milliseconds);

class Tween final : public QVariantAnimation {
    Q_OBJECT

   public:
    explicit Tween(QWidget* target);
    void run(const QVariant& from, const QVariant& to, int milliseconds, bool repeat = false, QEasingCurve::Type easing = QEasingCurve::OutCubic);
    void settle();

   signals:
    void modeChanged();

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    QWidget* m_target;
};

class ProgressBar final : public QProgressBar {
    Q_OBJECT

   public:
    explicit ProgressBar(QWidget* parent = nullptr);
    void setAmount(qint64 current, qint64 total);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

   private:
    void startBusy();
    Tween* m_motion;
    int m_displayed = -1;
};

void fadeWindow(QWidget* window, int milliseconds);

}  // namespace PhantomMotion
