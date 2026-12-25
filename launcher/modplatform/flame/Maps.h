// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QUrl>

namespace Maps {
QUrl searchUrl(QString text, QString version, int category, unsigned sort, int offset);
QString searchError(int status);
int nextOffset(const QJsonObject& response, int offset);
QJsonObject compatibleFile(const QJsonArray& files, int project, const QString& version);
struct Result {
    QString folder;
    QString error;
};
Result install(const QString& zip, const QString& saves, QString title);
}
