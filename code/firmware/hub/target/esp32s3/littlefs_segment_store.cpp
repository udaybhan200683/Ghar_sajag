#include "littlefs_segment_store.hpp"

#include "esp_littlefs.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
#include "esp_log.h"
#endif

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace gs::hub::storage::s3 {
namespace {
constexpr char kMountPath[] = "/gsoutbox";
constexpr char kPartitionLabel[] = "gs_outbox";
constexpr char kPublicationPath[] = "/gsoutbox/head";
constexpr char kPublicationTemporaryPath[] = "/gsoutbox/head.new";
constexpr char kCompletionPath[] = "/gsoutbox/completion.log";
constexpr char kCompletionPublicationPath[] = "/gsoutbox/completion.head";
constexpr char kCompletionPublicationTemporaryPath[] = "/gsoutbox/completion.head.new";
constexpr char kLifecycleRootPath[] = "/gsoutbox/lifecycle.root";
constexpr char kLifecycleRootTemporaryPath[] = "/gsoutbox/lifecycle.root.new";
constexpr std::size_t kPathCapacity = 32;
constexpr std::size_t kPublicationMaximumBytes = 128;
constexpr std::size_t kLifecycleRootMaximumBytes = 8192;
std::uint64_t startup_now_us() { return static_cast<std::uint64_t>(esp_timer_get_time()); }
// A blocking tick, not merely taskYIELD: the idle task can execute. No watchdog
// is disabled or artificially fed. Target scheduling bounds still need measurement.
void startup_pause() { vTaskDelay(1); }
}

void LittleFsSegmentStore::begin_startup_reads() {
    transient_path_[0]='\0';startup_reads_.begin(startup_now_us());
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    startup_stat_calls_ = startup_open_calls_ = 0;
#endif
}
void LittleFsSegmentStore::recovery_cached_read() {
    startup_reads_.read_boundary(startup_pause, startup_now_us);
}
void LittleFsSegmentStore::end_startup_reads() {
    startup_reads_.end();
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
    ESP_LOGI("gs_outbox", "GS117_DEV_NATIVE_FS_READS stat_calls=%llu open_calls=%llu",
        static_cast<unsigned long long>(startup_stat_calls_),
        static_cast<unsigned long long>(startup_open_calls_));
#endif
}
void LittleFsSegmentStore::remember_terminal_read(const char* path,bool opening,int error,bool failed) {
    if(!startup_reads_.terminal_transient(error) || !failed) {
        // Do not retain an unrelated optional read failure if validation
        // proceeded past it. Only the last terminal classified error qualifies.
        if(failed || error==0)transient_path_[0]='\0';
        return;
    }
    if(std::strlen(path)>=sizeof(transient_path_)) {transient_path_[0]='\0';return;}
    std::strcpy(transient_path_,path);transient_open_=opening;
}
int LittleFsSegmentStore::read_stat(const char* path, struct stat* info) {
    const auto result=startup_reads_.read_only([&] {
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        if (startup_reads_.active()) ++startup_stat_calls_;
#endif
        return ::stat(path, info); },
        [](int value) { return value != 0; }, startup_pause, startup_now_us);
    const int error=errno;remember_terminal_read(path,false,error,result!=0);errno=error;return result;
}
std::FILE* LittleFsSegmentStore::open_read(const char* path) {
    auto* result=startup_reads_.read_only([&] {
#if defined(GS40_TEST_ONLY_CLOUDSYNC_BUILD) && GS40_TEST_ONLY_CLOUDSYNC_BUILD
        if (startup_reads_.active()) ++startup_open_calls_;
#endif
        return std::fopen(path, "rb"); },
        [](std::FILE* value) { return value == nullptr; }, startup_pause, startup_now_us);
    const int error=errno;remember_terminal_read(path,true,error,result==nullptr);errno=error;return result;
}
bool LittleFsSegmentStore::transient_dependency_resolved() const {
    if(!has_transient_dependency() || !mounted_)return false;
    if(!transient_open_) {struct stat info{};return ::stat(transient_path_,&info)==0;}
    auto* file=std::fopen(transient_path_,"rb");return file && std::fclose(file)==0;
}

LittleFsSegmentStore::~LittleFsSegmentStore() {
    if (mounted_) (void)esp_vfs_littlefs_unregister(kPartitionLabel);
}

// Bounded selected-marker observation, not recovery authority. No data/body
// scans, mutation, fallback, or selection. Length and presence are bound.
bool LittleFsSegmentStore::observe_recovery_roots(security::CommissioningCrypto& crypto,
        const security::Key32& key, RecoveryMarker& out) const {
    if (!mounted_) return false;
    struct Marker { const char* path; std::size_t cap; };
    const Marker markers[]={{kPublicationPath,kPublicationMaximumBytes},
        {kCompletionPublicationPath,kPublicationMaximumBytes},
        {kLifecycleRootPath,kLifecycleRootMaximumBytes},
        {"/gsoutbox/identity.head",256},
        {"/gsoutbox/application.head",RuntimeStateStore::maximum_checkpoint_bytes+41}};
    security::Key32 digest{};
    for (const auto& marker:markers) {
        struct stat info{};
        security::Bytes data(digest.begin(),digest.end());
        data.insert(data.end(),marker.path,marker.path+std::strlen(marker.path));
        if (::stat(marker.path,&info)!=0) {
            if(errno!=ENOENT) return false;
            data.push_back(0);
        } else {
            if(info.st_size<=0 || static_cast<std::uint64_t>(info.st_size)>marker.cap) return false;
            data.push_back(1);
            const auto size=static_cast<std::size_t>(info.st_size);
            for(unsigned shift=0;shift<32;shift+=8)
                data.push_back(static_cast<std::uint8_t>(size>>shift));
            if(!crypto.hmac_sha256(key,data,digest))return false;
            auto* file=std::fopen(marker.path,"rb");if(!file)return false;
            bool read_ok=true;std::size_t remaining=size;unsigned chunks=0;
            std::array<std::uint8_t,512> chunk{};
            while(remaining) {
                const auto amount=std::min(remaining,chunk.size());
                if(std::fread(chunk.data(),1,amount,file)!=amount) {read_ok=false;break;}
                data.assign(digest.begin(),digest.end());
                data.insert(data.end(),chunk.begin(),chunk.begin()+amount);
                if(!crypto.hmac_sha256(key,data,digest)) {read_ok=false;break;}
                remaining-=amount;
                if(++chunks%16==0)startup_pause();
            }
            read_ok=read_ok && std::fgetc(file)==EOF && std::ferror(file)==0;
            const bool closed=std::fclose(file)==0;
            if(!read_ok || !closed)return false;
            continue;
        }
        if(!crypto.hmac_sha256(key,data,digest))return false;
    }
    out=digest;return true;
}

bool LittleFsSegmentStore::mount() {
    if(writer_gate_ && !writer_gate_->allows_write())return false;
    if (mounted_) return true;
    esp_vfs_littlefs_conf_t config{};
    config.base_path = kMountPath;
    config.partition_label = kPartitionLabel;
    config.format_if_mount_failed = false;
    config.read_only = false;
    config.dont_mount = false;
    config.grow_on_mount = false;
    if (esp_vfs_littlefs_register(&config) != ESP_OK) return false;
    std::size_t total = 0;
    std::size_t used = 0;
    if (esp_littlefs_info(kPartitionLabel, &total, &used) != ESP_OK || total == 0 ||
        used > total) {
        (void)esp_vfs_littlefs_unregister(kPartitionLabel);
        return false;
    }
    total_bytes_ = total;
    mounted_ = true;
    return true;
}

bool LittleFsSegmentStore::path_for(std::uint16_t segment, char* path,
                                    std::size_t capacity) const {
    if (!mounted_ || path == nullptr || capacity < kPathCapacity) return false;
    const int written = std::snprintf(path, capacity, "%s/s%03u.log", kMountPath,
                                      static_cast<unsigned>(segment));
    return written > 0 && static_cast<std::size_t>(written) < capacity;
}

bool LittleFsSegmentStore::segment_size(std::uint16_t segment, bool& exists,
                                        std::uint32_t& bytes) {
    exists = false;
    bytes = 0;
    char path[kPathCapacity]{};
    if (!path_for(segment, path, sizeof(path))) return false;
    struct stat info{};
    if (read_stat(path, &info) != 0) return errno == ENOENT;
    if (info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) > UINT32_MAX)
        return false;
    exists = true;
    bytes = static_cast<std::uint32_t>(info.st_size);
    return true;
}

bool LittleFsSegmentStore::read(std::uint16_t segment, std::uint32_t offset,
                                std::uint8_t* output, std::size_t requested,
                                std::size_t& actual) {
    actual = 0;
    if (requested != 0 && output == nullptr) return false;
    char path[kPathCapacity]{};
    if (!path_for(segment, path, sizeof(path))) return false;
    FILE* file = open_read(path);
    if (file == nullptr) return false;
    const bool sought = std::fseek(file, static_cast<long>(offset), SEEK_SET) == 0;
    if (sought) actual = std::fread(output, 1, requested, file);
    const bool read_ok = sought && (!std::ferror(file));
    const bool close_ok = std::fclose(file) == 0;
    return read_ok && close_ok;
}

bool LittleFsSegmentStore::append(std::uint16_t segment, const std::uint8_t* data,
                                  std::size_t length) {
    if (!writable()) return false;
    if (length != 0 && data == nullptr) return false;
    char path[kPathCapacity]{};
    if (!path_for(segment, path, sizeof(path))) return false;
    FILE* file = std::fopen(path, "ab");
    if (file == nullptr) return false;
    const auto written = std::fwrite(data, 1, length, file);
    const bool flushed = std::fflush(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return written == length && flushed && close_ok;
}

bool LittleFsSegmentStore::sync(std::uint16_t segment) {
    if (!writable()) return false;
    char path[kPathCapacity]{};
    if (!path_for(segment, path, sizeof(path))) return false;
    FILE* file = std::fopen(path, "r+");
    if (file == nullptr) return false;
    const bool synced = ::fsync(fileno(file)) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return synced && close_ok;
}

bool LittleFsSegmentStore::read_publication(security::Bytes& marker, bool& found) {
    found = false;
    marker.clear();
    if (!mounted_) return false;
    struct stat info{};
    if (read_stat(kPublicationPath, &info) != 0) return errno == ENOENT;
    found = true;
    if (info.st_size <= 0 ||
        static_cast<std::uint64_t>(info.st_size) > kPublicationMaximumBytes)
        return true;  // Present but malformed: core recovery fails closed.
    FILE* file = open_read(kPublicationPath);
    if (file == nullptr) return false;
    marker.resize(static_cast<std::size_t>(info.st_size));
    const auto read = std::fread(marker.data(), 1, marker.size(), file);
    const bool read_ok = read == marker.size() && std::ferror(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    if (!read_ok || !close_ok) {
        marker.clear();
        return false;
    }
    return true;
}

bool LittleFsSegmentStore::publish_publication(const security::Bytes& marker) {
    if (!writable()) return false;
    if (!mounted_ || marker.empty() || marker.size() > kPublicationMaximumBytes)
        return false;
    FILE* file = std::fopen(kPublicationTemporaryPath, "wb");
    if (file == nullptr) return false;
    const auto written = std::fwrite(marker.data(), 1, marker.size(), file);
    const bool flushed = written == marker.size() && std::fflush(file) == 0;
    const bool synced = flushed && ::fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    if (!synced || !closed) return false;

    // LittleFS metadata operations are power-loss consistent. The rename makes
    // either the previous complete marker or this complete marker visible;
    // the caller still verifies the exact marker by reading it back.
    if (std::rename(kPublicationTemporaryPath, kPublicationPath) != 0) return false;
    file = std::fopen(kPublicationPath, "r+");
    if (file == nullptr) return false;
    const bool publication_synced = ::fsync(fileno(file)) == 0;
    const bool publication_closed = std::fclose(file) == 0;
    return publication_synced && publication_closed;
}

bool LittleFsSegmentStore::read_lifecycle_root(security::Bytes& marker, bool& found) {
    found = false;
    marker.clear();
    if (!mounted_) return false;
    struct stat info{};
    if (read_stat(kLifecycleRootPath, &info) != 0) return errno == ENOENT;
    found = true;
    if (info.st_size <= 0 ||
        static_cast<std::uint64_t>(info.st_size) > kLifecycleRootMaximumBytes)
        return true;
    FILE* file = open_read(kLifecycleRootPath);
    if (file == nullptr) return false;
    marker.resize(static_cast<std::size_t>(info.st_size));
    const auto read = std::fread(marker.data(), 1, marker.size(), file);
    const bool read_ok = read == marker.size() && std::ferror(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    if (!read_ok || !close_ok) { marker.clear(); return false; }
    return true;
}

bool LittleFsSegmentStore::publish_lifecycle_root(const security::Bytes& marker) {
    if (!writable()) return false;
    if (!mounted_ || marker.empty() || marker.size() > kLifecycleRootMaximumBytes)
        return false;
    FILE* file = std::fopen(kLifecycleRootTemporaryPath, "wb");
    if (file == nullptr) return false;
    const auto written = std::fwrite(marker.data(), 1, marker.size(), file);
    const bool flushed = written == marker.size() && std::fflush(file) == 0;
    const bool synced = flushed && ::fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    if (!synced || !closed ||
        std::rename(kLifecycleRootTemporaryPath, kLifecycleRootPath) != 0) return false;
    file = std::fopen(kLifecycleRootPath, "r+");
    if (file == nullptr) return false;
    const bool publication_synced = ::fsync(fileno(file)) == 0;
    const bool publication_closed = std::fclose(file) == 0;
    return publication_synced && publication_closed;
}

bool LittleFsSegmentStore::remove_segment(std::uint16_t segment) {
    if (!writable()) return false;
    char path[kPathCapacity]{};
    if (!path_for(segment, path, sizeof(path))) return false;
    if (std::remove(path) == 0) return true;
    return errno == ENOENT;
}

bool LittleFsSegmentStore::filesystem_usage(std::uint64_t& total, std::uint64_t& used) {
    return state_capacity(total, used);
}

bool LittleFsSegmentStore::completion_size(bool& exists, std::uint32_t& bytes) {
    exists = false;
    bytes = 0;
    if (!mounted_) return false;
    struct stat info{};
    if (read_stat(kCompletionPath, &info) != 0) return errno == ENOENT;
    if (info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) > UINT32_MAX)
        return false;
    exists = true;
    bytes = static_cast<std::uint32_t>(info.st_size);
    return true;
}

bool LittleFsSegmentStore::read_completion(std::uint32_t offset,
        std::uint8_t* output, std::size_t requested, std::size_t& actual) {
    actual = 0;
    if (!mounted_ || (requested != 0 && output == nullptr)) return false;
    FILE* file = open_read(kCompletionPath);
    if (file == nullptr) return false;
    const bool sought = std::fseek(file, static_cast<long>(offset), SEEK_SET) == 0;
    if (sought) actual = std::fread(output, 1, requested, file);
    const bool read_ok = sought && std::ferror(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return read_ok && close_ok;
}

bool LittleFsSegmentStore::append_completion(const std::uint8_t* data,
                                               std::size_t length) {
    if (!writable()) return false;
    if (!mounted_ || (length != 0 && data == nullptr)) return false;
    FILE* file = std::fopen(kCompletionPath, "ab");
    if (file == nullptr) return false;
    const auto written = std::fwrite(data, 1, length, file);
    const bool flushed = std::fflush(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return written == length && flushed && close_ok;
}

bool LittleFsSegmentStore::sync_completion() {
    if (!writable()) return false;
    if (!mounted_) return false;
    FILE* file = std::fopen(kCompletionPath, "r+");
    if (file == nullptr) return false;
    const bool synced = ::fsync(fileno(file)) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return synced && close_ok;
}

bool LittleFsSegmentStore::truncate_completion(std::uint32_t bytes) {
    if (!writable()) return false;
    if (!mounted_) return false;
    FILE* file = std::fopen(kCompletionPath, "r+");
    if (file == nullptr) return bytes == 0 && errno == ENOENT;
    const bool truncated = ::ftruncate(fileno(file), static_cast<off_t>(bytes)) == 0;
    const bool synced = truncated && ::fsync(fileno(file)) == 0;
    const bool close_ok = std::fclose(file) == 0;
    return truncated && synced && close_ok;
}

bool LittleFsSegmentStore::read_completion_publication(security::Bytes& marker,
                                                        bool& found) {
    found = false;
    marker.clear();
    if (!mounted_) return false;
    struct stat info{};
    if (read_stat(kCompletionPublicationPath, &info) != 0) return errno == ENOENT;
    found = true;
    if (info.st_size <= 0 ||
        static_cast<std::uint64_t>(info.st_size) > kPublicationMaximumBytes) return true;
    FILE* file = open_read(kCompletionPublicationPath);
    if (file == nullptr) return false;
    marker.resize(static_cast<std::size_t>(info.st_size));
    const auto read = std::fread(marker.data(), 1, marker.size(), file);
    const bool read_ok = read == marker.size() && std::ferror(file) == 0;
    const bool close_ok = std::fclose(file) == 0;
    if (!read_ok || !close_ok) { marker.clear(); return false; }
    return true;
}

bool LittleFsSegmentStore::publish_completion_publication(
        const security::Bytes& marker) {
    if (!writable()) return false;
    if (!mounted_ || marker.empty() || marker.size() > kPublicationMaximumBytes)
        return false;
    FILE* file = std::fopen(kCompletionPublicationTemporaryPath, "wb");
    if (file == nullptr) return false;
    const auto written = std::fwrite(marker.data(), 1, marker.size(), file);
    const bool flushed = written == marker.size() && std::fflush(file) == 0;
    const bool synced = flushed && ::fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    if (!synced || !closed ||
        std::rename(kCompletionPublicationTemporaryPath,
                    kCompletionPublicationPath) != 0) return false;
    file = std::fopen(kCompletionPublicationPath, "r+");
    if (file == nullptr) return false;
    const bool publication_synced = ::fsync(fileno(file)) == 0;
    const bool publication_closed = std::fclose(file) == 0;
    return publication_synced && publication_closed;
}

namespace {
bool overlap_archive_name(const char* name) {
    if (name==nullptr || std::strlen(name)!=24 || std::strncmp(name,"overlap.",8)!=0) return false;
    for (std::size_t i=8;i<24;++i)
        if (!((name[i]>='0' && name[i]<='9') || (name[i]>='a' && name[i]<='f'))) return false;
    return true;
}
bool state_path(const char* name, char* path, std::size_t capacity) {
    if(!overlap_archive_name(name) && std::strcmp(name,"identity.log")!=0 &&
       std::strcmp(name,"identity.head")!=0 && std::strcmp(name,"application.head")!=0 &&
       std::strcmp(name,"identity.a")!=0 && std::strcmp(name,"identity.b")!=0 &&
       std::strcmp(name,"intent.a")!=0 && std::strcmp(name,"intent.b")!=0)return false;
    const int n=std::snprintf(path,capacity,"/gsoutbox/%s",name);
    return n>0 && static_cast<std::size_t>(n)<capacity;
}
}
bool LittleFsSegmentStore::state_size(const char* name, bool& found, std::uint32_t& size) {
    found=false;size=0;char path[64];struct stat st{};
    if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    if(read_stat(path,&st)!=0)return errno==ENOENT;
    if(st.st_size<0 || static_cast<std::uint64_t>(st.st_size)>UINT32_MAX)return false;
    found=true;size=st.st_size;return true;
}
bool LittleFsSegmentStore::state_read(const char* name, std::uint32_t offset,
                                      std::uint8_t* out, std::size_t size) {
    char path[64];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    FILE* file=open_read(path);if(!file)return false;
    const bool ok=std::fseek(file,offset,SEEK_SET)==0 && std::fread(out,1,size,file)==size &&
                  std::ferror(file)==0;
    return std::fclose(file)==0 && ok;
}
bool LittleFsSegmentStore::state_append_sync(const char* name, const security::Bytes& data) {
    if (!writable()) return false;
    char path[64];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    FILE* file=std::fopen(path,"ab");if(!file)return false;
    const bool ok=(data.empty() || std::fwrite(data.data(),1,data.size(),file)==data.size()) &&
                  std::fflush(file)==0 && ::fsync(fileno(file))==0;
    return std::fclose(file)==0 && ok;
}
bool LittleFsSegmentStore::state_replace(const char* name, const security::Bytes& data) {
    if (!writable()) return false;
    if (overlap_archive_name(name)) return false;
    char path[64],temporary[72];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    std::snprintf(temporary,sizeof(temporary),"%s.new",path);
    FILE* file=std::fopen(temporary,"wb");if(!file)return false;
    const bool ok=(data.empty() || std::fwrite(data.data(),1,data.size(),file)==data.size()) &&
                  std::fflush(file)==0 && ::fsync(fileno(file))==0;
    const bool closed=std::fclose(file)==0;
    if(!ok || !closed || std::rename(temporary,path)!=0)return false;
    file=std::fopen(path,"r+");if(!file)return false;
    const bool synced=::fsync(fileno(file))==0;
    return std::fclose(file)==0 && synced;
}
bool LittleFsSegmentStore::state_truncate(const char* name, std::uint32_t size) {
    if (!writable()) return false;
    if (overlap_archive_name(name)) return false;
    char path[64];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    FILE* file=std::fopen(path,"r+");if(!file)return size==0 && errno==ENOENT;
    const bool ok=::ftruncate(fileno(file),size)==0 && ::fsync(fileno(file))==0;
    return std::fclose(file)==0 && ok;
}
bool LittleFsSegmentStore::state_capacity(std::uint64_t& total, std::uint64_t& used) {
    total=0;used=0;
    std::size_t filesystem_total=0,filesystem_used=0;
    if(!mounted_ || esp_littlefs_info(kPartitionLabel,&filesystem_total,&filesystem_used)!=ESP_OK ||
       filesystem_used>filesystem_total)return false;
    total=filesystem_total;used=filesystem_used;return true;
}
bool LittleFsSegmentStore::state_remove(const char* name) {
    if (!writable()) return false;
    if (overlap_archive_name(name)) return false;
    char path[64];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    if(std::remove(path)==0)return true;
    return errno==ENOENT;
}
bool LittleFsSegmentStore::state_sync(const char* name) {
    if (!writable()) return false;
    char path[64];if(!mounted_ || !state_path(name,path,sizeof(path)))return false;
    FILE* file=std::fopen(path,"r+");if(!file)return false;
    const bool synced=::fsync(fileno(file))==0;
    return std::fclose(file)==0 && synced;
}

}  // namespace gs::hub::storage::s3
