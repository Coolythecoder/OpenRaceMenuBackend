// SPDX-License-Identifier: GPL-3.0-or-later
#include "NifInput.h"

#include <cstring>
#include <spanstream>

namespace orm::nifio {
namespace {
void require(bool valid,const char* why)
{
    if (!valid) throw std::invalid_argument(why);
}

// A view into the caller's bytes. Check sizes before advancing, including
// fields which the block reader normally obtains from a class definition.
struct Input {
    std::string_view bytes;

    std::string_view take(std::size_t length)
    {
        require(length<=bytes.size(),"Truncated NIF table or block");
        const auto value=bytes.substr(0,length);
        bytes.remove_prefix(length);
        return value;
    }
    template<class T> T read()
    {
        T value;
        std::memcpy(&value,take(sizeof(T)).data(),sizeof(T));
        return value;
    }
    auto word() {return read<std::uint32_t>();}
    auto half() {return read<std::uint16_t>();}
    auto byte() {return read<std::uint8_t>();}
    auto string()
    {
        const auto length=word();
        require(length<=nifly::NIF_ARRAY_SIZE_LIMIT,"Excessive NIF string size");
        return take(length);
    }
};

struct Block {
    std::string_view type;
    std::string_view bytes;
};

std::uint32_t partition(const Block& block,bool sse)
{
    Input input{block.bytes};
    const auto count=input.word();
    std::uint32_t vertices{};
    if (sse) {
        const auto size=input.word(),stride=input.word();
        input.take(8); // Vertex descriptor
        if (size) {
            require(stride && !(size%stride) && size/stride<=65535,"Invalid Skyrim partition vertex stream");
            vertices=size/stride;
            input.take(size);
        }
    }
    // At least five 16-bit counts, four flags, two LOD bytes and
    // (for SSE) the vertex descriptor must fit for every partition.
    require(count<=65536 && count<=input.bytes.size()/(sse ? 24 : 16),"Invalid Skyrim partition count");
    return vertices;
}

void dynamic(const Block& block,const std::vector<Block>& blocks)
{
    Input input{block.bytes};
    input.word(); // Name
    input.take(std::size_t(input.word())*4); // Extra data
    input.take(4+60+16); // Controller, transform and bounds
    const auto skin=input.word();
    input.take(8+8); // Shader, alpha and vertex descriptor
    const auto triangles=input.half(),count=input.half();
    input.take(input.word()); // Optional inline geometry
    if (input.word()) input.take(std::size_t(count)*12+std::size_t(triangles)*6);
    const auto positions=input.word();
    require(positions==std::size_t(count)*16 && positions==input.bytes.size(),"Invalid dynamic float4 stream");
    if (skin==nifly::NIF_NPOS) return;
    require(skin<blocks.size() && (blocks[skin].type=="NiSkinInstance" ||
        blocks[skin].type=="BSDismemberSkinInstance"),"Invalid dynamic skin reference");
    Input binding{blocks[skin].bytes};
    binding.word();
    const auto ref=binding.word();
    require(ref<blocks.size() && blocks[ref].type=="NiSkinPartition" &&
        partition(blocks[ref],true)==count,"Dynamic positions and skin vertex counts differ");
}

// Versions 83 and 100 have explicit block sizes and a footer. Verify the
// envelope independently before nifly allocates its scene and merges
// dynamic skin partitions with their separate position streams.
std::size_t preflight(std::string_view bytes,std::uint32_t maxBlocks)
{
    constexpr std::string_view title="Gamebryo File Format, Version 20.2.0.7\n";
    require(bytes.size()<=128*1024*1024 && bytes.starts_with(title),"Expected a Skyrim NIF");
    Input input{bytes.substr(title.size())};
    require(input.word()==0x14020007 && input.byte()==1 && input.word()==12,"Invalid Skyrim NIF header");
    const auto count=input.word(),version=input.word();
    require(count && count<=maxBlocks && count<=bytes.size()/6 && (version==83 || version==100),
        "Invalid Skyrim NIF version or block count");
    for (int i=0;i<3;++i) input.take(input.byte());
    const auto n=input.half();
    require(n && n<=input.bytes.size()/4,"Invalid NIF type table");
    std::vector<std::string_view> types(n);
    for (auto& type:types) {
        type=input.string();
        if (type.ends_with('\0')) type.remove_suffix(1);
        require(!type.empty() && type.size()<=1024 && !type.contains('\0'),"Invalid NIF block type");
    }
    std::vector<Block> blocks(count);
    for (auto& block:blocks) {
        const auto index=input.half();
        require(index<n,"Invalid NIF block type index");
        block.type=types[index];
    }
    Input sizes{input.take(std::size_t(count)*4)};
    const auto strings=input.word();
    input.word(); // Exporters can leave a stale longest string hint.
    require(strings<=nifly::NIF_STRING_INDEX_LIMIT && strings<=input.bytes.size()/4,"Invalid NIF string count");
    for (std::uint32_t i=0;i<strings;++i) input.string();
    const auto groups=input.word();
    require(groups<=nifly::NIF_ARRAY_SIZE_LIMIT,"Invalid NIF group count");
    input.take(std::size_t(groups)*4);
    for (auto& block:blocks) block.bytes=input.take(sizes.word());
    const auto roots=input.word();
    require(roots && roots<=32768 && input.bytes.size()>=std::size_t(roots)*4,"Invalid NIF root table");
    bool hasRoot=false;
    for (std::uint32_t i=0;i<roots;++i) {
        const auto ref=input.word();
        if (ref==nifly::NIF_NPOS) continue;
        require(ref<count,"Invalid NIF root reference");
        hasRoot=true;
    }
    require(hasRoot,"Missing NIF root");
    for (const auto& block:blocks) {
        if (block.type=="NiSkinPartition") partition(block,version==100);
        if (version==100 && block.type=="BSDynamicTriShape") dynamic(block,blocks);
    }
    return bytes.size()-input.bytes.size();
}
} // namespace

std::size_t load(nifly::NifFile& file,std::string_view bytes,std::uint32_t maxBlocks)
{
    const auto end=preflight(bytes,maxBlocks);
    std::ispanstream input{bytes.substr(0,end)};
    require(file.Load(input)==0 && file.IsValid() && !file.GetHeader().GetRootBlockIds().empty() &&
        !input.fail() && input.tellg()==std::streampos(end),"Could not read complete Skyrim NIF");
    return end;
}

} // namespace orm::nifio
