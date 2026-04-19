#include "kv_engine.h"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <unordered_map>

namespace sagedb {

KVEngine::KVEngine()
    : sequence_number_(0), opened_(false) {}

KVEngine::~KVEngine() {
    Close();
}

Status KVEngine::Open(const std::string& db_path) {
    if (opened_) return Status::kInvalidArgument;

    db_path_ = db_path;

    namespace fs = std::filesystem;
    if (!fs::exists(db_path)) {
        fs::create_directories(db_path);
    }

    manifest_ = std::make_unique<Manifest>(db_path);
    if (!manifest_->Load()) {
        return Status::kCorruption;
    }

    block_cache_ = std::make_unique<BlockCache>(64 * 1024 * 1024);

    if (Recover() != Status::kOk) {
        return Status::kCorruption;
    }

    memtable_ = std::make_unique<MemTable>(options_);

    std::string wal_path = Wal::WalFileName(db_path, sequence_number_.load());
    wal_ = std::make_unique<Wal>(wal_path, Wal::kSyncEverySecond);

    compaction_scheduler_ = std::make_unique<CompactionScheduler>(options_);
    compaction_scheduler_->Start([this](const CompactionTask& task) {
        DoCompaction(task);
    });

    opened_.store(true, std::memory_order_release);
    return Status::kOk;
}

Status KVEngine::Close() {
    if (!opened_.load(std::memory_order_acquire)) return Status::kOk;

    opened_.store(false, std::memory_order_release);

    if (compaction_scheduler_) {
        compaction_scheduler_->Stop();
    }

    if (memtable_ && memtable_->GetEntryCount() > 0) {
        FlushMemTable();
    }

    if (wal_) {
        wal_->Close();
    }

    return Status::kOk;
}

Status KVEngine::Put(const std::string& key, const std::string& value) {
    if (!opened_.load(std::memory_order_acquire)) return Status::kInvalidArgument;

    std::lock_guard<std::mutex> lock(write_mutex_);

    Status s = MakeRoomForWrite();
    if (s != Status::kOk) return s;

    uint64_t seq = sequence_number_.fetch_add(1, std::memory_order_relaxed);

    if (wal_) {
        if (!wal_->Append(seq, key, value, WalEntryType::kPut)) {
            return Status::kIOError;
        }
    }

    memtable_->Put(key, value, seq);

    return Status::kOk;
}

Status KVEngine::Get(const std::string& key, std::string* value) {
    if (!opened_.load(std::memory_order_acquire)) return Status::kInvalidArgument;

    return GetInternal(key, value);
}

Status KVEngine::Delete(const std::string& key) {
    if (!opened_.load(std::memory_order_acquire)) return Status::kInvalidArgument;

    std::lock_guard<std::mutex> lock(write_mutex_);

    Status s = MakeRoomForWrite();
    if (s != Status::kOk) return s;

    uint64_t seq = sequence_number_.fetch_add(1, std::memory_order_relaxed);

    if (wal_) {
        if (!wal_->Append(seq, key, "", WalEntryType::kDelete)) {
            return Status::kIOError;
        }
    }

    memtable_->Delete(key, seq);

    return Status::kOk;
}

Status KVEngine::Scan(const std::string& start, const std::string& limit,
                       std::vector<std::pair<std::string, std::string>>* results) {
    if (!opened_.load(std::memory_order_acquire)) return Status::kInvalidArgument;

    results->clear();

    std::unordered_map<std::string, std::pair<std::string, bool>> merged;

    auto iter = memtable_->NewIterator();
    iter->Seek(start);
    while (iter->Valid() && iter->Key() < limit) {
        if (iter->Type() == EntryType::kPut) {
            merged[iter->Key()] = {iter->Value(), true};
        } else {
            merged[iter->Key()] = {"", false};
        }
        iter->Next();
    }

    for (auto& imm : immutable_memtables_) {
        auto imm_iter = imm->NewIterator();
        imm_iter->Seek(start);
        while (imm_iter->Valid() && imm_iter->Key() < limit) {
            if (imm_iter->Type() == EntryType::kPut) {
                merged[imm_iter->Key()] = {imm_iter->Value(), true};
            } else {
                merged[imm_iter->Key()] = {"", false};
            }
            imm_iter->Next();
        }
    }

    for (auto& reader : sstable_readers_) {
        if (!reader) continue;
        auto sst_iter = reader->NewIterator();
        sst_iter->Seek(start);
        while (sst_iter->Valid() && sst_iter->Key() < limit) {
            if (merged.find(sst_iter->Key()) == merged.end()) {
                if (sst_iter->Type() == EntryType::kPut) {
                    merged[sst_iter->Key()] = {sst_iter->Value(), true};
                } else {
                    merged[sst_iter->Key()] = {"", false};
                }
            }
            sst_iter->Next();
        }
    }

    for (auto& [k, v] : merged) {
        if (v.second) {
            results->emplace_back(k, v.first);
        }
    }

    std::sort(results->begin(), results->end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    return Status::kOk;
}

void KVEngine::SetOption(const std::string& name, const std::string& value) {
    if (name == "write_buffer_size") {
        options_.SetWriteBufferSize(std::stoull(value));
    } else if (name == "level0_file_num_compaction_trigger") {
        options_.SetLevel0Trigger(static_cast<uint32_t>(std::stoul(value)));
    } else if (name == "max_bytes_for_level_base") {
        options_.SetMaxBytesForLevelBase(std::stoull(value));
    } else if (name == "block_size") {
        options_.SetBlockSize(static_cast<uint32_t>(std::stoul(value)));
    } else if (name == "bloom_bits_per_key") {
        options_.SetBloomBitsPerKey(static_cast<uint32_t>(std::stoul(value)));
    } else if (name == "compaction_threads") {
        options_.SetCompactionThreads(static_cast<uint32_t>(std::stoul(value)));
    }
}

EngineStats KVEngine::GetStats() const {
    EngineStats stats;
    if (!opened_.load(std::memory_order_acquire)) return stats;

    stats.memtable_size = memtable_ ? memtable_->GetSize() : 0;
    stats.l0_file_count = manifest_ ? manifest_->GetL0FileCount() : 0;
    stats.level_sizes = manifest_ ? manifest_->GetLevelSizes() : std::vector<uint64_t>();
    stats.block_cache_hit_ratio = block_cache_ ? block_cache_->HitRatio() : 0.0;
    stats.immutable_memtable_count = static_cast<uint32_t>(immutable_memtables_.size());

    uint64_t total = stats.memtable_size;
    for (auto& imm : immutable_memtables_) {
        total += imm->GetSize();
    }
    for (size_t i = 0; i < stats.level_sizes.size(); i++) {
        total += stats.level_sizes[i];
    }
    stats.total_data_size = total;

    return stats;
}

Status KVEngine::MakeRoomForWrite() {
    if (memtable_->ShouldFlush(options_)) {
        immutable_memtables_.push_back(std::move(memtable_));
        memtable_ = std::make_unique<MemTable>(options_);

        if (wal_) {
            wal_->Close();
        }

        uint64_t seq = sequence_number_.load(std::memory_order_relaxed);
        std::string wal_path = Wal::WalFileName(db_path_, seq);
        wal_ = std::make_unique<Wal>(wal_path, Wal::kSyncEverySecond);

        FlushMemTable();
    }
    return Status::kOk;
}

Status KVEngine::FlushMemTable() {
    while (!immutable_memtables_.empty()) {
        auto& imm = immutable_memtables_.front();

        uint64_t file_num = manifest_->NextFileNumber();
        std::string sst_path = db_path_ + "\\sst_" + std::to_string(file_num) + ".sst";

        SstableBuilder builder(options_);
        auto iter = imm->NewIterator();
        iter->SeekToFirst();
        while (iter->Valid()) {
            builder.Add(iter->Key(), iter->Value(), iter->Type(), iter->SequenceNumber());
            iter->Next();
        }

        if (!builder.Finish(sst_path)) {
            return Status::kIOError;
        }

        SstableMeta meta;
        meta.file_number = file_num;
        meta.level = 0;
        meta.filepath = sst_path;
        meta.smallest_key = "";
        meta.largest_key = "";
        meta.block_count = static_cast<uint32_t>(builder.EntryCount());

        namespace fs = std::filesystem;
        if (fs::exists(sst_path)) {
            meta.file_size = fs::file_size(sst_path);
        }

        auto reader = SstableReader::Open(sst_path);
        if (reader) {
            meta.smallest_key = reader->Footer().smallest_key;
            meta.largest_key = reader->Footer().largest_key;
            sstable_readers_.push_back(std::move(reader));
        }

        VersionEdit edit;
        edit.new_files.push_back(meta);
        manifest_->ApplyEdit(edit);

        immutable_memtables_.erase(immutable_memtables_.begin());

        uint32_t l0_count = manifest_->GetL0FileCount();
        auto level_files_all = manifest_->GetLevelFiles();
        std::vector<SstableMeta> all_files;
        for (auto& level : level_files_all) {
            for (auto& f : level) {
                all_files.push_back(f);
            }
        }
        auto level_sizes = manifest_->GetLevelSizes();

        if (compaction_scheduler_ &&
            compaction_scheduler_->NeedsCompaction(l0_count, level_sizes)) {
            compaction_scheduler_->Notify(l0_count, all_files, level_sizes);
        }
    }

    return Status::kOk;
}

Status KVEngine::Recover() {
    auto wal_files = Wal::ListWalFiles(db_path_);
    for (const auto& wal_path : wal_files) {
        auto records = Wal::Recover(wal_path);
        for (const auto& record : records) {
            if (record.type == WalEntryType::kPut) {
                if (!memtable_) {
                    memtable_ = std::make_unique<MemTable>(options_);
                }
                memtable_->Put(record.key, record.value, record.sequence_number);
                if (record.sequence_number >= sequence_number_.load()) {
                    sequence_number_.store(record.sequence_number + 1);
                }
            } else if (record.type == WalEntryType::kDelete) {
                if (!memtable_) {
                    memtable_ = std::make_unique<MemTable>(options_);
                }
                memtable_->Delete(record.key, record.sequence_number);
                if (record.sequence_number >= sequence_number_.load()) {
                    sequence_number_.store(record.sequence_number + 1);
                }
            }
        }
    }

    auto level_files = manifest_->GetLevelFiles();
    for (auto& level : level_files) {
        for (auto& meta : level) {
            auto reader = SstableReader::Open(meta.filepath);
            if (reader) {
                sstable_readers_.push_back(std::move(reader));
            }
        }
    }

    return Status::kOk;
}

void KVEngine::DoCompaction(const CompactionTask& task) {
    std::vector<std::unique_ptr<SstableReader>> input_readers;
    for (const auto& meta : task.input_files) {
        auto reader = SstableReader::Open(meta.filepath);
        if (reader) {
            input_readers.push_back(std::move(reader));
        }
    }

    auto merged = CompactionScheduler::MergeSstables(input_readers);

    if (merged.empty()) return;

    uint64_t file_num = manifest_->NextFileNumber();
    std::string sst_path = db_path_ + "\\sst_" + std::to_string(file_num) + ".sst";

    SstableBuilder builder(options_);
    for (const auto& [k, v] : merged) {
        builder.Add(k, v);
    }

    if (!builder.Finish(sst_path)) return;

    SstableMeta meta;
    meta.file_number = file_num;
    meta.level = task.level + 1;
    meta.filepath = sst_path;
    meta.block_count = static_cast<uint32_t>(builder.EntryCount());

    namespace fs = std::filesystem;
    if (fs::exists(sst_path)) {
        meta.file_size = fs::file_size(sst_path);
    }

    auto reader = SstableReader::Open(sst_path);
    if (reader) {
        meta.smallest_key = reader->Footer().smallest_key;
        meta.largest_key = reader->Footer().largest_key;
        sstable_readers_.push_back(std::move(reader));
    }

    VersionEdit edit;
    edit.new_files.push_back(meta);
    for (const auto& input : task.input_files) {
        edit.deleted_files.push_back(input.file_number);
    }
    manifest_->ApplyEdit(edit);

    for (const auto& input : task.input_files) {
        namespace fs2 = std::filesystem;
        if (fs2::exists(input.filepath)) {
            fs2::remove(input.filepath);
        }
    }
}

Status KVEngine::GetInternal(const std::string& key, std::string* value) {
    if (memtable_) {
        EntryType type;
        if (memtable_->Get(key, sequence_number_.load(), value, &type)) {
            if (type == EntryType::kDelete) return Status::kNotFound;
            return Status::kOk;
        }
    }

    for (auto& imm : immutable_memtables_) {
        EntryType type;
        if (imm->Get(key, sequence_number_.load(), value, &type)) {
            if (type == EntryType::kDelete) return Status::kNotFound;
            return Status::kOk;
        }
    }

    for (auto& reader : sstable_readers_) {
        if (!reader) continue;
        EntryType type;
        if (reader->Get(key, value, &type)) {
            if (type == EntryType::kDelete) return Status::kNotFound;
            return Status::kOk;
        }
    }

    return Status::kNotFound;
}

}
