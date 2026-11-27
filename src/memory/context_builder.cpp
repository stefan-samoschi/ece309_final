// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    // TODO: total the tokens; if they fit, keep everything. Otherwise push
    // every unprotected item onto a MinHeap keyed on (drop_rank(role), index)
    // and pop/drop until the total fits or the heap is empty.
    //
    // Clues:
    //  * Heap entries:  MinHeap<std::pair<int, std::size_t>> heap;
    //    std::pair compares .first, then .second, which is exactly
    //    "lowest rank first, then oldest first".
    //  * "The last keep_recent items" start at index items.size() - keep_recent,
    //    but these are unsigned: if keep_recent > items.size() that
    //    subtraction wraps around to a huge number. Handle that case first.
    //  * A vector<bool> keep(items.size(), true) makes the final pass easy:
    //    collect the indices still marked true, in ascending order.
    //  * total_tokens is the sum of the KEPT items; over_budget is
    //    total_tokens > budget.

    // start by keeping everything and tallying full token cost
    std::vector<bool> keep(items.size(), true);
    std::size_t total = 0;
    for (const ContextItem& item : items) {
        total += item.tokens;
    }

    // zero budget means unlimited, otherwise no trimming needed if fits
    if (budget == 0 || total <= budget) {
        ContextPlan plan;
        plan.keep.reserve(items.size());
        plan.total_tokens = total;
        for (std::size_t i = 0; i < items.size(); ++i) {
            plan.keep.push_back(i);
        }
        plan.over_budget = false;
        return plan;
    }

    // find where the protected recent message range begins
    std::size_t recent_start = keep_recent < items.size() ? items.size() - keep_recent : 0;
    MinHeap<std::pair<int, std::size_t>> heap;
    for (std::size_t i = 0; i < items.size(); ++i) {
        // system, pinned, and recent messages are protected
        bool protected_item = items[i].role == Role::System || items[i].pinned || i >= recent_start;
        // heap order drops lowest ranked and oldest unprotected message first
        if (!protected_item) {
            heap.push({drop_rank(items[i].role), i});
        }
    }

    // drop messages in priority order until budget fits
    while (total > budget && !heap.empty()) {
        std::size_t i = heap.pop().second;
        keep[i] = false;
        total -= items[i].tokens;
    }

    // collect retained indices in original order and report final budget
    ContextPlan plan;
    plan.total_tokens = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (keep[i]) {
            plan.keep.push_back(i);
            plan.total_tokens += items[i].tokens;
        }
    }
    plan.over_budget = plan.total_tokens > budget;
    return plan;
}
