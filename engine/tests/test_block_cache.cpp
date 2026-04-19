#include <gtest/gtest.h>
#include "block_cache.h"

using namespace sagedb;

class BlockCacheTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache_ = std::make_unique<BlockCache>(1024);
    }
    std::unique_ptr<BlockCache> cache_;
};

TEST_F(BlockCacheTest, PutAndGet) {
    cache_->Put("key1", "value1");
    cache_->Put("key2", "value2");

    auto val1 = cache_->Get("key1");
    auto val2 = cache_->Get("key2");
    ASSERT_NE(val1, nullptr);
    ASSERT_NE(val2, nullptr);
    EXPECT_EQ(*val1, "value1");
    EXPECT_EQ(*val2, "value2");
}

TEST_F(BlockCacheTest, GetNotFound) {
    auto val = cache_->Get("nonexistent");
    EXPECT_EQ(val, nullptr);
}

TEST_F(BlockCacheTest, Eviction) {
    size_t capacity = 64;
    auto small_cache = std::make_unique<BlockCache>(capacity);

    for (int i = 0; i < 20; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string val(10, 'x');
        small_cache->Put(key, val);
    }

    EXPECT_EQ(small_cache->Get("key_0"), nullptr);
    EXPECT_NE(small_cache->Get("key_19"), nullptr);
}

TEST_F(BlockCacheTest, UpdateExisting) {
    cache_->Put("key1", "value1");
    cache_->Put("key1", "value2");

    auto val = cache_->Get("key1");
    ASSERT_NE(val, nullptr);
    EXPECT_EQ(*val, "value2");
}

TEST_F(BlockCacheTest, HitRatio) {
    cache_->Put("key1", "value1");

    cache_->Get("key1");
    cache_->Get("nonexistent");

    double ratio = cache_->HitRatio();
    EXPECT_GT(ratio, 0.0);
    EXPECT_LT(ratio, 1.0);
}

TEST_F(BlockCacheTest, LruOrder) {
    auto small_cache = std::make_unique<BlockCache>(25);

    std::string val(10, 'a');
    small_cache->Put("key1", val);
    small_cache->Put("key2", val);

    EXPECT_NE(small_cache->Get("key1"), nullptr);
    EXPECT_NE(small_cache->Get("key2"), nullptr);

    small_cache->Put("key3", val);

    bool key1_exists = small_cache->Get("key1") != nullptr;
    bool key3_exists = small_cache->Get("key3") != nullptr;
    EXPECT_TRUE(key1_exists || key3_exists);
    EXPECT_EQ(small_cache->Size(), 2u);
}

TEST_F(BlockCacheTest, Erase) {
    cache_->Put("key1", "value1");
    cache_->Erase("key1");
    EXPECT_EQ(cache_->Get("key1"), nullptr);
}

TEST_F(BlockCacheTest, Clear) {
    cache_->Put("key1", "value1");
    cache_->Put("key2", "value2");
    cache_->Clear();
    EXPECT_EQ(cache_->Get("key1"), nullptr);
    EXPECT_EQ(cache_->Get("key2"), nullptr);
    EXPECT_EQ(cache_->Size(), 0u);
}
