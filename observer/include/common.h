#ifndef SAGEDB_OBSERVER_COMMON_H
#define SAGEDB_OBSERVER_COMMON_H

#include <stdint.h>

#define MAX_COMM_LEN 16
#define MAX_FILE_LEN 128
#define LATENCY_BUCKETS 16
#define MAX_PIDS 1024
#define MAX_DEVS 128

struct io_stats {
    uint64_t read_bytes;
    uint64_t write_bytes;
    uint64_t read_ops;
    uint64_t write_ops;
    uint64_t total_read_latency_ns;
    uint64_t total_write_latency_ns;
    uint64_t max_read_latency_ns;
    uint64_t max_write_latency_ns;
};

struct latency_hist {
    uint64_t buckets[LATENCY_BUCKETS];
};

struct io_event {
    uint32_t pid;
    uint32_t tid;
    uint64_t timestamp;
    uint8_t  op_type;
    uint64_t latency_ns;
    uint64_t bytes;
    uint32_t dev;
    char     comm[MAX_COMM_LEN];
};

#define OP_TYPE_READ  1
#define OP_TYPE_WRITE 2

struct request_key {
    uint32_t dev;
    uint32_t pid;
};

struct request_info {
    uint64_t start_ts;
    uint64_t bytes;
    uint32_t pid;
    uint8_t  op_type;
    uint32_t last_sector;
};

struct snapshot_data {
    struct io_stats per_pid[MAX_PIDS];
    uint32_t active_pids;
    struct latency_hist per_dev[MAX_DEVS];
    uint32_t active_devs;
    uint64_t timestamp;
};

#endif
