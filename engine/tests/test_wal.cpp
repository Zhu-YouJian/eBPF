#include <gtest/gtest.h>
#include "wal.h"
#include <filesystem>

using namespace sagedb;

class WalTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path().string() + "\\sagedb_test_wal";
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }
    std::string test_dir_;
};

TEST_F(WalTest, AppendAndRecover) {
    std::string wal_path = test_dir_ + "\\test.wal";
    {
        Wal wal(wal_path, Wal::kSyncEveryWrite);
        EXPECT_TRUE(wal.Append(1, "key1", "value1", WalEntryType::kPut));
        EXPECT_TRUE(wal.Append(2, "key2", "value2", WalEntryType::kPut));
        EXPECT_TRUE(wal.Append(3, "key3", "value3", WalEntryType::kPut));
        EXPECT_TRUE(wal.Close());
    }

    auto records = Wal::Recover(wal_path);
    ASSERT_EQ(records.size(), 3u);

    EXPECT_EQ(records[0].sequence_number, 1u);
    EXPECT_EQ(records[0].key, "key1");
    EXPECT_EQ(records[0].value, "value1");

    EXPECT_EQ(records[1].sequence_number, 2u);
    EXPECT_EQ(records[1].key, "key2");
    EXPECT_EQ(records[1].value, "value2");

    EXPECT_EQ(records[2].sequence_number, 3u);
    EXPECT_EQ(records[2].key, "key3");
    EXPECT_EQ(records[2].value, "value3");
}

TEST_F(WalTest, DeleteEntry) {
    std::string wal_path = test_dir_ + "\\test_delete.wal";
    {
        Wal wal(wal_path, Wal::kSyncEveryWrite);
        EXPECT_TRUE(wal.Append(1, "key1", "value1", WalEntryType::kPut));
        EXPECT_TRUE(wal.Append(2, "key1", "", WalEntryType::kDelete));
        EXPECT_TRUE(wal.Close());
    }

    auto records = Wal::Recover(wal_path);
    ASSERT_EQ(records.size(), 2u);
    EXPECT_EQ(records[0].type, WalEntryType::kPut);
    EXPECT_EQ(records[1].type, WalEntryType::kDelete);
}

TEST_F(WalTest, EmptyWal) {
    std::string wal_path = test_dir_ + "\\empty.wal";
    {
        Wal wal(wal_path, Wal::kSyncEveryWrite);
        EXPECT_TRUE(wal.Close());
    }

    auto records = Wal::Recover(wal_path);
    EXPECT_TRUE(records.empty());
}

TEST_F(WalTest, CrcValidation) {
    std::string wal_path = test_dir_ + "\\crc.wal";
    {
        Wal wal(wal_path, Wal::kSyncEveryWrite);
        EXPECT_TRUE(wal.Append(1, "key1", "value1", WalEntryType::kPut));
        EXPECT_TRUE(wal.Close());
    }

    auto records = Wal::Recover(wal_path);
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].key, "key1");
}

TEST_F(WalTest, ListWalFiles) {
    {
        Wal wal1(test_dir_ + "\\wal_1.log", Wal::kSyncEveryWrite);
        Wal wal2(test_dir_ + "\\wal_2.log", Wal::kSyncEveryWrite);
        wal1.Close();
        wal2.Close();
    }

    auto files = Wal::ListWalFiles(test_dir_);
    EXPECT_GE(files.size(), 2u);
}

TEST_F(WalTest, WalFileName) {
    std::string name = Wal::WalFileName("C:\\db", 42);
    EXPECT_NE(name.find("wal_42"), std::string::npos);
}
