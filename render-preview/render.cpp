// Renders the mod's own artwork (title bar, caption buttons, frames and XP
// controls) into PNG files, by linking the mod's painting code into a plain
// Win32 program. Nothing is emulated: every pixel comes from
// `Paint::DrawPart` and `Controls::Draw` in the mod source.
//
// Build and run:
//   ./build.sh          (needs clang or zig targeting Windows, see the script)
//   render-preview.exe  (Windows, or Wine on Linux)
//
// Output: luna10-blue.png, luna10-olive.png, luna10-silver.png, classic.png
//
// Note: this is the mod's artwork, not a screenshot of a desktop. For the mod's
// Details page a real screenshot is still the better image; this exists to get
// all four styles out of one run, without switching the setting and restarting
// apps four times.

#include <windows.h>
#include <vsstyle.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "png_write.h"

// WH_EDITING makes the Windhawk API calls in the mod compile into no-ops, so the
// mod can be linked into a normal executable without the Windhawk engine.
#include "../mods/winxp-2000-theme-recreation.wh.cpp"

namespace {

constexpr int kWidth = 780;
constexpr int kHeight = 340;

using Kind = Controls::Kind;

bool gBase64 = false;
int g_state = 1;  // 1 = active caption, 5 = inactive

// The PNGs go next to the program, wherever it was started from.
std::wstring OutputDir() {
    wchar_t path[MAX_PATH] = L"";
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) {
        return L".";
    }
    for (wchar_t* at = path + lstrlenW(path); at > path; at--) {
        if (*at == L'\\') {
            *at = L'\0';
            return path;
        }
    }
    return L".";
}

COLORREF FaceColorFor(Scheme scheme) {
    switch (scheme) {
        case Scheme::kSilver:
            return RGB(0xE0, 0xDF, 0xE3);
        case Scheme::kClassic:
            return RGB(0xD4, 0xD0, 0xC8);
        default:
            return RGB(0xEC, 0xE9, 0xD8);
    }
}

void Fill(HDC dc, const RECT& rc, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
}

void Text(HDC dc, const wchar_t* text, const RECT& rc, COLORREF color, HFONT font,
          UINT format) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    int oldMode = SetBkMode(dc, TRANSPARENT);
    COLORREF oldColor = SetTextColor(dc, color);
    RECT copy = rc;
    DrawTextW(dc, text, -1, &copy, format);
    SetTextColor(dc, oldColor);
    SetBkMode(dc, oldMode);
    SelectObject(dc, oldFont);
}

HFONT MakeFont(const wchar_t* face, int points, bool bold) {
    return CreateFontW(-MulDiv(points, 96, 72), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                       face);
}

bool Part(HDC dc, int part, int state, const RECT& rc) {
    return Paint::DrawPart(dc, part, state, rc, nullptr);
}

bool Control(HDC dc, Kind kind, int part, int state, const RECT& rc) {
    return Controls::Draw(kind, dc, part, state, rc, nullptr, 96, CLR_INVALID);
}

// One window: frame, caption buttons, title and a client area with XP controls.
void DrawStyle(HDC dc, Scheme scheme) {
    g_settings.scheme = scheme;
    g_settings.roundedCorners = true;
    g_settings.contents = Contents::kControls;
    g_settings.everyWindow = true;
    g_settings.metrics =
        scheme == Scheme::kClassic ? kPresetClassic : kPresetLuna;

    const bool classic = scheme == Scheme::kClassic;
    const int captionHeight = g_settings.metrics.captionHeight;
    const int border = g_settings.metrics.borderWidth +
                       g_settings.metrics.paddedBorderWidth;
    const COLORREF face = FaceColorFor(scheme);

    // A plain desktop behind the window.
    const RECT whole{0, 0, kWidth, kHeight};
    Fill(dc, whole, RGB(0x3A, 0x6E, 0xA5));

    const RECT window{0, 0, kWidth, kHeight};
    const RECT caption{border, border, kWidth - border, border + captionHeight};
    const RECT left{0, border, border, kHeight - border};
    const RECT right{kWidth - border, border, kWidth, kHeight - border};
    const RECT bottom{0, kHeight - border, kWidth, kHeight};
    const RECT client{border, border + captionHeight, kWidth - border,
                      kHeight - border};

    Fill(dc, client, face);

    // Frame sides first, then the caption, so the corners belong to the caption.
    Part(dc, Paint::kFrameLeft, 1, left);
    Part(dc, Paint::kFrameRight, 1, right);
    Part(dc, Paint::kFrameBottom, 1, bottom);
    Part(dc, Paint::kCaption, g_state, caption);

    // Caption buttons: square, as the mod's GetThemePartSize hook makes them.
    const int size = captionHeight - 4;
    const int top = border + 2;
    const int x0 = kWidth - border - 2;
    const RECT close{x0 - size, top, x0, top + size};
    const RECT maximize{close.left - size, top, close.left, top + size};
    const RECT minimize{maximize.left - size, top, maximize.left, top + size};
    Part(dc, Paint::kCloseButton, g_state == 1 ? 1 : 5, close);
    Part(dc, Paint::kMaxButton, g_state == 1 ? 2 : 6, maximize);
    Part(dc, Paint::kMinButton, g_state == 1 ? 1 : 5, minimize);

    // Title, in Trebuchet MS bold 10 pt as the XP metrics preset asks.
    const Paint::Palette& palette = Paint::GetPalette();
    HFONT titleFont = MakeFont(L"Trebuchet MS", 10, true);
    RECT title{border + 8, caption.top, minimize.left - 8, caption.bottom};
    const COLORREF titleColor = Paint::ToColorRef(palette.active.text);
    if (!classic) {
        RECT shadow = title;
        shadow.left += 1;
        shadow.top += 1;
        Text(dc, L"Windows XP/2000 Theme Recreation", shadow,
             Paint::ToColorRef(palette.active.textShadow), titleFont,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    Text(dc, L"Windows XP/2000 Theme Recreation", title, titleColor, titleFont,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Client area, laid out like a small dialog.
    const int left0 = client.left + 22;
    int y = client.top + 22;
    HFONT uiFont = MakeFont(L"Tahoma", 8, false);
    const COLORREF ink = RGB(0x00, 0x00, 0x00);

    // Group box around everything.
    RECT group{left0 - 8, y - 8, kWidth - 60, client.bottom - 18};
    Control(dc, Kind::kButton, 4 /* BP_GROUPBOX */, 1, group);
    Text(dc, L"Appearance", RECT{left0 + 2, y - 16, left0 + 120, y}, ink, uiFont,
         DT_LEFT | DT_TOP | DT_SINGLELINE);

    // Check box and radio buttons.
    RECT check{left0, y + 4, left0 + 13, y + 17};
    Control(dc, Kind::kButton, 3 /* BP_CHECKBOX */, 5 /* checked normal */, check);
    Text(dc, L"Use XP fonts", RECT{check.right + 8, check.top - 1, group.right - 8,
                                   check.bottom + 2},
         ink, uiFont, DT_LEFT | DT_TOP | DT_SINGLELINE);

    RECT radio{left0, y + 32, left0 + 13, y + 45};
    Control(dc, Kind::kButton, 2 /* BP_RADIOBUTTON */, 5 /* checked */, radio);
    Text(dc, L"Real sizes, for this sign-in only",
         RECT{radio.right + 8, radio.top - 1, group.right - 8, radio.bottom + 2}, ink,
         uiFont, DT_LEFT | DT_TOP | DT_SINGLELINE);

    // Edit box with the XP field border.
    RECT edit{left0, y + 62, left0 + 250, y + 62 + 24};
    Control(dc, Kind::kEdit, 1 /* EP_EDITTEXT */, 1 /* ETS_NORMAL */, edit);
    RECT editText = edit;
    editText.left += 5;
    Text(dc, L"Tahoma 8 pt", editText, ink, uiFont,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Progress bar with a chunk.
    RECT bar{left0, y + 100, left0 + 250, y + 100 + 17};
    Control(dc, Kind::kProgress, 1 /* PP_BAR */, 1, bar);
    RECT chunk = bar;
    chunk.left += 2;
    chunk.top += 2;
    chunk.bottom -= 2;
    chunk.right = chunk.left + 150;
    Control(dc, Kind::kProgress, 5 /* PP_CHUNK */, 1, chunk);

    // Push buttons along the bottom right.
    const int buttonWidth = 84;
    const int buttonHeight = 26;
    const int buttonY = client.bottom - 22 - buttonHeight;
    RECT cancel{kWidth - 24 - buttonWidth, buttonY, kWidth - 24,
                buttonY + buttonHeight};
    RECT ok{cancel.left - 8 - buttonWidth, buttonY, cancel.left - 8,
            buttonY + buttonHeight};
    Control(dc, Kind::kButton, 1 /* BP_PUSHBUTTON */, 1 /* normal */, cancel);
    Control(dc, Kind::kButton, 1, 5 /* defaulted */, ok);
    Text(dc, L"OK", ok, ink, uiFont, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Text(dc, L"Cancel", cancel, ink, uiFont,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // A vertical scroll bar on the right edge of the client area.
    const int scrollWidth = 17;
    const int scrollLeft = client.right - scrollWidth;
    const int arrow = 17;
    Control(dc, Kind::kScrollBar, 1 /* SBP_ARROWBTN */, 1 /* up normal */,
            RECT{scrollLeft, client.top, client.right, client.top + arrow});
    Control(dc, Kind::kScrollBar, 1, 5 /* down normal */,
            RECT{scrollLeft, client.bottom - arrow, client.right, client.bottom});
    Control(dc, Kind::kScrollBar, 7 /* SBP_UPPERTRACKVERT */, 1,
            RECT{scrollLeft, client.top + arrow, client.right,
                 client.top + arrow + 60});
    Control(dc, Kind::kScrollBar, 3 /* SBP_THUMBBTNVERT */, 1,
            RECT{scrollLeft, client.top + arrow + 60, client.right,
                 client.top + arrow + 60 + 70});
    Control(dc, Kind::kScrollBar, 6 /* SBP_LOWERTRACKVERT */, 1,
            RECT{scrollLeft, client.top + arrow + 130, client.right,
                 client.bottom - arrow});

    DeleteObject(titleFont);
    DeleteObject(uiFont);
}


// Base64 of the image on stdout, so a headless Wine guest can hand it back over
// a pipe without needing a writable Windows drive.
void PrintBase64(const char* tag, const std::vector<uint8_t>& bytes) {
    static const char kDigits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::printf("PNG64 %s ", tag);
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4 + 4);
    size_t i = 0;
    for (; i + 2 < bytes.size(); i += 3) {
        const uint32_t v = (uint32_t(bytes[i]) << 16) | (uint32_t(bytes[i + 1]) << 8) |
                           bytes[i + 2];
        out.push_back(kDigits[(v >> 18) & 63]);
        out.push_back(kDigits[(v >> 12) & 63]);
        out.push_back(kDigits[(v >> 6) & 63]);
        out.push_back(kDigits[v & 63]);
    }
    if (i + 1 == bytes.size()) {
        const uint32_t v = uint32_t(bytes[i]) << 16;
        out.push_back(kDigits[(v >> 18) & 63]);
        out.push_back(kDigits[(v >> 12) & 63]);
        out.push_back('=');
        out.push_back('=');
    } else if (i + 2 == bytes.size()) {
        const uint32_t v = (uint32_t(bytes[i]) << 16) | (uint32_t(bytes[i + 1]) << 8);
        out.push_back(kDigits[(v >> 18) & 63]);
        out.push_back(kDigits[(v >> 12) & 63]);
        out.push_back(kDigits[(v >> 6) & 63]);
        out.push_back('=');
    }
    std::printf("%s\n", out.c_str());
    std::fflush(stdout);
}

bool RenderStyle(const wchar_t* fileName, Scheme scheme) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kWidth;
    info.bmiHeader.biHeight = -kHeight;  // Top-down, like PNG rows.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screen = CreateCompatibleDC(nullptr);
    HBITMAP bitmap =
        CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!screen || !bitmap || !bits) {
        std::fwprintf(stderr, L"Can't create the bitmap\n");
        return false;
    }
    HGDIOBJ oldBitmap = SelectObject(screen, bitmap);

    DrawStyle(screen, scheme);
    GdiFlush();

    // BGRA in memory, RGB in the file.
    const auto* pixels = static_cast<const uint8_t*>(bits);
    std::vector<uint8_t> rgb(static_cast<size_t>(kWidth) * kHeight * 3);
    for (int y = 0; y < kHeight; y++) {
        for (int x = 0; x < kWidth; x++) {
            const uint8_t* from =
                pixels + (static_cast<size_t>(y) * kWidth + x) * 4;
            uint8_t* to = rgb.data() + (static_cast<size_t>(y) * kWidth + x) * 3;
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
        }
    }

    const std::wstring full = OutputDir() + L"\\" + fileName;
    char path[1024];
    ::WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, path, sizeof(path),
                          nullptr, nullptr);
    bool ok = png::Write(path, kWidth, kHeight, rgb);
    if (ok && gBase64) {
        // The encoded PNG, not the pixels: read the file back.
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

    SelectObject(screen, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(screen);

    std::printf("%s %s\n", ok ? "wrote" : "FAILED", path);
    return ok;
}

// Repainting one caption button alone (a hover) must leave the title text and
// its neighbours alone. Counts the title's bright pixels before and after.
int CountTitlePixels(const uint8_t* bits, int width, int height) {
    int count = 0;
    for (int y = 4; y < height / 12; y++) {
        for (int x = 0; x < width / 2; x++) {
            const uint8_t* p = bits + (static_cast<size_t>(y) * width + x) * 4;
            const int r = p[2], g = p[1], b = p[0];
            if (r > 200 && g > 200 && b > 200) {
                count++;
            }
        }
    }
    return count;
}

bool CheckClassicRepaint() {
    g_state = 1;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kWidth;
    info.bmiHeader.biHeight = -kHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, bmp);
    DrawStyle(dc, Scheme::kClassic);
    GdiFlush();
    const int before = CountTitlePixels(static_cast<const uint8_t*>(bits), kWidth, kHeight);

    const int border = g_settings.metrics.borderWidth + g_settings.metrics.paddedBorderWidth;
    const int captionHeight = g_settings.metrics.captionHeight;
    const int size = captionHeight - 4;
    const int top = border + 2;
    const int x0 = kWidth - border - 2;
    // Hover the close button, exactly what Windows asks for when the pointer moves.
    Part(dc, Paint::kCloseButton, 2, RECT{x0 - size, top, x0, top + size});
    GdiFlush();
    const int after = CountTitlePixels(static_cast<const uint8_t*>(bits), kWidth, kHeight);
    std::printf("classic title pixels: before=%d after=%d\n", before, after);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    return after >= before - 2;
}

bool RenderAll() {
    SetProcessDPIAware();
    bool ok = true;
    ok &= RenderStyle(L"luna10-blue.png", Scheme::kLuna10);
    ok &= RenderStyle(L"luna10-olive.png", Scheme::kOlive);
    ok &= RenderStyle(L"luna10-silver.png", Scheme::kSilver);
    ok &= RenderStyle(L"classic.png", Scheme::kClassic);
    g_state = 5;  // The same window, not focused.
    ok &= RenderStyle(L"classic-inactive.png", Scheme::kClassic);
    g_state = 1;
    ok &= CheckClassicRepaint();
    return ok;
}

}  // namespace

// Console build: writes the four PNGs and says where they went. --base64 also
// prints each file as base64 on stdout, which is how a headless Wine guest hands
// them back over a pipe.
#ifndef RENDER_NO_MAIN
int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--base64") == 0) {
            gBase64 = true;
        }
    }
    const bool ok = RenderAll();
#ifdef RENDER_GUI
    // Windowed build: double-click it and get a confirmation, no console.
    const std::wstring dir = OutputDir();
    const std::wstring text =
        ok ? L"Wrote four PNGs next to this program:\r\n\r\n" + dir +
                 L"\r\n\r\nluna10-blue.png\r\nluna10-olive.png\r\n"
                 L"luna10-silver.png\r\nclassic.png"
           : L"Couldn't write the PNGs to:\r\n\r\n" + dir;
    MessageBoxW(nullptr, text.c_str(), L"Windows XP/2000 theme render",
                MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
#endif
    return ok ? 0 : 1;
}
#endif  // RENDER_NO_MAIN
