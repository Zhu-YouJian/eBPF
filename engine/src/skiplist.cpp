#include "skiplist.h"
#include "options.h"
#include <cstring>
#include <algorithm>

namespace sagedb {

static SkipListNode* CreateNode(const std::string& k, const std::string& v,
                                 uint64_t seq, EntryType t, uint32_t level) {
    size_t alloc_size = sizeof(SkipListNode) + (level - 1) * sizeof(std::atomic<SkipListNode*>);
    void* mem = ::operator new(alloc_size);
    return new (mem) SkipListNode(k, v, seq, t, level);
}

static void DestroyNode(SkipListNode* node) {
    node->~SkipListNode();
    ::operator delete(node);
}

SkipListNode::SkipListNode(const std::string& k, const std::string& v,
                           uint64_t seq, EntryType t, uint32_t level)
    : key(k), value(v), sequence_number(seq), type(t) {
    for (uint32_t i = 0; i < level; i++) {
        forward[i].store(nullptr, std::memory_order_relaxed);
    }
}

SkipList::SkipList()
    : current_height_(1),
      size_(0),
      rng_(std::random_device{}()),
      dist_(0, 10000) {
    head_ = CreateNode("", "", 0, EntryType::kPut, kMaxHeight);
}

SkipList::~SkipList() {
    SkipListNode* node = head_;
    while (node != nullptr) {
        SkipListNode* next = node->forward[0].load(std::memory_order_relaxed);
        DestroyNode(node);
        node = next;
    }
}

uint32_t SkipList::RandomHeight() {
    uint32_t height = 1;
    while (height < kMaxHeight && dist_(rng_) < kProbability * 10000) {
        height++;
    }
    return height;
}

SkipListNode* SkipList::FindGreaterOrEqual(const std::string& key,
                                            SkipListNode** prev) const {
    SkipListNode* x = head_;
    uint32_t level = current_height_.load(std::memory_order_relaxed) - 1;

    while (true) {
        SkipListNode* next = x->forward[level].load(std::memory_order_acquire);
        if (next != nullptr && next->key < key) {
            x = next;
        } else {
            if (prev != nullptr) {
                prev[level] = x;
            }
            if (level == 0) {
                return next;
            }
            level--;
        }
    }
}

void SkipList::Insert(const std::string& key, const std::string& value,
                       uint64_t seq, EntryType type) {
    SkipListNode* prev[kMaxHeight];
    SkipListNode* found = FindGreaterOrEqual(key, prev);

    uint32_t height = RandomHeight();
    uint32_t cur_h = current_height_.load(std::memory_order_relaxed);

    if (height > cur_h) {
        for (uint32_t i = cur_h; i < height; i++) {
            prev[i] = head_;
        }
        current_height_.store(height, std::memory_order_relaxed);
    }

    SkipListNode* new_node = CreateNode(key, value, seq, type, height);

    for (uint32_t i = 0; i < height; i++) {
        new_node->forward[i].store(
            prev[i]->forward[i].load(std::memory_order_relaxed),
            std::memory_order_relaxed);
        prev[i]->forward[i].store(new_node, std::memory_order_release);
    }

    size_.fetch_add(key.size() + value.size() + sizeof(uint64_t) + sizeof(EntryType),
                    std::memory_order_relaxed);
}

bool SkipList::Get(const std::string& key, uint64_t seq,
                    std::string* value, EntryType* type) const {
    SkipListNode* node = FindGreaterOrEqual(key, nullptr);

    while (node != nullptr && node->key == key) {
        if (node->sequence_number <= seq) {
            *value = node->value;
            *type = node->type;
            return true;
        }
        node = node->forward[0].load(std::memory_order_acquire);
    }
    return false;
}

void SkipList::Delete(const std::string& key, uint64_t seq) {
    Insert(key, "", seq, EntryType::kDelete);
}

uint64_t SkipList::GetSize() const {
    return size_.load(std::memory_order_relaxed);
}

uint32_t SkipList::GetCurrentHeight() const {
    return current_height_.load(std::memory_order_relaxed);
}

SkipList::Iterator::Iterator(const SkipList* list)
    : list_(list), node_(nullptr) {}

void SkipList::Iterator::SeekToFirst() {
    node_ = list_->head_->forward[0].load(std::memory_order_acquire);
}

void SkipList::Iterator::Seek(const std::string& key) {
    node_ = list_->FindGreaterOrEqual(key, nullptr);
}

void SkipList::Iterator::Next() {
    if (node_ != nullptr) {
        node_ = node_->forward[0].load(std::memory_order_acquire);
    }
}

bool SkipList::Iterator::Valid() const {
    return node_ != nullptr;
}

const std::string& SkipList::Iterator::Key() const {
    return node_->key;
}

const std::string& SkipList::Iterator::Value() const {
    return node_->value;
}

uint64_t SkipList::Iterator::SequenceNumber() const {
    return node_->sequence_number;
}

EntryType SkipList::Iterator::Type() const {
    return node_->type;
}

std::unique_ptr<SkipList::Iterator> SkipList::NewIterator() const {
    return std::make_unique<Iterator>(this);
}

}
