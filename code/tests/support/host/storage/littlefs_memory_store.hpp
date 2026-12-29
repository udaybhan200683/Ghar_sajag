#pragma once

// Host NOR simulation using the pinned target LittleFS implementation. The
// maintained outbox and state owner use the same mounted volume and allocator.
#include "firmware/hub/storage/durable_event_outbox.hpp"
#include "firmware/hub/storage/runtime_state_store.hpp"
#include "lfs.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace gs::host::storage {
class LittleFsMemoryStore final : public hub::storage::SegmentStore,
                                  public hub::storage::RuntimeStateFiles {
public:
    using Bytes=security::Bytes;
    enum class Cut { None, BeforeRename, AfterRename };
    explicit LittleFsMemoryStore(std::size_t bytes) : flash_(bytes,0xff) {
        configure();
        if(lfs_format(&fs_,&config_)<0 || lfs_mount(&fs_,&config_)<0)
            throw std::runtime_error("LittleFS format/mount");
    }
    explicit LittleFsMemoryStore(const Bytes& flash) : flash_(flash) {
        configure();
        if(lfs_mount(&fs_,&config_)<0) throw std::runtime_error("LittleFS mount snapshot");
    }
    ~LittleFsMemoryStore() override { lfs_unmount(&fs_); }
    const Bytes& image() const { return flash_; }
    void publication_cut(std::string name,Cut cut) { cut_name_=std::move(name);cut_=cut; }
    bool halted() const {return halted_;}
    void remount() {
        if(lfs_unmount(&fs_)<0) throw std::runtime_error("LittleFS unmount");
        halted_=false;cut_=Cut::None;cut_name_.clear();
        if(lfs_mount(&fs_,&config_)<0) throw std::runtime_error("LittleFS remount");
    }
    std::uint64_t peak_observed_bytes=0,reads=0,programs=0,erases=0;
    std::uint64_t partition_capacity_bytes() const override { return flash_.size(); }
    bool filesystem_usage(std::uint64_t& total,std::uint64_t& used) override {
        if(halted_) return false;
        const auto count=lfs_fs_size(&fs_);
        if(count<0) return false;
        total=flash_.size();used=std::uint64_t(count)*block_bytes;
        peak_observed_bytes=std::max(peak_observed_bytes,used);return used<=total;
    }
    bool segment_size(std::uint16_t n,bool& found,std::uint32_t& size) override {return state_size(segment(n).c_str(),found,size);}
    bool read(std::uint16_t n,std::uint32_t off,std::uint8_t* out,std::size_t size,std::size_t& actual) override {
        return read_file(segment(n).c_str(),off,out,size,actual);
    }
    bool append(std::uint16_t n,const std::uint8_t* data,std::size_t size) override {
        return write_file(segment(n).c_str(),data,size,LFS_O_APPEND);
    }
    bool sync(std::uint16_t n) override {return state_sync(segment(n).c_str());}
    bool remove_segment(std::uint16_t n) override {return state_remove(segment(n).c_str());}
    bool read_publication(Bytes& value,bool& found) override {return read_object("head",value,found);}
    bool publish_publication(const Bytes& value) override {return valid_marker(value,128) && state_replace("head",value);}
    bool read_lifecycle_root(Bytes& value,bool& found) override {return read_object("lifecycle.root",value,found);}
    bool publish_lifecycle_root(const Bytes& value) override {return valid_marker(value,8192) && state_replace("lifecycle.root",value);}
    bool completion_size(bool& found,std::uint32_t& size) override {return state_size("completion.log",found,size);}
    bool read_completion(std::uint32_t off,std::uint8_t* out,std::size_t size,std::size_t& actual) override {
        return read_file("completion.log",off,out,size,actual);
    }
    bool append_completion(const std::uint8_t* data,std::size_t size) override {return write_file("completion.log",data,size,LFS_O_APPEND);}
    bool sync_completion() override {return state_sync("completion.log");}
    bool truncate_completion(std::uint32_t size) override {return state_truncate("completion.log",size);}
    bool read_completion_publication(Bytes& value,bool& found) override {return read_object("completion.head",value,found);}
    bool publish_completion_publication(const Bytes& value) override {return valid_marker(value,128) && state_replace("completion.head",value);}
    bool state_size(const char* name,bool& found,std::uint32_t& size) override {
        found=false;size=0;if(halted_)return false;
        lfs_info info{};const auto status=lfs_stat(&fs_,name,&info);
        if(status==LFS_ERR_NOENT)return true;
        if(status<0 || info.type!=LFS_TYPE_REG)return false;
        found=true;size=info.size;return true;
    }
    bool state_read(const char* name,std::uint32_t off,std::uint8_t* out,std::size_t size) override {
        std::size_t actual=0;return read_file(name,off,out,size,actual) && actual==size;
    }
    bool state_append_sync(const char* name,const Bytes& value) override {return write_file(name,value.data(),value.size(),LFS_O_APPEND);}
    bool state_replace(const char* name,const Bytes& value) override {
        const auto temporary=std::string(name)+".new";
        if(!write_file(temporary.c_str(),value.data(),value.size(),LFS_O_TRUNC))return false;
        observe_peak();
        if(cut_==Cut::BeforeRename && cut_name_==name) {halted_=true;return false;}
        if(lfs_rename(&fs_,temporary.c_str(),name)<0 || !state_sync(name))return false;
        if(cut_==Cut::AfterRename && cut_name_==name) {halted_=true;return false;}
        return true;
    }
    bool state_truncate(const char* name,std::uint32_t size) override {
        if(halted_)return false;
        lfs_file_t file{};
        const auto status=lfs_file_open(&fs_,&file,name,LFS_O_RDWR);
        if(status==LFS_ERR_NOENT)return size==0;
        if(status<0)return false;
        const bool okay=lfs_file_truncate(&fs_,&file,size)==0 && lfs_file_sync(&fs_,&file)==0;
        return lfs_file_close(&fs_,&file)==0 && okay;
    }
    bool state_capacity(std::uint64_t& total,std::uint64_t& used) override {return filesystem_usage(total,used);}
    bool state_remove(const char* name) override {
        if(halted_)return false;
        const auto status=lfs_remove(&fs_,name);return status==0 || status==LFS_ERR_NOENT;
    }
    bool state_sync(const char* name) override {
        if(halted_)return false;
        lfs_file_t file{};if(lfs_file_open(&fs_,&file,name,LFS_O_RDWR)<0)return false;
        const bool okay=lfs_file_sync(&fs_,&file)==0;
        return lfs_file_close(&fs_,&file)==0 && okay;
    }
private:
    static constexpr std::size_t block_bytes=4096;
    Bytes flash_;
    lfs_t fs_{};lfs_config config_{};
    std::string cut_name_;Cut cut_=Cut::None;bool halted_=false;
    static std::string segment(std::uint16_t n) {char name[20];std::snprintf(name,sizeof(name),"s%03u.log",unsigned(n));return name;}
    void configure() {
        config_.context=this;
        config_.read=[](const lfs_config* c,lfs_block_t b,lfs_off_t o,void* dst,lfs_size_t n) {
            auto& s=*static_cast<LittleFsMemoryStore*>(c->context);
            if(b>=c->block_count || o>block_bytes || n>block_bytes-o)return int(LFS_ERR_IO);
            std::memcpy(dst,s.flash_.data()+std::size_t(b)*block_bytes+o,n);++s.reads;return 0;
        };
        config_.prog=[](const lfs_config* c,lfs_block_t b,lfs_off_t o,const void* src,lfs_size_t n) {
            auto& s=*static_cast<LittleFsMemoryStore*>(c->context);
            if(b>=c->block_count || o>block_bytes || n>block_bytes-o)return int(LFS_ERR_IO);
            auto* dst=s.flash_.data()+std::size_t(b)*block_bytes+o;
            const auto* bytes=static_cast<const std::uint8_t*>(src);
            for(lfs_size_t i=0;i<n;++i) {if((dst[i]&bytes[i])!=bytes[i])return int(LFS_ERR_IO);dst[i]&=bytes[i];}
            ++s.programs;return 0;
        };
        config_.erase=[](const lfs_config* c,lfs_block_t b) {
            auto& s=*static_cast<LittleFsMemoryStore*>(c->context);
            if(b>=c->block_count)return int(LFS_ERR_IO);
            std::memset(s.flash_.data()+std::size_t(b)*block_bytes,0xff,block_bytes);++s.erases;return 0;
        };
        config_.sync=[](const lfs_config*) {return 0;};
        config_.read_size=128;config_.prog_size=128;config_.block_size=block_bytes;
        config_.block_count=flash_.size()/block_bytes;config_.cache_size=512;
        config_.lookahead_size=128;config_.block_cycles=512;
    }
    void observe_peak() {std::uint64_t total=0,used=0;(void)filesystem_usage(total,used);}
    bool read_file(const char* name,std::uint32_t off,std::uint8_t* out,std::size_t size,std::size_t& actual) {
        actual=0;if(halted_)return false;
        lfs_file_t file{};if(lfs_file_open(&fs_,&file,name,LFS_O_RDONLY)<0)return false;
        const auto position=lfs_file_seek(&fs_,&file,off,LFS_SEEK_SET);
        const auto count=position==static_cast<lfs_soff_t>(off)?lfs_file_read(&fs_,&file,out,size):LFS_ERR_IO;
        if(count>=0)actual=static_cast<std::size_t>(count);
        return lfs_file_close(&fs_,&file)==0 && count>=0;
    }
    static bool valid_marker(const Bytes& value,std::size_t maximum) {return !value.empty() && value.size()<=maximum;}
    bool read_object(const char* name,Bytes& value,bool& found) {
        std::uint32_t size=0;value.clear();if(!state_size(name,found,size))return false;
        if(!found || !size || size>(std::strcmp(name,"lifecycle.root")==0?8192U:128U))return true;
        value.resize(size);return state_read(name,0,value.data(),value.size());
    }
    bool write_file(const char* name,const std::uint8_t* bytes,std::size_t size,int flags) {
        if(halted_)return false;
        lfs_file_t file{};if(lfs_file_open(&fs_,&file,name,LFS_O_WRONLY|LFS_O_CREAT|flags)<0)return false;
        const bool okay=lfs_file_write(&fs_,&file,bytes,size)==static_cast<lfs_ssize_t>(size) && lfs_file_sync(&fs_,&file)==0;
        return lfs_file_close(&fs_,&file)==0 && okay;
    }
};
} // namespace gs::host::storage
