#include "orm/Graphics.h"
#include "TintDumpCheck.h"
#include "orm/TintAPI.h"

#include <array>
#include <cstring>
#include <algorithm>
#include <iostream>
#include <d3d11.h>
#include <DirectXTex.h>
#include <wrl/client.h>

#include <fcntl.h>
#include <io.h>

int main(int argc,char** argv)
{
    using namespace orm::graphics;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &device,nullptr,&ctx))) return 1;
    const std::array basePixels{0xee804020u,0x90804020u,0x80804020u,0x30804020u,0xff804020u,0x40804020u};
    const std::array maskPixels{0x000000ffu,0xff000000u,0x000000ffu,0xff000000u,0x000000ffu,0xff000000u};
    auto base = upload(device.Get(),3,2,basePixels);
    auto mask = upload(device.Get(),3,2,maskPixels);
    if (!base || !mask || !std::ranges::equal(pixels(base),basePixels)) return 2;
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    const D3D11_VIEWPORT original{1,2,11,55,0.1F,0.9F};
    ctx->RSSetViewports(1,&original);
    std::array layers{Layer{mask.view,0xff11aabb,1,1}};
    auto result = composite(base.view,layers);
    if (!result || result.mips != 2 || result.width != 3 || result.height != 2) return 3;
    const auto data = pixels(result);
    if (data.size() != 6) return 4;
    for (std::size_t i = 0; i < basePixels.size(); ++i) {
        const auto expected = i%2 ? basePixels[i] : ((basePixels[i]&0xff000000) | 0xbbaa11u);
        if (data[i] != expected) {
            std::cerr << "pixel " << i << " expected " << std::hex << expected << " got " << data[i] << '\n';
            return 5;
        }
    }
    std::array<Layer,10> stack{};
    stack[0] = {nullptr,0xffff0000,2,1};
    stack[4] = {nullptr,0xff00aa00,2,3};
    stack[9] = {nullptr,0xff0000bb,2,3};
    auto multi = composite(base.view,stack);
    auto values = pixels(multi);
    if (values.size() != 6 || values[0] != 0xeebbaaff || values[5] != 0x40bbaaff) return 6;
    // Use real WARP textures for an unchanged slot, a failed recolor,
    // an independent successful recolor and a transparent removal.
    using Image=ComPtr<ID3D11ShaderResourceView>;
    std::array<Image,9> previous{};
    previous[0]=static_cast<ID3D11ShaderResourceView*>(result.view);
    previous[1]=static_cast<ID3D11ShaderResourceView*>(multi.view);
    previous[3]=static_cast<ID3D11ShaderResourceView*>(result.view);
    const auto first=captureDDS(previous[0].Get()),second=captureDDS(previous[1].Get());
    if (first.empty() || second.empty() || first==second) return 50;
    {
        auto oldTint=uploadTint(device.Get(),first);
        auto newTint=uploadTint(device.Get(),second);
        if (!oldTint || !newTint || oldTint.image==newTint.image || captureDDS(newTint.view)!=second ||
            captureDDS(oldTint.view)!=first || uploadTint(nullptr,first) ||
            uploadTint(device.Get(),std::string_view(first).substr(0,first.size()-1))) return 53;
        const std::array square{0xff112233u,0xff224466u,0x80336699u,0x00ffffffu};
        auto face=upload(device.Get(),2,2,square);
        auto staged=uploadTint(device.Get(),captureDDS(face.view));
        if (!staged || staged.width!=2 || staged.height!=2 || staged.slices!=1 ||
            !std::ranges::equal(pixels(staged),square)) return 54;
    }
    for (int pass=0;pass<128;++pass) {
        std::array<Image,9> next{};
        unsigned paints{};
        const auto channels=orm::interop::publishSlots(7,11,1,
            [&](int slot) {
                next[slot]=previous[slot];
                return next[slot]!=nullptr;
            },
            [&](int slot) {
                ++paints;
                auto output=composite(slot==1 ? nullptr : base.view,stack);
                if (!output) return false;
                next[slot]=static_cast<ID3D11ShaderResourceView*>(output.view);
                return true;
            });
        if (paints!=2 || channels.ready!=5 || channels.retained!=2 || next[3] ||
            next[0]!=previous[0] || next[1]!=previous[1] || !next[2]) return 51;
        previous={};
        if (pass%8==0 && (captureDDS(next[0].Get())!=first || captureDDS(next[1].Get())!=second ||
            captureDDS(next[2].Get())!=second)) return 52;
        previous=std::move(next);
        previous[2].Reset();
        previous[3]=static_cast<ID3D11ShaderResourceView*>(result.view);
    }

    D3D11_PRIMITIVE_TOPOLOGY topology{};
    ctx->IAGetPrimitiveTopology(&topology);
    D3D11_VIEWPORT current{};
    UINT count = 1;
    ctx->RSGetViewports(&count,&current);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_LINELIST || count != 1 || current.Width != 11 ||
        current.TopLeftY != 2 || current.Height != 55 || !std::ranges::equal(pixels(base),basePixels)) return 7;
    for (unsigned mode = 0; mode < 16; ++mode) {
        layers[0] = {mask.view,0xff301123,0,mode};
        auto blended = pixels(composite(base.view,layers));
        if (blended.size() != 6 || blended[0] != basePixels[0] || (blended[1] >> 24) != 0x90) return 8;
    }
    if (composite(nullptr,stack) || composite(base.view,{}) ||
        upload(device.Get(),4096,4096,basePixels)) return 9;
    const auto dds = test::dumped(captureTextureDDS(result.view));
    if (!dds.starts_with("DDS ") || dds.size() < 128+28 || dds != captureDDS(nullptr,result.image) ||
        !captureDDS(nullptr).empty() || !validTint(dds) || validTint("DDS ") ||
        validTint(std::string_view(dds).substr(0,dds.size()-1))) return 10;
    if (!matchesTexture(result,result.view) || !matchesTexture(multi,result.view) ||
        matchesTexture(base,result.view) || matchesTexture(result,nullptr)) return 11;
    DirectX::ScratchImage decoded;
    if (FAILED(DirectX::LoadFromDDSMemory(reinterpret_cast<const std::uint8_t*>(dds.data()),
        dds.size(),DirectX::DDS_FLAGS_NONE,nullptr,decoded))) return 12;
    ComPtr<ID3D11ShaderResourceView> reloaded;
    if (FAILED(DirectX::CreateShaderResourceView(device.Get(),decoded.GetImages(),
        decoded.GetImageCount(),decoded.GetMetadata(),&reloaded))) return 13;
    // Capture again from the fresh device resource, including the 1x1 mip.
    if (!matchesTexture(result,reloaded.Get()) || captureDDS(reloaded.Get())!=dds) return 14;
    for (const auto length : {6u,8u,12u}) {
        std::array<std::uint16_t,6> indices{0,2,1,2,3,0};
        D3D11_BUFFER_DESC desc{};
        desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
        desc.ByteWidth=length;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA init{indices.data(),0,0};
        ComPtr<ID3D11Buffer> ib;
        if (FAILED(device->CreateBuffer(&desc,&init,&ib))) return 15;
        const auto triangles=length==12 ? 2u : 1u;
        if (!immutableIndices(ib.Get()) || !std::ranges::equal(readIndices(ib.Get(),triangles,4),std::span(indices).first(3*triangles)) ||
            !readIndices(ib.Get(),triangles,2).empty() || !readIndices(ib.Get(),triangles+1,4).empty()) return 16;
        desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        ComPtr<ID3D11Buffer> vb;
        if (FAILED(device->CreateBuffer(&desc,&init,&vb)) || immutableIndices(vb.Get()) ||
            !readIndices(vb.Get(),triangles,4).empty()) return 17;
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
        ComPtr<ID3D11Buffer> mutableDraw;
        if (FAILED(device->CreateBuffer(&desc,&init,&mutableDraw)) ||
            immutableIndices(mutableDraw.Get()) || immutableIndices(nullptr)) return 45;
        auto modified=indices;
        std::swap(modified[0],modified[1]);
        ctx->UpdateSubresource(mutableDraw.Get(),0,nullptr,modified.data(),0,0);
        if (!std::ranges::equal(readIndices(mutableDraw.Get(),triangles,4),
            std::span(modified).first(3*triangles))) return 46;
    }
    {
        // Two strips in one draw buffer. The trailing word is alignment
        // padding and must never be interpreted as an index.
        const std::array<std::uint16_t,8> words{0,1,2,3,4,5,6,65535};
        const std::array<std::uint16_t,2> lengths{4,3};
        const std::vector<std::uint16_t> expected{0,1,2,2,1,3,4,5,6};
        D3D11_BUFFER_DESC desc{};
        desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
        desc.ByteWidth=sizeof(words);
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA init{words.data(),0,0};
        ComPtr<ID3D11Buffer> ib;
        if (FAILED(device->CreateBuffer(&desc,&init,&ib))) return 43;
        if (readIndices(ib.Get(),3,7,lengths)!=expected || !readIndices(ib.Get(),3,7).empty() ||
            !readIndices(ib.Get(),3,6,lengths).empty() ||
            !readIndices(ib.Get(),3,7,std::array<std::uint16_t,2>{2,5}).empty()) return 44;
    }
    // An immutable source remains byte-identical across all copy modes, even
    // when several partitions in the private clone share the new buffer.
    constexpr std::array<std::uint8_t,64> pristine{};
    auto changed=pristine;
    changed[0]=42; changed[31]=0xA5; changed.back()=79;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=static_cast<UINT>(pristine.size());
    desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    desc.Usage=D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA init{pristine.data(),0,0};
    ComPtr<ID3D11Buffer> originalBuffer;
    if (FAILED(device->CreateBuffer(&desc,&init,&originalBuffer))) return 18;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.BindFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    if (FAILED(device->CreateBuffer(&desc,nullptr,&staging))) return 19;
    auto matches=[&](void* buffer,const auto& expected) {
        ctx->CopyResource(staging.Get(),static_cast<ID3D11Buffer*>(buffer));
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) return false;
        const bool same=mapped.pData && std::memcmp(mapped.pData,expected.data(),expected.size())==0;
        ctx->Unmap(staging.Get(),0);
        return same;
    };
    for (bool rebind:{false,true}) for (bool gpu:{false,true}) {
        auto streams=uploadVertices(originalBuffer.Get(),changed,3,rebind,gpu);
        if (streams.size()!=3 || (streams[0].get()==streams[1].get())!=rebind) return 20;
        for (auto& item:streams) {
            if (item.get()==originalBuffer.Get() || !matches(item.get(),changed)) return 21;
        }
        auto more=uploadVertices(streams.front().get(),pristine,2,false,true);
        if (more.size()!=2 || !matches(more.back().get(),pristine)) return 22;
        streams.pop_back();
        if (!matches(streams[0].get(),changed) || !matches(originalBuffer.Get(),pristine)) return 23;
    }
    if (!uploadVertices(staging.Get(),changed,1,true,true).empty() ||
        !uploadVertices(originalBuffer.Get(),changed,129,false,true).empty() ||
        !uploadVertices(originalBuffer.Get(),std::span(changed).first(30),1,false,false).empty()) return 24;
    if (argc==2 && std::string_view(argv[1])=="--dds") {
        _setmode(_fileno(stdout),_O_BINARY);
        std::cout.write(dds.data(),static_cast<std::streamsize>(dds.size()));
        if (!std::cout) return 25;
    }
    return 0;
}
