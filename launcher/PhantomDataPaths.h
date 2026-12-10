// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>

namespace PhantomDataPaths {

inline QString portableDirectory(const QString& executableDirectory)
{
    const QDir root(executableDirectory);
    const auto data = root.filePath(QStringLiteral("PhantomData"));
    if (QFileInfo(root.filePath(QStringLiteral("portable.txt"))).isFile() || QFileInfo(data).isDir())
        return data;
    return {};
}

}  // namespace PhantomDataPaths
