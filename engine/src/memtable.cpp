#include "memtable.h"

namespace sagedb {

MemTable::MemTable(const Options& options)
    : table_(std::make_unique<SkipList>()),
      entry_count_(0) {}

MemTable::~MemTable() = default;

void MemTable::Put(const std::string& key, const std::string& value, uint64_t seq) {
    table_->Insert(key, value, seq, EntryType::kPut);
    entry_count_.fetch_add(1, std::memory_order_relaxed);
}

void MemTable::Delete(const std::string& key, uint64_t seq) {
    table_->Delete(key, seq);
    entry_count_.fetch_add(1, std::memory_order_relaxed);
}

bool MemTable::Get(const std::string& key, uint64_t seq,
                    std::string* value, EntryType* type) const {
    return table_->Get(key, seq, value, type);
}

uint64_t MemTable::GetSize() const {
    return table_->GetSize();
}

uint64_t MemTable::GetEntryCount() const {
    return entry_count_.load(std::memory_order_relaxed);
}

bool MemTable::ShouldFlush(const Options& options) const {
    return GetSize() >= options.GetWriteBufferSize();
}

std::unique_ptr<SkipList::Iterator> MemTable::NewIterator() const {
    return table_->NewIterator();
}

}
