// Modified by Phantom Launcher on 2026-12-25.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tasks/Task.h"

namespace CatalogRequest {
// Each operation belongs to a source, search or selected project. Disconnect
// before aborting: Request::abort can synchronously emit finished().
template<typename Callback>
void run(QObject* scope, Task::Ptr task, Callback callback)
{
    auto* context = new QObject(scope);
    QObject::connect(context, &QObject::destroyed, task.get(), [ptr = task.get(), context] {
        QObject::disconnect(ptr, nullptr, context, nullptr);
        if (ptr->isRunning())
            ptr->abort();
    });
    QObject::connect(task.get(), &Task::finished, context, [context, task, callback] {
        context->deleteLater();
        callback(task->wasSuccessful());
    });
    task->start();
}

}
