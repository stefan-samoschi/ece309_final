// include/util/lru_cache.h
//
// YOU IMPLEMENT (this whole file; it is a template). Spec §4.2.
//
// A fixed-capacity cache that evicts the Least Recently Used entry.
// Both get() and put() must be O(1) (expected), so it is built from two
// structures that point at the same nodes:
//
//   std::unordered_map<Key, Node*>   finds a key's node in O(1)
//   a doubly linked list of Nodes    keeps recency order:
//        head_ = most recently used ... tail_ = least recently used
//
// Rules for this file:
//   * Write the doubly linked list yourself (Node with prev/next pointers,
//     new/delete inside this class only). Do NOT use std::list, std::deque
//     or std::forward_list (don't even #include their headers), or a
//     std::vector you shift around (spec §7.3).
//   * std::unordered_map is allowed (and expected) for the key -> Node* index.
//   * No leaks, no double frees: ASan runs on every test.

#pragma once
#include <cstddef>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename Key, typename Value, typename Hash = std::hash<Key>>
class LruCache {
public:
    struct Stats {
        std::size_t hits = 0;        // get() found the key
        std::size_t misses = 0;      // get() did not find the key
        std::size_t evictions = 0;   // put() removed the LRU entry to make room
    };

    // A cache holding at most `capacity` entries. Capacity 0 is legal: such a
    // cache never stores anything (every get() is a miss).
    explicit LruCache(std::size_t capacity) : capacity_(capacity) {}

    // Frees every node.
    ~LruCache() { clear(); }

    // Copying a cache of raw-pointer nodes is not needed; forbid it.
    LruCache(const LruCache&) = delete;
    LruCache& operator=(const LruCache&) = delete;

    // Hit: marks the entry most recently used, counts a hit, and returns a
    //      pointer to its value (valid until the next put/erase/clear).
    // Miss: counts a miss and returns nullptr.
    const Value* get(const Key& key) {
        // TODO
        // Clue: look keys up with  auto it = map_.find(key);  and compare
        // with map_.end(). Do NOT use map_[key] to look up: on a miss it
        // INSERTS the key (with a nullptr node), size() grows, and a later
        // put() crashes far away from the real bug.

        // look up without inserting node when key is absent
        auto it = map_.find(key);
        if (it == map_.end()) {
            ++stats_.misses;
            return nullptr;
        }
        ++stats_.hits;
        // refresh recency before returning stored value
        move_to_front(it->second);
        return &it->second->value;
    }

    // Key present: replaces its value and marks it most recently used (no
    //   eviction, no hit/miss counted).
    // Key absent: if the cache is full, evicts the least recently used entry
    //   (counting one eviction), then inserts the new entry as most recently
    //   used. With capacity 0, does nothing.
    void put(const Key& key, Value value) {
        // TODO
        // Clue (eviction): victim = tail_; unlink it; erase victim->key from
        // the map; THEN delete victim. Reading victim->key after delete is a
        // heap-use-after-free (ASan may show it as a SEGV inside hashtable
        // code: look for the first stack frame in lru_cache.h).
        // Clue: create nodes with  new Node{key, std::move(value), nullptr, nullptr}.

        // zero-capacity cache stores no entries
        if (capacity_ == 0) {
            return;
        }
        auto it = map_.find(key);
        if (it != map_.end()) {
            // replace value and mark this existing entry as most recent
            it->second->value = std::move(value);
            move_to_front(it->second);
            return;
        }
        if (map_.size() == capacity_) {
            // the tail is least recent, remove it to make room
            Node* victim = tail_;
            unlink(victim);
            map_.erase(victim->key);
            delete victim;
            ++stats_.evictions;
        }
        // put new entry at the MRU end and record its node in the map
        Node* node = new Node{key, std::move(value), nullptr, nullptr};
        push_front(node);
        map_[key] = node;
    }

    // True if the key is cached. Does NOT change recency or stats.
    bool contains(const Key& key) const {
        // TODO
        // Clue: this function is const, so map_[key] does not even compile
        // ("discards qualifiers"). Use map_.find(key) != map_.end() or
        // map_.count(key).
        return map_.find(key) != map_.end();
    }

    // Removes the key if present (not an eviction). Returns whether it was.
    bool erase(const Key& key) {
        // TODO
        auto it = map_.find(key);
        if (it == map_.end()) {
            return false;
        }
        // unlink the node and remove its map entry before freeing it
        Node* node = it->second;
        unlink(node);
        map_.erase(it);
        delete node; // prevent memory leak
        return true;
    }

    // Removes every entry. Stats are kept.
    void clear() {
        // TODO: delete every node, empty the map, reset head_/tail_.
        // Clue: save n->next in a local BEFORE  delete n;  a loop like
        //   for (Node* n = head_; n; n = n->next) delete n;
        // reads n->next from freed memory.
        Node* n = head_;
        while (n) {
            // save the next pointer before deleting current node
            Node* next = n->next;
            delete n;
            n = next;
        }
        map_.clear();
        head_ = nullptr;
        tail_ = nullptr;
    }

    std::size_t size() const noexcept { return map_.size(); }
    std::size_t capacity() const noexcept { return capacity_; }
    Stats       stats() const noexcept { return stats_; }

    // Keys from most to least recently used, by walking the list from head_.
    // Used by the tests to check your recency order.
    std::vector<Key> keys_mru_to_lru() const {
        std::vector<Key> out;
        for (Node* n = head_; n != nullptr; n = n->next) out.push_back(n->key);
        return out;
    }

private:
    struct Node; // bugged if i didn't have forward declaration here despite it being defined below
    struct Node {
        Key   key;
        Value value;
        Node* prev;
        Node* next;
    };

    // disconnect a node from list and update head or tail at ends
    void unlink(Node* n) {
        if (n->prev) {
            n->prev->next = n->next; // middle/tail: bypass n from the previous node
        } 
        else {
            head_ = n->next; // head/only node: move head forward
        }
        if (n->next) {
            n->next->prev = n->prev; // middle/head: bypass n from the next node
        } 
        else {
            tail_ = n->prev; // tail/only node: move tail backward
        }
        n->prev = nullptr;
        n->next = nullptr;
    }

    // insert a node at front making it MRU
    void push_front(Node* n) {
        n->prev = nullptr;
        n->next = head_;
        // link the old head back or set tail if the list empty
        if (head_) {
            head_->prev = n;
        } 
        else {
            tail_ = n;
        }
        head_ = n;
    }

    // refresh a nodes recency by moving it to the front
    void move_to_front(Node* n) {
        if (head_ == n) {
            return;
        }
        // use helpers to detach the node then make it MRU
        unlink(n);
        push_front(n);
    }

    // ===== YOUR HELPERS AND MEMBERS =====
    // Suggested helpers: unlink(Node*), push_front(Node*), move_to_front(Node*).
    // Clue for unlink(n): four cases. If n has a prev, prev->next skips n,
    // otherwise n was head_ and head_ moves to n->next. Likewise, if n has
    // a next, next->prev skips n, otherwise n was tail_ and tail_ moves to
    // n->prev. Unlinking the only node leaves head_ == tail_ == nullptr.
    // Spec Appendix B lists every pointer write.

    std::unordered_map<Key, Node*, Hash> map_;
    Node*       head_ = nullptr;
    Node*       tail_ = nullptr;
    std::size_t capacity_;
    Stats       stats_;
};
