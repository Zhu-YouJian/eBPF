#pragma once

#include <string>
#include <cstdint>
#include <list>
#include <unordered_map>
#include <mutex>
#include <memory>

namespace sagedb {

struct CacheHandle {
    std::string data;
    uint32_t ref_count;
};

class BlockCache {
public:
    explicit BlockCache(size_t capacity);
    ~BlockCache() = default;

    std::shared_ptr<std::string> Get(const std::string& key);
    void Put(const std::string& key, const std::string& data);
    void Erase(const std::string& key);
    void Clear();

    double HitRatio() const;
    size_t Size() const;
    size_t Capacity() const { return capacity_; }

private:
    void Evict();

    size_t capacity_;
    size_t used_;
    mutable std::mutex mutex_;
    std::list<std::string> lru_list_;
    std::unordered_map<std::string,
                       std::pair<std::shared_ptr<std::string>,
                                 std::list<std::string>::iterator>> cache_;
    mutable uint64_t hits_;
    mutable uint64_t misses_;
};

}
