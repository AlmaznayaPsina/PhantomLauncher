// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>

#include "modplatform/ResourceAPI.h"

namespace Discover {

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
};

std::optional<Recommendation> recommend(const ModPlatform::IndexedPack& project,
                                        const QList<ModPlatform::IndexedVersion>& versions,
                                        const Filters& filters);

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
