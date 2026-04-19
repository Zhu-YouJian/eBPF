#include "block.h"
#include <cstring>
#include <algorithm>

namespace sagedb {

BlockBuilder::BlockBuilder(uint32_t block_size)
    : target_block_size_(block_size), entry_count_(0) {}

void BlockBuilder::Add(const std::string& key, const std::string& value,
                       EntryType type, uint64_t seq) {
    uint32_t offset = static_cast<uint32_t>(buffer_.size());
    offsets_.push_back(offset);

    uint16_t key_len = static_cast<uint16_t>(key.size());
    uint32_t val_len = static_cast<uint32_t>(value.size());
    uint8_t type_byte = static_cast<uint8_t>(type);

    size_t old_size = buffer_.size();
    buffer_.resize(old_size + 2 + key_len + 4 + val_len + 1 + 8);
    char* p = &buffer_[old_size];

    std::memcpy(p, &key_len, 2); p += 2;
    std::memcpy(p, key.data(), key_len); p += key_len;
    std::memcpy(p, &val_len, 4); p += 4;
    std::memcpy(p, value.data(), val_len); p += val_len;
    std::memcpy(p, &type_byte, 1); p += 1;
    std::memcpy(p, &seq, 8);

    last_key_ = key;
    entry_count_++;
}

bool BlockBuilder::IsFull() const {
    return buffer_.size() >= target_block_size_;
}

size_t BlockBuilder::EstimatedSize() const {
    return buffer_.size() + offsets_.size() * sizeof(uint32_t) + sizeof(uint32_t);
}

std::string BlockBuilder::Finish() {
    uint32_t num_entries = static_cast<uint32_t>(offsets_.size());
    size_t offsets_size = offsets_.size() * sizeof(uint32_t);

    size_t old_size = buffer_.size();
    buffer_.resize(old_size + offsets_size + sizeof(uint32_t));

    char* p = &buffer_[old_size];
    for (uint32_t offset : offsets_) {
        std::memcpy(p, &offset, sizeof(uint32_t));
        p += sizeof(uint32_t);
    }
    std::memcpy(p, &num_entries, sizeof(uint32_t));

    return std::move(buffer_);
}

void BlockBuilder::Reset() {
    buffer_.clear();
    offsets_.clear();
    entry_count_ = 0;
    last_key_.clear();
}

bool Block::Get(uint32_t index, std::string* key, std::string* value,
                EntryType* type, uint64_t* seq) const {
    if (index >= entry_count) return false;

    const char* base = data.data();
    uint32_t offset = offsets[index];

    const char* p = base + offset;
    uint16_t key_len;
    std::memcpy(&key_len, p, 2); p += 2;
    key->assign(p, key_len); p += key_len;
    uint32_t val_len;
    std::memcpy(&val_len, p, 4); p += 4;
    value->assign(p, val_len); p += val_len;
    if (type) {
        uint8_t type_byte;
        std::memcpy(&type_byte, p, 1);
        *type = static_cast<EntryType>(type_byte);
    }
    p += 1;
    if (seq) {
        std::memcpy(seq, p, 8);
    }

    return true;
}

std::unique_ptr<Block> BlockReader::Read(const char* data, size_t size) {
    if (size < sizeof(uint32_t)) return nullptr;

    auto block = std::make_unique<Block>();

    const char* end = data + size;
    std::memcpy(&block->entry_count, end - sizeof(uint32_t), sizeof(uint32_t));

    size_t offsets_size = block->entry_count * sizeof(uint32_t);
    const char* offsets_start = end - sizeof(uint32_t) - offsets_size;

    block->offsets.resize(block->entry_count);
    std::memcpy(block->offsets.data(), offsets_start, offsets_size);

    size_t data_size = offsets_start - data;
    block->data.assign(data, data_size);

    return block;
}

}
