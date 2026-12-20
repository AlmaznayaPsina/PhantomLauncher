// Modified by Phantom Launcher on 2026-12-20.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-19.
#include "PhantomMotion.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QLayout>
#include <QPainter>
#include <QResizeEvent>
#include <QVBoxLayout>

#include "PhantomVisuals.h"
#include "settings/SettingsObject.h"

namespace PhantomMotion {
namespace {
QPixmap pageFrame(QWidget* widget)
{
    const auto ratio = widget->devicePixelRatioF();
    QPixmap pixels(widget->size() * ratio);
    if (pixels.isNull())
        return {};
    pixels.setDevicePixelRatio(ratio);
    pixels.fill(QColor(PhantomVisuals::tone(PhantomVisuals::canvas)));
    // QWidget::grab forces a palette window background, even for an
    // unstyled page that normally shows the dark stack underneath it.
    widget->render(&pixels, QPoint(), QRegion(), QWidget::DrawChildren);
    return pixels;
}

class Veil final : public QWidget {
   public:
    explicit Veil(QWidget* parent) : QWidget(parent)
    {
        setObjectName("phantomPageVeil");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

    QPixmap outgoing;
    QPixmap incoming;
    qreal progress = 0;

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        if (outgoing.deviceIndependentSize().toSize() != size())
            painter.fillRect(rect(), QColor(PhantomVisuals::tone(PhantomVisuals::canvas)));
        painter.drawPixmap(QPoint(), outgoing);
        painter.setOpacity(progress);
        painter.drawPixmap(QPoint(), incoming);
    }
};
}  // namespace

Mode storedMode(SettingsObject* settings)
{
    const auto saved = settings->get("PhantomMotion").toInt();
    if (saved >= Off && saved <= Standard)
        return static_cast<Mode>(saved);
    return settings->get("PhantomAnimations").toBool() ? Standard : Off;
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
    if (m_size != size || m_text != text || changed.testFlag(QStyle::State_Enabled) || !duration(hover) || !m_button->isVisible()) {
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
        const int time = changed.testFlag(QStyle::State_On) ? selection
                       : changed.testFlag(QStyle::State_Sunken) ? press : hover;
        m_motion->run(0.0, 1.0, time, false, QEasingCurve::OutQuad);
    }
    if (m_from.isNull())
        return false;
    QPainter(m_button).drawImage(QPoint(), frame());
    return true;
}

Stack::Stack(QWidget* parent) : QStackedWidget(parent), m_veil(new Veil(this)), m_transition(new Tween(this))
{
    connect(m_transition, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        static_cast<Veil*>(m_veil)->progress = value.toReal();
        m_veil->update();
    });
    connect(m_transition, &QVariantAnimation::finished, this, &Stack::finishTransition);
}

void Stack::showPage(QWidget* widget, const std::function<void()>& prepare)
{
    if (!prepare && widget == currentWidget())
        return;

    auto* overlay = static_cast<Veil*>(m_veil);
    QPixmap outgoing;
    if (isVisible() && duration(page) && currentWidget()) {
        // A rapid switch starts from the frame already being displayed.
        outgoing = pageFrame(overlay->isVisible() ? overlay : currentWidget());
    }
    m_transition->settle();
    for (auto* parent = parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto* stack = dynamic_cast<Stack*>(parent)) {
            stack->m_transition->settle();
            break;
        }
    }

    widget->ensurePolished();
    setCurrentWidget(widget);
    if (prepare)
        prepare();
    if (auto* content = widget->layout())
        content->activate();
    if (outgoing.isNull())
        return;

    // Blend two fixed frames while the new page keeps its final layout and focus.
    overlay->incoming = pageFrame(widget);
    if (overlay->incoming.isNull())
        return;
    overlay->outgoing = std::move(outgoing);
    overlay->setGeometry(widget->geometry());
    m_incoming = widget;
    qApp->installEventFilter(this);
    overlay->raise();
    overlay->show();
    m_transition->run(0.0, 1.0, page, false, QEasingCurve::OutQuad);
}

void Stack::finishTransition()
{
    qApp->removeEventFilter(this);
    m_incoming.clear();
    m_veil->hide();
    auto* overlay = static_cast<Veil*>(m_veil);
    overlay->incoming = {};
    overlay->outgoing = {};
}

void Stack::resizeEvent(QResizeEvent* event)
{
    QStackedWidget::resizeEvent(event);
    if (m_incoming && m_veil->geometry() != m_incoming->geometry())
        m_transition->settle();
}

bool Stack::eventFilter(QObject* watched, QEvent* event)
{
    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::TouchBegin:
            if (const auto* widget = qobject_cast<QWidget*>(watched);
                m_incoming && widget && (widget == m_incoming || m_incoming->isAncestorOf(widget)))
                m_transition->settle();
            break;
        default: break;
    }
    return false;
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

Disclosure::Disclosure(QWidget* content) : m_content(content), m_motion(new Tween(this))
{
    content->setParent(this);
    content->show();
    auto policy = sizePolicy();
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setMaximumHeight(0);
    connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_fraction = value.toReal();
        updateHeight();
    });
    connect(m_motion, &QVariantAnimation::finished, this, [this] {
        if (m_fraction == 0)
            hide();
        else
            setMaximumHeight(QWIDGETSIZE_MAX);
    });
    hide();
}

QSize Disclosure::sizeHint() const
{
    const auto hint = m_content->sizeHint();
    return { hint.width(), qRound(m_fraction * hint.height()) };
}

int Disclosure::heightForWidth(int width) const
{
    return qRound(m_fraction * contentHeight(width));
}

int Disclosure::contentHeight(int width) const
{
    auto* layout = m_content->layout();
    return layout && layout->hasHeightForWidth() ? layout->totalHeightForWidth(width) : m_content->sizeHint().height();
}

void Disclosure::updateHeight()
{
    const int fullHeight = contentHeight(width());
    const QSize contentSize(width(), fullHeight);
    if (m_content->size() != contentSize)
        m_content->resize(contentSize);
    setMaximumHeight(qRound(m_fraction * fullHeight));
}

void Disclosure::setExpanded(bool expanded)
{
    if (isHidden() && !expanded)
        return;
    if (expanded && isHidden())
        show();
    m_motion->run(m_fraction, expanded ? 1.0 : 0.0, reveal, false, QEasingCurve::InOutQuad);
}

void Disclosure::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (event->oldSize().width() != width()) {
        if (m_motion->state() == QAbstractAnimation::Running)
            updateHeight();
        else
            m_content->resize(width(), contentHeight(width()));
    }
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
