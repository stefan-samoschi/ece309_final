// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.

#include "policy/policies.h"

#include <utility>
#include <string>

AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs) {
    // TODO: copy the names into programs_ (an std::unordered_set).
    // Clue: sets use insert(x), not push_back(x). One-liner: in the member
    // initializer list,  programs_(programs.begin(), programs.end()).
    for (const std::string& program : programs) {
        programs_.insert(program);
    }
}

Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    // TODO
    // Clue: test membership with  programs_.count(x) > 0  or
    // programs_.find(x) != programs_.end().  (contains() is C++20; this
    // project is C++17.)  Build results with Decision::allow(reason, name())
    // and Decision::deny(reason, name()). Any non-empty reason is fine;
    // naming the program ("'rm' is not on the allowlist") helps the user.

    // match the whole program name -> arguments do not affect allowlisting
    if (programs_.count(req.program) != 0) {
        return Decision::allow("program is allowlisted", name());
    }
    return Decision::deny("'" + req.program + "' is not on the allowlist", name());
}

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns) : patterns_(std::move(patterns)) {
    // keep the configured patterns to check each command line
}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    // TODO: search req.command_line() for each pattern.
    // Clue: std::string::find returns std::string::npos when it finds
    // nothing, NOT 0 or false. "if (line.find(p))" is true for almost
    // everything. Compare with npos.
    // Clue: skip empty patterns: every string "contains" the empty string.
    const std::string line = req.command_line();
    for (const std::string& pattern : patterns_) {
        if (!pattern.empty() && line.find(pattern) != std::string::npos) {
            return Decision::deny("command contains forbidden pattern \"" + pattern + "\"", name());
        }
    }
    return Decision::allow("no forbidden patterns", name());
}

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs) {
    // TODO
    // copy program names that require explicit user confirmation
    for (const std::string& program : programs) {
        programs_.insert(program);
    }
}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    // TODO: Decision::ask(...) for listed programs, Decision::allow(...) otherwise.
    // ask only for exact matches in configured program set
    if (programs_.count(req.program) != 0) {
        return Decision::ask("confirmation required", name());
    }
    return Decision::allow("confirmation not required", name());
}

RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock) : max_(max_commands), window_(window_seconds), clock_(clock) {
    // retain configurations in arguments
}

Decision RateLimitPolicy::evaluate(const CommandRequest& req) {
    // TODO: drop timestamps that left the window, then decide.
    // Clues, in order:
    //  1. now = clock_.now_seconds().
    //  2. While the queue is NOT empty and its front timestamp has left the
    //     window, pop it. A timestamp s is still INSIDE when now - s < window_,
    //     so it has left when now - s >= window_ (exactly window_ seconds old
    //     counts as gone). Calling front() on an empty queue is undefined
    //     behavior (UBSan says "misaligned address"): check empty() first.
    //  3. If the queue already holds max_ timestamps: Deny, and do NOT push.
    //  4. Otherwise push(now) and Allow. Only allowed requests are recorded.

    // remove expired allowed request timestamps before checking the limit
    (void)req;
    const double now = clock_.now_seconds();
    while (!times_.empty() && now - times_.front() >= window_) {
        times_.pop();
    }
    if (max_ == 0 || times_.size() >= max_) {
        return Decision::deny("rate limit: " + std::to_string(max_) + " commands per " + std::to_string(window_) + " s", name());
    }
    times_.push(now);
    return Decision::allow("within rate limit", name());
}

std::size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
