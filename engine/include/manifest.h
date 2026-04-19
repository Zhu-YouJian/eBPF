#pragma once

#include "sstable.h"
#include <string>
#include <cstdint>
#include <vector>
#include <mutex>

namespace sagedb {

struct VersionEdit {
    uint64_t next_file_number = 0;
    std::vector<SstableMeta> new_files;
    std::vector<uint64_t> deleted_files;
};

class Manifest {
public:
    explicit Manifest(const std::string& db_path);
    ~Manifest() = default;

    bool Load();
    bool ApplyEdit(const VersionEdit& edit);

    uint64_t NextFileNumber();
    std::vector<std::vector<SstableMeta>> GetLevelFiles() const;
    uint32_t GetL0FileCount() const;
    std::vector<uint64_t> GetLevelSizes() const;

    void AddFile(uint32_t level, const SstableMeta& meta);
    void RemoveFile(uint32_t level, uint64_t file_number);

    std::string ManifestFilePath() const;

private:
    bool WriteEdit(const VersionEdit& edit);

    std::string db_path_;
    mutable std::mutex mutex_;
    std::vector<std::vector<SstableMeta>> levels_;
    uint64_t next_file_number_;
};

}
