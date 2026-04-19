#pragma once

#include <string>
#include <cstdint>
#include <vector>
#include <fstream>
#include <mutex>

namespace sagedb {

enum class WalEntryType : uint8_t {
    kPut = 0,
    kDelete = 1,
    kEof = 2,
};

struct WalRecord {
    uint32_t crc32;
    uint16_t length;
    uint64_t sequence_number;
    uint16_t key_length;
    uint32_t value_length;
    std::string key;
    std::string value;
    WalEntryType type;
};

class Wal {
public:
    enum SyncMode {
        kSyncEveryWrite = 0,
        kSyncEverySecond = 1,
        kSyncBatch = 2,
    };

    explicit Wal(const std::string& path, SyncMode mode = kSyncEverySecond);
    ~Wal();

    Wal(const Wal&) = delete;
    Wal& operator=(const Wal&) = delete;

    bool Append(uint64_t seq, const std::string& key,
                const std::string& value, WalEntryType type);
    bool Sync();
    bool Close();

    static std::vector<WalRecord> Recover(const std::string& path);

    static std::string WalFileName(const std::string& db_path, uint64_t seq);
    static std::vector<std::string> ListWalFiles(const std::string& db_path);

private:
    std::string EncodeRecord(uint64_t seq, const std::string& key,
                             const std::string& value, WalEntryType type);
    static bool DecodeRecord(const char* data, size_t size, WalRecord* record);
    static uint32_t ComputeCrc32(const char* data, size_t size);

    std::string path_;
    SyncMode sync_mode_;
    std::ofstream file_;
    std::mutex mutex_;
    bool closed_;
};

}
