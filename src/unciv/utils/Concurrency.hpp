#pragma once

#include <atomic>
#include <concepts>
#include <condition_variable>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::utils {

// Mirrors java.util.concurrent.CancellationException used for coroutine cancellation control flow.
class CancellationException : public std::runtime_error {
public:
    explicit CancellationException(const std::string& message = "Coroutine was cancelled")
        : std::runtime_error(message) {}
};

using UncaughtThrowableHandler = std::function<void(std::exception_ptr)>;

class CoroutineContext;
class CoroutineDispatcher;
class CoroutineScope;
class Job;

// Concept accepting either a scope-aware callable (CoroutineScope&) or a zero-argument callable ().
template <typename Fn>
concept CoroutineBlock = std::invocable<Fn&, CoroutineScope&> || std::invocable<Fn&>;

namespace detail {

template <typename Fn>
struct CoroutineBlockResult {
    static auto deduce() {
        if constexpr (std::invocable<Fn&, CoroutineScope&>) {
            return std::type_identity<std::invoke_result_t<Fn&, CoroutineScope&>>{};
        } else {
            return std::type_identity<std::invoke_result_t<Fn&>>{};
        }
    }
    using type = typename decltype(deduce())::type;
};

template <typename Fn>
using CoroutineBlockResult_t = typename CoroutineBlockResult<Fn>::type;

template <typename Fn>
decltype(auto) invokeCoroutineBlock(Fn& fn, CoroutineScope& scope) {
    if constexpr (std::invocable<Fn&, CoroutineScope&>) {
        return std::invoke(fn, scope);
    } else {
        return std::invoke(fn);
    }
}

template <typename Fn>
std::function<void(CoroutineScope&)> toVoidScopeBlock(Fn&& fn) {
    using Decayed = std::decay_t<Fn>;
    return [callable = std::make_shared<Decayed>(std::forward<Fn>(fn))](CoroutineScope& scope) mutable {
        invokeCoroutineBlock(*callable, scope);
    };
}

} // namespace detail

// Cancellable, joinable handle to an asynchronous coroutine task, mirroring kotlinx.coroutines.Job.
class Job {
public:
    Job() = default;

    // Creates a new active job, optionally linked as a child of parent.
    static Job create(const Job& parent = Job());

    bool isValid() const { return state_ != nullptr; }
    explicit operator bool() const { return isValid(); }

    bool isActive() const;
    bool isCompleted() const;
    bool isCancelled() const;
    std::optional<CancellationException> cancellationCause() const;

    void ensureActive() const;
    void cancel(std::optional<CancellationException> cause = std::nullopt) const;
    void cancel(const std::string& message) const;
    void join() const;
    void joinChildren() const;
    void invokeOnCompletion(std::function<void(std::optional<CancellationException>)> handler) const;

    // Marks this job as completed (wakes joiners and runs completion callbacks).
    void markCompleted() const;

    bool operator==(const Job& other) const { return state_ == other.state_; }
    bool operator!=(const Job& other) const { return state_ != other.state_; }

private:
    struct State;
    explicit Job(std::shared_ptr<State> state) : state_(std::move(state)) {}
    void attachChild(const Job& child) const;

    std::shared_ptr<State> state_;
};

// Abstract dispatcher interface mirroring kotlinx.coroutines.CoroutineDispatcher.
class CoroutineDispatcher {
public:
    virtual ~CoroutineDispatcher() = default;
    virtual void dispatch(const CoroutineContext& context, std::function<void()> block) = 0;
    virtual bool isGLDispatcher() const { return false; }
};

// Context carrying dispatcher, optional coroutine name, and Job, mirroring kotlin.coroutines.CoroutineContext.
class CoroutineContext {
public:
    CoroutineContext() = default;
    explicit CoroutineContext(std::shared_ptr<CoroutineDispatcher> dispatcher,
                              std::optional<std::string> name = std::nullopt,
                              Job job = Job());

    std::shared_ptr<CoroutineDispatcher> dispatcher() const { return dispatcher_; }
    const std::optional<std::string>& name() const { return name_; }
    const Job& job() const { return job_; }

    CoroutineContext withName(std::optional<std::string_view> newName) const;
    CoroutineContext withDispatcher(std::shared_ptr<CoroutineDispatcher> newDispatcher) const;
    CoroutineContext withJob(Job newJob) const;

    void cancel(std::optional<CancellationException> cause = std::nullopt) const;
    void cancel(const std::string& message) const;
    bool isActive() const;
    void ensureActive() const;

private:
    std::shared_ptr<CoroutineDispatcher> dispatcher_;
    std::optional<std::string> name_;
    Job job_;
};

/**
 * Wraps the active set of dispatchers, ensuring they are alive when used.
 *
 * stopThreadPools() shuts down worker pools for clean shutdown/pause, while subsequent
 * accesses lazily recreate the thread pools to match Android/desktop lifecycle recovery.
 */
class Dispatcher {
public:
    // Runs coroutines on a daemon thread pool.
    static std::shared_ptr<CoroutineDispatcher> DAEMON();

    // Runs coroutines on a non-daemon thread pool.
    static std::shared_ptr<CoroutineDispatcher> NON_DAEMON();

    // Runs coroutines on the GDX GL thread via Gdx::app().postRunnable().
    static std::shared_ptr<CoroutineDispatcher> GL();

    // Stops all active thread pool executors.
    static void stopThreadPools();

    // Returns true if the current dispatcher set has no running executors.
    static bool isStopped();

    // Lifecycle hooks for the GDX GLDispatcher (mirroring com.badlogic.gdx.LifecycleListener).
    static void notifyGLPause();
    static void notifyGLResume();
    static void notifyGLDispose();
};

// Mirrors kotlinx.coroutines.CoroutineScope along with Unciv's launch* extension functions.
class CoroutineScope {
public:
    CoroutineScope();
    explicit CoroutineScope(std::shared_ptr<CoroutineDispatcher> dispatcher);
    explicit CoroutineScope(CoroutineContext context);

    const CoroutineContext& coroutineContext() const { return context_; }
    bool isActive() const { return context_.isActive(); }
    void ensureActive() const { context_.ensureActive(); }
    void cancel(const std::string& message = "CoroutineScope cancelled") const {
        context_.cancel(message);
    }

    // Launches a crash-handling coroutine on the given context.
    template <CoroutineBlock Fn>
    Job launchCrashHandling(const CoroutineContext& context,
                            std::optional<std::string_view> name,
                            Fn&& block) const {
        return launchCrashHandlingImpl(context, name, detail::toVoidScopeBlock(std::forward<Fn>(block)));
    }

    template <CoroutineBlock Fn>
    Job launchCrashHandling(const CoroutineContext& context, Fn&& block) const {
        return launchCrashHandlingImpl(context, std::nullopt, detail::toVoidScopeBlock(std::forward<Fn>(block)));
    }

    // Launches on the daemon thread pool.
    template <CoroutineBlock Fn>
    Job launchOnThreadPool(std::optional<std::string_view> name, Fn&& block) const {
        return launchCrashHandling(CoroutineContext(Dispatcher::DAEMON()), name, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    Job launchOnThreadPool(Fn&& block) const {
        return launchOnThreadPool(std::nullopt, std::forward<Fn>(block));
    }

    // Launches on the non-daemon thread pool.
    template <CoroutineBlock Fn>
    Job launchOnNonDaemonThreadPool(std::optional<std::string_view> name, Fn&& block) const {
        return launchCrashHandling(CoroutineContext(Dispatcher::NON_DAEMON()), name, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    Job launchOnNonDaemonThreadPool(Fn&& block) const {
        return launchOnNonDaemonThreadPool(std::nullopt, std::forward<Fn>(block));
    }

    // Launches on the GDX GL thread.
    template <CoroutineBlock Fn>
    Job launchOnGLThread(std::optional<std::string_view> name, Fn&& block) const {
        return launchCrashHandling(CoroutineContext(Dispatcher::GL()), name, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    Job launchOnGLThread(Fn&& block) const {
        return launchOnGLThread(std::nullopt, std::forward<Fn>(block));
    }

private:
    Job launchCrashHandlingImpl(const CoroutineContext& context,
                                std::optional<std::string_view> name,
                                std::function<void(CoroutineScope&)> block) const;

    CoroutineContext context_;
};

// Wraps a void callable so any uncaught exception is routed to Concurrency::handleUncaughtThrowable.
std::function<void()> wrapCrashHandlingUnit(std::function<void()> fn);

/**
 * Central concurrency facade mirroring com.unciv.utils.Concurrency.
 *
 * All run* / launch* methods automatically catch uncaught exceptions and route them
 * through handleUncaughtThrowable() (ignoring CancellationException).
 */
class Concurrency {
public:
    // Registers the global uncaught exception handler (typically set by UncivGame on startup).
    static void setUncaughtThrowableHandler(UncaughtThrowableHandler handler);
    static UncaughtThrowableHandler getUncaughtThrowableHandler();
    static void handleUncaughtThrowable(std::exception_ptr ex);

    // Tracks which thread acts as the GDX GL/main thread (prevents self-deadlock in withGLContext).
    static void setGLThreadId(std::thread::id id);
    static std::thread::id getGLThreadId();
    static bool isOnGLThread();

    // Runs block on the given context (NON_DAEMON by default) and blocks until it and its child jobs finish.
    // Returns std::optional<T> (std::nullopt on uncaught exception) for non-void T, or bool for void.
    template <CoroutineBlock Fn>
    static auto runBlocking(std::optional<std::string_view> name,
                            const CoroutineContext& context,
                            Fn&& block) {
        using RawResult = detail::CoroutineBlockResult_t<Fn>;
        const CoroutineContext resolvedContext =
            (context.dispatcher() ? context : context.withDispatcher(Dispatcher::NON_DAEMON()))
                .withName(name);
        const Job blockingJob = Job::create(resolvedContext.job());
        const CoroutineContext scopedContext = resolvedContext.withJob(blockingJob);

        auto dispatcher = scopedContext.dispatcher();
        const bool runDirectly =
            !dispatcher ||
            (dispatcher->isGLDispatcher() && (isSingleThreadedPlatform() || isOnGLThread()));

        if constexpr (std::is_void_v<RawResult>) {
            if (runDirectly) {
                bool ok = true;
                CoroutineScope scope(scopedContext);
                try {
                    detail::invokeCoroutineBlock(block, scope);
                } catch (...) {
                    handleUncaughtThrowable(std::current_exception());
                    ok = false;
                }
                blockingJob.joinChildren();
                blockingJob.markCompleted();
                return ok;
            }

            auto promise = std::make_shared<std::promise<bool>>();
            auto future = promise->get_future();
            using Decayed = std::decay_t<Fn>;
            auto callable = std::make_shared<Decayed>(std::forward<Fn>(block));

            dispatcher->dispatch(scopedContext, [scopedContext, blockingJob, promise, callable]() mutable {
                bool ok = true;
                CoroutineScope scope(scopedContext);
                try {
                    blockingJob.ensureActive();
                    detail::invokeCoroutineBlock(*callable, scope);
                } catch (...) {
                    handleUncaughtThrowable(std::current_exception());
                    ok = false;
                }
                blockingJob.joinChildren();
                blockingJob.markCompleted();
                promise->set_value(ok);
            });

            return future.get();
        } else {
            using Result = std::decay_t<RawResult>;
            if (runDirectly) {
                std::optional<Result> out;
                CoroutineScope scope(scopedContext);
                try {
                    out.emplace(detail::invokeCoroutineBlock(block, scope));
                } catch (...) {
                    handleUncaughtThrowable(std::current_exception());
                    out.reset();
                }
                blockingJob.joinChildren();
                blockingJob.markCompleted();
                return out;
            }

            auto promise = std::make_shared<std::promise<std::optional<Result>>>();
            auto future = promise->get_future();
            using Decayed = std::decay_t<Fn>;
            auto callable = std::make_shared<Decayed>(std::forward<Fn>(block));

            dispatcher->dispatch(scopedContext, [scopedContext, blockingJob, promise, callable]() mutable {
                std::optional<Result> out;
                CoroutineScope scope(scopedContext);
                try {
                    blockingJob.ensureActive();
                    out.emplace(detail::invokeCoroutineBlock(*callable, scope));
                } catch (...) {
                    handleUncaughtThrowable(std::current_exception());
                    out.reset();
                }
                blockingJob.joinChildren();
                blockingJob.markCompleted();
                promise->set_value(std::move(out));
            });

            return future.get();
        }
    }

    template <CoroutineBlock Fn>
    static auto runBlocking(const CoroutineContext& context, Fn&& block) {
        return runBlocking(std::nullopt, context, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static auto runBlocking(std::optional<std::string_view> name, Fn&& block) {
        return runBlocking(name, CoroutineContext(Dispatcher::NON_DAEMON()), std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static auto runBlocking(Fn&& block) {
        return runBlocking(std::nullopt, CoroutineContext(Dispatcher::NON_DAEMON()), std::forward<Fn>(block));
    }

    // Executes functions concurrently on the non-daemon thread pool (or sequentially if parallelize == false).
    static void parallelize(const std::vector<std::function<void()>>& functions, bool parallelize = true);

    // Non-blocking launch on the provided scope (defaults to Dispatcher::DAEMON()).
    template <CoroutineBlock Fn>
    static Job run(std::optional<std::string_view> name, const CoroutineScope& scope, Fn&& block) {
        return scope.launchCrashHandling(scope.coroutineContext(), name, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static Job run(const CoroutineScope& scope, Fn&& block) {
        return run(std::nullopt, scope, std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static Job run(std::optional<std::string_view> name, Fn&& block) {
        return run(name, CoroutineScope(Dispatcher::DAEMON()), std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static Job run(Fn&& block) {
        return run(std::nullopt, CoroutineScope(Dispatcher::DAEMON()), std::forward<Fn>(block));
    }

    // Non-blocking launch on the non-daemon thread pool (for work that should always finish, e.g. saving).
    template <CoroutineBlock Fn>
    static Job runOnNonDaemonThreadPool(std::optional<std::string_view> name, Fn&& block) {
        return run(name, CoroutineScope(Dispatcher::NON_DAEMON()), std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static Job runOnNonDaemonThreadPool(Fn&& block) {
        return runOnNonDaemonThreadPool(std::nullopt, std::forward<Fn>(block));
    }

    // Non-blocking launch on the GDX GL thread (for all GDX UI manipulation).
    template <CoroutineBlock Fn>
    static Job runOnGLThread(std::optional<std::string_view> name, Fn&& block) {
        return run(name, CoroutineScope(Dispatcher::GL()), std::forward<Fn>(block));
    }

    template <CoroutineBlock Fn>
    static Job runOnGLThread(Fn&& block) {
        return runOnGLThread(std::nullopt, std::forward<Fn>(block));
    }

    // Must only be called in UncivGame::dispose() to stop worker threads cleanly.
    static void stopThreadPools();

    // True when running on single-threaded Emscripten (no pthreads).
    static bool isSingleThreadedPlatform();
};

// Free-function mirrors of Kotlin CoroutineScope extension functions.
template <CoroutineBlock Fn>
inline Job launchCrashHandling(const CoroutineScope& scope,
                               const CoroutineContext& context,
                               std::optional<std::string_view> name,
                               Fn&& block) {
    return scope.launchCrashHandling(context, name, std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchCrashHandling(const CoroutineScope& scope,
                               const CoroutineContext& context,
                               Fn&& block) {
    return scope.launchCrashHandling(context, std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnThreadPool(const CoroutineScope& scope,
                              std::optional<std::string_view> name,
                              Fn&& block) {
    return scope.launchOnThreadPool(name, std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnThreadPool(const CoroutineScope& scope, Fn&& block) {
    return scope.launchOnThreadPool(std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnNonDaemonThreadPool(const CoroutineScope& scope,
                                       std::optional<std::string_view> name,
                                       Fn&& block) {
    return scope.launchOnNonDaemonThreadPool(name, std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnNonDaemonThreadPool(const CoroutineScope& scope, Fn&& block) {
    return scope.launchOnNonDaemonThreadPool(std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnGLThread(const CoroutineScope& scope,
                            std::optional<std::string_view> name,
                            Fn&& block) {
    return scope.launchOnGLThread(name, std::forward<Fn>(block));
}

template <CoroutineBlock Fn>
inline Job launchOnGLThread(const CoroutineScope& scope, Fn&& block) {
    return scope.launchOnGLThread(std::forward<Fn>(block));
}

// Switches execution to context, awaits completion, and returns the result (propagating exceptions).
template <CoroutineBlock Fn>
inline auto withContext(const CoroutineContext& context, Fn&& block)
    -> detail::CoroutineBlockResult_t<Fn> {
    using Result = detail::CoroutineBlockResult_t<Fn>;
    using PromiseType = std::conditional_t<
        std::is_void_v<Result>,
        void,
        std::conditional_t<std::is_reference_v<Result>, Result, std::remove_cv_t<Result>>>;

    auto dispatcher = context.dispatcher();
    const Job ctxJob = Job::create(context.job());
    const CoroutineContext ctx = context.withJob(ctxJob);

    const bool runDirectly =
        !dispatcher ||
        (dispatcher->isGLDispatcher() &&
         (Concurrency::isSingleThreadedPlatform() || Concurrency::isOnGLThread()));

    if (runDirectly) {
        CoroutineScope scope(ctx);
        struct CompleteGuard {
            Job job;
            ~CompleteGuard() {
                job.joinChildren();
                job.markCompleted();
            }
        } guard{ctxJob};
        ctxJob.ensureActive();
        return detail::invokeCoroutineBlock(block, scope);
    }

    auto promise = std::make_shared<std::promise<PromiseType>>();
    auto future = promise->get_future();
    using Decayed = std::decay_t<Fn>;
    auto callable = std::make_shared<Decayed>(std::forward<Fn>(block));

    dispatcher->dispatch(ctx, [ctx, ctxJob, promise, callable]() mutable {
        CoroutineScope scope(ctx);
        try {
            ctxJob.ensureActive();
            if constexpr (std::is_void_v<Result>) {
                detail::invokeCoroutineBlock(*callable, scope);
                ctxJob.joinChildren();
                ctxJob.markCompleted();
                promise->set_value();
            } else if constexpr (std::is_reference_v<Result>) {
                Result ref = detail::invokeCoroutineBlock(*callable, scope);
                ctxJob.joinChildren();
                ctxJob.markCompleted();
                promise->set_value(ref);
            } else {
                std::remove_cv_t<Result> value = detail::invokeCoroutineBlock(*callable, scope);
                ctxJob.joinChildren();
                ctxJob.markCompleted();
                promise->set_value(std::move(value));
            }
        } catch (...) {
            ctxJob.joinChildren();
            ctxJob.markCompleted();
            promise->set_exception(std::current_exception());
        }
    });

    return future.get();
}

// Switches execution to dispatcher, awaits completion, and returns the result (propagating exceptions).
template <CoroutineBlock Fn>
inline auto withContext(std::shared_ptr<CoroutineDispatcher> dispatcher, Fn&& block)
    -> detail::CoroutineBlockResult_t<Fn> {
    return withContext(CoroutineContext(std::move(dispatcher)), std::forward<Fn>(block));
}

// Runs block on the daemon thread pool and returns its result.
template <CoroutineBlock Fn>
inline auto withThreadPoolContext(Fn&& block) -> detail::CoroutineBlockResult_t<Fn> {
    return withContext(Dispatcher::DAEMON(), std::forward<Fn>(block));
}

// Runs block on the non-daemon thread pool and returns its result.
template <CoroutineBlock Fn>
inline auto withNonDaemonThreadPoolContext(Fn&& block) -> detail::CoroutineBlockResult_t<Fn> {
    return withContext(Dispatcher::NON_DAEMON(), std::forward<Fn>(block));
}

// Runs block on the GDX GL thread and returns its result.
template <CoroutineBlock Fn>
inline auto withGLContext(Fn&& block) -> detail::CoroutineBlockResult_t<Fn> {
    return withContext(Dispatcher::GL(), std::forward<Fn>(block));
}

} // namespace unciv::utils
