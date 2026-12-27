#include "orm/SculptView.h"
#include "SculptShaders.h"
#include "Deferred.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace orm::graphics {
namespace {
using Microsoft::WRL::ComPtr;
using Float4 = std::array<float,4>;

struct Vertex {
    Vec3 point,normal;
    sculpt::UV uv;
    float mask{};
};
struct Constants {
    Float4 right,up,forward,target,wire,tint,flags,brush,opposite,controls,projection;
};
static_assert(sizeof(Constants) == 176 && sizeof(Vertex) == 36 && sizeof(sculpt::Triangle) == 6);

Float4 with(Vec3 p,float w) {return {p.x,p.y,p.z,w};}
Float4 color(unsigned argb)
{
    const auto channel = [&](unsigned shift) {return float((argb>>shift)&255)/255;};
    return {channel(16),channel(8),channel(0),channel(24)};
}

ComPtr<ID3DBlob> shader(const char* name,const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(sculptShader,sizeof(sculptShader)-1,"ORM Sculpt",nullptr,nullptr,name,profile,
        D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors))) {
        if (errors) {
            const auto* message = static_cast<const char*>(errors->GetBufferPointer());
            std::fputs(message,stderr);
            OutputDebugStringA(message);
        }
        return {};
    }
    return code;
}

struct SurfaceBuffer {
    ComPtr<ID3D11Buffer> vertices,indices;
    ComPtr<ID3D11ShaderResourceView> diffuse,tint;
    Paint paint;
    UINT count{};
    std::size_t vertexCount{};
    const sculpt::Triangle* topology{};

    bool compatible(const sculpt::Mesh& mesh) const noexcept
    {
        const auto& shape=mesh.surface;
        return shape.triangles.data()==topology && shape.triangles.size()*3==count &&
            shape.points.size()==vertexCount && mesh.normals.size()==vertexCount &&
            mesh.masked.size()==vertexCount && (shape.uv.empty() || shape.uv.size()==vertexCount);
    }
    std::uint64_t version{};

    bool create(ID3D11Device& device,const sculpt::Mesh& mesh,Paint input)
    {
        paint = input;
        auto as2d = [&](void* ptr) -> ID3D11ShaderResourceView* {
            if (!ptr) return nullptr;
            auto* srv = static_cast<ID3D11ShaderResourceView*>(ptr);
            D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
            srv->GetDesc(&desc);
            ComPtr<ID3D11Device> owner;
            srv->GetDevice(&owner);
            return owner.Get() == &device && desc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D ? srv : nullptr;
        };
        diffuse = as2d(paint.diffuse);
        tint = as2d(paint.tintMap);
        const auto& shape = mesh.surface;
        count = static_cast<UINT>(shape.triangles.size()*3);
        topology = shape.triangles.data();
        vertexCount = shape.points.size();
        if (!compatible(mesh)) return false;
        D3D11_BUFFER_DESC desc{count*2,D3D11_USAGE_IMMUTABLE,D3D11_BIND_INDEX_BUFFER,0,0,0};
        D3D11_SUBRESOURCE_DATA data{shape.triangles.data(),0,0};
        if (FAILED(device.CreateBuffer(&desc,&data,&indices))) return false;
        desc = {static_cast<UINT>(shape.points.size()*sizeof(Vertex)),D3D11_USAGE_DEFAULT,D3D11_BIND_VERTEX_BUFFER,0,0,0};
        return SUCCEEDED(device.CreateBuffer(&desc,nullptr,&vertices));
    }

    void update(ID3D11DeviceContext& ctx,const sculpt::Mesh& mesh,std::vector<Vertex>& temporary)
    {
        if (version == mesh.revision) return;
        const auto& shape = mesh.surface;
        temporary.resize(shape.points.size());
        for (std::size_t i=0; i<temporary.size(); ++i) {
            temporary[i] = {shape.points[i],mesh.normals[i],shape.uv.empty() ? sculpt::UV{} : shape.uv[i],float(mesh.masked[i])};
        }
        ctx.UpdateSubresource(vertices.Get(),0,nullptr,temporary.data(),0,0);
    }
};

}  // namespace

struct SculptView::Data {
    const sculpt::Editor* owner{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11GeometryShader> geometry;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> constants;
    std::vector<SurfaceBuffer> surfaces;
    std::vector<Vertex> temporary;

    // The engine-loaded DDS always stays 1024 square. Render custom
    // dimensions into a private target, then sample it on the same GPU.
    ComPtr<ID3D11RenderTargetView> displayTarget;
    ComPtr<ID3D11ShaderResourceView> renderView;
    ComPtr<ID3D11VertexShader> blitVertex;
    ComPtr<ID3D11PixelShader> blitPixel;
    ComPtr<ID3D11SamplerState> clamp;
    UINT width{},height{};

    bool displayPipeline()
    {
        static const auto vs=shader("blitVertex","vs_5_0");
        static const auto ps=shader("blitPixel","ps_5_0");
        D3D11_SAMPLER_DESC filter{};
        filter.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        filter.AddressU=filter.AddressV=filter.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        filter.ComparisonFunc=D3D11_COMPARISON_NEVER;
        filter.MaxLOD=D3D11_FLOAT32_MAX;
        return vs && ps &&
            SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&blitVertex)) &&
            SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&blitPixel)) &&
            SUCCEEDED(device->CreateSamplerState(&filter,&clamp));
    }

    void blit(ID3D11DeviceContext& ctx)
    {
        const D3D11_VIEWPORT viewport{0,0,1024,1024,0,1};
        ctx.RSSetViewports(1,&viewport);
        ctx.OMSetRenderTargets(1,displayTarget.GetAddressOf(),nullptr);
        ctx.OMSetBlendState(nullptr,nullptr,0xffffffff);
        ctx.IASetInputLayout(nullptr);
        ctx.VSSetShader(blitVertex.Get(),nullptr,0);
        ctx.GSSetShader(nullptr,nullptr,0);
        ctx.PSSetShader(blitPixel.Get(),nullptr,0);
        ctx.PSSetSamplers(0,1,clamp.GetAddressOf());
        ctx.PSSetShaderResources(0,1,renderView.GetAddressOf());
        ctx.Draw(3,0);
    }

    bool pipeline()
    {
        static const auto vs = shader("vertexMain","vs_5_0");
        static const auto gs = shader("meshMain","gs_5_0");
        static const auto ps = shader("pixelMain","ps_5_0");
        constexpr D3D11_INPUT_ELEMENT_DESC attributes[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
        };
        if (!vs || !gs || !ps ||
            FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertex)) ||
            FAILED(device->CreateGeometryShader(gs->GetBufferPointer(),gs->GetBufferSize(),nullptr,&geometry)) ||
            FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixel)) ||
            FAILED(device->CreateInputLayout(attributes,4,vs->GetBufferPointer(),vs->GetBufferSize(),&layout))) return false;
        D3D11_RASTERIZER_DESC draw{};
        draw.FillMode = D3D11_FILL_SOLID;
        draw.CullMode = D3D11_CULL_NONE;
        draw.DepthClipEnable = TRUE;
        D3D11_BLEND_DESC alpha{};
        alpha.RenderTarget[0] = {TRUE,D3D11_BLEND_SRC_ALPHA,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,
            D3D11_BLEND_ONE,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,D3D11_COLOR_WRITE_ENABLE_ALL};
        D3D11_SAMPLER_DESC filter{};
        filter.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        filter.ComparisonFunc = D3D11_COMPARISON_NEVER;
        filter.MaxLOD = D3D11_FLOAT32_MAX;
        D3D11_BUFFER_DESC desc{sizeof(Constants),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER,0,0,0};
        return SUCCEEDED(device->CreateBuffer(&desc,nullptr,&constants)) &&
            SUCCEEDED(device->CreateRasterizerState(&draw,&raster)) &&
            SUCCEEDED(device->CreateBlendState(&alpha,&blend)) &&
            SUCCEEDED(device->CreateSamplerState(&filter,&sampler));
    }
};

SculptView::SculptView() = default;
SculptView::~SculptView() = default;

Texture SculptView::create(void* handle,const sculpt::Editor& editor,std::span<const Paint> paint,bool engineDisplay)
{
    data_.reset();
    if (!handle || editor.meshes().empty()) return {};
    auto state = std::make_unique<Data>();
    state->owner = &editor;
    if (!detail::deferred(*static_cast<ID3D11Device*>(handle),state->context,state->device) ||
        !state->pipeline()) return {};
    auto& device = *state->device.Get();
    const auto& camera = editor.camera();
    if (!camera.width || !camera.height || camera.width>4096 || camera.height>4096) return {};
    state->width=camera.width;
    state->height=camera.height;
    D3D11_TEXTURE2D_DESC desc{camera.width,camera.height,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},
        D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE,0,0};
    ComPtr<ID3D11Texture2D> image,depth;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device.CreateTexture2D(&desc,nullptr,&image)) ||
        FAILED(device.CreateShaderResourceView(image.Get(),nullptr,&view)) ||
        FAILED(device.CreateRenderTargetView(image.Get(),nullptr,&state->target))) return {};
    if (engineDisplay && (camera.width!=1024 || camera.height!=1024)) {
        if (!state->displayPipeline()) return {};
        state->renderView=std::move(view);
        auto scaled=desc;
        scaled.Width=scaled.Height=1024;
        image.Reset();
        if (FAILED(device.CreateTexture2D(&scaled,nullptr,&image)) ||
            FAILED(device.CreateShaderResourceView(image.Get(),nullptr,&view)) ||
            FAILED(device.CreateRenderTargetView(image.Get(),nullptr,&state->displayTarget))) return {};
    }
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device.CreateTexture2D(&desc,nullptr,&depth)) ||
        FAILED(device.CreateDepthStencilView(depth.Get(),nullptr,&state->depth))) return {};
    state->surfaces.resize(editor.meshes().size());
    for (std::size_t i=0; i<state->surfaces.size(); ++i) {
        if (!state->surfaces[i].create(device,editor.meshes()[i],i < paint.size() ? paint[i] : Paint{})) return {};
    }
    data_ = std::move(state);
    if (!draw(editor)) {
        data_.reset();
        return {};
    }
    Texture result;
    result.image = image.Detach();
    result.view = view.Detach();
    result.width = static_cast<std::uint16_t>(engineDisplay ? 1024 : camera.width);
    result.height = static_cast<std::uint16_t>(engineDisplay ? 1024 : camera.height);
    result.mips = 1;
    result.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    return result;
}

bool SculptView::draw(const sculpt::Editor& editor)
{
    if (!data_ || data_->owner!=&editor || data_->surfaces.size()!=editor.meshes().size()) return false;
    // Check before recording a single command. UpdateSubresource reads the
    // whole buffer even if the supplied replacement head has fewer points.
    for (std::size_t i=0;i<data_->surfaces.size();++i)
        if (!data_->surfaces[i].compatible(editor.meshes()[i])) return false;
    auto& s = *data_;
    auto& ctx = *s.context.Get();
    const auto& camera = editor.camera();
    if (camera.width!=s.width || camera.height!=s.height) return false;
    const auto basis = camera.axes();
    const D3D11_VIEWPORT area{0,0,float(camera.width),float(camera.height),0,1};
    const auto& settings=editor.settings();
    ctx.ClearRenderTargetView(s.target.Get(),settings.background.data());
    ctx.ClearDepthStencilView(s.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
    ctx.RSSetViewports(1,&area);
    ctx.RSSetState(s.raster.Get());
    ctx.OMSetRenderTargets(1,s.target.GetAddressOf(),s.depth.Get());
    ctx.OMSetBlendState(s.blend.Get(),nullptr,0xffffffff);
    ctx.IASetInputLayout(s.layout.Get());
    ctx.IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx.VSSetShader(s.vertex.Get(),nullptr,0);
    ctx.GSSetShader(s.geometry.Get(),nullptr,0);
    ctx.PSSetShader(s.pixel.Get(),nullptr,0);
    ctx.PSSetSamplers(0,1,s.sampler.GetAddressOf());
    ctx.VSSetConstantBuffers(0,1,s.constants.GetAddressOf());
    ctx.PSSetConstantBuffers(0,1,s.constants.GetAddressOf());

    const auto hover = editor.hover();
    const auto& brush = editor.brush();
    for (bool translucent : {false,true}) {
        for (std::size_t i=0; i<s.surfaces.size(); ++i) {
            const auto& mesh = editor.meshes()[i];
            const auto& shape = mesh.surface;
            auto& buffer = s.surfaces[i];
            const auto& material = buffer.paint;
            if (!shape.visible || material.opacity <= 0 ||
                (material.blending || material.opacity < 1) != translucent) continue;
            buffer.update(ctx,mesh,s.temporary);
            Constants c{};
            c.right = with(basis.x,-camera.pan.x);
            c.up = with(basis.z,-camera.pan.y);
            c.forward = with(basis.y,2*camera.scale()/float(camera.height));
            c.target = with(camera.target,2*camera.scale()/float(camera.width));
            c.projection={camera.radius,1.F/camera.radius,1.F,1000.F};
            c.wire = color(shape.wireColor);
            c.tint = {material.tint[0],material.tint[1],material.tint[2],material.opacity};
            c.flags = {buffer.diffuse ? 1.F : 0.F,buffer.tint ? 1.F : 0.F,material.alphaCutoff,
                shape.wireframe ? 1.F : 0.F};
            if (hover && hover->mesh == i) {
                c.brush = with(hover->point,brush.radius);
                if (brush.mirror && hover->opposite) c.opposite = with(*hover->opposite,brush.radius);
            }
            c.controls = {c.opposite[3] > 0 ? 1.F : 0.F,material.blending ? 1.F : 0.F,
                settings.drawPoint ? 1.F : 0.F,settings.drawRadius ? 1.F : 0.F};
            ctx.UpdateSubresource(s.constants.Get(),0,nullptr,&c,0,0);
            ID3D11ShaderResourceView* textures[]{buffer.diffuse.Get(),buffer.tint.Get()};
            ctx.PSSetShaderResources(0,2,textures);
            constexpr UINT stride = sizeof(Vertex), offset = 0;
            ctx.IASetVertexBuffers(0,1,buffer.vertices.GetAddressOf(),&stride,&offset);
            ctx.IASetIndexBuffer(buffer.indices.Get(),DXGI_FORMAT_R16_UINT,0);
            ctx.DrawIndexed(buffer.count,0,0);
        }
    }
    if (s.displayTarget) s.blit(ctx);
    ComPtr<ID3D11CommandList> commands;
    if (FAILED(ctx.FinishCommandList(FALSE,&commands)) || !commands) return false;
    ComPtr<ID3D11DeviceContext> immediate;
    s.device->GetImmediateContext(&immediate);
    if (!immediate) return false;
    immediate->ExecuteCommandList(commands.Get(),TRUE);
    if (FAILED(s.device->GetDeviceRemovedReason())) return false;
    for (std::size_t i=0; i<s.surfaces.size(); ++i) {
        if (editor.meshes()[i].surface.visible && s.surfaces[i].paint.opacity > 0) {
            s.surfaces[i].version = editor.meshes()[i].revision;
        }
    }
    return true;
}

}  // namespace orm::graphics
