#include "unciv/utils/Concurrency.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <deque>
#include <iostream>

namespace unciv::utils {

// ============================================================================
// Job::State and Job implementation
// ============================================================================

struct Job::State {
    mutable std::mutex mutex;
    mutable std::condition_variable cv;
    bool completed = false;
    bool cancelled = false;
    std::optional<CancellationException> cancelCause;
    std::vector<Job> children;
    std::vector<std::function<void(std::optional<CancellationException>)>> completionHandlers;
};

Job Job::create(const Job& parent) {
    Job job(std::make_shared<State>());
    if (parent.isValid()) {
        parent.attachChild(job);
    }
    return job;
}

void Job::attachChild(const Job& child) const {
    if (!state_ || !child.state_) return;
    std::optional<CancellationException> cancelNow;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->cancelled) {
            cancelNow = state_->cancelCause.value_or(CancellationException("Parent job was cancelled"));
        } else {
            // Prune completed children to avoid unbounded growth in long-lived scopes.
            state_->children.erase(
                std::remove_if(state_->children.begin(), state_->children.end(),
                               [](const Job& existing) { return existing.isCompleted(); }),
                state_->children.end());
            state_->children.push_back(child);
        }
    }
    if (cancelNow.has_value()) {
        child.cancel(*cancelNow);
    }
}

bool Job::isActive() const {
    if (!state_) return false;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return !state_->completed && !state_->cancelled;
}

bool Job::isCompleted() const {
    if (!state_) return true;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->completed;
}

bool Job::isCancelled() const {
    if (!state_) return false;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->cancelled;
}

std::optional<CancellationException> Job::cancellationCause() const {
    if (!state_) return std::nullopt;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->cancelCause;
}

void Job::ensureActive() const {
    if (!state_) return;
    std::optional<CancellationException> cause;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->cancelled) {
            cause = state_->cancelCause.value_or(CancellationException("Job was cancelled"));
        }
    }
    if (cause.has_value()) {
        throw *cause;
    }
}

void Job::cancel(std::optional<CancellationException> cause) const {
    if (!state_) return;
    std::vector<Job> childrenToCancel;
    const CancellationException resolvedCause =
        cause.value_or(CancellationException("Job was cancelled"));
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->completed || state_->cancelled) return;
        state_->cancelled = true;
        state_->cancelCause = resolvedCause;
        childrenToCancel = state_->children;
    }
    for (const auto& child : childrenToCancel) {
        child.cancel(resolvedCause);
    }
}

void Job::cancel(const std::string& message) const {
    cancel(CancellationException(message));
}

void Job::join() const {
    if (!state_) return;
    {
        std::unique_lock<std::mutex> lock(state_->mutex);
        state_->cv.wait(lock, [this]() { return state_->completed; });
    }
    joinChildren();
}

void Job::joinChildren() const {
    if (!state_) return;
    while (true) {
        std::vector<Job> pending;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            for (const auto& child : state_->children) {
                if (!child.isCompleted()) {
                    pending.push_back(child);
                }
            }
            if (pending.empty()) {
                state_->children.clear();
                return;
            }
        }
        for (const auto& child : pending) {
            child.join();
        }
    }
}

void Job::invokeOnCompletion(
    std::function<void(std::optional<CancellationException>)> handler) const {
    if (!handler) return;
    if (!state_) {
        handler(std::nullopt);
        return;
    }
    bool runNow = false;
    std::optional<CancellationException> cause;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->completed) {
            runNow = true;
            cause = state_->cancelCause;
        } else {
            state_->completionHandlers.push_back(std::move(handler));
        }
    }
    if (runNow) {
        handler(cause);
    }
}

void Job::markCompleted() const {
    if (!state_) return;
    std::vector<std::function<void(std::optional<CancellationException>)>> handlers;
    std::optional<CancellationException> cause;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->completed) return;
        state_->completed = true;
        cause = state_->cancelCause;
        handlers = std::move(state_->completionHandlers);
        state_->completionHandlers.clear();
    }
    state_->cv.notify_all();
    for (auto& handler : handlers) {
        if (handler) {
            try {
                handler(cause);
            } catch (...) {
                Concurrency::handleUncaughtThrowable(std::current_exception());
            }
        }
    }
}

// ============================================================================
// CoroutineContext implementation
// ============================================================================

CoroutineContext::CoroutineContext(std::shared_ptr<CoroutineDispatcher> dispatcher,
                                   std::optional<std::string> name,
                                   Job job)
    : dispatcher_(std::move(dispatcher)),
      name_(std::move(name)),
      job_(std::move(job)) {}

CoroutineContext CoroutineContext::withName(std::optional<std::string_view> newName) const {
    if (!newName.has_value()) return *this;
    CoroutineContext copy = *this;
    copy.name_ = std::string(*newName);
    return copy;
}

CoroutineContext CoroutineContext::withDispatcher(
    std::shared_ptr<CoroutineDispatcher> newDispatcher) const {
    CoroutineContext copy = *this;
    copy.dispatcher_ = std::move(newDispatcher);
    return copy;
}

CoroutineContext CoroutineContext::withJob(Job newJob) const {
    CoroutineContext copy = *this;
    copy.job_ = std::move(newJob);
    return copy;
}

void CoroutineContext::cancel(std::optional<CancellationException> cause) const {
    job_.cancel(std::move(cause));
}

void CoroutineContext::cancel(const std::string& message) const {
    job_.cancel(message);
}

bool CoroutineContext::isActive() const {
    return !job_.isValid() || job_.isActive();
}

void CoroutineContext::ensureActive() const {
    job_.ensureActive();
}

// ============================================================================
// Internal CachedThreadPool, CrashHandlingDispatcher, GLDispatcher, Dispatchers
// ============================================================================

namespace {

std::mutex& crashHandlerMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

UncaughtThrowableHandler& crashHandlerStorage() {
    static auto* handler = new UncaughtThrowableHandler();
    return *handler;
}

std::mutex& glThreadIdMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::thread::id& glThreadIdStorage() {
    static std::thread::id id = std::this_thread::get_id();
    return id;
}

// Force capture of main/GL thread ID during static initialization when possible.
[[maybe_unused]] const std::thread::id kCapturedGLThreadId = glThreadIdStorage();

// Mirrors Executors.newCachedThreadPool with named daemon/non-daemon worker threads.
// Falls back to synchronous inline execution on single-threaded Emscripten builds.
class CachedThreadPool {
public:
    CachedThreadPool(std::string threadPrefix, bool isDaemon)
        : state_(std::make_shared<PoolState>(std::move(threadPrefix), isDaemon)) {}

    ~CachedThreadPool() {
        shutdown();
    }

    CachedThreadPool(const CachedThreadPool&) = delete;
    CachedThreadPool& operator=(const CachedThreadPool&) = delete;

    void submit(std::function<void()> task) {
        if (!task) return;
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        const std::string previousName = currentThreadName();
        setCurrentThreadName(state_->threadPrefix + "0");
        struct ThreadNameRestorer {
            std::string prev;
            ~ThreadNameRestorer() { setCurrentThreadName(std::move(prev)); }
        } restorer{previousName};
        task();
#else
        std::vector<std::shared_ptr<WorkerEntry>> finishedToJoin;
        bool runInline = false;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            collectFinishedWorkersLocked(finishedToJoin);
            if (state_->stopping) {
                runInline = true;
            } else {
                state_->tasks.push_back(std::move(task));
                if (state_->idleWorkers == 0 && state_->workers.size() < state_->maxThreads) {
                    spawnWorkerLocked();
                }
            }
        }
        joinWorkers(finishedToJoin);
        if (runInline) {
            task();
        } else {
            state_->cv.notify_one();
        }
#endif
    }

    void shutdown() {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        state_->stopping = true;
#else
        std::vector<std::shared_ptr<WorkerEntry>> workersToJoin;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->stopping) return;
            state_->stopping = true;
            workersToJoin = std::move(state_->workers);
            state_->workers.clear();
        }
        state_->cv.notify_all();
        joinWorkers(workersToJoin);
#endif
    }

private:
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    struct WorkerEntry {
        std::thread thread;
        bool finished = false;
    };
#endif

    struct PoolState {
        PoolState(std::string prefix, bool daemon)
            : threadPrefix(std::move(prefix)),
              isDaemon(daemon)
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
              , maxThreads(computeMaxThreads())
#endif
        {}

#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
        static std::size_t computeMaxThreads() {
            const unsigned int hw = std::thread::hardware_concurrency();
            const std::size_t scaled = static_cast<std::size_t>(hw == 0 ? 4U : hw) * 4U;
            return std::max<std::size_t>(64U, scaled);
        }
#endif

        std::string threadPrefix;
        bool isDaemon = true;
        mutable std::mutex mutex;
        bool stopping = false;
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
        std::size_t maxThreads = 64U;
        std::condition_variable cv;
        std::deque<std::function<void()>> tasks;
        std::vector<std::shared_ptr<WorkerEntry>> workers;
        std::size_t idleWorkers = 0;
        std::size_t nextThreadNumber = 0;
#endif
    };

#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    void collectFinishedWorkersLocked(std::vector<std::shared_ptr<WorkerEntry>>& out) {
        auto it = state_->workers.begin();
        while (it != state_->workers.end()) {
            if ((*it)->finished) {
                out.push_back(std::move(*it));
                it = state_->workers.erase(it);
            } else {
                ++it;
            }
        }
    }

    static void joinWorkers(std::vector<std::shared_ptr<WorkerEntry>>& entries) {
        const std::thread::id selfId = std::this_thread::get_id();
        for (auto& entry : entries) {
            if (entry && entry->thread.joinable()) {
                if (entry->thread.get_id() == selfId) {
                    entry->thread.detach();
                } else {
                    entry->thread.join();
                }
            }
        }
    }

    void spawnWorkerLocked() {
        const std::size_t threadNum = state_->nextThreadNumber++;
        auto entry = std::make_shared<WorkerEntry>();
        auto sharedState = state_;
        entry->thread = std::thread([sharedState, entry, threadNum]() {
            setCurrentThreadName(sharedState->threadPrefix + std::to_string(threadNum));
            while (true) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(sharedState->mutex);
                    if (sharedState->tasks.empty() && !sharedState->stopping) {
                        ++sharedState->idleWorkers;
                        const bool wokeWithWork = sharedState->cv.wait_for(
                            lock,
                            std::chrono::seconds(60),
                            [&sharedState]() {
                                return sharedState->stopping || !sharedState->tasks.empty();
                            });
                        --sharedState->idleWorkers;
                        if (!wokeWithWork && sharedState->tasks.empty() && !sharedState->stopping) {
                            entry->finished = true;
                            return;
                        }
                    }
                    if (sharedState->tasks.empty()) {
                        if (sharedState->stopping) {
                            entry->finished = true;
                            return;
                        }
                        continue;
                    }
                    task = std::move(sharedState->tasks.front());
                    sharedState->tasks.pop_front();
                }
                if (task) {
                    task();
                }
            }
        });
        state_->workers.push_back(std::move(entry));
    }
#endif

    std::shared_ptr<PoolState> state_;
};

// Mirrors executor.asCoroutineDispatcher().
class ThreadPoolDispatcher final : public CoroutineDispatcher {
public:
    explicit ThreadPoolDispatcher(std::shared_ptr<CachedThreadPool> pool)
        : pool_(std::move(pool)) {}

    void dispatch(const CoroutineContext& /*context*/, std::function<void()> block) override {
        pool_->submit(std::move(block));
    }

private:
    std::shared_ptr<CachedThreadPool> pool_;
};

// Mirrors private class CrashHandlingDispatcher in Concurrency.kt.
class CrashHandlingDispatcher final : public CoroutineDispatcher {
public:
    explicit CrashHandlingDispatcher(std::shared_ptr<CoroutineDispatcher> decoratedDispatcher)
        : decoratedDispatcher_(std::move(decoratedDispatcher)) {}

    void dispatch(const CoroutineContext& context, std::function<void()> block) override {
        decoratedDispatcher_->dispatch(context, wrapCrashHandlingUnit(std::move(block)));
    }

    bool isGLDispatcher() const override {
        return decoratedDispatcher_ && decoratedDispatcher_->isGLDispatcher();
    }

private:
    std::shared_ptr<CoroutineDispatcher> decoratedDispatcher_;
};

// Mirrors private class GLDispatcher in Concurrency.kt (implements LifecycleListener behavior).
class GLDispatcher final : public CoroutineDispatcher {
public:
    explicit GLDispatcher(std::shared_ptr<CoroutineDispatcher> fallbackDispatcher)
        : fallbackDispatcher_(std::move(fallbackDispatcher)) {}

    void dispatch(const CoroutineContext& context, std::function<void()> block) override {
        if (isDisposed_.load(std::memory_order_acquire)) {
            context.cancel(CancellationException("GDX GL thread is not handling runnables anymore"));
            // Dispatch contract requires that block still be invoked so awaiting jobs/promises complete.
            fallbackDispatcher_->dispatch(context, std::move(block));
            return;
        }
        gdx::Gdx::app().postRunnable(std::move(block));
    }

    bool isGLDispatcher() const override { return true; }

    void dispose() { isDisposed_.store(true, std::memory_order_release); }
    void pause() {}
    void resume() {}

private:
    std::shared_ptr<CoroutineDispatcher> fallbackDispatcher_;
    std::atomic<bool> isDisposed_{false};
};

// Mirrors private class Dispatchers in Concurrency.kt.
class Dispatchers {
public:
    Dispatchers()
        : daemonDispatcher_(createThreadpoolDispatcher("threadpool-daemon-", true)),
          nonDaemonDispatcher_(createThreadpoolDispatcher("threadpool-nondaemon-", false)) {}

    ~Dispatchers() {
        stopThreadPools();
    }

    std::shared_ptr<CoroutineDispatcher> DAEMON() const { return daemonDispatcher_; }
    std::shared_ptr<CoroutineDispatcher> NON_DAEMON() const { return nonDaemonDispatcher_; }

    // Lazily initializes GLDispatcher (unused in e.g. ConsoleLauncher).
    std::shared_ptr<CoroutineDispatcher> GL() {
        std::lock_guard<std::mutex> lock(glMutex_);
        if (!glDispatcher_) {
            rawGLDispatcher_ = std::make_shared<GLDispatcher>(daemonDispatcher_);
            glDispatcher_ = std::make_shared<CrashHandlingDispatcher>(rawGLDispatcher_);
        }
        return glDispatcher_;
    }

    void stopThreadPools() {
        std::vector<std::shared_ptr<CachedThreadPool>> poolsToStop;
        {
            std::lock_guard<std::mutex> lock(executorsMutex_);
            poolsToStop.swap(executors_);
        }
        for (auto& executor : poolsToStop) {
            if (executor) {
                executor->shutdown();
            }
        }
    }

    bool isStopped() const {
        std::lock_guard<std::mutex> lock(executorsMutex_);
        return executors_.empty();
    }

    void notifyGLPause() {
        std::shared_ptr<GLDispatcher> gl;
        {
            std::lock_guard<std::mutex> lock(glMutex_);
            gl = rawGLDispatcher_;
        }
        if (gl) gl->pause();
    }

    void notifyGLResume() {
        std::shared_ptr<GLDispatcher> gl;
        {
            std::lock_guard<std::mutex> lock(glMutex_);
            gl = rawGLDispatcher_;
        }
        if (gl) gl->resume();
    }

    void notifyGLDispose() {
        std::shared_ptr<GLDispatcher> gl;
        {
            std::lock_guard<std::mutex> lock(glMutex_);
            gl = rawGLDispatcher_;
        }
        if (gl) gl->dispose();
    }

private:
    std::shared_ptr<CrashHandlingDispatcher> createThreadpoolDispatcher(
        const std::string& threadPrefix,
        bool isDaemon) {
        auto pool = std::make_shared<CachedThreadPool>(threadPrefix, isDaemon);
        {
            std::lock_guard<std::mutex> lock(executorsMutex_);
            executors_.push_back(pool);
        }
        return std::make_shared<CrashHandlingDispatcher>(
            std::make_shared<ThreadPoolDispatcher>(std::move(pool)));
    }

    mutable std::mutex executorsMutex_;
    std::vector<std::shared_ptr<CachedThreadPool>> executors_;

    std::shared_ptr<CoroutineDispatcher> daemonDispatcher_;
    std::shared_ptr<CoroutineDispatcher> nonDaemonDispatcher_;

    std::mutex glMutex_;
    std::shared_ptr<GLDispatcher> rawGLDispatcher_;
    std::shared_ptr<CoroutineDispatcher> glDispatcher_;
};

std::mutex& dispatchersMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::shared_ptr<Dispatchers>& dispatchersInstance() {
    static std::shared_ptr<Dispatchers> instance = std::make_shared<Dispatchers>();
    return instance;
}

std::shared_ptr<Dispatchers> ensureDispatchersInitialized() {
    std::lock_guard<std::mutex> lock(dispatchersMutex());
    auto& inst = dispatchersInstance();
    if (!inst || inst->isStopped()) {
        inst = std::make_shared<Dispatchers>();
    }
    return inst;
}

} // namespace

// ============================================================================
// Dispatcher implementation
// ============================================================================

std::shared_ptr<CoroutineDispatcher> Dispatcher::DAEMON() {
    return ensureDispatchersInitialized()->DAEMON();
}

std::shared_ptr<CoroutineDispatcher> Dispatcher::NON_DAEMON() {
    return ensureDispatchersInitialized()->NON_DAEMON();
}

std::shared_ptr<CoroutineDispatcher> Dispatcher::GL() {
    return ensureDispatchersInitialized()->GL();
}

void Dispatcher::stopThreadPools() {
    std::shared_ptr<Dispatchers> current;
    {
        std::lock_guard<std::mutex> lock(dispatchersMutex());
        current = dispatchersInstance();
    }
    if (current) {
        current->stopThreadPools();
    }
}

bool Dispatcher::isStopped() {
    std::lock_guard<std::mutex> lock(dispatchersMutex());
    auto& inst = dispatchersInstance();
    return !inst || inst->isStopped();
}

void Dispatcher::notifyGLPause() {
    std::shared_ptr<Dispatchers> current;
    {
        std::lock_guard<std::mutex> lock(dispatchersMutex());
        current = dispatchersInstance();
    }
    if (current) current->notifyGLPause();
}

void Dispatcher::notifyGLResume() {
    std::shared_ptr<Dispatchers> current;
    {
        std::lock_guard<std::mutex> lock(dispatchersMutex());
        current = dispatchersInstance();
    }
    if (current) current->notifyGLResume();
}

void Dispatcher::notifyGLDispose() {
    std::shared_ptr<Dispatchers> current;
    {
        std::lock_guard<std::mutex> lock(dispatchersMutex());
        current = dispatchersInstance();
    }
    if (current) current->notifyGLDispose();
}

// ============================================================================
// CoroutineScope implementation
// ============================================================================

CoroutineScope::CoroutineScope()
    : context_(Dispatcher::DAEMON(), std::nullopt, Job::create()) {}

CoroutineScope::CoroutineScope(std::shared_ptr<CoroutineDispatcher> dispatcher)
    : context_(dispatcher ? std::move(dispatcher) : Dispatcher::DAEMON(),
               std::nullopt,
               Job::create()) {}

CoroutineScope::CoroutineScope(CoroutineContext context)
    : context_(std::move(context)) {
    if (!context_.dispatcher()) {
        context_ = context_.withDispatcher(Dispatcher::DAEMON());
    }
}

Job CoroutineScope::launchCrashHandlingImpl(
    const CoroutineContext& context,
    std::optional<std::string_view> name,
    std::function<void(CoroutineScope&)> block) const {
    auto dispatcher = context.dispatcher();
    if (!dispatcher) {
        dispatcher = context_.dispatcher();
    }
    if (!dispatcher) {
        dispatcher = Dispatcher::DAEMON();
    }

    const Job parentJob = context.job().isValid() ? context.job() : context_.job();
    const Job childJob = Job::create(parentJob);
    std::optional<std::string_view> resolvedName = name;
    if (!resolvedName.has_value() && !context.name().has_value() && context_.name().has_value()) {
        resolvedName = *context_.name();
    }
    const CoroutineContext launchContext =
        context.withDispatcher(dispatcher).withName(resolvedName).withJob(childJob);

    dispatcher->dispatch(launchContext, [launchContext, childJob, fn = std::move(block)]() mutable {
        CoroutineScope childScope(launchContext);
        try {
            if (!childJob.isCancelled() && fn) {
                fn(childScope);
            }
        } catch (...) {
            Concurrency::handleUncaughtThrowable(std::current_exception());
        }
        childJob.joinChildren();
        childJob.markCompleted();
    });

    return childJob;
}

// ============================================================================
// Crash-handling wrapper and Concurrency facade
// ============================================================================

std::function<void()> wrapCrashHandlingUnit(std::function<void()> fn) {
    return [wrapped = std::move(fn)]() mutable {
        try {
            if (wrapped) wrapped();
        } catch (...) {
            Concurrency::handleUncaughtThrowable(std::current_exception());
        }
    };
}

void Concurrency::setUncaughtThrowableHandler(UncaughtThrowableHandler handler) {
    std::lock_guard<std::mutex> lock(crashHandlerMutex());
    crashHandlerStorage() = std::move(handler);
}

UncaughtThrowableHandler Concurrency::getUncaughtThrowableHandler() {
    std::lock_guard<std::mutex> lock(crashHandlerMutex());
    return crashHandlerStorage();
}

void Concurrency::handleUncaughtThrowable(std::exception_ptr ex) {
    if (!ex) return;

    // Ignore CancellationException used for coroutine control flow, matching UncivGame.handleUncaughtThrowable.
    try {
        std::rethrow_exception(ex);
    } catch (const CancellationException&) {
        return;
    } catch (...) {
        // Proceed to handle real uncaught exceptions.
    }

    UncaughtThrowableHandler handler = getUncaughtThrowableHandler();
    if (handler) {
        handler(ex);
        return;
    }

    try {
        std::rethrow_exception(ex);
    } catch (const std::exception& e) {
        std::cerr << "[Unciv Uncaught] " << (e.what() ? e.what() : "(unknown)") << '\n';
    } catch (...) {
        std::cerr << "[Unciv Uncaught] unknown non-std exception\n";
    }
    Log::error("Uncaught throwable", ex);
}

void Concurrency::setGLThreadId(std::thread::id id) {
    std::lock_guard<std::mutex> lock(glThreadIdMutex());
    glThreadIdStorage() = id;
}

std::thread::id Concurrency::getGLThreadId() {
    std::lock_guard<std::mutex> lock(glThreadIdMutex());
    return glThreadIdStorage();
}

bool Concurrency::isOnGLThread() {
    return std::this_thread::get_id() == getGLThreadId();
}

void Concurrency::parallelize(const std::vector<std::function<void()>>& functions,
                              bool parallelize) {
    if (parallelize) {
        std::mutex exMutex;
        std::exception_ptr firstException;
        runBlocking([&functions, &exMutex, &firstException](CoroutineScope& scope) {
            std::vector<Job> jobs;
            jobs.reserve(functions.size());
            for (const auto& function : functions) {
                jobs.push_back(scope.launchOnNonDaemonThreadPool(
                    [function, &exMutex, &firstException]() {
                        if (!function) return;
                        try {
                            function();
                        } catch (const std::exception& ex) {
                            std::cerr << "[Concurrency::parallelize] task failed: "
                                      << (ex.what() ? ex.what() : "(unknown)") << '\n';
                            std::lock_guard<std::mutex> lock(exMutex);
                            if (!firstException) {
                                firstException = std::current_exception();
                            }
                        } catch (...) {
                            std::cerr << "[Concurrency::parallelize] task failed with unknown exception\n";
                            std::lock_guard<std::mutex> lock(exMutex);
                            if (!firstException) {
                                firstException = std::current_exception();
                            }
                        }
                    }));
            }
            for (const auto& job : jobs) {
                job.join();
            }
        });
        if (firstException) {
            std::rethrow_exception(firstException);
        }
    } else {
        runBlocking([&functions]() {
            for (const auto& function : functions) {
                if (function) function();
            }
        });
    }
}

void Concurrency::stopThreadPools() {
    Dispatcher::stopThreadPools();
}

bool Concurrency::isSingleThreadedPlatform() {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    return true;
#else
    return false;
#endif
}

} // namespace unciv::utils
