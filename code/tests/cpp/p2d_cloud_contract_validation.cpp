#include <chrono>
#include "cloud_sync/http_backend_transport.hpp"
#define GS_MIXED_BODY_EMBEDDED
#include "hub_mixed_body_compaction_validation.cpp"
#undef GS_MIXED_BODY_EMBEDDED
#include <sstream>

namespace {
std::string receipt_json(const gs::EventKey& key, bool duplicate = false) {
    // Fixture IDs are ASCII, production escapes are covered separately below.
    return "{\"event_key\":{\"physical_device_id\":\"" + key.physical_device_id +
        "\",\"logical_node_id\":\"" + key.source_id + "\",\"origin_session_id\":" +
        std::to_string(key.session_id) + ",\"event_sequence\":" + std::to_string(key.sequence) +
        "},\"status\":\"COMMITTED\",\"duplicate\":" + (duplicate ? "true}" : "false}");
}
class ScriptChannel : public gs::hub::BackendHttpChannel {
public:
    gs::hub::BackendHttpResponse response;
    std::size_t calls{0};
    std::string expected_path{"/v1/homes/home-1/events"};
    std::string last_body;
    gs::hub::BackendHttpResponse post(const std::string& path, const std::string& body) override {
        require(path == expected_path && !body.empty(), "existing endpoint request");
        last_body = body;
        ++calls; return response;
    }
};
void protocol_and_bounds() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    MemorySegments flash(4U * 1024U * 1024U); auto key = storage_key();
    DurableEventOutbox outbox(flash, crypto, key);
    require(outbox.recover() == OutboxRecovery::Empty, "contract empty");
    OutboxJournalBackend backend(outbox); gs::hub::HubJournal journal;
    require(journal.attach_backend(backend), "attach segmented journal");
    for (unsigned i = 1; i <= 200; ++i) {
        gs::DomainEvent e; e.key = {"room1", 42, i, "device-room1"};
        e.kind = gs::EventKind::Motion; e.occurred_at = i; e.received_at = i + 1;
        require(journal.commit(e) == gs::hub::CommitResult::Stored, "no 128 lifetime limit");
    }
    gs::hub::CloudSync cloud(journal); cloud.set_connected(true, 0);
    const auto selection_start = std::chrono::steady_clock::now();
    auto batch = cloud.next_batch(0, 1000000);
    const auto selection_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - selection_start).count();
    require(batch.size() == 16 && batch.capacity() == 16, "bounded batch staging");
    const auto request = cloud.request_for("home-1", batch.front());
    require(request.has_value(), "immutable request");
    auto changed = batch.front(); ++changed.occurred_at;
    require(!cloud.request_for("home-1", changed), "reject same-key modified source");
    ScriptChannel channel; gs::hub::HttpBackendTransport transport(channel);
    channel.response = {201, true, true, receipt_json(request->event.key)};
    require(transport.submit(*request).status == gs::hub::BackendReplyStatus::Committed,
            "exact complete authenticated COMMITTED parses");
    gs::hub::NodeHealthPublication health{
        "c3-146393c5d158", "bathroom", 1, 7, 2, 5,
        gs::hub::NodeHealthContactKind::NodeHealth, "configured", 300, 910,
        1000, 1001, gs::hub::HubTimeReadiness::Trusted};
    const gs::hub::CloudAuthorityBinding binding{"home-1", "hub-1", 1};
    channel.expected_path = "/v1/homes/home-1/node-health";
    channel.response = {200, true, true,
        "{\"status\":\"ACCEPTED\",\"accepted\":true,\"physical_node_id\":\"c3-146393c5d158\",\"boot_generation\":2,\"source_revision\":5}"};
    require(transport.submit_node_health(binding, health).status ==
                gs::hub::NodeHealthReplyStatus::Accepted &&
            channel.last_body == health.json_body("home-1"),
            "current NodeHealth uses the same authenticated bounded HTTPS channel");
    channel.response.body += " ";
    require(transport.submit_node_health(binding, health).status ==
                gs::hub::NodeHealthReplyStatus::InvalidResponse,
            "malformed NodeHealth response is not accepted as a receipt");
    channel.expected_path = "/v1/homes/home-1/events";
    channel.response = {201, true, true, receipt_json(request->event.key)};
    for (int mode = 0; mode < 15; ++mode) {
        auto response = channel.response;
        if (mode == 0) response.server_authenticated = false;
        if (mode == 1) response.message_complete = false;
        if (mode == 2) response.status = 202;
        if (mode == 3) response.status = 204;
        if (mode == 4) response.body.pop_back();
        if (mode == 5) response.body += "trailing";
        if (mode == 6) response.body = std::string(1025, 'x');
        if (mode == 7) { auto wrong = request->event.key; wrong.physical_device_id = "other"; response.body = receipt_json(wrong); }
        if (mode == 8) { auto wrong = request->event.key; ++wrong.session_id; response.body = receipt_json(wrong); }
        if (mode == 9) { auto wrong = request->event.key; ++wrong.sequence; response.body = receipt_json(wrong); }
        if (mode == 10) { auto wrong = request->event.key; wrong.source_id = "other"; response.body = receipt_json(wrong); }
        if (mode == 11) response.body.insert(1, "\"status\":\"COMMITTED\",");
        if (mode == 12) response.body.replace(response.body.find("COMMITTED"), 9, "DURABLE_MODEL");
        if (mode == 13) response.body.replace(response.body.find("\"event_sequence\":1"), 18, "\"event_sequence\":1e0");
        if (mode == 14) response.body.insert(response.body.rfind('}'),
            ",\"home_id\":\"home-1\",\"generation\":8,\"receipt_signature\":\"untrusted\"");
        auto reply = gs::hub::HttpBackendTransport::decode(*request, response);
        require(reply.status != gs::hub::BackendReplyStatus::Committed && !reply.authenticated_backend,
                "invalid/unbound response never becomes receipt");
        require(cloud.handle_backend_reply(request->event.key, reply, mode) != gs::hub::BackendReceiptResult::Completed &&
                !journal.cloud_completed(request->event.key), "invalid receipt preserves pending state");
    }
    // Only positive transport evidence or an authenticated complete 5xx can
    // classify an interruption as transient. Invalid receipts remain distinct.
    using gs::hub::BackendReplyStatus;
    using gs::hub::HttpBackendTransport;
    require(HttpBackendTransport::decode(*request, {0, false, false, {}, true, true}).status ==
                BackendReplyStatus::NetworkFailure,
            "explicit temporary transport failure is classified");
    require(HttpBackendTransport::decode(*request, {0, false, false, {}, true, false}).status ==
                BackendReplyStatus::InvalidResponse,
            "ambiguous TLS open failure stays unclassified");
    require(HttpBackendTransport::decode(*request, {503, true, true, {}}).status ==
                BackendReplyStatus::TransientFailure,
            "authenticated backend outage is classified");
    for (unsigned status : {401U, 403U})
        require(HttpBackendTransport::decode(*request, {status, true, true, {}}).status ==
                    BackendReplyStatus::AuthenticationFailure,
                "authentication rejection never becomes transient");
    require(HttpBackendTransport::decode(*request, {201, true, false, {}, true, true}).status ==
                BackendReplyStatus::InvalidResponse,
            "incomplete HTTP 201 never authorizes transient acceleration");
    for (unsigned i = 1; i <= 200; ++i) {
        gs::EventKey pending("room1", 42, i, "device-room1");
        cloud.handle_backend_reply(pending, {}, 0);
        require(cloud.retry_entries() <= 64, "failing backlog has bounded retry memory");
    }
    require(journal.cloud_completed_count() == 0 && journal.size() == 200, "all failing events retained");
    const auto retry_scan_start = std::chrono::steady_clock::now();
    const auto retry_batch = cloud.next_batch(0, 16);
    const auto retry_scan_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - retry_scan_start).count();
    require(retry_batch.size() <= 16, "saturated retry cache retains bounded staging");
    std::cout << "p2d_selector_us pending=200 empty_retry_cache=" << selection_us
              << " saturated_retry_cache=" << retry_scan_us << '\n';
    for (unsigned i = 1; i <= 200; ++i) {
        gs::EventKey pending("room1", 42, i, "device-room1");
        cloud.handle_backend_reply(pending, {gs::hub::BackendReplyStatus::Conflict, pending, true, false}, 0);
        require(cloud.retry_entries() <= 64, "conflict quarantine bounded");
    }
    auto unicode = *request;
    unicode.event.key.physical_device_id = "device-\xc3\xa9";
    auto encoded = receipt_json(unicode.event.key);
    encoded.replace(encoded.find("\xc3\xa9"), 2, "\\u00e9");
    require(gs::hub::HttpBackendTransport::decode(unicode, {200, true, true, encoded}).authenticated_backend,
            "escaped UTF8 receipt identity is lossless");
    for (std::size_t length = 0; length < channel.response.body.size(); ++length)
        require(!gs::hub::HttpBackendTransport::decode(*request,
                    {201, true, true, channel.response.body.substr(0, length)}).authenticated_backend,
                "all response truncation boundaries fail closed");
    std::cout << "p2d_protocol=PASS invalid_receipt_modes=15 pending=200 batch_peak=16 retry_peak=64\n";
}
void completion_failure() {
    gs::host::security::OpenSslCommissioningCrypto crypto; const auto key = storage_key();
    for (bool torn : {false, true}) {
        MemorySegments flash(4U * 1024U * 1024U); DurableEventOutbox outbox(flash, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty, "receipt cut starts");
        OutboxJournalBackend backend(outbox); gs::hub::HubJournal journal;
        require(journal.attach_backend(backend), "receipt cut journal");
        gs::DomainEvent event; event.key = {"room1", 42, 1, "device-room1"};
        event.kind = gs::EventKind::Motion;
        require(journal.commit(event) == gs::hub::CommitResult::Stored, "receipt cut original");
        if (torn) flash.fail_completion_append_after(8); else flash.fail_next_completion_publication();
        gs::hub::CloudSync cloud(journal);
        gs::hub::BackendCommitRequest request{"home-1", event};
        auto reply = gs::hub::HttpBackendTransport::decode(request, {201, true, true, receipt_json(event.key)});
        require(cloud.handle_backend_reply(event.key, reply, 0) == gs::hub::BackendReceiptResult::StorageFault,
                "authenticated backend commit cannot conceal local persistence failure");
        DurableEventOutbox recovered(flash, crypto, key);
        require(recovered.recover() == OutboxRecovery::Ready, "interrupted completion recovers");
        OutboxJournalBackend recovered_backend(recovered); gs::hub::HubJournal rebooted;
        require(rebooted.attach_backend(recovered_backend), "reboot journal");
        gs::hub::CloudSync retry(rebooted);
        require(retry.handle_backend_reply(event.key, reply, 1) == gs::hub::BackendReceiptResult::Completed,
                "exact committed retry repairs completion");
        require(recovered.recover() == OutboxRecovery::Ready && recovered.backend_completed_count() == 1,
                "local completion survives another reboot");
    }
    std::cout << "p2d_completion_persistence_cuts=PASS modes=2\n";
}
class BridgeChannel : public gs::hub::BackendHttpChannel {
public:
    std::size_t calls{0}, rejected{0};
    gs::hub::BackendHttpResponse post(const std::string& path, const std::string& body) override {
        require(path == "/v1/homes/home-1/events", "bridge endpoint");
        ++calls; std::cout << body << std::endl;
        std::string metadata, json;
        require(static_cast<bool>(std::getline(std::cin, metadata)) &&
                static_cast<bool>(std::getline(std::cin, json)), "bridge response lines");
        gs::hub::BackendHttpResponse response;
        unsigned authenticated = 0, complete = 0;
        std::istringstream fields(metadata);
        require(static_cast<bool>(fields >> response.status >> authenticated >> complete), "bridge framing");
        response.server_authenticated = authenticated == 1;
        response.message_complete = complete == 1; response.body = std::move(json);
        if (!response.server_authenticated || !response.message_complete || response.status >= 400) ++rejected;
        return response;
    }
};
void durable_bridge() {
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key(); OutboxLimits limits;
    limits.segment_bytes = 128U * 1024U;
    PosixSegments files(4U * 1024U * 1024U); StateFiles state_files;
    DurableEventOutbox outbox(files, crypto, key, limits);
    require(outbox.recover() == OutboxRecovery::Empty, "bridge starts empty");
    RuntimeStateStore state(state_files, crypto, key);
    OutboxJournalBackend backend(outbox);
    {
        gs::hub::HubRuntime runtime(32, backend); runtime.bind_runtime_state(state);
        for (unsigned slot = 0; slot < 6; ++slot) runtime.authorize_node("room" + std::to_string(slot), 42, true);
        require(runtime.restore_from_journal(), "bridge startup");
        for (unsigned sequence = 1; sequence <= 50; ++sequence) {
            for (unsigned slot = 0; slot < 6; ++slot) {
                auto message = make_message(sequence); message.node_id = "room" + std::to_string(slot);
                message.location = "location" + std::to_string(slot);
                if (sequence % 10 == 0) { message.event_type = gs::EventKind::CallFamily; message.sensor_type = gs::SensorType::Button; }
                std::array<std::uint8_t, 32> owner{}; owner.fill(static_cast<std::uint8_t>(0x31 + slot));
                require(runtime.authenticated_radio_message_callback(message, message.node_id,
                            "device-" + message.node_id, 42, 0, sequence * 1000U + 90000U, slot, 3, owner), "bridge auth admission");
                auto processed = runtime.run_state_once(static_cast<std::uint16_t>(sequence));
                require(processed && processed->ack == gs::AckClass::Durable, "bridge durable-before-ACK");
            }
        }
        gs::hub::CloudSync offline(runtime.journal());
        require(offline.next_batch(259200000, 16).empty() && outbox.backend_completed_count() == 0,
                "offline boot creates no completion");
    }
    const auto original = capture(outbox);
    require(outbox.recover() == OutboxRecovery::Ready && capture(outbox) == original, "offline reboot preserves all original bodies");
    BridgeChannel channel; gs::hub::HttpBackendTransport transport(channel);
    gs::Milliseconds now = 0;
    const auto catchup_started = std::chrono::steady_clock::now();
    const auto offline_logical = files.bytes(false);
    std::uint64_t peak_logical = offline_logical, peak_allocated = files.bytes(true);
    for (unsigned restart = 0; restart < 3; ++restart) {
        require(outbox.recover() == OutboxRecovery::Ready, "catchup reboot");
        RuntimeStateStore recovered_state(state_files, crypto, key);
        gs::hub::HubRuntime runtime(32, backend); runtime.bind_runtime_state(recovered_state);
        require(runtime.restore_from_journal(), "catchup checkpoints");
        gs::hub::CloudSync cloud(runtime.journal()); cloud.set_connected(true, now);
        for (unsigned attempt = 0; attempt < 100 && outbox.backend_completed_count() < (restart + 1) * 100; ++attempt) {
            cloud.drive_batch(transport, "home-1", now, 4);
            now += 300001;
            peak_logical = std::max(peak_logical, files.bytes(false));
            peak_allocated = std::max(peak_allocated, files.bytes(true));
            require(cloud.retry_entries() <= 64 && capture(outbox) == original, "partial catchup preserves every body");
        }
        require(outbox.backend_completed_count() >= (restart + 1) * 100, "partial progress before restart");
    }
    require(outbox.backend_completed_count() == 300 && capture(outbox) == original, "all commits recovered without deletion");
    const auto before = files.bytes(true);
    require(outbox.recover() == OutboxRecovery::Ready && outbox.backend_completed_count() == 300, "local completion survives reboot");
    std::cout << "RESULT p2d_bridge=PASS events=300 completed=300 pending=0 requests=" << channel.calls
              << " rejected=" << channel.rejected << " logical_bytes=" << files.bytes(false)
              << " allocated_bytes=" << before << " identity_logical_bytes=" << state.identity_bytes()
              << " offline_logical_bytes=" << offline_logical
              << " peak_logical_bytes=" << peak_logical << " peak_allocated_bytes=" << peak_allocated
              << " catchup_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - catchup_started).count()
              << " configured_reserve=" << limits.protected_capacity_bytes << "\n" << std::flush;
}

class WorkerApiAuthority final : public gs::hub::CloudAuthoritySource {
public:
    bool current_binding(gs::hub::CloudAuthorityBinding& binding) override {
        binding = {"home-a", "hub-permanent-1", 1};
        return true;
    }
    bool original_event_owned(const gs::DomainEvent& item,
                              const gs::hub::CloudAuthorityBinding& binding) override {
        return binding == gs::hub::CloudAuthorityBinding{
                   "home-a", "hub-permanent-1", 1} &&
               item.key.physical_device_id == "device-room1" &&
               item.key.source_id == "room1" && item.key.session_id == 42 &&
               item.key.sequence == 1;
    }
};

class WorkerApiChannel final : public gs::hub::BackendHttpChannel {
public:
    explicit WorkerApiChannel(std::vector<std::string>& requests) : bodies(requests) {}
    std::vector<std::string>& bodies;
    gs::hub::BackendHttpResponse post(const std::string& path,
                                      const std::string& body) override {
        require(path == "/v1/homes/home-a/events", "worker API endpoint binds original Home");
        bodies.push_back(body);
        std::cout << body << std::endl;
        std::string metadata, response_body;
        require(static_cast<bool>(std::getline(std::cin, metadata)) &&
                static_cast<bool>(std::getline(std::cin, response_body)),
                "worker API response frame");
        unsigned authenticated = 0, complete = 0;
        gs::hub::BackendHttpResponse response;
        std::istringstream fields(metadata);
        require(static_cast<bool>(fields >> response.status >> authenticated >> complete),
                "worker API response metadata");
        response.server_authenticated = authenticated == 1;
        response.message_complete = complete == 1;
        response.body = std::move(response_body);
        return response;
    }
};

void worker_api_bridge() {
    using namespace gs::hub;
    gs::host::security::OpenSslCommissioningCrypto crypto;
    const auto key = storage_key();
    using namespace gs::hub::storage;
    MemorySegments flash(4U * 1024U * 1024U);
    StateFiles state_files;
    gs::DomainEvent original;
    std::vector<std::string> request_bodies;
    {
        DurableEventOutbox outbox(flash, crypto, key);
        require(outbox.recover() == OutboxRecovery::Empty,
                "worker API segmented outbox starts empty");
        OutboxJournalBackend backend(outbox);
        RuntimeStateStore state(state_files, crypto, key);
        HubRuntime runtime(32, backend);
        runtime.bind_runtime_state(state);
        runtime.authorize_node("room1", 42, true);
        require(runtime.restore_from_journal(), "worker API runtime recovers clean state");
        auto message = make_message(1);
        message.event_type = gs::EventKind::CallFamily;
        message.sensor_type = gs::SensorType::Button;
        message.occurred_at = 1800000001;
        message.location = "room1";
        std::array<std::uint8_t, 32> owner_binding{};
        owner_binding.fill(0x61);
        require(runtime.authenticated_radio_message_callback(
                    message, "room1", "device-room1", 42, 1800000901, 1000, 1, 3,
                    owner_binding),
                "worker API accepts authenticated Node ingress");
        const auto admitted = runtime.run_state_once();
        require(admitted && admitted->ack == gs::AckClass::Durable &&
                admitted->key.str() == gs::EventKey("room1", 42, 1, "device-room1").str(),
                "worker API persists the original EventKey before Durable ACK");
        const auto pending = runtime.journal().pending_cloud(1);
        require(pending.size() == 1 && pending.front().key.str() == admitted->key.str(),
                "worker API reads the exact published outbox body");
        original = pending.front();
        WorkerApiAuthority authority;
        WorkerApiChannel channel(request_bodies);
        HttpBackendTransport transport(channel);
        CloudSyncWorker worker(runtime.journal(), runtime, authority, transport);

        const auto lost = worker.run_once(true, 0, 1);
        require(lost.submitted == 1 && lost.completed == 0 &&
                !runtime.journal().cloud_completed(original.key),
                "lost API response leaves Hub event pending");
        require(worker.run_once(true, 999, 1).submitted == 0,
                "worker observes original retry deadline");
    }

    DurableEventOutbox recovered(flash, crypto, key);
    require(recovered.recover() == OutboxRecovery::Ready && recovered.record_count() == 1,
            "Hub restart recovers the durable pending event");
    OutboxJournalBackend recovered_backend(recovered);
    RuntimeStateStore recovered_state(state_files, crypto, key);
    HubRuntime restarted(32, recovered_backend);
    restarted.bind_runtime_state(recovered_state);
    restarted.authorize_node("room1", 42, true);
    require(restarted.restore_from_journal(), "Hub restart restores runtime from segmented outbox");
    const auto after_restart = restarted.journal().pending_cloud(1);
    require(after_restart.size() == 1 && after_restart.front().key.str() == original.key.str(),
            "Hub restart preserves the same pending EventKey");
    WorkerApiAuthority authority;
    WorkerApiChannel retry_channel(request_bodies);
    HttpBackendTransport transport(retry_channel);
    CloudSyncWorker worker(restarted.journal(), restarted, authority, transport);
    const auto retried = worker.run_once(true, 0, 1);
    require(retried.submitted == 1 && retried.completed == 1 &&
            restarted.journal().cloud_completed(original.key) && request_bodies.size() == 2 &&
            request_bodies[0] == request_bodies[1],
            "post-restart retry commits the exact original request once");
    std::cout << "RESULT gs148_worker_api_bridge=PASS completed=1 attempts=2\n"
              << std::flush;
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--bridge") durable_bridge();
        else if (argc == 2 && std::string(argv[1]) == "--worker-api-bridge") worker_api_bridge();
        else { protocol_and_bounds(); completion_failure(); }
        return 0;
    } catch (const std::exception& error) { std::cerr << "p2d_cloud_contract_validation=FAIL " << error.what() << '\n'; return 1; }
}
