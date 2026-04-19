#pragma once

#include "options.h"
#include <string>
#include <cstdint>
#include <vector>
#include <memory>

namespace sagedb {

class BlockBuilder {
public:
    explicit BlockBuilder(uint32_t block_size = 16 * 1024);
    ~BlockBuilder() = default;

    void Add(const std::string& key, const std::string& value,
             EntryType type = EntryType::kPut, uint64_t seq = 0);
    bool IsFull() const;
    size_t EstimatedSize() const;
    std::string Finish();
    void Reset();

    size_t EntryCount() const { return entry_count_; }

private:
    uint32_t target_block_size_;
    std::string buffer_;
    std::vector<uint32_t> offsets_;
    size_t entry_count_;
    std::string last_key_;
};

struct Block {
    std::string data;
    std::vector<uint32_t> offsets;
    uint32_t entry_count = 0;

    bool Get(uint32_t index, std::string* key, std::string* value,
             EntryType* type = nullptr, uint64_t* seq = nullptr) const;
    uint32_t EntryCount() const { return entry_count; }
};

class BlockReader {
public:
    static std::unique_ptr<Block> Read(const char* data, size_t size);
};

}
