#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orm::graphics {

// Raw COM handles keep Windows SDK definitions out of the CommonLib headers.
// Texture owns exactly one reference to both handles until they are detached.
struct Texture {
    void* image{};
    void* view{};
    std::uint16_t width{}, height{};
    std::uint8_t mips{}, format{}, slices{1};
    Texture() = default;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&&) noexcept;
    Texture& operator=(Texture&&) noexcept;
    ~Texture();
    explicit operator bool() const {return image && view;}
    void detach() {image = view = nullptr;}
};

struct Layer {
    void* view{};
    std::uint32_t argb{}, type{}, blend{};
    // Optional validated ps_5_0 bytecode. The caller owns the bytes for the draw.
    std::string_view effect{};
};

class VertexBuffer {
public:
    explicit VertexBuffer(void* owned) noexcept : handle_(owned) {}
    VertexBuffer(VertexBuffer&& other) noexcept : handle_(other.detach()) {}
    VertexBuffer(const VertexBuffer&) = delete;
    VertexBuffer& operator=(const VertexBuffer&) = delete;
    ~VertexBuffer();
    void* get() const { return handle_; }
    void* detach() noexcept { auto* p=handle_; handle_=nullptr; return p; }
private:
    void* handle_{};
};

// Call on the render thread or under the engine renderer lock.
// Every returned slot owns one COM reference. No original buffer is modified.
std::vector<VertexBuffer> uploadVertices(void* source, std::span<const std::uint8_t> bytes,
    std::size_t partitions, bool rebind, bool gpuCopy);
bool immutableIndices(void* source);
std::vector<std::uint16_t> readIndices(void* source,std::uint32_t triangles,std::uint32_t vertices,
    std::span<const std::uint16_t> stripLengths={});
bool effectName(std::string_view name);
std::string effectCode(std::string_view name,std::string_view input,bool binary);
std::size_t storage(void* view);
std::string captureTextureDDS(void* handle);
Texture composite(void* baseView, std::span<const Layer> layers);
Texture upload(void* device, unsigned width, unsigned height, std::span<const std::uint32_t> rgba);
std::vector<std::uint32_t> pixels(const Texture& image,unsigned slice=0);
// Copy to the display DDS through its engine-created shader resource view.
bool copyDisplay(const Texture& source,void* destinationView);
bool matchesTexture(const Texture& source,void* loadedView);
std::string captureDDS(void* view,void* fallbackImage = nullptr);
bool validTint(std::string_view dds);
// A staged CharGen path can be overwritten while the old texture is live.
// Build an independent image and preserve the original format and mip chain.
Texture uploadTint(void* device,std::string_view dds);

}  // namespace orm::graphics
