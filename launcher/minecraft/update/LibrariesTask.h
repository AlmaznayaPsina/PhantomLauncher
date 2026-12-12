// Modified by Phantom Launcher on 2026-12-12.
#pragma once
#include "net/NetJob.h"
#include "tasks/Task.h"
class MinecraftInstance;

class LibrariesTask : public Task {
    Q_OBJECT
   public:
    LibrariesTask(MinecraftInstance* inst, bool repairOnly = false);
    virtual ~LibrariesTask() = default;

    void executeTask() override;
    static bool filesPresent(const QStringList& paths);

    bool canAbort() const override;

   private slots:
    void jarlibFailed(QString reason);

   public slots:
    bool abort() override;

   private:
    void verifyFiles();
    bool m_repairOnly;
    MinecraftInstance* m_inst;
    NetJob::Ptr downloadJob;
};
