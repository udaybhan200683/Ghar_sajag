// Compatibility witness for the last validated pre-schema-5 decoder. No devices.
#include "firmware/common/transport/data_plane_codec.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string prefix = argv[1];
#ifdef GS147_SENSING_WRITER
    gs::NodeHealthSnapshot health;
    health.node_id = "room"; health.session_id = 10;
    health.health_sequence = 2; health.uptime_ms = 200;
    health.schema = gs::NodeHealthSnapshot::sensing_evidence_schema_version;
    health.sensing_evidence = gs::SensingEvidenceReport{
        gs::SensingState::Covered, gs::SensingReason::Qualified, 100, 200, 700, 2000, 2100};
    const auto current = gs::transport::encode_node_health(health);
    auto maximum = health;
    maximum.node_id.assign(gs::transport::kMaxSourceIdBytes, 'x');
    const auto largest = gs::transport::encode_node_health(maximum);
    health.schema = gs::NodeHealthSnapshot::schema_version;
    health.sensing_evidence.reset(); health.health_sequence = 1;
    const auto legacy = gs::transport::encode_node_health(health);
    if (!current || !legacy || !largest || largest.frame.size + 28U > 250U) return 1;
    const auto save = [&](const std::string& suffix, const gs::transport::EncodedFrame& frame) {
        std::ofstream out(prefix + suffix, std::ios::binary);
        out.write(reinterpret_cast<const char*>(frame.bytes.data()), frame.size);
        return out.good();
    };
    if (!save(".new.bin", current.frame) || !save(".legacy.bin", legacy.frame)) return 1;
    std::cout << "GS147-SENSING-WIRE PASS current_bytes=" << current.frame.size
              << " max_bytes=" << largest.frame.size
              << " max_protected_bytes=" << largest.frame.size + 28U << '\n';
#else
    const auto load = [&](const std::string& suffix) {
        std::ifstream in(prefix + suffix, std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
    };
    const auto current = load(".new.bin"), legacy = load(".legacy.bin");
    if (current.empty() || legacy.empty()) return 1;
    if (gs::transport::decode_node_health(current.data(), current.size())) return 1;
    const auto decoded = gs::transport::decode_node_health(legacy.data(), legacy.size());
    if (!decoded || decoded.value->session_id != 10 || decoded.value->health_sequence != 1 ||
        decoded.value->schema != gs::NodeHealthSnapshot::schema_version) return 1;
    std::cout << "GS147-SENSING-READER PASS legacy=accepted schema5=rejected activation=OFF\n";
#endif
}
