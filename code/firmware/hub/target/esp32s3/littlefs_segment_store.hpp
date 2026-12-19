#pragma once

#include "storage/durable_event_outbox.hpp"
#include "storage/runtime_state_store.hpp"
#include "storage/native_recovery_policy.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <sys/stat.h>

namespace gs::hub::storage::s3 {

// ESP-IDF LittleFS VFS adapter. It never formats on mount failure. Callers must
// use the reviewed `gs_outbox` partition and keep this writer serialized.
class LittleFsSegmentStore final : public SegmentStore, public RuntimeStateFiles {
public:
    explicit LittleFsSegmentStore(NativeWriterGate* gate=nullptr): writer_gate_(gate) {}
    ~LittleFsSegmentStore();
    LittleFsSegmentStore(const LittleFsSegmentStore&)=delete;
    LittleFsSegmentStore& operator=(const LittleFsSegmentStore&)=delete;
    bool mount();
    bool observe_recovery_roots(security::CommissioningCrypto&, const security::Key32&,
                                RecoveryMarker&) const;
    bool mounted() const { return mounted_; }
    void begin_startup_reads();
    void end_startup_reads();
    bool has_transient_dependency() const {return transient_path_[0]!='\0';}
    bool transient_dependency_resolved() const;
    const NativeRecoveryReadBudget& startup_reads() const { return startup_reads_; }

    std::uint64_t partition_capacity_bytes() const override { return total_bytes_; }
    bool segment_size(std::uint16_t segment, bool& exists,
                      std::uint32_t& bytes) override;
    bool read(std::uint16_t segment, std::uint32_t offset,
              std::uint8_t* output, std::size_t requested,
              std::size_t& actual) override;
    void recovery_cached_read() override;
    bool append(std::uint16_t segment, const std::uint8_t* data,
                std::size_t length) override;
    bool sync(std::uint16_t segment) override;
    bool read_publication(security::Bytes& marker, bool& found) override;
    bool publish_publication(const security::Bytes& marker) override;
    bool read_lifecycle_root(security::Bytes& marker, bool& found) override;
    bool publish_lifecycle_root(const security::Bytes& marker) override;
    bool remove_segment(std::uint16_t segment) override;
    bool filesystem_usage(std::uint64_t& total, std::uint64_t& used) override;
    bool completion_size(bool& exists, std::uint32_t& bytes) override;
    bool read_completion(std::uint32_t offset, std::uint8_t* output,
                         std::size_t requested, std::size_t& actual) override;
    bool append_completion(const std::uint8_t* data, std::size_t length) override;
    bool sync_completion() override;
    bool truncate_completion(std::uint32_t bytes) override;
    bool read_completion_publication(security::Bytes& marker, bool& found) override;
    bool publish_completion_publication(const security::Bytes& marker) override;

    bool state_size(const char* name, bool& found, std::uint32_t& size) override;
    bool state_read(const char* name, std::uint32_t offset, std::uint8_t* out, std::size_t size) override;
    bool state_append_sync(const char* name, const security::Bytes& data) override;
    bool state_replace(const char* name, const security::Bytes& data) override;
    bool state_truncate(const char* name, std::uint32_t size) override;
    bool state_capacity(std::uint64_t& total, std::uint64_t& used) override;
    bool state_remove(const char* name) override;
    bool state_sync(const char* name) override;
private:
    bool path_for(std::uint16_t segment, char* path, std::size_t capacity) const;
    int read_stat(const char* path, struct stat* info);
    std::FILE* open_read(const char* path);
    NativeRecoveryReadBudget startup_reads_;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    std::uint64_t startup_stat_calls_{0}, startup_open_calls_{0};
#endif
    char transient_path_[64]{};
    bool transient_open_{false};
    void remember_terminal_read(const char*,bool,int,bool);
    NativeWriterGate* const writer_gate_;
    bool writable() const { return writer_gate_==nullptr || writer_gate_->authorize_write(); }

    std::uint64_t total_bytes_{0};
    bool mounted_{false};
};

}  // namespace gs::hub::storage::s3
