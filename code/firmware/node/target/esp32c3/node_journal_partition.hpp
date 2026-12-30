#pragma once
#include "storage/node_flash_journal.hpp"
#include "esp_partition.h"
#include <algorithm>
#include <array>

namespace gs::node::target {
// Candidate-only adapter. It looks up an explicitly provisioned data partition;
// it never changes the table, selects spare OTA space, or formats on recovery.
class NodeJournalPartition final : public NodeJournalBanks {
public:
    bool mount() {
        partition_=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
            ESP_PARTITION_SUBTYPE_ANY,"gs_node_journal");
        return partition_ && partition_->size>=8192 && partition_->size%8192==0;
    }
    std::uint32_t bank_capacity() const override {
        return partition_ ? partition_->size/2 : 0;
    }
    bool read(std::uint8_t bank,std::uint32_t offset,std::uint8_t* out,
              std::size_t size) override {
        return valid(bank,offset,size) &&
            esp_partition_read(partition_,bank*bank_capacity()+offset,out,size)==ESP_OK;
    }
    bool append(std::uint8_t bank,std::uint32_t offset,const security::Bytes& bytes) override {
        if(!valid(bank,offset,bytes.size())) return false;
        std::array<std::uint8_t,192> existing{};
        if(bytes.size()>existing.size() || !read(bank,offset,existing.data(),bytes.size()) ||
            !std::all_of(existing.begin(),existing.begin()+bytes.size(),[](auto b){return b==0xff;})) return false;
        return esp_partition_write(partition_,bank*bank_capacity()+offset,
                                   bytes.data(),bytes.size())==ESP_OK;
    }
    bool sync(std::uint8_t bank) override {return partition_ && bank<2;}
    bool erase(std::uint8_t bank) override {
        return partition_ && bank<2 && esp_partition_erase_range(partition_,
            bank*bank_capacity(),bank_capacity())==ESP_OK;
    }
    bool empty(std::uint8_t bank,bool& result) override {
        result=false;
        if(!partition_ || bank>1) return false;
        std::array<std::uint8_t,256> bytes{};
        for(std::uint32_t offset=0;offset<bank_capacity();offset+=bytes.size()) {
            if(!read(bank,offset,bytes.data(),bytes.size()))return false;
            if(!std::all_of(bytes.begin(),bytes.end(),[](auto b){return b==0xff;}))return true;
        }
        result=true;return true;
    }
private:
    bool valid(std::uint8_t bank,std::uint32_t offset,std::size_t bytes) const {
        return partition_ && bank<2 && offset<=bank_capacity() && bytes<=bank_capacity()-offset;
    }
    const esp_partition_t* partition_{nullptr};
};
} // namespace gs::node::target
