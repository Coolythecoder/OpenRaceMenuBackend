#include "orm/Graphics.h"
#include "Deferred.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <cstdio>
#include <utility>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>

namespace orm::graphics {
using Microsoft::WRL::ComPtr;

Texture::Texture(Texture&& other) noexcept { *this = std::move(other); }

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this == &other) return *this;
    if (image) static_cast<ID3D11Texture2D*>(image)->Release();
    if (view) static_cast<ID3D11ShaderResourceView*>(view)->Release();
    image = std::exchange(other.image,nullptr);
    view = std::exchange(other.view,nullptr);
    width = other.width;
    height = other.height;
    mips = other.mips;
    format = other.format;
    slices = other.slices;
    return *this;
}

Texture::~Texture()
{
    if (image) static_cast<ID3D11Texture2D*>(image)->Release();
    if (view) static_cast<ID3D11ShaderResourceView*>(view)->Release();
}

namespace {

constexpr char program[] = R"hlsl(
struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
Vertex fullscreen(uint id : SV_VertexID)
{
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1),0,1);
    return v;
}

Texture2D source : register(t0);
Texture2D mask : register(t1);
SamplerState sampleMap : register(s0);
struct Parameters {
    uint mode;
    uint type;
    float4 color;
};
StructuredBuffer<Parameters> layers : register(t2);

float3 blend(float3 base,float3 ink,uint mode)
{
    const float eps=1.e-8;
    if (mode==2) return base*ink;
    if (mode==3) return base+ink;
    if (mode==4) return 1-(1-base)*(1-ink);
    if (mode==5) return saturate(1-(1-base)/max(ink,eps))*step(eps,ink);
    if (mode==6) return max(step(1,ink),saturate(base/max(eps,1-ink)));
    if (mode==7) return min(base,ink);
    if (mode==8) return max(base,ink);
    if (mode==9) return saturate(base+ink-1);
    if (mode==10) return base+2*ink-1;
    if (mode==11) {
        float3 shoulder=lerp(base*(1-base),sqrt(base)-base,step(0.5,ink));
        return base+(2*ink-1)*shoulder;
    }
    if (mode==12) return dot(base,float3(0.299,0.587,0.114))*ink;
    if (mode==14) {
        // Retain the source value and rescale the smooth hue ramp.
        float value=max(base.r,max(base.g,base.b));
        float hi=max(ink.r,max(ink.g,ink.b));
        float lo=min(ink.r,min(ink.g,ink.b));
        if (hi-lo<eps) return value.xxx;
        float3 hue=(ink-lo)/(hi-lo);
        return value*lerp(lo/hi,1,smoothstep(0,1,hue));
    }
    if (mode==15) {
        float3 t=2*base-float3(1,1,0);
        float3 u=(2*ink-1)*float3(-1,-1,1);
        float3 product = t*dot(t,u);
        // When the encoded source Z is zero, UNORM stores infinity as
        // the upper bound and NaN as zero. Resolve this in the caller.
        return (product/max(t.z,eps))-u;
    }
    // The reference Tint and Overlay techniques use the same transfer curve.
    return lerp(2*base*ink,1-2*(1-base)*(1-ink),step(0.5,base));
}

float4 composite(Vertex input) : SV_Target
{
    float4 color=source.Sample(sampleMap,input.uv);
    Parameters spec=layers[0];
    float4 paint=mask.Sample(sampleMap,input.uv);
    if (spec.type==0) paint*=spec.color;
    if (spec.type==1) paint=float4(spec.color.rgb,spec.color.a*paint.r);
    if (spec.type==2) paint=spec.color;
    if (spec.mode==15 && color.b==0) {
        float3 t=2*color.rgb-float3(1,1,0);
        float3 u=(2*saturate(paint.rgb/max(paint.a,1.e-8))-1)*float3(-1,-1,1);
        color.rgb=(paint.a>0 && t*dot(t,u)>0) ? 1.0 : 0.0;
        return color;
    }
    if (paint.a<=0) return color;
    float3 mixed=spec.mode==1 ? paint.rgb : blend(color.rgb,saturate(paint.rgb/paint.a),spec.mode);
    color.rgb=lerp(color.rgb,mixed,paint.a);
    return color;
}
)hlsl";

struct Uniform {
    UINT mode{},type{};
    float r{},g{},b{},a{};
};
static_assert(sizeof(Uniform)==24);

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(program,sizeof(program)-1,"OpenRaceMenuBackend",nullptr,nullptr,entry,profile,
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors))) {
        if (errors) {
            const auto* message = static_cast<const char*>(errors->GetBufferPointer());
            OutputDebugStringA(message);
            std::fputs(message,stderr);
        }
        return {};
    }
    return code;
}

struct Target {
    ComPtr<ID3D11Texture2D> image;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> output;

    bool create(ID3D11Device& device, D3D11_TEXTURE2D_DESC desc)
    {
        return SUCCEEDED(device.CreateTexture2D(&desc,nullptr,&image)) &&
            SUCCEEDED(device.CreateShaderResourceView(image.Get(),nullptr,&view)) &&
            SUCCEEDED(device.CreateRenderTargetView(image.Get(),nullptr,&output));
    }
    Texture take()
    {
        D3D11_TEXTURE2D_DESC desc{};
        image->GetDesc(&desc);
        Texture value;
        value.width = static_cast<std::uint16_t>(desc.Width);
        value.height = static_cast<std::uint16_t>(desc.Height);
        value.mips = static_cast<std::uint8_t>(desc.MipLevels);
        value.format = static_cast<std::uint8_t>(desc.Format);
        value.slices = static_cast<std::uint8_t>(desc.ArraySize);
        value.image = image.Detach();
        value.view = view.Detach();
        return value;
    }
};

}  // namespace

bool effectName(std::string_view name)
{
    if (name.empty() || name.size()>128 || (name.front()>='0' && name.front()<='9')) return false;
    return name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==name.npos;
}

std::string effectCode(std::string_view name,std::string_view input,bool binary)
{
    if (!effectName(name) || input.empty() || input.size()>1024*1024) return {};
    ComPtr<ID3DBlob> code;
    if (!binary) {
        const std::string entry(name);
        if (input.contains('\0') || FAILED(D3DCompile(input.data(),input.size(),"NiOverride effect",nullptr,nullptr,
            entry.c_str(),"ps_5_0",D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,nullptr)))
            return {};
        input={static_cast<const char*>(code->GetBufferPointer()),code->GetBufferSize()};
    }
    // Only a single color output, the two textures, s0 and the structured
    // layer at t2 are bound. Reject a shader requiring any other resources.
    if (!input.starts_with("DXBC") || input.size()<32 || input.size()>1024*1024) return {};
    ComPtr<ID3D11ShaderReflection> info;
    if (FAILED(D3DReflect(input.data(),input.size(),IID_PPV_ARGS(&info)))) return {};
    D3D11_SHADER_DESC desc{};
    if (FAILED(info->GetDesc(&desc)) || D3D11_SHVER_GET_TYPE(desc.Version)!=D3D11_SHVER_PIXEL_SHADER ||
        desc.InstructionCount>8192 || desc.OutputParameters!=1) return {};
    D3D11_SIGNATURE_PARAMETER_DESC target{};
    if (FAILED(info->GetOutputParameterDesc(0,&target)) || target.SystemValueType!=D3D_NAME_TARGET ||
        target.SemanticIndex!=0 || target.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32) return {};
    for (UINT i=0;i<desc.InputParameters;++i) {
        D3D11_SIGNATURE_PARAMETER_DESC parameter{};
        if (FAILED(info->GetInputParameterDesc(i,&parameter)) || parameter.SemanticIndex!=0 ||
            (parameter.SystemValueType!=D3D_NAME_POSITION && _stricmp(parameter.SemanticName,"TEXCOORD")!=0))
            return {};
    }
    for (UINT i=0;i<desc.BoundResources;++i) {
        D3D11_SHADER_INPUT_BIND_DESC resource{};
        if (FAILED(info->GetResourceBindingDesc(i,&resource)) || resource.BindCount!=1) return {};
        if (resource.Type==D3D_SIT_SAMPLER && !resource.BindPoint) continue;
        if (resource.Type==D3D_SIT_TEXTURE && resource.Dimension==D3D_SRV_DIMENSION_TEXTURE2D &&
            resource.BindPoint<2 && resource.ReturnType==D3D_RETURN_TYPE_FLOAT) continue;
        if (resource.Type==D3D_SIT_STRUCTURED && resource.BindPoint==2) continue;
        return {};
    }
    return std::string(input);
}

Texture upload(void* handle, unsigned width, unsigned height, std::span<const std::uint32_t> rgba)
{
    if (!handle || !width || !height || width > 8192 || height > 8192 || rgba.size() != width*height) return {};
    auto* device = static_cast<ID3D11Device*>(handle);
    D3D11_TEXTURE2D_DESC desc{width,height,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},
        D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};
    D3D11_SUBRESOURCE_DATA input{rgba.data(),width*4,0};
    Target result;
    if (FAILED(device->CreateTexture2D(&desc,&input,&result.image)) ||
        FAILED(device->CreateShaderResourceView(result.image.Get(),nullptr,&result.view))) return {};
    return result.take();
}

std::vector<std::uint32_t> pixels(const Texture& input,unsigned slice)
{
    if (!input || input.format != DXGI_FORMAT_R8G8B8A8_UNORM) return {};
    auto* image = static_cast<ID3D11Texture2D*>(input.image);
    D3D11_TEXTURE2D_DESC desc{};
    image->GetDesc(&desc);
    if (desc.Width > 8192 || desc.Height > 8192 || desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM) return {};
    if (slice>=desc.ArraySize || desc.SampleDesc.Count!=1) return {};
    const auto subresource=D3D11CalcSubresource(0,slice,desc.MipLevels);
    desc.ArraySize=1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.MipLevels = 1;
    ComPtr<ID3D11Device> device;
    image->GetDevice(&device);
    ComPtr<ID3D11Texture2D> copy;
    if (FAILED(device->CreateTexture2D(&desc,nullptr,&copy))) return {};
    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext(&ctx);
    ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,image,subresource,nullptr);
    std::vector<std::uint32_t> rgba(desc.Width*desc.Height);
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&map))) return {};
    for (UINT y = 0; y < desc.Height; ++y) {
        std::memcpy(rgba.data()+y*desc.Width,static_cast<const char*>(map.pData)+y*map.RowPitch,desc.Width*4);
    }
    ctx->Unmap(copy.Get(),0);
    return rgba;
}

namespace {
// Render cube faces through the same 2D effect contract. Copy the visible
// mip range into an isolated face so block-compressed and sRGB views retain
// their formats. A cube array is a different shader contract.
Texture cube(ID3D11Device& device,ID3D11Texture2D& image,const D3D11_SHADER_RESOURCE_VIEW_DESC& view,
    std::span<const Layer> layers)
{
    D3D11_TEXTURE2D_DESC src{};
    image.GetDesc(&src);
    const auto first=view.TextureCube.MostDetailedMip;
    if (src.ArraySize!=6 || first>=src.MipLevels || src.Width!=src.Height ||
        !(src.MiscFlags&D3D11_RESOURCE_MISC_TEXTURECUBE)) return {};
    const UINT size=std::max(1U,src.Width>>first);
    if (size>2048) return {};
    const auto levels=std::min(src.MipLevels-first,view.TextureCube.MipLevels);
    D3D11_TEXTURE2D_DESC slice{size,size,levels,1,view.Format,{1,0},D3D11_USAGE_DEFAULT,
        D3D11_BIND_SHADER_RESOURCE,0,0};
    ComPtr<ID3D11Texture2D> face;
    ComPtr<ID3D11ShaderResourceView> faceView;
    if (!levels || FAILED(device.CreateTexture2D(&slice,nullptr,&face)) ||
        FAILED(device.CreateShaderResourceView(face.Get(),nullptr,&faceView))) return {};
    D3D11_TEXTURE2D_DESC output{size,size,0,6,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},
        D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,D3D11_RESOURCE_MISC_TEXTURECUBE};
    Target result;
    if (FAILED(device.CreateTexture2D(&output,nullptr,&result.image)) ||
        FAILED(device.CreateShaderResourceView(result.image.Get(),nullptr,&result.view))) return {};
    result.image->GetDesc(&output);
    ComPtr<ID3D11DeviceContext> context;
    device.GetImmediateContext(&context);
    for (UINT side=0;side<6;++side) {
        for (UINT mip=0;mip<levels;++mip)
            context->CopySubresourceRegion(face.Get(),mip,0,0,0,&image,
                D3D11CalcSubresource(first+mip,side,src.MipLevels),nullptr);
        auto rendered=composite(faceView.Get(),layers);
        if (!rendered || rendered.mips!=output.MipLevels) return {};
        for (UINT mip=0;mip<output.MipLevels;++mip)
            context->CopySubresourceRegion(result.image.Get(),D3D11CalcSubresource(mip,side,output.MipLevels),
                0,0,0,static_cast<ID3D11Texture2D*>(rendered.image),mip,nullptr);
    }
    return result.take();
}
}  // namespace

Texture composite(void* baseView, std::span<const Layer> layers)
{
    if (!baseView || layers.empty() || layers.size() > 128) return {};
    auto* base = static_cast<ID3D11ShaderResourceView*>(baseView);
    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
    base->GetDesc(&viewDesc);
    if (viewDesc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D &&
        viewDesc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURECUBE) return {};
    ComPtr<ID3D11Device> factory;
    base->GetDevice(&factory);
    ComPtr<ID3D11Resource> resource;
    base->GetResource(&resource);
    ComPtr<ID3D11Texture2D> src;
    if (!factory || !resource || FAILED(resource.As(&src)) || !src) return {};
    ComPtr<ID3D11Device> device,owner;
    ComPtr<ID3D11DeviceContext> ctx;
    if (!detail::deferred(*factory.Get(),ctx,device)) return {};
    src->GetDevice(&owner);
    if (device.Get()!=owner.Get()) return {};
    D3D11_TEXTURE2D_DESC source{};
    src->GetDesc(&source);
    if (viewDesc.ViewDimension==D3D11_SRV_DIMENSION_TEXTURECUBE)
        return cube(*device.Get(),*src.Get(),viewDesc,layers);
    if (source.ArraySize!=1 || source.SampleDesc.Count!=1 ||
        viewDesc.Texture2D.MostDetailedMip>=source.MipLevels) return {};
    auto width = std::max(1U,source.Width >> viewDesc.Texture2D.MostDetailedMip);
    auto height = std::max(1U,source.Height >> viewDesc.Texture2D.MostDetailedMip);
    if (width>8192 || height>8192) return {};

    // Recording the passes on a deferred context keeps the current game
    // render targets, shaders, scissors and resources intact.
    static const auto vs = compile("fullscreen","vs_5_0");
    static const auto ps = compile("composite","ps_5_0");
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    if (!vs || !ps || FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertex)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixel))) return {};
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    if (FAILED(device->CreateSamplerState(&samplerDesc,&sampler))) return {};

    D3D11_BUFFER_DESC bufferDesc{sizeof(Uniform),D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,
        D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,sizeof(Uniform)};
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11ShaderResourceView> params;
    if (FAILED(device->CreateBuffer(&bufferDesc,nullptr,&buffer)) ||
        FAILED(device->CreateShaderResourceView(buffer.Get(),nullptr,&params))) return {};
    D3D11_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    ctx->RSSetViewports(1,&viewport);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vertex.Get(),nullptr,0);
    ctx->PSSetSamplers(0,1,sampler.GetAddressOf());

    // One pass per active layer preserves intermediate UNORM quantization.
    Target targets[2];
    D3D11_TEXTURE2D_DESC desc{width,height,0,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},
        D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,0,D3D11_RESOURCE_MISC_GENERATE_MIPS};
    std::map<std::string_view,ComPtr<ID3D11PixelShader>> shaders;
    Target* last{};
    for (const auto& layer:layers) {
        if (!(layer.argb>>24) || (!layer.view && layer.type!=2)) continue;
        auto& target=targets[last==&targets[0] ? 1 : 0];
        if (!target.view && !target.create(*device.Get(),desc)) return {};
        ID3D11ShaderResourceView* views[]{last ? last->view.Get() : base,nullptr,params.Get()};
        if (layer.type!=2) {
            auto* mask=static_cast<ID3D11ShaderResourceView*>(layer.view);
            ComPtr<ID3D11Device> other;
            mask->GetDevice(&other);
            mask->GetDesc(&viewDesc);
            if (device.Get()!=other.Get() || viewDesc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D) return {};
            views[1]=mask;
        }
        auto* selected=pixel.Get();
        if (!layer.effect.empty()) {
            auto [it,fresh]=shaders.try_emplace(layer.effect);
            if (fresh && FAILED(device->CreatePixelShader(layer.effect.data(),layer.effect.size(),nullptr,
                &it->second))) return {};
            selected=it->second.Get();
        }
        const auto component=[&](unsigned shift){return float((layer.argb>>shift)&255)/255;};
        const Uniform data{layer.effect.empty() ? layer.blend : 0,layer.type,
            component(16),component(8),component(0),component(24)};
        ctx->UpdateSubresource(buffer.Get(),0,nullptr,&data,0,0);
        ctx->PSSetShader(selected,nullptr,0);
        ctx->OMSetRenderTargets(1,target.output.GetAddressOf(),nullptr);
        ctx->PSSetShaderResources(0,3,views);
        ctx->Draw(3,0);
        ID3D11ShaderResourceView* empty[3]{};
        ctx->PSSetShaderResources(0,3,empty);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        last=&target;
    }
    if (!last) return {};
    ctx->GenerateMips(last->view.Get());
    ComPtr<ID3D11CommandList> commands;
    if (FAILED(ctx->FinishCommandList(FALSE,&commands))) return {};
    ComPtr<ID3D11DeviceContext> immediate;
    device->GetImmediateContext(&immediate);
    immediate->ExecuteCommandList(commands.Get(),TRUE);
    return last->take();
}

}  // namespace orm::graphics
