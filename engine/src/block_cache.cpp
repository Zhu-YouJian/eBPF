#include "block_cache.h"

namespace sagedb {

BlockCache::BlockCache(size_t capacity)
    : capacity_(capacity), used_(0), hits_(0), misses_(0) {}

std::shared_ptr<std::string> BlockCache::Get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        misses_++;
        return nullptr;
    }
    hits_++;
    lru_list_.splice(lru_list_.begin(), lru_list_, it->second.second);
    return it->second.first;
}

void BlockCache::Put(const std::string& key, const std::string& data) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        used_ -= it->second.first->size();
        it->second.first = std::make_shared<std::string>(data);
        used_ += data.size();
        lru_list_.splice(lru_list_.begin(), lru_list_, it->second.second);
        return;
    }

    while (used_ + data.size() > capacity_ && !cache_.empty()) {
        Evict();
    }

    auto ptr = std::make_shared<std::string>(data);
    lru_list_.push_front(key);
    cache_[key] = {ptr, lru_list_.begin()};
    used_ += data.size();
}

void BlockCache::Erase(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        used_ -= it->second.first->size();
        lru_list_.erase(it->second.second);
        cache_.erase(it);
    }
}

void BlockCache::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    lru_list_.clear();
    used_ = 0;
}

double BlockCache::HitRatio() const {
    uint64_t total = hits_ + misses_;
    if (total == 0) return 0.0;
    return static_cast<double>(hits_) / static_cast<double>(total);
}

size_t BlockCache::Size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
}

void BlockCache::Evict() {
    if (lru_list_.empty()) return;
    std::string key = lru_list_.back();
    lru_list_.pop_back();
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        used_ -= it->second.first->size();
        cache_.erase(it);
    }
}

}
