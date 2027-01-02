#include "firmware/node/storage/node_recovery_persistence.hpp"
#include "firmware/node/storage/activity_checkpoint_schedule.hpp"
#include "esp_private/partition_linux.h"
#include "firmware/node/target/esp32c3/node_journal_partition.hpp"
#include "firmware/common/security/nvs_association_blob_store.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
#include "firmware/hub/commissioning/registry/registry_persistence.hpp"
#include "firmware/hub/storage/node_retirement_snapshot.hpp"
#include "firmware/hub/storage/durable_event_outbox.hpp"
#include "firmware/hub/storage/outbox_journal_backend.hpp"
#include "firmware/hub/storage/runtime_state_store.hpp"
#include "firmware/hub/runtime/hub_runtime.hpp"
#include "nvs_durable_blob_store.hpp"
#include "tests/support/host/security/openssl_commissioning_crypto.hpp"
#include "tests/support/host/storage/littlefs_memory_store.hpp"

#include <catch2/catch_test_macros.hpp>
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

using gs::hub::durable::RetirementSnapshot;
using gs::hub::durable::RetirementSnapshotReference;
using gs::hub::durable::RetirementSnapshotRepository;
using gs::host::security::OpenSslCommissioningCrypto;
using gs::security::Bytes;
using gs::security::Key32;
using gs::transport::RetirementEventKey;

RetirementSnapshot full_snapshot(std::uint64_t generation) {
    RetirementSnapshot snapshot;
    snapshot.storage_epoch = 7;
    snapshot.generation = generation;
    snapshot.occupancy_mask = 0x03ff;
    for (std::size_t node_index = 0; node_index < snapshot.nodes.size(); ++node_index) {
        auto& node = snapshot.nodes[node_index];
        node.binding_digest.fill(static_cast<std::uint8_t>(node_index + 1));
        node.enrollment_generation = 1;
        node.report_generation = generation;
        node.report_hmac.fill(static_cast<std::uint8_t>(generation));
        node.current_origin_session = 99;
        node.durable_admission_highwater = 100;
        node.pending_count = 32;
        for (std::size_t key_index = 0; key_index < node.pending_count; ++key_index)
            node.pending[key_index] = {99, key_index + 1};
    }
    return snapshot;
}

void print_partition_stats(const char* partition, const nvs_stats_t& stats) {
    std::cout << "NVS_PARTITION name=" << partition
              << " total_entries=" << stats.total_entries
              << " used_entries=" << stats.used_entries
              << " free_entries=" << stats.free_entries
              << " namespace_count=" << stats.namespace_count << '\n';
}

class SimulatedNvsPowerCut final {};

class NvsCutStore final : public gs::hub::durable::BlobStore {
public:
    NvsCutStore(gs::hub::target::NvsDurableBlobStore& store, std::string cut_key)
        : store_(store), cut_key_(std::move(cut_key)) {}
    bool read(const std::string& key, Bytes& value, bool& found) override {
        return store_.read(key, value, found);
    }
    bool write_immutable(const std::string& key, const Bytes& value) override {
        return store_.write_immutable(key, value);
    }
    bool replace(const std::string& key, const Bytes& value) override {
        const auto persisted = store_.replace(key, value);
        if (persisted && key == cut_key_ && !cut_) {
            cut_ = true;
            throw SimulatedNvsPowerCut{};
        }
        return persisted;
    }
    bool erase_if_equals(const std::string& key, const Bytes& value) override {
        return store_.erase_if_equals(key, value);
    }
    bool cut() const { return cut_; }
private:
    gs::hub::target::NvsDurableBlobStore& store_;
    std::string cut_key_;
    bool cut_{false};
};
}  // namespace

#include "tests/cpp/semantic_repeated_outages_campaign.inc"

namespace {
void run_nvs_littlefs_campaign(std::uint64_t first_count,
                               std::uint64_t second_count,
                               std::uint64_t littlefs_bytes,
                               bool expect_backpressure = false,
                               SemanticOutageProfile profile =
                                   SemanticOutageProfile::PairedDoorSensitivity) {
    REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);
    gs::hub::target::NvsDurableBlobStore nvs;
    REQUIRE(nvs.initialize());
    const auto owner_restart = [&]() {
        REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
        // A device restart also reconstructs the adapter object. Rebuild it at
        // the same address because the campaign's DurableStore references this
        // BlobStore for the lifetime of the test.
        nvs.~NvsDurableBlobStore();
        new (&nvs) gs::hub::target::NvsDurableBlobStore();
        REQUIRE(nvs.initialize());
    };
    gs::host::storage::LittleFsMemoryStore disk(littlefs_bytes);
    semantic_repeated_outages_campaign(disk, first_count, second_count,
        littlefs_bytes, "littlefs+nvs", expect_backpressure, &nvs, owner_restart,
        profile);
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
}
}  // namespace

TEST_CASE("HubRuntime repeated outages use pinned LittleFS and S3 NVS roots",
          "[gs148][nvs][littlefs][runtime][outages]") {
    run_nvs_littlefs_campaign(3552, 6550, 7U * 1024U * 1024U);
}

TEST_CASE("HubRuntime combined stores preserve safe four MiB refusal",
          "[gs148][nvs][littlefs][runtime][backpressure]") {
    run_nvs_littlefs_campaign(3552, 6550, 4U * 1024U * 1024U, true);
}

TEST_CASE("HubRuntime mixed six-source HIGH and compound baseline outages fit four MiB LittleFS",
          "[gs148][nvs][littlefs][runtime][mixed-outages][four-mib]") {
    constexpr std::uint64_t carry_in_outage_inputs = 512;
    const std::array<std::uint64_t, 3> second_outage_populations{
        3552, 3946, 5772};
    for (const auto population : second_outage_populations) {
        std::cout << "NVS_LITTLEFS_MIXED_PROFILE prior_outage_inputs="
                  << carry_in_outage_inputs << " second_outage_population="
                  << population << " six_nodes=6 duration_hours_each=48 littlefs_budget=4194304\n";
        run_nvs_littlefs_campaign(carry_in_outage_inputs, population,
            4U * 1024U * 1024U, false,
            SemanticOutageProfile::MixedHighCompound);
    }
}

TEST_CASE("HubRuntime mixed six-source headroom and burst outages fit seven MiB LittleFS",
          "[gs148][nvs][littlefs][runtime][mixed-outages][seven-mib]") {
    constexpr std::uint64_t carry_in_outage_inputs = 512;
    const std::array<std::uint64_t, 2> second_outage_populations{6358, 6550};
    for (const auto population : second_outage_populations) {
        std::cout << "NVS_LITTLEFS_MIXED_PROFILE prior_outage_inputs="
                  << carry_in_outage_inputs << " second_outage_population="
                  << population << " six_nodes=6 duration_hours_each=48 littlefs_budget=7340032\n";
        run_nvs_littlefs_campaign(carry_in_outage_inputs, population,
            7U * 1024U * 1024U, false,
            SemanticOutageProfile::MixedHighCompound);
    }
}

TEST_CASE("HubRuntime mixed six-source headroom and burst outages fit five MiB LittleFS",
          "[gs148][nvs][littlefs][runtime][mixed-outages][five-mib]") {
    constexpr std::uint64_t carry_in_outage_inputs = 512;
    for (const auto population : {6358U, 6550U}) {
        std::cout << "NVS_LITTLEFS_MIXED_PROFILE prior_outage_inputs="
                  << carry_in_outage_inputs << " second_outage_population="
                  << population << " six_nodes=6 duration_hours_each=48 littlefs_budget=5242880\n";
        run_nvs_littlefs_campaign(carry_in_outage_inputs, population,
            5U * 1024U * 1024U, false,
            SemanticOutageProfile::MixedHighCompound);
    }
}

TEST_CASE("256 KiB S3 state NVS stores and recovers authenticated retirement banks",
          "[gs148][nvs][retirement]") {
    using namespace gs::hub::durable;
    const auto* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "gs_state");
    REQUIRE(partition != nullptr);
    REQUIRE(partition->size == 0x40000U);
    REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);

    OpenSslCommissioningCrypto crypto;
    Key32 key{};
    key.fill(0x77);
    std::array<RetirementSnapshotReference, 3> references{};
    nvs_stats_t before{};
    nvs_stats_t after{};

    {
        gs::hub::target::NvsDurableBlobStore blobs;
        REQUIRE(blobs.initialize());
        REQUIRE(nvs_get_stats("gs_state", &before) == ESP_OK);
        print_partition_stats("gs_state_before", before);

        RetirementSnapshotRepository repository(blobs, crypto, key, 7);
        for (std::size_t i = 0; i < references.size(); ++i) {
            auto snapshot = full_snapshot(i + 1);
            Bytes encoded;
            REQUIRE(RetirementSnapshotRepository::encode(crypto, key, snapshot,
                                                         encoded));
            REQUIRE(encoded.size() == 6097);
            REQUIRE(encoded.size() <= kRetirementSnapshotBankBytes);
            std::cout << "NVS_RETIREMENT_BANK generation=" << snapshot.generation
                      << " payload_bytes=" << encoded.size() << '\n';
            const std::uint8_t referenced_mask = static_cast<std::uint8_t>(
                (1U << i) - 1U);
            REQUIRE(repository.prepare_bank(snapshot, referenced_mask, references[i]));
            RetirementSnapshot restored;
            REQUIRE(repository.load(references[i], restored));
            REQUIRE(restored.generation == snapshot.generation);
            REQUIRE(restored.node_count() == 10);
            REQUIRE(restored.nodes[9].pending_count == 32);
        }

        DurableStore selected_store(blobs, crypto, key, 7);
        Checkpoint selected_checkpoint;
        selected_checkpoint.storage_epoch = 7;
        selected_checkpoint.generation = 3;
        selected_checkpoint.reducer_state = {0x53, 0x33, 0x14};
        selected_checkpoint.report_snapshot = references[2];
        REQUIRE(selected_store.checkpoint(selected_checkpoint));
        RecoveryState selected_state;
        REQUIRE(selected_store.recover(selected_state));
        REQUIRE(selected_state.checkpoint_generation == 3);
        REQUIRE(selected_state.checkpoint.reducer_state == selected_checkpoint.reducer_state);
        REQUIRE(selected_state.checkpoint.report_snapshot.has_value());
        REQUIRE(selected_state.checkpoint.report_snapshot->bank == references[2].bank);
        REQUIRE(selected_state.checkpoint.report_snapshot->generation == references[2].generation);
        REQUIRE(selected_state.checkpoint.report_snapshot->digest == references[2].digest);

        REQUIRE(nvs_get_stats("gs_state", &after) == ESP_OK);
        print_partition_stats("gs_state_selected_root", after);
        REQUIRE(after.used_entries > before.used_entries);
        REQUIRE(after.used_entries < after.total_entries);
        REQUIRE(after.free_entries > 0);
    }

    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
    {
        gs::hub::target::NvsDurableBlobStore reinitialized;
        REQUIRE(reinitialized.initialize());
        RetirementSnapshotRepository repository(reinitialized, crypto, key, 7);
        DurableStore selected_store(reinitialized, crypto, key, 7);
        RecoveryState selected_state;
        REQUIRE(selected_store.recover(selected_state));
        REQUIRE(selected_state.checkpoint_generation == 3);
        REQUIRE(selected_state.checkpoint.reducer_state == Bytes{0x53, 0x33, 0x14});
        REQUIRE(selected_state.checkpoint.report_snapshot.has_value());
        REQUIRE(selected_state.checkpoint.report_snapshot->bank == references[2].bank);
        REQUIRE(selected_state.checkpoint.report_snapshot->generation == references[2].generation);
        REQUIRE(selected_state.checkpoint.report_snapshot->digest == references[2].digest);
        RetirementSnapshot selected_report;
        REQUIRE(repository.load(*selected_state.checkpoint.report_snapshot, selected_report));
        REQUIRE(selected_report.generation == 3);
        REQUIRE(selected_report.node_count() == 10);
        for (const auto& reference : references) {
            RetirementSnapshot restored;
            REQUIRE(repository.load(reference, restored));
            REQUIRE(restored.node_count() == 10);
            REQUIRE(restored.nodes[0].pending_count == 32);
            REQUIRE(restored.nodes[9].pending[31] == RetirementEventKey{99, 32});
        }
        REQUIRE(nvs_get_stats("gs_state", &after) == ESP_OK);
        print_partition_stats("gs_state_after_reinit", after);
    }
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
}

TEST_CASE("24 KiB registry NVS stores an opaque bounded snapshot and recovers it",
          "[gs148][nvs][registry]") {
    const auto* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs");
    REQUIRE(partition != nullptr);
    REQUIRE(partition->size == 0x6000U);
    REQUIRE(nvs_flash_erase() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);

    Bytes opaque_snapshot(8192);
    for (std::size_t i = 0; i < opaque_snapshot.size(); ++i)
        opaque_snapshot[i] = static_cast<std::uint8_t>((i * 29U + 7U) & 0xffU);

    nvs_stats_t before{};
    nvs_stats_t after{};
    REQUIRE(nvs_get_stats(nullptr, &before) == ESP_OK);
    {
        gs::security::NvsRegistryBlobStore registry;
        REQUIRE(registry.write(opaque_snapshot));
        Bytes recovered;
        bool found = false;
        REQUIRE(registry.read(recovered, found));
        REQUIRE(found);
        REQUIRE(recovered == opaque_snapshot);
        REQUIRE(nvs_get_stats(nullptr, &after) == ESP_OK);
        print_partition_stats("nvs_registry_snapshot", after);
        REQUIRE(after.used_entries > before.used_entries);
        REQUIRE(after.used_entries < after.total_entries);
        REQUIRE(after.free_entries > 0);
    }

    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);
    {
        gs::security::NvsRegistryBlobStore reinitialized;
        Bytes recovered;
        bool found = false;
        REQUIRE(reinitialized.read(recovered, found));
        REQUIRE(found);
        REQUIRE(recovered == opaque_snapshot);
        REQUIRE(nvs_get_stats(nullptr, &after) == ESP_OK);
        print_partition_stats("nvs_registry_after_reinit", after);
    }
    REQUIRE(nvs_flash_deinit() == ESP_OK);
}

TEST_CASE("24 KiB registry NVS preserves six-source session and enrollment churn",
          "[gs148][nvs][registry][session-churn]") {
    const auto* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs");
    REQUIRE(partition != nullptr);
    REQUIRE(partition->size == 0x6000U);
    REQUIRE(nvs_flash_erase() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);

    OpenSslCommissioningCrypto crypto;
    Key32 wrapping_key{};
    wrapping_key.fill(0x39);
    gs::security::P256PublicKey hub_public_key{};
    hub_public_key[0] = 0x04;
    hub_public_key[1] = 0x79;
    constexpr char home_id[] = "session-home";
    constexpr char hub_id[] = "session-hub";
    constexpr std::uint64_t initial_session = 41;
    std::array<std::uint64_t, 6> sessions{};
    std::array<std::array<std::uint8_t, 6>, 6> radio_macs{};
    std::array<std::string, 6> physical_ids{};
    gs::hub::NodeRegistry registry(home_id, hub_id, 10, 16);
    gs::hub::HubRegistryState state;
    state.registry.home_id = home_id;
    state.registry.hub_id = hub_id;
    state.migration.phase = gs::hub::RegistryMigrationPhase::FreshInstallation;
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        physical_ids[slot] = "session-source-" + std::to_string(slot);
        radio_macs[slot] = {0x02, 0x47, 0x53, 0x14, 0x00,
                            static_cast<std::uint8_t>(slot + 1)};
        gs::hub::EnrolledNode node;
        node.device_id = physical_ids[slot];
        node.p256_public_key[0] = 0x04;
        node.p256_public_key[1] = static_cast<std::uint8_t>(0x50U + slot);
        node.radio_mac = radio_macs[slot];
        node.home_id = home_id;
        node.hub_id = hub_id;
        node.logical_id = "session-logical-" + std::to_string(slot);
        node.room = "entry";
        node.function = "door";
        node.last_session = initial_session;
        REQUIRE(registry.enroll(node) == gs::hub::RegistryResult::Accepted);
        sessions[slot] = initial_session;

        gs::security::CommissioningBinding binding;
        binding.device_id = node.device_id;
        binding.logical_id = node.logical_id;
        binding.room = node.room;
        binding.function = node.function;
        binding.home_id = node.home_id;
        binding.hub_id = node.hub_id;
        binding.device_public_key = node.p256_public_key;
        binding.hub_public_key = hub_public_key;
        binding.installation_key.fill(static_cast<std::uint8_t>(0x41U + slot));
        state.bindings.push_back(binding);
    }
    state.registry = registry.snapshot();

    nvs_stats_t before{};
    nvs_stats_t after{};
    REQUIRE(nvs_get_stats(nullptr, &before) == ESP_OK);
    {
        gs::security::NvsRegistryBlobStore store;
        gs::hub::HubRegistryRepository repository(
            crypto, store, wrapping_key, home_id, hub_id, hub_public_key, 10, 16);
        REQUIRE(repository.load().status == gs::hub::HubRegistryLoadStatus::Missing);
        REQUIRE(repository.save(state));
        for (std::size_t n = 0; n < 80; ++n) {
            const auto slot = n % sessions.size();
            ++sessions[slot];
            REQUIRE(registry.rejoin(physical_ids[slot], radio_macs[slot], sessions[slot]) ==
                    gs::hub::RegistryResult::Accepted);
            state.registry = registry.snapshot();
            REQUIRE(repository.save(state));
        }
        REQUIRE(nvs_get_stats(nullptr, &after) == ESP_OK);
        REQUIRE(after.used_entries < after.total_entries);
        REQUIRE(after.free_entries > 0);
        std::cout << "WP1_NVS_REGISTRY_SESSION_CHURN sources=6 sessions=80 generation=81"
                  << " total_entries=" << after.total_entries
                  << " used_entries=" << after.used_entries
                  << " free_entries=" << after.free_entries << '\n';
    }

    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);
    gs::security::NvsRegistryBlobStore reopened_store;
    gs::hub::HubRegistryRepository reopened(
        crypto, reopened_store, wrapping_key, home_id, hub_id, hub_public_key, 10, 16);
    auto loaded = reopened.load();
    REQUIRE(loaded.status == gs::hub::HubRegistryLoadStatus::Ready);
    REQUIRE(loaded.generation == 81);
    REQUIRE(loaded.state.has_value());
    gs::hub::NodeRegistry restored(home_id, hub_id, 10, 16);
    REQUIRE(restored.restore(loaded.state->registry));
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        const auto record = restored.find(physical_ids[slot]);
        REQUIRE(record.has_value());
        REQUIRE(record->last_session == sessions[slot]);
        REQUIRE(restored.rejoin(physical_ids[slot], radio_macs[slot], sessions[slot]) ==
                gs::hub::RegistryResult::StaleSession);
    }

    auto replacement = *restored.find(physical_ids[0]);
    replacement.device_id = "session-source-replacement";
    replacement.p256_public_key[1] = 0x7a;
    replacement.radio_mac[5] = 0x7a;
    replacement.last_session = 0;
    REQUIRE(restored.replace(physical_ids[0], replacement) ==
            gs::hub::RegistryResult::Accepted);
    auto replaced_state = *loaded.state;
    replaced_state.registry = restored.snapshot();
    const auto old_binding = std::remove_if(replaced_state.bindings.begin(),
        replaced_state.bindings.end(), [&](const auto& binding) {
            return binding.device_id == physical_ids[0];
        });
    REQUIRE(old_binding != replaced_state.bindings.end());
    replaced_state.bindings.erase(old_binding, replaced_state.bindings.end());
    gs::security::CommissioningBinding replacement_binding;
    replacement_binding.device_id = replacement.device_id;
    replacement_binding.logical_id = replacement.logical_id;
    replacement_binding.room = replacement.room;
    replacement_binding.function = replacement.function;
    replacement_binding.home_id = replacement.home_id;
    replacement_binding.hub_id = replacement.hub_id;
    replacement_binding.device_public_key = replacement.p256_public_key;
    replacement_binding.hub_public_key = hub_public_key;
    replacement_binding.installation_key.fill(0x7a);
    replaced_state.bindings.push_back(replacement_binding);
    REQUIRE(reopened.save(replaced_state));
    reopened.clear_keys(*loaded.state);
    reopened.clear_keys(replaced_state);
    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);

    gs::security::NvsRegistryBlobStore final_store;
    gs::hub::HubRegistryRepository final_repository(
        crypto, final_store, wrapping_key, home_id, hub_id, hub_public_key, 10, 16);
    auto final_state = final_repository.load();
    REQUIRE(final_state.status == gs::hub::HubRegistryLoadStatus::Ready);
    REQUIRE(final_state.generation == 82);
    REQUIRE(final_state.state.has_value());
    gs::hub::NodeRegistry final_registry(home_id, hub_id, 10, 16);
    REQUIRE(final_registry.restore(final_state.state->registry));
    REQUIRE(final_registry.is_revoked(physical_ids[0]));
    REQUIRE(final_registry.rejoin(physical_ids[0], radio_macs[0], sessions[0] + 1) ==
            gs::hub::RegistryResult::RevokedDevice);
    const auto replacement_record = final_registry.find(replacement.device_id);
    REQUIRE(replacement_record.has_value());
    REQUIRE(replacement_record->enrollment_slot == 6);
    REQUIRE(replacement_record->enrollment_generation == 1);
    REQUIRE(final_registry.rejoin(replacement.device_id, replacement.radio_mac, 1) ==
            gs::hub::RegistryResult::Accepted);
    final_repository.clear_keys(*final_state.state);
    reopened.clear_keys(state);
    REQUIRE(nvs_flash_deinit() == ESP_OK);
}

TEST_CASE("HubRuntime recovers persisted enrollment churn across GIC4 context exhaustion",
          "[gs148][nvs][registry][gic4][session-churn]") {
    using namespace gs::hub;
    using namespace gs::hub::durable;
    using namespace gs::hub::storage;

    const auto* state_partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "gs_state");
    const auto* registry_partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs");
    REQUIRE(state_partition != nullptr);
    REQUIRE(registry_partition != nullptr);
    REQUIRE(state_partition->size == 0x40000U);
    REQUIRE(registry_partition->size == 0x6000U);
    REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);
    REQUIRE(nvs_flash_erase() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);

    OpenSslCommissioningCrypto crypto;
    Key32 wrapping_key{};
    wrapping_key.fill(0x39);
    Key32 outbox_key{};
    outbox_key.fill(0x57);
    const CloudAuthorityBinding authority{"session-home", "session-hub", 10};
    gs::security::P256PublicKey hub_public_key{};
    hub_public_key[0] = 0x04;
    hub_public_key[1] = 0x79;

    std::array<std::uint64_t, 6> sessions{};
    sessions.fill(41);
    std::array<std::array<std::uint8_t, 6>, 6> radio_macs{};
    std::array<std::string, 6> physical_ids{};
    std::array<std::string, 6> logical_ids{};
    HubRegistryState registry_state;
    registry_state.registry.home_id = authority.home_id;
    registry_state.registry.hub_id = authority.hub_device_id;
    registry_state.migration.phase = RegistryMigrationPhase::FreshInstallation;
    NodeRegistry registry(authority.home_id, authority.hub_device_id, 10, 16);

    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        physical_ids[slot] = "integrated-source-" + std::to_string(slot);
        logical_ids[slot] = "integrated-room-" + std::to_string(slot);
        radio_macs[slot] = {0x02, 0x47, 0x53, 0x14, 0x10,
                            static_cast<std::uint8_t>(slot + 1)};
        EnrolledNode node;
        node.device_id = physical_ids[slot];
        node.p256_public_key[0] = 0x04;
        node.p256_public_key[1] = static_cast<std::uint8_t>(0x50U + slot);
        node.radio_mac = radio_macs[slot];
        node.home_id = authority.home_id;
        node.hub_id = authority.hub_device_id;
        node.logical_id = logical_ids[slot];
        node.room = "entry";
        node.function = "door";
        node.last_session = sessions[slot];
        REQUIRE(registry.enroll(node) == RegistryResult::Accepted);

        gs::security::CommissioningBinding binding;
        binding.device_id = node.device_id;
        binding.logical_id = node.logical_id;
        binding.room = node.room;
        binding.function = node.function;
        binding.home_id = node.home_id;
        binding.hub_id = node.hub_id;
        binding.device_public_key = node.p256_public_key;
        binding.hub_public_key = hub_public_key;
        binding.installation_key.fill(static_cast<std::uint8_t>(0x41U + slot));
        registry_state.bindings.push_back(binding);
    }
    registry_state.registry = registry.snapshot();

    auto registry_blob = std::make_unique<gs::security::NvsRegistryBlobStore>();
    auto registry_repository = std::make_unique<HubRegistryRepository>(
        crypto, *registry_blob, wrapping_key, authority.home_id,
        authority.hub_device_id, hub_public_key, 10, 16);
    REQUIRE(registry_repository->load().status == HubRegistryLoadStatus::Missing);
    REQUIRE(registry_repository->save(registry_state));
    auto selected_registry = registry_repository->load();
    REQUIRE(selected_registry.status == HubRegistryLoadStatus::Ready);
    REQUIRE(selected_registry.generation == 1);
    REQUIRE(selected_registry.state.has_value());
    std::array<Key32, 10> owner_digests{};
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        const auto& descriptor = registry.enrollment_slots()[slot];
        REQUIRE(descriptor.state == EnrollmentSlotState::Active);
        owner_digests[slot] = selected_registry.state->registry
            .enrollment_slots[slot].owner_digest;
        REQUIRE(std::any_of(owner_digests[slot].begin(), owner_digests[slot].end(),
                            [](std::uint8_t byte) { return byte != 0; }));
    }

    constexpr std::uint64_t partition_bytes = 4U * 1024U * 1024U;
    gs::host::storage::LittleFsMemoryStore disk(partition_bytes);
    auto budget = std::make_unique<LifecycleCapacity>();
    OutboxLimits limits;
    limits.segment_bytes = 128U * 1024U;
    limits.completion_escrow_enabled = true;
    limits.body_retirement_enabled = true;
    limits.semantic_retirement_enabled = true;
    limits.protected_completion_bytes = 51200;
    limits.filesystem_workspace_bytes = 768U * 1024U;
    auto outbox = std::make_unique<DurableEventOutbox>(disk, crypto, outbox_key, limits);
    auto runtime_state = std::make_unique<RuntimeStateStore>(disk, crypto, outbox_key, true);
    outbox->bind_lifecycle_capacity(*budget);
    runtime_state->bind_lifecycle_capacity(*budget);
    REQUIRE(outbox->recover() == OutboxRecovery::Empty);
    auto backend = std::make_unique<OutboxJournalBackend>(*outbox);
    auto runtime = std::make_unique<HubRuntime>(32, *backend);
    runtime->bind_runtime_state(*runtime_state);
    REQUIRE(runtime->restore_from_journal());
    REQUIRE(runtime->enable_rule_intent_stream({partition_bytes, 512U * 1024U}, true));

    gs::ActivityRuleConfig rules;
    rules.quiet_hours_enabled = true;
    rules.quiet_start_minute = 0;
    rules.quiet_end_minute = 1439;
    rules.door_open_timeout_seconds = 30;
    rules.daytime_inactivity_enabled = false;
    rules.post_door_inactivity_enabled = false;
    rules.morning_sequence_enabled = false;
    rules.night_activity_enabled = false;
    runtime->configure_activity_rules(rules);

    std::vector<HubRuleDecisionIntent> expected_intents;
    std::vector<SemanticInputProof> original_proofs;
    const auto require_pending_intents = [](RuntimeStateStore& selected,
            const std::vector<HubRuleDecisionIntent>& intents) {
        for (const auto& intent : intents) {
            bool found = false;
            bool exact = false;
            bool completed = false;
            REQUIRE(selected.match_rule_intent(intent, found, exact, completed));
            REQUIRE(found);
            REQUIRE(exact);
            REQUIRE_FALSE(completed);
        }
    };
    for (std::size_t visit = 0; visit < 80; ++visit) {
        const auto slot = visit % sessions.size();
        ++sessions[slot];
        REQUIRE(registry.rejoin(physical_ids[slot], radio_macs[slot], sessions[slot]) ==
                RegistryResult::Accepted);
        registry_state.registry = registry.snapshot();
        REQUIRE(registry_repository->save(registry_state));
        runtime->authorize_node(logical_ids[slot], sessions[slot], true);

        for (std::uint64_t sequence = 1; sequence <= 2; ++sequence) {
            const auto at = static_cast<gs::EpochSeconds>(1800001000 + visit * 4 + sequence);
            gs::NodeMessage message;
            message.node_id = logical_ids[slot];
            message.session_id = sessions[slot];
            message.sequence_number = sequence;
            message.sensor_type = gs::SensorType::Reed;
            message.event_type = sequence == 1 ? gs::EventKind::DoorOpen
                                                : gs::EventKind::DoorClosed;
            message.location = "entry";
            message.occurred_at = at;
            message.monotonic_ms = static_cast<gs::Milliseconds>(at) * 1000;
            message.battery_mv = 3000;
            message.rssi_dbm = -40;
            REQUIRE(runtime->observe_authenticated_contact(
                logical_ids[slot], sessions[slot],
                static_cast<std::uint64_t>(at) * 1000U, at));
            const auto admitted = registry.find(physical_ids[slot]);
            REQUIRE(admitted.has_value());
            REQUIRE(runtime->authenticated_radio_message_callback(
                message, logical_ids[slot], physical_ids[slot], sessions[slot], at,
                static_cast<std::uint64_t>(at) * 1000U,
                admitted->enrollment_slot, admitted->enrollment_generation,
                owner_digests[slot]));
            const auto result = runtime->run_state_once(600, &authority);
            REQUIRE(result.has_value());
            REQUIRE(result->ack == gs::AckClass::Durable);
            REQUIRE(result->state_changed);
            REQUIRE(result->rule_signals.size() == (sequence == 1 ? 1U : 0U));
            if (sequence == 1) {
                HubRuleDecisionIntent intent;
                intent.decision = result->rule_signals.front();
                intent.decided_at = at;
                intent.source_event_key = result->key.str();
                intent.origin_home_id = authority.home_id;
                intent.origin_hub_device_id = authority.hub_device_id;
                intent.origin_ownership_epoch = authority.ownership_epoch;
                expected_intents.push_back(intent);
                SemanticInputProof proof;
                REQUIRE(runtime_state->semantic_input_proof(intent.source_event_key, proof));
                original_proofs.push_back(std::move(proof));
            }
        }
    }
    REQUIRE(expected_intents.size() == 80);
    require_pending_intents(*runtime_state, expected_intents);
    auto final_registry_state = registry_repository->load();
    REQUIRE(final_registry_state.status == HubRegistryLoadStatus::Ready);
    REQUIRE(final_registry_state.generation == 81);
    REQUIRE(final_registry_state.state.has_value());

    auto owner_blob = std::make_unique<gs::hub::target::NvsDurableBlobStore>();
    REQUIRE(owner_blob->initialize());
    auto selected_owner = std::make_unique<DurableStore>(*owner_blob, crypto, outbox_key, 7);
    auto reports = std::make_unique<RetirementSnapshotRepository>(
        *owner_blob, crypto, outbox_key, 7);
    RetirementSnapshot report;
    report.storage_epoch = 7;
    report.generation = 1;
    report.occupancy_mask = 0x3f;
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        const auto admitted = registry.find(physical_ids[slot]);
        REQUIRE(admitted.has_value());
        auto& node = report.nodes[slot];
        node.binding_digest = owner_digests[slot];
        node.enrollment_generation = admitted->enrollment_generation;
        node.report_generation = 1;
        node.current_origin_session = sessions[slot];
        node.durable_admission_highwater = 2;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch = 7;
        wire.generation = 1;
        wire.current_origin_session = node.current_origin_session;
        wire.durable_admission_highwater = node.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        Key32 report_key{};
        REQUIRE(gs::transport::derive_retirement_report_key(crypto, owner_digests[slot],
                                                            report_key));
        REQUIRE(gs::transport::fragment_retirement_report(crypto, report_key,
                                                          wire, fragments));
        node.report_hmac = fragments.report_hmac;
    }
    RetirementSnapshotReference report_reference;
    const auto select_report = [&]() {
        std::uint8_t referenced_mask = 0;
        if (report_reference.valid()) {
            RecoveryState previous;
            REQUIRE(selected_owner->recover(previous));
            referenced_mask = previous.recovery_report_bank_mask;
        }
        REQUIRE(reports->prepare_bank(report, referenced_mask, report_reference));
        Checkpoint checkpoint;
        checkpoint.storage_epoch = 7;
        checkpoint.generation = report.generation;
        checkpoint.report_snapshot = report_reference;
        REQUIRE(selected_owner->checkpoint(checkpoint));
        RetirementSnapshot selected_report;
        REQUIRE(reports->load(report_reference, selected_report));
        REQUIRE(selected_report.generation == report.generation);
    };
    select_report();
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));
    BodyCompactionStats body_stats;
    REQUIRE(runtime->compact_semantic_input_bodies(*outbox, authority, body_stats) ==
            ReclaimResult::Reclaimed);
    REQUIRE(body_stats.retired_records == 160);
    REQUIRE(outbox->backend_completed_count() == 0);
    require_pending_intents(*runtime_state, expected_intents);
    IdentityCompactionPlan identity_plan;
    const auto retain = [](void*, const IdentityCompactionRecord&) { return true; };
    REQUIRE(runtime->plan_identity_compaction(retain, nullptr, identity_plan));
    REQUIRE(identity_plan.authority_context_count == 64);
    REQUIRE(identity_plan.retained_records >= 80);
    REQUIRE(runtime->compact_identity_generation(4096, identity_plan));

    runtime.reset();
    backend.reset();
    runtime_state.reset();
    outbox.reset();
    registry_repository.reset();
    registry_blob.reset();
    reports.reset();
    selected_owner.reset();
    owner_blob.reset();
    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
    disk.remount();
    REQUIRE(nvs_flash_init() == ESP_OK);
    owner_blob = std::make_unique<gs::hub::target::NvsDurableBlobStore>();
    REQUIRE(owner_blob->initialize());
    selected_owner = std::make_unique<DurableStore>(*owner_blob, crypto, outbox_key, 7);
    reports = std::make_unique<RetirementSnapshotRepository>(
        *owner_blob, crypto, outbox_key, 7);
    registry_blob = std::make_unique<gs::security::NvsRegistryBlobStore>();
    registry_repository = std::make_unique<HubRegistryRepository>(
        crypto, *registry_blob, wrapping_key, authority.home_id,
        authority.hub_device_id, hub_public_key, 10, 16);
    final_registry_state = registry_repository->load();
    REQUIRE(final_registry_state.status == HubRegistryLoadStatus::Ready);
    REQUIRE(final_registry_state.generation == 81);
    REQUIRE(final_registry_state.state.has_value());
    NodeRegistry restored_registry(authority.home_id, authority.hub_device_id, 10, 16);
    REQUIRE(restored_registry.restore(final_registry_state.state->registry));
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        const auto admitted = restored_registry.find(physical_ids[slot]);
        REQUIRE(admitted.has_value());
        REQUIRE(admitted->last_session == sessions[slot]);
        REQUIRE(restored_registry.rejoin(physical_ids[slot], radio_macs[slot],
                                         sessions[slot]) == RegistryResult::StaleSession);
    }
    RecoveryState owner_recovery;
    REQUIRE(selected_owner->recover(owner_recovery));
    REQUIRE(owner_recovery.checkpoint.report_snapshot.has_value());
    REQUIRE(owner_recovery.checkpoint.report_snapshot->bank == report_reference.bank);
    REQUIRE(owner_recovery.checkpoint.report_snapshot->generation == report_reference.generation);
    REQUIRE(owner_recovery.checkpoint.report_snapshot->digest == report_reference.digest);
    RetirementSnapshot recovered_report;
    REQUIRE(reports->load(report_reference, recovered_report));
    REQUIRE(recovered_report.generation == report.generation);

    budget = std::make_unique<LifecycleCapacity>();
    outbox = std::make_unique<DurableEventOutbox>(disk, crypto, outbox_key, limits);
    runtime_state = std::make_unique<RuntimeStateStore>(disk, crypto, outbox_key, true);
    outbox->bind_lifecycle_capacity(*budget);
    runtime_state->bind_lifecycle_capacity(*budget);
    REQUIRE(outbox->recover() == OutboxRecovery::Ready);
    backend = std::make_unique<OutboxJournalBackend>(*outbox);
    runtime = std::make_unique<HubRuntime>(32, *backend);
    runtime->bind_runtime_state(*runtime_state);
    REQUIRE(runtime_state->recover(outbox->record_count()));
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));
    REQUIRE(runtime->restore_from_journal());
    REQUIRE(expected_intents.size() == 80);
    for (std::size_t n = 0; n < expected_intents.size(); ++n) {
        SemanticInputProof proof;
        bool found = false;
        bool exact = false;
        bool completed = false;
        REQUIRE(runtime_state->semantic_input_proof(
            expected_intents[n].source_event_key, proof));
        REQUIRE(proof.event_ordinal == original_proofs[n].event_ordinal);
        REQUIRE(proof.payload_digest == original_proofs[n].payload_digest);
        REQUIRE(proof.owner.binding_digest == original_proofs[n].owner.binding_digest);
        REQUIRE(proof.authority.home_id == authority.home_id);
        REQUIRE(proof.authority.hub_device_id == authority.hub_device_id);
        REQUIRE(proof.authority.ownership_epoch == authority.ownership_epoch);
        REQUIRE(runtime_state->match_rule_intent(expected_intents[n],
                                                found, exact, completed));
        REQUIRE(found);
        REQUIRE(exact);
        REQUIRE_FALSE(completed);
    }

    auto replacement = *restored_registry.find(physical_ids[0]);
    replacement.device_id = "integrated-source-replacement";
    replacement.p256_public_key[1] = 0x7a;
    replacement.radio_mac[5] = 0x7a;
    replacement.last_session = 0;
    REQUIRE(restored_registry.replace(physical_ids[0], replacement) ==
            RegistryResult::Accepted);
    final_registry_state.state->registry = restored_registry.snapshot();
    const auto old_binding = std::remove_if(final_registry_state.state->bindings.begin(),
        final_registry_state.state->bindings.end(), [&](const auto& binding) {
            return binding.device_id == physical_ids[0];
        });
    REQUIRE(old_binding != final_registry_state.state->bindings.end());
    final_registry_state.state->bindings.erase(old_binding,
        final_registry_state.state->bindings.end());
    gs::security::CommissioningBinding replacement_binding;
    replacement_binding.device_id = replacement.device_id;
    replacement_binding.logical_id = replacement.logical_id;
    replacement_binding.room = replacement.room;
    replacement_binding.function = replacement.function;
    replacement_binding.home_id = replacement.home_id;
    replacement_binding.hub_id = replacement.hub_id;
    replacement_binding.device_public_key = replacement.p256_public_key;
    replacement_binding.hub_public_key = hub_public_key;
    replacement_binding.installation_key.fill(0x7a);
    final_registry_state.state->bindings.push_back(replacement_binding);
    REQUIRE(registry_repository->save(*final_registry_state.state));
    auto replacement_registry = registry_repository->load();
    REQUIRE(replacement_registry.status == HubRegistryLoadStatus::Ready);
    REQUIRE(replacement_registry.generation == 82);
    REQUIRE(replacement_registry.state.has_value());
    NodeRegistry replacement_restored(authority.home_id, authority.hub_device_id, 10, 16);
    REQUIRE(replacement_restored.restore(replacement_registry.state->registry));
    REQUIRE(replacement_restored.is_revoked(physical_ids[0]));
    REQUIRE(replacement_restored.rejoin(physical_ids[0], radio_macs[0],
                                        sessions[0] + 1) == RegistryResult::RevokedDevice);
    const auto replacement_owner = replacement_restored.find(replacement.device_id);
    REQUIRE(replacement_owner.has_value());
    REQUIRE(replacement_owner->enrollment_slot == 6);
    REQUIRE(replacement_owner->enrollment_generation == 1);
    const auto replacement_digest = replacement_registry.state->registry
        .enrollment_slots[replacement_owner->enrollment_slot].owner_digest;

    report.generation = 2;
    report.occupancy_mask = 0x7f;
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        auto& node = report.nodes[slot];
        node.report_generation = 2;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch = 7;
        wire.generation = 2;
        wire.current_origin_session = node.current_origin_session;
        wire.durable_admission_highwater = node.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        Key32 report_key{};
        REQUIRE(gs::transport::derive_retirement_report_key(crypto,
                                                            owner_digests[slot], report_key));
        REQUIRE(gs::transport::fragment_retirement_report(crypto, report_key,
                                                          wire, fragments));
        node.report_hmac = fragments.report_hmac;
    }
    auto& replacement_report = report.nodes[replacement_owner->enrollment_slot];
    replacement_report.binding_digest = replacement_digest;
    replacement_report.enrollment_generation = replacement_owner->enrollment_generation;
    replacement_report.report_generation = 2;
    replacement_report.current_origin_session = 1;
    replacement_report.durable_admission_highwater = 0;
    gs::transport::NodeRetirementReportV1 replacement_wire;
    replacement_wire.epoch = 7;
    replacement_wire.generation = 2;
    replacement_wire.current_origin_session = 1;
    replacement_wire.durable_admission_highwater = 0;
    gs::transport::RetirementFragmentSet replacement_fragments;
    Key32 replacement_report_key{};
    REQUIRE(gs::transport::derive_retirement_report_key(crypto, replacement_digest,
                                                        replacement_report_key));
    REQUIRE(gs::transport::fragment_retirement_report(crypto, replacement_report_key,
                                                      replacement_wire, replacement_fragments));
    replacement_report.report_hmac = replacement_fragments.report_hmac;
    select_report();
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));

    runtime->authorize_node(logical_ids[0], 1, true);
    gs::NodeMessage replacement_message;
    replacement_message.node_id = logical_ids[0];
    replacement_message.session_id = 1;
    replacement_message.sequence_number = 1;
    replacement_message.sensor_type = gs::SensorType::Reed;
    replacement_message.event_type = gs::EventKind::DoorOpen;
    replacement_message.location = "entry";
    replacement_message.occurred_at = static_cast<gs::EpochSeconds>(1800001400);
    replacement_message.monotonic_ms = 1800001400000LL;
    replacement_message.battery_mv = 3000;
    replacement_message.rssi_dbm = -40;
    REQUIRE(runtime->observe_authenticated_contact(logical_ids[0], 1,
                static_cast<std::uint64_t>(*replacement_message.occurred_at) * 1000U,
                *replacement_message.occurred_at));
    REQUIRE(runtime->authenticated_radio_message_callback(
        replacement_message, logical_ids[0], replacement.device_id, 1,
        *replacement_message.occurred_at,
        static_cast<std::uint64_t>(replacement_message.monotonic_ms),
        replacement_owner->enrollment_slot, replacement_owner->enrollment_generation,
        replacement_digest));
    const auto replacement_result = runtime->run_state_once(600, &authority);
    REQUIRE(replacement_result.has_value());
    REQUIRE(replacement_result->ack == gs::AckClass::Durable);
    REQUIRE(replacement_result->state_changed);
    REQUIRE(replacement_result->rule_signals.size() == 1);
    HubRuleDecisionIntent replacement_intent;
    replacement_intent.decision = replacement_result->rule_signals.front();
    replacement_intent.decided_at = *replacement_message.occurred_at;
    replacement_intent.source_event_key = replacement_result->key.str();
    replacement_intent.origin_home_id = authority.home_id;
    replacement_intent.origin_hub_device_id = authority.hub_device_id;
    replacement_intent.origin_ownership_epoch = authority.ownership_epoch;
    require_pending_intents(*runtime_state, expected_intents);
    std::vector<HubRuleDecisionIntent> with_replacement = expected_intents;
    with_replacement.push_back(replacement_intent);
    require_pending_intents(*runtime_state, with_replacement);

    report.generation = 3;
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        auto& node = report.nodes[slot];
        node.report_generation = 3;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch = 7;
        wire.generation = 3;
        wire.current_origin_session = node.current_origin_session;
        wire.durable_admission_highwater = node.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        Key32 report_key{};
        REQUIRE(gs::transport::derive_retirement_report_key(crypto,
                                                            owner_digests[slot], report_key));
        REQUIRE(gs::transport::fragment_retirement_report(crypto, report_key,
                                                          wire, fragments));
        node.report_hmac = fragments.report_hmac;
    }
    replacement_report.report_generation = 3;
    replacement_report.durable_admission_highwater = 1;
    replacement_wire.generation = 3;
    replacement_wire.durable_admission_highwater = 1;
    REQUIRE(gs::transport::fragment_retirement_report(crypto, replacement_report_key,
                                                      replacement_wire, replacement_fragments));
    replacement_report.report_hmac = replacement_fragments.report_hmac;
    select_report();
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));
    BodyCompactionStats replacement_body_stats;
    REQUIRE(runtime->compact_semantic_input_bodies(*outbox, authority,
                                                    replacement_body_stats) ==
            ReclaimResult::Reclaimed);
    REQUIRE(replacement_body_stats.retired_records == 1);
    IdentityCompactionPlan replacement_plan;
    REQUIRE(runtime->plan_identity_compaction(retain, nullptr, replacement_plan));
    REQUIRE(replacement_plan.authority_context_count == 64);
    REQUIRE(replacement_plan.retained_records >= 81);

    const auto registry_stats = [&]() {
        nvs_stats_t stats{};
        REQUIRE(nvs_get_stats(nullptr, &stats) == ESP_OK);
        return stats;
    }();
    nvs_stats_t owner_stats{};
    REQUIRE(nvs_get_stats("gs_state", &owner_stats) == ESP_OK);
    print_partition_stats("integrated_gic4_registry", registry_stats);
    print_partition_stats("integrated_gic4_owner_state", owner_stats);

    report.generation = 4;
    for (std::size_t slot = 0; slot < sessions.size(); ++slot) {
        auto& node = report.nodes[slot];
        node.report_generation = 4;
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch = 7;
        wire.generation = 4;
        wire.current_origin_session = node.current_origin_session;
        wire.durable_admission_highwater = node.durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        Key32 report_key{};
        REQUIRE(gs::transport::derive_retirement_report_key(crypto,
                                                            owner_digests[slot], report_key));
        REQUIRE(gs::transport::fragment_retirement_report(crypto, report_key,
                                                          wire, fragments));
        node.report_hmac = fragments.report_hmac;
    }
    replacement_report.report_generation = 4;
    replacement_wire.generation = 4;
    REQUIRE(gs::transport::fragment_retirement_report(crypto, replacement_report_key,
                                                      replacement_wire, replacement_fragments));
    replacement_report.report_hmac = replacement_fragments.report_hmac;
    select_report();
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));

    runtime.reset();
    backend.reset();
    runtime_state.reset();
    outbox.reset();
    registry_repository.reset();
    registry_blob.reset();
    reports.reset();
    selected_owner.reset();
    owner_blob.reset();
    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
    disk.remount();
    REQUIRE(nvs_flash_init() == ESP_OK);
    owner_blob = std::make_unique<gs::hub::target::NvsDurableBlobStore>();
    REQUIRE(owner_blob->initialize());
    selected_owner = std::make_unique<DurableStore>(*owner_blob, crypto, outbox_key, 7);
    reports = std::make_unique<RetirementSnapshotRepository>(
        *owner_blob, crypto, outbox_key, 7);
    registry_blob = std::make_unique<gs::security::NvsRegistryBlobStore>();
    registry_repository = std::make_unique<HubRegistryRepository>(
        crypto, *registry_blob, wrapping_key, authority.home_id,
        authority.hub_device_id, hub_public_key, 10, 16);
    replacement_registry = registry_repository->load();
    REQUIRE(replacement_registry.status == HubRegistryLoadStatus::Ready);
    REQUIRE(replacement_registry.generation == 82);
    REQUIRE(replacement_registry.state.has_value());
    NodeRegistry final_registry(authority.home_id, authority.hub_device_id, 10, 16);
    REQUIRE(final_registry.restore(replacement_registry.state->registry));
    REQUIRE(final_registry.is_revoked(physical_ids[0]));
    REQUIRE(final_registry.rejoin(physical_ids[0], radio_macs[0],
                                  sessions[0] + 1) == RegistryResult::RevokedDevice);
    REQUIRE(final_registry.find(replacement.device_id).has_value());
    REQUIRE(selected_owner->recover(owner_recovery));
    REQUIRE(owner_recovery.checkpoint.report_snapshot.has_value());
    REQUIRE(owner_recovery.checkpoint.report_snapshot->bank == report_reference.bank);
    REQUIRE(owner_recovery.checkpoint.report_snapshot->generation == report_reference.generation);
    REQUIRE(owner_recovery.checkpoint.report_snapshot->digest == report_reference.digest);
    REQUIRE(reports->load(report_reference, recovered_report));
    REQUIRE(recovered_report.generation == report.generation);

    budget = std::make_unique<LifecycleCapacity>();
    outbox = std::make_unique<DurableEventOutbox>(disk, crypto, outbox_key, limits);
    runtime_state = std::make_unique<RuntimeStateStore>(disk, crypto, outbox_key, true);
    outbox->bind_lifecycle_capacity(*budget);
    runtime_state->bind_lifecycle_capacity(*budget);
    REQUIRE(outbox->recover() == OutboxRecovery::Ready);
    backend = std::make_unique<OutboxJournalBackend>(*outbox);
    runtime = std::make_unique<HubRuntime>(32, *backend);
    runtime->bind_runtime_state(*runtime_state);
    REQUIRE(runtime_state->recover(outbox->record_count()));
    REQUIRE(outbox->publish_replay_fence(7, report_reference, outbox->record_count()));
    REQUIRE(runtime->bind_replay_fence(report, 7, report_reference, *outbox));
    REQUIRE(runtime->restore_from_journal());
    require_pending_intents(*runtime_state, expected_intents);
    bool replacement_found = false;
    bool replacement_exact = false;
    bool replacement_completed = false;
    SemanticInputProof replacement_proof;
    REQUIRE(runtime_state->semantic_input_proof(replacement_intent.source_event_key,
                                                 replacement_proof));
    REQUIRE(replacement_proof.owner.enrollment_slot == replacement_owner->enrollment_slot);
    REQUIRE(replacement_proof.owner.enrollment_generation ==
            replacement_owner->enrollment_generation);
    REQUIRE(replacement_proof.owner.binding_digest == replacement_digest);
    REQUIRE(runtime_state->match_rule_intent(replacement_intent, replacement_found,
        replacement_exact, replacement_completed));
    REQUIRE(replacement_found);
    REQUIRE(replacement_exact);
    REQUIRE_FALSE(replacement_completed);
    REQUIRE(outbox->backend_completed_count() == 0);
    std::cout << "WP1_NVS_GIC4_SESSION_CHURN sources=6 sessions=80 inputs=161"
              << " contexts=" << static_cast<unsigned>(identity_plan.authority_context_count)
              << " retained_results=81 fallback=16 registry_generation=82"
              << " report_generation=" << report.generation
              << " registry_used_entries=" << registry_stats.used_entries
              << " owner_used_entries=" << owner_stats.used_entries
              << " retired_bodies=" << (body_stats.retired_records + replacement_body_stats.retired_records)
              << " restart=PASS\n";

    if (final_registry_state.state)
        registry_repository->clear_keys(*final_registry_state.state);
    if (selected_registry.state)
        registry_repository->clear_keys(*selected_registry.state);
    if (replacement_registry.state)
        registry_repository->clear_keys(*replacement_registry.state);
    registry_repository->clear_keys(registry_state);
    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
}

TEST_CASE("256 KiB S3 NVS selected-root cuts recover the exact authority",
          "[gs148][nvs][recovery]") {
    using namespace gs::hub::durable;
    for (const auto& cut : std::array<std::pair<const char*, std::uint64_t>, 2>{
             std::pair<const char*, std::uint64_t>{"cp1", 1}, {"sel0", 2}}) {
        REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);
        OpenSslCommissioningCrypto crypto;
        Key32 key{};
        key.fill(0x39);
        ReportSnapshotReference initial_reference;
        ReportSnapshotReference successor_reference;
        {
            gs::hub::target::NvsDurableBlobStore nvs;
            REQUIRE(nvs.initialize());
            NvsCutStore cut_store(nvs, cut.first);
            DurableStore selected(cut_store, crypto, key, 7);
            RetirementSnapshotRepository reports(cut_store, crypto, key, 7);

            const auto initial_report = full_snapshot(1);
            REQUIRE(reports.prepare_bank(initial_report, 0, initial_reference));
            Checkpoint initial;
            initial.storage_epoch = 7;
            initial.generation = 1;
            initial.reducer_state = {0x31};
            initial.report_snapshot = initial_reference;
            REQUIRE(selected.checkpoint(initial));

            RecoveryState current;
            REQUIRE(selected.recover(current));
            REQUIRE(current.checkpoint_generation == 1);
            const auto successor_report = full_snapshot(2);
            REQUIRE(reports.prepare_bank(successor_report,
                                         current.recovery_report_bank_mask,
                                         successor_reference));
            Checkpoint successor;
            successor.storage_epoch = 7;
            successor.generation = 2;
            successor.reducer_state = {0x32};
            successor.report_snapshot = successor_reference;
            try {
                static_cast<void>(selected.checkpoint(successor));
            } catch (const SimulatedNvsPowerCut&) {
            }
            REQUIRE(cut_store.cut());
        }

        REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
        {
            gs::hub::target::NvsDurableBlobStore reinitialized;
            REQUIRE(reinitialized.initialize());
            DurableStore selected(reinitialized, crypto, key, 7);
            RetirementSnapshotRepository reports(reinitialized, crypto, key, 7);
            RecoveryState recovered;
            REQUIRE(selected.recover(recovered));
            REQUIRE(recovered.checkpoint_generation == cut.second);
            REQUIRE(recovered.checkpoint.reducer_state ==
                    Bytes{static_cast<std::uint8_t>(0x30U + cut.second)});
            REQUIRE(recovered.checkpoint.report_snapshot.has_value());
            RetirementSnapshot selected_report;
            REQUIRE(reports.load(*recovered.checkpoint.report_snapshot, selected_report));
            REQUIRE(selected_report.generation == cut.second);
            const auto& expected_reference = cut.second == 1
                ? initial_reference : successor_reference;
            REQUIRE(recovered.checkpoint.report_snapshot->bank == expected_reference.bank);
            REQUIRE(recovered.checkpoint.report_snapshot->generation == expected_reference.generation);
            REQUIRE(recovered.checkpoint.report_snapshot->digest == expected_reference.digest);
        }
        REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
        std::cout << "NVS_SELECTED_ROOT_CUT key=" << cut.first
                  << " selected_generation=" << cut.second << '\n';
    }
}

TEST_CASE("S3 NVS report roots and LittleFS replay witness recover together",
          "[gs148][nvs][littlefs][recovery]") {
    using namespace gs::hub::durable;
    using gs::hub::storage::DurableEventOutbox;
    using gs::hub::storage::OutboxRecovery;
    using gs::host::storage::LittleFsMemoryStore;
    using LittleFsCut = LittleFsMemoryStore::Cut;
    constexpr std::size_t littlefs_bytes = 4U * 1024U * 1024U;
    for (const auto cut : {LittleFsCut::BeforeRename, LittleFsCut::AfterRename}) {
        REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);
        OpenSslCommissioningCrypto crypto;
        Key32 key{};
        key.fill(0x4c);
        Bytes littlefs_image;
        RetirementSnapshotReference first_reference;
        RetirementSnapshotReference second_reference;
        {
            gs::hub::target::NvsDurableBlobStore nvs;
            REQUIRE(nvs.initialize());
            DurableStore selected(nvs, crypto, key, 7);
            RetirementSnapshotRepository reports(nvs, crypto, key, 7);
            const auto first_report = full_snapshot(1);
            REQUIRE(reports.prepare_bank(first_report, 0, first_reference));
            Checkpoint first;
            first.storage_epoch = 7;
            first.generation = 1;
            first.reducer_state = {0x41};
            first.report_snapshot = first_reference;
            REQUIRE(selected.checkpoint(first));

            LittleFsMemoryStore disk(littlefs_bytes);
            DurableEventOutbox outbox(disk, crypto, key);
            REQUIRE(outbox.recover() == OutboxRecovery::Empty);
            REQUIRE(outbox.publish_replay_fence(7, first_reference, 0));
            RecoveryState current;
            REQUIRE(selected.recover(current));
            std::uint8_t protected_banks = 0;
            REQUIRE(outbox.retirement_report_bank_mask(current, protected_banks));
            REQUIRE(protected_banks == (1U << first_reference.bank));

            const auto second_report = full_snapshot(2);
            REQUIRE(reports.prepare_bank(second_report,
                                         current.recovery_report_bank_mask,
                                         second_reference));
            Checkpoint second;
            second.storage_epoch = 7;
            second.generation = 2;
            second.reducer_state = {0x42};
            second.report_snapshot = second_reference;
            REQUIRE(selected.checkpoint(second));
            RecoveryState advanced;
            REQUIRE(selected.recover(advanced));
            REQUIRE(advanced.checkpoint_generation == 2);
            REQUIRE(outbox.retirement_report_bank_mask(advanced, protected_banks));
            REQUIRE(protected_banks == 3);

            disk.publication_cut("lifecycle.root", cut);
            REQUIRE(!outbox.publish_replay_fence(7, second_reference, 0));
            REQUIRE(disk.halted());
            littlefs_image = disk.image();
        }
        REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
        {
            gs::hub::target::NvsDurableBlobStore reinitialized_nvs;
            REQUIRE(reinitialized_nvs.initialize());
            DurableStore selected(reinitialized_nvs, crypto, key, 7);
            RetirementSnapshotRepository reports(reinitialized_nvs, crypto, key, 7);
            LittleFsMemoryStore remounted(littlefs_image);
            DurableEventOutbox outbox(remounted, crypto, key);
            REQUIRE(outbox.recover() == OutboxRecovery::Empty);
            RecoveryState recovered;
            REQUIRE(selected.recover(recovered));
            REQUIRE(recovered.checkpoint_generation == 2);
            REQUIRE(recovered.checkpoint.report_snapshot.has_value());
            RetirementSnapshot selected_report;
            REQUIRE(reports.load(*recovered.checkpoint.report_snapshot, selected_report));
            REQUIRE(selected_report.generation == 2);
            std::uint32_t witness_epoch = 0;
            RetirementSnapshotReference witness;
            REQUIRE(outbox.recovery_replay_fence(witness_epoch, witness));
            REQUIRE(witness_epoch == 7);
            const auto expected_witness = cut == LittleFsCut::BeforeRename
                ? first_reference : second_reference;
            REQUIRE(witness.bank == expected_witness.bank);
            REQUIRE(witness.generation == expected_witness.generation);
            REQUIRE(witness.digest == expected_witness.digest);
            std::uint8_t protected_banks = 0;
            REQUIRE(outbox.retirement_report_bank_mask(recovered, protected_banks));
            REQUIRE(protected_banks == 3);
            std::uint64_t total = 0;
            std::uint64_t used = 0;
            REQUIRE(remounted.filesystem_usage(total, used));
            REQUIRE(total == littlefs_bytes);
            REQUIRE(used > 0);
            std::cout << "NVS_LITTLEFS_ROOT_CUT mode="
                      << (cut == LittleFsCut::BeforeRename ? "before" : "after")
                      << " selected_generation=2 protected_report_banks="
                      << static_cast<unsigned>(protected_banks)
                      << " littlefs_used=" << used << '\n';
        }
        REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
    }
}

TEST_CASE("HubRuntime recovers semantic results across actual LittleFS and S3 NVS roots",
          "[gs148][nvs][littlefs][runtime]") {
    using namespace gs::hub;
    using namespace gs::hub::durable;
    using namespace gs::hub::storage;
    using gs::host::storage::LittleFsMemoryStore;
    REQUIRE(nvs_flash_erase_partition("gs_state") == ESP_OK);
    OpenSslCommissioningCrypto crypto;
    Key32 key{};
    key.fill(0x4d);
    Key32 owner{};
    owner.fill(0x6e);
    LittleFsMemoryStore disk(4U * 1024U * 1024U);
    RetirementSnapshotReference selected_reference;
    const CloudAuthorityBinding authority{"Home-A", "Hub-A", 7};
    OutboxLimits limits;
    limits.segment_bytes = 128U * 1024U;
    limits.segment_count = 16;
    limits.completion_escrow_enabled = true;
    limits.body_retirement_enabled = true;
    limits.semantic_retirement_enabled = true;
    limits.protected_completion_bytes = 51200;
    limits.filesystem_workspace_bytes = 768U * 1024U;
    auto report = full_snapshot(1);
    report.occupancy_mask = 1;
    report.nodes[0].binding_digest = owner;
    report.nodes[0].enrollment_generation = 9;
    report.nodes[0].current_origin_session = 42;
    report.nodes[0].durable_admission_highwater = 100;
    report.nodes[0].pending_count = 0;
    const auto authenticate_report = [&]() {
        gs::transport::NodeRetirementReportV1 wire;
        wire.epoch = 7;
        wire.generation = report.nodes[0].report_generation;
        wire.current_origin_session = 42;
        wire.durable_admission_highwater = report.nodes[0].durable_admission_highwater;
        gs::transport::RetirementFragmentSet fragments;
        Key32 report_key{};
        REQUIRE(gs::transport::derive_retirement_report_key(crypto, owner, report_key));
        REQUIRE(gs::transport::fragment_retirement_report(crypto, report_key, wire, fragments));
        report.nodes[0].report_hmac = fragments.report_hmac;
    };
    authenticate_report();
    std::size_t accepted_results = 0;
    {
        gs::hub::target::NvsDurableBlobStore nvs;
        REQUIRE(nvs.initialize());
        DurableStore selected(nvs, crypto, key, 7);
        RetirementSnapshotRepository reports(nvs, crypto, key, 7);
        REQUIRE(reports.prepare_bank(report, 0, selected_reference));
        Checkpoint checkpoint;
        checkpoint.storage_epoch = 7;
        checkpoint.generation = 1;
        checkpoint.report_snapshot = selected_reference;
        REQUIRE(selected.checkpoint(checkpoint));

        LifecycleCapacity capacity;
        DurableEventOutbox outbox(disk, crypto, key, limits);
        RuntimeStateStore state(disk, crypto, key, true);
        outbox.bind_lifecycle_capacity(capacity);
        state.bind_lifecycle_capacity(capacity);
        REQUIRE(outbox.recover() == OutboxRecovery::Empty);
        OutboxJournalBackend backend(outbox);
        HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        REQUIRE(runtime.restore_from_journal());
        REQUIRE(runtime.enable_rule_intent_stream({4U * 1024U * 1024U, 512U * 1024U}, true));
        REQUIRE(outbox.publish_replay_fence(7, selected_reference, 0));
        REQUIRE(runtime.bind_replay_fence(report, 7, selected_reference, outbox));
        runtime.authorize_node("room1", 42, true);
        gs::ActivityRuleConfig rules;
        rules.quiet_hours_enabled = true;
        rules.quiet_start_minute = 0;
        rules.quiet_end_minute = 1439;
        rules.post_door_inactivity_enabled = false;
        runtime.configure_activity_rules(rules);
        for (std::uint64_t ordinal = 1; ordinal <= 12; ++ordinal) {
            gs::NodeMessage message;
            message.node_id = "room1";
            message.session_id = 42;
            message.sequence_number = 100 + ordinal;
            message.sensor_type = gs::SensorType::Reed;
            message.event_type = ordinal % 2 ? gs::EventKind::DoorOpen : gs::EventKind::DoorClosed;
            message.location = "front door";
            const auto occurred_at = static_cast<gs::EpochSeconds>(1800000000 + ordinal * 60);
            message.occurred_at = occurred_at;
            message.monotonic_ms = static_cast<gs::Milliseconds>(occurred_at) * 1000U;
            message.time_uncertainty_ms = 250;
            message.battery_mv = 2970;
            message.rssi_dbm = -47;
            REQUIRE(runtime.authenticated_radio_message_callback(
                message, "room1", "physical-room1", 42, occurred_at,
                static_cast<std::uint64_t>(message.monotonic_ms), 0, 9, owner));
            const auto result = runtime.run_state_once(600, &authority);
            REQUIRE(result.has_value());
            if (result->ack != gs::AckClass::Durable)
                std::cerr << "NVS_RUNTIME_ADMISSION ordinal=" << ordinal
                          << " stage=" << static_cast<unsigned>(result->refusal_stage)
                          << " selection=" << static_cast<unsigned>(result->intent_selection_failure)
                          << " intent=" << static_cast<unsigned>(result->intent_admission_failure)
                          << " state_changed=" << result->state_changed
                          << " prior_results=" << accepted_results
                          << " door_rows=" << runtime.activity_state().door_episodes.size()
                          << " door_open=" << (runtime.activity_state().door_episodes.empty()
                              ? -1 : static_cast<int>(runtime.activity_state().door_episodes[0].open))
                          << " door_source=" << (runtime.activity_state().door_episodes.empty()
                              ? std::string{} : runtime.activity_state().door_episodes[0].source_id)
                          << '\n';
            REQUIRE(result->ack == gs::AckClass::Durable);
            accepted_results += result->rule_signals.size();
            if (ordinal % 2 == 0) {
                ++report.generation;
                report.nodes[0].report_generation = static_cast<std::uint32_t>(report.generation);
                report.nodes[0].durable_admission_highwater = 100 + ordinal;
                authenticate_report();
                RecoveryState prior;
                REQUIRE(selected.recover(prior));
                REQUIRE(reports.prepare_bank(report, prior.recovery_report_bank_mask,
                                             selected_reference));
                checkpoint.generation = report.generation;
                checkpoint.report_snapshot = selected_reference;
                REQUIRE(selected.checkpoint(checkpoint));
                REQUIRE(outbox.publish_replay_fence(7, selected_reference,
                                                    outbox.record_count()));
                REQUIRE(runtime.bind_replay_fence(report, 7, selected_reference, outbox));
                BodyCompactionStats retired;
                const auto reclaimed = runtime.compact_semantic_input_bodies(
                    outbox, authority, retired);
                REQUIRE((reclaimed == ReclaimResult::Reclaimed ||
                         reclaimed == ReclaimResult::NoRecords));
            }
        }
        REQUIRE(accepted_results > 0);
        REQUIRE(outbox.record_count() == 12);
    }
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
    disk.remount();
    {
        gs::hub::target::NvsDurableBlobStore nvs;
        REQUIRE(nvs.initialize());
        DurableStore selected(nvs, crypto, key, 7);
        RetirementSnapshotRepository reports(nvs, crypto, key, 7);
        RecoveryState recovered;
        REQUIRE(selected.recover(recovered));
        REQUIRE(recovered.checkpoint_generation == 7);
        REQUIRE(recovered.checkpoint.report_snapshot.has_value());
        RetirementSnapshot selected_report;
        REQUIRE(reports.load(*recovered.checkpoint.report_snapshot, selected_report));
        REQUIRE(selected_report.nodes[0].durable_admission_highwater == 112);
        LifecycleCapacity capacity;
        DurableEventOutbox outbox(disk, crypto, key, limits);
        RuntimeStateStore state(disk, crypto, key, true);
        outbox.bind_lifecycle_capacity(capacity);
        state.bind_lifecycle_capacity(capacity);
        REQUIRE(outbox.recover() == OutboxRecovery::Ready);
        REQUIRE(state.recover(outbox.record_count()));
        OutboxJournalBackend backend(outbox);
        HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        REQUIRE(runtime.bind_replay_fence(selected_report, 7,
                  *recovered.checkpoint.report_snapshot, outbox));
        REQUIRE(runtime.restore_from_journal());
        REQUIRE(runtime.pending_hub_rule_decisions(100).size() == accepted_results);
        REQUIRE(outbox.record_count() == 12);
        std::cout << "NVS_LITTLEFS_HUB_RUNTIME inputs=12 pending_results="
                  << accepted_results << " selected_report_generation=7 PASS\n";
    }
    REQUIRE(nvs_flash_deinit_partition("gs_state") == ESP_OK);
}

TEST_CASE("C3 journal recovers exact inventory with actual NVS selected root",
          "[gs147][nvs][journal]") {
    REQUIRE(nvs_flash_erase()==ESP_OK);
    REQUIRE(nvs_flash_init()==ESP_OK);
    const auto* partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_ANY,"gs_node_journal");
    REQUIRE(partition!=nullptr);
    REQUIRE(partition->size==384U*1024U);
    REQUIRE(esp_partition_erase_range(partition,0,partition->size)==ESP_OK);
    gs::node::target::NodeJournalPartition banks;
    REQUIRE(banks.mount());
    OpenSslCommissioningCrypto crypto;
    gs::security::Key32 key{}; key.fill(0x39);
    // Exercise interruption at the existing root publication boundary while
    // retaining the actual ESP-IDF NVS implementation underneath.
    class PublicationCuts final : public gs::security::SecurityBlobStore {
    public:
        gs::security::NvsBoundedSecurityBlobStore nvs{"gs_node","journal_root",256};
        bool fail_before_write{false};
        bool lose_write_response{false};
        bool read(Bytes& blob, bool& found) override { return nvs.read(blob,found); }
        bool write(const Bytes& blob) override {
            if (fail_before_write) { fail_before_write=false; return false; }
            const bool committed=nvs.write(blob);
            if (lose_write_response) { lose_write_response=false; return false; }
            return committed;
        }
    } roots;
    const auto input=[](std::uint64_t sequence) {
        gs::DomainEvent event;
        event.key={"node",7,sequence}; event.kind=gs::EventKind::Motion;
        event.location="hall"; event.monotonic_ms=sequence*1000;
        event.occurred_at=1800000000+sequence;
        return event;
    };
    {
        gs::node::NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        REQUIRE(journal.initialize_empty());
        Bytes prior,selected; bool found=false;
        REQUIRE(roots.read(prior,found)); REQUIRE(found);
        roots.fail_before_write=true;
        REQUIRE_FALSE(journal.append(input(1)));
        REQUIRE(roots.read(selected,found)); REQUIRE(found);
        REQUIRE(selected==prior);
        REQUIRE(nvs_flash_deinit()==ESP_OK);
        REQUIRE(nvs_flash_init()==ESP_OK);
        REQUIRE(journal.recover());
        REQUIRE(journal.size()==0);
        REQUIRE(journal.append(input(1)));
        roots.lose_write_response=true;
        REQUIRE(journal.append(input(2)));
        REQUIRE(journal.size()==2);
        REQUIRE(journal.recover());
        REQUIRE(journal.size()==2);
        for (std::uint64_t sequence=3;sequence<=40;++sequence)
            REQUIRE(journal.append(input(sequence)));
        for (std::uint64_t sequence=1;sequence<=20;++sequence)
            REQUIRE(journal.retire(input(sequence).key,gs::AckClass::Durable));
        REQUIRE(journal.size()==20);
    }
    REQUIRE(nvs_flash_deinit()==ESP_OK);
    REQUIRE(nvs_flash_init()==ESP_OK);
    {
        gs::node::NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node");
        REQUIRE(journal.recover());
        REQUIRE(journal.size()==20);
        for (std::size_t index=0;index<20;++index) {
            gs::DomainEvent recovered;
            REQUIRE(journal.read_at(index,recovered));
            const auto expected=input(index+21);
            REQUIRE(recovered.key.source_id==expected.key.source_id);
            REQUIRE(recovered.key.session_id==expected.key.session_id);
            REQUIRE(recovered.key.sequence==expected.key.sequence);
            REQUIRE(recovered.key.physical_device_id==expected.key.physical_device_id);
            REQUIRE(recovered.occurred_at==expected.occurred_at);
        }
        REQUIRE(journal.compact());
        REQUIRE_FALSE(journal.append(input(1)));
        for (std::uint64_t sequence=41;sequence<=80;++sequence)
            REQUIRE(journal.append(input(sequence)));
    }
    REQUIRE(nvs_flash_deinit()==ESP_OK);
    REQUIRE(nvs_flash_init()==ESP_OK);
    gs::node::NodeFlashJournal recovered(crypto,banks,roots,key,"home","hub","node");
    REQUIRE(recovered.recover());
    REQUIRE(recovered.size()==60);
    Bytes before,after; bool found=false;
    REQUIRE(roots.read(before,found)); REQUIRE(found);
    gs::node::NodeFlashJournal wrong_owner(crypto,banks,roots,key,"other","hub","node");
    REQUIRE_FALSE(wrong_owner.recover());
    REQUIRE(roots.read(after,found)); REQUIRE(before==after);
    std::cout<<"WP2_NVS_JOURNAL inventory=60 first_retired=20 nvs_restarts=2"
             <<" partition_bytes="<<partition->size
             <<" selected_bytes="<<recovered.selected_bytes()<<"\n";
    REQUIRE(nvs_flash_deinit()==ESP_OK);
}

TEST_CASE("WP2 v7 checkpoint cadence measures Linux NVS operations with immutable visit policy",
          "[gs147][nvs][checkpoint-cost]") {
    REQUIRE(nvs_flash_erase() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);
    OpenSslCommissioningCrypto crypto;
    Key32 key{}; key.fill(0x47);
    gs::security::NvsBoundedSecurityBlobStore store("wp2_cp_cost", "snapshot", 8192);
    gs::node::NodeRecoveryRepository repo(crypto, store, key, "home", "hub", "cost",
        gs::node::NodeRecoveryFormat::IndependentInventoryActivityBindingV7);
    gs::node::NodeRuntime runtime("cost", 1, 32, 16,
        gs::node::NodeInventoryMode::IndependentTxWindowCandidate);
    const gs::ActivityPolicyBinding policy{12, 60};
    const auto first = runtime.record(gs::EventKind::Motion, "hall", 0, 0, 0, 0,
        false, gs::SensorType::Pir, 0, std::nullopt, true,
        gs::ActivityEpisodeBinding{0, 0, policy});
    REQUIRE(first.has_value());
    gs::activity::ActivityEpisode::Checkpoint cp;
    cp.room = "hall"; cp.started_ms = cp.last_ms = 0;
    cp.source_generation = 1;
    cp.first_motion_sequence = first->sequence;
    cp.policy = policy;
    runtime.set_activity_episode_checkpoint(cp);
    REQUIRE(repo.save(runtime.recovery_snapshot()));
    gs::node::ActivityCheckpointSchedule schedule(1000); // TEST_ONLY
    schedule.committed(cp);
    esp_partition_clear_stats();
    unsigned commits = 0;
    for (gs::Milliseconds at = 100; at <= 10000; at += 100) {
        if (!cp.repeats) cp.first_repeat_ms = at;
        ++cp.repeats; cp.last_ms = at;
        schedule.observe(cp, at);
        if (schedule.due(at)) {
            runtime.set_activity_episode_checkpoint(cp);
            REQUIRE(repo.save(runtime.recovery_snapshot()));
            schedule.committed(cp); ++commits;
        }
    }
    REQUIRE(commits == 9);
    const auto reads = esp_partition_get_read_ops();
    const auto programs = esp_partition_get_write_ops();
    const auto erases = esp_partition_get_erase_ops();
    const auto written = esp_partition_get_write_bytes();
    REQUIRE(programs > 0);
    std::cout << "WP2_NVS_CHECKPOINT TEST_ONLY commits=" << commits
              << " reads=" << reads << " programs=" << programs << " erases=" << erases
              << " programmed_bytes=" << written
              << " emulated_time_estimate_ms=" << esp_partition_get_total_time()
              << " physical_energy_endurance=NOT_MEASURED\n";
    const auto selected = repo.load();
    REQUIRE(selected.state.has_value());
    REQUIRE(selected.format_version == 7);
    REQUIRE(selected.state->activity_episode->repeats == 99);
    REQUIRE(selected.state->activity_episode->source_generation == 1);
    REQUIRE(selected.state->activity_episode->first_motion_sequence == first->sequence);
    REQUIRE((selected.state->activity_episode->policy &&
            selected.state->activity_episode->policy->version == 12 &&
            selected.state->activity_episode->policy->night_visit_merge_seconds == 60));
    REQUIRE(selected.state->retained[0].key.str() == first->str());
    REQUIRE((selected.state->retained[0].activity_episode &&
            selected.state->retained[0].activity_episode->source_generation == 1 &&
            selected.state->retained[0].activity_episode->first_motion_sequence ==
                first->sequence &&
            selected.state->retained[0].activity_episode->policy &&
            selected.state->retained[0].activity_episode->policy->version == 12 &&
            selected.state->retained[0].activity_episode->policy->
                night_visit_merge_seconds == 60));
    const auto before_retry = esp_partition_get_write_ops();
    REQUIRE(repo.save(*selected.state));
    REQUIRE(esp_partition_get_write_ops() == before_retry);
    REQUIRE(nvs_flash_deinit() == ESP_OK);
    REQUIRE(nvs_flash_init() == ESP_OK);
    const auto after_nvs_restart = repo.load();
    REQUIRE((after_nvs_restart.state && after_nvs_restart.format_version == 7 &&
            after_nvs_restart.state->activity_episode->last_ms == 9900 &&
            after_nvs_restart.state->activity_episode->policy &&
            after_nvs_restart.state->activity_episode->policy->version == 12 &&
            after_nvs_restart.state->retained[0].activity_episode &&
            after_nvs_restart.state->retained[0].activity_episode->policy &&
            after_nvs_restart.state->retained[0].activity_episode->policy->
                night_visit_merge_seconds == 60));
    REQUIRE(nvs_flash_deinit() == ESP_OK);
}

TEST_CASE("WP2 journal activity root sustained NVS cost and verified-write reuse",
          "[gs147][nvs][journal-checkpoint-cost]") {
    struct Costs { std::uint64_t reads, programs, bytes, erases; } costs[2]{};
    for (unsigned optimized=0;optimized<2;++optimized) {
        REQUIRE(nvs_flash_erase()==ESP_OK);REQUIRE(nvs_flash_init()==ESP_OK);
        const auto* partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
            ESP_PARTITION_SUBTYPE_ANY,"gs_node_journal");
        REQUIRE(partition!=nullptr);REQUIRE(partition->size==384U*1024U);
        REQUIRE(esp_partition_erase_range(partition,0,partition->size)==ESP_OK);
        gs::node::target::NodeJournalPartition banks;REQUIRE(banks.mount());
        OpenSslCommissioningCrypto crypto;Key32 key{};key.fill(0x47);
        class ProfileStore final : public gs::security::SecurityBlobStore {
        public:
            gs::security::NvsBoundedSecurityBlobStore nvs{"gs_node","journal_root",1180};
            bool verified;
            explicit ProfileStore(bool selected):verified(selected) {}
            bool read(Bytes& out,bool& found) override {return nvs.read(out,found);}
            bool write(const Bytes& value) override {return nvs.write(value);}
            bool verifies_committed_bytes() const override {return verified;}
        } roots(optimized!=0);
        gs::node::NodeFlashJournal journal(crypto,banks,roots,key,"home","hub","node",1024,true);
        REQUIRE(journal.initialize_empty());
        gs::DomainEvent first;
        first.key={"node",1,1};first.kind=gs::EventKind::Motion;
        first.location=std::string(24,'r');
        first.activity_episode=gs::ActivityEpisodeBinding{1,1,gs::ActivityPolicyBinding{12,60}};
        REQUIRE(journal.append(first));
        gs::node::NodeRuntimeRecoveryState metadata;
        metadata.node_id="node";metadata.prior_boot_session=1;metadata.report_generation=1;
        gs::activity::ActivityEpisode::Checkpoint cp;
        cp.room=first.location;cp.started_ms=cp.last_ms=0;
        cp.source_generation=1;cp.first_motion_sequence=1;cp.policy=first.activity_episode->policy;
        metadata.activity_episode=cp;REQUIRE(journal.save_metadata(metadata));
        esp_partition_clear_stats();
        for (unsigned checkpoint=1;checkpoint<=512;++checkpoint) {
            cp.repeats=checkpoint;cp.first_repeat_ms=1000;cp.last_ms=checkpoint*1000;
            metadata.activity_episode=cp;
            REQUIRE(journal.save_metadata(metadata));
        }
        costs[optimized]={esp_partition_get_read_ops(),esp_partition_get_write_ops(),
            esp_partition_get_write_bytes(),esp_partition_get_erase_ops()};
        Bytes selected;bool found=false;REQUIRE(roots.read(selected,found));REQUIRE(found);
        std::cout<<"WP2_NVS_JOURNAL_CHECKPOINT_COST TEST_ONLY checkpoints=512 verified_store="
                 <<optimized<<" root_bytes="<<selected.size()
                 <<" reads="<<costs[optimized].reads<<" programs="<<costs[optimized].programs
                 <<" programmed_bytes="<<costs[optimized].bytes<<" erases="<<costs[optimized].erases
                 <<" sdk_synthetic_time_ms="<<esp_partition_get_total_time()
                 <<" physical_latency_energy_endurance=NOT_MEASURED\n";
        REQUIRE(costs[optimized].erases>0);
        const auto programs_before=esp_partition_get_write_ops();
        REQUIRE(journal.save_metadata(metadata));REQUIRE(esp_partition_get_write_ops()==programs_before);
        REQUIRE(nvs_flash_deinit()==ESP_OK);REQUIRE(nvs_flash_init()==ESP_OK);
        gs::node::NodeFlashJournal reopened(crypto,banks,roots,key,"home","hub","node",1024,true);
        gs::node::NodeRuntimeRecoveryState restored;
        REQUIRE(reopened.recover());REQUIRE(reopened.load_metadata(restored));
        REQUIRE(restored.activity_episode.has_value());
        REQUIRE(restored.activity_episode->repeats==512);
        REQUIRE(restored.activity_episode->source_generation==1);
        REQUIRE(restored.activity_episode->last_ms==512000);
        REQUIRE(reopened.contains(first.key));REQUIRE(nvs_flash_deinit()==ESP_OK);
    }
    REQUIRE(costs[1].reads<costs[0].reads);
    REQUIRE(costs[1].programs==costs[0].programs);
    REQUIRE(costs[1].bytes==costs[0].bytes);
    REQUIRE(costs[1].erases==costs[0].erases);
}
