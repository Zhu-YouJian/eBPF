#ifndef SAGEDB_OBSERVER_METRICS_CALCULATOR_H
#define SAGEDB_OBSERVER_METRICS_CALCULATOR_H

#include "../include/common.h"
#include <vector>
#include <cstdint>
#include <cmath>

namespace sagedb {
namespace test {

class MetricsCalculator {
public:
    static double PercentileFromHist(const struct latency_hist& hist, double pct)
    {
        static const double bucket_bounds[LATENCY_BUCKETS] = {
            0.5, 1.5, 3.0, 6.0, 12.0, 24.0, 48.0, 96.0,
            192.0, 384.0, 768.0, 1536.0, 3072.0, 6144.0, 12288.0, 24576.0
        };

        uint64_t total = 0;
        for (int i = 0; i < LATENCY_BUCKETS; i++) {
            total += hist.buckets[i];
        }

        if (total == 0) return 0.0;

        uint64_t target = static_cast<uint64_t>(total * pct);
        uint64_t cumulative = 0;

        for (int i = 0; i < LATENCY_BUCKETS; i++) {
            cumulative += hist.buckets[i];
            if (cumulative >= target) {
                return bucket_bounds[i] * 1000.0;
            }
        }

        return bucket_bounds[LATENCY_BUCKETS - 1] * 1000.0;
    }

    static int LatencyBucket(uint64_t ns)
    {
        if (ns < 1000) return 0;
        if (ns < 2000) return 1;
        if (ns < 4000) return 2;
        if (ns < 8000) return 3;
        if (ns < 16000) return 4;
        if (ns < 32000) return 5;
        if (ns < 64000) return 6;
        if (ns < 128000) return 7;
        if (ns < 256000) return 8;
        if (ns < 512000) return 9;
        if (ns < 1024000) return 10;
        if (ns < 2048000) return 11;
        if (ns < 4096000) return 12;
        if (ns < 8192000) return 13;
        if (ns < 16384000) return 14;
        return 15;
    }

    static struct latency_hist BuildHistFromLatencies(const std::vector<uint64_t>& latencies_ns)
    {
        struct latency_hist hist = {};
        for (uint64_t lat : latencies_ns) {
            int bucket = LatencyBucket(lat);
            if (bucket >= 0 && bucket < LATENCY_BUCKETS) {
                hist.buckets[bucket]++;
            }
        }
        return hist;
    }

    static uint64_t ComputeIops(uint64_t ops, double elapsed_seconds)
    {
        if (elapsed_seconds <= 0) return 0;
        return static_cast<uint64_t>(ops / elapsed_seconds);
    }

    static uint64_t ComputeThroughput(uint64_t bytes, double elapsed_seconds)
    {
        if (elapsed_seconds <= 0) return 0;
        return static_cast<uint64_t>(bytes / elapsed_seconds);
    }

    static double ComputeSequentialRatio(uint64_t sequential_ops, uint64_t total_ops)
    {
        if (total_ops == 0) return 0.0;
        return static_cast<double>(sequential_ops) / static_cast<double>(total_ops);
    }
};

}
}

#endif
