#include "orm/Dyes.h"
#include "TintDumpCheck.h"
#include "orm/Graphics.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <iterator>
#include <vector>
#include <d3d11.h>
#include <DirectXTex.h>
#include <wrl/client.h>
#include <fcntl.h>
#include <io.h>

namespace {
using Microsoft::WRL::ComPtr;
using namespace orm::graphics;
using orm::dyes::blendMode;
constexpr unsigned side=32, extent=side*side;

struct Sample {
    Texture base,mask;
    explicit Sample(ID3D11Device* device)
    {
        std::array<std::uint32_t,extent> a{},b{};
        std::uint32_t seed=19239;
        auto next=[&](){return seed=1664525*seed+1013904223;};
        for (unsigned i=0;i<extent;++i) {
            a[i]=next();
            b[i]=next();
        }
        // White, black, transparent, neutral and the two sides of the midpoint.
        constexpr std::uint32_t palette[]{0,0xffffffff,0x00ffffff,0xff000000,0x807f8081,0x01ff007f,0x7f7f7f7f};
        unsigned index{};
        for (auto baseColor:palette) for (auto maskColor:palette) {
            a[index]=baseColor;
            b[index++]=maskColor;
        }
        base=upload(device,side,side,a);
        mask=upload(device,side,side,b);
    }
};

// Optional independent comparison with a local caller-supplied effect.
// No external shader, texture or game file is packaged with the suite.
int compare(ID3D11Device* device,std::string_view name,bool binary)
{
    _setmode(_fileno(stdin),_O_BINARY);
    const std::string input(std::istreambuf_iterator<char>(std::cin),{});
    auto code=effectCode(name,input,binary);
    if (code.empty()) {std::cerr<<name<<" rejected\n";return 20;}
    Sample s(device);
    unsigned differences{},compared{},worst{},beyond{};
    for (auto swatch:{0xffffffffu,0xff000000u,0x8097aa23u,0x35155acbu,0x04010001u}) {
        for (unsigned type=0;type<3;++type) {
            std::array layers{Layer{s.mask.view,swatch,type,blendMode(name)}};
            auto result=pixels(composite(s.base.view,layers));
            layers[0].effect=code;
            auto witness=pixels(composite(s.base.view,layers));
            if (result.size()!=extent || witness.size()!=extent) return 21;
            for (unsigned i=0;i<extent;++i) {
                for (unsigned shift=0;shift<32;shift+=8) {
                    ++compared;
                    auto a=(result[i]>>shift)&255, b=(witness[i]>>shift)&255;
                    auto gap=std::max(a,b)-std::min(a,b);
                    if (gap) ++differences;
                    if (gap>1) {
                        if (!beyond) std::cerr<<name<<" type "<<type<<" pixel "<<i<<" swatch "<<std::hex
                            <<swatch<<" output "<<result[i]<<" expected "<<witness[i]<<std::dec<<'\n';
                        ++beyond;
                    }
                    worst=std::max(worst,gap);
                }
            }
        }
    }
    std::cout<<name<<" channels="<<compared<<" changed="<<differences<<" >1="<<beyond<<" max="<<worst<<'\n';
    return beyond ? 22 : 0;
}

bool cubemap(ID3D11Device* device)
{
    D3D11_TEXTURE2D_DESC desc{4,4,1,6,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,
        D3D11_BIND_SHADER_RESOURCE,0,D3D11_RESOURCE_MISC_TEXTURECUBE};
    std::array<std::array<std::uint32_t,16>,6> raw;
    std::array<D3D11_SUBRESOURCE_DATA,6> data;
    for (unsigned i=0;i<6;++i) {
        raw[i].fill(0x50203040u+i*0x10010401u);
        data[i]={raw[i].data(),16,0};
    }
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateTexture2D(&desc,data.data(),&texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&view))) return false;
    std::array layers{Layer{nullptr,0xff010101u,2,3}};
    auto out=composite(view.Get(),layers);
    if (!out || out.slices!=6 || out.mips!=3 || storage(out.view)!=6*4*21 || !matchesTexture(out,out.view) ||
        matchesTexture(out,view.Get()) || !pixels(out,6).empty() || !captureDDS(out.view).empty()) return false;
    for (unsigned i=0;i<6;++i) {
        auto face=pixels(out,i);
        if (face.size()!=16 || !std::ranges::all_of(face,[&](auto v){return v==raw[i][0]+0x10101u;})) return false;
    }
    auto bytes=test::dumped(captureTextureDDS(out.view));
    DirectX::ScratchImage decoded;
    if (bytes.empty() || validTint(bytes) || FAILED(DirectX::LoadFromDDSMemory(
        reinterpret_cast<const std::uint8_t*>(bytes.data()),bytes.size(),DirectX::DDS_FLAGS_NONE,nullptr,decoded)) ||
        !decoded.GetMetadata().IsCubemap() || decoded.GetImageCount()!=18) return false;
    for (unsigned i=0;i<6;++i) {
        auto* face=decoded.GetImage(2,i,0);
        if (!face || face->width!=1 || face->height!=1 || face->pixels[3]!=(raw[i][0]>>24)) return false;
    }
    return true;
}

bool compressed(ID3D11Device* device)
{
    std::array<std::uint32_t,64> pixelsIn;
    pixelsIn.fill(0xff0000ff);
    DirectX::Image input{8,8,DXGI_FORMAT_R8G8B8A8_UNORM,32,256,reinterpret_cast<std::uint8_t*>(pixelsIn.data())};
    for (auto format:{DXGI_FORMAT_BC1_UNORM,DXGI_FORMAT_BC3_UNORM_SRGB,DXGI_FORMAT_BC5_UNORM,DXGI_FORMAT_BC7_UNORM}) {
        DirectX::ScratchImage compressedImage;
        ComPtr<ID3D11ShaderResourceView> srv;
        if (FAILED(DirectX::Compress(input,format,DirectX::TEX_COMPRESS_DEFAULT,0.5f,compressedImage)) ||
            FAILED(DirectX::CreateShaderResourceView(device,compressedImage.GetImages(),
                compressedImage.GetImageCount(),compressedImage.GetMetadata(),&srv))) {
            std::cerr<<"Compressed upload failed for "<<format<<'\n';
            return false;
        }
        const std::array layers{Layer{srv.Get(),0xff1166bbu,1,1}};
        auto out=pixels(composite(srv.Get(),layers));
        // BC7 can quantize a solid red endpoint. Decode the actual coverage
        // on the CPU before computing the expected red-channel mask result.
        DirectX::ScratchImage decoded;
        if (FAILED(DirectX::Decompress(*compressedImage.GetImage(0,0,0),DXGI_FORMAT_R8G8B8A8_UNORM,decoded)))
            return false;
        const auto* rgba=decoded.GetPixels();
        const auto channel=[&](unsigned i,unsigned value) {
            return (value*rgba[0]+rgba[i]*(255-rgba[0])+127)/255;
        };
        const auto expected=channel(0,17)|(channel(1,102)<<8)|(channel(2,187)<<16)|(unsigned(rgba[3])<<24);
        if (out.size()!=64 || !std::ranges::all_of(out,[&](auto v){return v==expected;})) {
            std::cerr<<"Compressed samples "<<format<<' '<<out.size()<<' '<<std::hex<<(out.empty()?0:out[0])<<'\n';
            return false;
        }
    }
    return true;
}

int masks(ID3D11Device* device)
{
    _setmode(_fileno(stdin),_O_BINARY);
    // A framed stream allows large asset collections to be checked in one
    // WARP process. The source DDS is decoded at its native resolution.
    constexpr unsigned resolution=128;
    auto base=upload(device,resolution,resolution,
        std::vector<std::uint32_t>(resolution*resolution,0x65000000U));
    if (!base) return 31;
    for (;;) {
        std::uint32_t count{};
        if (!std::cin.read(reinterpret_cast<char*>(&count),4)) return std::cin.eof() && !std::cin.gcount() ? 0 : 32;
        if (!count || count>128*1024*1024) return 33;
        std::vector<std::uint8_t> bytes(count);
        if (!std::cin.read(reinterpret_cast<char*>(bytes.data()),count)) return 34;
        DirectX::ScratchImage image;
        DirectX::TexMetadata metadata{};
        ComPtr<ID3D11ShaderResourceView> srv;
        if (FAILED(DirectX::GetMetadataFromDDSMemory(bytes.data(),count,DirectX::DDS_FLAGS_NONE,metadata)) ||
            metadata.dimension!=DirectX::TEX_DIMENSION_TEXTURE2D || metadata.arraySize!=1 ||
            metadata.width>8192 || metadata.height>8192 || metadata.mipLevels>14 ||
            FAILED(DirectX::LoadFromDDSMemory(bytes.data(),count,DirectX::DDS_FLAGS_NONE,nullptr,image)) ||
            FAILED(DirectX::CreateShaderResourceView(device,image.GetImages(),image.GetImageCount(),metadata,&srv))) {
            std::cout<<"unsupported"<<std::endl;
            continue;
        }
        std::array layers{Layer{srv.Get(),0xffffffff,0,1},Layer{srv.Get(),0xff1166bb,1,1}};
        auto out=composite(base.view,layers);
        auto data=pixels(out);
        if (!out || data.size()!=resolution*resolution ||
            !std::ranges::all_of(data,[](auto x){return (x>>24)==0x65;})) return 35;
        auto changed=std::ranges::count_if(data,[](auto x){return (x&0xffffff)!=0;});
        std::cout<<metadata.width<<' '<<metadata.height<<' '<<metadata.format<<' '<<metadata.mipLevels
            <<' '<<changed<<std::endl;
    }
}

int effects(ID3D11Device* device)
{
    if (effectName("..\\effect") || effectName("0bad") || effectName("") || effectName(std::string(129,'_')) ||
        !effectName("ORM_10") || !effectCode("custom","DXBC",true).empty() ||
        !effectCode("custom","function",false).empty() || blendMode("unknown")!=1) return 2;
    constexpr std::string_view effect=R"(
        Texture2D image: register(t0);
        Texture2D ink: register(t1);
        struct Layer {uint mode; uint type; float4 color;};
        StructuredBuffer<Layer> data: register(t2);
        SamplerState smp: register(s0);
        float4 custom(float4 pos: SV_POSITION,float2 uv:TEXCOORD0): SV_TARGET {
            float4 base=image.Sample(smp,uv);
            return float4(data[0].color.g,ink.Sample(smp,uv).r,base.r,base.a);
        }
    )";
    auto code=effectCode("custom",effect,false);
    if (code.empty() || effectCode("custom",code,true)!=code || !effectCode("missing",effect,false).empty()) return 3;
    constexpr std::string_view invalid[]{
        "Texture2D t:register(t4);float4 custom():SV_TARGET{return t.Load(int3(0,0,0));}",
        "float4 custom(float3 k:NORMAL):SV_TARGET{return float4(k,1);}",
        "float4 custom():SV_TARGET1{return 1;}",
        "float weight;float4 custom():SV_TARGET{return weight;}"};
    for (auto bad:invalid) if (!effectCode("custom",bad,false).empty()) return 4;
    auto base=upload(device,1,1,std::array{0x55111799u});
    auto mask=upload(device,1,1,std::array{0xfedcba98u});
    std::array layers{Layer{mask.view,0xff112233u,0,1,code}};
    if (pixels(composite(base.view,layers))!=std::vector{0x55999822u}) return 5;
    if (storage(base.view)!=4 || storage(nullptr) ||
        !effectCode("bad",std::string_view(code).substr(0,24),true).empty()) return 13;
    auto zeroZ=upload(device,1,1,std::array{0x55000000u});
    layers[0]={nullptr,0xff000000u,2,15};
    if (pixels(composite(zeroZ.view,layers))!=std::vector{0x5500ffffu}) return 14;
    layers[0]={nullptr,0x800040ffu,2,1};
    if (pixels(composite(base.view,layers))!=std::vector{0x55882c4cu}) return 6;
    layers[0]={nullptr,0x800040ffu,2,2};
    if (pixels(composite(base.view,layers))!=std::vector{0x5511114cu}) return 7;
    if (!cubemap(device)) return 8;
    if (!compressed(device)) return 9;
    std::vector<std::uint32_t> wide(8192*2,0xff010201u);
    auto source=upload(device,8192,2,wide);
    auto result=composite(source.view,layers);
    if (!result || result.width!=8192 || result.mips!=14 || pixels(source)!=wide) return 10;
    ComPtr<ID3D11Device> other;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &other,nullptr,nullptr))) return 11;
    auto foreign=upload(other.Get(),1,1,std::array{0x11223344u});
    layers[0]={foreign.view,0xffff00ffu,1,1};
    if (!foreign || composite(base.view,layers)) return 12;
    return 0;
}
}  // namespace

int main(int argc,char** argv)
{
    ComPtr<ID3D11Device> device;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &device,nullptr,nullptr))) return 1;
    if (argc==2 && std::string_view(argv[1])=="--masks") return masks(device.Get());
    if (argc==3 && std::string_view(argv[1])=="--compare") return compare(device.Get(),argv[2],true);
    if (argc==3 && std::string_view(argv[1])=="--source") return compare(device.Get(),argv[2],false);
    const auto rc=effects(device.Get());
    if (rc) std::cerr<<"Effect check "<<rc<<" failed\n";
    return rc;
}
