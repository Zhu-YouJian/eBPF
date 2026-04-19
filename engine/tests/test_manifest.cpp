#include <gtest/gtest.h>
#include "manifest.h"
#include <filesystem>

using namespace sagedb;

class ManifestTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path().string() + "\\sagedb_test_manifest";
        std::filesystem::remove_all(test_dir_);
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }
    std::string test_dir_;
};

TEST_F(ManifestTest, CreateAndLoad) {
    {
        Manifest manifest(test_dir_);
        EXPECT_TRUE(manifest.Load());
    }

    Manifest manifest(test_dir_);
    EXPECT_TRUE(manifest.Load());
    auto levels = manifest.GetLevelFiles();
    EXPECT_EQ(levels.size(), 7u);
}

TEST_F(ManifestTest, ApplyEdit) {
    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    VersionEdit edit;
    SstableMeta meta;
    meta.file_number = 1;
    meta.level = 0;
    meta.filepath = test_dir_ + "\\sst_1.sst";
    meta.smallest_key = "a";
    meta.largest_key = "z";
    meta.file_size = 1024;
    meta.block_count = 10;
    edit.new_files.push_back(meta);

    manifest.ApplyEdit(edit);

    auto levels = manifest.GetLevelFiles();
    EXPECT_EQ(levels[0].size(), 1u);
    EXPECT_EQ(levels[0][0].file_number, 1u);
    EXPECT_EQ(levels[0][0].smallest_key, "a");
}

TEST_F(ManifestTest, NextFileNumber) {
    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    uint64_t num1 = manifest.NextFileNumber();
    uint64_t num2 = manifest.NextFileNumber();
    EXPECT_EQ(num1 + 1, num2);
}

TEST_F(ManifestTest, PersistAndReload) {
    {
        Manifest manifest(test_dir_);
        ASSERT_TRUE(manifest.Load());

        VersionEdit edit;
        SstableMeta meta;
        meta.file_number = 1;
        meta.level = 0;
        meta.filepath = test_dir_ + "\\sst_1.sst";
        meta.smallest_key = "a";
        meta.largest_key = "z";
        meta.file_size = 1024;
        meta.block_count = 10;
        edit.new_files.push_back(meta);
        manifest.ApplyEdit(edit);
    }

    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    auto levels = manifest.GetLevelFiles();
    EXPECT_EQ(levels[0].size(), 1u);
    EXPECT_EQ(levels[0][0].file_number, 1u);
}

TEST_F(ManifestTest, DeleteFilePersist) {
    {
        Manifest manifest(test_dir_);
        ASSERT_TRUE(manifest.Load());

        VersionEdit edit;
        SstableMeta meta;
        meta.file_number = 1;
        meta.level = 0;
        meta.filepath = test_dir_ + "\\sst_1.sst";
        meta.smallest_key = "a";
        meta.largest_key = "z";
        meta.file_size = 1024;
        meta.block_count = 10;
        edit.new_files.push_back(meta);
        manifest.ApplyEdit(edit);

        VersionEdit del_edit;
        del_edit.deleted_files.push_back(1);
        manifest.ApplyEdit(del_edit);
    }

    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    auto levels = manifest.GetLevelFiles();
    EXPECT_EQ(levels[0].size(), 0u);
}

TEST_F(ManifestTest, GetL0FileCount) {
    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    VersionEdit edit;
    for (int i = 0; i < 3; i++) {
        SstableMeta meta;
        meta.file_number = manifest.NextFileNumber();
        meta.level = 0;
        meta.filepath = test_dir_ + "\\sst_" + std::to_string(meta.file_number) + ".sst";
        meta.smallest_key = "a" + std::to_string(i);
        meta.largest_key = "z" + std::to_string(i);
        edit.new_files.push_back(meta);
    }
    manifest.ApplyEdit(edit);

    EXPECT_EQ(manifest.GetL0FileCount(), 3u);
}

TEST_F(ManifestTest, MultiLevelFiles) {
    Manifest manifest(test_dir_);
    ASSERT_TRUE(manifest.Load());

    VersionEdit edit;
    SstableMeta meta0;
    meta0.file_number = 1;
    meta0.level = 0;
    meta0.filepath = test_dir_ + "\\sst_1.sst";
    meta0.smallest_key = "a";
    meta0.largest_key = "z";
    edit.new_files.push_back(meta0);

    SstableMeta meta1;
    meta1.file_number = 2;
    meta1.level = 1;
    meta1.filepath = test_dir_ + "\\sst_2.sst";
    meta1.smallest_key = "a";
    meta1.largest_key = "z";
    edit.new_files.push_back(meta1);

    manifest.ApplyEdit(edit);

    auto levels = manifest.GetLevelFiles();
    EXPECT_EQ(levels[0].size(), 1u);
    EXPECT_EQ(levels[1].size(), 1u);
}
