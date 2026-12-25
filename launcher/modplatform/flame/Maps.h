// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QUrl>

namespace Maps {
QUrl searchUrl(const QString& text, const QString& version, const QString& category, const QString& sort);
struct Result {
    QString folder;
    QString error;
};
Result install(const QString& zip, const QString& saves);
}
