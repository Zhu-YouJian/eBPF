#include <gtest/gtest.h>
#include "metrics_calculator.h"
#include "../include/common.h"

using namespace sagedb::test;

TEST(MetricsTest, LatencyBucketBoundaries) {
    EXPECT_EQ(MetricsCalculator::LatencyBucket(0), 0);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(500), 0);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(999), 0);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(1000), 1);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(1999), 1);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(2000), 2);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(16383999), 14);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(16384000), 15);
    EXPECT_EQ(MetricsCalculator::LatencyBucket(100000000), 15);
}

TEST(MetricsTest, PercentileEmptyHist) {
    struct latency_hist hist = {};
    EXPECT_DOUBLE_EQ(MetricsCalculator::PercentileFromHist(hist, 0.50), 0.0);
    EXPECT_DOUBLE_EQ(MetricsCalculator::PercentileFromHist(hist, 0.99), 0.0);
}

TEST(MetricsTest, PercentileSingleBucket) {
    struct latency_hist hist = {};
    hist.buckets[5] = 100;
    double p50 = MetricsCalculator::PercentileFromHist(hist, 0.50);
    EXPECT_GT(p50, 0.0);
}

TEST(MetricsTest, PercentileUniformDist) {
    std::vector<uint64_t> latencies;
    for (int i = 0; i < 1000; i++) {
        latencies.push_back(1000 + i * 10);
    }
    auto hist = MetricsCalculator::BuildHistFromLatencies(latencies);
    double p50 = MetricsCalculator::PercentileFromHist(hist, 0.50);
    double p99 = MetricsCalculator::PercentileFromHist(hist, 0.99);
    EXPECT_GT(p50, 0.0);
    EXPECT_GT(p99, p50);
}

TEST(MetricsTest, PercentileSkewedDist) {
    std::vector<uint64_t> latencies;
    for (int i = 0; i < 900; i++) {
        latencies.push_back(500);
    }
    for (int i = 0; i < 100; i++) {
        latencies.push_back(5000000);
    }
    auto hist = MetricsCalculator::BuildHistFromLatencies(latencies);
    double p50 = MetricsCalculator::PercentileFromHist(hist, 0.50);
    double p90 = MetricsCalculator::PercentileFromHist(hist, 0.90);
    double p99 = MetricsCalculator::PercentileFromHist(hist, 0.99);
    EXPECT_LT(p50, p90);
    EXPECT_LT(p90, p99);
}

TEST(MetricsTest, ComputeIops) {
    EXPECT_EQ(MetricsCalculator::ComputeIops(10000, 1.0), 10000u);
    EXPECT_EQ(MetricsCalculator::ComputeIops(10000, 2.0), 5000u);
    EXPECT_EQ(MetricsCalculator::ComputeIops(10000, 0.0), 0u);
}

TEST(MetricsTest, ComputeThroughput) {
    EXPECT_EQ(MetricsCalculator::ComputeThroughput(1048576, 1.0), 1048576u);
    EXPECT_EQ(MetricsCalculator::ComputeThroughput(1048576, 0.5), 2097152u);
}

TEST(MetricsTest, ComputeSequentialRatio) {
    EXPECT_DOUBLE_EQ(MetricsCalculator::ComputeSequentialRatio(80, 100), 0.8);
    EXPECT_DOUBLE_EQ(MetricsCalculator::ComputeSequentialRatio(0, 100), 0.0);
    EXPECT_DOUBLE_EQ(MetricsCalculator::ComputeSequentialRatio(0, 0), 0.0);
}

TEST(MetricsTest, BuildHistFromLatencies) {
    std::vector<uint64_t> latencies = {500, 1500, 3000, 10000};
    auto hist = MetricsCalculator::BuildHistFromLatencies(latencies);
    EXPECT_EQ(hist.buckets[0], 1u);
    EXPECT_EQ(hist.buckets[1], 1u);
    EXPECT_EQ(hist.buckets[2], 1u);
    EXPECT_EQ(hist.buckets[4], 1u);
}

TEST(MetricsTest, IoStatsAccumulation) {
    struct io_stats stats = {};
    stats.read_ops = 100;
    stats.write_ops = 50;
    stats.read_bytes = 1024 * 100;
    stats.write_bytes = 2048 * 50;
    stats.total_read_latency_ns = 1000000;
    stats.total_write_latency_ns = 500000;

    EXPECT_EQ(stats.read_ops, 100u);
    EXPECT_EQ(stats.write_ops, 50u);
    EXPECT_EQ(stats.read_bytes, 102400u);
    EXPECT_EQ(stats.write_bytes, 102400u);

    double avg_read_lat = static_cast<double>(stats.total_read_latency_ns) / stats.read_ops;
    EXPECT_DOUBLE_EQ(avg_read_lat, 10000.0);
}

TEST(MetricsTest, LatencyHistAllBuckets) {
    struct latency_hist hist = {};
    for (int i = 0; i < LATENCY_BUCKETS; i++) {
        hist.buckets[i] = 100;
    }

    double p50 = MetricsCalculator::PercentileFromHist(hist, 0.50);
    double p99 = MetricsCalculator::PercentileFromHist(hist, 0.99);
    EXPECT_GT(p50, 0.0);
    EXPECT_GT(p99, p50);
}
