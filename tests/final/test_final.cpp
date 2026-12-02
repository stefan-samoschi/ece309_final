// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

// Test 9: heap edge cases for empty, top_k, and k larger than item count
TEST(heap_empty_and_top_k_edges) {
    MinHeap<int> h;
    CHECK(h.empty());
    bool threw = false;
    try { (void)h.top(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
    threw = false;
    try { (void)h.pop(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);
    std::vector<int> items{5, 1, 9, 3, 7};
    CHECK_EQ(top_k(items, 0), (std::vector<int>{}));
    CHECK_EQ(top_k(items, 10), (std::vector<int>{9, 7, 5, 3, 1}));
}

// Test 10: heap top_k results and timing compared with full sort
TEST(heap_top_k_matches_sort) {
    std::mt19937 rng(12345);
    std::vector<int> items(100000);
    for (int& x : items) {x = static_cast<int>(rng() % 1000000);}
    std::vector<int> got = top_k(items, 10);
    std::vector<int> sorted = items;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    CHECK_EQ(got, (std::vector<int>(sorted.begin(), sorted.begin() + 10)));

    auto start = std::chrono::steady_clock::now();
    (void)top_k(items, 10);
    auto end = std::chrono::steady_clock::now();
    double heap_ms = std::chrono::duration<double, std::milli>(end - start).count();
    start = std::chrono::steady_clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    end = std::chrono::steady_clock::now();
    double sort_ms = std::chrono::duration<double, std::milli>(end - start).count();
    std::cout << "heap_top_k_100k k=10: " << heap_ms << " ms; full_sort_100k: " << sort_ms << " ms\n";
}

// Test 11: LRU behavior for zero and one capacity
TEST(lru_capacity_zero_and_update) {
    LruCache<std::string, int> zero(0);
    zero.put("a", 1);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get("a") == nullptr);

    LruCache<std::string, int> one(1);
    one.put("a", 1);
    one.put("a", 42);
    REQUIRE(one.get("a") != nullptr);
    CHECK_EQ(*one.get("a"), 42);
    CHECK_EQ(one.stats().evictions, std::size_t{0});
}

// Test 12: erase entries at head, middle, and tail with checking stats
TEST(lru_erase_head_middle_tail_and_stats) {
    LruCache<std::string, int> c(3);
    c.put("a", 1); c.put("b", 2); c.put("c", 3);
    REQUIRE(c.erase("a"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b"}));
    c.put("d", 4); c.put("e", 5);
    REQUIRE(c.erase("d"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"e", "c"}));
    REQUIRE(c.erase("c"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"e"}));
    CHECK(c.get("missing") == nullptr);
    CHECK_EQ(c.stats().misses, std::size_t{1});
}

// Test 13: BST leaf removal, one child removal, and duplicate insertion
TEST(bst_leaf_one_child_and_duplicate) {
    MemoryIndex t;
    REQUIRE(t.insert(MemoryRecord{10, "ten"}));
    REQUIRE(t.insert(MemoryRecord{5, "five"}));
    REQUIRE(t.insert(MemoryRecord{15, "fifteen"}));
    CHECK(!t.insert(MemoryRecord{10, "duplicate"}));
    REQUIRE(t.remove(5));
    REQUIRE(t.remove(10));
    CHECK(t.find(10) == nullptr);
    CHECK_EQ(t.size(), std::size_t{1});
    REQUIRE(t.find(15) != nullptr);
}

// Test 14: root removal, in order traversal, empty BST
TEST(bst_remove_root_and_in_order) {
    MemoryIndex t;
    for (std::uint64_t id : {20, 10, 30, 25, 40}) {REQUIRE(t.insert(MemoryRecord{id, "x"}));}
    REQUIRE(t.remove(20));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{10, 25, 30, 40}));
    REQUIRE(t.remove(10)); REQUIRE(t.remove(25)); REQUIRE(t.remove(30)); REQUIRE(t.remove(40));
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK_EQ(t.height(), std::size_t{0});
}

// Test 15: compare sequential and shuffled BST height at 1000 nodes
TEST(bst_sequential_and_shuffled_heights) {
    MemoryIndex sequential;
    for (std::uint64_t id = 1; id <= 1000; ++id) {sequential.insert(MemoryRecord{id, "x"});}
    std::vector<std::uint64_t> ids;
    for (std::uint64_t id = 1; id <= 1000; ++id) {ids.push_back(id);}
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    MemoryIndex shuffled;
    for (std::uint64_t id : ids) {shuffled.insert(MemoryRecord{id, "x"});}
    std::cout << "bst_heights sequential=" << sequential.height()  << " shuffled=" << shuffled.height() << "\n";
    CHECK_EQ(sequential.height(), std::size_t{1000});
    CHECK(shuffled.height() < 30);
}

// Test 16: preserve protected, pinned, recent context items
TEST(ctx_protected_and_recent_survive) {
    std::vector<ContextItem> items{
        {Role::System, 100, false}, {Role::Tool, 100, false},
        {Role::User, 100, true}, {Role::Assistant, 100, false},
        {Role::User, 100, false}};
    ContextPlan p = select_context(items, 250, 2);
    CHECK(p.keep.size() >= 3);
    CHECK(p.keep[0] == 0);
    CHECK(p.keep[p.keep.size() - 1] == 4);
    CHECK(p.over_budget);
}

// Test 17: verify zero budget keeps every context item
TEST(ctx_zero_budget_keeps_everything) {
    std::vector<ContextItem> items{{Role::User, 10, false}, {Role::Tool, 20, false}};
    ContextPlan p = select_context(items, 0, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1}));
    CHECK_EQ(p.total_tokens, std::size_t{30});
    CHECK(!p.over_budget);
}

// Test 18: allowlist, pattern, and confirm policy decision
TEST(pol_allow_pattern_confirm_allowlist) {
    ArgumentPatternPolicy patterns({";", "rm -rf", ""});
    CommandRequest safe{"ls", {}, ""};
    CHECK(patterns.evaluate(safe).kind == Decision::Kind::Allow);
    CommandRequest bad{"cat", {"a;rm"}, ""};
    CHECK(patterns.evaluate(bad).kind == Decision::Kind::Deny);
    AllowlistPolicy allow({"ls", "echo"});
    CHECK(allow.evaluate(safe).kind == Decision::Kind::Allow);
    CommandRequest rm{"rm", {}, ""};
    CHECK(allow.evaluate(rm).kind == Decision::Kind::Deny);
    ConfirmPolicy confirm({"git"});
    CommandRequest git{"git", {"status"}, ""};
    CHECK(confirm.evaluate(git).kind == Decision::Kind::Ask);
    CHECK(confirm.evaluate(safe).kind == Decision::Kind::Allow);
}

// Test 19: nested policy chains and deny by default behavior
TEST(pol_nested_chain_and_empty) {
    PolicyChain empty;
    CHECK(empty.evaluate(CommandRequest{}).kind == Decision::Kind::Deny);
    PolicyChain inner;
    inner.add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "inner_ask"));
    PolicyChain outer;
    outer.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok"));
    outer.add(std::make_unique<PolicyChain>(std::move(inner)));
    CHECK(outer.evaluate(CommandRequest{}).kind == Decision::Kind::Ask);
}

// Test 20: rate limit policy with max zero
TEST(pol_rate_limit_zero) {
    ManualClock clock;
    RateLimitPolicy p(0, 60.0, clock);
    CHECK(p.evaluate(CommandRequest{}).kind == Decision::Kind::Deny);
    CHECK_EQ(p.tracked(), std::size_t{0});
}

// Test 21: dependency chains, missing roots, missing requirements
TEST(graph_chain_missing_and_unknown) {
    DepGraph g;
    g.add_node("a"); 
    g.add_node("b"); 
    g.add_node("c");
    g.add_edge("a", "b"); 
    g.add_edge("b", "c");
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"c", "b", "a"}));
    CHECK(!g.order_from("unknown", &order, &error));
    CHECK_EQ(error, std::string("unknown: unknown"));
    DepGraph missing;
    missing.add_node("a"); missing.add_edge("a", "gone");
    CHECK(!missing.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("missing: gone (required by a)"));
}

// Test 22: dependent ordering through graph containing cycle
TEST(graph_dependents_distance_and_cycles) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) {g.add_node(n);}
    g.add_edge("b", "a"); 
    g.add_edge("c", "a");
    g.add_edge("d", "b");
    g.add_edge("a", "d");
    CHECK_EQ(g.dependents("a"), (std::vector<std::string>{"b", "c", "d"}));
    CHECK(g.dependents("missing").empty());
}

// Test 23: unique posting and empty index search edge cases
TEST(index_postings_unique_and_empty) {
    SkillIndex ix;
    ix.add(7, "alpha beta alpha");
    CHECK_EQ(ix.word_count(), std::size_t{2});
    REQUIRE(ix.postings("alpha") != nullptr);
    CHECK_EQ(*ix.postings("alpha"), (std::vector<std::size_t>{7}));
    CHECK_EQ(ix.search("", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(ix.search("missing", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(ix.search("beta", 0), (std::vector<std::size_t>{}));
}

// Test 24: timing comparison between index search and linear search
TEST(index_timing_table) {
    std::vector<std::string> docs;
    for (std::size_t i = 0; i < 5000; ++i){
        docs.push_back("format table document" + std::to_string(i));
    }
    for (std::size_t n : {std::size_t{100}, std::size_t{1000}, std::size_t{5000}}) {
        SkillIndex ix;
        for (std::size_t i = 0; i < n; ++i) {
            ix.add(i, docs[i]);
        }
        auto start = std::chrono::steady_clock::now();
        for (int q = 0; q < 100; ++q) {
            (void)ix.search("format table", 5);
        }
        auto end = std::chrono::steady_clock::now();
        double index_ms = std::chrono::duration<double, std::milli>(end - start).count() / 100.0;

        std::vector<std::string> subset(docs.begin(), docs.begin() + n);
        start = std::chrono::steady_clock::now();
        for (int q = 0; q < 100; ++q) {
            (void)linear_search(subset, "format table", 5);
        }
        end = std::chrono::steady_clock::now();
        double linear_ms = std::chrono::duration<double, std::milli>(end - start).count() / 100.0;
        std::cout << "index_timing " << n << ": " << index_ms << " ms/query index, " << linear_ms << " ms/query linear\n";
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
