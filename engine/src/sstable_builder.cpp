#include "sstable.h"
#include "options.h"
#include <fstream>
#include <cstring>

namespace sagedb {

SstableBuilder::SstableBuilder(const Options& options)
    : block_builder_(std::make_unique<BlockBuilder>(options.GetBlockSize())),
      bloom_filter_(options.GetBloomBitsPerKey()),
      entry_count_(0) {}

void SstableBuilder::Add(const std::string& key, const std::string& value,
                         EntryType type, uint64_t seq) {
    if (entry_count_ == 0) {
        smallest_key_ = key;
    }
    largest_key_ = key;

    bloom_filter_.Add(key);

    if (block_builder_->IsFull()) {
        FlushCurrentBlock();
    }

    block_builder_->Add(key, value, type, seq);
    entry_count_++;
}

void SstableBuilder::FlushCurrentBlock() {
    if (block_builder_->EntryCount() == 0) return;

    IndexEntry ie;
    ie.last_key = last_key_.empty() ? largest_key_ : last_key_;
    ie.offset = 0;
    ie.size = static_cast<uint64_t>(block_builder_->EstimatedSize());

    finished_blocks_.push_back(block_builder_->Finish());
    index_entries_.push_back(ie);

    last_key_ = largest_key_;
    block_builder_->Reset();
}

bool SstableBuilder::Finish(const std::string& filepath) {
    FlushCurrentBlock();

    if (entry_count_ == 0) return false;

    std::ofstream file(filepath, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) return false;

    uint64_t offset = 0;
    for (size_t i = 0; i < finished_blocks_.size(); i++) {
        index_entries_[i].offset = offset;
        index_entries_[i].size = finished_blocks_[i].size();

        file.write(finished_blocks_[i].data(), finished_blocks_[i].size());
        offset += finished_blocks_[i].size();
    }

    uint64_t index_offset = offset;
    std::string index_data;
    for (const auto& ie : index_entries_) {
        uint16_t key_len = static_cast<uint16_t>(ie.last_key.size());
        size_t old_size = index_data.size();
        index_data.resize(old_size + 2 + key_len + 8 + 8);
        char* p = &index_data[old_size];
        std::memcpy(p, &key_len, 2); p += 2;
        std::memcpy(p, ie.last_key.data(), key_len); p += key_len;
        std::memcpy(p, &ie.offset, 8); p += 8;
        std::memcpy(p, &ie.size, 8);
    }
    file.write(index_data.data(), index_data.size());
    uint64_t index_size = index_data.size();

    uint64_t bloom_offset = index_offset + index_size;
    std::string bloom_data = bloom_filter_.Serialize();
    file.write(bloom_data.data(), bloom_data.size());
    uint64_t bloom_size = bloom_data.size();

    SstableFooter footer;
    footer.index_offset = index_offset;
    footer.index_size = index_size;
    footer.bloom_offset = bloom_offset;
    footer.bloom_size = bloom_size;
    footer.block_count = static_cast<uint32_t>(finished_blocks_.size());
    footer.smallest_key = smallest_key_;
    footer.largest_key = largest_key_;

    std::string footer_data = footer.Serialize();
    file.write(footer_data.data(), footer_data.size());

    file.flush();
    file.close();
    return true;
}

void SstableBuilder::Reset() {
    block_builder_->Reset();
    bloom_filter_.Reset();
    index_entries_.clear();
    finished_blocks_.clear();
    entry_count_ = 0;
    smallest_key_.clear();
    largest_key_.clear();
    last_key_.clear();
}

uint64_t SstableBuilder::EstimatedSize() const {
    size_t total = 0;
    for (const auto& b : finished_blocks_) total += b.size();
    total += block_builder_->EstimatedSize();
    return total;
}

}
