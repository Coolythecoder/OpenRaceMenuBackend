// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../tools/PluginOrder.h"
#include "orm/Cosave.h"

#include <filesystem>
#include <fstream>
#include <utility>

namespace test_support {
// The bytes stay alive while a test client inspects selected provider
// records. Use CosaveCheck for the full remap and import simulation.
class ReplayInput {
    std::vector<std::uint8_t> data;
    static void require(bool ok)
    {
        if (!ok) throw std::runtime_error("Invalid SKSE or ORMB frame");
    }
public:
    explicit ReplayInput(const std::filesystem::path& path)
    {
        const auto size=std::filesystem::file_size(path);
        require(size>=20 && size<=512*1024*1024);
        data.resize(size);
        std::ifstream file(path,std::ios::binary);
        require(bool(file.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size))));
    }

    explicit ReplayInput(std::vector<std::uint8_t> input):data(std::move(input))
    {
        require(data.size()>=20 && data.size()<=512*1024*1024);
    }

    template<class Consumer> void each(Consumer consume,bool includePlan=false) const
    {
        namespace wire=orm::cosave;
        using offline::Input;
        Input input{data};
        require(input.word()==0x45534B53 && input.word()==1);
        input.take(8);
        auto providers=input.word();
        bool found{};
        while (providers--) {
            const auto id=input.word(),count=input.word();
            Input providerRows{input.take(input.word())};
            if (id!=wire::provider) continue;
            require(!found && count && count<=wire::maxRecords);
            found=true;
            for (std::uint32_t i=0;i<count;++i) {
                const auto tag=providerRows.word(),version=providerRows.word();
                const auto record=providerRows.take(providerRows.word());
                if (tag==wire::plan) require(!i && version==1 && record.size()==4 && Input{record}.word()==count-1);
                if (includePlan || tag!=wire::plan) consume(tag,version,record);
            }
            require(providerRows.bytes.empty());
        }
        require(found && input.bytes.empty());
    }
};
} // namespace test_support
