// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonArray>
#include <QStringList>

namespace PhantomSaves {
QString copy(const QString& source, const QString& parent);
}

namespace PhantomAudit {
struct Result {
    int required = 0;
    int optional = 0;
    int excluded = 0;
    QStringList missing, disabled, changed, invalid;
};
Result verify(const QString& root, const QJsonArray& files);
}  // namespace PhantomAudit
