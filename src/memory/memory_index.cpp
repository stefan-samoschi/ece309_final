// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"

#include <algorithm>
#include <utility>

// helper function -> recursively free a subtree deleting children before the node
void MemoryIndex::destroy(Node* n) {
    if (!n) {
        return;
    }
    destroy(n->left);
    destroy(n->right);
    delete n;
}

MemoryIndex::~MemoryIndex() {
    // TODO: free every node (post-order: both children before the node).
    destroy(root_);
}

bool MemoryIndex::insert(MemoryRecord rec) {
    // TODO: walk down from root_ (smaller ids left, larger right). Equal id:
    // return false and change nothing. Otherwise attach a new Node where the
    // walk fell off the tree, ++count_, return true.
    // Clue: memory ids arrive as 1, 2, 3, ..., so the tree is one long right
    // spine. A loop handles 5,000 nodes easily; so does recursion.
    if (!root_) {
        // first record becomes the root of tree
        root_ = new Node{std::move(rec), nullptr, nullptr};
        ++count_;
        return true;
    }
    // follow the ID ordering while keeping track of parent node
    Node* parent = nullptr;
    Node* cur = root_;
    while (cur) {
        parent = cur;
        // duplicate IDs rejected without changing tree or count
        if (rec.id == cur->rec.id) {
            return false;
        }
        // smaller IDs belong on the left and larger IDs belong on the right
        cur = rec.id < cur->rec.id ? cur->left : cur->right;
    }
    // attach new node where search path finds an empty child
    Node* node = new Node{std::move(rec), nullptr, nullptr};
    if (node->rec.id < parent->rec.id) {
        parent->left = node;
    } 
    else {
        parent->right = node;
    }
    // count only successes
    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    // TODO
    // begin search at root
    Node* cur = root_;
    while (cur) {
        // return record when ID matches
        if (id == cur->rec.id) {
            return &cur->rec;
        }
        cur = id < cur->rec.id ? cur->left : cur->right;
    }
    // empty link means ID not in tree so return null
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    // TODO: leaf, one child, two children (use the in-order successor or
    // predecessor). Spec Appendix C draws all three.
    // Clue: the successor (leftmost node of the right subtree) has no left
    // child but MAY have a right child: that child takes its place.
    // Clue: --count_ exactly once per successful remove. Counting inside
    // the helper AND here double-counts the two-children case.
    // Clue: when the removed node is the root, root_ itself must change.
    // Search for the target while remembering its parent.
    Node* parent = nullptr;
    Node* cur = root_;
    while (cur && cur->rec.id != id) {
        parent = cur;
        cur = id < cur->rec.id ? cur->left : cur->right;
    }
    if (!cur) {
        return false;
    }

    Node* replacement = nullptr;
    if (cur->left && cur->right) {
        // replace a two child node with in order successor
        Node* succ_parent = cur;
        Node* succ = cur->right;
        while (succ->left) {
            succ_parent = succ;
            succ = succ->left;
        }
        cur->rec = succ->rec;
        replacement = succ->right;
        if (succ_parent == cur) {
            succ_parent->right = replacement;
        } 
        else {
            succ_parent->left = replacement;
        }
        delete succ;
    } 
    else {
        // zero or one child -> put replacement into the old position
        replacement = cur->left ? cur->left : cur->right;
        if (!parent) {
            root_ = replacement;
        } 
        else if (parent->left == cur) {
            parent->left = replacement;
        } 
        else {
            parent->right = replacement;
        }
        delete cur;
    }
    // decrease the size once after removal success
    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    // TODO: empty tree = 0, one node = 1, otherwise 1 + the taller child.
    return height_of(root_);
}

// helper function -> recursively calculate the height of a subtree
std::size_t MemoryIndex::height_of(const Node* n) {
    if (!n) {
        return 0;
    }
    return 1 + std::max(height_of(n->left), height_of(n->right));
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    // TODO: left subtree, then fn(node->rec), then right subtree.
    in_order(root_, fn);
}

// helper function -> recursively traverse a subtree in order
void MemoryIndex::in_order(const Node* n, const std::function<void(const MemoryRecord&)>& fn) {
    if (!n) {
        return;
    }
    in_order(n->left, fn);
    fn(n->rec); // call function on the current nodes record
    in_order(n->right, fn);
}

void MemoryIndex::clear() {
    // TODO
    // Clue: after freeing the nodes, set root_ = nullptr and count_ = 0, or
    // the destructor frees them a second time.
    destroy(root_);
    root_ = nullptr;
    count_ = 0;
}
