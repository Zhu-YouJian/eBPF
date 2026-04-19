#include "manifest.h"
#include <fstream>
#include <filesystem>
#include <cstring>

namespace sagedb {

Manifest::Manifest(const std::string& db_path)
    : db_path_(db_path), next_file_number_(1) {
    levels_.resize(7);
}

bool Manifest::Load() {
    std::string path = ManifestFilePath();
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return true;

    while (file.good()) {
        uint8_t record_type;
        if (!file.read(reinterpret_cast<char*>(&record_type), sizeof(uint8_t))) break;

        if (record_type == 0) {
            uint32_t level;
            if (!file.read(reinterpret_cast<char*>(&level), sizeof(uint32_t))) break;

            SstableMeta meta;
            if (!file.read(reinterpret_cast<char*>(&meta.file_number), sizeof(uint64_t))) break;
            if (!file.read(reinterpret_cast<char*>(&meta.file_size), sizeof(uint64_t))) break;
            if (!file.read(reinterpret_cast<char*>(&meta.block_count), sizeof(uint32_t))) break;

            uint16_t key_len;
            if (!file.read(reinterpret_cast<char*>(&key_len), sizeof(uint16_t))) break;
            meta.smallest_key.resize(key_len);
            if (!file.read(&meta.smallest_key[0], key_len)) break;

            if (!file.read(reinterpret_cast<char*>(&key_len), sizeof(uint16_t))) break;
            meta.largest_key.resize(key_len);
            if (!file.read(&meta.largest_key[0], key_len)) break;

            uint16_t path_len;
            if (!file.read(reinterpret_cast<char*>(&path_len), sizeof(uint16_t))) break;
            meta.filepath.resize(path_len);
            if (!file.read(&meta.filepath[0], path_len)) break;

            meta.level = level;
            if (level < levels_.size()) {
                levels_[level].push_back(meta);
            }

            if (meta.file_number >= next_file_number_) {
                next_file_number_ = meta.file_number + 1;
            }
        } else if (record_type == 1) {
            uint32_t level;
            if (!file.read(reinterpret_cast<char*>(&level), sizeof(uint32_t))) break;
            uint64_t file_number;
            if (!file.read(reinterpret_cast<char*>(&file_number), sizeof(uint64_t))) break;

            if (level < levels_.size()) {
                auto& files = levels_[level];
                files.erase(
                    std::remove_if(files.begin(), files.end(),
                                   [file_number](const SstableMeta& m) {
                                       return m.file_number == file_number;
                                   }),
                    files.end());
            }
        }
    }

    file.close();
    return true;
}

bool Manifest::ApplyEdit(const VersionEdit& edit) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!WriteEdit(edit)) return false;

    for (const auto& meta : edit.new_files) {
        if (meta.level < levels_.size()) {
            levels_[meta.level].push_back(meta);
        }
    }

    for (uint64_t file_num : edit.deleted_files) {
        for (auto& level : levels_) {
            level.erase(
                std::remove_if(level.begin(), level.end(),
                               [file_num](const SstableMeta& m) {
                                   return m.file_number == file_num;
                               }),
                level.end());
        }
    }

    if (edit.next_file_number > next_file_number_) {
        next_file_number_ = edit.next_file_number;
    }

    return true;
}

bool Manifest::WriteEdit(const VersionEdit& edit) {
    std::string path = ManifestFilePath();
    std::ofstream file(path, std::ios::binary | std::ios::app);
    if (!file.is_open()) return false;

    for (const auto& meta : edit.new_files) {
        uint8_t record_type = 0;
        file.write(reinterpret_cast<const char*>(&record_type), sizeof(uint8_t));
        file.write(reinterpret_cast<const char*>(&meta.level), sizeof(uint32_t));
        file.write(reinterpret_cast<const char*>(&meta.file_number), sizeof(uint64_t));
        file.write(reinterpret_cast<const char*>(&meta.file_size), sizeof(uint64_t));
        file.write(reinterpret_cast<const char*>(&meta.block_count), sizeof(uint32_t));

        uint16_t len = static_cast<uint16_t>(meta.smallest_key.size());
        file.write(reinterpret_cast<const char*>(&len), sizeof(uint16_t));
        file.write(meta.smallest_key.data(), len);

        len = static_cast<uint16_t>(meta.largest_key.size());
        file.write(reinterpret_cast<const char*>(&len), sizeof(uint16_t));
        file.write(meta.largest_key.data(), len);

        len = static_cast<uint16_t>(meta.filepath.size());
        file.write(reinterpret_cast<const char*>(&len), sizeof(uint16_t));
        file.write(meta.filepath.data(), len);
    }

    for (uint64_t file_num : edit.deleted_files) {
        uint8_t record_type = 1;
        file.write(reinterpret_cast<const char*>(&record_type), sizeof(uint8_t));
        for (size_t lvl = 0; lvl < levels_.size(); lvl++) {
            for (const auto& m : levels_[lvl]) {
                if (m.file_number == file_num) {
                    uint32_t level = static_cast<uint32_t>(lvl);
                    file.write(reinterpret_cast<const char*>(&level), sizeof(uint32_t));
                    file.write(reinterpret_cast<const char*>(&file_num), sizeof(uint64_t));
                    break;
                }
            }
        }
    }

    file.flush();
    file.close();
    return true;
}

uint64_t Manifest::NextFileNumber() {
    std::lock_guard<std::mutex> lock(mutex_);
    return next_file_number_++;
}

std::vector<std::vector<SstableMeta>> Manifest::GetLevelFiles() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return levels_;
}

uint32_t Manifest::GetL0FileCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<uint32_t>(levels_[0].size());
}

std::vector<uint64_t> Manifest::GetLevelSizes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<uint64_t> sizes(levels_.size(), 0);
    for (size_t i = 0; i < levels_.size(); i++) {
        for (const auto& meta : levels_[i]) {
            sizes[i] += meta.file_size;
        }
    }
    return sizes;
}

void Manifest::AddFile(uint32_t level, const SstableMeta& meta) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (level < levels_.size()) {
        levels_[level].push_back(meta);
    }
}

void Manifest::RemoveFile(uint32_t level, uint64_t file_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (level < levels_.size()) {
        auto& files = levels_[level];
        files.erase(
            std::remove_if(files.begin(), files.end(),
                           [file_number](const SstableMeta& m) {
                               return m.file_number == file_number;
                           }),
            files.end());
    }
}

std::string Manifest::ManifestFilePath() const {
    return db_path_ + "\\MANIFEST";
}

}
