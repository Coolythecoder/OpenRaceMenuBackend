#pragma once

#include <d3d11.h>
#include <utility>
#include <wrl/client.h>

namespace orm::graphics::detail {

// A graphics injector may wrap the game device and its shaders but pass
// through an unwrapped deferred context. Create every object recorded on
// that context through its own device, including the scene's shaders.
template<class Factory>
bool deferred(Factory& factory, Microsoft::WRL::ComPtr<ID3D11DeviceContext>& context,
    Microsoft::WRL::ComPtr<ID3D11Device>& device)
{
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> recording;
    if (FAILED(factory.CreateDeferredContext(0,recording.GetAddressOf())) || !recording ||
        recording->GetType()!=D3D11_DEVICE_CONTEXT_DEFERRED) return false;
    Microsoft::WRL::ComPtr<ID3D11Device> owner;
    recording->GetDevice(&owner);
    if (!owner) return false;
    context=std::move(recording);
    device=std::move(owner);
    return true;
}

}  // namespace orm::graphics::detail
