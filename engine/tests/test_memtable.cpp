#include <gtest/gtest.h>
#include "memtable.h"

using namespace sagedb;

TEST(MemTableTest, PutAndGet) {
    Options opts;
    MemTable mt(opts);
    mt.Put("key1", "value1", 1);
    mt.Put("key2", "value2", 2);

    std::string value;
    EntryType type;
    EXPECT_TRUE(mt.Get("key1", 2, &value, &type));
    EXPECT_EQ(value, "value1");
    EXPECT_EQ(type, EntryType::kPut);
}

TEST(MemTableTest, Delete) {
    Options opts;
    MemTable mt(opts);
    mt.Put("key1", "value1", 1);
    mt.Delete("key1", 2);

    std::string value;
    EntryType type;
    EXPECT_TRUE(mt.Get("key1", 2, &value, &type));
    EXPECT_EQ(type, EntryType::kDelete);
}

TEST(MemTableTest, NotFound) {
    Options opts;
    MemTable mt(opts);
    mt.Put("key1", "value1", 1);

    std::string value;
    EntryType type;
    EXPECT_FALSE(mt.Get("nonexistent", 1, &value, &type));
}

TEST(MemTableTest, SizeAndCount) {
    Options opts;
    MemTable mt(opts);
    EXPECT_EQ(mt.GetEntryCount(), 0u);
    EXPECT_EQ(mt.GetSize(), 0u);

    mt.Put("key1", "value1", 1);
    EXPECT_EQ(mt.GetEntryCount(), 1u);
    EXPECT_GT(mt.GetSize(), 0u);
}

TEST(MemTableTest, ShouldFlush) {
    Options opts;
    opts.write_buffer_size = 100;
    MemTable mt(opts);

    for (int i = 0; i < 50; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string value = "value_" + std::to_string(i);
        mt.Put(key, value, i);
    }

    EXPECT_TRUE(mt.ShouldFlush(opts));
}

TEST(MemTableTest, Iterator) {
    Options opts;
    MemTable mt(opts);
    mt.Put("a", "1", 1);
    mt.Put("b", "2", 2);
    mt.Put("c", "3", 3);

    auto iter = mt.NewIterator();
    iter->SeekToFirst();
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "a");
    iter->Next();
    EXPECT_EQ(iter->Key(), "b");
    iter->Next();
    EXPECT_EQ(iter->Key(), "c");
}
