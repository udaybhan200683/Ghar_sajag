// Host-only synthetic acceptance oracle for the GS-D029 review.
// No real storage parser, authentication, device access, or production linkage.
#include <cstdint>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Identity {
    std::uint64_t ordinal;
    std::string key;
    std::string payload;
    std::string owner;
    std::uint64_t epoch;
};
struct Event {
    Identity id;
    bool snapshot_completed;
};
struct Receipt {
    std::uint64_t position;
    Identity id;
    // Synthetic fixture expectation, NOT a cryptographic verification result.
    bool exact_commit_proof;
};
struct History {
    std::uint64_t selected_head;
    std::string owner;
    std::uint64_t epoch;
    std::vector<Event> events;
    std::vector<Receipt> receipts;
};
struct Outcome {
    bool accepted{false};
    std::set<std::uint64_t> completed;
    std::set<std::uint64_t> pending;
    std::size_t redundant{0};
};

// Models only the desired logical result AFTER independent validation of the
// complete selected inventory, all frames, commit evidence and retirement
// obligations. It must not be used as a recovery implementation or authority.
Outcome expected_view(const History& history) {
    if (history.owner.empty() || history.epoch == 0 ||
        history.selected_head != history.receipts.size()) return {};
    std::map<std::uint64_t, Event> inventory;
    std::set<std::string> keys;
    Outcome candidate;
    for (const auto& event : history.events) {
        const auto& id = event.id;
        if (id.ordinal == 0 || id.key.empty() || id.payload.empty() ||
            id.owner != history.owner || id.epoch != history.epoch ||
            !inventory.emplace(id.ordinal, event).second ||
            !keys.insert(id.key).second) return {};
        if (event.snapshot_completed) candidate.completed.insert(id.ordinal);
    }
    for (std::size_t i = 0; i < history.receipts.size(); ++i) {
        const auto& receipt = history.receipts[i];
        const auto& id = receipt.id;
        const auto found = inventory.find(id.ordinal);
        if (receipt.position != i + 1 || !receipt.exact_commit_proof ||
            found == inventory.end()) return {};
        const auto& expected = found->second.id;
        if (id.key != expected.key || id.payload != expected.payload ||
            id.owner != expected.owner || id.epoch != expected.epoch ||
            found->second.snapshot_completed) return {};
        if (!candidate.completed.insert(id.ordinal).second) ++candidate.redundant;
    }
    for (const auto& pair : inventory) {
        if (candidate.completed.count(pair.first) == 0) candidate.pending.insert(pair.first);
    }
    candidate.accepted = true;
    return candidate;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void rejected(const History& history, const char* message) {
    const auto result = expected_view(history);
    require(!result.accepted && result.completed.empty() && result.pending.empty() &&
            result.redundant == 0, message);
}

void test_contract() {
    const Identity a{1, "fixture/1", "payload-a", "fixture-home", 7};
    const Identity b{2, "fixture/2", "payload-b", "fixture-home", 7};
    const Identity c{3, "fixture/3", "payload-c", "fixture-home", 7};
    const Identity d{4, "fixture/4", "payload-d", "fixture-home", 7};
    const History selected{3, "fixture-home", 7,
        {{a, false}, {b, false}, {c, false}, {d, false}},
        {{1, a, true}, {2, a, true}, {3, c, true}}};
    const auto result = expected_view(selected);
    require(result.accepted && result.redundant == 1 &&
            result.completed == std::set<std::uint64_t>{1, 3} &&
            result.pending == std::set<std::uint64_t>{2, 4},
            "duplicate must not consume a different event or hide later completion");
    const auto replay = expected_view(selected);
    require(replay.accepted && replay.completed == result.completed &&
            replay.pending == result.pending && replay.redundant == result.redundant,
            "repeat assessment must be deterministic");
    auto valid = selected;
    valid.receipts[1].id = b;
    const auto normal = expected_view(valid);
    require(normal.accepted && normal.redundant == 0 &&
            normal.completed == std::set<std::uint64_t>{1, 2, 3} &&
            normal.pending == std::set<std::uint64_t>{4}, "valid control");

    auto bad = selected; bad.receipts.pop_back();
    rejected(bad, "missing selected suffix");
    bad = selected; bad.receipts[2].exact_commit_proof = false;
    rejected(bad, "unverified later completion");
    bad = selected; bad.receipts[1].exact_commit_proof = false;
    rejected(bad, "unverified redundant completion");
    bad = selected; bad.receipts[2].id.payload = "conflict";
    rejected(bad, "conflicting later payload");
    bad = selected; bad.receipts[1].id.key = b.key;
    rejected(bad, "ordinal and key mismatch");
    bad = selected; bad.receipts[1].id.owner = "other-home";
    rejected(bad, "wrong owner");
    bad = selected; ++bad.receipts[1].id.epoch;
    rejected(bad, "wrong epoch");
    bad = selected; bad.receipts[2].id.ordinal = 99;
    rejected(bad, "missing event body");
    bad = selected; bad.receipts[2].position = 2;
    rejected(bad, "repeated physical receipt position");
    bad = selected; bad.selected_head = 2;
    rejected(bad, "extra receipt outside model's selected range");
    bad = selected; bad.events[1].id.key = a.key;
    rejected(bad, "ambiguous event inventory");
    bad = selected; bad.events[0].snapshot_completed = true;
    rejected(bad, "snapshot overlap is deliberately outside proposed repair class");
    std::cout << "PASS: synthetic recovery contract (3 positive checks, 12 rejection cases)\n";
}
}  // namespace

int main() {
    try { test_contract(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
