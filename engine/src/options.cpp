#include "options.h"
#include <algorithm>

namespace sagedb {

void Options::SetWriteBufferSize(uint64_t size) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    write_buffer_size = (std::max)(uint64_t(4 * 1024 * 1024), (std::min)(size, uint64_t(256 * 1024 * 1024)));
}

void Options::SetLevel0Trigger(uint32_t trigger) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    level0_file_num_compaction_trigger = (std::max)(uint32_t(2), (std::min)(trigger, uint32_t(8)));
}

void Options::SetMaxBytesForLevelBase(uint64_t bytes) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    max_bytes_for_level_base = (std::max)(uint64_t(64 * 1024 * 1024), (std::min)(bytes, uint64_t(1024 * 1024 * 1024)));
}

void Options::SetBlockSize(uint32_t size) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    block_size = (std::max)(uint32_t(4 * 1024), (std::min)(size, uint32_t(64 * 1024)));
}

void Options::SetBloomBitsPerKey(uint32_t bits) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    bloom_bits_per_key = (std::max)(uint32_t(5), (std::min)(bits, uint32_t(20)));
}

void Options::SetCompactionThreads(uint32_t threads) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    compaction_threads = (std::max)(uint32_t(1), (std::min)(threads, uint32_t(4)));
}

uint64_t Options::GetWriteBufferSize() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return write_buffer_size;
}

uint32_t Options::GetLevel0Trigger() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return level0_file_num_compaction_trigger;
}

uint64_t Options::GetMaxBytesForLevelBase() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return max_bytes_for_level_base;
}

uint32_t Options::GetBlockSize() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return block_size;
}

uint32_t Options::GetBloomBitsPerKey() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return bloom_bits_per_key;
}

uint32_t Options::GetCompactionThreads() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return compaction_threads;
}

}
