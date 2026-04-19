#pragma once

#include "options.h"
#include "memtable.h"
#include "wal.h"
#include "sstable.h"
#include "block_cache.h"
#include "compaction.h"
#include "manifest.h"
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>

namespace sagedb {

enum class Status {
    kOk = 0,
    kNotFound,
    kCorruption,
    kIOError,
    kInvalidArgument,
    kNotSupported,
};

class KVEngine {
public:
    KVEngine();
    ~KVEngine();

    KVEngine(const KVEngine&) = delete;
    KVEngine& operator=(const KVEngine&) = delete;

    Status Open(const std::string& db_path);
    Status Close();

    Status Put(const std::string& key, const std::string& value);
    Status Get(const std::string& key, std::string* value);
    Status Delete(const std::string& key);
    Status Scan(const std::string& start, const std::string& limit,
                std::vector<std::pair<std::string, std::string>>* results);

    void SetOption(const std::string& name, const std::string& value);
    EngineStats GetStats() const;

    bool IsOpen() const { return opened_; }

private:
    Status MakeRoomForWrite();
    Status FlushMemTable();
    Status Recover();
    void DoCompaction(const CompactionTask& task);
    Status GetInternal(const std::string& key, std::string* value);

    Options options_;
    std::string db_path_;

    std::unique_ptr<MemTable> memtable_;
    std::vector<std::unique_ptr<MemTable>> immutable_memtables_;
    std::unique_ptr<Wal> wal_;

    std::unique_ptr<BlockCache> block_cache_;
    std::unique_ptr<CompactionScheduler> compaction_scheduler_;
    std::unique_ptr<Manifest> manifest_;

    std::mutex write_mutex_;
    std::atomic<uint64_t> sequence_number_;
    std::atomic<bool> opened_;

    std::vector<std::unique_ptr<SstableReader>> sstable_readers_;
};

}
