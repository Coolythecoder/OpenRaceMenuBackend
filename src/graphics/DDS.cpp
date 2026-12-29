#include "orm/Graphics.h"

#include <algorithm>
#include <d3d11.h>
#include <DirectXTex.h>
#include <wrl/client.h>

namespace orm::graphics {

std::size_t storage(void* handle)
{
    using Microsoft::WRL::ComPtr;
    if (!handle) return 0;
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> texture;
    static_cast<ID3D11ShaderResourceView*>(handle)->GetResource(&resource);
    if (!resource || FAILED(resource.As(&texture))) return 0;
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.SampleDesc.Count!=1) return 0;
    std::size_t total=0;
    for (unsigned level=0;level<desc.MipLevels;++level) {
        std::size_t pitch=0,bytes=0;
        if (FAILED(DirectX::ComputePitch(desc.Format,std::max(1U,desc.Width>>level),
                std::max(1U,desc.Height>>level),pitch,bytes))) return 0;
        total+=bytes*desc.ArraySize;
    }
    return total;
}

bool matchesTexture(const Texture& source,void* loadedView)
{
    using Microsoft::WRL::ComPtr;
    if (!source || !loadedView) return false;
    auto* view=static_cast<ID3D11ShaderResourceView*>(loadedView);
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    view->GetDesc(&desc);
    if ((source.slices==1 ? desc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D || desc.Texture2D.MostDetailedMip :
        source.slices!=6 || desc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURECUBE || desc.TextureCube.MostDetailedMip) ||
        (desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return false;
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> texture;
    view->GetResource(&resource);
    if (!resource || FAILED(resource.As(&texture))) return false;
    D3D11_TEXTURE2D_DESC dst{};
    texture->GetDesc(&dst);
    if (dst.Width!=source.width || dst.Height!=source.height || dst.ArraySize!=source.slices ||
        dst.SampleDesc.Count!=1 || dst.MipLevels!=source.mips) return false;
    ComPtr<ID3D11Device> a,b;
    static_cast<ID3D11Texture2D*>(source.image)->GetDevice(&a);
    texture->GetDevice(&b);
    return a && a.Get()==b.Get();
}

bool copyDisplay(const Texture& source,void* destinationView)
{
    using Microsoft::WRL::ComPtr;
    if (!source || !destinationView) return false;
    auto* image=static_cast<ID3D11Texture2D*>(source.image);
    auto* view=static_cast<ID3D11ShaderResourceView*>(destinationView);
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    view->GetDesc(&srv);
    if (srv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D || srv.Texture2D.MostDetailedMip ||
        (srv.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && srv.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return false;
    ComPtr<ID3D11Resource> resource;
    view->GetResource(&resource);
    ComPtr<ID3D11Texture2D> display;
    if (!resource || FAILED(resource.As(&display)) || display.Get()==image) return false;
    D3D11_TEXTURE2D_DESC src{},dst{};
    image->GetDesc(&src);
    display->GetDesc(&dst);
    if (src.ArraySize!=1 || src.Width!=dst.Width || src.Height!=dst.Height || src.Format!=DXGI_FORMAT_R8G8B8A8_UNORM ||
        dst.Usage!=D3D11_USAGE_DEFAULT || dst.ArraySize!=1 || dst.MipLevels!=1 ||
        src.SampleDesc.Count!=1 || dst.SampleDesc.Count!=1) return false;
    ComPtr<ID3D11Device> a,b;
    image->GetDevice(&a);
    display->GetDevice(&b);
    if (!a || a.Get()!=b.Get()) return false;
    ComPtr<ID3D11DeviceContext> ctx;
    a->GetImmediateContext(&ctx);
    if (!ctx) return false;
    ctx->CopySubresourceRegion(display.Get(),0,0,0,0,image,0,nullptr);
    return SUCCEEDED(a->GetDeviceRemovedReason());
}

static bool decodeTint(std::string_view dds,DirectX::ScratchImage& pixels)
{
    if (!dds.starts_with("DDS ") || dds.size() > 128*1024*1024) return false;
    DirectX::TexMetadata meta{};
    const auto* raw = reinterpret_cast<const std::uint8_t*>(dds.data());
    if (FAILED(DirectX::GetMetadataFromDDSMemory(raw,dds.size(),DirectX::DDS_FLAGS_NONE,meta)) ||
        meta.dimension != DirectX::TEX_DIMENSION_TEXTURE2D || meta.arraySize != 1 || meta.depth != 1 ||
        !meta.width || !meta.height || meta.width > 8192 || meta.height > 8192 || meta.mipLevels > 14 ||
        meta.width*meta.height > 16*1024*1024 || DirectX::IsTypeless(meta.format) ||
        DirectX::IsDepthStencil(meta.format) || DirectX::IsVideo(meta.format) ||
        DirectX::BitsPerPixel(meta.format) > 64) return false;
    return SUCCEEDED(DirectX::LoadFromDDSMemory(raw,dds.size(),DirectX::DDS_FLAGS_NONE,nullptr,pixels));
}

bool validTint(std::string_view dds)
{
    DirectX::ScratchImage pixels;
    return decodeTint(dds,pixels);
}

Texture uploadTint(void* device,std::string_view dds)
{
    using Microsoft::WRL::ComPtr;
    DirectX::ScratchImage pixels;
    if (!device || !decodeTint(dds,pixels)) return {};
    const auto& meta=pixels.GetMetadata();
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(DirectX::CreateShaderResourceView(static_cast<ID3D11Device*>(device),
        pixels.GetImages(),pixels.GetImageCount(),meta,&view)) || !view) return {};
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> image;
    view->GetResource(&resource);
    if (!resource || FAILED(resource.As(&image))) return {};
    D3D11_TEXTURE2D_DESC desc{};
    image->GetDesc(&desc);
    if (desc.Width!=meta.width || desc.Height!=meta.height || desc.ArraySize!=1 ||
        desc.MipLevels!=meta.mipLevels || desc.Format!=meta.format || desc.Format>UINT8_MAX) return {};
    Texture result;
    result.width=static_cast<std::uint16_t>(desc.Width);
    result.height=static_cast<std::uint16_t>(desc.Height);
    result.mips=static_cast<std::uint8_t>(desc.MipLevels);
    result.format=static_cast<std::uint8_t>(desc.Format);
    result.image=image.Detach();
    result.view=view.Detach();
    return result;
}

static std::string capture(void* handle,void* fallbackImage,bool material)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Resource> resource;
    if (handle) static_cast<ID3D11ShaderResourceView*>(handle)->GetResource(&resource);
    if (!resource && fallbackImage) resource = static_cast<ID3D11Resource*>(fallbackImage);
    if (!resource) return {};
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(resource.As(&texture))) return {};
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    const bool cube=material && desc.ArraySize==6 && (desc.MiscFlags&D3D11_RESOURCE_MISC_TEXTURECUBE);
    if ((!cube && desc.ArraySize!=1) || desc.Width>8192 || desc.Height>8192 ||
        std::uint64_t(desc.Width)*desc.Height*desc.ArraySize>(material ? 64U : 16U)*1024*1024 ||
        desc.SampleDesc.Count!=1) return {};
    ComPtr<ID3D11Device> device;
    texture->GetDevice(&device);
    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext(&ctx);
    DirectX::ScratchImage image;
    if (FAILED(DirectX::CaptureTexture(device.Get(),ctx.Get(),texture.Get(),image))) return {};
    // D3D may use a typeless backing image for its linear and sRGB views.
    if (DirectX::IsTypeless(image.GetMetadata().format)) {
        if (!handle) return {};
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        static_cast<ID3D11ShaderResourceView*>(handle)->GetDesc(&view);
        if (!image.OverrideFormat(view.Format)) return {};
    }
    DirectX::Blob dds;
    if (FAILED(DirectX::SaveToDDSMemory(image.GetImages(),image.GetImageCount(),image.GetMetadata(),
            DirectX::DDS_FLAGS_NONE,dds))) return {};
    DirectX::TexMetadata metadata;
    if (FAILED(DirectX::GetMetadataFromDDSMemory(dds.GetBufferPointer(),dds.GetBufferSize(),
            DirectX::DDS_FLAGS_NONE,metadata)) || metadata.width != desc.Width || metadata.height != desc.Height ||
        metadata.arraySize!=desc.ArraySize || metadata.IsCubemap()!=cube) return {};
    return {reinterpret_cast<const char*>(dds.GetBufferPointer()),dds.GetBufferSize()};
}

std::string captureDDS(void* handle,void* fallbackImage) {return capture(handle,fallbackImage,false);}
std::string captureTextureDDS(void* handle) {return capture(handle,nullptr,true);}

}  // namespace orm::graphics
