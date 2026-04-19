#pragma once

#include <string>
#include <cstdint>
#include <functional>
#include <vector>
#include <atomic>
#include <random>
#include <memory>

namespace sagedb {

enum class EntryType : uint8_t;

struct SkipListNode {
    std::string key;
    std::string value;
    uint64_t sequence_number;
    EntryType type;
    std::atomic<SkipListNode*> forward[1];

    SkipListNode(const std::string& k, const std::string& v,
                 uint64_t seq, EntryType t, uint32_t level);
};

class SkipList {
public:
    static constexpr uint32_t kMaxHeight = 12;
    static constexpr double kProbability = 0.25;

    SkipList();
    ~SkipList();

    SkipList(const SkipList&) = delete;
    SkipList& operator=(const SkipList&) = delete;

    void Insert(const std::string& key, const std::string& value,
                uint64_t seq, EntryType type);

    bool Get(const std::string& key, uint64_t seq,
             std::string* value, EntryType* type) const;

    void Delete(const std::string& key, uint64_t seq);

    uint64_t GetSize() const;

    uint32_t GetCurrentHeight() const;

    class Iterator {
    public:
        Iterator(const SkipList* list);
        void SeekToFirst();
        void Seek(const std::string& key);
        void Next();
        bool Valid() const;
        const std::string& Key() const;
        const std::string& Value() const;
        uint64_t SequenceNumber() const;
        EntryType Type() const;

    private:
        const SkipList* list_;
        SkipListNode* node_;
    };

    std::unique_ptr<Iterator> NewIterator() const;

private:
    uint32_t RandomHeight();
    SkipListNode* FindGreaterOrEqual(const std::string& key,
                                      SkipListNode** prev) const;

    SkipListNode* head_;
    std::atomic<uint32_t> current_height_;
    std::atomic<uint64_t> size_;
    std::mt19937 rng_;
    std::uniform_int_distribution<uint32_t> dist_;
};

}
