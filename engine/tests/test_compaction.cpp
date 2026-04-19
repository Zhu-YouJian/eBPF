#include <gtest/gtest.h>
#include "compaction.h"
#include "sstable.h"
#include "options.h"
#include <filesystem>

using namespace sagedb;

class CompactionTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path().string() + "\\sagedb_test_compaction";
        std::filesystem::remove_all(test_dir_);
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }

    std::string MakeSST(const std::vector<std::pair<std::string, std::string>>& entries,
                         uint64_t file_num) {
        std::string path = test_dir_ + "\\sst_" + std::to_string(file_num) + ".sst";
        Options opts;
        SstableBuilder builder(opts);
        for (const auto& [k, v] : entries) {
            builder.Add(k, v);
        }
        builder.Finish(path);
        return path;
    }

    std::string test_dir_;
};

TEST_F(CompactionTest, NeedsCompaction) {
    Options opts;
    CompactionScheduler scheduler(opts);
    EXPECT_FALSE(scheduler.NeedsCompaction(0, {}));
    EXPECT_FALSE(scheduler.NeedsCompaction(3, {}));
    EXPECT_TRUE(scheduler.NeedsCompaction(8, {}));
}

TEST_F(CompactionTest, NeedsCompactionByLevelSize) {
    Options opts;
    CompactionScheduler scheduler(opts);
    std::vector<uint64_t> level_sizes = {512 * 1024 * 1024, 0, 0, 0, 0, 0, 0};
    EXPECT_TRUE(scheduler.NeedsCompaction(0, level_sizes));
}

TEST_F(CompactionTest, PickCompactionL0) {
    Options opts;
    CompactionScheduler scheduler(opts);

    auto path1 = MakeSST({{"a", "1"}, {"b", "2"}}, 1);
    auto path2 = MakeSST({{"c", "3"}, {"d", "4"}}, 2);

    auto r1 = SstableReader::Open(path1);
    auto r2 = SstableReader::Open(path2);
    ASSERT_NE(r1, nullptr);
    ASSERT_NE(r2, nullptr);

    std::vector<SstableMeta> level_files;
    SstableMeta meta1, meta2;
    meta1.file_number = 1; meta1.level = 0; meta1.filepath = path1;
    meta2.file_number = 2; meta2.level = 0; meta2.filepath = path2;
    level_files.push_back(meta1);
    level_files.push_back(meta2);

    std::vector<uint64_t> level_sizes(7, 0);
    auto task = scheduler.PickCompaction(8, level_files, level_sizes);
    EXPECT_FALSE(task.input_files.empty());
}

TEST_F(CompactionTest, MergeSstables) {
    Options opts;
    CompactionScheduler scheduler(opts);

    auto path1 = MakeSST({{"a", "1"}, {"c", "3"}}, 1);
    auto path2 = MakeSST({{"b", "2"}, {"d", "4"}}, 2);

    auto r1 = SstableReader::Open(path1);
    auto r2 = SstableReader::Open(path2);

    std::vector<std::unique_ptr<SstableReader>> readers;
    readers.push_back(std::move(r1));
    readers.push_back(std::move(r2));

    auto merged = scheduler.MergeSstables(readers);
    ASSERT_EQ(merged.size(), 4u);
    EXPECT_EQ(merged[0].first, "a");
    EXPECT_EQ(merged[1].first, "b");
    EXPECT_EQ(merged[2].first, "c");
    EXPECT_EQ(merged[3].first, "d");
}

TEST_F(CompactionTest, MergeSstablesDedup) {
    Options opts;
    CompactionScheduler scheduler(opts);

    auto path1 = MakeSST({{"a", "1"}, {"b", "2"}}, 1);
    auto path2 = MakeSST({{"c", "3"}, {"d", "4"}}, 2);

    auto r1 = SstableReader::Open(path1);
    auto r2 = SstableReader::Open(path2);

    std::vector<std::unique_ptr<SstableReader>> readers;
    readers.push_back(std::move(r1));
    readers.push_back(std::move(r2));

    auto merged = scheduler.MergeSstables(readers);
    ASSERT_EQ(merged.size(), 4u);

    std::vector<std::string> keys;
    for (const auto& [k, v] : merged) {
        keys.push_back(k);
    }
    std::vector<std::string> expected = {"a", "b", "c", "d"};
    EXPECT_EQ(keys, expected);
}

TEST_F(CompactionTest, MaxBytesForLevel) {
    Options opts;
    CompactionScheduler scheduler(opts);
    uint64_t level1 = scheduler.MaxBytesForLevel(1);
    uint64_t level2 = scheduler.MaxBytesForLevel(2);
    EXPECT_GT(level1, 0u);
    EXPECT_GT(level2, level1);
}
