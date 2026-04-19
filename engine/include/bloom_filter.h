#pragma once

#include <string>
#include <cstdint>
#include <vector>

namespace sagedb {

class BloomFilter {
public:
    explicit BloomFilter(uint32_t bits_per_key = 10);
    ~BloomFilter() = default;

    void Add(const std::string& key);
    bool MayContain(const std::string& key) const;
    std::string Serialize() const;
    static BloomFilter Deserialize(const char* data, size_t size);

    void Reset();
    uint32_t BitsPerKey() const { return bits_per_key_; }

private:
    uint32_t bits_per_key_;
    std::vector<bool> bits_;
    uint32_t hash_count_;
    uint32_t key_count_;

    void CalcHashCount(uint32_t total_bits);
    void EnsureCapacity();
    static uint32_t Hash(const std::string& key);
};

}
