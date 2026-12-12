// Modified by Phantom Launcher on 2026-12-12.
#include "LibrariesTask.h"
#include <algorithm>
#include <QFileInfo>

#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"

#include "Application.h"

LibrariesTask::LibrariesTask(MinecraftInstance* inst, bool repairOnly) : m_repairOnly(repairOnly)
{
    m_inst = inst;
}

void LibrariesTask::executeTask()
{
    setStatus(tr("Downloading required library files..."));
    qDebug() << m_inst->name() << ": downloading libraries";
    MinecraftInstance* inst = (MinecraftInstance*)m_inst;

    // Build a list of URLs that will need to be downloaded.
    auto components = inst->getPackProfile();
    auto profile = components->getProfile();

    NetJob::Ptr job{ new NetJob(tr("Libraries for instance %1").arg(inst->name()), APPLICATION->network()) };
    downloadJob.reset(job);

    auto metacache = APPLICATION->metacache();

    auto processArtifactPool = [this, inst, metacache](const QList<LibraryPtr>& pool, QStringList& errors, const QString& localPath) {
        for (auto lib : pool) {
            if (!lib) {
                emitFailed(tr("Null jar is specified in the metadata, aborting."));
                return false;
            }
            if (m_repairOnly) {
                QStringList files, native32, native64;
                const auto context = inst->runtimeContext();
                lib->getApplicableFiles(context, files, files, native32, native64, localPath);
                if (context.javaArchitecture == "64")
                    files.append(native64);
                else if (context.javaArchitecture == "32")
                    files.append(native32);
                if (filesPresent(files))
                    continue;
            }
            auto dls = lib->getDownloads(inst->runtimeContext(), metacache, errors, localPath);
            for (auto dl : dls) {
                downloadJob->addNetAction(dl);
            }
        }
        return true;
    };

    QStringList failedLocalLibraries;
    QList<LibraryPtr> libArtifactPool;
    libArtifactPool.append(profile->getLibraries());
    libArtifactPool.append(profile->getNativeLibraries());
    // Local recovery never requests the game client or installer artifacts.
    if (!m_repairOnly) {
        libArtifactPool.append(profile->getMavenFiles());
        for (const auto& agent : profile->getAgents())
            libArtifactPool.append(agent.library);
        libArtifactPool.append(profile->getMainJar());
    }
    if (!processArtifactPool(libArtifactPool, failedLocalLibraries, inst->getLocalLibraryPath()))
        return;

    QStringList failedLocalJarMods;
    if (!m_repairOnly && !processArtifactPool(profile->getJarMods(), failedLocalJarMods, inst->jarModsDir()))
        return;

    if (!failedLocalJarMods.empty() || !failedLocalLibraries.empty()) {
        downloadJob.reset();
        QString failed_all = (failedLocalLibraries + failedLocalJarMods).join("\n");
        emitFailed(tr("Some artifacts marked as 'local' are missing their files:\n%1\n\nYou need to either add the files, or removed the "
                      "packages that require them.\nYou'll have to correct this problem manually.")
                       .arg(failed_all));
        return;
    }

    if (job->size() == 0) {
        verifyFiles();
        return;
    }
    connect(downloadJob.get(), &NetJob::succeeded, this, &LibrariesTask::verifyFiles);
    connect(downloadJob.get(), &NetJob::failed, this, &LibrariesTask::jarlibFailed);
    connect(downloadJob.get(), &NetJob::aborted, this, &LibrariesTask::emitAborted);
    connect(downloadJob.get(), &NetJob::progress, this, &LibrariesTask::progress);
    connect(downloadJob.get(), &NetJob::stepProgress, this, &LibrariesTask::propagateStepProgress);

    downloadJob->start();
}

bool LibrariesTask::filesPresent(const QStringList& paths)
{
    return std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
        const QFileInfo file(path);
        return file.isFile() && file.size() > 0;
    });
}

void LibrariesTask::verifyFiles()
{
    const auto profile = m_inst->getPackProfile()->getProfile();
    QStringList files;
    profile->getLibraryFiles(m_inst->runtimeContext(), files, files, m_inst->getLocalLibraryPath(), m_inst->binRoot(), false);
    for (const auto& path : files) {
        const QFileInfo file(path);
        if (!file.isFile() || file.size() <= 0) {
            emitFailed(tr("Missing required game file: %1").arg(path));
            return;
        }
    }
    emitSucceeded();
}

bool LibrariesTask::canAbort() const
{
    return true;
}

void LibrariesTask::jarlibFailed(QString reason)
{
    emitFailed(tr("Game update failed: it was impossible to fetch the required libraries.\nReason:\n%1").arg(reason));
}

bool LibrariesTask::abort()
{
    if (downloadJob) {
        return downloadJob->abort();
    } else {
        qWarning() << "Prematurely aborted LibrariesTask";
    }
    return true;
}
