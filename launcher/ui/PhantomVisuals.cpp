// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomVisuals.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace PhantomVisuals {

QLabel* label(const QString& text, const QString& name)
{
    auto* widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setWordWrap(true);
    widget->setObjectName(name);
    return widget;
}

QString styleSheet()
{
    return QStringLiteral(R"(
        QWidget#phantomHome { background: #101014; color: #E0E0E8; font-family: "Segoe UI"; font-size: 14px; }
        QWidget#phantomDiscover, QWidget#discoverCanvas, QScrollArea#discoverScroll { background: #101014; }
        QFrame#phantomTop { background: #101014; border-bottom: 1px solid #292930; }
        QFrame#phantomBottom { background: #101014; border-top: 1px solid #292930; }
        QLabel#phantomBrand, QLabel#phantomHeading, QLabel#discoverPanelTitle, QLabel#discoverGroupTitle { color: #E0E0E8; }
        QToolButton#phantomHeaderAction { border: 1px solid #34343F; border-radius: 6px; background: #23232D;
                                         color: #E0E0E8; padding: 8px 12px; }
        QToolButton[phantomTab="true"]::menu-indicator { image: none; width: 0; }
        QFrame#phantomPanel { background: #1B1B23; border: 1px solid #2B2B35; border-radius: %1px; }
        QLabel#phantomBrand, QLabel#phantomHeading { font-size: 14px; font-weight: bold; }
        QLabel#phantomTitle, QLabel#phantomCategoryTitle { font-size: 27px; font-weight: bold; color: #E0E0E8; }
        QLabel#phantomMuted { color: #ACACBC; }
        QToolButton[phantomTab="true"], QPushButton[phantomNav="true"] { border: 1px solid transparent; padding: 10px 14px; color: #A1A1B0; }
        QToolButton[phantomTab="true"]:checked, QPushButton[phantomNav="true"]:checked {
            background: #21182C; color: #C89AFF; border-radius: 6px;
        }
        QPushButton#phantomMode:checked, QPushButton#discoverChip:checked {
            border-color: #9855ED; background: #39254E; color: #D1ADFF;
        }
        QToolButton[phantomTab="true"]:hover, QPushButton[phantomNav="true"]:hover { background: #23232D; }
        QPushButton#phantomMode, QPushButton#phantomSecondary, QComboBox#phantomField, QLineEdit#phantomField {
            padding: 6px 9px; border: 1px solid #3B3B48; border-radius: 5px; background: #23232D; color: #E0E0E8;
        }
        QPushButton#discoverChip {
            font-size: 13px; padding: 7px 12px; border-radius: 6px; background: #23232D; border: 1px solid #34343F;
        }
        QPushButton#discoverChip:disabled { color: #777787; }
        QPushButton#discoverChip:focus, QPushButton#discoverChip:hover { border-color: #9855ED; }
        QWidget[compactLayout="true"] QPushButton#discoverChip { padding: 5px 9px; }
        QLabel#discoverPanelTitle { font-size: 18px; font-weight: bold; }
        QLabel#discoverGroupTitle { font-weight: bold; }
        QListView#phantomDiscoverResults { border: 0; background: #1B1B23; }
        QWidget#phantomDiscover QPushButton#phantomPrimary { background: #9855ED; border-color: #9855ED; }
        QPushButton#phantomPrimary { background: #8544D0; color: white; border: 1px solid #8544D0; border-radius: 5px;
                                    padding: 8px 14px; font-weight: bold; }
        QPushButton#phantomPrimary:hover { background: #7A39C3; }
        QPushButton#phantomPrimary:disabled { background: #23232D; border-color: #3B3B48; color: #ACACBC; }
        QPushButton#phantomPrimary:focus, QPushButton#phantomSecondary:focus, QPushButton#phantomMode:focus,
        QToolButton[phantomTab="true"]:focus, QPushButton[phantomNav="true"]:focus, QComboBox#phantomField:focus {
            border-color: #C8A7F4;
        }
        QProgressBar#phantomProgress { border: 0; background: #23232D; }
        QProgressBar#phantomProgress::chunk { background: #9855ED; }
    )").arg(radius);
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

void Banner::setSource(const QString& folder, const QString& name, bool compact)
{
    const auto variant = name + (compact ? "-compact" : "-wide");
    auto path = imagePath(folder, variant);
    if (path.isEmpty())
        path = imagePath(folder, name);
    m_focus = { 0.5, 0.5 };
    QFile config(QDir(folder).filePath(name + ".json"));
    if (config.open(QIODevice::ReadOnly) && config.size() <= 4096) {
        const auto settings = QJsonDocument::fromJson(config.readAll()).object();
        const auto focus = settings.value(compact ? "compact" : "wide").toObject();
        m_focus = { std::clamp(focus.value("x").toDouble(0.5), 0.0, 1.0),
                    std::clamp(focus.value("y").toDouble(0.5), 0.0, 1.0) };
    }
    if (m_path != path) {
        m_path = path;
        m_image = {};
        if (!path.isEmpty()) {
            QImageReader image(path);
            image.setAutoTransform(true);
            const auto size = image.size();
            if (size.isValid() && (size.width() > 1920 || size.height() > 1440))
                image.setScaledSize(size.scaled(1920, 1440, Qt::KeepAspectRatio));
            m_image = image.read();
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
        painter.setPen(QPen(QColor("#464653"), 1, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
    } else {
        painter.setPen(QPen(QColor("#30303B"), 1));
        for (const int offset : { 0, 24, 48 })
            painter.drawLine(width() / 3 + offset, height() - 32, width() - 32, height() / 4 + offset);
        painter.setPen(QPen(QColor("#9855ED"), 2));
        painter.drawLine(24, 24, 57, 24);
    }
}

}  // namespace PhantomVisuals
