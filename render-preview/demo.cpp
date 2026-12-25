// Live preview: the mod's own painting, on screen, with the four styles one
// click apart. Everything inside the preview card is drawn by
// `Paint::DrawPart` / `Controls::Draw` from the mod source; only the window
// frame around it, the style buttons and the caption below are plain Win32.
//
// Not part of the mod submission: it links the mod's paint code into a normal
// program and does not need the Windhawk engine.

#define RENDER_NO_MAIN
#include "render.cpp"

#include <windowsx.h>

namespace {

constexpr int kMargin = 16;
constexpr int kButtonWidth = 180;
constexpr int kButtonHeight = 30;
constexpr int kButtonGap = 8;
constexpr int kPanelWidth = kWidth + 2 * kMargin;
constexpr int kPanelHeight =
    kHeight + kMargin + kButtonHeight + kMargin + 22;

struct Style {
    Scheme scheme;
    const wchar_t* name;
};

constexpr Style kStyles[] = {
    {Scheme::kLuna10, L"Luna10 Blue"},
    {Scheme::kOlive, L"Olive Green"},
    {Scheme::kSilver, L"Silver"},
    {Scheme::kClassic, L"Windows Classic"},
};
constexpr int kStyleCount = static_cast<int>(ARRAYSIZE(kStyles));

int g_current = 0;
int g_hover = -1;
int g_pressed = -1;
HBITMAP g_canvas = nullptr;
HDC g_canvasDc = nullptr;

// The preview card: a fresh 780x340 bitmap painted by the mod's code.
void BuildCanvas() {
    if (g_canvas) {
        DeleteObject(g_canvas);
        g_canvas = nullptr;
    }
    if (!g_canvasDc) {
        g_canvasDc = CreateCompatibleDC(nullptr);
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kWidth;
    info.bmiHeader.biHeight = -kHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    g_canvas = CreateDIBSection(g_canvasDc, &info, DIB_RGB_COLORS, &bits,
                                nullptr, 0);
    if (!g_canvas) {
        return;
    }
    // The bitmap stays selected in this DC for good: everything that reads the
    // card (the window and --shot) blits straight out of it.
    SelectObject(g_canvasDc, g_canvas);
    DrawStyle(g_canvasDc, kStyles[g_current].scheme);
    GdiFlush();
}

RECT ButtonRect(int index) {
    const int total = kStyleCount * kButtonWidth + (kStyleCount - 1) * kButtonGap;
    const int left = (kPanelWidth - total) / 2 + index * (kButtonWidth + kButtonGap);
    const int top = kMargin + kHeight + kMargin;
    return RECT{left, top, left + kButtonWidth, top + kButtonHeight};
}

int ButtonAt(POINT at) {
    for (int i = 0; i < kStyleCount; i++) {
        const RECT rc = ButtonRect(i);
        if (at.x >= rc.left && at.x < rc.right && at.y >= rc.top &&
            at.y < rc.bottom) {
            return i;
        }
    }
    return -1;
}

// The strip below the preview: one push button per style, drawn by the mod.
void DrawButtons(HDC dc) {
    HFONT font = MakeFont(L"Tahoma", 8, false);
    for (int i = 0; i < kStyleCount; i++) {
        const RECT rc = ButtonRect(i);
        int state = 1;  // BP_PUSHBUTTON, normal
        if (i == g_current) {
            state = 5;  // defaulted: the one you're looking at
        } else if (i == g_pressed) {
            state = 3;  // pressed
        } else if (i == g_hover) {
            state = 2;  // hot
        }
        Control(dc, Kind::kButton, 1 /* BP_PUSHBUTTON */, state, rc);
        Text(dc, kStyles[i].name, rc, RGB(0, 0, 0), font,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    const RECT hint{kMargin, kMargin + kHeight + kMargin + kButtonHeight,
                    kPanelWidth - kMargin,
                    kMargin + kHeight + kMargin + kButtonHeight + 20};
    Text(dc, L"The card above is drawn by the mod's paint code. Click a style, "
             L"or press 1-4.",
         hint, RGB(64, 64, 64), font, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DeleteObject(font);
}

// The whole panel: preview card, style buttons, hint. Used for the window and,
// with --shot, to write the same picture to a file.
void PaintPanel(HDC dc, int width, int height) {
    RECT client{0, 0, width, height};
    Fill(dc, client, RGB(0xEC, 0xE9, 0xD8));
    if (g_canvas && g_canvasDc) {
        BitBlt(dc, kMargin, kMargin, kWidth, kHeight, g_canvasDc, 0, 0, SRCCOPY);
    }
    DrawButtons(dc);
}

void OnPaint(HWND window) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);

    RECT client{};
    GetClientRect(window, &client);
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP back = CreateCompatibleBitmap(dc, client.right, client.bottom);
    HGDIOBJ oldBack = SelectObject(memory, back);

    PaintPanel(memory, client.right, client.bottom);

    BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);

    SelectObject(memory, oldBack);
    DeleteObject(back);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

// --shot: no window at all, just the panel for each style as a PNG, which is
// also how this gets checked on a machine with no display.
bool SavePanel(int index, const wchar_t* fileName) {
    const int saved = g_current;
    g_current = index;
    BuildCanvas();
    g_current = saved;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kPanelWidth;
    info.bmiHeader.biHeight = -kPanelHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap =
        CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bitmap || !bits) {
        return false;
    }
    HGDIOBJ old = SelectObject(dc, bitmap);
    const int current = g_current;
    g_current = index;
    PaintPanel(dc, kPanelWidth, kPanelHeight);
    g_current = current;
    GdiFlush();

    const auto* pixels = static_cast<const uint8_t*>(bits);
    std::vector<uint8_t> rgb(static_cast<size_t>(kPanelWidth) * kPanelHeight * 3);
    for (int y = 0; y < kPanelHeight; y++) {
        for (int x = 0; x < kPanelWidth; x++) {
            const uint8_t* from =
                pixels + (static_cast<size_t>(y) * kPanelWidth + x) * 4;
            uint8_t* to = rgb.data() +
                          (static_cast<size_t>(y) * kPanelWidth + x) * 3;
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
        }
    }

    const std::wstring full = OutputDir() + L"\\" + fileName;
    char path[1024];
    ::WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, path, sizeof(path),
                          nullptr, nullptr);
    const bool ok = png::Write(path, kPanelWidth, kPanelHeight, rgb);
    std::printf("%s %s\n", ok ? "wrote" : "FAILED", path);
    if (ok && gBase64) {
        if (FILE* file = std::fopen(path, "rb")) {
            std::vector<uint8_t> encoded;
            uint8_t chunk[65536];
            for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), file)) > 0;) {
                encoded.insert(encoded.end(), chunk, chunk + n);
            }
            std::fclose(file);
            PrintBase64(path, encoded);
        }
    }

    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    BuildCanvas();  // back to the selected style
    return ok;
}

void Select(int index, HWND window) {
    if (index < 0 || index >= kStyleCount || index == g_current) {
        return;
    }
    g_current = index;
    BuildCanvas();
    InvalidateRect(window, nullptr, FALSE);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            OnPaint(window);
            return 0;
        case WM_MOUSEMOVE: {
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int hover = ButtonAt(at);
            if (hover != g_hover) {
                g_hover = hover;
                InvalidateRect(window, nullptr, FALSE);
            }
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_hover != -1) {
                g_hover = -1;
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            g_pressed = ButtonAt(at);
            if (g_pressed != -1) {
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int hit = ButtonAt(at);
            if (hit != -1 && hit == g_pressed) {
                Select(hit, window);
            }
            g_pressed = -1;
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam >= '1' && wParam < '1' + kStyleCount) {
                Select(static_cast<int>(wParam - '1'), window);
            }
            if (wParam == VK_ESCAPE) {
                DestroyWindow(window);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(window, message, wParam, lParam);
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int show) {
    SetProcessDPIAware();

    if (commandLine && wcsstr(commandLine, L"--base64")) {
        gBase64 = true;
    }
    if (commandLine && wcsstr(commandLine, L"--shot")) {
        bool ok = true;
        ok &= SavePanel(0, L"preview-window-blue.png");
        ok &= SavePanel(1, L"preview-window-olive.png");
        ok &= SavePanel(2, L"preview-window-silver.png");
        ok &= SavePanel(3, L"preview-window-classic.png");
        return ok ? 0 : 1;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"WindhawkXPThemePreview";
    if (!RegisterClassExW(&wc)) {
        return 1;
    }

    RECT frame{0, 0, kPanelWidth, kPanelHeight};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND window = CreateWindowExW(
        0, wc.lpszClassName, L"Windows XP/2000 Theme Recreation — preview",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
        instance, nullptr);
    if (!window) {
        // No windowing system (for example a video-less Wine): still useful,
        // so write the four PNGs next to the program instead.
        return RenderAll() ? 0 : 1;
    }

    BuildCanvas();
    ShowWindow(window, show);
    UpdateWindow(window);

    MSG message{};
    while (GetMessage(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }

    if (g_canvas) {
        DeleteObject(g_canvas);
    }
    if (g_canvasDc) {
        DeleteDC(g_canvasDc);
    }
    return 0;
}
