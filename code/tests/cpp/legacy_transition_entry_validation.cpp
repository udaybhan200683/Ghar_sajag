// Compile the actual composition entry point with a read-only SDK stand-in.
// No device, selector, or protected-store operations are linked.
#include "firmware/hub/target/esp32/idf/main/app_main.cpp"
#include <algorithm>
#include <cassert>
#include <iostream>

namespace {
struct Slot {
    esp_partition_t partition;
    esp_ota_img_states_t state = ESP_OTA_IMG_VALID;
    bool present = true;
    bool state_ok = true;
    bool image_ok = true;
    bool sha_ok = true;
    std::uint8_t digest = 0xbb;
};

Slot slots[2] = {
    {{ESP_PARTITION_SUBTYPE_APP_OTA_0, 0, 10}},
    {{ESP_PARTITION_SUBTYPE_APP_OTA_1, 20, 10}}
};
unsigned active = 0;
unsigned calls = 0;

Slot& slot(const esp_partition_t* partition) {
    return slots[partition == &slots[0].partition ? 0 : 1];
}
} // namespace

const esp_partition_t* esp_ota_get_running_partition() {
    return slots[active].present ? &slots[active].partition : nullptr;
}

const esp_partition_t* esp_partition_find_first(int, int subtype, const char*) {
    auto& other = slots[1 - active];
    assert(subtype == other.partition.subtype);
    return other.present ? &other.partition : nullptr;
}

int esp_ota_get_state_partition(const esp_partition_t* partition, int* state) {
    *state = slot(partition).state;
    return slot(partition).state_ok ? 0 : 1;
}

int esp_image_verify(int, const esp_partition_pos_t* position, esp_image_metadata_t*) {
    return slots[position->address == 0 ? 0 : 1].image_ok ? 0 : 1;
}

int esp_partition_get_sha256(const esp_partition_t* partition, std::uint8_t* output) {
    std::fill_n(output, 32, slot(partition).digest);
    return slot(partition).sha_ok ? 0 : 1;
}

int gs::hub::target::start_runtime_adapter() { ++calls; return ESP_OK; }
int gs::hub::target::start_fota_sender() { ++calls; return ESP_OK; }
void start_hil_control() { ++calls; }
void start_fixture_commissioning_control() { ++calls; }

int main() {
    unsigned checked = 0;
    for (active = 0; active < 2; ++active) {
        auto& running = slots[active];
        auto& peer = slots[1 - active];
        const auto check = [&](bool ready) {
            calls = 0;
            app_main();
            app_main();
            assert(calls == (ready ? 8U : 0U));
            ++checked;
        };
        peer.digest = 0xcc;
        check(false);
        peer.digest = 0xbb;
        check(true);

        for (auto* field : {&peer.present, &peer.state_ok, &peer.image_ok, &peer.sha_ok,
                           &running.present, &running.state_ok, &running.image_ok, &running.sha_ok}) {
            *field = false;
            check(false);
            *field = true;
        }

        running.state = peer.state = ESP_OTA_IMG_UNDEFINED;
#if GS40_TEST_ONLY_CLOUDSYNC_BUILD
        check(true);
#else
        check(false);
#endif
        running.state = ESP_OTA_IMG_PENDING_VERIFY;
        peer.state = ESP_OTA_IMG_VALID;
        check(true);
        peer.state = ESP_OTA_IMG_ABORTED;
        check(false);
        running.state = ESP_OTA_IMG_VALID;
        check(true);
        peer.digest = 0xaa;
        check(true);
        peer.digest = 0xcc;
        check(false);
        peer.digest = running.digest = 0xbb;
        peer.state = running.state = ESP_OTA_IMG_VALID;
    }
    std::cout << "F09 actual app_main host shim PASS scenarios=" << checked
              << " boots=" << checked * 2U << '\n';
}
