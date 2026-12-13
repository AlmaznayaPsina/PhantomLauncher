// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2023-2025 Trial97 <alexandru.tripon97@gmail.com>
 *  Copyright (c) 2025 Rinth, Inc.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <QImage>
#include <QPainter>

namespace SkinTexture {
inline void setAlpha(QImage& image, const QRect& region, const int alpha)
{
    for (int y = region.top(); y <= region.bottom(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = region.left(); x <= region.right(); ++x) {
            QRgb pixel = line[x];
            line[x] = qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), alpha);
        }
    }
}

inline void doNotchTransparencyHack(QImage& image)
{
    for (int y = 0; y < 32; y++) {
        QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 32; x < 64; x++) {
            if (qAlpha(line[x]) < 128) {
                return;
            }
        }
    }

    setAlpha(image, { 32, 0, 32, 32 }, 0);
}

inline QImage normalize(QImage skin)
{
    int height = skin.height();
    int width = skin.width();
    if (width != 64 || (height != 32 && height != 64)) {  // this is no minecraft skin
        return skin;
    }
    // setAlpha accesses QRgb scanlines, including for indexed and 16-bit PNG input.
    skin = skin.convertToFormat(QImage::Format_ARGB32);
    skin.setDevicePixelRatio(1);
    auto isLegacy = height == 32;  // old format
    if (isLegacy) {
        auto newSkin = QImage(QSize(64, 64), skin.format());
        newSkin.fill(Qt::transparent);
        QPainter p(&newSkin);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(0, 0, skin);

        auto copyRect = [&p, &skin](int startX, int startY, int offsetX, int offsetY, int sizeX, int sizeY) {
            QImage region = skin.copy(startX, startY, sizeX, sizeY);
            region = region.mirrored(true, false);

            p.drawImage(startX + offsetX, startY + offsetY, region);
        };
        static const struct {
            int x;
            int y;
            int offsetX;
            int offsetY;
            int width;
            int height;
        } faces[] = {
            { 4, 16, 16, 32, 4, 4 },  { 8, 16, 16, 32, 4, 4 },   { 0, 20, 24, 32, 4, 12 },   { 4, 20, 16, 32, 4, 12 },
            { 8, 20, 8, 32, 4, 12 },  { 12, 20, 16, 32, 4, 12 }, { 44, 16, -8, 32, 4, 4 },   { 48, 16, -8, 32, 4, 4 },
            { 40, 20, 0, 32, 4, 12 }, { 44, 20, -8, 32, 4, 12 }, { 48, 20, -16, 32, 4, 12 }, { 52, 20, -8, 32, 4, 12 },
        };

        for (const auto& face : faces) {
            copyRect(face.x, face.y, face.offsetX, face.offsetY, face.width, face.height);
        }
        p.end();
        doNotchTransparencyHack(newSkin);
        skin = newSkin;
    }
    static const QRect opaqueParts[] = {
        { 0, 0, 32, 16 },
        { 0, 16, 64, 16 },
        { 16, 48, 32, 16 },
    };

    for (const auto& p : opaqueParts) {
        setAlpha(skin, p, 255);
    }
    return skin;
}

}  // namespace SkinTexture
