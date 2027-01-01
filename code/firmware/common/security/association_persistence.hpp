#pragma once

#include "firmware/common/security/commissioning_protocol.hpp"

#include <cstdint>
#include <optional>

namespace gs::security {

enum class AssociationStatus { Missing, Paired, Unpaired, Corrupt, IoError };

struct AssociationState {
    AssociationStatus status{AssociationStatus::Missing};
    std::uint64_t generation{0};
    std::optional<CommissioningBinding> binding;
};

// A single write must atomically replace one bounded blob. Target adapters
// must not report success until the flash/NVS commit is complete. Key storage
// is separate and must be protected in production.
class SecurityBlobStore {
public:
    virtual ~SecurityBlobStore() = default;
    virtual bool read(Bytes& blob, bool& found) = 0;
    virtual bool write(const Bytes& blob) = 0;
    // True only when successful write already durably commits and reads back
    // the exact submitted bytes. False/uncertain writes still need reconciliation.
    virtual bool verifies_committed_bytes() const { return false; }
};

using AssociationBlobStore = SecurityBlobStore;

class AssociationRepository {
public:
    AssociationRepository(CommissioningCrypto& crypto, AssociationBlobStore& store,
                          const Key32& protected_wrapping_key,
                          AssociationBlobStore* previous_store = nullptr);
    ~AssociationRepository();
    AssociationRepository(const AssociationRepository&) = delete;
    AssociationRepository& operator=(const AssociationRepository&) = delete;
    AssociationState load();
    bool save_initial(const CommissioningBinding& binding);
    // TEST_ONLY reassociation support. The previous AEAD-wrapped record is
    // copied and verified before the active record can be replaced. The new
    // binding must retain the same Node, Home, logical identity and room.
    bool preserve_previous_for_reassociation();
    bool save_reassociation(const CommissioningBinding& binding);
    bool restore_previous_association();
    AssociationState load_previous_association();
    bool factory_reset();

private:
    bool write_record(std::uint64_t generation, bool paired,
                      const CommissioningBinding* binding);
    CommissioningCrypto& crypto_;
    AssociationBlobStore& store_;
    AssociationBlobStore* previous_store_;
    Key32 wrapping_key_{};
};

}  // namespace gs::security
