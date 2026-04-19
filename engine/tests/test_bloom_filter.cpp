#include <gtest/gtest.h>
#include "bloom_filter.h"

using namespace sagedb;

TEST(BloomFilterTest, AddAndQuery) {
    BloomFilter bf(10);
    bf.Add("key1");
    bf.Add("key2");
    bf.Add("key3");

    EXPECT_TRUE(bf.MayContain("key1"));
    EXPECT_TRUE(bf.MayContain("key2"));
    EXPECT_TRUE(bf.MayContain("key3"));
}

TEST(BloomFilterTest, FalsePositiveRate) {
    BloomFilter bf(10);
    for (int i = 0; i < 1000; i++) {
        bf.Add("key_" + std::to_string(i));
    }

    int false_positives = 0;
    for (int i = 1000; i < 2000; i++) {
        if (bf.MayContain("key_" + std::to_string(i))) {
            false_positives++;
        }
    }

    double fp_rate = static_cast<double>(false_positives) / 1000.0;
    EXPECT_LT(fp_rate, 0.1);
}

TEST(BloomFilterTest, SerializeDeserialize) {
    BloomFilter bf(10);
    bf.Add("key1");
    bf.Add("key2");

    std::string data = bf.Serialize();
    EXPECT_FALSE(data.empty());

    BloomFilter bf2 = BloomFilter::Deserialize(data.data(), data.size());
    EXPECT_TRUE(bf2.MayContain("key1"));
    EXPECT_TRUE(bf2.MayContain("key2"));
}

TEST(BloomFilterTest, Reset) {
    BloomFilter bf(10);
    bf.Add("key1");
    EXPECT_TRUE(bf.MayContain("key1"));

    bf.Reset();
    EXPECT_TRUE(bf.MayContain("key1"));
}

TEST(BloomFilterTest, EmptyFilter) {
    BloomFilter bf(10);
    EXPECT_TRUE(bf.MayContain("anything"));
}
