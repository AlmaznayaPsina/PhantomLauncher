// Modified by Phantom Launcher on 2026-12-25.
// Modified by Phantom Launcher on 2026-12-20.
// Modified by Phantom Launcher on 2026-12-19.
// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-12.
#include "PhantomVisuals.h"
#include "PhantomMotion.h"
#include <QBackingStore>
#include <QCache>

#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QGuiApplication>
#include <QPointer>
#include <QWindow>
#include <QFrame>
#include <QDir>
#include <QHash>
#include <QHBoxLayout>
#include <QEvent>
#include <QIconEngine>
#include <QListView>
#include <QLocale>
#include <QMenu>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>
#include <algorithm>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "translations/TranslationsModel.h"

namespace PhantomVisuals {

QLabel* label(const QString& text, const QString& name)
{
    auto* widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setWordWrap(true);
    widget->setObjectName(name);
    return widget;
}

namespace {

class ComboItemDelegate final : public QStyledItemDelegate {
   public:
    ComboItemDelegate(QComboBox* combo, QListView* view) : QStyledItemDelegate(view), m_combo(combo), m_view(view) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem row(option);
        initStyleOption(&row, index);
        const auto cursor = m_view->currentIndex();
        const bool current = cursor.isValid() ? cursor == index : m_combo->currentIndex() == index.row();
        const bool enabled = row.state.testFlag(QStyle::State_Enabled);
        const bool selected = enabled && (current || row.state.testFlag(QStyle::State_Selected));
        const bool hovered = enabled && row.state.testFlag(QStyle::State_MouseOver);
        const bool light = row.palette.color(QPalette::Base).lightness() > 127;
        const auto rect = row.rect.adjusted(3, 1, -3, -1);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (selected || hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(tone(selected ? "#30243F" : "#2C2C38", light)));
            painter->drawRoundedRect(rect, 6, 6);
        }
        painter->setPen(QColor(tone(!enabled ? "#777787" : selected ? "#F1E8FF" : textColor, light)));
        painter->setFont(row.font);
        const auto textRect = rect.adjusted(8, 0, -8, 0);
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, row.fontMetrics.elidedText(row.text, Qt::ElideRight, textRect.width()));
        painter->restore();
    }

   private:
    QComboBox* m_combo;
    QListView* m_view;
};

void drawIcon(QPainter& painter, Icon shape, const QRectF& rect, const QColor& color)
{
    painter.save();
    painter.translate(rect.topLeft());
    painter.scale(rect.width() / 24, rect.height() / 24);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    auto path = [&painter](std::initializer_list<QPointF> points) {
        QPainterPath line;
        bool first = true;
        for (const QPointF& point : points) {
            if (first)
                line.moveTo(point);
            else
                line.lineTo(point);
            first = false;
        }
        painter.drawPath(line);
    };

    switch (shape) {
        case Icon::Library:
            painter.drawRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
            painter.drawLine(QPointF(9, 5), QPointF(9, 19));
            painter.drawLine(QPointF(12, 9), QPointF(17, 9));
            break;
        case Icon::Skin:
        case Icon::Profile:
            painter.drawEllipse(QRectF(8, 3.5, 8, 8));
            painter.drawRoundedRect(QRectF(4.5, 14.5, 15, 6), 3, 3);
            if (shape == Icon::Skin)
                painter.drawLine(QPointF(9, 18), QPointF(15, 18));
            break;
        case Icon::Download:
            path({ { 12, 3 }, { 12, 15 }, { 7, 10 } });
            path({ { 12, 15 }, { 17, 10 } });
            path({ { 4, 16 }, { 4, 20 }, { 20, 20 }, { 20, 16 } });
            break;
        case Icon::Appearance:
            path({ { 12, 3 }, { 21, 12 }, { 12, 21 }, { 3, 12 }, { 12, 3 }, { 12, 21 } });
            break;
        case Icon::Settings:
            for (const int y : { 6, 12, 18 })
                painter.drawLine(QPointF(4, y), QPointF(20, y));
            painter.setBrush(QColor(tone(surface)));
            painter.drawEllipse(QPointF(9, 6), 2, 2);
            painter.drawEllipse(QPointF(15, 12), 2, 2);
            painter.drawEllipse(QPointF(10, 18), 2, 2);
            break;
        case Icon::Menu:
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            for (const int x : { 5, 12, 19 })
                painter.drawEllipse(QPointF(x, 12), 1.5, 1.5);
            break;
        case Icon::Fullscreen:
            path({ { 4, 9 }, { 4, 4 }, { 9, 4 } });
            path({ { 15, 4 }, { 20, 4 }, { 20, 9 } });
            path({ { 20, 15 }, { 20, 20 }, { 15, 20 } });
            path({ { 9, 20 }, { 4, 20 }, { 4, 15 } });
            break;
        case Icon::Chevron:
            path({ { 8, 5 }, { 15, 12 }, { 8, 19 } });
            break;
        case Icon::Check:
            path({ { 5, 12 }, { 10, 17 }, { 19, 7 } });
            break;
        case Icon::Item:
            painter.drawRoundedRect(QRectF(6, 6, 12, 12), 3, 3);
            break;
    }
    painter.restore();
}

class PhantomIconEngine final : public QIconEngine {
   public:
    explicit PhantomIconEngine(Icon shape) : m_shape(shape) {}
    QIconEngine* clone() const override { return new PhantomIconEngine(m_shape); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixels(size);
        pixels.fill(Qt::transparent);
        QPainter painter(&pixels);
        paint(&painter, QRect(QPoint(), size), mode, state);
        painter.end();
        return pixels;
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        drawIcon(*painter, m_shape, rect, QColor(mode == QIcon::Disabled ? QStringLiteral("#606070") :
                                                state == QIcon::On ? tone(focusColor) : tone(textColor)));
    }

   private:
    Icon m_shape;
};

void prepareMenuActions(QMenu* menu)
{
    for (auto* action : menu->actions()) {
        if (auto* submenu = action->menu())
            prepareMenu(submenu);
        if (!action->isSeparator() && action->icon().isNull())
            action->setIcon(icon(action->menu() ? Icon::Chevron : Icon::Item));
    }
}

}  // namespace

QIcon icon(Icon shape)
{
    return QIcon(new PhantomIconEngine(shape));
}

namespace {

QRegion popupRegion(const QSize& size, int cornerRadius)
{
    QPainterPath shape;
    shape.addRoundedRect(QRectF(QPointF(), QSizeF(size)), cornerRadius, cornerRadius);
    return QRegion(shape.toFillPolygon().toPolygon());
}

bool supportsPopupOpacity()
{
    const auto platform = QGuiApplication::platformName();
    return platform == QStringLiteral("windows") || platform == QStringLiteral("cocoa");
}

class MenuFeedback final : public QWidget {
   public:
    explicit MenuFeedback(QMenu* menu) : QWidget(menu), m_menu(menu), m_motion(new PhantomMotion::Tween(this))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
        connect(menu, &QMenu::hovered, this, [this](QAction* action) {
            if (!action || !action->isEnabled() || !PhantomMotion::duration(PhantomMotion::hover))
                return;
            setGeometry(m_menu->actionGeometry(action).adjusted(2, 1, -2, -1));
            raise();
            show();
            m_motion->run(0.0, 0.20, PhantomMotion::hover, false, QEasingCurve::OutQuad);
        });
        connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            m_amount = value.toReal();
            update();
        });
        connect(m_motion, &PhantomMotion::Tween::modeChanged, this, [this] {
            if (PhantomMotion::mode() == PhantomMotion::Off)
                hide();
        });
        menu->installEventFilter(this);
    }

   protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Hide || event->type() == QEvent::Leave) {
            hide();
        } else if (isVisible() && event->type() == QEvent::MouseButtonPress) {
            m_motion->run(m_amount, 0.55, PhantomMotion::press, false, QEasingCurve::OutQuad);
        } else if (isVisible() && event->type() == QEvent::MouseButtonRelease) {
            m_motion->run(m_amount, 0.20, PhantomMotion::press, false, QEasingCurve::OutQuad);
        }
        return false;
    }

    void paintEvent(QPaintEvent*) override
    {
        QColor color(tone(accent));
        color.setAlphaF(m_amount);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(color);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    }

   private:
    QMenu* m_menu;
    PhantomMotion::Tween* m_motion;
    qreal m_amount = 0;
};

class ClosingPopup final : public QWidget {
   public:
    explicit ClosingPopup(QWidget* owner)
        : QWidget(owner, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                          | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus),
          m_motion(new PhantomMotion::Tween(this))
    {
        setObjectName("phantomClosingPopup");
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            setWindowOpacity(value.toReal());
        });
        connect(m_motion, &QVariantAnimation::finished, this, &ClosingPopup::dismiss);
        connect(m_motion, &PhantomMotion::Tween::modeChanged, this, [this] {
            if (PhantomMotion::mode() == PhantomMotion::Off)
                dismiss();
        });
        winId();
    }

    void arm(const QRect& bounds, const QRegion& region)
    {
        m_motion->stop();
        setWindowOpacity(0);
        setGeometry(bounds);
        windowHandle()->setMask(region);
        m_pixels = {};
        // Keep a mapped, transparent surface ready while the real popup is
        // open. Showing it for the first time on close would wait for expose.
        show();
        repaint();
    }

    bool isFading() const { return m_motion->state() == QAbstractAnimation::Running; }

    void start(QPixmap pixels, qreal opacity)
    {
        m_pixels = std::move(pixels);
        repaint();
        m_motion->run(opacity, 0.0, PhantomMotion::popup, false, QEasingCurve::OutQuad);
    }

    void dismiss()
    {
        m_motion->stop();
        hide();
        m_pixels = {};
    }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (m_pixels.isNull())
            painter.fillRect(rect(), Qt::transparent);
        else
            painter.drawPixmap(QPoint(), m_pixels);
    }

   private:
    QPixmap m_pixels;
    PhantomMotion::Tween* m_motion;
};

QPointer<ClosingPopup> activeClosingPopup;

}  // namespace

void initializePopupEffects()
{
    // One application policy, including inherited menus and combo boxes.
    QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false);
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);
}

class Popup final : public QObject {
   public:
    Popup(QWidget* window, int cornerRadius, bool menu)
        : QObject(window), m_window(window), m_motion(new PhantomMotion::Tween(window)), m_radius(cornerRadius), m_menu(menu)
    {
        window->setWindowFlags(window->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        window->setAttribute(Qt::WA_TranslucentBackground);
        window->setAutoFillBackground(false);
        connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            m_window->setWindowOpacity(value.toReal());
        });
        window->installEventFilter(this);
    }

    ~Popup() override
    {
        delete m_closing.data();
    }

    void prepare()
    {
        if (m_prepared)
            return;
        m_prepared = true;
        m_window->ensurePolished();
        if (!supportsPopupOpacity())
            return;

        if (activeClosingPopup && activeClosingPopup != m_closing && activeClosingPopup->isFading())
            activeClosingPopup->dismiss();
        // Hide the native pixels until Qt finishes sizing and painting the popup.
        m_window->setWindowOpacity(0);
    }

    void present()
    {
        if (!m_window->isVisible() || m_presented)
            return;
        if (auto* content = m_window->layout())
            content->activate();
        applyMask();
        m_presented = true;
        if (!supportsPopupOpacity())
            return;

        if (m_handle != m_window->windowHandle()) {
            if (m_handle)
                disconnect(m_handle, nullptr, this, nullptr);
            m_handle = m_window->windowHandle();
            if (m_handle) {
                connect(m_handle, &QWindow::visibleChanged, this, [this](bool visible) {
                    if (!visible)
                        startClosing();
                });
            }
        }

        m_window->repaint();
        const bool reversing = m_closing && m_closing->isFading();
        const qreal opacity = reversing ? m_closing->windowOpacity() : 0.26;
        m_motion->run(opacity, 1.0, PhantomMotion::popup, false, QEasingCurve::OutQuad);
        armClosingSurface();
    }

   protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (!m_menu && event->type() == QEvent::Paint) {
            QPainter painter(m_window);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(m_window->rect(), Qt::transparent);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(tone(surface)));
            painter.drawRoundedRect(QRectF(m_window->rect()), m_radius, m_radius);
            return true;
        }
        if (event->type() == QEvent::Show) {
            prepare();
            applyMask();
            if (m_menu) {
                const auto generation = m_generation;
                QMetaObject::invokeMethod(this, [this, generation] {
                    if (generation == m_generation)
                        present();
                }, Qt::QueuedConnection);
            }
        } else if (event->type() == QEvent::Hide) {
            ++m_generation;
            m_presented = false;
            m_prepared = false;
            m_motion->stop();
        } else if (m_presented && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
            applyMask();
            armClosingSurface();
        }
        return false;
    }

   private:
    void armClosingSurface()
    {
        auto* owner = m_window->parentWidget();
        if (!supportsPopupOpacity() || !owner || !PhantomMotion::duration(PhantomMotion::popup))
            return;
        if (!m_closing)
            m_closing = new ClosingPopup(owner->window());
        if (m_closing->screen() != m_window->screen())
            m_closing->windowHandle()->setScreen(m_window->screen());
        if (activeClosingPopup == m_closing)
            activeClosingPopup.clear();
        const auto size = m_window->size();
        m_closing->arm(QRect(m_window->mapToGlobal(QPoint()), size), popupRegion(size, m_radius));
    }

    void startClosing()
    {
        const auto opacity = m_window->windowOpacity();
        m_motion->stop();
        if (!m_closing)
            return;
        auto* owner = m_window->parentWidget();
        if (!m_presented || !m_closing->isVisible() || opacity <= 0 || !PhantomMotion::duration(PhantomMotion::popup)
            || !owner || !owner->window()->isVisible() || QApplication::applicationState() != Qt::ApplicationActive) {
            m_closing->dismiss();
            return;
        }

        // visibleChanged(false) is emitted before QWindow unmaps the platform window.
        // Transfer its last raster frame while the ready surface is still transparent.
        auto* store = m_window->backingStore();
        const auto* image = store ? dynamic_cast<const QImage*>(store->paintDevice()) : nullptr;
        if (!image || image->isNull()) {
            m_closing->dismiss();
            return;
        }
        const auto extent = m_window->size() * image->devicePixelRatio();
        auto pixels = QPixmap::fromImage(image->copy(QRect(QPoint(), extent)));
        if (activeClosingPopup && activeClosingPopup != m_closing && activeClosingPopup->isFading())
            activeClosingPopup->dismiss();
        activeClosingPopup = m_closing;
        m_closing->start(std::move(pixels), opacity);
    }

    void applyMask()
    {
        // Qt can rebuild the private combo container's own widget mask.
        if (auto* handle = m_window->windowHandle())
            handle->setMask(popupRegion(m_window->size(), m_radius));
    }

    QWidget* m_window;
    PhantomMotion::Tween* m_motion;
    QPointer<ClosingPopup> m_closing;
    QPointer<QWindow> m_handle;
    int m_radius;
    bool m_menu;
    bool m_prepared = false;
    bool m_presented = false;
    unsigned m_generation = 0;
};

ComboBox::ComboBox(QWidget* parent) : QComboBox(parent)
{
    auto* list = new QListView(this);
    list->setObjectName("phantomComboList");
    list->setFrameShape(QFrame::NoFrame);
    list->setMouseTracking(true);
    list->setUniformItemSizes(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setView(list);
    setItemDelegate(new ComboItemDelegate(this, list));

    auto* container = list->window();
    container->setObjectName("phantomComboPopup");
    static_cast<QFrame*>(container)->setFrameShape(QFrame::NoFrame);
    container->setStyleSheet(QStringLiteral(
        "QListView#phantomComboList { background: transparent; padding: 3px; border: none; outline: 0; }"));
    list->viewport()->setAutoFillBackground(false);
    m_popup = new Popup(container, 9, false);
}

void ComboBox::showPopup()
{
    if (!count())
        return;
    view()->ensurePolished();
    m_popup->prepare();
    QComboBox::showPopup();
    m_popup->present();
}

bool russian()
{
    if (APPLICATION_DYN && APPLICATION->translations())
        return APPLICATION->translations()->selectedLanguage().startsWith("ru");
    return QLocale().language() == QLocale::Russian;
}

QString cancelButtonText(const QString& text)
{
    return text.compare(QStringLiteral("Cancel"), Qt::CaseInsensitive) == 0
               ? QCoreApplication::translate("PhantomVisuals", "Cancel")
               : text;
}

bool confirm(QWidget* parent, const QString& heading, const QString& message, const QString& acceptLabel, bool showCancel)
{
    QDialog panel(parent);
    PhantomMotion::fadeWindow(&panel, PhantomMotion::reveal);
    panel.setObjectName("phantomWelcome");
    panel.setWindowTitle(heading);
    panel.setStyleSheet(styleSheet());
    panel.setMinimumWidth(420);
    auto* content = new QVBoxLayout(&panel);
    content->setContentsMargins(22, 18, 22, 18);
    content->setSpacing(12);
    content->addWidget(label(heading, "phantomHeading"));
    auto* body = label(message);
    body->setTextInteractionFlags(Qt::TextSelectableByMouse);
    content->addWidget(body);
    auto* actions = new QHBoxLayout;
    actions->addStretch();
    auto* cancel = new QPushButton(russian() ? QStringLiteral("Отмена") : QStringLiteral("Cancel"));
    cancel->setObjectName("phantomSecondary");
    auto* accept = new QPushButton(acceptLabel);
    accept->setObjectName("phantomPrimary");
    actions->addWidget(cancel);
    cancel->setVisible(showCancel);
    actions->addWidget(accept);
    content->addLayout(actions);
    QObject::connect(cancel, &QPushButton::clicked, &panel, &QDialog::reject);
    QObject::connect(accept, &QPushButton::clicked, &panel, &QDialog::accept);
    (showCancel ? cancel : accept)->setDefault(true);
    return panel.exec() == QDialog::Accepted;
}

void prepareMenu(QMenu* menu)
{
    if (!menu || menu->property("phantomMenu").toBool())
        return;
    menu->setProperty("phantomMenu", true);
    auto* popup = new Popup(menu, 12, true);
    new MenuFeedback(menu);
    menu->setStyleSheet(QStringLiteral(R"(
        QMenu { background: %1; color: %2; border: 0; border-radius: 12px; padding: 6px; font-size: 14px; }
        QMenu::item { background: transparent; padding: 9px 26px 9px 36px; border-radius: 7px; }
        QMenu::item:selected:enabled { color: #F1E8FF; background: #30243F; }
        QMenu::item:disabled { color: #777787; }
        QMenu::icon { left: 10px; }
        QMenu::separator { height: 1px; background: #30303A; margin: 4px 8px; }
    )").arg(tone(surface), tone(textColor)).replace("#30303A", tone("#30303A")).replace("#30243F", tone("#30243F"))
        .replace("#F1E8FF", tone("#F1E8FF")).replace("#777787", tone("#777787")));
    prepareMenuActions(menu);
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, popup] {
        prepareMenuActions(menu);
        popup->prepare();
    });
}

Chip::Chip(const QString& caption, QWidget* parent) : QPushButton(caption, parent), m_motion(new PhantomMotion::Tween(this))
{
    setObjectName("discoverChip");
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_fill = value.value<QColor>();
        update();
    });
}

Chip::~Chip()
{
    delete m_motion;
}

QSize Chip::sizeHint() const
{
    // Reserve room for the check mark in both states.
    return { fontMetrics().horizontalAdvance(text()) + 53, controlHeight };
}

void Chip::enterEvent(QEnterEvent* event)
{
    QPushButton::enterEvent(event);
    update();
}

void Chip::leaveEvent(QEvent* event)
{
    QPushButton::leaveEvent(event);
    update();
}

void Chip::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(tone(surface)));
    painter.setRenderHint(QPainter::Antialiasing);
    QColor fill(tone("#24242F"));
    QColor fore(tone(textColor));
    if (!isEnabled()) {
        fill = QColor(tone("#202028"));
        fore = QColor(tone("#88889A"));
    } else if (isDown()) {
        fill = QColor(tone(isChecked() ? "#6031A2" : "#343443"));
    } else if (isChecked()) {
        fill = QColor(underMouse() ? "#8143CB" : "#7337BB");
        fore = QColor("#FFFFFF");
    } else if (underMouse()) {
        fill = QColor(tone("#2D2D3B"));
    }
    const QRectF bounds = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const int appearance = (underMouse() ? 1 : 0) | (isDown() ? 2 : 0) | (isChecked() ? 4 : 0) | (isEnabled() ? 8 : 0);
    const int change = std::exchange(m_appearance, appearance) ^ appearance;
    if (!m_fill.isValid() || (change & 8)) {
        m_motion->stop();
        m_fill = fill;
    } else if (change) {
        const int time = (change & 4) ? PhantomMotion::selection : (change & 2) ? PhantomMotion::press : PhantomMotion::hover;
        m_motion->run(m_fill, fill, time, false, QEasingCurve::OutQuad);
    } else if (m_motion->state() != QAbstractAnimation::Running) {
        m_fill = fill;
    }
    painter.setBrush(m_fill);
    painter.setPen(hasFocus() && isEnabled() ? QPen(QColor(tone(focusColor)), 1) : QPen(Qt::NoPen));
    painter.drawRoundedRect(bounds, radius, radius);
    painter.setPen(fore);
    painter.drawText(rect().adjusted(13, 0, -30, 0), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (isChecked())
        drawIcon(painter, Icon::Check, QRectF(width() - 28, (height() - 16) / 2.0, 16, 16), fore);
}

ChipLayout::ChipLayout()
{
    setContentsMargins(0, 0, 0, 0);
    setSpacing(7);
}

ChipLayout::~ChipLayout()
{
    while (auto* item = takeAt(0))
        delete item;
}

void ChipLayout::addItem(QLayoutItem* item)
{
    m_items.append(item);
}

QLayoutItem* ChipLayout::itemAt(int index) const
{
    return m_items.value(index);
}

QLayoutItem* ChipLayout::takeAt(int index)
{
    return index >= 0 && index < count() ? m_items.takeAt(index) : nullptr;
}

QSize ChipLayout::minimumSize() const
{
    QSize result;
    for (const auto* item : m_items)
        result = result.expandedTo(item->minimumSize());
    return result;
}

QSize ChipLayout::sizeHint() const
{
    return minimumSize();
}

int ChipLayout::heightForWidth(int width) const
{
    return layoutItems(QRect(0, 0, width, 0), false);
}

void ChipLayout::setGeometry(const QRect& rect)
{
    QLayout::setGeometry(rect);
    layoutItems(rect, true);
}

int ChipLayout::layoutItems(const QRect& rect, bool apply) const
{
    int x = rect.x(), y = rect.y(), rowHeight = 0;
    for (auto* item : m_items) {
        const QSize hint = item->sizeHint();
        if (x != rect.x() && x + hint.width() > rect.x() + rect.width()) {
            x = rect.x();
            y += rowHeight + spacing();
            rowHeight = 0;
        }
        if (apply)
            item->setGeometry(QRect(QPoint(x, y), hint));
        x += hint.width() + spacing();
        rowHeight = qMax(rowHeight, hint.height());
    }
    return y + rowHeight - rect.y();
}

namespace {

const QHash<QString, QString>& lightColors()
{
    static const QHash<QString, QString> colors{
        { "#101014", "#F2F2F6" }, { "#1b1b23", "#FFFFFF" }, { "#e0e0e8", "#242430" },
        { "#a5a5b6", "#626271" }, { "#ad91cd", "#723AA6" }, { "#343440", "#D6D1DF" },
        { "#252531", "#EAE8F0" }, { "#2c2c38", "#E3DDEE" }, { "#30213f", "#E9D9F9" },
        { "#e5ccff", "#532686" }, { "#37284b", "#DFCCF2" }, { "#30303a", "#D6D1DF" },
        { "#30243f", "#EADDF6" }, { "#f1e8ff", "#532686" }, { "#777787", "#676576" },
        { "#24242c", "#ECE9F1" }, { "#8a8a9b", "#696779" }, { "#454454", "#B6AEC3" },
        { "#656279", "#9387A4" }, { "#282833", "#E2DCEB" }, { "#24242f", "#ECE9F3" },
        { "#202028", "#F2F0F6" }, { "#88889a", "#686677" }, { "#343443", "#DBD2E8" },
        { "#2d2d3b", "#E2DAEF" }, { "#24242e", "#F6F2F9" }, { "#3b2e4c", "#DCC8EE" },
        { "#30303b", "#E7E0EE" }, { "#18181f", "#EAE8F0" }, { "#33333e", "#D6D1DF" }, { "#352842", "#E9D9F9" },
    };
    return colors;
}

}  // namespace

bool isLight()
{
    return qApp->palette().color(QPalette::Window) == QColor("#F2F2F6");
}

QString tone(const char* dark, bool light)
{
    const auto color = QString::fromLatin1(dark);
    return light ? lightColors().value(color.toLower(), color) : color;
}

QString styleSheet(bool light)
{
    auto sheet = QStringLiteral(R"(
        QDialog#phantomWelcome, QWidget#phantomHome, QWidget#phantomServers, QWidget#phantomDiscover, QWidget#discoverCanvas, QScrollArea#discoverScroll, QScrollArea#mapsScroll, QScrollArea#serverDiscoverScroll, QDialog#discoverZoom {
            background: @canvas@; color: @text@; font-family: "Segoe UI"; font-size: 15px;
        }
        QDialog#phantomWelcome QLabel { color: @text@; }
        QFrame#phantomTop, QFrame#phantomBottom, QFrame#discoverActions { background: @canvas@; }
        QFrame#phantomPanel { background: @surface@; border: 0; border-radius: %1px; }
        QLabel#phantomBrand, QLabel#phantomHeading, QLabel#discoverPanelTitle, QLabel#discoverGroupTitle { color: @text@; font-weight: bold; }
        QLabel#phantomBrand, QLabel#phantomHeading { font-size: 16px; }
        QLabel#phantomTitle, QLabel#phantomCategoryTitle, QLabel#discoverProjectTitle { font-size: 30px; font-weight: bold; color: @text@; }
        QLabel#phantomMuted, QLabel#phantomDiscoverStatus, QLabel#serverDiscoverStatus { color: @muted@; font-size: 14px; }
        QLabel#discoverHeroTitle { font-size: 24px; font-weight: bold; }
        QLabel#discoverPanelTitle { font-size: 17px; }
        QLabel#discoverGroupTitle { font-size: 15px; }
        QToolButton#phantomHeaderAction, QToolButton[phantomTab="true"], QToolButton[phantomNav="true"],
        QPushButton#phantomMode, QPushButton#phantomSecondary, QComboBox#phantomField, QComboBox#phantomVersionKind, QComboBox#phantomModKind,
        QComboBox#phantomModSource, QLineEdit#phantomField {
            border: 1px solid transparent; border-radius: 9px; color: @text@; padding: 8px 13px;
        }
        QToolButton#phantomHeaderAction, QPushButton#phantomMode, QPushButton#phantomSecondary,
        QComboBox#phantomField, QComboBox#phantomVersionKind, QComboBox#phantomModKind, QComboBox#phantomModSource, QLineEdit#phantomField { background: #252531; }
        QToolButton#phantomHeaderAction:hover, QToolButton[phantomTab="true"]:hover, QToolButton[phantomNav="true"]:hover,
        QPushButton#phantomSecondary:hover, QPushButton#phantomMode:hover { background: #2C2C38; }
        QToolButton[phantomTab="true"]:checked, QToolButton[phantomNav="true"]:checked, QPushButton#phantomMode:checked {
            background: #30213F; color: #E5CCFF;
        }
        QPushButton#phantomMode[discoverCategory] { font-size: 15px; font-weight: bold; padding: 7px 15px; }
        QPushButton#phantomMode[discoverCategory]:checked { border-color: @accent@; }
        QToolButton#phantomHeaderAction::menu-indicator, QToolButton[phantomTab="true"]::menu-indicator { image: none; width: 0; }
        QToolButton#phantomHeaderAction:pressed, QToolButton[phantomTab="true"]:pressed, QToolButton[phantomNav="true"]:pressed {
            background: #37284B;
        }
        QPushButton#phantomSecondary:pressed, QPushButton#phantomMode:pressed { background: #37284B; }
        QPushButton#phantomPrimary { background: @primary@; color: white; border: 1px solid transparent; border-radius: 9px;
                                    padding: 10px 16px; font-weight: bold; }
        QPushButton#phantomPrimary:hover { background: #8C48DA; }
        QPushButton#phantomPrimary:pressed { background: #6031A2; }
        QPushButton#phantomPrimary:disabled, QPushButton#phantomSecondary:disabled { background: #24242C; color: #8A8A9B; }
        QPushButton#phantomPrimary:focus, QPushButton#phantomSecondary:focus, QPushButton#phantomMode:focus,
        QToolButton#phantomHeaderAction:focus, QToolButton[phantomTab="true"]:focus, QToolButton[phantomNav="true"]:focus,
        QComboBox#phantomField:focus, QComboBox#phantomVersionKind:focus, QComboBox#phantomModKind:focus, QComboBox#phantomModSource:focus { border-color: @focus@; }
        QComboBox#phantomField, QComboBox#phantomVersionKind, QComboBox#phantomModKind, QComboBox#phantomModSource { padding-right: 32px; combobox-popup: 0; }
        QComboBox#phantomField::drop-down, QComboBox#phantomVersionKind::drop-down, QComboBox#phantomModKind::drop-down, QComboBox#phantomModSource::drop-down {
            subcontrol-origin: padding; subcontrol-position: center right; width: 28px;
            border: none; background: transparent;
        }
        QComboBox#phantomField::down-arrow, QComboBox#phantomVersionKind::down-arrow, QComboBox#phantomModKind::down-arrow, QComboBox#phantomModSource::down-arrow {
            image: url(:/icons/multimc/scalable/phantom-chevron-down.svg); width: 12px; height: 8px; }
        QWidget#phantomLibrary, QWidget#phantomLibraryDetails { background: @canvas@; color: @text@; }
        QListWidget#phantomPackResults, QListWidget#phantomLibraryList { background: @surface@; color: @text@; border: 0; outline: none; }
        QListWidget#phantomPackResults::item, QListWidget#phantomLibraryList::item { padding: 5px 8px; border-radius: 7px; }
        QListWidget#phantomPackResults::item:selected, QListWidget#phantomLibraryList::item:selected { background: #30243F; color: @text@; }
        QListWidget#phantomPackResults::item:hover:!selected, QListWidget#phantomLibraryList::item:hover:!selected { background: #252531; }
        QLabel#phantomLibraryCover { background: @surface@; border-radius: 8px; }
        QTabWidget#phantomLibraryTabs::pane, QTabWidget#discoverTabs::pane { background: @surface@; border: 0; border-radius: 8px; margin-top: 3px; }
        QTabWidget#phantomLibraryTabs QTabBar::tab, QTabWidget#discoverTabs QTabBar::tab, QTabBar#phantomServerTabs::tab { background: #252531; color: @text@;
            border: 1px solid transparent; border-radius: 7px; padding: 7px 12px; margin-right: 4px; }
        QTabWidget#phantomLibraryTabs QTabBar::tab:selected, QTabWidget#discoverTabs QTabBar::tab:selected, QTabBar#phantomServerTabs::tab:selected { background: #30243F; color: #F1E8FF; }
        QTabBar#phantomServerTabs::tab:selected { border-color: @accent@; }
        QTabWidget#phantomLibraryTabs QTabBar::tab:focus, QTabWidget#discoverTabs QTabBar::tab:focus, QTabBar#phantomServerTabs::tab:focus { border-color: @focus@; }
        QListView#phantomComboList { background: transparent; color: @text@; selection-background-color: #30243F;
                                    selection-color: #F1E8FF; border: none; padding: 5px; outline: 0; }
        QListView#phantomComboList::item { min-height: 26px; padding: 4px 8px; border-radius: 6px; }
        QListView#phantomComboList::item:hover:!selected { color: @text@; background: #2C2C38; }
        QListView#phantomComboList::item:selected { background: #30243F; color: #F1E8FF; }
        QFrame#discoverCard, QFrame#phantomPanel[discoverServerCard="true"] { background: #24242E; border: 1px solid #33333E; border-radius: %1px; }
        QLabel#discoverImage { background: #18181F; color: @muted@; border-radius: 8px; }
        QLabel#discoverMatch { color: #E5CCFF; background: #352842; border-radius: 6px; padding: 4px 8px; }
        QPushButton#discoverViewMode { color: @text@; background: #252531; border: 1px solid transparent;
            border-radius: 9px; padding: 8px 13px; }
        QPushButton#discoverViewMode:hover { background: #2C2C38; }
        QPushButton#discoverViewMode:checked { background: #30243F; color: #F1E8FF; }
        QPushButton#discoverViewMode:focus { border-color: @focus@; }
        QFrame#phantomMetric { background: @canvas@; border-radius: 8px; }
        QWidget#phantomLibraryDetails { background: @surface@; }
        QWidget#phantomInstanceSettings QLabel { color: @text@; }
        QWidget#phantomLibrary QCheckBox { color: @text@; spacing: 7px; }
        QWidget#phantomLibrary QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid @muted@; border-radius: 5px; }
        QWidget#phantomLibrary QCheckBox::indicator:checked { background: #9855ED; border-color: #9855ED; }
        QWidget#phantomLibrary QSpinBox, QWidget#phantomLibrary QPlainTextEdit, QWidget#phantomLibrary QLineEdit#phantomField {
            background: @canvas@; color: @text@; padding: 5px 8px; border: 1px solid #353541; border-radius: 7px; }
        QWidget#phantomLibrary QSpinBox:focus, QWidget#phantomLibrary QLineEdit#phantomField:focus { border-color: @focus@; }
        QSlider#phantomHeap::groove:horizontal { background: #353541; height: 5px; border-radius: 2px; }
        QSlider#phantomHeap::sub-page:horizontal { background: #9855ED; }
        QSlider#phantomHeap::handle:horizontal { width: 15px; margin: -5px 0; background: #B68BFF; border-radius: 7px; }
        QTreeView#phantomFiles, QTreeWidget#discoverVersions { background: @canvas@; color: @text@; border: 0;
            border-radius: 8px; selection-background-color: #30243F; selection-color: @text@; }
        QTreeView#phantomFiles::item, QTreeWidget#discoverVersions::item { padding: 6px 10px; }
        QTreeView#phantomFiles QHeaderView::section, QTreeWidget#discoverVersions QHeaderView::section { color: @muted@; background: #252531;
            border: 0; padding: 8px 10px; }
        QTextBrowser#discoverAuthorText { background: @canvas@; color: @text@; border: 1px solid #30303A;
            border-radius: 8px; padding: 8px; }
        QWidget#phantomDiscover QScrollBar:vertical, QWidget#phantomLibrary QScrollBar:vertical
            { width: 10px; background: transparent; margin: 0; }
        QWidget#phantomDiscover QScrollBar::handle:vertical, QWidget#phantomLibrary QScrollBar::handle:vertical
            { background: #454454; min-height: 34px; border-radius: 4px; }
        QWidget#phantomDiscover QScrollBar::handle:vertical:hover, QWidget#phantomLibrary QScrollBar::handle:vertical:hover
            { background: #656279; }
        QWidget#phantomDiscover QScrollBar::add-line:vertical, QWidget#phantomDiscover QScrollBar::sub-line:vertical,
        QWidget#phantomLibrary QScrollBar::add-line:vertical, QWidget#phantomLibrary QScrollBar::sub-line:vertical { height: 0; }
        QWidget#phantomDiscover QScrollBar::add-page:vertical, QWidget#phantomDiscover QScrollBar::sub-page:vertical,
        QWidget#phantomLibrary QScrollBar::add-page:vertical, QWidget#phantomLibrary QScrollBar::sub-page:vertical { background: transparent; }
        QProgressBar#phantomProgress { border: 0; border-radius: 4px; background: #282833; }
        QProgressBar#phantomProgress::chunk { background: @accent@; border-radius: 4px; }
    )").arg(radius).replace("@canvas@", canvas).replace("@surface@", surface).replace("@accent@", accent).replace("@primary@", primary)
      .replace("@text@", textColor).replace("@muted@", muted).replace("@focus@", focusColor);
    if (light) {
        const auto& colors = lightColors();
        for (auto it = colors.cbegin(); it != colors.cend(); ++it)
            sheet.replace(it.key(), it.value(), Qt::CaseInsensitive);
    }
    return sheet;
}

QString Banner::imagePath(const QString& folder, const QString& name)
{
    const QDir directory(folder);
    for (const auto* extension : { ".png", ".jpg", ".jpeg", ".webp" }) {
        const auto candidate = directory.filePath(name + extension);
        if (QFileInfo(candidate).isFile())
            return candidate;
    }
    return {};
}

QString Banner::bannerPath(const QString& folder, const QString& name, bool compact, bool fullScreen)
{
    const QString display = fullScreen ? "-fullscreen" : "-windowed";
    const QString layout = compact ? "-compact" : "-wide";
    for (const auto& base : { name, QStringLiteral("minecraft") }) {
        for (const auto& candidate : { base + display, base + layout, base }) {
            const auto path = imagePath(folder, candidate);
            if (!path.isEmpty())
                return path;
        }
        if (base == "minecraft")
            break;
    }
    return {};
}

void Banner::setSource(const QString& folder, const QString& name, bool compact, bool fullScreen)
{
    const auto source = QDir(folder).filePath(name);
    const bool sourceChanged = source != m_source;
    m_source = source;
    const auto path = bannerPath(folder, name, compact, fullScreen);
    m_focus = { 0.5, 0.5 };
    QString frame = name;
    const auto basename = QFileInfo(path).completeBaseName();
    if (name != "minecraft" && basename != name && !basename.startsWith(name + '-'))
        frame = "minecraft";
    QFile config(QDir(folder).filePath(frame + ".json"));
    if (config.open(QIODevice::ReadOnly) && config.size() <= 4096) {
        const auto settings = QJsonDocument::fromJson(config.readAll()).object();
        auto point = settings.value(fullScreen ? "fullscreen" : "windowed").toObject();
        if (point.isEmpty())
            point = settings.value(compact ? "compact" : "wide").toObject();
        m_focus = { std::clamp(point.value("x").toDouble(0.5), 0.0, 1.0),
                    std::clamp(point.value("y").toDouble(0.5), 0.0, 1.0) };
    }
    if (m_path != path) {
        if (sourceChanged)
            m_image = {};
        m_path = path;
        if (path.isEmpty()) {
            m_image = {};
        } else {
            // Cache decoded images across pages and window modes, bounded in KiB.
            static QCache<QString, QImage> images(24 * 1024);
            if (const auto* cached = images.object(path)) {
                m_image = *cached;
            } else {
                const auto request = ++m_request;
                auto* watcher = new QFutureWatcher<QImage>(this);
                connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path, request] {
                    const auto image = watcher->result();
                    if (!image.isNull())
                        images.insert(path, new QImage(image), qMax(qsizetype(1), image.sizeInBytes() / 1024));
                    if (m_path == path && m_request == request && !image.isNull()) {
                        m_image = image;
                        update();
                    }
                    watcher->deleteLater();
                });
                watcher->setFuture(QtConcurrent::run([path] {
                    QImageReader reader(path);
                    reader.setAutoTransform(true);
                    const auto size = reader.size();
                    if (size.isValid() && (size.width() > 1920 || size.height() > 1080))
                        reader.setScaledSize(size.scaled(1920, 1080, Qt::KeepAspectRatio));
                    return reader.read();
                }));
            }
        }
    }
    update();
}

QRectF Banner::sourceRect(const QSize& image, const QSize& target, QPointF focus)
{
    if (image.isEmpty() || target.isEmpty())
        return {};
    const auto crop = QSizeF(target).scaled(QSizeF(image), Qt::KeepAspectRatio);
    const auto left = std::clamp(image.width() * focus.x() - crop.width() / 2, 0.0, image.width() - crop.width());
    const auto top = std::clamp(image.height() * focus.y() - crop.height() / 2, 0.0, image.height() - crop.height());
    return QRectF(QPointF(left, top), crop);
}

void Banner::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), radius, radius);
    painter.setClipPath(clip);
    painter.fillRect(rect(), QColor("#1B1B23"));
    if (!m_image.isNull()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRectF(rect()), m_image, sourceRect(m_image.size(), size(), m_focus));
        QLinearGradient shade(0, 0, 0, height());
        shade.setColorAt(0, QColor(16, 16, 20, 20));
        shade.setColorAt(1, QColor(16, 16, 20, 232));
        painter.fillRect(rect(), shade);
    } else if (property("discoverBanner").toBool()) {
        painter.fillRect(rect(), QColor("#20212A"));
    } else {
        painter.setPen(QPen(QColor("#30303B"), 1));
        for (const int offset : { 0, 24, 48 })
            painter.drawLine(width() / 3 + offset, height() - 32, width() - 32, height() / 4 + offset);
        if (!property("phantomLibraryEmpty").toBool()) {
            painter.setPen(QPen(QColor("#9855ED"), 2));
            painter.drawLine(24, 24, 57, 24);
        }
    }
}

}  // namespace PhantomVisuals
