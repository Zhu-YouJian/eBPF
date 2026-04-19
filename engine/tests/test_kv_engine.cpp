#include <gtest/gtest.h>
#include "kv_engine.h"
#include <filesystem>

using namespace sagedb;

class KVEngineTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path().string() + "\\sagedb_test_engine";
        std::filesystem::remove_all(test_dir_);
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        if (engine_.IsOpen()) {
            engine_.Close();
        }
        std::filesystem::remove_all(test_dir_);
    }
    std::string test_dir_;
    KVEngine engine_;
};

TEST_F(KVEngineTest, OpenAndClose) {
    EXPECT_EQ(engine_.Open(test_dir_), Status::kOk);
    EXPECT_TRUE(engine_.IsOpen());
    EXPECT_EQ(engine_.Close(), Status::kOk);
    EXPECT_FALSE(engine_.IsOpen());
}

TEST_F(KVEngineTest, PutAndGet) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    EXPECT_EQ(engine_.Put("key1", "value1"), Status::kOk);
    EXPECT_EQ(engine_.Put("key2", "value2"), Status::kOk);

    std::string value;
    EXPECT_EQ(engine_.Get("key1", &value), Status::kOk);
    EXPECT_EQ(value, "value1");
    EXPECT_EQ(engine_.Get("key2", &value), Status::kOk);
    EXPECT_EQ(value, "value2");
}

TEST_F(KVEngineTest, GetNotFound) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    std::string value;
    EXPECT_EQ(engine_.Get("nonexistent", &value), Status::kNotFound);
}

TEST_F(KVEngineTest, Delete) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    EXPECT_EQ(engine_.Put("key1", "value1"), Status::kOk);
    EXPECT_EQ(engine_.Delete("key1"), Status::kOk);

    std::string value;
    EXPECT_EQ(engine_.Get("key1", &value), Status::kNotFound);
}

TEST_F(KVEngineTest, Scan) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    engine_.Put("a", "1");
    engine_.Put("b", "2");
    engine_.Put("c", "3");
    engine_.Put("d", "4");

    std::vector<std::pair<std::string, std::string>> results;
    EXPECT_EQ(engine_.Scan("b", "d", &results), Status::kOk);
    EXPECT_GE(results.size(), 2u);

    bool found_b = false, found_c = false;
    for (const auto& [k, v] : results) {
        if (k == "b") found_b = true;
        if (k == "c") found_c = true;
    }
    EXPECT_TRUE(found_b);
    EXPECT_TRUE(found_c);
}

TEST_F(KVEngineTest, SetOption) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    engine_.SetOption("write_buffer_size", "33554432");
    engine_.SetOption("block_size", "8192");
    engine_.SetOption("compaction_threads", "4");

    auto stats = engine_.GetStats();
    EXPECT_EQ(stats.memtable_size, 0u);
}

TEST_F(KVEngineTest, GetStats) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    engine_.Put("key1", "value1");

    auto stats = engine_.GetStats();
    EXPECT_GT(stats.memtable_size, 0u);
    EXPECT_GE(stats.l0_file_count, 0u);
}

TEST_F(KVEngineTest, MultiplePuts) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    for (int i = 0; i < 100; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string value = "value_" + std::to_string(i);
        EXPECT_EQ(engine_.Put(key, value), Status::kOk);
    }

    for (int i = 0; i < 100; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string expected = "value_" + std::to_string(i);
        std::string value;
        EXPECT_EQ(engine_.Get(key, &value), Status::kOk);
        EXPECT_EQ(value, expected);
    }
}

TEST_F(KVEngineTest, OverwriteKey) {
    ASSERT_EQ(engine_.Open(test_dir_), Status::kOk);

    EXPECT_EQ(engine_.Put("key1", "value1"), Status::kOk);
    EXPECT_EQ(engine_.Put("key1", "value2"), Status::kOk);

    std::string value;
    EXPECT_EQ(engine_.Get("key1", &value), Status::kOk);
    EXPECT_EQ(value, "value2");
}
