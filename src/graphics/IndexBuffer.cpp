#include "orm/Graphics.h"
#include "obm/Topology.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>

namespace orm::graphics {

VertexBuffer::~VertexBuffer()
{
    if (handle_) static_cast<ID3D11Buffer*>(handle_)->Release();
}

std::vector<VertexBuffer> uploadVertices(void* source, std::span<const std::uint8_t> bytes,
    std::size_t partitions, bool rebind, bool gpuCopy)
{
    using Microsoft::WRL::ComPtr;
    if (!source || bytes.empty() || bytes.size()>65535u*64u || !partitions || partitions>128) return {};
    auto* previous=static_cast<ID3D11Buffer*>(source);
    D3D11_BUFFER_DESC desc{};
    previous->GetDesc(&desc);
    if (desc.BindFlags!=D3D11_BIND_VERTEX_BUFFER || desc.MiscFlags || desc.StructureByteStride ||
        desc.ByteWidth!=bytes.size()) return {};
    ComPtr<ID3D11Device> device;
    previous->GetDevice(&device);
    if (!device) return {};
    ComPtr<ID3D11DeviceContext> context;
    if (!rebind && gpuCopy && partitions>1) {
        device->GetImmediateContext(&context);
        if (!context) return {};
    }
    const bool dynamic=rebind || desc.Usage==D3D11_USAGE_DYNAMIC;
    desc.Usage=dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags=dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    const D3D11_SUBRESOURCE_DATA data{bytes.data(),desc.ByteWidth,0};
    std::vector<VertexBuffer> result;
    result.reserve(partitions);
    for (std::size_t i=0; i<partitions; ++i) {
        auto* first=i ? static_cast<ID3D11Buffer*>(result.front().get()) : nullptr;
        if (first && rebind) {
            first->AddRef();
            result.emplace_back(first);
        } else {
            ComPtr<ID3D11Buffer> replacement;
            const bool copy=first && gpuCopy;
            if (FAILED(device->CreateBuffer(&desc,copy ? nullptr : &data,&replacement))) return {};
            if (copy) context->CopyResource(replacement.Get(),first);
            result.emplace_back(replacement.Detach());
        }
    }
    if (FAILED(device->GetDeviceRemovedReason())) return {};
    return result;
}

bool immutableIndices(void* source)
{
    if (!source) return false;
    D3D11_BUFFER_DESC desc{};
    static_cast<ID3D11Buffer*>(source)->GetDesc(&desc);
    return (desc.BindFlags&D3D11_BIND_INDEX_BUFFER) && desc.Usage==D3D11_USAGE_IMMUTABLE;
}

// Use the buffer the renderer actually draws. Never assume the optional CPU
// triangle pointer is populated or points to global rather than local indices.
std::vector<std::uint16_t> readIndices(void* source,std::uint32_t triangles,std::uint32_t vertices,
    std::span<const std::uint16_t> stripLengths)
{
    using Microsoft::WRL::ComPtr;
    if (!source || !triangles || triangles>65535 || !vertices || vertices>65535) return {};
    auto* buffer=static_cast<ID3D11Buffer*>(source);
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    const auto read=obm::indexRead(desc.ByteWidth,triangles,stripLengths);
    if (!read || !(desc.BindFlags&D3D11_BIND_INDEX_BUFFER) || desc.StructureByteStride || desc.MiscFlags) return {};
    const auto size=read->words*2u;
    ComPtr<ID3D11Device> device;
    buffer->GetDevice(&device);
    if (!device) return {};
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    if (!context) return {};
    D3D11_BUFFER_DESC staging{};
    staging.ByteWidth=desc.ByteWidth;
    staging.Usage=D3D11_USAGE_STAGING;
    staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> copy;
    if (FAILED(device->CreateBuffer(&staging,nullptr,&copy))) return {};
    std::vector<std::uint16_t> indices(read->words);
    context->CopyResource(copy.Get(),buffer);
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(context->Map(copy.Get(),0,D3D11_MAP_READ,0,&map))) return {};
    if (map.pData) std::memcpy(indices.data(),map.pData,size);
    context->Unmap(copy.Get(),0);
    if (!map.pData) return {};
    if (read->strips) return obm::stripTriangles(indices,stripLengths,triangles,vertices);
    if (std::ranges::any_of(indices,[vertices](auto i) {return i>=vertices;})) return {};
    return indices;
}

}  // namespace orm::graphics
