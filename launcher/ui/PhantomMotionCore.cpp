// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomMotionCore.h"

#include <QEvent>
#include <QGuiApplication>
#include <QSignalBlocker>
#include <QStyleOptionProgressBar>
#include <QStylePainter>
#include <cmath>
#include <numbers>

namespace PhantomMotion {
namespace {
struct State {
    Mode mode = Standard;
    // A single signal source for active transitions, with widget-owned lifetimes.
    QObject lifetime;
};

State& motionSettings()
{
    static State settings;
    return settings;
}

class WindowFade final : public QObject {
   public:
    WindowFade(QWidget* window, int milliseconds) : QObject(window), m_window(window), m_duration(milliseconds), m_motion(new Tween(window))
    {
        connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            m_window->setWindowOpacity(value.toReal());
        });
        m_window->installEventFilter(this);
    }

   protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Show && duration(m_duration) > 0) {
            m_window->setWindowOpacity(0.35);
            m_motion->run(0.35, 1.0, m_duration);
        }
        return false;
    }

   private:
    QWidget* m_window;
    int m_duration;
    Tween* m_motion;
};
}  // namespace

Mode mode()
{
    return motionSettings().mode;
}

void setMode(Mode mode)
{
    if (motionSettings().mode == mode)
        return;
    motionSettings().mode = mode;
    // Deliver synchronously, including when a modal window owns the event loop.
    motionSettings().lifetime.setProperty("mode", static_cast<int>(mode));
}

int duration(int milliseconds)
{
    switch (mode()) {
        case Off: return 0;
        case Fast: return qRound(milliseconds * 0.6);
        case Standard: return milliseconds;
    }
    return milliseconds;
}

Tween::Tween(QWidget* target) : QVariantAnimation(target), m_target(target)
{
    setEasingCurve(QEasingCurve::OutCubic);
    motionSettings().lifetime.installEventFilter(this);
    target->installEventFilter(this);
}

void Tween::run(const QVariant& from, const QVariant& to, int milliseconds, bool repeat, QEasingCurve::Type easing)
{
    stop();
    const int time = PhantomMotion::duration(milliseconds);
    if (time == 0 || !m_target->isVisible() || from == to) {
        {
            const QSignalBlocker blocker(this);
            setDuration(0);
            setStartValue(to);
            setEndValue(to);
        }
        emit valueChanged(to);
        emit finished();
        return;
    }
    {
        const QSignalBlocker blocker(this);
        setLoopCount(repeat ? -1 : 1);
        setEasingCurve(repeat ? QEasingCurve::Linear : easing);
        setDuration(time);
        setStartValue(from);
        setEndValue(to);
        setCurrentTime(0);
    }
    emit valueChanged(from);
    start();
}

void Tween::settle()
{
    if (state() != Running)
        return;
    const auto end = endValue();
    stop();
    emit valueChanged(end);
    emit finished();
}

bool Tween::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_target && event->type() == QEvent::Hide) {
        settle();
    } else if (watched != m_target && event->type() == QEvent::DynamicPropertyChange) {
        settle();
        emit modeChanged();
    }
    return false;
}

ProgressBar::ProgressBar(QWidget* parent) : QProgressBar(parent), m_motion(new Tween(this))
{
    connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_displayed = value.toInt();
        update();
    });
    connect(m_motion, &Tween::modeChanged, this, &ProgressBar::startBusy);
}

void ProgressBar::setAmount(qint64 current, qint64 total)
{
    constexpr int extent = 10000;
    const bool busy = total <= 0;
    const int value = busy ? 0 : static_cast<int>(extent * qBound(0.0, static_cast<double>(current) / total, 1.0));
    const bool wasBusy = maximum() == 0;
    if (busy == wasBusy && value == this->value())
        return;
    if (busy) {
        setRange(0, 0);
        setValue(0);
        startBusy();
        return;
    }
    const bool reset = wasBusy || value < this->value() || m_displayed < 0;
    setRange(0, extent);
    setValue(value);
    m_motion->run(reset ? value : m_displayed, value, progress);
}

void ProgressBar::showEvent(QShowEvent* event)
{
    QProgressBar::showEvent(event);
    startBusy();
}

void ProgressBar::startBusy()
{
    if (maximum() == 0)
        m_motion->run(0, 1000, 1800, true);
}

void ProgressBar::paintEvent(QPaintEvent*)
{
    QStyleOptionProgressBar option;
    initStyleOption(&option);
    QStylePainter painter(this);
    if (option.maximum == 0) {
        painter.drawControl(QStyle::CE_ProgressBarGroove, option);
        const auto track = style()->subElementRect(QStyle::SE_ProgressBarContents, &option, this);
        const int length = track.width() / 4;
        const double phase = duration(progress) ? (1 - std::cos(2 * std::numbers::pi * m_displayed / 1000.0)) / 2 : 0.5;
        const int x = track.x() + qRound((track.width() - length) * phase);
        painter.fillRect(QRect(x, track.y(), length, track.height()), palette().highlight());
        return;
    }
    if (m_displayed >= 0)
        option.progress = m_displayed;
    painter.drawControl(QStyle::CE_ProgressBar, option);
}

void fadeWindow(QWidget* window, int milliseconds)
{
    const auto platform = QGuiApplication::platformName();
    // Windows and Cocoa provide window opacity without affecting popup geometry.
    if (platform == QStringLiteral("windows") || platform == QStringLiteral("cocoa"))
        new WindowFade(window, milliseconds);
}

}  // namespace PhantomMotion
