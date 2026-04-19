#include "wal.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <cstring>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#include <sys/types.h>
#include <dirent.h>
#endif

namespace sagedb {

static const uint32_t* GetCrcTable() {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t crc = i;
            for (int j = 0; j < 8; j++) {
                if (crc & 1)
                    crc = (crc >> 1) ^ 0xEDB88320;
                else
                    crc >>= 1;
            }
            table[i] = crc;
        }
        initialized = true;
    }
    return table;
}

uint32_t Wal::ComputeCrc32(const char* data, size_t size) {
    const uint32_t* table = GetCrcTable();
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < size; i++) {
        crc = (crc >> 8) ^ table[(crc ^ (uint8_t)data[i]) & 0xFF];
    }
    return crc ^ 0xFFFFFFFF;
}

Wal::Wal(const std::string& path, SyncMode mode)
    : path_(path), sync_mode_(mode), closed_(false) {
    file_.open(path, std::ios::binary | std::ios::app | std::ios::out);
}

Wal::~Wal() {
    Close();
}

std::string Wal::EncodeRecord(uint64_t seq, const std::string& key,
                               const std::string& value, WalEntryType type) {
    uint16_t key_len = static_cast<uint16_t>(key.size());
    uint32_t val_len = static_cast<uint32_t>(value.size());
    uint16_t length = static_cast<uint16_t>(1 + 8 + 2 + 4 + key_len + val_len);

    std::string payload;
    payload.resize(length);
    char* p = &payload[0];

    uint8_t type_byte = static_cast<uint8_t>(type);
    std::memcpy(p, &type_byte, 1); p += 1;
    std::memcpy(p, &seq, 8); p += 8;
    std::memcpy(p, &key_len, 2); p += 2;
    std::memcpy(p, &val_len, 4); p += 4;
    std::memcpy(p, key.data(), key_len); p += key_len;
    std::memcpy(p, value.data(), val_len);

    uint32_t crc = ComputeCrc32(payload.data(), payload.size());

    std::string record;
    record.resize(4 + 2 + length);
    p = &record[0];
    std::memcpy(p, &crc, 4); p += 4;
    uint16_t len_field = length;
    std::memcpy(p, &len_field, 2); p += 2;
    std::memcpy(p, payload.data(), length);

    return record;
}

bool Wal::DecodeRecord(const char* data, size_t size, WalRecord* record) {
    if (size < 6) return false;

    std::memcpy(&record->crc32, data, 4);
    std::memcpy(&record->length, data + 4, 2);

    if (size < static_cast<size_t>(6 + record->length)) return false;

    const char* payload = data + 6;
    uint32_t computed_crc = ComputeCrc32(payload, record->length);
    if (computed_crc != record->crc32) return false;

    const char* p = payload;
    uint8_t type_byte;
    std::memcpy(&type_byte, p, 1); p += 1;
    record->type = static_cast<WalEntryType>(type_byte);
    std::memcpy(&record->sequence_number, p, 8); p += 8;
    std::memcpy(&record->key_length, p, 2); p += 2;
    std::memcpy(&record->value_length, p, 4); p += 4;

    if (record->key_length > 0) {
        record->key.assign(p, record->key_length);
        p += record->key_length;
    }
    if (record->value_length > 0) {
        record->value.assign(p, record->value_length);
    }

    return true;
}

bool Wal::Append(uint64_t seq, const std::string& key,
                  const std::string& value, WalEntryType type) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_ || !file_.is_open()) return false;

    std::string record = EncodeRecord(seq, key, value, type);
    file_.write(record.data(), record.size());

    if (sync_mode_ == kSyncEveryWrite) {
        file_.flush();
    }
    return file_.good();
}

bool Wal::Sync() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_.is_open()) return false;
    file_.flush();
    return file_.good();
}

bool Wal::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_) return true;
    closed_ = true;
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
    return true;
}

std::vector<WalRecord> Wal::Recover(const std::string& path) {
    std::vector<WalRecord> records;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return records;

    file.seekg(0, std::ios::end);
    size_t file_size = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);

    std::string data(file_size, '\0');
    file.read(&data[0], file_size);
    file.close();

    size_t pos = 0;
    while (pos < file_size) {
        WalRecord record;
        if (!DecodeRecord(data.data() + pos, file_size - pos, &record)) {
            break;
        }
        records.push_back(std::move(record));
        pos += 6 + record.length;
    }

    return records;
}

std::string Wal::WalFileName(const std::string& db_path, uint64_t seq) {
    return db_path + "\\wal_" + std::to_string(seq) + ".log";
}

std::vector<std::string> Wal::ListWalFiles(const std::string& db_path) {
    std::vector<std::string> files;
    namespace fs = std::filesystem;
    if (!fs::exists(db_path)) return files;

    for (const auto& entry : fs::directory_iterator(db_path)) {
        if (entry.is_regular_file()) {
            std::string name = entry.path().filename().string();
            if (name.substr(0, 4) == "wal_" && name.substr(name.size() - 4) == ".log") {
                files.push_back(entry.path().string());
            }
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

}
