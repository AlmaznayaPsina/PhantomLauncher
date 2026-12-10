// SPDX-License-Identifier: GPL-3.0-only
#include "DiscoverCatalog.h"

#include <QCryptographicHash>
#include <QFile>
#include <QTimer>
#include <algorithm>

#include "Application.h"
#include "modplatform/modrinth/ModrinthAPI.h"
#include "net/ApiRequest.h"

namespace Discover {
namespace {

MetaEntryPtr entryFor(const QUrl& url)
{
    const auto key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex());
    return APPLICATION->metacache()->resolveEntry("general", "discover/" + key + ".json");
}

QByteArray readEntry(const MetaEntryPtr& entry)
{
    QFile file(entry->getFullPath());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024)
        return {};
    return file.readAll();
}

bool usableFile(const ModPlatform::IndexedVersion& file)
{
    const QUrl url(file.downloadUrl);
    const auto hash = QByteArray::fromHex(file.hash.toLatin1());
    const qsizetype size = file.hashType == "sha512" ? 64 : file.hashType == "sha1" ? 20 : 0;
    return url.scheme() == "https" && url.host() == "cdn.modrinth.com" && url.userInfo().isEmpty() &&
           !file.fileId.toString().isEmpty() && file.fileName.endsWith(".mrpack", Qt::CaseInsensitive) &&
           size > 0 && hash.size() == size && file.hash.size() == size * 2;
}

}  // namespace

std::optional<Recommendation> recommend(const ModPlatform::IndexedPack& project,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters)
{
    if (project.addonId.toString().isEmpty())
        return {};
    const ModPlatform::IndexedVersion* best = nullptr;
    for (const auto& file : versions) {
        if (!usableFile(file) || file.addonId != project.addonId || file.mcVersion.isEmpty() ||
            (!filters.version.isEmpty() && !file.mcVersion.contains(filters.version)) ||
            (filters.loader != 0U && !(file.loaders & filters.loader)))
            continue;
        if (!best || file.date > best->date)
            best = &file;
    }
    if (!best)
        return {};

    const auto loaders = ModPlatform::modLoaderTypesToList(filters.loader);
    const auto loader = loaders.isEmpty() ? QString() : ModPlatform::getModLoaderAsString(loaders.first());
    Recommendation result{ project, *best, {}, filters.version, loader };
    for (const auto& tag : filters.preferences) {
        if (project.categoryIds.contains(tag) && !result.matchedPreferences.contains(tag))
            result.matchedPreferences << tag;
    }
    return result;
}

void Catalog::cancel()
{
    if (!m_job)
        return;
    disconnect(m_job.get(), nullptr, this, nullptr);
    m_job->abort();
    m_job.reset();
}

void Catalog::search(const Filters& filters, int offset)
{
    cancel();
    ResourceAPI::SearchArgs args{};
    args.type = ModPlatform::ResourceType::Modpack;
    args.offset = offset;
    args.anyCategoryIds = filters.preferences;
    if (!filters.version.isEmpty())
        args.versions = std::vector<Version>{ Version(filters.version) };
    if (filters.loader != 0U)
        args.loaders = filters.loader;
    const auto [request, parse] = ModrinthAPI::get().searchProjects(args);
    const auto entry = entryFor(request.url);
    m_job = makeShared<NetJob>(tr("Поиск сборок Modrinth"), APPLICATION->network());
    m_job->setAskRetry(false);
    m_job->addNetAction(Net::ApiRequest::makeCached(request.url, entry));
    connect(m_job.get(), &Task::failed, this, &Catalog::failed);
    connect(m_job.get(), &Task::succeeded, this, [this, entry, parse, filters] {
        auto projects = parse(readEntry(entry));
        if (!projects) {
            emit failed(tr("Не удалось прочитать ответ Modrinth."));
            return;
        }

        // A separate event avoids destroying a job during its own signal delivery.
        QTimer::singleShot(0, this, [this, projects = std::move(*projects), filters, previous = m_job.toWeakRef()] {
            if (m_job && previous.lock() == m_job)
                verify(projects, filters);
        });
    });
    m_job->start();
}

void Catalog::verify(const QList<ModPlatform::IndexedPack>& projects, const Filters& filters)
{
    const bool more = projects.size() == ResourceAPI::SearchPageSize;
    if (projects.isEmpty()) {
        emit pageReady({}, more, false);
        return;
    }

    struct Pending {
        ModPlatform::IndexedPack project;
        Net::RPC::Spec<QList<ModPlatform::IndexedVersion>>::second_type parse;
        MetaEntryPtr entry;
        Net::Request::Ptr action;
    };

    QList<Pending> pending;
    m_job = makeShared<NetJob>(tr("Проверка версий сборок"), APPLICATION->network(), 4);
    m_job->setAskRetry(false);
    for (const auto& project : projects) {
        ResourceAPI::VersionSearchArgs args{};
        args.pack = std::make_shared<ModPlatform::IndexedPack>(project);
        args.resourceType = ModPlatform::ResourceType::Modpack;
        if (!filters.version.isEmpty())
            args.mcVersions = std::vector<Version>{ Version(filters.version) };
        if (filters.loader != 0U)
            args.loaders = filters.loader;
        auto [request, parse] = ModrinthAPI::get().discoverVersions(args);
        auto entry = entryFor(request.url);
        auto action = Net::ApiRequest::makeCached(request.url, entry);
        m_job->addNetAction(action);
        pending.push_back({ project, std::move(parse), std::move(entry), std::move(action) });
    }
    connect(m_job.get(), &Task::finished, this, [this, pending = std::move(pending), filters, more] {
        bool incomplete = false;
        int checked = 0;
        QList<Recommendation> results;
        for (const auto& item : pending) {
            if (!item.action->wasSuccessful()) {
                incomplete = true;
                continue;
            }
            const auto files = item.parse(readEntry(item.entry));
            if (!files) {
                incomplete = true;
                continue;
            }
            ++checked;
            if (auto match = recommend(item.project, *files, filters))
                results.push_back(std::move(*match));
        }
        if (checked == 0) {
            emit failed(tr("Не удалось проверить версии сборок Modrinth."));
            return;
        }
        std::stable_sort(results.begin(), results.end(),
                         [](const auto& a, const auto& b) { return a.matchedPreferences.size() > b.matchedPreferences.size(); });
        emit pageReady(results, more, incomplete);
    });
    m_job->start();
}

}  // namespace Discover
