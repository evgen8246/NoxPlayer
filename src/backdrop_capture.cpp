#include "backdrop_capture.hpp"

#include <d3d11_4.h>
#include <dwmapi.h>
#include <roapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/event.h>
#include <wrl/ftm.h>
#include <wrl/implements.h>
#include <wrl/wrappers/corewrappers.h>

#include <utility>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::Implements;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::Wrappers::HStringReference;

namespace foundation = ABI::Windows::Foundation;
namespace graphics = ABI::Windows::Graphics;
namespace capture = ABI::Windows::Graphics::Capture;
namespace direct3d = ABI::Windows::Graphics::DirectX::Direct3D11;

namespace {

constexpr auto kPixelFormat =
    graphics::DirectX::DirectXPixelFormat::DirectXPixelFormat_B8G8R8A8UIntNormalized;
constexpr INT32 kFrameBuffers = 2;

using FrameHandler = foundation::ITypedEventHandler<capture::Direct3D11CaptureFramePool*, IInspectable*>;

template<class T>
void close(ComPtr<T>& object) {
    ComPtr<foundation::IClosable> closable;
    if (object && SUCCEEDED(object.As(&closable))) closable->Close();
    object.Reset();
}

bool software_adapter(IDXGIDevice* device) {
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    return FAILED(device->GetAdapter(&adapter)) || FAILED(adapter->GetDesc(&desc)) ||
        (desc.VendorId == 0x1414 && desc.DeviceId == 0x8c);
}

} // namespace

bool BackdropCapture::start(HWND source, HWND listener, ID3D11Device* device) {
    stop();
    ComPtr<IDXGIDevice> dxgi;
    if (!source || !device || FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) ||
        software_adapter(dxgi.Get())) return false;

    // Capture copies frames into this device's textures from its own thread.
    ComPtr<ID3D11Multithread> threading;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&threading)))) return false;
    threading->SetMultithreadProtected(TRUE);

    ComPtr<IInspectable> inspectable;
    ComPtr<IGraphicsCaptureItemInterop> items;
    ComPtr<capture::IGraphicsCaptureItem> item;
    ComPtr<capture::IDirect3D11CaptureFramePoolStatics2> pools;
    ComPtr<capture::IGraphicsCaptureSession2> cursor;
    ComPtr<capture::IGraphicsCaptureSession3> border;
    ComPtr<capture::IGraphicsCaptureSession> session;
    if (item_source_ != source) {
        item_.Reset();
        item_source_ = source;
    }
    if (FAILED(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), &inspectable)) ||
        FAILED(inspectable.As(&device_)) ||
        FAILED(RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem).Get(),
            IID_PPV_ARGS(&items))) ||
        (!item_ && FAILED(items->CreateForWindow(source, IID_PPV_ARGS(&item_)))) ||
        FAILED(item_.CopyTo(&item)) ||
        FAILED(item->get_Size(&size_)) ||
        FAILED(RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool).Get(),
            IID_PPV_ARGS(&pools))) ||
        FAILED(pools->CreateFreeThreaded(device_.Get(), kPixelFormat, kFrameBuffers, size_, &pool_)) ||
        FAILED(pool_->CreateCaptureSession(item.Get(), &session)) ||
        FAILED(session.As(&cursor)) || FAILED(cursor->put_IsCursorCaptureEnabled(FALSE)) ||
        FAILED(session.As(&border)) || FAILED(border->put_IsBorderRequired(FALSE))) {
        close(session);
        stop();
        return false;
    }

    // Runs on a system thread, so it may only touch the window handle.
    const auto on_frame = Callback<Implements<RuntimeClassFlags<Microsoft::WRL::ClassicCom>, FrameHandler, FtmBase>>(
        [listener](capture::IDirect3D11CaptureFramePool*, IInspectable*) -> HRESULT {
            InvalidateRect(listener, nullptr, FALSE);
            return S_OK;
        });
    if (on_frame) frame_handler_registered_ = SUCCEEDED(pool_->add_FrameArrived(on_frame.Get(), &frame_token_));
    if (!frame_handler_registered_ || FAILED(session->StartCapture())) {
        close(session);
        stop();
        return false;
    }
    source_ = source;
    session_ = std::move(session);
    return true;
}

void BackdropCapture::stop() {
    if (pool_ && frame_handler_registered_) pool_->remove_FrameArrived(frame_token_);
    frame_handler_registered_ = false;
    frame_token_ = {};
    surface_.Reset();
    close(session_);
    close(frame_);
    close(pool_);
    device_.Reset();
    source_ = nullptr;
    size_ = {};
}

void BackdropCapture::reset() {
    stop();
    item_.Reset();
    item_source_ = nullptr;
}

bool BackdropCapture::update() {
    if (!pool_) return false;
    ComPtr<capture::IDirect3D11CaptureFrame> newest;
    for (ComPtr<capture::IDirect3D11CaptureFrame> next;
         SUCCEEDED(pool_->TryGetNextFrame(&next)) && next;) {
        close(newest);
        newest = std::move(next);
    }
    if (!newest) return false;

    graphics::SizeInt32 size{};
    ComPtr<direct3d::IDirect3DSurface> surface;
    ComPtr<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
    ComPtr<IDXGISurface> pixels;
    if (FAILED(newest->get_ContentSize(&size)) || FAILED(newest->get_Surface(&surface)) ||
        FAILED(surface.As(&access)) || FAILED(access->GetInterface(IID_PPV_ARGS(&pixels)))) {
        close(newest);
        return false;
    }
    surface_ = std::move(pixels);
    close(frame_);
    frame_ = std::move(newest);
    if (size.Width != size_.Width || size.Height != size_.Height) {
        // The current frame stays valid. The next one has the new size.
        size_ = size;
        pool_->Recreate(device_.Get(), kPixelFormat, kFrameBuffers, size_);
    }
    return true;
}

POINT BackdropCapture::client_offset() const {
    RECT frame{};
    POINT client{};
    if (!source_ || !ClientToScreen(source_, &client) ||
        FAILED(DwmGetWindowAttribute(source_, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame)))) return {};
    return {client.x - frame.left, client.y - frame.top};
}
