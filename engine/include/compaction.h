#pragma once

#include "sstable.h"
#include "options.h"
#include <string>
#include <cstdint>
#include <vector>
#include <deque>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <atomic>
#include <functional>

namespace sagedb {

struct CompactionTask {
    uint32_t level;
    std::vector<SstableMeta> input_files;
    std::vector<SstableMeta> output_files;
    bool is_manual = false;
};

class CompactionScheduler {
public:
    explicit CompactionScheduler(const Options& options);
    ~CompactionScheduler();

    bool NeedsCompaction(uint32_t l0_count,
                         const std::vector<uint64_t>& level_sizes) const;
    CompactionTask PickCompaction(uint32_t l0_count,
                                  const std::vector<SstableMeta>& level_files,
                                  const std::vector<uint64_t>& level_sizes);

    static std::vector<std::pair<std::string, std::string>>
    MergeSstables(const std::vector<std::unique_ptr<SstableReader>>& readers);

    uint64_t MaxBytesForLevel(uint32_t level) const;

    void Start(std::function<void(const CompactionTask&)> callback);
    void Stop();
    void Notify(uint32_t l0_count,
                const std::vector<SstableMeta>& level_files,
                const std::vector<uint64_t>& level_sizes);

private:
    void CompactionThread();

    const Options& options_;
    std::function<void(const CompactionTask&)> callback_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> running_;

    uint32_t pending_l0_count_;
    std::vector<SstableMeta> pending_level_files_;
    std::vector<uint64_t> pending_level_sizes_;
};

}
