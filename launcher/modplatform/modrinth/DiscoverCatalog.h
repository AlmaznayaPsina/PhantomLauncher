// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-11.
#pragma once

#include <QObject>
#include <QHash>

#include "modplatform/ResourceAPI.h"

namespace Discover {

struct PackComposition {
    QString minecraft;
    QString loader;
    int requiredMods = 0;
    int optionalMods = 0;
    bool bundledMods = false;
    bool bundledDataPacks = false;
};

struct MemoryCalibration {
    QString minecraft;
    QString loader;
    int lowestModCount;
    int highestModCount;
    bool bundledMods;
    bool bundledDataPacks;
    int minimumMiB;
    int recommendedMiB;
};

std::optional<QPair<int, int>> memoryEstimate(const PackComposition& pack, const QList<MemoryCalibration>& measurements);
std::optional<PackComposition> readComposition(const QByteArray& manifest, const QStringList& bundledPaths);
std::optional<PackComposition> loadComposition(const QString& path);
bool saveComposition(const QString& path, const PackComposition& pack);
void recordComposition(const QString& hash, const QString& manifestPath, const QString& extractedRoot);

struct Filters {
    QString version;
    ModPlatform::ModLoaderTypes loader;
    QStringList preferences;
};

struct Recommendation {
    ModPlatform::IndexedPack project;
    ModPlatform::IndexedVersion file;
    QStringList matchedPreferences;
    QString requestedVersion;
    QString requestedLoader;
    QHash<QString, QString> authorEvidence;
    QString authorMemory;
    QString authorMemoryAmount;
    std::optional<PackComposition> composition;
    std::optional<QPair<int, int>> estimatedMemoryMiB;
};

std::optional<Recommendation> recommend(const ModPlatform::IndexedPack& project,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters,
                                        const QString& authorBody = {},
                                        const std::optional<PackComposition>& composition = {});

class Catalog : public QObject {
    Q_OBJECT

   public:
    explicit Catalog(QObject* parent = nullptr) : QObject(parent) {}
    ~Catalog() override { cancel(); }
    virtual void search(const Filters& filters, int offset);
    virtual void cancel();

   signals:
    void pageReady(const QList<Discover::Recommendation>& results, bool hasNextPage, bool incomplete);
    void failed(const QString& message);

   private:
    void verify(const QList<ModPlatform::IndexedPack>& projects, const Filters& filters);
    NetJob::Ptr m_job;
};

}  // namespace Discover
