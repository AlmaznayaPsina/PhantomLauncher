// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomMotion.h"

#include <QColor>
#include <QEvent>
#include <QGuiApplication>
#include <QGraphicsOpacityEffect>
#include <QLayout>
#include <QSignalBlocker>
#include <QPainter>
#include <QResizeEvent>
#include <QStyleOptionProgressBar>
#include <QStylePainter>
#include <QVBoxLayout>
#include <cmath>
#include <numbers>

#include "PhantomVisuals.h"
#include "settings/SettingsObject.h"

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

class Veil final : public QWidget {
   public:
    explicit Veil(QWidget* parent) : QWidget(parent)
    {
        setObjectName("phantomPageVeil");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

    qreal opacity = 0;

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QColor color(PhantomVisuals::tone(PhantomVisuals::canvas));
        color.setAlphaF(opacity);
        QPainter(this).fillRect(rect(), color);
    }
};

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

Mode storedMode(SettingsObject* settings)
{
    const auto saved = settings->get("PhantomMotion").toInt();
    if (saved >= Off && saved <= Standard)
        return static_cast<Mode>(saved);
    return settings->get("PhantomAnimations").toBool() ? Standard : Off;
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

void Tween::run(const QVariant& from, const QVariant& to, int milliseconds, bool repeat)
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
        setEasingCurve(repeat ? QEasingCurve::Linear : QEasingCurve::OutCubic);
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

ButtonMotion::ButtonMotion(QWidget* button) : m_button(button), m_motion(new Tween(button))
{
    QObject::connect(m_motion, &QVariantAnimation::valueChanged, button, [this](const QVariant& value) {
        m_amount = value.toReal();
        m_button->update();
    });
    QObject::connect(m_motion, &QVariantAnimation::finished, button, [this] {
        m_from = {};
        m_to = {};
    });
}

ButtonMotion::~ButtonMotion()
{
    delete m_motion;
}

QImage ButtonMotion::frame() const
{
    QImage result(m_from.size(), QImage::Format_ARGB32_Premultiplied);
    result.setDevicePixelRatio(m_from.devicePixelRatio());
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setOpacity(1.0 - m_amount);
    painter.drawImage(QPoint(), m_from);
    painter.setCompositionMode(QPainter::CompositionMode_Plus);
    painter.setOpacity(m_amount);
    painter.drawImage(QPoint(), m_to);
    painter.end();
    return result;
}

bool ButtonMotion::paint(QStyle::State flags, const QString& text, const std::function<void(QPainter&, QStyle::State)>& draw)
{
    const auto mask = QStyle::State_MouseOver | QStyle::State_Sunken | QStyle::State_On | QStyle::State_Raised;
    const auto changed = flags ^ m_flags;
    const auto previous = std::exchange(m_flags, flags);
    const auto size = m_button->size();
    if (m_size != size || m_text != text || (changed & ~mask) || !duration(hover) || !m_button->isVisible()) {
        m_size = size;
        m_text = text;
        m_motion->settle();
        return false;
    }
    if (changed & mask) {
        const auto scale = m_button->devicePixelRatioF();
        const auto capture = [&](QStyle::State appearance) {
            QImage image((QSizeF(size) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(scale);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            draw(painter, appearance);
            painter.end();
            return image;
        };
        m_from = m_from.isNull() ? capture(previous) : frame();
        m_to = capture(flags);
        const int time = changed.testFlag(QStyle::State_On) ? page
                       : changed.testFlag(QStyle::State_Sunken) ? press : hover;
        m_motion->run(0.0, 1.0, time);
    }
    if (m_from.isNull())
        return false;
    QPainter(m_button).drawImage(QPoint(), frame());
    return true;
}

Stack::Stack(QWidget* parent) : QStackedWidget(parent), m_veil(new Veil(this)), m_transition(new Tween(this))
{
    connect(m_transition, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        static_cast<Veil*>(m_veil)->opacity = value.toReal();
        m_veil->update();
    });
    connect(m_transition, &QVariantAnimation::finished, m_veil, &QWidget::hide);
}

void Stack::showPage(QWidget* widget, bool contentChanged)
{
    if (!contentChanged && widget == currentWidget())
        return;
    m_transition->settle();
    for (auto* parent = parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto* stack = dynamic_cast<Stack*>(parent)) {
            stack->m_transition->settle();
            break;
        }
    }
    widget->ensurePolished();
    setCurrentWidget(widget);
    if (auto* content = widget->layout())
        content->activate();
    if (!isVisible() || !duration(page))
        return;
    m_veil->setGeometry(contentsRect());
    m_veil->raise();
    m_veil->show();
    m_transition->run(0.32, 0.0, page);
}

void Stack::resizeEvent(QResizeEvent* event)
{
    m_transition->settle();
    QStackedWidget::resizeEvent(event);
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

Notice::Notice(QWidget* parent) : QLabel(parent), m_motion(new Tween(this))
{
    setObjectName("phantomMuted");
    setWordWrap(true);
    setTextFormat(Qt::PlainText);
    auto* opacity = new QGraphicsOpacityEffect(this);
    opacity->setOpacity(0);
    setGraphicsEffect(opacity);
    connect(m_motion, &QVariantAnimation::valueChanged, opacity, [opacity](const QVariant& value) {
        opacity->setOpacity(value.toReal());
    });
    connect(m_motion, &QVariantAnimation::finished, this, [this] {
        if (m_motion->endValue().toReal() == 0)
            hide();
    });
    hide();
}

void Notice::showMessage(const QString& message)
{
    if (message.isEmpty() && isHidden())
        return;
    if (!message.isEmpty()) {
        setText(message);
        show();
    }
    const auto opacity = static_cast<QGraphicsOpacityEffect*>(graphicsEffect())->opacity();
    m_motion->run(opacity, message.isEmpty() ? 0.0 : 1.0, notification);
}

void fadeWindow(QWidget* window, int milliseconds)
{
    const auto platform = QGuiApplication::platformName();
    // Windows and Cocoa provide window opacity without affecting popup geometry.
    if (platform == QStringLiteral("windows") || platform == QStringLiteral("cocoa"))
        new WindowFade(window, milliseconds);
}

Disclosure::Disclosure(QWidget* content) : m_content(content), m_motion(new Tween(this))
{
    content->setParent(this);
    content->show();
    auto policy = sizePolicy();
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_fraction = value.toReal();
        setMaximumHeight(qRound(m_fraction * heightForWidth(width())));
    });
    connect(m_motion, &QVariantAnimation::finished, this, [this] {
        setVisible(m_fraction > 0);
        setMaximumHeight(QWIDGETSIZE_MAX);
    });
    hide();
}

QSize Disclosure::sizeHint() const
{
    return m_content->sizeHint();
}

int Disclosure::heightForWidth(int width) const
{
    auto* layout = m_content->layout();
    return layout && layout->hasHeightForWidth() ? layout->totalHeightForWidth(width) : sizeHint().height();
}

void Disclosure::setExpanded(bool expanded)
{
    if (isHidden() && !expanded)
        return;
    if (expanded && isHidden()) {
        m_fraction = 0;
        setMaximumHeight(0);
        show();
    }
    m_motion->run(m_fraction, expanded ? 1.0 : 0.0, reveal);
}

void Disclosure::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_content->setGeometry(0, 0, width(), heightForWidth(width()));
    if (event->oldSize().width() != width() && m_motion->state() == QAbstractAnimation::Running)
        setMaximumHeight(qRound(m_fraction * heightForWidth(width())));
}

QWidget* skeleton(int count, int height, QWidget* parent)
{
    auto* placeholder = new QWidget(parent);
    placeholder->setObjectName("phantomCatalogPlaceholder");
    placeholder->setFocusPolicy(Qt::NoFocus);
    auto* rows = new QVBoxLayout(placeholder);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(PhantomVisuals::spacing);
    rows->setAlignment(Qt::AlignTop);
    for (int i = 0; i < count; ++i) {
        auto* row = new QWidget;
        row->setObjectName("phantomSkeletonCard");
        row->setFixedHeight(height);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(12, 12, 12, 12);
        line->setSpacing(12);
        auto* icon = new QWidget;
        icon->setObjectName("phantomSkeletonBlock");
        icon->setFixedSize(44, 44);
        line->addWidget(icon);
        auto* copy = new QVBoxLayout;
        copy->setAlignment(Qt::AlignVCenter);
        for (int width : { 180, 118 }) {
            auto* bar = new QWidget;
            bar->setObjectName("phantomSkeletonBlock");
            bar->setMaximumWidth(width);
            bar->setFixedHeight(8);
            copy->addWidget(bar);
        }
        line->addLayout(copy, 1);
        rows->addWidget(row);
    }
    placeholder->setStyleSheet(QStringLiteral(
        "QWidget#phantomSkeletonCard { background: %1; border-radius: 9px; } "
        "QWidget#phantomSkeletonBlock { background: %2; border-radius: 4px; }")
        .arg(PhantomVisuals::tone(PhantomVisuals::surface), PhantomVisuals::tone("#30303A")));
    return placeholder;
}
}  // namespace PhantomMotion
