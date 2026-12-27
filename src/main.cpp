#include "main_window.h"

#include <d2d1.h>
#include <dwrite.h>
#include <objbase.h>
#include <windows.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    // Enable Per-Monitor DPI v2 awareness programmatically in addition to manifest
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(comHr)) {
        MessageBoxW(nullptr, L"Failed to initialize COM.", L"MacroWorks", MB_OK | MB_ICONERROR);
        return 1;
    }

    ID2D1Factory* d2dFactory = nullptr;
    IDWriteFactory* dwriteFactory = nullptr;

    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2dFactory);
    if (SUCCEEDED(hr)) {
        hr = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(&dwriteFactory)
        );
    }

    if (FAILED(hr) || !d2dFactory || !dwriteFactory) {
        if (dwriteFactory) dwriteFactory->Release();
        if (d2dFactory) d2dFactory->Release();
        CoUninitialize();
        MessageBoxW(nullptr, L"Failed to initialize Direct2D / DirectWrite.", L"MacroWorks", MB_OK | MB_ICONERROR);
        return 1;
    }

    int exitCode = 0;
    {
        mw::MainWindow mainWindow(d2dFactory, dwriteFactory);
        if (!mainWindow.create(hInstance, nCmdShow)) {
            MessageBoxW(nullptr, L"Failed to create MacroWorks window.", L"MacroWorks", MB_OK | MB_ICONERROR);
            exitCode = 1;
        } else {
            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            exitCode = static_cast<int>(msg.wParam);
        }
    }

    dwriteFactory->Release();
    d2dFactory->Release();
    CoUninitialize();
    return exitCode;
}
