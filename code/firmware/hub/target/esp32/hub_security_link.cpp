#include "firmware/hub/target/esp32/hub_security_link.hpp"

#include "firmware/common/security/target_wrapping_key.hpp"

#include "nvs.h"
#include "esp_log.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace gs::hub::target {
namespace {
constexpr char kSecurityTag[] = "gs_hub_security";
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
const char* rejoin_hello_reason(security::HubRejoin::HelloResult result) {
    using Result = security::HubRejoin::HelloResult;
    switch (result) {
        case Result::ChallengeReady: return "challenge_ready";
        case Result::PendingHelloMismatch: return "pending_hello_mismatch";
        case Result::InvalidState: return "invalid_state";
        case Result::InvalidProtocol: return "invalid_protocol";
        case Result::StaleSession: return "stale_session";
        case Result::BindingMismatch: return "binding_mismatch";
        case Result::AuthenticationFailed: return "authentication_failed";
        case Result::ChallengeRandomFailed: return "challenge_random_failed";
        case Result::ChallengeAuthenticationFailed: return "challenge_authentication_failed";
    }
    return "unknown";
}
#endif
std::string id_for_mac(const HubSecurityLink::Mac& mac, const char* prefix) {
    char text[32]{};
    std::snprintf(text, sizeof(text), "%s-%02x%02x%02x%02x%02x%02x", prefix,
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return text;
}

bool load_or_create_home_id(security::CommissioningCrypto& crypto,
                            std::string& home_id, bool& created,
                            const std::string& signed_test_fixture_home_id,
                            bool exact_fixture_hub) {
    created = false;
    nvs_handle_t handle = 0;
    if (nvs_open("gs_home", NVS_READWRITE, &handle) != ESP_OK) return false;

    // A signed TEST_ONLY Home binding is persistent so disabling the profile
    // later cannot silently change the Hub's local Home identity. It is only
    // written into a fresh namespace. Any existing/ambiguous legacy identity
    // is preserved and causes a fail-closed result instead of migration.
    std::size_t fixture_length = 0;
    const auto fixture_read = nvs_get_str(handle, "fixture_home", nullptr,
                                          &fixture_length);
    if (fixture_read == ESP_OK) {
        if (fixture_length < 2 || fixture_length > 65) {
            nvs_close(handle);
            return false;
        }
        std::array<char, 65> fixture{};
        if (nvs_get_str(handle, "fixture_home", fixture.data(),
                        &fixture_length) != ESP_OK || fixture_length == 0 ||
            fixture[fixture_length - 1] != '\0') {
            nvs_close(handle);
            return false;
        }
        std::array<std::uint8_t, 16> prior_raw{};
        std::size_t prior_length = prior_raw.size();
        const auto legacy_read = nvs_get_blob(handle, "id", prior_raw.data(),
                                              &prior_length);
        crypto.secure_zero(prior_raw.data(), prior_raw.size());
        const std::string stored_fixture(fixture.data());
        if (!exact_fixture_hub || legacy_read != ESP_ERR_NVS_NOT_FOUND ||
            stored_fixture != "gs177-test-product" ||
            (!signed_test_fixture_home_id.empty() &&
             signed_test_fixture_home_id != stored_fixture)) {
            nvs_close(handle);
            return false;
        }
        home_id = stored_fixture;
        nvs_close(handle);
        return true;
    }
    if (fixture_read != ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return false;
    }

    std::array<std::uint8_t, 16> raw{};
    std::size_t length = raw.size();
    const auto read = nvs_get_blob(handle, "id", raw.data(), &length);
    if (read == ESP_ERR_NVS_NOT_FOUND) {
        if (!signed_test_fixture_home_id.empty()) {
            if (signed_test_fixture_home_id != "gs177-test-product" ||
                nvs_set_str(handle, "fixture_home",
                            signed_test_fixture_home_id.c_str()) != ESP_OK ||
                nvs_commit(handle) != ESP_OK) {
                nvs_close(handle);
                return false;
            }
            std::array<char, 65> verified{};
            std::size_t verified_length = verified.size();
            const bool committed = nvs_get_str(handle, "fixture_home",
                verified.data(), &verified_length) == ESP_OK &&
                verified_length > 1 && verified_length <= verified.size() &&
                verified[verified_length - 1] == '\0' &&
                signed_test_fixture_home_id == verified.data();
            if (!committed) {
                nvs_close(handle);
                return false;
            }
            created = true;
            home_id = signed_test_fixture_home_id;
            nvs_close(handle);
            return true;
        }
        if (!crypto.random_bytes(raw.data(), raw.size()) ||
            nvs_set_blob(handle, "id", raw.data(), raw.size()) != ESP_OK ||
            nvs_commit(handle) != ESP_OK) {
            nvs_close(handle);
            return false;
        }
        std::array<std::uint8_t, 16> checked{};
        length = checked.size();
        const bool committed = nvs_get_blob(handle, "id", checked.data(),
                                            &length) == ESP_OK &&
                               length == raw.size() && checked == raw;
        crypto.secure_zero(checked.data(), checked.size());
        if (!committed) {
            nvs_close(handle);
            return false;
        }
        created = true;
    } else if (read != ESP_OK || length != raw.size() ||
               !signed_test_fixture_home_id.empty()) {
        nvs_close(handle);
        return false;
    }
    nvs_close(handle);
    if (std::all_of(raw.begin(), raw.end(), [](std::uint8_t byte) { return byte == 0; }))
        return false;
    constexpr char hex[] = "0123456789abcdef";
    home_id = "home-";
    for (auto byte : raw) {
        home_id.push_back(hex[byte >> 4]);
        home_id.push_back(hex[byte & 0x0f]);
    }
    crypto.secure_zero(raw.data(), raw.size());
    return true;
}
}  // namespace

HubSecurityLink::HubSecurityLink() = default;

HubSecurityLink::~HubSecurityLink() {
    for (auto& binding : bindings_)
        crypto_.secure_zero(binding.installation_key.data(),
                            binding.installation_key.size());
    crypto_.secure_zero(wrapping_key_.data(), wrapping_key_.size());
    crypto_.secure_zero(journal_key_.data(), journal_key_.size());
}

bool HubSecurityLink::initialize(
    const Mac& hub_mac, const std::string& signed_test_fixture_home_id) {
    if (registry_ || !crypto_.ready()) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: owner or crypto unavailable");
        faulted_.store(true, std::memory_order_release);
        return false;
    }
    if (!identity_.initialize() || !identity_.public_key("hub", hub_public_key_)) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: local identity unavailable");
        faulted_.store(true, std::memory_order_release);
        return false;
    }
    const auto wrapping_result = security::load_or_create_target_wrapping_key_with_result(
        crypto_, wrapping_key_);
    bool home_created = false;
    const bool exact_fixture_hub = id_for_mac(hub_mac, "hub") ==
        "hub-e072a1d38d34";
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    const bool fixture_home_valid = signed_test_fixture_home_id.empty() ||
        (id_for_mac(hub_mac, "hub") == "hub-e072a1d38d34" &&
         signed_test_fixture_home_id == "gs177-test-product");
#else
    const bool fixture_home_valid = signed_test_fixture_home_id.empty();
#endif
    if (wrapping_result == security::PersistentKeyLoadResult::Error) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: wrapping key storage");
        faulted_.store(true, std::memory_order_release);
        return false;
    }
    if (!fixture_home_valid ||
        !load_or_create_home_id(crypto_, home_id_, home_created,
                                signed_test_fixture_home_id, exact_fixture_hub)) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: Home binding");
        faulted_.store(true, std::memory_order_release);
        return false;
    }
    const bool wrap_created = wrapping_result == security::PersistentKeyLoadResult::Created;
    freshness_ = wrap_created == home_created
        ? (wrap_created ? SecurityFreshness::FreshInstallation
                        : SecurityFreshness::ExistingInstallation)
        : SecurityFreshness::Ambiguous;
    hub_id_ = id_for_mac(hub_mac, "hub");
    security::Bytes journal_salt(home_id_.begin(), home_id_.end());
    journal_salt.insert(journal_salt.end(), hub_id_.begin(), hub_id_.end());
    constexpr char kJournalContext[] = "GharSajag/HubJournal/v1";
    const security::Bytes journal_context(kJournalContext,
                                          kJournalContext + sizeof(kJournalContext) - 1U);
    if (!crypto_.hkdf_sha256(wrapping_key_, journal_salt, journal_context,
                             journal_key_)) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: journal key derivation");
        crypto_.secure_zero(journal_salt.data(), journal_salt.size());
        crypto_.secure_zero(wrapping_key_.data(), wrapping_key_.size());
        faulted_.store(true, std::memory_order_release);
        freshness_ = SecurityFreshness::Ambiguous;
        return false;
    }
    crypto_.secure_zero(journal_salt.data(), journal_salt.size());
    repository_ = std::make_unique<HubRegistryRepository>(
        crypto_, store_, wrapping_key_, home_id_, hub_id_, hub_public_key_,
        kInstalledCapacity, kInstalledCapacity);
    crypto_.secure_zero(wrapping_key_.data(), wrapping_key_.size());
    registry_ = std::make_unique<NodeRegistry>(home_id_, hub_id_,
                                               kInstalledCapacity, kInstalledCapacity);
    auto loaded = repository_->load();
    if (loaded.status == HubRegistryLoadStatus::Corrupt ||
        loaded.status == HubRegistryLoadStatus::IoError ||
        (loaded.status == HubRegistryLoadStatus::Ready &&
         (!loaded.state || !registry_->restore(loaded.state->registry)))) {
        ESP_LOGE(kSecurityTag, "Hub security startup blocked: enrollment registry restore");
        faulted_.store(true, std::memory_order_release);
        freshness_ = SecurityFreshness::Ambiguous;
        return false;
    }
    if (loaded.status == HubRegistryLoadStatus::Ready) {
        bindings_ = loaded.state->bindings;
        registry_migration_ = loaded.state->migration;
        repository_->clear_keys(*loaded.state);
    }
    return true;
}

bool HubSecurityLink::durable_storage_key(security::Key32& out) {
    out.fill(0);
    if (faulted() || !registry_ ||
        std::all_of(journal_key_.begin(), journal_key_.end(),
                    [](std::uint8_t b) { return b == 0; })) return false;
    security::Bytes salt(home_id_.begin(), home_id_.end());
    salt.insert(salt.end(), hub_id_.begin(), hub_id_.end());
    constexpr char context_text[] = "GharSajag/HubDurableStorage/v1";
    const security::Bytes context(context_text, context_text + sizeof(context_text) - 1U);
    const bool ok = crypto_.hkdf_sha256(journal_key_, salt, context, out);
    crypto_.secure_zero(salt.data(), salt.size());
    if (!ok) crypto_.secure_zero(out.data(), out.size());
    return ok;
}

bool HubSecurityLink::event_journal_key(security::Key32& out) {
    out.fill(0);
    if (faulted() || !registry_ ||
        std::none_of(journal_key_.begin(), journal_key_.end(),
                     [](std::uint8_t byte) { return byte != 0; })) {
        crypto_.secure_zero(out.data(), out.size());
        return false;
    }
    out = journal_key_;
    return true;
}

bool HubSecurityLink::authenticated_enrollment_table_digest(
        std::array<std::uint8_t,32>& out) const {
    out.fill(0);
    if (faulted() || !registry_ || !repository_ ||
        registry_migration_.phase != hub::RegistryMigrationPhase::Activated) return false;
    hub::HubRegistryState state{registry_->snapshot(), bindings_, registry_migration_};
    const bool okay = repository_->enrollment_table_digest(state, out);
    repository_->clear_keys(state);
    if (!okay) out.fill(0);
    return okay;
}

bool HubSecurityLink::attach_event_journal(hub::HubJournal& journal,
                                           hub::JournalSlotStore& store,
                                           void (*recovery_cooperate)()) {
    return !faulted() && registry_ && repository_ &&
           std::any_of(journal_key_.begin(), journal_key_.end(),
                       [](std::uint8_t byte) { return byte != 0; }) &&
           journal.attach_persistence(crypto_, store, journal_key_, recovery_cooperate);
}

bool HubSecurityLink::persist_candidate(
    NodeRegistry& candidate,
    const std::vector<security::CommissioningBinding>& bindings) {
    HubRegistryState state{candidate.snapshot(), bindings, registry_migration_};
    const auto fail_closed = [&]() {
        faulted_.store(true, std::memory_order_release);
        active_.clear();
        rejoining_.clear();
        assemblers_.clear();
        return false;
    };
    if (!repository_->save(state)) return fail_closed();
    auto committed = repository_->load();
    if (committed.status != HubRegistryLoadStatus::Ready ||
        committed.schema_version != 2 || !committed.state) {
        if (committed.state) repository_->clear_keys(*committed.state);
        return fail_closed();
    }
    NodeRegistry verified_registry(home_id_, hub_id_, kInstalledCapacity,
                                   kInstalledCapacity);
    if (!verified_registry.restore(committed.state->registry)) {
        repository_->clear_keys(*committed.state);
        return fail_closed();
    }
    candidate = std::move(verified_registry);
    registry_migration_ = committed.state->migration;
    repository_->clear_keys(*committed.state);
    return true;
}

std::optional<HubSecurityLink::Outbound> HubSecurityLink::reply(
    const Mac& destination, const security::wire::Message& message) {
    return Outbound{destination, message};
}

const security::CommissioningBinding* HubSecurityLink::binding_for(
    const std::string& device_id) const {
    const auto found = std::find_if(bindings_.begin(), bindings_.end(),
        [&](const auto& value) { return value.device_id == device_id; });
    return found == bindings_.end() ? nullptr : &*found;
}

bool HubSecurityLink::expected_source(const Mac& source) const {
    if (expected_ && expected_->radio_mac == source) return true;
    if (!registry_) return false;
    for (const auto& record : registry_->snapshot().active)
        if (record.radio_mac == source && !record.quarantined) return true;
    return false;
}

std::optional<HubSecurityLink::Mac> HubSecurityLink::cancel_degraded_pending() {
    std::optional<Mac> abandoned;
    if(expected_) {
        abandoned=expected_->radio_mac;
        crypto_.secure_zero(expected_->installer_code.data(),expected_->installer_code.size());
    }
    expected_.reset();commissioning_.reset();replacing_device_id_.clear();
    replaced_node_.reset();assemblers_.clear();rejoining_.clear();
    if(abandoned && registry_)
        for(const auto& record:registry_->snapshot().active)
            if(record.radio_mac==*abandoned)return std::nullopt;
    return abandoned;
}

std::optional<HubSecurityLink::Mac> HubSecurityLink::expire_candidate(
    std::uint64_t now_ms) {
    if (!expected_ || now_ms <= pairing_deadline_ms_) return std::nullopt;
    const Mac expired = expected_->radio_mac;
    expected_.reset();
    commissioning_.reset();
    replacing_device_id_.clear();
    assemblers_.erase(expired);
    for (const auto& enrolled : registry_->snapshot().active)
        if (enrolled.radio_mac == expired) return std::nullopt;
    return expired;
}

HubSecurityLink::Removal HubSecurityLink::remove_node(const std::string& device_id) {
    Removal outcome;
    if (faulted() || !registry_ || !repository_) return outcome;
    const auto existing = registry_->find(device_id);
    if (!existing) {
        outcome.result = registry_->is_revoked(device_id)
            ? RegistryResult::RevokedDevice : RegistryResult::UnknownDevice;
        return outcome;
    }
    outcome.radio_mac = existing->radio_mac;
    outcome.logical_id = existing->logical_id;
    auto candidate = std::make_unique<NodeRegistry>(home_id_, hub_id_,
                                                    kInstalledCapacity, kInstalledCapacity);
    if (!candidate->restore(registry_->snapshot())) {
        faulted_.store(true, std::memory_order_release);
        active_.clear();
        return outcome;
    }
    outcome.result = candidate->remove(device_id);
    if (outcome.result != RegistryResult::Accepted &&
        outcome.result != RegistryResult::RevocationCapacityFull) return outcome;

    auto next_bindings = bindings_;
    if (outcome.result == RegistryResult::Accepted) {
        const auto old = std::find_if(next_bindings.begin(), next_bindings.end(),
            [&](const auto& value) { return value.device_id == device_id; });
        if (old == next_bindings.end()) {
            faulted_.store(true, std::memory_order_release);
            active_.clear();
            return outcome;
        }
        crypto_.secure_zero(old->installation_key.data(), old->installation_key.size());
        next_bindings.erase(old);
    }
    if (!persist_candidate(*candidate, next_bindings)) {
        faulted_.store(true, std::memory_order_release);
        active_.clear();
        return outcome;
    }
    {
        const std::lock_guard<std::mutex> lock(enrollment_publication_mutex_);
        for (auto& old : bindings_)
            if (old.device_id == device_id)
                crypto_.secure_zero(old.installation_key.data(), old.installation_key.size());
        registry_ = std::move(candidate);
        bindings_ = std::move(next_bindings);
    }
    active_.erase(outcome.radio_mac);
    rejoining_.erase(outcome.radio_mac);
    assemblers_.erase(outcome.radio_mac);
    if (expected_ && expected_->radio_mac == outcome.radio_mac) {
        expected_.reset();
        commissioning_.reset();
        replacing_device_id_.clear();
    }
    outcome.access_stopped = true;
    return outcome;
}

std::optional<HubSecurityLink::Outbound> HubSecurityLink::begin_commissioning(
    const ExpectedNode& exact, std::uint64_t now_ms) {
    return open_commissioning(exact, now_ms, "");
}

std::optional<HubSecurityLink::Outbound> HubSecurityLink::begin_replacement(
    const std::string& old_device_id, const ExpectedNode& exact,
    std::uint64_t now_ms) {
    if (faulted() || !registry_ || old_device_id == exact.device_id ||
        registry_->is_revoked(exact.device_id) ||
        registry_->find(exact.device_id) ||
        registry_->tombstone_count() >= kInstalledCapacity) return std::nullopt;
    const auto old = registry_->find(old_device_id);
    if (!old || old->quarantined || old->logical_id != exact.logical_id ||
        old->room != exact.room || old->function != exact.function ||
        old->radio_mac == exact.radio_mac) return std::nullopt;
    return open_commissioning(exact, now_ms, old_device_id);
}

std::optional<HubSecurityLink::Outbound> HubSecurityLink::open_commissioning(
    const ExpectedNode& exact, std::uint64_t now_ms,
    const std::string& replaced_device_id) {
    EnrolledNode requested;
    requested.device_id = exact.device_id;
    requested.p256_public_key = exact.public_key;
    requested.radio_mac = exact.radio_mac;
    requested.home_id = home_id_;
    requested.hub_id = hub_id_;
    requested.logical_id = exact.logical_id;
    requested.room = exact.room;
    requested.function = exact.function;
    const bool already_enrolled = registry_ && registry_->find(exact.device_id).has_value();
    if (faulted() || !registry_ || expected_ ||
        exact.device_id != id_for_mac(exact.radio_mac, "c3") ||
        exact.public_key[0] != 0x04 ||
        (!already_enrolled && replaced_device_id.empty() &&
         registry_->size() >= kInstalledCapacity) ||
        registry_->is_revoked(exact.device_id) ||
        (already_enrolled && !registry_->can_retry_unactivated(requested)))
        return std::nullopt;
    commissioning_.reset();
    expected_.reset();
    commissioning_ = std::make_unique<security::HubCommissioning>(
        crypto_, "hub", hub_id_, home_id_, exact.device_id,
        exact.public_key, exact.installer_code, exact.logical_id,
        exact.room, exact.function);
    const auto offer = commissioning_->open(now_ms, 120000);
    security::wire::Message message;
    if (!offer || !security::wire::encode(*offer, message)) {
        commissioning_.reset();
        return std::nullopt;
    }
    expected_ = exact;
    replacing_device_id_ = replaced_device_id;
    crypto_.secure_zero(expected_->installer_code.data(),
                        expected_->installer_code.size());
    pairing_deadline_ms_ = now_ms + 120000;
    return reply(exact.radio_mac, message);
}

std::optional<HubSecurityLink::ReplacedNode> HubSecurityLink::take_replaced_node() {
    auto replaced = std::move(replaced_node_);
    replaced_node_.reset();
    return replaced;
}

std::optional<HubSecurityLink::Outbound> HubSecurityLink::accept(
    const Mac& source, const std::uint8_t* packet, std::size_t length,
    std::uint64_t now_ms, bool existing_rejoin_only) {
    if (faulted() || !expected_source(source)) return std::nullopt;
    if (existing_rejoin_only) {
        // Only the separately authenticated activated registry is eligible.
        if(!registry_ || !repository_ ||
           registry_migration_.phase!=hub::RegistryMigrationPhase::Activated) return std::nullopt;
        bool known=false;
        for(const auto& record:registry_->snapshot().active)
            if(record.radio_mac==source && !record.quarantined && record.last_session!=0) known=true;
        if(!known)return std::nullopt;
    }
    auto& assembler = assemblers_.try_emplace(source).first->second;
    const auto message = assembler.push(packet, length, now_ms);
    if (!message) return std::nullopt;
    if(existing_rejoin_only && message->kind!=security::wire::Kind::RejoinHello &&
       message->kind!=security::wire::Kind::RejoinFinal) return std::nullopt;
    security::wire::Message outbound;
    if (message->kind == security::wire::Kind::NodeProof &&
        expected_ && expected_->radio_mac == source && commissioning_) {
        security::NodeProof proof;
        if (!security::wire::decode(*message, proof)) return std::nullopt;
        const auto response = commissioning_->accept(proof, now_ms);
        if (!response || !security::wire::encode(*response, outbound)) return std::nullopt;
        return reply(source, outbound);
    }
    if (message->kind == security::wire::Kind::CommissioningFinal &&
        expected_ && expected_->radio_mac == source && commissioning_) {
        security::CommissioningFinal final;
        if (!security::wire::decode(*message, final)) return std::nullopt;
        const auto ack = commissioning_->confirm(final, now_ms);
        if (!ack || !commissioning_->binding()) return std::nullopt;
        if (!security::wire::encode(*ack, outbound)) return std::nullopt;
        auto candidate = std::make_unique<NodeRegistry>(home_id_, hub_id_,
                                                        kInstalledCapacity, kInstalledCapacity);
        if (!candidate->restore(registry_->snapshot())) return std::nullopt;
        EnrolledNode record;
        const auto& binding = *commissioning_->binding();
        record.device_id = binding.device_id;
        record.p256_public_key = binding.device_public_key;
        record.radio_mac = source;
        record.home_id = binding.home_id;
        record.hub_id = binding.hub_id;
        record.logical_id = binding.logical_id;
        record.room = binding.room;
        record.function = binding.function;
        auto next_bindings = bindings_;
        const auto already = candidate->find(binding.device_id);
        std::optional<ReplacedNode> replacing;
        if (!replacing_device_id_.empty()) {
            const auto old_record = candidate->find(replacing_device_id_);
            if (!old_record || candidate->replace(replacing_device_id_, record) !=
                                   RegistryResult::Accepted) return std::nullopt;
            const auto old_binding = std::find_if(next_bindings.begin(), next_bindings.end(),
                [&](const auto& value) { return value.device_id == replacing_device_id_; });
            if (old_binding == next_bindings.end()) return std::nullopt;
            crypto_.secure_zero(old_binding->installation_key.data(),
                                old_binding->installation_key.size());
            *old_binding = binding;
            replacing = ReplacedNode{old_record->radio_mac, old_record->logical_id};
        } else if (already) {
            if (!candidate->can_retry_unactivated(record)) return std::nullopt;
            const auto old = std::find_if(next_bindings.begin(), next_bindings.end(),
                [&](const auto& value) { return value.device_id == binding.device_id; });
            if (old == next_bindings.end()) return std::nullopt;
            if (crypto_.constant_time_equal(old->installation_key.data(),
                                            binding.installation_key.data(),
                                            binding.installation_key.size()))
                return reply(source, outbound);  // Retransmitted final ACK.
            crypto_.secure_zero(old->installation_key.data(), old->installation_key.size());
            *old = binding;  // Explicit retry replaces an unactivated orphan.
        } else {
            if (candidate->enroll(record) != RegistryResult::Accepted) return std::nullopt;
            next_bindings.push_back(binding);
        }
        if (!persist_candidate(*candidate, next_bindings)) return std::nullopt;
        {
            const std::lock_guard<std::mutex> lock(enrollment_publication_mutex_);
            if (already || replacing) {
                for (auto& old : bindings_)
                    if (old.device_id == (replacing ? replacing_device_id_ : binding.device_id))
                        crypto_.secure_zero(old.installation_key.data(),
                                            old.installation_key.size());
            }
            registry_ = std::move(candidate);
            bindings_ = std::move(next_bindings);
        }
        if (replacing) {
            active_.erase(replacing->radio_mac);
            rejoining_.erase(replacing->radio_mac);
            assemblers_.erase(replacing->radio_mac);
            replaced_node_ = std::move(replacing);
            replacing_device_id_.clear();
        }
        return reply(source, outbound);
    }
    if (message->kind == security::wire::Kind::RejoinHello) {
        security::RejoinHello hello;
        if (!security::wire::decode(*message, hello)) {
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
            ESP_LOGI(kSecurityTag, "REJOIN_HELLO_PARSE rejected reason=decode_failed");
#endif
            return std::nullopt;
        }
        const auto record = registry_->find(hello.device_id);
        const auto* binding = binding_for(hello.device_id);
        if (!record || record->quarantined || record->radio_mac != source ||
            !binding) {
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
            ESP_LOGI(kSecurityTag, "REJOIN_HELLO_RX rejected reason=%s claimed_session=%llu",
                     !record ? "unknown_node" : record->quarantined ? "quarantined_node" :
                     record->radio_mac != source ? "source_mismatch" : "binding_missing",
                     static_cast<unsigned long long>(hello.session));
#endif
            return std::nullopt;
        }
        const auto previous = rejoining_.find(source);
        if (previous != rejoining_.end() && !previous->second->committed) {
            const auto repeated = previous->second->protocol.accept(hello);
            if (repeated && security::wire::encode(*repeated, outbound))
                return reply(source, outbound);
        }
        auto pending = std::make_unique<PendingRejoin>(crypto_, *binding,
                                                       record->last_session);
        security::HubRejoin::HelloResult result{};
        const auto challenge = pending->protocol.accept(hello, &result);
        const bool encoded = challenge && security::wire::encode(*challenge, outbound);
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        ESP_LOGI(kSecurityTag,
                 "REJOIN_HELLO_RX device=%s claimed_session=%llu last_session=%llu version=%u reason=%s",
                 record->device_id.c_str(), static_cast<unsigned long long>(hello.session),
                 static_cast<unsigned long long>(record->last_session),
                 static_cast<unsigned>(hello.version),
                 challenge && !encoded ? "challenge_encode_failed" : rejoin_hello_reason(result));
#endif
        if (!encoded)
            return std::nullopt;
        rejoining_[source] = std::move(pending);
        return reply(source, outbound);
    }
    if (message->kind == security::wire::Kind::RejoinFinal) {
        const auto found = rejoining_.find(source);
        if (found == rejoining_.end()) return std::nullopt;
        security::RejoinFinal final;
        if (!security::wire::decode(*message, final)) return std::nullopt;
        auto& pending = *found->second;
        const auto ack = pending.protocol.confirm(final);
        if (!ack || !pending.protocol.session_salt()) return std::nullopt;
        if (!pending.committed) {
            auto candidate = std::make_unique<NodeRegistry>(
                home_id_, hub_id_, kInstalledCapacity, kInstalledCapacity);
            if (!candidate->restore(registry_->snapshot()) ||
                candidate->rejoin(pending.binding.device_id, source,
                    pending.protocol.authenticated_session()) != RegistryResult::Accepted ||
                !persist_candidate(*candidate, bindings_)) return std::nullopt;
            auto frames = std::make_unique<security::RuntimeFrameSecurity>(
                crypto_, pending.binding);
            if (!frames->start(pending.protocol.authenticated_session(),
                               *pending.protocol.session_salt())) return std::nullopt;
            {
                const std::lock_guard<std::mutex> lock(enrollment_publication_mutex_);
                registry_ = std::move(candidate);
            }
            auto record = registry_->find(pending.binding.device_id);
            if (!record) return std::nullopt;
            active_[source] = ActiveSession{*record, std::move(frames),
                pending.protocol.negotiated_capabilities()};
            pending.committed = true;
            if (expected_ && expected_->radio_mac == source) {
                expected_.reset();
                commissioning_.reset();
            }
        }
        if (!security::wire::encode(*ack, outbound)) return std::nullopt;
        return reply(source, outbound);
    }
    return std::nullopt;
}

const EnrolledNode* HubSecurityLink::ready_node(const Mac& source) const {
    const auto found = active_.find(source);
    return found == active_.end() ? nullptr : &found->second.record;
}

security::RuntimeFrameSecurity* HubSecurityLink::frames_for(const Mac& source) {
    const auto found = active_.find(source);
    return found == active_.end() ? nullptr : found->second.frames.get();
}

bool HubSecurityLink::health_ack_supported(const Mac& source) const {
    const auto found = active_.find(source);
    return found != active_.end() &&
        (found->second.capabilities & security::kHealthAckCapability) != 0;
}

bool HubSecurityLink::activity_policy_supported(const Mac& source) const {
    const auto found = active_.find(source);
    return found != active_.end() &&
        (found->second.capabilities & security::kActivityPolicyCapability) != 0;
}

bool HubSecurityLink::retirement_report_key(const Mac& source,
                                           security::Key32& out) {
    const auto* node = ready_node(source);
    if (node == nullptr) return false;
    const auto* binding = binding_for(node->device_id);
    return binding != nullptr && transport::derive_retirement_report_key(
        crypto_, binding->installation_key, out);
}

bool HubSecurityLink::retirement_enrollment_binding(
        const Mac& source, transport::RetirementEnrollmentBinding& out) {
    const auto* node = ready_node(source);
    return node != nullptr && resolve_enrollment_binding(
        node->device_id, node->logical_id, out);
}

bool HubSecurityLink::resolve_enrollment_binding(
        const std::string& physical_device_id, const std::string& claimed_logical_id,
        transport::RetirementEnrollmentBinding& out) const {
    const std::lock_guard<std::mutex> lock(enrollment_publication_mutex_);
    if (faulted() || !registry_ || physical_device_id.empty() ||
        claimed_logical_id.empty()) return false;
    const auto record = registry_->find(physical_device_id);
    if (!record || record->quarantined || record->logical_id != claimed_logical_id ||
        record->home_id != home_id_ || record->hub_id != hub_id_ ||
        record->enrollment_slot >= registry_->enrollment_slots().size() ||
        record->enrollment_generation == 0) return false;
    const auto& descriptor = registry_->enrollment_slots()[record->enrollment_slot];
    if (descriptor.state != EnrollmentSlotState::Active ||
        descriptor.device_id != record->device_id ||
        descriptor.generation != record->enrollment_generation ||
        std::all_of(descriptor.owner_digest.begin(), descriptor.owner_digest.end(),
                    [](std::uint8_t byte) { return byte == 0; })) return false;
    const auto* binding = binding_for(record->device_id);
    if (binding == nullptr || binding->home_id != home_id_ || binding->hub_id != hub_id_ ||
        binding->device_public_key != record->p256_public_key ||
        binding->logical_id != record->logical_id)
        return false;
    transport::RetirementEnrollmentBinding resolved;
    resolved.digest = descriptor.owner_digest;
    resolved.slot = record->enrollment_slot;
    resolved.generation = record->enrollment_generation;
    out = resolved;
    return true;
}

std::vector<HubSecurityLink::Mac> HubSecurityLink::enrolled_macs() const {
    std::vector<Mac> out;
    if (!registry_) return out;
    for (const auto& record : registry_->snapshot().active)
        if (!record.quarantined) out.push_back(record.radio_mac);
    return out;
}

}  // namespace gs::hub::target
