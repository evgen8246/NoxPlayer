#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.graphics.capture.h>
#include <wrl/client.h>

// Supplies the video under the overlay so that glass can blur it. Libmpv draws
// into its own swap chain, so the picture comes from Windows.Graphics.Capture
// of the player window. That capture never includes the overlay itself.
//
// Unavailable before Windows 11, where the system draws a border around a
// captured window, and on a software renderer. The caller then draws flat glass.
class BackdropCapture {
public:
    ~BackdropCapture() { stop(); }

    // Every new frame invalidates the listener window.
    bool start(HWND source, HWND listener, ID3D11Device* device);
    void stop();
    void reset();
    bool active() const { return session_ != nullptr; }

    // Takes the newest frame. Returns true when the surface changed.
    bool update();
    // Valid until the next update() or stop(). Null before the first frame.
    IDXGISurface* surface() const { return surface_.Get(); }
    // Position of the source window's client area inside the frame, in pixels.
    POINT client_offset() const;

private:
    // Creating a capture item repeatedly can retain a Windows ALPC port per session.
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem> item_;
    HWND item_source_ = nullptr;
    HWND source_ = nullptr;
    ABI::Windows::Graphics::SizeInt32 size_{};
    EventRegistrationToken frame_token_{};
    bool frame_handler_registered_ = false;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice> device_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IDirect3D11CaptureFramePool> pool_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureSession> session_;
    // The pool reuses a texture once its frame is released.
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IDirect3D11CaptureFrame> frame_;
    Microsoft::WRL::ComPtr<IDXGISurface> surface_;
};
