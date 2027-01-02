# Keep direct `make -C code <target>` invocations on the same exclusive host
# cache boundary as the explicit retention wrapper. The inner make sees the
# guard and evaluates the ordinary rules below; command-line variables and
# jobserver flags are inherited through GNU make's MAKEFLAGS.
# A dry-run must remain a read-only plan. Bypass the Python wrapper entirely:
# GNU make may execute recursive recipes while printing them, and the wrapper
# can initialize the managed root or run pre-build retention before forwarding
# the dry-run flag.
ifneq ($(findstring n,$(filter-out --%,$(firstword $(MAKEFLAGS)))),)
GS_HOST_CACHE_MANAGED := 1
endif
# Component-gate facades must decide phase/impact before entering host-cache
# retention. A selected build case re-enters the exclusive wrapper itself.
PHASE_AWARE_VALIDATION_GOALS := validation-node validation-hub validation-contract validation-backend validation-pwa validation-tooling validation-android validation-caregiver-app validation-fast validation-build validation-board-e2e validation-p0-e2e
ifneq ($(filter $(PHASE_AWARE_VALIDATION_GOALS),$(MAKECMDGOALS)),)
ifeq ($(words $(MAKECMDGOALS)),1)
ifneq ($(GS_COMPONENT_GATE_STAGE_ID),host-build)
GS_HOST_CACHE_MANAGED := phase-runner
endif
endif
endif
ifeq ($(GS_HOST_CACHE_MANAGED),)
.DEFAULT_GOAL := __gs_host_cache_managed
.PHONY: __gs_host_cache_managed
__gs_host_cache_managed:
	@python3 scripts/host_cache_retention.py --exclusive-workspace run -- make -C "$(CURDIR)" $(MAKECMDGOALS)
# Explicit targets are dispatched once as a group through the wrapper. The
# inner make sees GS_HOST_CACHE_MANAGED and selects the real target rules.
%: __gs_host_cache_managed
	@:
else

GS_PROJECT_BUILD_ROOT ?= $(HOME)/projects/Ghar_sajag_artifacts/build
BUILD_DIR ?= $(GS_PROJECT_BUILD_ROOT)/host
CXX ?= g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Werror -pedantic
# ESP-IDF activation can prepend its esp32ulp-elf directory, whose `ld`
# cannot link host x86_64 binaries. Keep host validation independent of that
# ambient PATH while leaving the selected host compiler configurable.
HOST_TOOLCHAIN_GUARD ?= -B/usr/bin
HOST_CXX = $(CXX) $(HOST_TOOLCHAIN_GUARD)
TRACE_FLAGS ?= -DGS_ENABLE_TRACE=0
PRODUCT ?= base
ifeq ($(PRODUCT),base)
PRODUCT_FLAGS := -DGS_PRODUCT_AI=0
else ifeq ($(PRODUCT),ai)
PRODUCT_FLAGS := -DGS_PRODUCT_AI=1
else
$(error PRODUCT must be base or ai)
endif
CXXFLAGS += $(PRODUCT_FLAGS)
INCLUDES := -I$(BUILD_DIR)/gs40_generated -I. -Ifirmware/common/shared/include -Ifirmware/node -Ifirmware/hub -Ifirmware/common/security

CPP_SOURCES := \
	firmware/common/shared/src/rules.cpp \
	firmware/common/shared/src/activity_episode.cpp \
	firmware/common/shared/src/logging.cpp \
	tests/support/host/logging/file_log_sink.cpp \
	firmware/common/transport/data_plane_codec.cpp \
	firmware/common/transport/node_retirement_protocol.cpp \
	firmware/common/transport/session_id.cpp \
	firmware/node/sensing/sensing.cpp \
	firmware/node/communication/radio/node_radio.cpp \
	firmware/node/power/power.cpp \
	firmware/node/lifecycle/lifecycle.cpp \
	firmware/node/storage/node_store.cpp \
	firmware/node/lifecycle/fota/fota_receiver.cpp \
	firmware/node/runtime/node_runtime.cpp \
	firmware/hub/event_processing/ingest/ingest.cpp \
	firmware/hub/commissioning/registry/node_registry.cpp \
	firmware/hub/storage/journal.cpp \
	firmware/hub/storage/durable_transition.cpp \
	firmware/hub/storage/node_retirement_snapshot.cpp \
	firmware/hub/storage/hub_durability_owner.cpp \
	firmware/hub/storage/durable_journal_slot_store.cpp \
	firmware/hub/runtime/time/clock.cpp \
	firmware/hub/event_processing/coverage/coverage.cpp \
	firmware/hub/routines/routine_service.cpp \
	firmware/hub/runtime/ui/resident_ui.cpp \
	firmware/hub/lifecycle/configuration/config_service.cpp \
	firmware/hub/cloud_sync/cloud_sync.cpp \
	firmware/hub/runtime/hub_runtime.cpp \
	firmware/hub/runtime/hub_checkpoint_codec.cpp \
	firmware/hub/storage/runtime_state_store.cpp \
	firmware/common/security/security.cpp

# Reuse the large production translation units across host validation binaries.
# Include the selected product/trace flags in the object directory so switching
# validation modes cannot silently reuse objects built with different defines.
# An equals sign in a dependency target is parsed as a make assignment.
# Keep generated .d target paths usable when a checkpoint header changes.
HOST_BUILD_PROFILE := $(shell python3 scripts/host_build_profile.py --stable-profile "$(HOST_CXX)" "$(CXXFLAGS)" "$(TRACE_FLAGS)" "$(INCLUDES)")
HOST_BUILD_SOURCE_GUARD := $(shell python3 scripts/host_build_profile.py --source-guard)
ifeq ($(strip $(HOST_BUILD_PROFILE)),)
$(error Cannot determine host compiler profile)
endif
ifeq ($(strip $(HOST_BUILD_SOURCE_GUARD)),)
$(error Cannot determine host source guard)
endif
CPP_OBJECT_DIR := $(BUILD_DIR)/obj/$(PRODUCT)/$(HOST_BUILD_PROFILE)
CPP_OBJECTS := $(patsubst %.cpp,$(CPP_OBJECT_DIR)/%.o,$(CPP_SOURCES))
CPP_EXTRA_SOURCES := firmware/common/transport/fota_secure_wire.cpp firmware/node/lifecycle/fota/boot_health_gate.cpp
# Register from the same source declaration that supplies target prerequisites.
# A new caller cannot silently omit dependency/integrity registration.
host_objects = $(eval HOST_AUTO_OBJECTS += $(patsubst %.cpp,$(CPP_OBJECT_DIR)/%.o,$(1)))$(patsubst %.cpp,$(CPP_OBJECT_DIR)/%.o,$(1))
CPP_EXTRA_OBJECTS := $(patsubst %.cpp,$(CPP_OBJECT_DIR)/%.o,$(CPP_EXTRA_SOURCES))
CPP_DEPENDENCIES := $(CPP_OBJECTS:.o=.d) $(CPP_EXTRA_OBJECTS:.o=.d)

-include $(CPP_DEPENDENCIES)

$(CPP_OBJECTS) $(CPP_EXTRA_OBJECTS): | $(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp
# Validate exact compiler dependency content before reusing a cached object.
# The preflight and compiled dependency rules must agree before publication.
$(CPP_OBJECT_DIR)/%.o: %.cpp
	@set -eu; \
	  mkdir -p $(dir $@); \
	  object_tmp="$@.tmp"; dependency_tmp="$(@:.o=.d).tmp"; dependency_before="$(@:.o=.d).before.tmp"; \
	  trap 'rm -f "$$object_tmp" "$$dependency_tmp" "$$dependency_before"' EXIT; \
	  $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) -M -MP -MQ "$@" -MF "$$dependency_before" $<; \
	  before="$$(python3 scripts/host_build_profile.py --dependency-signature "$$dependency_before" "$@" "$(HOST_BUILD_SOURCE_GUARD)")"; \
	  $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) -MD -MP -MQ "$@" -MF "$$dependency_tmp" -c $< -o "$$object_tmp"; \
	  python3 scripts/host_build_profile.py --seal-object "$$dependency_tmp" "$$object_tmp" "$@" "$(HOST_BUILD_SOURCE_GUARD)" "$$before"; \
	  mv "$$object_tmp" "$@"; \
	  mv "$$dependency_tmp" "$(@:.o=.d)"; \
	  rm -f "$$dependency_before"; \
	  trap - EXIT

.PHONY: all verify cpp-test hub-recovery-scheduling-host-test hub-fresh-install-host-test hub-durable-storage-host-test hub-durable-provider-host-test hub-journal-migration-host-test hub-retirement-snapshot-host-test battery-c8-host-test master-validation master-validation-self-test fota-host-test hub-fota-guard-host-test secure-fota-adapter-host-test multinode-host-test registry-host-test registry-persistence-host-test hub-journal-persistence-host-test hub-backend-commit-host-test commissioning-crypto-host-test rejoin-host-test association-host-test node-recovery-host-test node-recovery-persistence-host-test node-retirement-protocol-host-test simulator simulate-matrix python-test app-test contracts clean validation-fast release-gate release-gate-browser manual-test-plan functional-test dummy-sensor-test coverage-test performance-profile performance-test stress-test concurrency-test endurance-test hw-validation-fast hw-pair-build hw-release-gate validation-nightly validation-coverage hil-setup hil-preflight hil-smoke hil-regression hil-qualify hil-checkpoint-smoke hil-checkpoint-fota hil-secure-signed-fota hil-checkpoint-secure-signed-fota hil-fota hil-supervisor-test hil-tooling-test hil-host-check hil-target-build-check s3-fixture-commissioning-test gs114-s3-rpf-diagnostic-build gs114-s3-c8-p8-build gs114-s3-c8-p9-build physical-hil-catalogue-test validation-p0-e2e validation-board-hil validation-motion-hil gs130-hil-runner-test gs68-cloudsync-diagnostic-build validation-cloudsync-hil
.PHONY: s3-durable-outbox-host-test hub-segmented-outbox-runtime-host-test legacy-transition-host-test
.PHONY: c8-ack-drop-gate-host-test
.PHONY: c8-ack-hold-gate-host-test
.PHONY: gs114-c3-s3-c8-p9-build
.PHONY: gs114-ack-wait-host-test

BATTERY_C8_SOURCES := firmware/common/shared/src/logging.cpp firmware/common/shared/src/activity_episode.cpp firmware/node/sensing/sensing.cpp firmware/node/power/power.cpp firmware/node/communication/radio/node_radio.cpp firmware/node/storage/node_store.cpp firmware/node/runtime/node_runtime.cpp
BATTERY_C8_OBJECTS := $(call host_objects,$(BATTERY_C8_SOURCES))

all: verify

# Make's mtime-only prerequisite test misses input edits that preserve mtimes.
# Force the existing content-aware generator once through the generated-header
# node; its atomic content comparison preserves the header mtime when unchanged.
.PHONY: gs40-config-force
gs40-config-force:

$(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp: gs40-config-force config/node_health.json scripts/generate_node_health_config.py backend/ghar_sajag/node_health_policy.py
	python3 scripts/generate_node_health_config.py --output $@

build: $(BUILD_DIR)
$(BUILD_DIR): $(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp
	mkdir -p $(BUILD_DIR) logs

GS116_CPP_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES))
CPP_CASE ?= all
cpp-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/test_main.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/cpp_tests "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/test_main.cpp) -lcrypto
	$(BUILD_DIR)/cpp_tests $(CPP_CASE)

GS116_MASTER_VALIDATION_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_MASTER_VALIDATION_HOST_SOURCES))
master-validation: build $(CPP_OBJECTS) $(call host_objects,$(GS116_MASTER_VALIDATION_HOST_SOURCES)) $(call host_objects,tests/cpp/master_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/master_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_MASTER_VALIDATION_HOST_SOURCES)) $(call host_objects,tests/cpp/master_validation.cpp)
	python3 validation/master_validation.py

battery-c8-host-test: build $(BATTERY_C8_OBJECTS) $(call host_objects,tests/cpp/battery_c8_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/battery_c8_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(BATTERY_C8_OBJECTS) $(call host_objects,tests/cpp/battery_c8_validation.cpp)
	$(BUILD_DIR)/battery_c8_validation
	PYTHONPATH=tests/python python3 -m unittest test_battery_power_invariants -v

GS114_ACK_WAIT_TRACE_HOST_SOURCES := firmware/common/security/runtime_frame_security.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS114_ACK_WAIT_TRACE_HOST_SOURCES))
gs114-ack-wait-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES) $(GS114_ACK_WAIT_TRACE_HOST_SOURCES)) $(call host_objects,tests/cpp/gs114_ack_wait_trace_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/gs114_ack_wait_trace_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES) $(GS114_ACK_WAIT_TRACE_HOST_SOURCES)) $(call host_objects,tests/cpp/gs114_ack_wait_trace_validation.cpp) -lcrypto
	$(BUILD_DIR)/gs114_ack_wait_trace_validation

.PHONY: gs144-workload-spec-test
gs144-workload-spec-test:
	python3 -m unittest discover -s tests/python -p test_gs144_workload_spec.py -v

.PHONY: gs40-host-test gs40-config-test gs40-qualification-test gs40-test-only-bootstrap-test gs58-wifi-host-test gs58-onboarding-host-test gs58-credential-slots-host-test gs58-setup-permit-host-test
gs40-config-test: lab-build
	PYTHONPATH=backend:tests/python python3 -m unittest test_node_health_config -v

gs58-wifi-host-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) \
		firmware/hub/connectivity/wifi_reconnect_policy.cpp \
		tests/cpp/gs58_wifi_reconnect_validation.cpp \
		-o $(BUILD_DIR)/gs58_wifi_reconnect_validation
	$(BUILD_DIR)/gs58_wifi_reconnect_validation

gs58-onboarding-host-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) \
		firmware/hub/connectivity/wifi_onboarding.cpp \
		firmware/hub/connectivity/wifi_credential_slots.cpp \
		tests/cpp/gs58_wifi_onboarding_validation.cpp \
		-o $(BUILD_DIR)/gs58_wifi_onboarding_validation
	$(BUILD_DIR)/gs58_wifi_onboarding_validation

gs58-credential-slots-host-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) \
		firmware/hub/connectivity/wifi_credential_slots.cpp \
		tests/cpp/gs58_wifi_credential_slots_validation.cpp \
		-o $(BUILD_DIR)/gs58_wifi_credential_slots_validation
	$(BUILD_DIR)/gs58_wifi_credential_slots_validation

gs58-setup-permit-host-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) \
		firmware/hub/connectivity/wifi_setup_permit_gate.cpp \
		tests/cpp/gs58_wifi_setup_permit_validation.cpp \
		-o $(BUILD_DIR)/gs58_wifi_setup_permit_validation
	$(BUILD_DIR)/gs58_wifi_setup_permit_validation

gs40-qualification-test:
	PYTHONPATH=tools/hil python3 -m unittest tests.python.test_gs40_qualification -v

GS116_GS40_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/common/security/runtime_frame_security.cpp firmware/common/security/rejoin_protocol.cpp firmware/node/storage/node_recovery_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_GS40_HOST_TEST_HOST_SOURCES))
gs40-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_GS40_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/gs40_node_health_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/gs40_node_health_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_GS40_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/gs40_node_health_validation.cpp) -lcrypto
	$(BUILD_DIR)/gs40_node_health_validation $(GS40_TEST_ARGS)

# Pin the actual pre-schema-5 codec, compiled against current scalar headers.
# This proves decoder rejection/legacy acceptance, not whole-image rollback.
.PHONY: node-sensing-reader-compatibility-host-test
node-sensing-reader-compatibility-host-test: build
	git -C .. show c2add4aaae01d0499fff84560be9c3ca8e16404c:code/firmware/common/transport/data_plane_codec.cpp > $(BUILD_DIR)/gs147_sensing_pinned_codec.cpp
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(INCLUDES) -Ifirmware/common/transport -DGS147_SENSING_WRITER firmware/common/transport/data_plane_codec.cpp tests/cpp/node_sensing_reader_validation.cpp -o $(BUILD_DIR)/gs147_sensing_writer
	$(BUILD_DIR)/gs147_sensing_writer $(BUILD_DIR)/gs147_sensing_fixture
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(INCLUDES) -Ifirmware/common/transport $(BUILD_DIR)/gs147_sensing_pinned_codec.cpp tests/cpp/node_sensing_reader_validation.cpp -o $(BUILD_DIR)/gs147_sensing_reader
	$(BUILD_DIR)/gs147_sensing_reader $(BUILD_DIR)/gs147_sensing_fixture

gs40-test-only-bootstrap-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -DGS40_TEST_ONLY_CLOUDSYNC_BUILD=1 $(INCLUDES) \
		firmware/hub/target/esp32s3/gs40_test_only_bootstrap.cpp \
		firmware/hub/lifecycle/configuration/config_service.cpp \
		tests/cpp/gs40_test_only_bootstrap_validation.cpp -lcrypto -o $(BUILD_DIR)/gs40_test_only_bootstrap_validation
	$(BUILD_DIR)/gs40_test_only_bootstrap_validation

.PHONY: gs150-host-test
GS116_GS150_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/common/security/runtime_frame_security.cpp firmware/common/security/rejoin_protocol.cpp firmware/node/storage/node_recovery_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_GS150_HOST_TEST_HOST_SOURCES))
gs150-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_GS150_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/gs150_offline_sleep_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/gs150_offline_sleep_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_GS150_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/gs150_offline_sleep_validation.cpp) -lcrypto
	$(BUILD_DIR)/gs150_offline_sleep_validation

GS116_MASTER_VALIDATION_SELF_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_MASTER_VALIDATION_SELF_TEST_HOST_SOURCES))
master-validation-self-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_MASTER_VALIDATION_SELF_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/master_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/master_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_MASTER_VALIDATION_SELF_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/master_validation.cpp)
	python3 validation/master_validation.py --self-test

GS116_FOTA_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_FOTA_HOST_TEST_HOST_SOURCES))
fota-host-test: build $(CPP_OBJECTS) $(CPP_EXTRA_OBJECTS) $(call host_objects,$(GS116_FOTA_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/fota_host_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/fota_host_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(CPP_EXTRA_OBJECTS) $(call host_objects,$(GS116_FOTA_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/fota_host_validation.cpp)
	$(BUILD_DIR)/fota_host_validation

GS116_HUB_FOTA_GUARD_HOST_TEST_HOST_SOURCES := firmware/common/transport/fota_secure_wire.cpp firmware/common/security/runtime_frame_security.cpp firmware/hub/commissioning/registry/node_registry.cpp firmware/hub/lifecycle/fota/hub_fota_guard.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_FOTA_GUARD_HOST_TEST_HOST_SOURCES))
hub-fota-guard-host-test: build $(call host_objects,$(GS116_HUB_FOTA_GUARD_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_fota_guard_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_fota_guard_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_HUB_FOTA_GUARD_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_fota_guard_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_fota_guard_validation

GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES := firmware/common/transport/fota_secure_wire.cpp firmware/common/security/runtime_frame_security.cpp firmware/node/lifecycle/fota/fota_receiver.cpp firmware/node/lifecycle/fota/secure_fota_adapter.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES))
secure-fota-adapter-host-test: build $(call host_objects,$(GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/secure_fota_adapter_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/secure_fota_adapter_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/secure_fota_adapter_validation.cpp) -lcrypto
	$(BUILD_DIR)/secure_fota_adapter_validation

GS116_MULTINODE_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/node/storage/node_recovery_persistence.cpp firmware/common/security/commissioning_protocol.cpp firmware/common/security/rejoin_protocol.cpp firmware/common/security/runtime_frame_security.cpp tests/support/host/security/openssl_commissioning_crypto.cpp tests/support/host/multinode/scheduled_harness.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_MULTINODE_HOST_TEST_HOST_SOURCES))
multinode-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_MULTINODE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/multinode_host_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/multinode_host_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_MULTINODE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/multinode_host_validation.cpp) -lcrypto
	$(BUILD_DIR)/multinode_host_validation
	python3 validation/check_multinode_summary.py $(BUILD_DIR)/multinode_host_summary.json

GS116_REGISTRY_HOST_TEST_HOST_SOURCES := firmware/hub/commissioning/registry/node_registry.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_REGISTRY_HOST_TEST_HOST_SOURCES))
registry-host-test: build $(call host_objects,$(GS116_REGISTRY_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_registry_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/node_registry_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_REGISTRY_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_registry_validation.cpp)
	$(BUILD_DIR)/node_registry_validation

GS116_REGISTRY_PERSISTENCE_HOST_TEST_HOST_SOURCES := firmware/hub/commissioning/registry/node_registry.cpp firmware/hub/commissioning/registry/registry_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_REGISTRY_PERSISTENCE_HOST_TEST_HOST_SOURCES))
registry-persistence-host-test: build $(call host_objects,$(GS116_REGISTRY_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/registry_persistence_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/registry_persistence_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_REGISTRY_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/registry_persistence_validation.cpp) -lcrypto
	$(BUILD_DIR)/registry_persistence_validation

GS116_HUB_JOURNAL_PERSISTENCE_HOST_TEST_HOST_SOURCES := firmware/common/shared/src/logging.cpp firmware/common/shared/src/rules.cpp firmware/common/transport/data_plane_codec.cpp firmware/common/transport/node_retirement_protocol.cpp firmware/hub/storage/journal.cpp firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/durable_transition.cpp firmware/hub/storage/node_retirement_snapshot.cpp firmware/hub/storage/hub_durability_owner.cpp firmware/hub/event_processing/ingest/ingest.cpp firmware/hub/event_processing/coverage/coverage.cpp firmware/hub/routines/routine_service.cpp firmware/hub/lifecycle/configuration/config_service.cpp firmware/hub/cloud_sync/cloud_sync.cpp firmware/hub/runtime/hub_runtime.cpp firmware/hub/runtime/hub_checkpoint_codec.cpp firmware/hub/storage/runtime_state_store.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_JOURNAL_PERSISTENCE_HOST_TEST_HOST_SOURCES))
hub-journal-persistence-host-test: build $(call host_objects,$(GS116_HUB_JOURNAL_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_journal_persistence_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_journal_persistence_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_HUB_JOURNAL_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_journal_persistence_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_journal_persistence_validation

GS116_HUB_DURABLE_STORAGE_HOST_TEST_HOST_SOURCES := firmware/common/transport/data_plane_codec.cpp firmware/common/transport/node_retirement_protocol.cpp firmware/hub/storage/durable_transition.cpp firmware/hub/storage/node_retirement_snapshot.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_DURABLE_STORAGE_HOST_TEST_HOST_SOURCES))
hub-durable-storage-host-test: build $(call host_objects,$(GS116_HUB_DURABLE_STORAGE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_durable_storage_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_durable_storage_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_HUB_DURABLE_STORAGE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_durable_storage_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_durable_storage_validation

GS116_HUB_FRESH_INSTALL_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/commissioning/registry/registry_persistence.cpp firmware/common/security/runtime_frame_security.cpp firmware/hub/target/esp32/nvs_durable_key_codec.cpp firmware/common/security/rejoin_protocol.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_FRESH_INSTALL_HOST_TEST_HOST_SOURCES))
hub-fresh-install-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_FRESH_INSTALL_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_fresh_install_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_fresh_install_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_FRESH_INSTALL_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_fresh_install_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_fresh_install_validation

hub-recovery-scheduling-host-test: build $(CPP_OBJECTS)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -DGS_RECOVERY_SCHEDULING_TEST=1 $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) firmware/hub/storage/durable_event_outbox.cpp firmware/hub/commissioning/registry/registry_persistence.cpp firmware/common/security/runtime_frame_security.cpp firmware/hub/target/esp32/nvs_durable_key_codec.cpp firmware/common/security/rejoin_protocol.cpp tests/support/host/security/openssl_commissioning_crypto.cpp tests/cpp/hub_fresh_install_validation.cpp -lcrypto -o $(BUILD_DIR)/hub_recovery_scheduling_validation
	$(BUILD_DIR)/hub_recovery_scheduling_validation

GS116_HUB_DURABLE_PROVIDER_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/target/esp32/nvs_durable_key_codec.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_DURABLE_PROVIDER_HOST_TEST_HOST_SOURCES))
hub-durable-provider-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_DURABLE_PROVIDER_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_durable_provider_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_durable_provider_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_DURABLE_PROVIDER_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_durable_provider_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_durable_provider_validation

GS116_HUB_JOURNAL_MIGRATION_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/target/esp32/nvs_durable_key_codec.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_JOURNAL_MIGRATION_HOST_TEST_HOST_SOURCES))
hub-journal-migration-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_JOURNAL_MIGRATION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_journal_migration_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_journal_migration_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_JOURNAL_MIGRATION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_journal_migration_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_journal_migration_validation

GS116_HUB_BACKEND_COMMIT_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_BACKEND_COMMIT_HOST_TEST_HOST_SOURCES))
hub-backend-commit-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_BACKEND_COMMIT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_backend_commit_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_backend_commit_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_BACKEND_COMMIT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_backend_commit_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_backend_commit_validation

.PHONY: hub-ownership-lifecycle-host-test
hub-ownership-lifecycle-host-test:
	PYTHONPATH=backend:. python3 -m unittest tests.python.test_hub_ownership_registry -v

legacy-transition-host-test: build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(INCLUDES) tests/cpp/legacy_transition_validation.cpp -o $(BUILD_DIR)/legacy_transition_validation
	$(BUILD_DIR)/legacy_transition_validation
	@set -e; for engineering in 0 1; do \
	    $(HOST_CXX) $(CXXFLAGS) -Itests/cpp/legacy_transition_idf_fake $(INCLUDES) \
	      -DGS_HIL_CONTROL=1 -DGS_HIL_COMMISSIONING=1 -DGS40_TEST_ONLY_CLOUDSYNC_BUILD=$$engineering \
	      '-DGS_F09_ROLLBACK_IMAGE_SHA256="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"' \
	      tests/cpp/legacy_transition_entry_validation.cpp -o $(BUILD_DIR)/legacy_transition_entry_validation_$$engineering; \
	    $(BUILD_DIR)/legacy_transition_entry_validation_$$engineering; \
	done

GS116_S3_DURABLE_OUTBOX_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/journal.cpp firmware/common/shared/src/logging.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_S3_DURABLE_OUTBOX_HOST_TEST_HOST_SOURCES))
s3-durable-outbox-host-test: build legacy-transition-host-test $(call host_objects,$(GS116_S3_DURABLE_OUTBOX_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/durable_event_outbox_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/durable_event_outbox_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_S3_DURABLE_OUTBOX_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/durable_event_outbox_validation.cpp) -lcrypto
	$(BUILD_DIR)/durable_event_outbox_validation

GS116_HUB_SEGMENTED_OUTBOX_RUNTIME_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_SEGMENTED_OUTBOX_RUNTIME_HOST_TEST_HOST_SOURCES))
hub-segmented-outbox-runtime-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_SEGMENTED_OUTBOX_RUNTIME_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_segmented_outbox_runtime_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_segmented_outbox_runtime_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_SEGMENTED_OUTBOX_RUNTIME_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_segmented_outbox_runtime_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_segmented_outbox_runtime_validation

GS116_COMMISSIONING_CRYPTO_HOST_TEST_HOST_SOURCES := firmware/common/security/commissioning_protocol.cpp firmware/common/security/commissioning_wire.cpp firmware/common/security/runtime_frame_security.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_COMMISSIONING_CRYPTO_HOST_TEST_HOST_SOURCES))
commissioning-crypto-host-test: build $(call host_objects,$(GS116_COMMISSIONING_CRYPTO_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/commissioning_crypto_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/commissioning_crypto_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_COMMISSIONING_CRYPTO_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/commissioning_crypto_validation.cpp) -lcrypto
	$(BUILD_DIR)/commissioning_crypto_validation

GS116_REJOIN_HOST_TEST_HOST_SOURCES := firmware/common/security/rejoin_protocol.cpp firmware/common/security/commissioning_wire.cpp firmware/common/security/runtime_frame_security.cpp firmware/common/transport/data_plane_codec.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_REJOIN_HOST_TEST_HOST_SOURCES))
rejoin-host-test: build $(call host_objects,$(GS116_REJOIN_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/rejoin_host_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/rejoin_host_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_REJOIN_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/rejoin_host_validation.cpp) -lcrypto
	$(BUILD_DIR)/rejoin_host_validation

GS116_ASSOCIATION_HOST_TEST_HOST_SOURCES := firmware/common/security/association_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_ASSOCIATION_HOST_TEST_HOST_SOURCES))
association-host-test: build $(call host_objects,$(GS116_ASSOCIATION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/association_persistence_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/association_persistence_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_ASSOCIATION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/association_persistence_validation.cpp) -lcrypto
	$(BUILD_DIR)/association_persistence_validation

GS116_NODE_RECOVERY_HOST_TEST_HOST_SOURCES := firmware/common/shared/src/logging.cpp firmware/node/communication/radio/node_radio.cpp firmware/node/storage/node_store.cpp firmware/node/runtime/node_runtime.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_NODE_RECOVERY_HOST_TEST_HOST_SOURCES))
node-recovery-host-test: build $(call host_objects,$(GS116_NODE_RECOVERY_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_runtime_recovery_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/node_runtime_recovery_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_NODE_RECOVERY_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_runtime_recovery_validation.cpp)
	$(BUILD_DIR)/node_runtime_recovery_validation

GS116_NODE_RECOVERY_PERSISTENCE_HOST_TEST_HOST_SOURCES := firmware/common/shared/src/logging.cpp firmware/common/shared/src/activity_episode.cpp firmware/common/transport/data_plane_codec.cpp firmware/common/transport/node_retirement_protocol.cpp firmware/node/communication/radio/node_radio.cpp firmware/node/storage/node_store.cpp firmware/node/runtime/node_runtime.cpp firmware/node/storage/node_recovery_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_NODE_RECOVERY_PERSISTENCE_HOST_TEST_HOST_SOURCES))
node-recovery-persistence-host-test: build $(call host_objects,$(GS116_NODE_RECOVERY_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_recovery_persistence_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/node_recovery_persistence_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_NODE_RECOVERY_PERSISTENCE_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_recovery_persistence_validation.cpp) -lcrypto
	$(BUILD_DIR)/node_recovery_persistence_validation

GS147_FLASH_JOURNAL_SOURCES := $(GS116_NODE_RECOVERY_PERSISTENCE_HOST_TEST_HOST_SOURCES) firmware/node/storage/node_flash_journal.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS147_FLASH_JOURNAL_SOURCES))
.PHONY: node-flash-journal-host-test
GS147_JOURNAL_CASE ?=
node-flash-journal-host-test: build $(call host_objects,$(GS147_FLASH_JOURNAL_SOURCES)) $(call host_objects,tests/cpp/node_flash_journal_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/node_flash_journal_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS147_FLASH_JOURNAL_SOURCES)) $(call host_objects,tests/cpp/node_flash_journal_validation.cpp) -lcrypto
	$(BUILD_DIR)/node_flash_journal_validation $(GS147_JOURNAL_CASE)

# Reuse the registered ESP-IDF Linux NVS workspace and its pinned host tools.
# The outer managed-host Make wrapper serializes this profile with all other
# users of host/nvs_m8; incompatible instrumentation keeps separate CMake state.
GS147_NVS_BASE_DIR ?= $(GS_PROJECT_BUILD_ROOT)/host/nvs_m8
GS147_NVS_DEPS_DIR ?= $(GS147_NVS_BASE_DIR)/deps
GS147_NVS_IDF_PATH ?= $(HOME)/.espressif/v6.0.3/esp-idf
GS147_NVS_PYTHON_ENV_PATH ?= $(HOME)/.espressif/python_env/idf6.0_py3.14_env
GS147_NVS_SANITIZE ?= OFF
ifeq ($(GS147_NVS_SANITIZE),ON)
GS147_NVS_PROFILE := asan-ubsan
else ifeq ($(GS147_NVS_SANITIZE),OFF)
GS147_NVS_PROFILE := normal
else
$(error GS147_NVS_SANITIZE must be ON or OFF)
endif
# Reuse the existing verified CMake profile in place. Allocate only the other
# incompatible profile's fixed workspace; do not duplicate the installed SDK
# tools/dependencies or convert the existing profile on every switch.
GS147_NVS_EXISTING_PROFILE := $(filter GS148_NVS_SANITIZE:BOOL=% GS148_NVS_SANITIZE:UNINITIALIZED=%,$(file <$(GS147_NVS_BASE_DIR)/CMakeCache.txt))
ifeq ($(words $(GS147_NVS_EXISTING_PROFILE)),1)
ifneq ($(filter GS148_NVS_SANITIZE:BOOL=$(GS147_NVS_SANITIZE) GS148_NVS_SANITIZE:UNINITIALIZED=$(GS147_NVS_SANITIZE),$(GS147_NVS_EXISTING_PROFILE)),)
GS147_NVS_BUILD_DIR ?= $(GS147_NVS_BASE_DIR)
endif
endif
GS147_NVS_BUILD_DIR ?= $(GS147_NVS_BASE_DIR)/workspaces/$(GS147_NVS_PROFILE)
GS147_NVS_CASE ?= [gs147][nvs][journal]
.PHONY: nvs-journal-host-test
nvs-journal-host-test:
	@set -eu; \
	  nvs_root="$(GS147_NVS_DEPS_DIR)/root"; \
	  export IDF_PATH="$(GS147_NVS_IDF_PATH)" IDF_PYTHON_ENV_PATH="$(GS147_NVS_PYTHON_ENV_PATH)" ESP_IDF_VERSION=6.0.3; \
	  export PATH="$(GS147_NVS_DEPS_DIR)/bin:$$PATH"; \
	  export LD_LIBRARY_PATH="$$nvs_root/usr/lib/x86_64-linux-gnu$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}"; \
	  export RUBYLIB="$$nvs_root/usr/lib/ruby/3.3.0:$$nvs_root/usr/lib/x86_64-linux-gnu/ruby/3.3.0:$$nvs_root/usr/lib/ruby/vendor_ruby$${RUBYLIB:+:$$RUBYLIB}"; \
	  export PKG_CONFIG_SYSROOT_DIR="$$nvs_root" PKG_CONFIG_PATH="$$nvs_root/usr/lib/x86_64-linux-gnu/pkgconfig"; \
	  export CMAKE_PREFIX_PATH="$$nvs_root/usr" CMAKE_INCLUDE_PATH="$$nvs_root/usr/include:$$nvs_root/usr/include/x86_64-linux-gnu" CMAKE_LIBRARY_PATH="$$nvs_root/usr/lib/x86_64-linux-gnu"; \
	  "$(GS147_NVS_PYTHON_ENV_PATH)/bin/python" "$(GS147_NVS_IDF_PATH)/tools/idf.py" --preview \
	    -DGS148_NVS_SANITIZE=$(GS147_NVS_SANITIZE) \
	    "-DCMAKE_C_FLAGS=-I$$nvs_root/usr/include/x86_64-linux-gnu" \
	    "-DCMAKE_CXX_FLAGS=-I$$nvs_root/usr/include/x86_64-linux-gnu" \
	    -C tests/host/nvs_runtime -B "$(GS147_NVS_BUILD_DIR)" build; \
	  (cd "$(GS147_NVS_IDF_PATH)" && "$(GS147_NVS_BUILD_DIR)/gs148_nvs_runtime_host_test.elf" '$(GS147_NVS_CASE)')

GS116_NODE_RETIREMENT_PROTOCOL_HOST_TEST_HOST_SOURCES := firmware/common/shared/src/logging.cpp firmware/common/transport/data_plane_codec.cpp firmware/common/transport/node_retirement_protocol.cpp firmware/common/security/runtime_frame_security.cpp firmware/node/communication/radio/node_radio.cpp firmware/node/storage/node_store.cpp firmware/node/runtime/node_runtime.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_NODE_RETIREMENT_PROTOCOL_HOST_TEST_HOST_SOURCES))
node-retirement-protocol-host-test: build $(call host_objects,$(GS116_NODE_RETIREMENT_PROTOCOL_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_retirement_protocol_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/node_retirement_protocol_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_NODE_RETIREMENT_PROTOCOL_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/node_retirement_protocol_validation.cpp) -lcrypto
	$(BUILD_DIR)/node_retirement_protocol_validation

GS116_HUB_RETIREMENT_SNAPSHOT_HOST_TEST_HOST_SOURCES := firmware/common/transport/data_plane_codec.cpp firmware/common/transport/node_retirement_protocol.cpp firmware/hub/storage/durable_transition.cpp firmware/hub/storage/node_retirement_snapshot.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_RETIREMENT_SNAPSHOT_HOST_TEST_HOST_SOURCES))
hub-retirement-snapshot-host-test: build $(call host_objects,$(GS116_HUB_RETIREMENT_SNAPSHOT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_retirement_snapshot_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_retirement_snapshot_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,$(GS116_HUB_RETIREMENT_SNAPSHOT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_retirement_snapshot_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_retirement_snapshot_validation

GS116_SIMULATOR_HOST_SOURCES := tests/support/host/simulator/main.cpp firmware/hub/storage/durable_event_outbox.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_SIMULATOR_HOST_SOURCES))
simulator: build $(CPP_OBJECTS) $(call host_objects,$(GS116_SIMULATOR_HOST_SOURCES))
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_SIMULATOR_HOST_SOURCES)) -o $(BUILD_DIR)/ghar_sajag_simulator
	$(BUILD_DIR)/ghar_sajag_simulator

simulate-matrix:
	python3 tools/sim/scenario_matrix.py

python-test: lab-build hub-backend-commit-host-test
	# unittest discovery includes the Phase 1 foundation, persistence and WSGI API suites.
	PYTHONPATH=backend python3 -m unittest discover -s tests/python -p 'test_*.py' -v

app-test:
	node --test tests/js/*.test.mjs

contracts:
	python3 scripts/verify_contracts.py

verify: contracts cpp-test simulator simulate-matrix python-test app-test product-test

.PHONY: product-test verify-products
GS116_PRODUCT_TEST_HOST_SOURCES := firmware/common/shared/src/logging.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_PRODUCT_TEST_HOST_SOURCES))
product-test: build $(call host_objects,$(GS116_PRODUCT_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/test_product.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/product_tests_$(PRODUCT) "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(call host_objects,tests/cpp/test_product.cpp) $(call host_objects,$(GS116_PRODUCT_TEST_HOST_SOURCES))
	$(BUILD_DIR)/product_tests_$(PRODUCT)

verify-products:
	$(MAKE) verify PRODUCT=base
	$(MAKE) verify PRODUCT=ai

verify-trace:
	$(MAKE) verify TRACE_FLAGS=-DGS_ENABLE_TRACE=1 GS_TRACE=1

verify-sanitize:
	ASAN_OPTIONS=detect_leaks=0 $(MAKE) cpp-test CXXFLAGS='-std=c++17 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'

clean:
	rm -rf build

# T01: local integration adapter; the original component suites remain unchanged.
.PHONY: lab-build lab e2e-test
GS116_LAB_BUILD_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp tests/support/host/simulator/interactive.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_LAB_BUILD_HOST_SOURCES))
lab-build: build $(CPP_OBJECTS) $(call host_objects,$(GS116_LAB_BUILD_HOST_SOURCES))
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_LAB_BUILD_HOST_SOURCES)) -o $(BUILD_DIR)/ghar_sajag_interactive

lab: lab-build
	python3 tools/sim/local_lab.py

e2e-test: lab-build
	python3 tools/sim/local_lab.py --test

.PHONY: http-e2e-test
http-e2e-test: lab-build
	python3 tests/simulation_http_test.py

# v1.5.4 regression/release validation framework
coverage-test:
	python3 scripts/check_validation_coverage.py

manual-test-plan:
	python3 validation/generate_manual_plan.py

functional-test: lab-build
	python3 validation/run_functional_suite.py

dummy-sensor-test: lab-build
	python3 validation/run_dummy_sensor_streams.py

performance-profile: lab-build
	python3 tools/performance/profile_pwa.py

performance-test: lab-build
	python3 tools/performance/profile_pwa.py
	python3 tools/stress/run_stress.py --profile SMALL

STRESS_PROFILE ?= MEDIUM
stress-test: lab-build
	python3 tools/stress/run_stress.py --profile $(STRESS_PROFILE) --allow-large

# Focused bounded Phase 3B API concurrency/household-isolation qualification.
# Kept separate from performance-test and the normal final release gate.
concurrency-test: lab-build
	python3 tools/stress/run_concurrency.py

# Explicit endurance/soak target; never included in normal validation/release gates.
endurance-test: lab-build
	python3 tools/stress/run_stress.py --profile EXTENDED --allow-large

VALIDATION_REUSE_REPORTS ?=
VALIDATION_RECEIPTS = $(foreach report,$(VALIDATION_REUSE_REPORTS),--reuse-report $(report))
VALIDATION_EXECUTION_STATE ?= $(GS_VALIDATION_EXECUTION_STATE)
# Maintained validation targets default to implementation-phase deferral. A
# persistent task checkpoint enables completion/reuse; VALIDATION_FRESH=1 is
# the explicit standalone fresh-run escape hatch.
VALIDATION_PHASE_ARGS = --automatic $(if $(strip $(VALIDATION_EXECUTION_STATE)),--execution-state "$(VALIDATION_EXECUTION_STATE)",)
VALIDATION_FRESH ?= 0
VALIDATION_FRESH_ARGS = $(if $(filter 1,$(VALIDATION_FRESH)),--fresh,)
.PHONY: validation-node validation-hub validation-contract validation-backend validation-pwa validation-tooling validation-android validation-caregiver-app validation-build validation-sanitize validation-framework-test
validation-node validation-hub validation-contract validation-backend validation-pwa validation-tooling:
	python3 validation/component_gate.py --suite $(patsubst validation-%,%,$@) $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS) $(VALIDATION_RECEIPTS)

# GS-177 Android build and origin unit tests; kept outside generic host/release suites.
validation-android:
	python3 validation/component_gate.py --suite android $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS)

validation-caregiver-app:
	python3 validation/component_gate.py --suite caregiver-app $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS)

validation-fast:
	python3 validation/component_gate.py --suite fast $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS) $(VALIDATION_RECEIPTS)

# The registered component_gate host-build case enters this target with its
# private routing variable set. Ordinary callers go through the phase/evidence
# runner; the low-level recipe is used only by that registered case.
ifeq ($(GS_COMPONENT_GATE_STAGE_ID),host-build)
validation-build:
	+$(MAKE) build $(CPP_OBJECTS) $(CPP_EXTRA_OBJECTS)
	@echo "VALIDATION BUILD PASS"
else
validation-build:
	python3 validation/component_gate.py --suite tooling --automatic --phase-stage host-build $(if $(strip $(VALIDATION_EXECUTION_STATE)),--execution-state "$(VALIDATION_EXECUTION_STATE)",) $(if $(filter 1,$(VALIDATION_FRESH)),--fresh,) $(VALIDATION_RECEIPTS)
endif

validation-framework-test:
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/python -p 'test_component_gate.py' -v

validation-sanitize:
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(MAKE) cpp-test gs40-host-test CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
	@echo "VALIDATION SANITIZERS PASS"

# HW-M1 firmware regression/release gate. Physical acceptance is deliberately
# reported as MANUAL_REQUIRED/PENDING; this target never flashes hardware.
HW_OTA_WARNING_PERCENT ?= 15
hw-validation-fast:
	python3 validation/hw_release_gate.py --fast --ota-warning-percent $(HW_OTA_WARNING_PERCENT)

hw-pair-build:
	python3 scripts/build_hw_pair.py

hw-release-gate:
	python3 validation/hw_release_gate.py --ota-warning-percent $(HW_OTA_WARNING_PERCENT) $(if $(filter 1,$(HIL)),--hil,)

# Connected Hub+C3 Phase-1 HIL. setup discovers and records identities but never
# flashes. smoke/regression own locking, paired HIL build, safe flash caching,
# serial capture, cleanup and fail-closed evidence.
hil-setup:
	python3 tools/hil/phase1.py setup

hil-preflight:
	python3 tools/hil/phase1.py preflight

hil-smoke:
	python3 tools/hil/phase1.py smoke

hil-regression:
	python3 tools/hil/phase1.py regression

hil-qualify:
	python3 tools/hil/qualify.py

hil-checkpoint-smoke:
	python3 tools/hil/qualify.py --checkpoint-smoke

hil-fota:
	python3 tools/hil/phase1.py fota

hil-checkpoint-fota:
	python3 tools/hil/qualify.py --checkpoint-fota

hil-secure-signed-fota:
	python3 tools/hil/secure_signed_fota.py

hil-checkpoint-secure-signed-fota:
	python3 tools/hil/qualify.py --checkpoint-secure-signed-fota

hil-supervisor-test:
	python3 -m unittest tests.python.test_hil_supervisor -v
	python3 -m unittest tests.python.test_secure_signed_fota_fixture -v
	python3 tools/hil/check_usb_helper.py

hil-tooling-test: hil-supervisor-test
	python3 -m unittest tests.python.test_hil_phase1 -v
	python3 -m unittest tests.python.test_hil_real_replay -v
	python3 -m unittest tests.python.test_physical_hil_catalogue -v

# Catalogue/integrity-only: never probes, opens, resets, flashes or commands boards.
physical-hil-catalogue-test:
	python3 validation/physical_hil_catalogue.py --check

hil-host-check:
	python3 validation/hil_host_gate.py --fast
	python3 -m unittest tests.python.test_hw_pair_build -v

hil-target-build-check:
	python3 scripts/build_hil_pair.py

release-gate:
	python3 validation/release_gate.py

release-gate-browser:
	python3 validation/release_gate.py --require-browser

.PHONY: pwa-bridge-test
pwa-bridge-test: lab-build
	python3 tests/pwa_bridge_test.py

.PHONY: pwa-68-api-test pwa-68-frontend-test pwa-68-browser-test pwa-e2e-test
pwa-68-api-test: lab-build
	python3 tests/pwa_68_api_test.py

pwa-68-frontend-test: lab-build
	python3 tests/pwa_68_frontend_test.py

pwa-68-browser-test: lab-build
	python3 tests/pwa_68_browser_test.py

pwa-e2e-test: pwa-bridge-test pwa-68-api-test pwa-68-frontend-test


.PHONY: playwright-install playwright-gate release-gate-browser-mandatory

playwright-install:
	npm --prefix frontend install
	npm --prefix frontend exec -- playwright install --with-deps chromium

playwright-gate:
	python3 scripts/playwright_preflight.py
	# The runner executes every tests/playwright spec for desktop and mobile projects.
	python3 scripts/run_playwright_gate.py

# Final release gate: browser/DOM automation is mandatory.
release-gate-browser-mandatory: release-gate playwright-gate
	@echo "PASS: mandatory Playwright/Chromium PWA browser gate"

.PHONY: release-gate-final
RELEASE_GATE_FINAL_SKIP_PERFORMANCE ?= 0
release-gate-final:
	python3 validation/component_gate.py --suite release $(VALIDATION_RECEIPTS)

validation-nightly:
	python3 validation/nightly.py $(if $(filter 1,$(HIL)),--hil,) $(if $(HIL_SOAK_MINUTES),--hil-soak-minutes $(HIL_SOAK_MINUTES),)

# GCC's built-in gcov data is collected with the repository-provided LCOV.
# This is visibility only: no arbitrary percentage threshold is imposed.
validation-coverage: build
	rm -rf $(BUILD_DIR)/coverage evidence/coverage
	mkdir -p $(BUILD_DIR)/coverage evidence/coverage
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) -std=c++17 -O0 -g -Wall -Wextra -Werror -pedantic --coverage $(PRODUCT_FLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_SOURCES) tests/cpp/test_main.cpp -o $(BUILD_DIR)/coverage/cpp_tests
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) -std=c++17 -O0 -g -Wall -Wextra -Werror -pedantic --coverage $(PRODUCT_FLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_SOURCES) tests/cpp/master_validation.cpp -o $(BUILD_DIR)/coverage/master_validation
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) -std=c++17 -O0 -g -Wall -Wextra -Werror -pedantic --coverage $(PRODUCT_FLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_SOURCES) tests/cpp/fota_host_validation.cpp -o $(BUILD_DIR)/coverage/fota_host_validation
	$(BUILD_DIR)/coverage/cpp_tests
	$(BUILD_DIR)/coverage/master_validation
	$(BUILD_DIR)/coverage/fota_host_validation
	lcov --capture --directory $(BUILD_DIR)/coverage --output-file $(BUILD_DIR)/coverage/all.info --rc branch_coverage=1 --ignore-errors mismatch,inconsistent
	lcov --extract $(BUILD_DIR)/coverage/all.info '*/firmware/*' '*/shared/*' --output-file evidence/coverage/coverage.info --rc branch_coverage=1 --ignore-errors unused
	genhtml evidence/coverage/coverage.info --output-directory evidence/coverage/html --branch-coverage --quiet
	python3 validation/coverage_report.py

# Production completion coverage shares the real journal/provider migration fixture.
.PHONY: hub-backend-completion-host-test
hub-backend-completion-host-test: hub-journal-migration-host-test

.PHONY: hub-runtime-checkpoint-host-test
.PHONY: hub-storage-correctness-host-test
GS148_BINARY ?= $(BUILD_DIR)/hub_storage_correctness_validation
GS148_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp firmware/hub/target/esp32/nvs_durable_key_codec.cpp firmware/hub/commissioning/registry/registry_persistence.cpp firmware/common/security/runtime_frame_security.cpp firmware/common/security/rejoin_protocol.cpp firmware/node/storage/node_recovery_persistence.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS148_HOST_SOURCES))
# Opt-in host allocator integration against the same pinned component as S3.
GS148_LITTLEFS_DIR ?= firmware/hub/target/esp32s3/idf/managed_components/joltwallet__littlefs/src/littlefs
ifeq ($(GS148_LITTLEFS),1)
GS148_LITTLEFS_FLAGS := -DGS148_REAL_LITTLEFS -I$(GS148_LITTLEFS_DIR)
GS148_LITTLEFS_OBJECTS := $(BUILD_DIR)/gs148_lfs.o $(BUILD_DIR)/gs148_lfs_util.o
.PHONY: gs148-littlefs-objects
gs148-littlefs-objects: build
	python3 scripts/host_build_profile.py --build-executable -- $(CC) $(HOST_TOOLCHAIN_GUARD) -std=c99 -O2 $(filter -fsanitize=% -fno-omit-frame-pointer,$(CXXFLAGS)) -I$(GS148_LITTLEFS_DIR) -c $(GS148_LITTLEFS_DIR)/lfs.c -o $(BUILD_DIR)/gs148_lfs.o
	python3 scripts/host_build_profile.py --build-executable -- $(CC) $(HOST_TOOLCHAIN_GUARD) -std=c99 -O2 $(filter -fsanitize=% -fno-omit-frame-pointer,$(CXXFLAGS)) -I$(GS148_LITTLEFS_DIR) -c $(GS148_LITTLEFS_DIR)/lfs_util.c -o $(BUILD_DIR)/gs148_lfs_util.o
hub-storage-correctness-host-test: gs148-littlefs-objects
endif
hub-storage-correctness-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS148_HOST_SOURCES))
ifeq ($(GS148_LITTLEFS),1)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS148_HOST_SOURCES)) $(GS148_LITTLEFS_FLAGS) tests/cpp/hub_storage_correctness_validation.cpp $(GS148_LITTLEFS_OBJECTS) -lcrypto -o $(GS148_BINARY)
	$(GS148_BINARY) $(GS148_CASE)
else
hub-storage-correctness-host-test: $(call host_objects,tests/cpp/hub_storage_correctness_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(GS148_BINARY) "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS148_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_storage_correctness_validation.cpp) -lcrypto
	$(GS148_BINARY) $(GS148_CASE)
endif

# Historical source snapshots are build inputs, never a development worktree.
.PHONY: hub-first-event-reader-host-test hub-first-event-projection-host-test
$(BUILD_DIR)/gs148_fixed_reader: $(CPP_OBJECTS) $(call host_objects,$(GS148_HOST_SOURCES)) tests/cpp/hub_first_event_reader_validation.cpp tests/cpp/hub_first_event_recovery_cases.inc tests/cpp/hub_runtime_checkpoint_validation.cpp tests/cpp/hub_segmented_outbox_runtime_validation.cpp firmware/hub/storage/native_recovery_policy.hpp firmware/hub/storage/legacy_transition.hpp force-host-link-check
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS148_HOST_SOURCES)) tests/cpp/hub_first_event_reader_validation.cpp -lcrypto -o "$@"
hub-first-event-reader-host-test: $(BUILD_DIR)/gs148_fixed_reader
	python3 scripts/gs148_reader_compatibility.py
hub-first-event-projection-host-test: $(BUILD_DIR)/gs148_fixed_reader
	$(BUILD_DIR)/gs148_fixed_reader projection $(BUILD_DIR)/gs148_projection_node.json $(BUILD_DIR)/gs148_projection_cloud.json
	PYTHONPATH=backend:. python3 tests/python/run_gs148_first_event_projection.py --requests $(BUILD_DIR)/gs148_projection_cloud.json

.PHONY: hub-storage-correctness-sanitize
hub-storage-correctness-sanitize:
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(MAKE) hub-storage-correctness-host-test GS148_CASE=all GS148_BINARY=$(BUILD_DIR)/hub_storage_correctness_sanitized CXXFLAGS='-std=c++17 -O1 -g1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer'
	@echo "GS148 STORAGE SANITIZERS PASS"

GS116_HUB_RUNTIME_CHECKPOINT_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_RUNTIME_CHECKPOINT_HOST_TEST_HOST_SOURCES))
HUB_CHECKPOINT_TEST_BINARY ?= $(BUILD_DIR)/hub_runtime_checkpoint_validation
hub-runtime-checkpoint-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_RUNTIME_CHECKPOINT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(HUB_CHECKPOINT_TEST_BINARY) "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_RUNTIME_CHECKPOINT_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp) -pthread -lcrypto
	case "$(HUB_CHECKPOINT_TEST_BINARY)" in /*) checkpoint_binary="$(HUB_CHECKPOINT_TEST_BINARY)" ;; *) checkpoint_binary="./$(HUB_CHECKPOINT_TEST_BINARY)" ;; esac; \
		"$$checkpoint_binary" $(HUB_CHECKPOINT_TEST_ARGS)

.PHONY: hub-identity-compaction-host-test
GS116_HUB_IDENTITY_COMPACTION_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_IDENTITY_COMPACTION_HOST_TEST_HOST_SOURCES))
hub-identity-compaction-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_IDENTITY_COMPACTION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_identity_compaction_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_IDENTITY_COMPACTION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_identity_compaction_validation --identity-generation

.PHONY: hub-incremental-completion-host-test
GS116_HUB_INCREMENTAL_COMPLETION_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_INCREMENTAL_COMPLETION_HOST_TEST_HOST_SOURCES))
hub-incremental-completion-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_INCREMENTAL_COMPLETION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/hub_incremental_completion_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_INCREMENTAL_COMPLETION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_runtime_checkpoint_validation.cpp) -lcrypto
	$(BUILD_DIR)/hub_incremental_completion_validation --incremental-completion

MIXED_BODY_TEST_BINARY ?= $(BUILD_DIR)/hub_mixed_body_compaction_validation
.PHONY: hub-mixed-body-compaction-host-test
GS116_HUB_MIXED_BODY_COMPACTION_HOST_TEST_HOST_SOURCES := firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_HUB_MIXED_BODY_COMPACTION_HOST_TEST_HOST_SOURCES))
hub-mixed-body-compaction-host-test: build $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_MIXED_BODY_COMPACTION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_mixed_body_compaction_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(MIXED_BODY_TEST_BINARY) "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_HUB_MIXED_BODY_COMPACTION_HOST_TEST_HOST_SOURCES)) $(call host_objects,tests/cpp/hub_mixed_body_compaction_validation.cpp) -lcrypto
	$(MIXED_BODY_TEST_BINARY)

P2D_TEST_BINARY ?= $(BUILD_DIR)/p2d_cloud_contract_validation
.PHONY: p2d-cloud-contract-host-test
GS116_P2D_CLOUD_CONTRACT_HOST_TEST_HOST_SOURCES := firmware/hub/cloud_sync/http_backend_transport.cpp firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp
HOST_TEST_OBJECTS += $(call host_objects,$(GS116_P2D_CLOUD_CONTRACT_HOST_TEST_HOST_SOURCES))
p2d-cloud-contract-host-test: $(P2D_TEST_BINARY)
	$(P2D_TEST_BINARY)

$(P2D_TEST_BINARY): $(CPP_OBJECTS) $(call host_objects,$(GS116_P2D_CLOUD_CONTRACT_HOST_TEST_HOST_SOURCES)) tests/cpp/p2d_cloud_contract_validation.cpp force-host-link-check | build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,$(GS116_P2D_CLOUD_CONTRACT_HOST_TEST_HOST_SOURCES)) tests/cpp/p2d_cloud_contract_validation.cpp -lcrypto -o "$@"

CLOUDSYNC_MTLS_ADAPTER_BINARY ?= $(BUILD_DIR)/cloudsync_mtls_adapter_validation
GS40_TESTONLY_MTLS_ADAPTER_BINARY ?= $(BUILD_DIR)/gs40_testonly_mtls_adapter_validation
.PHONY: cloud-trust-provider-test
CLOUD_TRUST_PROVIDER_BINARY ?= $(BUILD_DIR)/cloud_trust_provider_validation
$(CLOUD_TRUST_PROVIDER_BINARY): $(CPP_OBJECTS) $(call host_objects,firmware/common/security/runtime_frame_security.cpp) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES)) firmware/hub/target/esp32s3/cloud_trust_provider.cpp firmware/hub/target/esp32s3/gs40_test_only_bootstrap.cpp firmware/hub/target/esp32s3/gs40_test_only_bootstrap.hpp firmware/hub/target/esp32s3/cloud_trust_provider.hpp firmware/hub/target/esp32s3/https_backend_channel.hpp firmware/hub/cloud_sync/cloud_sync.hpp tests/cpp/cloud_trust_provider_validation.cpp force-host-link-check | build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -DGS_CLOUD_TRUST_TEST_ONLY_FIXTURE=1 -DGS40_TEST_ONLY_CLOUDSYNC_BUILD=1 -pthread $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(call host_objects,firmware/common/security/runtime_frame_security.cpp) $(call host_objects,$(GS116_CPP_TEST_HOST_SOURCES)) firmware/hub/target/esp32s3/cloud_trust_provider.cpp firmware/hub/target/esp32s3/gs40_test_only_bootstrap.cpp tests/cpp/cloud_trust_provider_validation.cpp -lcrypto -o "$@"

cloud-trust-provider-test: $(CLOUD_TRUST_PROVIDER_BINARY)
	$(CLOUD_TRUST_PROVIDER_BINARY)

.PHONY: cloudsync-security-ut cloudsync-security-sim-hil cloudsync-mtls-integration-test
$(CLOUDSYNC_MTLS_ADAPTER_BINARY): firmware/hub/target/esp32s3/https_backend_channel.cpp firmware/hub/target/esp32s3/https_backend_channel.hpp tests/cpp/cloudsync_mtls_adapter_validation.cpp tests/cpp/p2d_idf_fake/esp_http_client.h | build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -DCONFIG_ESP_TLS_USE_DS_PERIPHERAL=1 $(INCLUDES) -Itests/cpp/p2d_idf_fake firmware/hub/target/esp32s3/https_backend_channel.cpp tests/cpp/cloudsync_mtls_adapter_validation.cpp -o $@

$(GS40_TESTONLY_MTLS_ADAPTER_BINARY): firmware/hub/target/esp32s3/https_backend_channel.cpp firmware/hub/target/esp32s3/https_backend_channel.hpp tests/cpp/cloudsync_mtls_adapter_validation.cpp tests/cpp/p2d_idf_fake/esp_http_client.h | build
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -DGS40_TEST_ONLY_CLOUDSYNC_BUILD=1 $(INCLUDES) -Itests/cpp/p2d_idf_fake firmware/hub/target/esp32s3/https_backend_channel.cpp tests/cpp/cloudsync_mtls_adapter_validation.cpp -o $@

cloudsync-security-ut: $(CLOUDSYNC_MTLS_ADAPTER_BINARY) $(GS40_TESTONLY_MTLS_ADAPTER_BINARY) $(CLOUD_TRUST_PROVIDER_BINARY)
	$(CLOUDSYNC_MTLS_ADAPTER_BINARY)
	$(GS40_TESTONLY_MTLS_ADAPTER_BINARY)
	$(CLOUD_TRUST_PROVIDER_BINARY)
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/support -p 'test_cloudsync_security.py' -v
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/support -p 'test_gs68_gs40_identity_time_e2e.py' -v
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/python -p 'test_gs168_pilot_issuer.py' -v
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/python -p 'test_node_health_status.py' -v

cloudsync-security-sim-hil:
	PYTHONPATH=backend:. python3 tests/support/cloudsync_mtls_sim_hil.py

cloudsync-mtls-integration-test: $(P2D_TEST_BINARY)
	PYTHONPATH=backend:. python3 tests/support/cloudsync_mtls_sim_hil.py --integration-only

.PHONY: gs148-cloud-worker-api-integration-host-test
gs148-cloud-worker-api-integration-host-test: p2d-cloud-contract-host-test
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/python -p 'test_p2d_cloud_contract.py' -k worker_api_registered -v

P2D_HTTPS_TEST_BINARY ?= $(BUILD_DIR)/p2d_https_channel_validation
.PHONY: p2d-https-channel-host-test
p2d-https-channel-host-test: build $(CPP_OBJECTS)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) -Itests/cpp/p2d_idf_fake $(CPP_OBJECTS) firmware/hub/cloud_sync/http_backend_transport.cpp firmware/hub/target/esp32s3/https_backend_channel.cpp firmware/hub/storage/durable_event_outbox.cpp firmware/hub/storage/outbox_journal_backend.cpp tests/support/host/security/openssl_commissioning_crypto.cpp tests/cpp/p2d_https_channel_validation.cpp -lcrypto -o $(P2D_HTTPS_TEST_BINARY)
	$(P2D_HTTPS_TEST_BINARY)


# GS-130 permanent production boundary and portable PSA regressions.
.PHONY: feature-boundary-host-test factory-node-reset-host-test
FEATURE_BOUNDARY_OBJECTS := $(call host_objects,firmware/hub/storage/durable_event_outbox.cpp)
FEATURE_BOUNDARY_BINARY ?= $(BUILD_DIR)/feature_boundary_validation
HOST_TEST_OBJECTS += $(FEATURE_BOUNDARY_OBJECTS)
feature-boundary-host-test: build $(CPP_OBJECTS) $(FEATURE_BOUNDARY_OBJECTS) $(call host_objects,tests/cpp/feature_boundary_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(FEATURE_BOUNDARY_BINARY) "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(CPP_OBJECTS) $(FEATURE_BOUNDARY_OBJECTS) $(call host_objects,tests/cpp/feature_boundary_validation.cpp)
	$(FEATURE_BOUNDARY_BINARY) $(FEATURE_BOUNDARY_CASE)

factory-node-reset-host-test:
	python3 scripts/build_portable_psa_reset.py

.PHONY: feature-coverage-test
feature-coverage-test:
	python3 scripts/check_feature_traceability.py
	PYTHONPATH=backend:. python3 -m unittest discover -s tests/python -p test_feature_traceability.py -v

.PHONY: board-stack-e2e-host-test validation-board-e2e
BOARD_E2E_SOURCES := $(sort $(CPP_SOURCES) $(GS116_MULTINODE_HOST_TEST_HOST_SOURCES) $(GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES) firmware/hub/storage/outbox_journal_backend.cpp firmware/node/lifecycle/fota/boot_health_gate.cpp)
BOARD_E2E_OBJECTS := $(call host_objects,$(BOARD_E2E_SOURCES))
HOST_TEST_OBJECTS += $(BOARD_E2E_OBJECTS)
board-stack-e2e-host-test: build $(BOARD_E2E_OBJECTS) $(call host_objects,tests/cpp/board_stack_e2e_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/board_stack_e2e_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(BOARD_E2E_OBJECTS) $(call host_objects,tests/cpp/board_stack_e2e_validation.cpp) -lcrypto
	$(BUILD_DIR)/board_stack_e2e_validation
validation-board-e2e:
	python3 validation/component_gate.py --suite board-e2e $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS) $(VALIDATION_RECEIPTS)

.PHONY: gs178-host-build gs178-software-e2e gs179-postgres-e2e
gs178-host-build: build $(BOARD_E2E_OBJECTS)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) -DGS40_TEST_ONLY_CLOUDSYNC_BUILD=1 -Itests/cpp/p2d_idf_fake \
		$(BOARD_E2E_OBJECTS) firmware/hub/target/esp32s3/cloud_trust_provider.cpp \
		firmware/hub/target/esp32s3/gs40_test_only_bootstrap.cpp \
		firmware/hub/target/esp32s3/https_backend_channel.cpp firmware/hub/cloud_sync/http_backend_transport.cpp \
		tests/support/host/gs178_https_sdk.cpp tests/support/host/simulator/gs178.cpp \
		-lssl -lcrypto -o $(BUILD_DIR)/gs178_product_host
gs178-software-e2e: gs178-host-build
	PYTHONPATH=backend:tools/hil:tools/factory:tests/support:parivar_saathi_android_app/server python3 -m unittest discover -s tests/integration -p 'test_gs178*.py' -v
gs179-postgres-e2e: gs178-host-build
	@test -n "$${GS179_TEST_POSTGRES_DSN:-}" || (echo "GS179_TEST_POSTGRES_DSN must identify an isolated local PostgreSQL database"; exit 2)
	GS179_TEST_POSTGRES_ONLY=1 PYTHONPATH=backend:tools/hil:tools/factory:tests/support:parivar_saathi_android_app/server:$${PYTHONPATH:-} python3 tests/integration/run_gs179_postgres_e2e.py

.PHONY: validation-p0-e2e validation-board-hil validation-motion-hil gs130-hil-runner-test gs68-node-diag-protocol-host-test p0-product-e2e
P0_BOARD_E2E_SOURCES := $(sort $(CPP_SOURCES) $(GS116_MULTINODE_HOST_TEST_HOST_SOURCES) $(GS116_SECURE_FOTA_ADAPTER_HOST_TEST_HOST_SOURCES) firmware/hub/storage/outbox_journal_backend.cpp firmware/node/lifecycle/fota/boot_health_gate.cpp)
P0_BOARD_E2E_OBJECTS := $(call host_objects,$(P0_BOARD_E2E_SOURCES))
HOST_TEST_OBJECTS += $(P0_BOARD_E2E_OBJECTS)
p0-board-stack-event-host-test: build $(P0_BOARD_E2E_OBJECTS) tests/cpp/board_stack_e2e_validation.cpp $(call host_objects,tests/cpp/board_stack_e2e_validation.cpp)
	python3 scripts/host_build_profile.py --link-objects $(BUILD_DIR)/p0_board_stack_e2e_validation "$(HOST_BUILD_PROFILE)" -- $(HOST_CXX) $(CXXFLAGS) $(TRACE_FLAGS) $(INCLUDES) $(P0_BOARD_E2E_OBJECTS) $(call host_objects,tests/cpp/board_stack_e2e_validation.cpp) -lcrypto
	$(BUILD_DIR)/p0_board_stack_e2e_validation --emit-p0-event $(BUILD_DIR)/p0_product_event.json $(BUILD_DIR)/p0_cloud_sync_request.json

p0-product-e2e: p0-board-stack-event-host-test p2d-cloud-contract-host-test hub-ownership-lifecycle-host-test
	PYTHONPATH=backend:. python3 -m unittest tests.python.test_p0_e2e_selection -v
	PYTHONPATH=backend:. python3 -m unittest tests.python.test_durable_api -v
	PYTHONPATH=backend:. python3 -m unittest tests.python.test_durable_event_commit -v
	PYTHONPATH=backend:. python3 -m unittest tests.python.test_p2d_cloud_contract -v
	python3 validation/check_p0_e2e_scenarios.py
	PYTHONPATH=backend:. python3 tests/python/run_full_product_p0_e2e.py --event $(BUILD_DIR)/p0_product_event.json --cloud-request $(BUILD_DIR)/p0_cloud_sync_request.json --report $(BUILD_DIR)/p0_product_e2e_report.json $(if $(strip $(P0_SCENARIOS)),--scenarios=$(P0_SCENARIOS),)

validation-p0-e2e:
	python3 validation/component_gate.py --suite p0-e2e $(VALIDATION_PHASE_ARGS) $(VALIDATION_FRESH_ARGS) $(VALIDATION_RECEIPTS)

gs130-hil-runner-test: gs68-node-diag-protocol-host-test
	PYTHONPATH=tools/hil python3 -m unittest discover -s tools/hil -p 'test_*_runners.py' -v

gs68-node-diag-protocol-host-test:
	python3 scripts/test_gs68_diag_protocol_host.py

# Isolated TEST_ONLY S3 diagnostic image. This target runs build+size only.
gs68-cloudsync-diagnostic-build:
	python3 scripts/build_gs68_cloudsync_diagnostic.py

gs68-cloudsync-c3-diagnostic-build:
	python3 scripts/build_gs68_cloudsync_c3_diagnostic.py

# GS-68 defaults to a local-only report. Physical execution is opt-in and checks
# fixture/source/image/profile/backend authorization before exact by-id serial use.
# The current diagnostic target has no approved DS identity and reports BLOCKED.
# This target remains outside all unattended GS-116 software gates.
validation-cloudsync-hil:
	PYTHONPATH=tools/hil python3 tools/hil/gs68_cloudsync_hil.py $(GS68_HIL_ARGS)

validation-board-hil:
	python3 tools/hil/gs130_board_hil.py $(HIL_ARGS)

validation-motion-hil:
	python3 tools/hil/gs130_motion_hil.py $(HIL_ARGS)

s3-fixture-commissioning-test:
	python3 -m unittest tests.python.test_s3_fixture_commissioning -v

c8-ack-drop-gate-host-test:
	mkdir -p $(BUILD_DIR)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -pthread -I. tests/cpp/c8_ack_drop_gate_validation.cpp -o $(BUILD_DIR)/c8_ack_drop_gate_validation
	$(BUILD_DIR)/c8_ack_drop_gate_validation

c8-ack-hold-gate-host-test:
	mkdir -p $(BUILD_DIR)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) -pthread -I. tests/cpp/c8_ack_hold_gate_validation.cpp -o $(BUILD_DIR)/c8_ack_hold_gate_validation
	$(BUILD_DIR)/c8_ack_hold_gate_validation

# Builds a standalone S3 fixture-profile RPF diagnostic app only. The IDF build
# also emits a full-device bundle, which is expressly not authorized to flash.
gs114-s3-rpf-diagnostic-build:
	python3 scripts/build_gs114_fixture_pair.py --s3-rpf-diagnostic

# P8-only S3 build against the exact installed C3 app; never builds or flashes C3.
gs114-s3-c8-p8-build:
	test -n "$(GS114_C3_APP)" || (echo "Set GS114_C3_APP to the installed C3 app binary"; exit 2)
	test -n "$(GS114_C3_SHA256)" || (echo "Set GS114_C3_SHA256 to its verified SHA-256"; exit 2)
	python3 scripts/build_gs114_fixture_pair.py --s3-c8-p8-ack-drop --s3-node-firmware-asset "$(GS114_C3_APP)" --expected-node-sha256 "$(GS114_C3_SHA256)"

# P9-A source-only S3 build against the exact verified C3 image. No board access.
gs114-s3-c8-p9-build:
	test -n "$(GS114_C3_APP)" || (echo "Set GS114_C3_APP to the verified C3 app binary"; exit 2)
	test -n "$(GS114_C3_SHA256)" || (echo "Set GS114_C3_SHA256 to its verified SHA-256"; exit 2)
	python3 scripts/build_gs114_fixture_pair.py --s3-c8-p9-ack-hold --s3-node-firmware-asset "$(GS114_C3_APP)" --expected-node-sha256 "$(GS114_C3_SHA256)"

# Source-matched P9-A Node+Hub candidates with test-only Node ACK-wait trace.
# This compiles and embeds both apps; it does not access or flash a board.
gs114-c3-s3-c8-p9-build:
	python3 scripts/build_gs114_fixture_pair.py --s3-c8-p9-ack-hold
# All cached production objects retain generated-header and source/header dependencies.
HOST_TEST_OBJECTS := $(sort $(HOST_TEST_OBJECTS) $(HOST_AUTO_OBJECTS))
$(HOST_TEST_OBJECTS): | $(BUILD_DIR)/gs40_generated/gs/node_health_config.hpp
-include $(HOST_TEST_OBJECTS:.o=.d)

HOST_STALE_OBJECTS := $(shell python3 scripts/host_build_profile.py --stale-objects "$(HOST_BUILD_SOURCE_GUARD)" $(sort $(CPP_OBJECTS) $(CPP_EXTRA_OBJECTS) $(HOST_TEST_OBJECTS)))
ifneq ($(firstword $(HOST_STALE_OBJECTS)),ok)
$(error Cannot verify host cached object dependencies)
endif
.PHONY: force-stale-host-objects
$(foreach object,$(wordlist 2,$(words $(HOST_STALE_OBJECTS)),$(HOST_STALE_OBJECTS)),$(eval $(object): force-stale-host-objects))

.PHONY: force-host-link-check
force-host-link-check:

# Explicit PowerShell production-function mocks; no task/network/board mutation.
.PHONY: gs179-physical-session-offline-test
gs179-physical-session-offline-test:
	python3 tests/windows/gs179_physical_session_test.py

# GS-D029 synthetic design oracle only; not production recovery qualification.
.PHONY: gs117-recovery-contract-model-host-test
gs117-recovery-contract-model-host-test:
	mkdir -p $(BUILD_DIR)
	python3 scripts/host_build_profile.py --build-executable -- $(HOST_CXX) $(CXXFLAGS) tests/cpp/gs117_recovery_contract_model.cpp -o $(BUILD_DIR)/gs117_recovery_contract_model
	$(BUILD_DIR)/gs117_recovery_contract_model

endif
