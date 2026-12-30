#include "tessel/core/job_system.hpp"

#include <algorithm>
#include <exception>

namespace tessel {

namespace {
thread_local const JobSystem* g_active_job_system = nullptr;

struct ActivePoolGuard {
    const JobSystem* prev;
    explicit ActivePoolGuard(const JobSystem* pool) : prev(g_active_job_system) {
        g_active_job_system = pool;
    }
    ~ActivePoolGuard() {
        g_active_job_system = prev;
    }
};
} // namespace

JobSystem::JobSystem(std::size_t thread_count) {
    if (thread_count == 0) {
        const unsigned hw = std::thread::hardware_concurrency();
        thread_count = std::max<std::size_t>(1, hw > 1 ? hw - 1 : 1);
    }
    workers_.reserve(thread_count);
    for (std::size_t i = 0; i < thread_count; ++i) {
        workers_.emplace_back([this]() { worker_loop(); });
    }
}

JobSystem::~JobSystem() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    for (auto& w : workers_) {
        if (w.joinable()) {
            w.join();
        }
    }
}

void JobSystem::worker_loop() {
    ActivePoolGuard guard(this);
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stop_ || !jobs_.empty(); });
            if (stop_ && jobs_.empty()) {
                return;
            }
            job = std::move(jobs_.front());
            jobs_.pop();
        }
        job();
    }
}

void JobSystem::parallel_for(std::size_t count, const std::function<void(std::size_t)>& fn) {
    if (count == 0) {
        return;
    }
    const std::size_t num_workers = std::max<std::size_t>(1, workers_.size());
    if (g_active_job_system == this || count < num_workers * 4 || num_workers == 1) {
        for (std::size_t i = 0; i < count; ++i) {
            fn(i);
        }
        return;
    }

    const std::size_t chunk_size = (count + num_workers - 1) / num_workers;
    std::vector<std::future<void>> futures;
    futures.reserve(num_workers);

    for (std::size_t start = 0; start < count; start += chunk_size) {
        const std::size_t end = std::min(start + chunk_size, count);
        futures.push_back(submit([start, end, &fn]() {
            for (std::size_t i = start; i < end; ++i) {
                fn(i);
            }
        }));
    }

    std::exception_ptr first_exc;
    for (auto& f : futures) {
        try {
            f.get();
        } catch (...) {
            if (!first_exc) {
                first_exc = std::current_exception();
            }
        }
    }
    if (first_exc) {
        std::rethrow_exception(first_exc);
    }
}

} // namespace tessel
