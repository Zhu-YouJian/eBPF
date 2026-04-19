#include "bloom_filter.h"
#include <cmath>

namespace sagedb {

BloomFilter::BloomFilter(uint32_t bits_per_key)
    : bits_per_key_(bits_per_key), hash_count_(0), key_count_(0) {
    uint32_t init_bits = 8192 * bits_per_key_;
    bits_.resize(init_bits, false);
    CalcHashCount(init_bits);
}

void BloomFilter::CalcHashCount(uint32_t total_bits) {
    hash_count_ = static_cast<uint32_t>(bits_per_key_ * 0.69314718056);
    if (hash_count_ < 1) hash_count_ = 1;
    if (hash_count_ > 30) hash_count_ = 30;
}

uint32_t BloomFilter::Hash(const std::string& key) {
    uint32_t h = 0;
    for (char c : key) {
        h = h * 31 + static_cast<uint8_t>(c);
    }
    return h;
}

void BloomFilter::Add(const std::string& key) {
    key_count_++;

    uint32_t h = Hash(key);
    uint32_t total_bits = static_cast<uint32_t>(bits_.size());

    uint32_t delta = (h >> 17) | (h << 15);
    for (uint32_t i = 0; i < hash_count_; i++) {
        uint32_t bit_pos = h % total_bits;
        bits_[bit_pos] = true;
        h += delta;
    }
}

void BloomFilter::EnsureCapacity() {
}

bool BloomFilter::MayContain(const std::string& key) const {
    if (key_count_ == 0) return true;

    uint32_t h = Hash(key);
    uint32_t total_bits = static_cast<uint32_t>(bits_.size());
    uint32_t delta = (h >> 17) | (h << 15);

    for (uint32_t i = 0; i < hash_count_; i++) {
        uint32_t bit_pos = h % total_bits;
        if (!bits_[bit_pos]) return false;
        h += delta;
    }
    return true;
}

std::string BloomFilter::Serialize() const {
    uint32_t total_bits = static_cast<uint32_t>(bits_.size());
    uint32_t bytes = (total_bits + 7) / 8;

    std::string result(bytes + 8, '\0');
    char* p = &result[0];

    std::memcpy(p, &total_bits, 4); p += 4;
    std::memcpy(p, &hash_count_, 4); p += 4;

    for (uint32_t i = 0; i < total_bits; i++) {
        if (bits_[i]) {
            result[8 + i / 8] |= (1 << (i % 8));
        }
    }

    return result;
}

BloomFilter BloomFilter::Deserialize(const char* data, size_t size) {
    if (size < 8) return BloomFilter(10);

    BloomFilter bf(10);
    const char* p = data;

    uint32_t total_bits;
    std::memcpy(&total_bits, p, 4); p += 4;
    std::memcpy(&bf.hash_count_, p, 4); p += 4;

    bf.bits_.resize(total_bits, false);
    for (uint32_t i = 0; i < total_bits; i++) {
        uint8_t byte = static_cast<uint8_t>(p[i / 8]);
        if (byte & (1 << (i % 8))) {
            bf.bits_[i] = true;
        }
    }

    return bf;
}

void BloomFilter::Reset() {
    bits_.clear();
    hash_count_ = 0;
    key_count_ = 0;
}

}
