// SPDX-License-Identifier: GPL-3.0-only
// Modified by Phantom Launcher on 2026-12-13.
#pragma once

#include <QObject>
#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QUrl>
#include <tuple>
#include <atomic>
#include <memory>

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

struct Hardware {
    int totalMiB = 0;
    int javaMiB = 0;
    int videoMiB = 0;
    QString cpu;
    QString gpu;
    bool operator==(const Hardware&) const = default;
};

enum class Order { Relevance, Downloads, Updated };

struct Filters {
    QString version;
    ModPlatform::ModLoaderTypes loader;
    QStringList preferences;
    Hardware hardware;
    QString text;
    Order order = Order::Relevance;
    bool operator==(const Filters&) const = default;
};

enum class RelevanceTier { Unrelated, Partial, Recommended, Browse };

struct Relevance {
    RelevanceTier tier = RelevanceTier::Browse;
    int weighted = 0;
    int support = 0;
    int coverage = 0;
    qint64 sortKey = 0;

    auto score() const { return std::tuple(tier, sortKey, support, weighted, coverage); }
};

struct SearchRoute {
    QString query;
    QStringList categories;
    bool recentlyUpdated = false;
    bool operator==(const SearchRoute&) const = default;
};

struct CurseForgeSearch {
    QString text;
    QString version;
    QStringList loaderIds;
    QStringList categories;
    QHash<QString, QString> categoryByPreference;
    QHash<QString, QString> termByPreference;

    QStringList omitted(const QStringList& preferences) const;
    QUrl url() const;
};

CurseForgeSearch thematicSearch(const Filters& filters, bool refined);
QUrl externalSearch(const Filters& filters, bool google = false);
QList<SearchRoute> searchPlan(const Filters& filters);
int candidatesPerRoute(qsizetype routeCount);

struct GalleryImage {
    QUrl thumbnail;
    QUrl original;
    QString caption;
};

struct ProjectDetails {
    QString body;
    QList<GalleryImage> gallery;
};

ProjectDetails readProjectDetails(const QJsonObject& project);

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
    Relevance relevance;
    QStringList relatedThemes;
    QStringList contradicted;
    QStringList unknown;
    Hardware requirements;
    QStringList hardwareNotes;
    std::optional<ProjectDetails> details;
    QList<ModPlatform::IndexedVersion> compatibleVersions;
    QHash<QString, QString> authorFacts;
    QStringList confirmedPreferences;
    QHash<QString, QString> hints;
};

Recommendation assessProject(const ModPlatform::IndexedPack& project, const Filters& filters, const QString& authorBody = {});
void shortlist(QList<Recommendation>& candidates, const Filters& filters);
void sortRecommendations(QList<Recommendation>& results);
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
    void progress(const QString& message);
    void failed(const QString& message);

   protected:
    virtual void searchRound(const Filters& filters, int offset);
    void finishRound(QList<Recommendation> results, const Filters& filters, bool more, bool incomplete);

   private:
    void failRound(const QString& message);
    void publishResults(bool more, bool incomplete);
    void describe(const QList<ModPlatform::IndexedPack>& projects, const Filters& filters, bool more, bool incomplete);
    void verify(QList<Recommendation> candidates, const Filters& filters, bool more, bool incomplete);
    NetJob::Ptr m_job;
    std::optional<Filters> m_running;
    int m_requestedOffset = 0;
    QSet<QString> m_inspected;
    QSet<QString> m_pendingInspected;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QSet<QString> m_publishedProjects;
    QSet<QString> m_batchProjects;
    QList<Recommendation> m_batch;
    QList<Recommendation> m_remaining;
    QList<Recommendation> m_pendingRemaining;
    bool m_remoteMore = false;
    int m_nextOffset = 0;
    int m_roundOffset = 0;
    int m_expansions = 0;
    bool m_incomplete = false;
    quint64 m_searchGeneration = 0;
};

}  // namespace Discover
