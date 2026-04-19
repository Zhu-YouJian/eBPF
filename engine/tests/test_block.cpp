#include <gtest/gtest.h>
#include "block.h"

using namespace sagedb;

TEST(BlockTest, BuildAndRead) {
    BlockBuilder builder(4096);
    builder.Add("key1", "value1");
    builder.Add("key2", "value2");
    builder.Add("key3", "value3");

    std::string data = builder.Finish();
    ASSERT_FALSE(data.empty());

    auto block = BlockReader::Read(data.data(), data.size());
    ASSERT_NE(block, nullptr);
    EXPECT_EQ(block->EntryCount(), 3u);

    std::string key, value;
    EXPECT_TRUE(block->Get(0, &key, &value));
    EXPECT_EQ(key, "key1");
    EXPECT_EQ(value, "value1");

    EXPECT_TRUE(block->Get(1, &key, &value));
    EXPECT_EQ(key, "key2");
    EXPECT_EQ(value, "value2");

    EXPECT_TRUE(block->Get(2, &key, &value));
    EXPECT_EQ(key, "key3");
    EXPECT_EQ(value, "value3");
}

TEST(BlockTest, IsFull) {
    BlockBuilder builder(64);
    EXPECT_FALSE(builder.IsFull());

    for (int i = 0; i < 100; i++) {
        builder.Add("key_" + std::to_string(i), "val_" + std::to_string(i));
        if (builder.IsFull()) break;
    }
    EXPECT_TRUE(builder.IsFull());
}

TEST(BlockTest, Reset) {
    BlockBuilder builder(4096);
    builder.Add("key1", "value1");
    EXPECT_EQ(builder.EntryCount(), 1u);

    builder.Reset();
    EXPECT_EQ(builder.EntryCount(), 0u);
}

TEST(BlockTest, OutOfBounds) {
    BlockBuilder builder(4096);
    builder.Add("key1", "value1");
    std::string data = builder.Finish();

    auto block = BlockReader::Read(data.data(), data.size());
    ASSERT_NE(block, nullptr);

    std::string key, value;
    EXPECT_FALSE(block->Get(99, &key, &value));
}

TEST(BlockTest, EmptyBlock) {
    BlockBuilder builder(4096);
    EXPECT_EQ(builder.EntryCount(), 0u);
    std::string data = builder.Finish();
    EXPECT_EQ(data.size(), sizeof(uint32_t));
    uint32_t num_entries;
    std::memcpy(&num_entries, data.data(), sizeof(uint32_t));
    EXPECT_EQ(num_entries, 0u);
}
