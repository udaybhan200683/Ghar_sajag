#pragma once

#include "storage/durable_transition.hpp"
#include "storage/native_recovery_policy.hpp"

namespace gs::hub::target {

enum class NvsDurableError {
    None, NotFound, Io, CorruptValue, KeyMapping, ImmutableCollision,
    PersistedButApiFailed, ConditionalMismatch
};

class NvsDurableBlobStore final : public durable::BlobStore {
public:
    explicit NvsDurableBlobStore(storage::NativeWriterGate* gate=nullptr):writer_gate_(gate) {}
    bool initialize();
    bool read(const std::string&, security::Bytes&, bool&) override;
    bool read_marker(const std::string&, security::Bytes&, bool&) const;
    bool write_immutable(const std::string&, const security::Bytes&) override;
    bool replace(const std::string&, const security::Bytes&) override;
    bool erase_if_equals(const std::string&, const security::Bytes&) override;
    NvsDurableError last_error() const { return last_error_; }
private:
    bool write(const std::string&, const security::Bytes&, bool immutable);
    bool read_impl(const std::string&, security::Bytes&, bool&, NvsDurableError&) const;
    storage::NativeWriterGate* const writer_gate_;
    bool writable() const { return writer_gate_==nullptr || writer_gate_->authorize_write(); }
    bool initialized_{false};
    NvsDurableError last_error_{NvsDurableError::None};
};

}  // namespace gs::hub::target
