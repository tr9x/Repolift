/*
 * RepoLift — tiny helper to run heavy work in the global thread pool (QtConcurrent).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QtConcurrent>

#include <type_traits>
#include <utility>

namespace rl {

/// Runs `work` (no arguments, returns a copyable value) in a worker thread and delivers the
/// result to `done` in the thread of `context`. When `context` is destroyed first, the result
/// is dropped silently.
template <typename Work, typename Done>
void runAsync(QObject* context, Work work, Done done)
{
    using Result = std::invoke_result_t<Work&>;
    auto* watcher = new QFutureWatcher<Result>(context);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, context,
                     [watcher, done = std::move(done)]() mutable {
                         done(watcher->result());
                         watcher->deleteLater();
                     });
    watcher->setFuture(QtConcurrent::run(std::move(work)));
}

} // namespace rl
