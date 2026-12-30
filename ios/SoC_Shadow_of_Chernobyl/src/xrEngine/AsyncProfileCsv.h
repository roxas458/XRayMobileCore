#pragma once
#include "MobilePerformanceProfiler.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <string>
#include <atomic>
#include <utility>
namespace xrmobile {
class AsyncProfileCsv {
    std::mutex mutex_;
    std::condition_variable cv_;
    MobilePerformanceProfiler snapshot_;
    std::string path_;
    bool pending_ = false, stop_ = false;
    std::atomic<bool> failed_{false};
    std::thread worker_;
    void run() {
        for (;;) {
            MobilePerformanceProfiler data;
            std::string path;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&]{ return pending_ || stop_; });
                if (!pending_ && stop_) return;
                data = snapshot_;
                path = std::move(path_);
                pending_ = false;
            }
            const auto temp = path + ".tmp";
            auto* file = std::fopen(temp.c_str(), "w");
            bool ok = false;
            if (file) {
                ok = data.writeCsv(file);
                if (std::fclose(file) != 0) ok = false;
                if (ok) ok = std::rename(temp.c_str(), path.c_str()) == 0;
            }
            if (!ok) { std::remove(temp.c_str()); failed_.store(true); }
        }
    }
public:
    AsyncProfileCsv() : worker_([this]{run();}) {}
    ~AsyncProfileCsv() {
        { std::lock_guard<std::mutex> lock(mutex_); stop_ = true; }
        cv_.notify_one();
        worker_.join();
    }
    bool trySubmit(const char* path, const MobilePerformanceProfiler& data) {
        std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
        if (!lock || pending_) return false;
        path_ = path;
        snapshot_ = data;
        pending_ = true;
        cv_.notify_one();
        return true;
    }
    bool takeFailure() { return failed_.exchange(false); }
};
}
