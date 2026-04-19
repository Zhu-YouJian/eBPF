#include <gtest/gtest.h>
#include "sstable.h"
#include <filesystem>

using namespace sagedb;

class SstableTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = std::filesystem::temp_directory_path().string() + "\\sagedb_test_sstable";
        std::filesystem::create_directories(test_dir_);
    }
    void TearDown() override {
        std::filesystem::remove_all(test_dir_);
    }
    std::string test_dir_;
};

TEST_F(SstableTest, BuildAndRead) {
    Options opts;
    SstableBuilder builder(opts);
    builder.Add("key1", "value1");
    builder.Add("key2", "value2");
    builder.Add("key3", "value3");

    std::string path = test_dir_ + "\\test.sst";
    EXPECT_TRUE(builder.Finish(path));
    EXPECT_TRUE(std::filesystem::exists(path));

    auto reader = SstableReader::Open(path);
    ASSERT_NE(reader, nullptr);

    std::string value;
    EXPECT_TRUE(reader->Get("key1", &value));
    EXPECT_EQ(value, "value1");
    EXPECT_TRUE(reader->Get("key2", &value));
    EXPECT_EQ(value, "value2");
    EXPECT_TRUE(reader->Get("key3", &value));
    EXPECT_EQ(value, "value3");
}

TEST_F(SstableTest, NotFound) {
    Options opts;
    SstableBuilder builder(opts);
    builder.Add("key1", "value1");

    std::string path = test_dir_ + "\\notfound.sst";
    EXPECT_TRUE(builder.Finish(path));

    auto reader = SstableReader::Open(path);
    ASSERT_NE(reader, nullptr);

    std::string value;
    EXPECT_FALSE(reader->Get("nonexistent", &value));
}

TEST_F(SstableTest, Iterator) {
    Options opts;
    SstableBuilder builder(opts);
    builder.Add("a", "1");
    builder.Add("b", "2");
    builder.Add("c", "3");

    std::string path = test_dir_ + "\\iter.sst";
    EXPECT_TRUE(builder.Finish(path));

    auto reader = SstableReader::Open(path);
    ASSERT_NE(reader, nullptr);

    auto iter = reader->NewIterator();
    iter->SeekToFirst();
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "a");
    iter->Next();
    EXPECT_EQ(iter->Key(), "b");
    iter->Next();
    EXPECT_EQ(iter->Key(), "c");
    iter->Next();
    EXPECT_FALSE(iter->Valid());
}

TEST_F(SstableTest, SeekIterator) {
    Options opts;
    SstableBuilder builder(opts);
    builder.Add("a", "1");
    builder.Add("c", "3");
    builder.Add("e", "5");

    std::string path = test_dir_ + "\\seek.sst";
    EXPECT_TRUE(builder.Finish(path));

    auto reader = SstableReader::Open(path);
    ASSERT_NE(reader, nullptr);

    auto iter = reader->NewIterator();
    iter->Seek("c");
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "c");
}

TEST_F(SstableTest, ManyEntries) {
    Options opts;
    SstableBuilder builder(opts);
    for (int i = 0; i < 500; i++) {
        std::string key = "key_" + std::string(5 - std::to_string(i).length(), '0') + std::to_string(i);
        builder.Add(key, "value_" + std::to_string(i));
    }

    std::string path = test_dir_ + "\\many.sst";
    EXPECT_TRUE(builder.Finish(path));

    auto reader = SstableReader::Open(path);
    ASSERT_NE(reader, nullptr);

    std::string value;
    EXPECT_TRUE(reader->Get("key_00250", &value));
    EXPECT_EQ(value, "value_250");
}

TEST_F(SstableTest, EmptyBuilder) {
    Options opts;
    SstableBuilder builder(opts);
    std::string path = test_dir_ + "\\empty.sst";
    EXPECT_FALSE(builder.Finish(path));
}
