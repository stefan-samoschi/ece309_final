// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>

bool DepGraph::add_node(const std::string& name) {
    // TODO
    // reject all duplicates -> new node starts with no requirements
    if (requires_.find(name) != requires_.end()) {
        return false;
    }
    requires_[name] = {};
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    // TODO
    // only an existing source node can own a requirement edge!!!
    auto from_it = requires_.find(from);
    if (from_it == requires_.end()) {
        return false;
    }
    for (const std::string& existing : from_it->second) {
        if (existing == to) {
            return false;
        }
    }
    // store both directions
    from_it->second.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    // TODO
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {
    // TODO
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    // TODO: return the stored list; for an unknown name return a reference
    // to an empty vector that outlives the call (e.g. a function-local
    // static const).
    auto it = requires_.find(name);
    if (it != requires_.end()) {
        return it->second;
    }
    // return an empty list rather than inserting unknown node
    static const std::vector<std::string> kNone;
    return kNone;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // TODO: DFS with three colors (white / gray = on the current path /
    // black = finished). Spec §6.2 gives the exact error strings, and
    // Appendix D traces the diamond.
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).

    // reject unknown root before starting traversal
    if (requires_.find(root) == requires_.end()) {
        if (error) {
            *error = "unknown: " + root;
        }
        return false;
    }
    if (out) {
        out->clear();
    }
    // white nodes have not been visited -> the DFS changes them to gray and black
    std::unordered_map<std::string, int> color;
    for (const auto& node : requires_) {
        color[node.first] = 0;
    }
    std::vector<std::string> path;

    std::function<bool(const std::string&)> dfs;
    dfs = [&](const std::string& node) {
        // gray marks node as being on current DFS path
        color[node] = 1;
        path.push_back(node);
        auto it = requires_.find(node);
        const std::vector<std::string>& reqs = it->second;
        for (const std::string& req : reqs) {
            if (requires_.find(req) == requires_.end()) {
                if (error) {
                    *error = "missing: " + req + " (required by " + node + ")";
                }
                return false;
            }
            if (color[req] == 1) {
                //gray requirement is ancestor so construct that cycle path
                std::size_t start = 0;
                for (; start < path.size(); ++start) {
                    if (path[start] == req) {
                        break;
                    }
                }
                std::string cycle;
                for (std::size_t i = start; i < path.size(); ++i) {
                    if (!cycle.empty()) {
                        cycle += " -> ";
                    }
                    cycle += path[i];
                }
                if (!cycle.empty()) {
                    cycle += " -> ";
                }
                cycle += req;
                if (error) {
                    *error = "cycle: " + cycle;
                }
                return false;
            }
            if (color[req] == 0 && !dfs(req)) {
                return false;
            }
        }
        path.pop_back();
        color[node] = 2;
        // append after requirements so dependencies are before this node
        if (out) {
            out->push_back(node);
        }
        return true;
    };
    return dfs(root);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // TODO: BFS over the reversed edges.
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.

    // mark starting name so cycles cannot return it as dependent
    std::unordered_map<std::string, bool> seen;
    seen[name] = true;
    std::vector<std::string> level{name};
    std::vector<std::string> result;
    while (!level.empty()) {
        std::vector<std::string> next;
        for (const std::string& node : level) {
            auto it = required_by_.find(node);
            if (it == required_by_.end()) {
                continue;
            }
            for (const std::string& dependent : it->second) {
                if (seen.find(dependent) != seen.end()) {
                    continue;
                }
                seen[dependent] = true;
                next.push_back(dependent);
            }
        }
        // sort each level to keep alphabetical for equal distances
        std::sort(next.begin(), next.end());
        for (const std::string& node : next) {
            result.push_back(node);
        }
        level.swap(next);
    }
    return result;
}
