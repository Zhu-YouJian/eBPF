#pragma once

#include <cstdint>
#include <string>
#include <atomic>
#include <mutex>
#include <vector>
#include <memory>

namespace sagedb {

struct Options {
    uint64_t write_buffer_size = 64 * 1024 * 1024;
    uint32_t level0_file_num_compaction_trigger = 4;
    uint64_t max_bytes_for_level_base = 256 * 1024 * 1024;
    uint32_t block_size = 16 * 1024;
    uint32_t bloom_bits_per_key = 10;
    uint32_t compaction_threads = 2;
    uint32_t max_level = 7;
    uint64_t max_bytes_for_level_multiplier = 10;

    void SetWriteBufferSize(uint64_t size);
    void SetLevel0Trigger(uint32_t trigger);
    void SetMaxBytesForLevelBase(uint64_t bytes);
    void SetBlockSize(uint32_t size);
    void SetBloomBitsPerKey(uint32_t bits);
    void SetCompactionThreads(uint32_t threads);

    uint64_t GetWriteBufferSize() const;
    uint32_t GetLevel0Trigger() const;
    uint64_t GetMaxBytesForLevelBase() const;
    uint32_t GetBlockSize() const;
    uint32_t GetBloomBitsPerKey() const;
    uint32_t GetCompactionThreads() const;

private:
    mutable std::mutex options_mutex_;
};

struct EngineStats {
    uint64_t memtable_size = 0;
    uint32_t l0_file_count = 0;
    std::vector<uint64_t> level_sizes;
    double block_cache_hit_ratio = 0.0;
    uint64_t total_data_size = 0;
    uint64_t compaction_pending_bytes = 0;
    uint32_t immutable_memtable_count = 0;
};

enum class EntryType : uint8_t {
    kPut = 0,
    kDelete = 1,
};

}
