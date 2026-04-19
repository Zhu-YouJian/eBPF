#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>
#include <bpf/bpf_core_read.h>
#include "../include/common.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, 65536);
    __type(key, struct request_key);
    __type(value, struct request_info);
} request_start SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_PIDS);
    __type(key, u32);
    __type(value, struct io_stats);
} process_io_map SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_DEVS);
    __type(key, u32);
    __type(value, struct latency_hist);
} device_latency_map SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
    __uint(key_size, sizeof(u32));
    __uint(value_size, sizeof(u32));
} events SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_PIDS);
    __type(key, u32);
    __type(value, u64);
} pid_filter SEC(".maps");

static __always_inline int should_trace(u32 pid)
{
    u64 *val = bpf_map_lookup_elem(&pid_filter, &pid);
    if (val)
        return 1;

    u32 zero = 0;
    val = bpf_map_lookup_elem(&pid_filter, &zero);
    if (val && *val == 1)
        return 1;

    return 0;
}

static __always_inline int latency_bucket(u64 ns)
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

static __always_inline void update_io_stats(u32 pid, u8 op_type,
                                             u64 bytes, u64 latency_ns)
{
    struct io_stats *stats = bpf_map_lookup_elem(&process_io_map, &pid);
    if (!stats) {
        struct io_stats zero = {};
        bpf_map_update_elem(&process_io_map, &pid, &zero, BPF_ANY);
        stats = bpf_map_lookup_elem(&process_io_map, &pid);
        if (!stats) return;
    }

    if (op_type == OP_TYPE_READ) {
        __sync_fetch_and_add(&stats->read_ops, 1);
        __sync_fetch_and_add(&stats->read_bytes, bytes);
        __sync_fetch_and_add(&stats->total_read_latency_ns, latency_ns);
        u64 cur_max = stats->max_read_latency_ns;
        if (latency_ns > cur_max)
            __sync_val_compare_and_swap(&stats->max_read_latency_ns,
                                         cur_max, latency_ns);
    } else {
        __sync_fetch_and_add(&stats->write_ops, 1);
        __sync_fetch_and_add(&stats->write_bytes, bytes);
        __sync_fetch_and_add(&stats->total_write_latency_ns, latency_ns);
        u64 cur_max = stats->max_write_latency_ns;
        if (latency_ns > cur_max)
            __sync_val_compare_and_swap(&stats->max_write_latency_ns,
                                         cur_max, latency_ns);
    }
}

static __always_inline void update_device_latency(u32 dev, u64 latency_ns)
{
    struct latency_hist *hist = bpf_map_lookup_elem(&device_latency_map, &dev);
    if (!hist) {
        struct latency_hist zero = {};
        bpf_map_update_elem(&device_latency_map, &dev, &zero, BPF_ANY);
        hist = bpf_map_lookup_elem(&device_latency_map, &dev);
        if (!hist) return;
    }

    int bucket = latency_bucket(latency_ns);
    if (bucket >= 0 && bucket < LATENCY_BUCKETS) {
        __sync_fetch_and_add(&hist->buckets[bucket], 1);
    }
}

SEC("tracepoint/block/block_rq_issue")
int trace_block_rq_issue(struct trace_event_raw_block_rq *ctx)
{
    struct request_key key = {};
    struct request_info info = {};

    key.dev = ctx->dev;
    key.pid = bpf_get_current_pid_tgid() >> 32;

    info.start_ts = bpf_ktime_get_ns();
    info.bytes = ctx->bytes;
    info.pid = key.pid;
    info.op_type = (ctx->cmd_flags & 1) ? OP_TYPE_WRITE : OP_TYPE_READ;

    bpf_map_update_elem(&request_start, &key, &info, BPF_ANY);

    return 0;
}

SEC("tracepoint/block/block_rq_complete")
int trace_block_rq_complete(struct trace_event_raw_block_rq *ctx)
{
    struct request_key key = {
        .dev = ctx->dev,
        .pid = 0
    };

    u64 now = bpf_ktime_get_ns();

    #pragma unroll
    for (int i = 0; i < 4; i++) {
        struct request_key search_key = { .dev = ctx->dev, .pid = 0 };
        struct request_info *info = bpf_map_lookup_elem(&request_start, &search_key);
        if (info) {
            u64 latency = now - info->start_ts;

            update_io_stats(info->pid, info->op_type, info->bytes, latency);
            update_device_latency(ctx->dev, latency);

            struct io_event evt = {};
            evt.pid = info->pid;
            evt.tid = bpf_get_current_pid_tgid() & 0xFFFFFFFF;
            evt.timestamp = now;
            evt.op_type = info->op_type;
            evt.latency_ns = latency;
            evt.bytes = info->bytes;
            evt.dev = ctx->dev;
            bpf_get_current_comm(&evt.comm, sizeof(evt.comm));

            bpf_perf_event_output(ctx, &events, BPF_F_CURRENT_CPU,
                                   &evt, sizeof(evt));

            bpf_map_delete_elem(&request_start, &search_key);
            return 0;
        }
    }

    return 0;
}

SEC("kprobe/vfs_read")
int BPF_KPROBE(trace_vfs_read, struct file *file, char *buf, size_t count, loff_t *pos)
{
    u32 pid = bpf_get_current_pid_tgid() >> 32;
    if (!should_trace(pid)) return 0;

    struct io_stats *stats = bpf_map_lookup_elem(&process_io_map, &pid);
    if (!stats) {
        struct io_stats zero = {};
        bpf_map_update_elem(&process_io_map, &pid, &zero, BPF_ANY);
    }

    return 0;
}

SEC("kprobe/vfs_write")
int BPF_KPROBE(trace_vfs_write, struct file *file, const char *buf, size_t count, loff_t *pos)
{
    u32 pid = bpf_get_current_pid_tgid() >> 32;
    if (!should_trace(pid)) return 0;

    struct io_stats *stats = bpf_map_lookup_elem(&process_io_map, &pid);
    if (!stats) {
        struct io_stats zero = {};
        bpf_map_update_elem(&process_io_map, &pid, &zero, BPF_ANY);
    }

    return 0;
}
