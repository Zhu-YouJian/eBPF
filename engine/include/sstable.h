#pragma once

#include "block.h"
#include "bloom_filter.h"
#include "options.h"
#include <string>
#include <cstdint>
#include <vector>
#include <memory>

namespace sagedb {

struct IndexEntry {
    std::string last_key;
    uint64_t offset;
    uint64_t size;
};

struct SstableFooter {
    uint64_t index_offset;
    uint64_t index_size;
    uint64_t bloom_offset;
    uint64_t bloom_size;
    uint32_t block_count;
    uint32_t level;
    uint64_t file_number;
    std::string smallest_key;
    std::string largest_key;

    std::string Serialize() const;
    static SstableFooter Deserialize(const char* data, size_t size);
    static constexpr size_t kTrailerSize = 12;
    static constexpr uint64_t kMagicNumber = 0x5A676544424C5445ULL;
};

class SstableBuilder {
public:
    explicit SstableBuilder(const Options& options);
    ~SstableBuilder() = default;

    void Add(const std::string& key, const std::string& value,
             EntryType type = EntryType::kPut, uint64_t seq = 0);
    bool Finish(const std::string& filepath);
    void Reset();

    uint64_t EstimatedSize() const;
    uint64_t EntryCount() const { return entry_count_; }

private:
    void FlushCurrentBlock();
    void WriteIndexBlock(std::ofstream& file);
    void WriteBloomFilter(std::ofstream& file);
    void WriteFooter(std::ofstream& file);

    std::unique_ptr<BlockBuilder> block_builder_;
    BloomFilter bloom_filter_;
    std::vector<IndexEntry> index_entries_;
    std::vector<std::string> finished_blocks_;
    uint64_t entry_count_;
    std::string smallest_key_;
    std::string largest_key_;
    std::string last_key_;
};

struct SstableMeta {
    uint64_t file_number;
    uint32_t level;
    std::string filepath;
    std::string smallest_key;
    std::string largest_key;
    uint64_t file_size;
    uint32_t block_count;
};

class SstableReader {
public:
    static std::unique_ptr<SstableReader> Open(const std::string& filepath);

    bool Get(const std::string& key, std::string* value,
             EntryType* type = nullptr) const;

    const SstableFooter& Footer() const { return footer_; }
    const std::string& FilePath() const { return filepath_; }

    class Iterator {
    public:
        Iterator(const SstableReader* reader);
        void SeekToFirst();
        void Seek(const std::string& key);
        void Next();
        bool Valid() const;
        const std::string& Key() const;
        const std::string& Value() const;
        EntryType Type() const { return current_type_; }
        uint64_t SequenceNumber() const { return current_seq_; }

    private:
        void LoadBlock(uint32_t block_index);
        const SstableReader* reader_;
        uint32_t current_block_;
        uint32_t current_entry_;
        std::unique_ptr<Block> current_block_data_;
        std::string key_;
        std::string value_;
        EntryType current_type_ = EntryType::kPut;
        uint64_t current_seq_ = 0;
        bool valid_;
    };

    std::unique_ptr<Iterator> NewIterator() const;

private:
    SstableReader() = default;
    std::string ReadBlock(uint64_t offset, uint64_t size) const;

    std::string filepath_;
    SstableFooter footer_;
    BloomFilter bloom_;
    std::vector<IndexEntry> index_;
    mutable std::string file_data_;
};

}
