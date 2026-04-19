#include "compaction.h"
#include <algorithm>

namespace sagedb {

CompactionScheduler::CompactionScheduler(const Options& options)
    : options_(options), running_(false), pending_l0_count_(0),
      pending_level_files_(), pending_level_sizes_(), callback_(), worker_() {}

CompactionScheduler::~CompactionScheduler() {
    Stop();
}

bool CompactionScheduler::NeedsCompaction(uint32_t l0_count,
                                           const std::vector<uint64_t>& level_sizes) const {
    if (l0_count >= options_.GetLevel0Trigger()) {
        return true;
    }
    for (size_t i = 0; i < level_sizes.size(); i++) {
        if (level_sizes[i] > MaxBytesForLevel(static_cast<uint32_t>(i + 1))) {
            return true;
        }
    }
    return false;
}

CompactionTask CompactionScheduler::PickCompaction(
    uint32_t l0_count,
    const std::vector<SstableMeta>& level_files,
    const std::vector<uint64_t>& level_sizes) {

    CompactionTask task;

    if (l0_count >= options_.GetLevel0Trigger()) {
        task.level = 0;
        for (const auto& meta : level_files) {
            if (meta.level == 0) {
                task.input_files.push_back(meta);
            }
        }
        return task;
    }

    for (size_t i = 0; i < level_sizes.size(); i++) {
        if (level_sizes[i] > MaxBytesForLevel(static_cast<uint32_t>(i + 1))) {
            task.level = static_cast<uint32_t>(i + 1);
            for (const auto& meta : level_files) {
                if (meta.level == task.level) {
                    task.input_files.push_back(meta);
                }
            }
            return task;
        }
    }

    return task;
}

std::vector<std::pair<std::string, std::string>>
CompactionScheduler::MergeSstables(
    const std::vector<std::unique_ptr<SstableReader>>& readers) {

    struct Entry {
        std::string key;
        std::string value;
        uint64_t seq;
        EntryType type;
        int reader_idx;
    };

    std::vector<Entry> all_entries;

    for (size_t r = 0; r < readers.size(); r++) {
        if (!readers[r]) continue;
        auto iter = readers[r]->NewIterator();
        iter->SeekToFirst();
        while (iter->Valid()) {
            all_entries.push_back({iter->Key(), iter->Value(),
                                   iter->SequenceNumber(), iter->Type(),
                                   static_cast<int>(r)});
            iter->Next();
        }
    }

    std::sort(all_entries.begin(), all_entries.end(),
              [](const Entry& a, const Entry& b) {
                  if (a.key != b.key) return a.key < b.key;
                  return a.seq > b.seq;
              });

    std::vector<std::pair<std::string, std::string>> result;
    std::string last_key;
    for (auto& entry : all_entries) {
        if (entry.key != last_key) {
            if (entry.type == EntryType::kPut) {
                result.emplace_back(std::move(entry.key), std::move(entry.value));
                last_key = result.back().first;
            }
        }
    }

    return result;
}

uint64_t CompactionScheduler::MaxBytesForLevel(uint32_t level) const {
    if (level == 0) return 0;
    uint64_t base = options_.GetMaxBytesForLevelBase();
    for (uint32_t i = 1; i < level; i++) {
        base *= options_.max_bytes_for_level_multiplier;
    }
    return base;
}

void CompactionScheduler::Start(std::function<void(const CompactionTask&)> callback) {
    callback_ = callback;
    running_.store(true, std::memory_order_relaxed);
    worker_ = std::thread(&CompactionScheduler::CompactionThread, this);
}

void CompactionScheduler::Stop() {
    running_.store(false, std::memory_order_relaxed);
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CompactionScheduler::Notify(uint32_t l0_count,
                                  const std::vector<SstableMeta>& level_files,
                                  const std::vector<uint64_t>& level_sizes) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_l0_count_ = l0_count;
        pending_level_files_ = level_files;
        pending_level_sizes_ = level_sizes;
    }
    cv_.notify_one();
}

void CompactionScheduler::CompactionThread() {
    while (running_.load(std::memory_order_relaxed)) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, std::chrono::seconds(1), [this] {
            return !running_.load(std::memory_order_relaxed) ||
                   NeedsCompaction(pending_l0_count_, pending_level_sizes_);
        });

        if (!running_.load(std::memory_order_relaxed)) break;

        if (NeedsCompaction(pending_l0_count_, pending_level_sizes_)) {
            CompactionTask task = PickCompaction(
                pending_l0_count_, pending_level_files_, pending_level_sizes_);
            lock.unlock();

            if (callback_ && !task.input_files.empty()) {
                callback_(task);
            }
        }
    }
}

}
