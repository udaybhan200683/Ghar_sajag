#include "https_backend_channel.hpp"
#include "esp_http_client.h"
#include "esp_timer.h"
#include <utility>
#include <string_view>
#if defined(ESP_PLATFORM)
#include "esp_log.h"
#include "esp_tls_errors.h"
#include "psa/crypto.h"
#include <sys/time.h>
#include <time.h>
#endif

#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD && \
    CONFIG_ESP_TLS_USE_DS_PERIPHERAL
#error "GS-40 TEST_ONLY software-key profile must disable ESP-TLS DS mode"
#endif

namespace gs::hub::target {
namespace {
#ifdef ESP_PLATFORM
template<class Bytes>
std::string request_hex(const Bytes& bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (auto byte : bytes) {
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
    return out;
}

bool request_sha256(const std::string& text, security::Key32& digest) {
    std::size_t length = 0;
    return psa_hash_compute(PSA_ALG_SHA_256,
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size(),
        digest.data(), digest.size(), &length) == PSA_SUCCESS && length == digest.size();
}
#endif
bool home_route(const std::string& path, std::string_view suffix) {
    constexpr std::string_view prefix = "/v1/homes/";
    if (path.size() <= prefix.size() + suffix.size() ||
        path.compare(0, prefix.size(), prefix) != 0 ||
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) != 0)
        return false;
    const auto home_end = path.size() - suffix.size();
    const auto home_size = home_end - prefix.size();
    if (home_size == 0 || home_size > 80) return false;
    for (std::size_t index = prefix.size(); index < home_end; ++index) {
        const unsigned char ch = static_cast<unsigned char>(path[index]);
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
    }
    return true;
}

bool valid_cloud_identity_reference(const CloudTlsIdentity& identity) {
    if (identity.permanent_hub_id.empty() || identity.permanent_hub_id.size() > 64 ||
        identity.credential_generation == 0 ||
        identity.certificate_fingerprint_sha256.size() != 64) return false;
    for (const auto ch : identity.certificate_fingerprint_sha256) {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    }
    return true;
}
}

HttpsBackendChannel::HttpsBackendChannel(std::string origin, std::string trusted_ca,
                                         std::string authorization)
    : origin_(std::move(origin)), trusted_ca_(std::move(trusted_ca)),
      authorization_(std::move(authorization)) {}
HttpsBackendChannel::HttpsBackendChannel(std::string origin, std::string trusted_ca,
                                         CloudTlsIdentityProvider& cloud_identity)
    : origin_(std::move(origin)), trusted_ca_(std::move(trusted_ca)),
      cloud_identity_(&cloud_identity) {}
HttpsBackendChannel::~HttpsBackendChannel() {
    volatile char* secret = authorization_.data();
    for (std::size_t i = 0; i < authorization_.size(); ++i) secret[i] = 0;
}
HttpsBackendChannel::HttpsBackendChannel(std::string origin, std::string trusted_ca,
                                         SignedHubIdentity& identity)
    : origin_(std::move(origin)), trusted_ca_(std::move(trusted_ca)), signed_identity_(&identity) {}
BackendHttpResponse HttpsBackendChannel::post(const std::string& path, const std::string& body) {
    return request(path, body, false);
}
BackendHttpResponse HttpsBackendChannel::get(const std::string& path) {
    if (signed_identity_ != nullptr) return request(path, {}, true);
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    return request(path, {}, true);
#else
    (void)path;
    return {};
#endif
}
BackendHttpResponse HttpsBackendChannel::request(const std::string& path,
                                                   const std::string& body,
                                                   bool get_request) {
    BackendHttpResponse result;
    const auto signed_utc = signed_identity_ && signed_identity_->trusted_utc_seconds
        ? signed_identity_->trusted_utc_seconds() : 0;
    if (signed_identity_ && signed_utc <= 0) return result;
    const auto started = esp_timer_get_time();
    auto deadline = started + 5000000;
#if defined(ESP_PLATFORM) && defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    struct RequestTiming {
        const BackendHttpResponse& response;
        std::int64_t started;
        const std::int64_t& deadline;
        ~RequestTiming() {
            const auto now = esp_timer_get_time();
            ESP_LOGI("gs_https", "TEST_ONLY request elapsed_ms=%lld status=%d attempted=%d authenticated=%d complete=%d deadline_exceeded=%d",
                     static_cast<long long>((now - started) / 1000), response.status,
                     response.network_attempted, response.server_authenticated,
                     response.message_complete, now >= deadline);
        }
    } timing{result, started, deadline};
#endif
    CloudTlsIdentity identity;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    bool test_only_software_identity = false;
#else
    [[maybe_unused]] constexpr bool test_only_software_identity = false;
#endif
    if (cloud_identity_ != nullptr) {
        if (!cloud_identity_->current_identity(identity)) return result;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        if (!identity.permits_test_route(path, get_request)) return result;
        test_only_software_identity = identity.test_only_software_identity &&
            identity.ds_context == nullptr &&
            !identity.test_only_client_private_key_pem.empty();
#endif
        if (
            identity.purpose != CloudTlsIdentity::Purpose::CloudTlsClient ||
            identity.rsa_bits != 3072 ||
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
            (!test_only_software_identity && identity.ds_context == nullptr) ||
            (test_only_software_identity &&
             (identity.ds_context != nullptr ||
              identity.test_only_client_private_key_pem.empty())) ||
#else
            identity.ds_context == nullptr ||
#endif
            identity.trusted_utc_seconds <= 0 ||
            identity.trusted_monotonic_ms <= 0 ||
            identity.trusted_time_boot_generation == 0 ||
            !valid_cloud_identity_reference(identity) ||
            identity.client_certificate_pem.empty() ||
            identity.client_certificate_pem.size() > 8192 ||
            identity.client_certificate_pem.find("-----BEGIN CERTIFICATE-----") != 0 ||
            !authorization_.empty()) return result;
#if !CONFIG_ESP_TLS_USE_DS_PERIPHERAL
#if !defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) || !GS40_TEST_ONLY_CLOUDSYNC_BUILD
        // The SDK must be built with DS-backed ESP-TLS. Never fall back to a
        // software key, commissioning key or bearer authorization.
        return result;
#else
        if (!test_only_software_identity) return result;
#endif
#endif
#if CONFIG_ESP_TLS_USE_DS_PERIPHERAL
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (test_only_software_identity) return result;
#endif
#else
#if !defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) || !GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (cloud_identity_ != nullptr) return result;
#else
    if (!test_only_software_identity) return result;
#endif
#endif
    }
    // RSA-3072 software signing on the isolated development target can exceed
    // the production DS-backed request budget. Keep a finite total deadline;
    // ownership, trusted time, lease validity and TLS checks remain independent.
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (test_only_software_identity) deadline = started + 30000000;
#endif
    // A fixed HTTPS origin; no userinfo, fragments, queries, redirects or paths.
    const bool ordinary_home_post_path = !get_request &&
        (home_route(path, "/events") || home_route(path, "/node-health") ||
         home_route(path, "/hub-rule-decisions"));
    bool test_configuration_path = false;
    bool test_configuration_ack_path = false;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    const bool test_identity_ready = cloud_identity_ != nullptr && test_only_software_identity;
    test_configuration_path = get_request && test_identity_ready &&
        home_route(path, "/config/desired");
    test_configuration_ack_path = !get_request && test_identity_ready &&
        home_route(path, "/config/applied");
    const bool test_authority_path = path == "/v1/test/authority/refresh" &&
        test_identity_ready && !get_request;
#else
    constexpr bool test_authority_path = false;
#endif
    if (origin_.compare(0, 8, "https://") != 0 || origin_.size() > 256 ||
        origin_.size() == 8 || origin_.find_first_of("/@?#\r\n", 8) != std::string::npos ||
        trusted_ca_.empty() || trusted_ca_.size() > 8192 ||
        (cloud_identity_ == nullptr && signed_identity_ == nullptr && authorization_.empty()) ||
        authorization_.size() > 1024 || authorization_.find_first_of("\r\n") != std::string::npos ||
        (!ordinary_home_post_path && !test_authority_path &&
         !(signed_identity_ && home_route(path, get_request ? "/config/desired" : "/config/applied")) &&
         !test_configuration_path && !test_configuration_ack_path) ||
        (get_request && !test_configuration_path && !signed_identity_) || path.size() > 128 ||
        (get_request ? !body.empty() : body.empty()) ||
        body.size() > HttpBackendTransport::kMaximumRequestBytes) return result;
#if defined(ESP_PLATFORM)
    if (cloud_identity_ != nullptr || signed_identity_ != nullptr) {
        // ESP-TLS validates X.509 validity using the system clock. Set that
        // clock only from the provider's authenticated snapshot; unauthenticated
        // SNTP/wall-clock values never establish readiness or this TLS time.
        const auto utc = signed_identity_ ? signed_utc : identity.trusted_utc_seconds;
        const auto trusted_time = static_cast<time_t>(utc);
        if (trusted_time <= 0 ||
            static_cast<std::int64_t>(trusted_time) != utc)
            return result;
        timeval tv{};
        tv.tv_sec = trusted_time;
        tv.tv_usec = 0;
        if (settimeofday(&tv, nullptr) != 0) return result;
    }
#endif
    const auto url = origin_ + path;
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.cert_pem = trusted_ca_.c_str();
    config.transport_type = HTTP_TRANSPORT_OVER_SSL;
    config.skip_cert_common_name_check = false;
    config.disable_auto_redirect = true;
    config.timeout_ms = 3000;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (test_only_software_identity) config.timeout_ms = 15000;
#endif
    config.buffer_size = 1024;
    config.buffer_size_tx = 1024;
    config.method = get_request ? HTTP_METHOD_GET : HTTP_METHOD_POST;
#if CONFIG_ESP_TLS_USE_DS_PERIPHERAL
    if (cloud_identity_ != nullptr && !test_only_software_identity) {
        // Candidate profile exercised by the host mTLS integration and current
        // ESP-IDF 6.0.3 S3 build. Production TLS-profile approval is still pending.
        config.tls_version = ESP_HTTP_CLIENT_TLS_VER_TLS_1_2;
        config.client_cert_pem = identity.client_certificate_pem.c_str();
        config.ds_data = identity.ds_context;
    }
#endif
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    if (test_only_software_identity) {
        config.tls_version = ESP_HTTP_CLIENT_TLS_VER_TLS_1_2;
        config.client_cert_pem = identity.client_certificate_pem.c_str();
        config.client_key_pem = identity.test_only_client_private_key_pem.c_str();
    }
#endif
    auto client = esp_http_client_init(&config);
    if (client == nullptr) return result;
    struct Cleanup {
        esp_http_client_handle_t client;
        ~Cleanup() { esp_http_client_close(client); esp_http_client_cleanup(client); }
    } cleanup{client};
    if (signed_identity_ != nullptr) {
#ifdef ESP_PLATFORM
        auto& s = *signed_identity_;
        if (!home_route("/v1/homes/" + s.home + "/events", "/events") ||
            !home_route("/v1/homes/" + s.hub + "/events", "/events") ||
            path.compare(0, s.home.size() + 11, "/v1/homes/" + s.home + "/") != 0 ||
            s.epoch == 0) return result;
        security::Key32 body_hash{}, digest{}, nonce{};
        security::P256PublicKey key{};
        security::P256Signature signature{};
        if (!request_sha256(body, body_hash) ||
            psa_generate_random(nonce.data(), nonce.size()) != PSA_SUCCESS ||
            !s.signer.public_key(s.key_reference, key)) return result;
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        const std::string environment = "TEST_ONLY";
#else
        const std::string environment = "COMMERCIAL";
#endif
        const auto epoch = std::to_string(s.epoch);
        const auto timestamp = std::to_string(signed_utc);
        const auto nonce_hex = request_hex(nonce);
        const auto transcript = "GS-HUB-REQUEST-V1\n" + environment + "\n" +
            (get_request ? "GET" : "POST") + "\n" + path + "\n" + request_hex(body_hash) +
            "\n" + s.hub + "\n" + s.home + "\n" + epoch + "\n" + timestamp + "\n" + nonce_hex;
        if (!request_sha256(transcript, digest) ||
            !s.signer.sign_hash(s.key_reference, digest, signature)) return result;
        const auto key_hex = request_hex(key);
        const auto signature_hex = request_hex(signature);
        const std::pair<const char*, const std::string*> headers[] = {
            {"X-GS-Hub", &s.hub}, {"X-GS-Home", &s.home}, {"X-GS-Epoch", &epoch},
            {"X-GS-Time", &timestamp}, {"X-GS-Nonce", &nonce_hex},
            {"X-GS-Key", &key_hex}, {"X-GS-Signature", &signature_hex}};
        for (const auto& header : headers)
            if (esp_http_client_set_header(client, header.first, header.second->c_str()) != ESP_OK)
                return result;
#else
        return result;
#endif
    }
    if ((!get_request && esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK) ||
        (cloud_identity_ == nullptr && signed_identity_ == nullptr &&
         esp_http_client_set_header(client, "Authorization", authorization_.c_str()) != ESP_OK)) return result;
    result.network_attempted = true;
    if (esp_http_client_open(client, get_request ? 0 : static_cast<int>(body.size())) != ESP_OK) {
#ifdef ESP_PLATFORM
        int tls_code = 0, tls_flags = 0;
        const auto error = esp_http_client_get_and_clear_last_tls_error(client, &tls_code, &tls_flags);
        // A generic connection failure can be certificate or credential related.
        // Only explicit DNS/TCP errors with no TLS verification error qualify.
        result.temporary_transport_failure = tls_code == 0 && tls_flags == 0 &&
            (error == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME ||
             error == ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST ||
             error == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT);
#endif
        return result;
    }
    result.server_authenticated = true;
    std::size_t sent = 0;
    while (sent < body.size()) {
        if (esp_timer_get_time() >= deadline) {
            result.temporary_transport_failure = true;
            return result;
        }
        const int written = esp_http_client_write(client, body.data() + sent,
                                                  static_cast<int>(body.size() - sent));
        if (written <= 0 || static_cast<std::size_t>(written) > body.size() - sent) return result;
        sent += static_cast<std::size_t>(written);
    }
    const auto length = esp_http_client_fetch_headers(client);
    constexpr std::size_t kMaximumConfigurationResponseBytes = 16U * 1024U;
    const std::size_t response_limit = test_authority_path ? 24580U :
        ((test_configuration_path || test_configuration_ack_path ||
          (signed_identity_ && home_route(path, get_request ? "/config/desired" : "/config/applied")))
            ? kMaximumConfigurationResponseBytes : HttpBackendTransport::kMaximumResponseBytes);
    if (length < 0) {
        // Header timeout after authenticated TLS and request write is a lost
        // response, with no usable HTTP status or receipt.
        result.temporary_transport_failure = esp_timer_get_time() >= deadline;
        return result;
    }
    if (length > static_cast<std::int64_t>(response_limit)) return result;
    result.status = static_cast<unsigned>(esp_http_client_get_status_code(client));
    // open completed SSL handshake with required CA and hostname verification.
    // A later framing/read error still cannot make this a usable receipt.
    result.server_authenticated = true;
    char buffer[256];
    for (std::size_t reads = 0; reads <= response_limit; ++reads) {
        if (esp_timer_get_time() >= deadline) return result;
        const int received = esp_http_client_read(client, buffer, sizeof(buffer));
        if (received < 0) return result;
        if (received == 0) break;
        if (result.body.size() + static_cast<std::size_t>(received) > response_limit)
            return result;
        result.body.append(buffer, static_cast<std::size_t>(received));
    }
    result.message_complete = esp_timer_get_time() < deadline &&
        esp_http_client_is_complete_data_received(client);
    return result;
}
}
