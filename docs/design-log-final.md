# Final Project Design Log

**Author:** Stefan Samoschi · **P2 code used:** instructor reference · **P3 code used:** instructor reference  
**Tools used:** ChatGPT for GitHub help, Copilot for debugging tests and explaining guidelines more in depth, also used Copilot for build errors (mostly because i dont know all the powershell commands), lastly CMake, GCC, WSL

## 1. LRU cache: why get and put are O(1)

When `get` finds a key, the map takes me straight to its node. If that node is in the middle of the list (`P -> X -> N`), I link P directly to N, then move X to the front by updating its links and `head_`. That takes a fixed number of pointer updates no matter how many entries are cached, so a cache hit is O(1) on average.

When `put` adds a new key to a full cache, `tail_` points to the entry I need to evict. I unlink that entry, remove its key from the map, and then delete its node; for a one item cache, both ends of the list become empty. I add the new node at the front and put its address in the map. Since finding and updating either end of the list takes a fixed number of steps, `put` is also O(1) on average, assuming the usual expected O(1) map operations.

## 2. Heap and top_k

For `top_k`, I keep a min-heap of the best `k` items seen so far. The smallest item in that heap is the waekest of the current top k, so a new item only replaces it if it is better. Most items need just one comparison. Replacements take a heap pop and push and each are O(log k). That gives O(n log k) work over `n` items instead of sorting the whole collection. At the end, I pop the selected items and reverse them to get largest first order.

In my 100,000 integer test, when selecting the top 10 it took 0.7919 ms and while sorting the full input it took 2.9182 ms. The exact times will vary by machine, but this run showed the benefit of only keeping a small heap. I also checked the selected values against the first ten items from a descending full sort.

## 3. BST height

I measured a height of 1000 when inserting ID 1 through 1000 in order compared with a height of 25 when I shuffled those same ID using a fixed seed. In sorted order every new ID goes to the right of the previous one, so the tree turns into a chain. A search can then walk through all `n` nodes, making `find` O(n) in this case. Shuffling gives the tree a more balanced shape and a much shorter search path in this test.

An AVL  would prevent that degeneration by keeping the height bounded as items are added or removed. An AVL tree does this by tracking subtree heights and rotating nodes when needed. I kept this implementation unbalanced because that is what the core project asks for.

## 4. Three colors in DFS

I use three colors to tell apart nodes that DFS has not reached yet, nodes it is currently exploring, and nodes it has finished. Those states are white, gray, and black (as given by helper comments). The distinction matters because an edge back to a gray node is a cycle, but an edge to a black node just points to work that was already completed.

The diamond `a -> b`, `a -> c`, `b -> d`, `c -> d` shows why. DFS reaches `d` through `b` first, then reaches it again through `c`. A simple visited/not-visited check could mistake that second visit for a cycle. With three colors, `d` is black by then, so DFS skips it and still produces the correct order: `d, b, c, a`.

## 5. Inverted index vs. linear scan

I generated documents and ran 100 searches (using test 24) for format table at each collection size. The results below are average milliseconds per query from that run.

| documents | index (ms/query) | linear (ms/query) |
|-----------|------------------|-------------------|
|--- 100--- | ----0.024142 ----|----- 0.211005 ----|
|--- 1,000- | -----0.195777--- |----- 2.1732 ------|
|-- 5,000 --|---- 1.17597----- | -----11.9919 -----|

For these test documents both query words appear in every document so their posting lists grow with the collection. That means indexed search still has more matches to score as the data grows. However, it was faster than the linear scan in each measurement, the index follows the relevant posting lists, while the baseline retokenizes and checks every document for every query. If the query words were rarer, the posting lists would be shorter and the index would have less work to do.

## 6. Threat model

The default chain blocks programs that are not on its allowlist and rejects commands containing the configured risky patterns. Some allowlisted programs like `git`, `make`, and `python3` also require confirmation and the rate limit caps requests that reach that policy. Commands are simulated rather than executed. This harness does not run them on the machine. The policy is not a general purpose sandbox though, it only checks the specific program names and patterns it was configured with and it cannot establish that arbitrary arguments or scripts would be safe to run elsewhere.

## 7. What I would design differently

If I were starting again I would add focused tests for pointer edge cases earlier, especially for the LRU cache and BST removal. Those tests make it easier to find the faulty operation than starting from a failing end to end demo (which sucks to debug). I would also warm up the benchmarks and repeat each timing several times because a single run can shift with system load. The implementation itself would stay the same but I would have better evidence and clearer feedback while debugging.
