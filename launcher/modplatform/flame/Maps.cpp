// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#include "Maps.h"
#include "FlameAPI.h"
#include <archive.h>
#include <archive_entry.h>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <memory>
#include <algorithm>
#include <QObject>

namespace Maps {
QUrl searchUrl(QString text, QString version, int category, unsigned sort, int offset)
{
    ResourceAPI::SearchArgs args{ .type = ModPlatform::ResourceType::World, .offset = offset };
    if (!text.trimmed().isEmpty())
        args.search = text.trimmed();
    if (!version.isEmpty())
        args.versions = std::vector<Version>{ Version(version) };
    if (category > 0)
        args.categoryIds = QStringList{ QString::number(category) };
    args.sorting = ResourceAPI::SortingMethod{ .index = sort };
    return FlameAPI::get().searchProjects(args).first.url;
}

QString searchError(int status)
{
    if (status == 403 || status == 401)
        return QObject::tr("CurseForge отклонил ключ API.");
    if (status == 429)
        return QObject::tr("Лимит запросов CurseForge. Повторите позже.");
    return QObject::tr("Ошибка поиска CurseForge. Проверьте сеть и повторите запрос.");
}

int nextOffset(const QJsonObject& response, int offset)
{
    const auto count = response["data"].toArray().size();
    const auto total = response["pagination"]["totalCount"].toInt(-1);
    const int next = offset + static_cast<int>(count);
    return count && next < 10000 && (total < 0 ? count == ResourceAPI::SearchPageSize : next < total) ? next : -1;
}

QJsonObject compatibleFile(const QJsonArray& files, int project, const QString& version)
{
    QJsonObject best;
    for (const auto& value : files) {
        const auto file = value.toObject();
        const QUrl url(file["downloadUrl"].toString());
        if (version.isEmpty() || file["modId"].toInt() != project || !file["isAvailable"].toBool() ||
            !file["gameVersions"].toArray().contains(version) || !file["fileName"].toString().endsWith(".zip", Qt::CaseInsensitive) ||
            !url.isValid() || url.scheme() != "https" || url.port(443) != 443 || !url.userInfo().isEmpty() ||
            !url.host().endsWith(".forgecdn.net"))
            continue;
        if (best.isEmpty() || file["fileDate"].toString() > best["fileDate"].toString())
            best = file;
    }
    return best;
}

static bool safePart(const QString& part)
{
    static const QRegularExpression reserved(R"(^(con|prn|aux|nul|com[0-9¹²³]|lpt[0-9¹²³]) *(\.|$)|[<>:"/\\|?*\x00-\x1f])",
                                             QRegularExpression::CaseInsensitiveOption);
    return !part.isEmpty() && !part.endsWith('.') && !part.endsWith(' ') && !reserved.match(part).hasMatch();
}

Result install(const QString& zip, const QString& saves, QString title)
{
    const Result corrupt{ {}, QObject::tr("Архив ZIP повреждён или не содержит мир Minecraft.") };
    const Result io{ {}, QObject::tr("Не удалось записать мир. Проверьте права и свободное место.") };
    const QFileInfo target(saves);
    if (target.isSymLink() || target.isJunction() || !QDir().mkpath(saves))
        return io;
    // Keep incomplete worlds out of saves. Only create regular files in a fresh directory.
    QTemporaryDir stage(target.absolutePath() + "/.phantom-map-XXXXXX");
    if (!stage.isValid())
        return io;
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    auto* handle = reader.get();
    archive_read_support_format_zip_seekable(handle);
    if (archive_read_open_filename_w(handle, zip.toStdWString().c_str(), 65536) != ARCHIVE_OK)
        return corrupt;
    QString root;
    struct archive_entry* entry = nullptr;
    int status;
    int entries = 0;
    qint64 remaining = 8LL << 30;
    while ((status = archive_read_next_header(handle, &entry)) == ARCHIVE_OK) {
        QString path = QString::fromUtf8(archive_entry_pathname_utf8(entry)).replace('\\', '/');
        if (path.endsWith('/'))
            path.chop(1);
        const auto parts = path.split('/');
        const auto type = archive_entry_filetype(entry);
        if (++entries > 150000 || path.size() > 2048 || archive_entry_symlink(entry) || archive_entry_hardlink(entry) ||
            (type != AE_IFDIR && type != AE_IFREG) || !std::all_of(parts.begin(), parts.end(), safePart))
            return { {}, QObject::tr("Небезопасный путь, ссылка или превышен лимит записей ZIP.") };
        if (type == AE_IFDIR)
            continue;
        QFile output(stage.filePath(path));
        if (!QDir().mkpath(QFileInfo(output).absolutePath()) || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return io;
        char buffer[65536];
        la_ssize_t size;
        while ((size = archive_read_data(handle, buffer, sizeof(buffer))) > 0) {
            remaining -= size;
            if (remaining < 0)
                return { {}, QObject::tr("Распакованная карта превышает 8 ГиБ.") };
            if (output.write(buffer, size) != size)
                return io;
        }
        if (size < 0 || !output.flush())
            return corrupt;
        if (parts.last() == "level.dat" && !parts.contains("__MACOSX")) {
            if (!root.isEmpty())
                return { {}, QObject::tr("В архиве несколько миров. Выберите архив с одним миром.") };
            if (!output.size())
                return corrupt;
            root = QFileInfo(output).absolutePath();
        }
    }
    if (status != ARCHIVE_EOF || root.isEmpty())
        return corrupt;
    title = title.trimmed().left(90);
    if (!safePart(title))
        title = "CurseForge Map";
    QDir destination(saves);
    for (int copy = 1; copy <= 9999; ++copy) {
        const auto name = copy == 1 ? title : title + QString(" (%1)").arg(copy);
        const auto path = destination.absoluteFilePath(name);
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink())
            continue;
        if (!QDir().rename(root, path))
            return io;
        return { name, {} };
    }
    return io;
}
}
