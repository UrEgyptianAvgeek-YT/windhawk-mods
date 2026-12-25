// A plain, normal Windows window whose contents are the mod's XP controls:
// group box, check box, radio button, text field, chunked progress bar, push
// buttons and a scroll bar. Everything is drawn by `Controls::Draw` in one pass
// by the window itself, and everything works: click the check box, type in the
// field, turn the wheel, press the buttons.
//
// Not part of the mod submission: it links the mod's paint code into a normal
// program and does not need the Windhawk engine.
//
//   xptheme-controls.exe            1-4 switch style, Esc closes
//   xptheme-controls.exe --shot     writes controls-window.png next to it

#define RENDER_NO_MAIN
#include "render.cpp"

#include <windowsx.h>

#include <algorithm>

namespace {

constexpr int kClientWidth = 560;
constexpr int kClientHeight = 330;
constexpr int kScrollWidth = 17;

// Ids and rectangles. Everything is laid out from these, so the painting and
// the hit testing can never disagree.
constexpr int kGroup = 1;
constexpr int kCheck = 2;
constexpr int kRadio = 3;
constexpr int kEdit = 4;
constexpr int kProgress = 5;
constexpr int kOk = 6;
constexpr int kCancel = 7;
constexpr int kScroll = 8;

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

int g_style = 0;
bool g_checked = true;
bool g_radio = true;
int g_progressValue = 0;
int g_scroll = 0;
int g_hover = 0;
int g_pressed = 0;
bool g_dragging = false;
HFONT g_font = nullptr;
HWND g_window = nullptr;
HWND g_edit = nullptr;

void ApplyStyle(Scheme scheme) {
    g_settings.scheme = scheme;
    g_settings.roundedCorners = true;
    g_settings.contents = Contents::kControls;
    g_settings.everyWindow = true;
    g_settings.metrics =
        scheme == Scheme::kClassic ? kPresetClassic : kPresetLuna;
}

COLORREF FaceColour() {
    switch (kStyles[g_style].scheme) {
        case Scheme::kSilver:
            return RGB(0xE0, 0xDF, 0xE3);
        case Scheme::kClassic:
            return RGB(0xD4, 0xD0, 0xC8);
        default:
            return RGB(0xEC, 0xE9, 0xD8);
    }
}

RECT GroupRect() { return RECT{12, 10, kClientWidth - kScrollWidth - 12, 190}; }
RECT CheckRect() { return RECT{26, 36, 326, 54}; }
RECT RadioRect() { return RECT{26, 64, 326, 82}; }
RECT EditRect() { return RECT{26, 92, 276, 114}; }
RECT ProgressRect() { return RECT{26, 124, 276, 144}; }
RECT OkRect() { return RECT{kClientWidth - kScrollWidth - 200, kClientHeight - 44,
                            kClientWidth - kScrollWidth - 112, kClientHeight - 16}; }
RECT CancelRect() {
    return RECT{kClientWidth - kScrollWidth - 104, kClientHeight - 44,
                kClientWidth - kScrollWidth - 16, kClientHeight - 16};
}
RECT ScrollRect() {
    return RECT{kClientWidth - kScrollWidth, 0, kClientWidth, kClientHeight};
}

bool Inside(const RECT& rc, POINT at) {
    return at.x >= rc.left && at.x < rc.right && at.y >= rc.top && at.y < rc.bottom;
}

// ---- painting ----

void PaintGroupBox(HDC dc) {
    const RECT rc = GroupRect();
    Controls::Draw(Kind::kButton, dc, 4 /* BP_GROUPBOX */, 1, rc, nullptr, 96,
                   CLR_INVALID);
    RECT label{rc.left + 8, rc.top - 1, rc.right - 8, rc.top + 13};
    Fill(dc, RECT{label.left - 2, label.top, label.left + 92, label.top + 1},
         FaceColour());
    Text(dc, L"Appearance", label, RGB(0, 0, 0), g_font,
         DT_LEFT | DT_TOP | DT_SINGLELINE);
}

void PaintCheckBox(HDC dc) {
    const RECT rc = CheckRect();
    const int state = g_checked ? 5 : 1;
    const int box = 13;
    const RECT boxRect{rc.left, rc.top + (rc.bottom - rc.top - box) / 2,
                       rc.left + box, rc.top + (rc.bottom - rc.top - box) / 2 + box};
    Controls::Draw(Kind::kButton, dc, 3 /* BP_CHECKBOX */, state, boxRect,
                   nullptr, 96, CLR_INVALID);
    RECT text = rc;
    text.left = boxRect.right + 6;
    Text(dc, L"Use XP fonts", text, RGB(0, 0, 0), g_font,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void PaintRadio(HDC dc) {
    const RECT rc = RadioRect();
    const int state = g_radio ? 5 : 1;
    const int box = 13;
    const RECT boxRect{rc.left, rc.top + (rc.bottom - rc.top - box) / 2,
                       rc.left + box, rc.top + (rc.bottom - rc.top - box) / 2 + box};
    Controls::Draw(Kind::kButton, dc, 2 /* BP_RADIOBUTTON */, state, boxRect,
                   nullptr, 96, CLR_INVALID);
    RECT text = rc;
    text.left = boxRect.right + 6;
    Text(dc, L"Real sizes, for this sign-in only", text, RGB(0, 0, 0), g_font,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void PaintEditFrame(HDC dc) {
    Controls::Draw(Kind::kEdit, dc, 1 /* EP_EDITTEXT */,
                   GetFocus() == g_edit ? 5 : 1, EditRect(), nullptr, 96,
                   CLR_INVALID);
}

void PaintProgress(HDC dc) {
    const RECT rc = ProgressRect();
    Controls::Draw(Kind::kProgress, dc, 1 /* PP_BAR */, 1, rc, nullptr, 96,
                   CLR_INVALID);
    RECT inner = rc;
    InflateRect(&inner, -2, -2);
    const int filled = inner.left + (inner.right - inner.left) * g_progressValue / 100;
    const int chunk = 9;
    for (int x = inner.left; x + 6 < filled; x += chunk) {
        Controls::Draw(Kind::kProgress, dc, 5 /* PP_CHUNK */, 1,
                       RECT{x, inner.top, std::min(x + chunk - 2, filled),
                            inner.bottom},
                       nullptr, 96, CLR_INVALID);
    }
}

void PaintButton(HDC dc, HWND window, int id, const RECT& rc, const wchar_t* label,
                 bool isDefault) {
    int state = 1;
    if (!IsWindowEnabled(window)) {
        state = 4;
    } else if (g_pressed == id) {
        state = 3;
    } else if (g_hover == id) {
        state = 2;
    } else if (isDefault) {
        state = 5;
    }
    Controls::Draw(Kind::kButton, dc, 1 /* BP_PUSHBUTTON */, state, rc, nullptr,
                   96, CLR_INVALID);
    RECT text = rc;
    Text(dc, label, text, RGB(0, 0, 0), g_font,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (GetFocus() == window && id == g_hover) {
        RECT focus = rc;
        InflateRect(&focus, -4, -4);
        DrawFocusRect(dc, &focus);
    }
}

void PaintScrollBar(HDC dc) {
    const RECT rc = ScrollRect();
    const int arrow = kScrollWidth;
    Controls::Draw(Kind::kScrollBar, dc, 1 /* SBP_ARROWBTN */, 1,
                   RECT{rc.left, 0, rc.right, arrow}, nullptr, 96, CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 1, 5 /* down normal */,
                   RECT{rc.left, rc.bottom - arrow, rc.right, rc.bottom}, nullptr,
                   96, CLR_INVALID);

    const int trackTop = arrow;
    const int trackBottom = rc.bottom - arrow;
    const int thumbHeight = 60;
    const int span = trackBottom - trackTop - thumbHeight;
    const int thumbTop = trackTop + span * g_scroll / 100;

    Controls::Draw(Kind::kScrollBar, dc, 7 /* SBP_UPPERTRACKVERT */, 1,
                   RECT{rc.left, trackTop, rc.right, thumbTop}, nullptr, 96,
                   CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 3 /* SBP_THUMBBTNVERT */, 1,
                   RECT{rc.left, thumbTop, rc.right, thumbTop + thumbHeight},
                   nullptr, 96, CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 6 /* SBP_LOWERTRACKVERT */, 1,
                   RECT{rc.left, thumbTop + thumbHeight, rc.right, trackBottom},
                   nullptr, 96, CLR_INVALID);
}

// The whole client area, one pass, in z order.
void PaintClient(HWND window, HDC dc) {
    const RECT client{0, 0, kClientWidth, kClientHeight};
    Fill(dc, client, FaceColour());

    PaintGroupBox(dc);
    PaintCheckBox(dc);
    PaintRadio(dc);
    PaintEditFrame(dc);
    PaintProgress(dc);
    PaintButton(dc, window, kOk, OkRect(), L"OK", true);
    PaintButton(dc, window, kCancel, CancelRect(), L"Cancel", false);
    PaintScrollBar(dc);

    if (GetFocus() == window) {
        RECT focus = OkRect();
        InflateRect(&focus, -4, -4);
        DrawFocusRect(dc, &focus);
    }

    // With no child edit to paint itself (the --shot path), put its text in.
    if (gBase64) {
        RECT text = EditRect();
        InflateRect(&text, -3, -3);
        Text(dc, L"Tahoma 8 pt", text, RGB(0, 0, 0), g_font,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

// ---- interaction ----

void PlaceEdit(HWND window) {
    RECT rc = EditRect();
    InflateRect(&rc, -2, -2);
    SetWindowPos(g_edit, nullptr, rc.left, rc.top, rc.right - rc.left,
                 rc.bottom - rc.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void Select(int index) {
    if (index < 0 || index >= kStyleCount || index == g_style) {
        return;
    }
    g_style = index;
    ApplyStyle(kStyles[g_style].scheme);
    InvalidateRect(g_window, nullptr, FALSE);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            g_edit = CreateWindowExW(
                0, L"EDIT", L"Tahoma 8 pt",
                WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 10, 10,
                window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEdit)),
                reinterpret_cast<HINSTANCE>(GetWindowLongPtr(window, GWLP_HINSTANCE)),
                nullptr);
            if (g_edit) {
                SendMessage(g_edit, WM_SETFONT,
                            reinterpret_cast<WPARAM>(g_font), TRUE);
            }
            PlaceEdit(window);
            SetTimer(window, 1, 120, nullptr);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(window, &ps);
            PaintClient(window, dc);
            EndPaint(window, &ps);
            return 0;
        }

        case WM_PRINTCLIENT:
            PaintClient(window, reinterpret_cast<HDC>(wParam));
            return 0;

        case WM_CTLCOLOREDIT:
            SetBkColor(reinterpret_cast<HDC>(wParam), RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(
                static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        case WM_TIMER: {
            g_progressValue = (g_progressValue + 3) % 101;
            const RECT progress = ProgressRect();
            InvalidateRect(window, &progress, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            int hover = 0;
            if (Inside(OkRect(), at)) hover = kOk;
            if (Inside(CancelRect(), at)) hover = kCancel;
            if (hover != g_hover) {
                g_hover = hover;
                InvalidateRect(window, nullptr, FALSE);
            }
            if (g_dragging) {
                const RECT scroll = ScrollRect();
                const int span = scroll.bottom - 2 * kScrollWidth - 60;
                const int offset = at.y - kScrollWidth - 30;
                g_scroll = std::clamp(span > 0 ? offset * 100 / span : 0, 0, 100);
                InvalidateRect(window, &scroll, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            SetFocus(window);
            if (Inside(OkRect(), at)) {
                g_pressed = kOk;
            } else if (Inside(CancelRect(), at)) {
                g_pressed = kCancel;
            } else if (Inside(CheckRect(), at)) {
                g_checked = !g_checked;
            } else if (Inside(RadioRect(), at)) {
                g_radio = !g_radio;
            } else if (Inside(ScrollRect(), at)) {
                g_dragging = true;
            }
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const int pressed = g_pressed;
            g_pressed = 0;
            g_dragging = false;
            InvalidateRect(window, nullptr, FALSE);
            if (pressed == kOk && Inside(OkRect(), at)) {
                SetWindowTextW(window, L"Windows XP/2000 Theme Recreation — OK");
            } else if (pressed == kCancel && Inside(CancelRect(), at)) {
                DestroyWindow(window);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            g_scroll = std::clamp(
                g_scroll - GET_WHEEL_DELTA_WPARAM(wParam) * 25 / WHEEL_DELTA, 0,
                100);
            const RECT scroll = ScrollRect();
            InvalidateRect(window, &scroll, FALSE);
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam >= '1' && wParam < '1' + kStyleCount) {
                Select(static_cast<int>(wParam - '1'));
            } else if (wParam == VK_ESCAPE) {
                DestroyWindow(window);
            }
            return 0;

        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(window, nullptr, FALSE);
            return 0;

        case WM_CLOSE:
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            KillTimer(window, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(window, message, wParam, lParam);
}

}  // namespace

static bool SaveShot(const wchar_t* fileName) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kClientWidth;
    info.bmiHeader.biHeight = -kClientHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !dib || !bits) {
        return false;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    g_progressValue = 62;
    gBase64 = true;  // makes PaintClient put the edit's text in
    PaintClient(g_window, dc);
    GdiFlush();

    std::vector<uint8_t> rgb(static_cast<size_t>(kClientWidth) * kClientHeight * 3);
    const auto* pixels = static_cast<const uint8_t*>(bits);
    for (int y = 0; y < kClientHeight; y++) {
        for (int x = 0; x < kClientWidth; x++) {
            const uint8_t* from =
                pixels + (static_cast<size_t>(y) * kClientWidth + x) * 4;
            uint8_t* to = rgb.data() + (static_cast<size_t>(y) * kClientWidth + x) * 3;
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
        }
    }

    const std::wstring full = OutputDir() + L"\\" + fileName;
    char path[1024];
    ::WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, path, sizeof(path),
                          nullptr, nullptr);
    const bool ok = png::Write(path, kClientWidth, kClientHeight, rgb);
    std::printf("%s %s\n", ok ? "wrote" : "FAILED", path);
    if (ok) {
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
    DeleteObject(dib);
    DeleteDC(dc);
    return ok;
}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int show) {
    SetProcessDPIAware();

    const bool shot = commandLine && wcsstr(commandLine, L"--shot");
    gBase64 = commandLine && wcsstr(commandLine, L"--base64");

    ApplyStyle(kStyles[0].scheme);
    g_font = MakeFont(L"Tahoma", 8, false);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"WindhawkXPControlsWindow";
    if (!RegisterClassExW(&wc)) {
        return 1;
    }

    RECT frame{0, 0, kClientWidth, kClientHeight};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);
    g_window = CreateWindowExW(
        0, wc.lpszClassName, L"Windows XP/2000 Theme Recreation",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
        instance, nullptr);
    if (!g_window) {
        return RenderAll() ? 0 : 1;
    }

    ShowWindow(g_window, show);
    UpdateWindow(g_window);

    if (shot) {
        SaveShot(L"controls-window.png");
        DestroyWindow(g_window);
        return 0;
    }

    MSG message{};
    while (GetMessage(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return 0;
}
