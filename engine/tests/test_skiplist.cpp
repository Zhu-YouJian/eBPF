#include <gtest/gtest.h>
#include "skiplist.h"
#include "options.h"

using namespace sagedb;

TEST(SkipListTest, InsertAndGet) {
    SkipList list;
    list.Insert("key1", "value1", 1, EntryType::kPut);
    list.Insert("key2", "value2", 2, EntryType::kPut);
    list.Insert("key3", "value3", 3, EntryType::kPut);

    std::string value;
    EntryType type;
    EXPECT_TRUE(list.Get("key1", 3, &value, &type));
    EXPECT_EQ(value, "value1");
    EXPECT_EQ(type, EntryType::kPut);

    EXPECT_TRUE(list.Get("key2", 3, &value, &type));
    EXPECT_EQ(value, "value2");

    EXPECT_TRUE(list.Get("key3", 3, &value, &type));
    EXPECT_EQ(value, "value3");
}

TEST(SkipListTest, GetNotFound) {
    SkipList list;
    list.Insert("key1", "value1", 1, EntryType::kPut);

    std::string value;
    EntryType type;
    EXPECT_FALSE(list.Get("nonexistent", 1, &value, &type));
}

TEST(SkipListTest, DeleteEntry) {
    SkipList list;
    list.Insert("key1", "value1", 1, EntryType::kPut);
    list.Delete("key1", 2);

    std::string value;
    EntryType type;
    EXPECT_TRUE(list.Get("key1", 2, &value, &type));
    EXPECT_EQ(type, EntryType::kDelete);
}

TEST(SkipListTest, SequenceNumberVisibility) {
    SkipList list;
    list.Insert("key1", "value1", 1, EntryType::kPut);
    list.Insert("key1", "value2", 3, EntryType::kPut);

    std::string value;
    EntryType type;
    EXPECT_TRUE(list.Get("key1", 2, &value, &type));
    EXPECT_EQ(value, "value1");

    EXPECT_TRUE(list.Get("key1", 3, &value, &type));
    EXPECT_EQ(value, "value2");
}

TEST(SkipListTest, IteratorBasic) {
    SkipList list;
    list.Insert("a", "1", 1, EntryType::kPut);
    list.Insert("b", "2", 2, EntryType::kPut);
    list.Insert("c", "3", 3, EntryType::kPut);

    auto iter = list.NewIterator();
    iter->SeekToFirst();
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "a");
    EXPECT_EQ(iter->Value(), "1");

    iter->Next();
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "b");

    iter->Next();
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "c");

    iter->Next();
    EXPECT_FALSE(iter->Valid());
}

TEST(SkipListTest, IteratorSeek) {
    SkipList list;
    list.Insert("a", "1", 1, EntryType::kPut);
    list.Insert("c", "3", 2, EntryType::kPut);
    list.Insert("e", "5", 3, EntryType::kPut);

    auto iter = list.NewIterator();
    iter->Seek("c");
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "c");

    iter->Seek("d");
    ASSERT_TRUE(iter->Valid());
    EXPECT_EQ(iter->Key(), "e");
}

TEST(SkipListTest, SizeTracking) {
    SkipList list;
    EXPECT_EQ(list.GetSize(), 0u);

    list.Insert("key1", "value1", 1, EntryType::kPut);
    EXPECT_GT(list.GetSize(), 0u);

    uint64_t size1 = list.GetSize();
    list.Insert("key2", "value2", 2, EntryType::kPut);
    EXPECT_GT(list.GetSize(), size1);
}

TEST(SkipListTest, ManyInsertions) {
    SkipList list;
    for (int i = 0; i < 1000; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string value = "value_" + std::to_string(i);
        list.Insert(key, value, i, EntryType::kPut);
    }

    for (int i = 0; i < 1000; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string expected = "value_" + std::to_string(i);
        std::string value;
        EntryType type;
        EXPECT_TRUE(list.Get(key, 1000, &value, &type));
        EXPECT_EQ(value, expected);
    }
}
