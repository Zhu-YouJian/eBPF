#include "sstable.h"
#include <fstream>
#include <cstring>
#include <algorithm>

namespace sagedb {

std::string SstableFooter::Serialize() const {
    std::string footer;

    auto write_u64 = [&footer](uint64_t v) {
        char buf[8];
        std::memcpy(buf, &v, 8);
        footer.append(buf, 8);
    };
    auto write_u32 = [&footer](uint32_t v) {
        char buf[4];
        std::memcpy(buf, &v, 4);
        footer.append(buf, 4);
    };
    auto write_u16 = [&footer](uint16_t v) {
        char buf[2];
        std::memcpy(buf, &v, 2);
        footer.append(buf, 2);
    };
    auto write_str = [&footer, &write_u16](const std::string& s) {
        write_u16(static_cast<uint16_t>(s.size()));
        footer.append(s);
    };

    write_u64(index_offset);
    write_u64(index_size);
    write_u64(bloom_offset);
    write_u64(bloom_size);
    write_u32(block_count);
    write_u32(level);
    write_u64(file_number);
    write_str(smallest_key);
    write_str(largest_key);

    uint32_t footer_size = static_cast<uint32_t>(footer.size());
    char size_buf[4];
    std::memcpy(size_buf, &footer_size, 4);
    footer.append(size_buf, 4);

    char magic_buf[8];
    std::memcpy(magic_buf, &kMagicNumber, 8);
    footer.append(magic_buf, 8);

    return footer;
}

SstableFooter SstableFooter::Deserialize(const char* data, size_t size) {
    SstableFooter footer;
    if (size < kTrailerSize) return footer;

    const char* trailer = data + size - kTrailerSize;
    uint64_t magic;
    std::memcpy(&magic, trailer + 4, 8);
    if (magic != kMagicNumber) return footer;

    uint32_t footer_size;
    std::memcpy(&footer_size, trailer, 4);
    if (size < footer_size + kTrailerSize) return footer;

    const char* p = data + size - kTrailerSize - footer_size;
    const char* end = p + footer_size;

    std::memcpy(&footer.index_offset, p, 8); p += 8;
    std::memcpy(&footer.index_size, p, 8); p += 8;
    std::memcpy(&footer.bloom_offset, p, 8); p += 8;
    std::memcpy(&footer.bloom_size, p, 8); p += 8;
    std::memcpy(&footer.block_count, p, 4); p += 4;
    std::memcpy(&footer.level, p, 4); p += 4;
    std::memcpy(&footer.file_number, p, 8); p += 8;

    uint16_t smallest_len;
    std::memcpy(&smallest_len, p, 2); p += 2;
    if (p + smallest_len <= end) {
        footer.smallest_key.assign(p, smallest_len);
        p += smallest_len;
    }

    uint16_t largest_len;
    std::memcpy(&largest_len, p, 2); p += 2;
    if (p + largest_len <= end) {
        footer.largest_key.assign(p, largest_len);
    }

    return footer;
}

std::unique_ptr<SstableReader> SstableReader::Open(const std::string& filepath) {
    auto reader = std::unique_ptr<SstableReader>(new SstableReader());
    reader->filepath_ = filepath;

    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return nullptr;

    size_t file_size = static_cast<size_t>(file.tellg());
    if (file_size < SstableFooter::kTrailerSize) return nullptr;

    reader->file_data_.resize(file_size);
    file.seekg(0, std::ios::beg);
    file.read(&reader->file_data_[0], file_size);
    file.close();

    reader->footer_ = SstableFooter::Deserialize(
        reader->file_data_.data(), file_size);

    const char* index_data = reader->file_data_.data() + reader->footer_.index_offset;
    size_t index_remaining = reader->footer_.index_size;
    size_t pos = 0;
    while (pos + 18 <= index_remaining) {
        IndexEntry ie;
        uint16_t key_len;
        std::memcpy(&key_len, index_data + pos, 2); pos += 2;
        if (pos + key_len + 16 > index_remaining) break;
        ie.last_key.assign(index_data + pos, key_len); pos += key_len;
        std::memcpy(&ie.offset, index_data + pos, 8); pos += 8;
        std::memcpy(&ie.size, index_data + pos, 8); pos += 8;
        reader->index_.push_back(ie);
    }

    std::string bloom_raw = reader->ReadBlock(
        reader->footer_.bloom_offset, reader->footer_.bloom_size);
    reader->bloom_ = BloomFilter::Deserialize(bloom_raw.data(), bloom_raw.size());

    return reader;
}

std::string SstableReader::ReadBlock(uint64_t offset, uint64_t size) const {
    if (offset + size > file_data_.size()) return "";
    return file_data_.substr(offset, size);
}

bool SstableReader::Get(const std::string& key, std::string* value,
                        EntryType* type) const {
    if (!bloom_.MayContain(key)) return false;

    uint32_t block_idx = static_cast<uint32_t>(index_.size());
    for (uint32_t i = 0; i < index_.size(); i++) {
        if (key <= index_[i].last_key) {
            block_idx = i;
            break;
        }
    }

    if (block_idx >= index_.size()) return false;

    std::string block_data = ReadBlock(index_[block_idx].offset, index_[block_idx].size);
    auto block = BlockReader::Read(block_data.data(), block_data.size());
    if (!block) return false;

    for (uint32_t i = 0; i < block->EntryCount(); i++) {
        std::string k, v;
        EntryType entry_type;
        uint64_t seq;
        if (block->Get(i, &k, &v, &entry_type, &seq)) {
            if (k == key) {
                *value = v;
                if (type) *type = entry_type;
                return true;
            }
        }
    }

    return false;
}

SstableReader::Iterator::Iterator(const SstableReader* reader)
    : reader_(reader), current_block_(0), current_entry_(0), valid_(false) {}

void SstableReader::Iterator::SeekToFirst() {
    current_block_ = 0;
    current_entry_ = 0;
    LoadBlock(0);
}

void SstableReader::Iterator::Seek(const std::string& key) {
    for (uint32_t i = 0; i < reader_->index_.size(); i++) {
        if (key <= reader_->index_[i].last_key) {
            current_block_ = i;
            LoadBlock(i);
            for (current_entry_ = 0; current_entry_ < current_block_data_->EntryCount();
                 current_entry_++) {
                std::string k, v;
                EntryType entry_type;
                uint64_t seq;
                if (current_block_data_->Get(current_entry_, &k, &v, &entry_type, &seq) && k >= key) {
                    key_ = k;
                    value_ = v;
                    current_type_ = entry_type;
                    current_seq_ = seq;
                    valid_ = true;
                    return;
                }
            }
            return;
        }
    }
    valid_ = false;
}

void SstableReader::Iterator::Next() {
    if (!valid_) return;
    current_entry_++;
    if (current_entry_ >= current_block_data_->EntryCount()) {
        current_block_++;
        if (current_block_ >= reader_->index_.size()) {
            valid_ = false;
            return;
        }
        LoadBlock(current_block_);
        current_entry_ = 0;
    }
    current_block_data_->Get(current_entry_, &key_, &value_, &current_type_, &current_seq_);
}

bool SstableReader::Iterator::Valid() const { return valid_; }
const std::string& SstableReader::Iterator::Key() const { return key_; }
const std::string& SstableReader::Iterator::Value() const { return value_; }

void SstableReader::Iterator::LoadBlock(uint32_t block_index) {
    if (block_index >= reader_->index_.size()) {
        valid_ = false;
        return;
    }
    std::string block_data = reader_->ReadBlock(
        reader_->index_[block_index].offset, reader_->index_[block_index].size);
    current_block_data_ = BlockReader::Read(block_data.data(), block_data.size());
    if (current_block_data_ && current_block_data_->EntryCount() > 0) {
        current_block_data_->Get(0, &key_, &value_, &current_type_, &current_seq_);
        valid_ = true;
    } else {
        valid_ = false;
    }
}

std::unique_ptr<SstableReader::Iterator> SstableReader::NewIterator() const {
    return std::make_unique<Iterator>(this);
}

}
