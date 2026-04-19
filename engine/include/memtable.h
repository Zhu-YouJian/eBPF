#pragma once

#include "skiplist.h"
#include "options.h"
#include <memory>
#include <mutex>
#include <atomic>
#include <string>

namespace sagedb {

class MemTable {
public:
    explicit MemTable(const Options& options);
    ~MemTable();

    MemTable(const MemTable&) = delete;
    MemTable& operator=(const MemTable&) = delete;

    void Put(const std::string& key, const std::string& value, uint64_t seq);
    void Delete(const std::string& key, uint64_t seq);
    bool Get(const std::string& key, uint64_t seq,
             std::string* value, EntryType* type) const;

    uint64_t GetSize() const;
    uint64_t GetEntryCount() const;
    bool ShouldFlush(const Options& options) const;

    std::unique_ptr<SkipList::Iterator> NewIterator() const;

private:
    std::unique_ptr<SkipList> table_;
    std::atomic<uint64_t> entry_count_;
};

}
