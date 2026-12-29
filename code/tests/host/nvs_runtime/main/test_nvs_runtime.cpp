#include "firmware/common/security/nvs_association_blob_store.hpp"
#include "firmware/common/transport/node_retirement_protocol.hpp"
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
                               bool expect_backpressure = false) {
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
        littlefs_bytes, "littlefs+nvs", expect_backpressure, &nvs, owner_restart);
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
