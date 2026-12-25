// A real window whose controls are real: an actual checkbox, radio button, text
// box, progress bar, push buttons and scroll bar, all painted with the mod's
// `Controls::Draw`, inside a frame painted with the mod's `Paint::DrawPart`.
// Clicking, typing and scrolling all work — nothing here is a picture.
//
// Not part of the mod submission: it links the mod's paint code into a normal
// program and does not need the Windhawk engine.

#define RENDER_NO_MAIN
#include "render.cpp"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

namespace {

// Control ids.
constexpr int kGroup = 100;
constexpr int kCheck = 101;
constexpr int kRadio = 102;
constexpr int kEdit = 103;
constexpr int kProgress = 104;
constexpr int kOk = 105;
constexpr int kCancel = 106;
constexpr int kStatus = 107;

constexpr int kClientWidth = 560;
constexpr int kClientHeight = 330;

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
int g_scroll = 0;
HFONT g_font = nullptr;
HFONT g_titleFont = nullptr;
WNDPROC g_groupProc = nullptr;
WNDPROC g_checkProc = nullptr;
WNDPROC g_radioProc = nullptr;
WNDPROC g_editProc = nullptr;
WNDPROC g_progressProc = nullptr;

void ApplyStyle(Scheme scheme) {
    g_settings.scheme = scheme;
    g_settings.roundedCorners = true;
    g_settings.contents = Contents::kControls;
    g_settings.everyWindow = true;
    g_settings.metrics =
        scheme == Scheme::kClassic ? kPresetClassic : kPresetLuna;
}

// ---- the window's own frame, drawn by the mod ----

int Border() {
    return g_settings.metrics.borderWidth + g_settings.metrics.paddedBorderWidth;
}

void PaintFrame(HWND window, HDC dc) {
    RECT windowRect{};
    GetWindowRect(window, &windowRect);
    const int width = windowRect.right - windowRect.left;
    const int height = windowRect.bottom - windowRect.top;

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);

    const int border = Border();
    const int caption = g_settings.metrics.captionHeight;
    Paint::DrawPart(memory, Paint::kFrameLeft, 1,
                    RECT{0, border, border, height - border}, nullptr);
    Paint::DrawPart(memory, Paint::kFrameRight, 1,
                    RECT{width - border, border, width, height - border},
                    nullptr);
    Paint::DrawPart(memory, Paint::kFrameBottom, 1,
                    RECT{0, height - border, width, height}, nullptr);
    Paint::DrawPart(memory, Paint::kCaption, 1,
                    RECT{border, border, width - border, border + caption},
                    nullptr);

    // Caption buttons, laid out the way the mod lays them out.
    const int size = caption - 4;
    const int top = border + 2;
    int right = width - border - 2;
    const RECT close{right - size, top, right, top + size};
    Paint::DrawPart(memory, Paint::kCloseButton, 1, close, nullptr);
    right -= size;
    const RECT maxButton{right - size, top, right, top + size};
    Paint::DrawPart(memory, Paint::kMaxButton, 1, maxButton, nullptr);
    right -= size;
    const RECT minButton{right - size, top, right, top + size};
    Paint::DrawPart(memory, Paint::kMinButton, 1, minButton, nullptr);

    // The title, in the palette's caption colour.
    wchar_t title[128] = L"";
    GetWindowTextW(window, title, ARRAYSIZE(title));
    const Paint::FrameColors& colors = Paint::GetPalette().active;
    RECT textRect{border + 4, border, right - size - 4, border + caption};
    Text(memory, title, textRect, Paint::ToColorRef(colors.text),
         g_titleFont, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

// The parts of the frame the mod doesn't paint: a 1px line and the client area.
void PaintBackground(HWND window, HDC dc) {
    RECT client{};
    GetClientRect(window, &client);
    POINT at{0, 0};
    ClientToScreen(window, &at);
    RECT windowRect{};
    GetWindowRect(window, &windowRect);
    const int border = Border();
    RECT nonClient{windowRect.left - 2, windowRect.top - 2, windowRect.right,
                   windowRect.bottom};
    OffsetRect(&nonClient, 2, 2);
    for (int i = 0; i < border; i++) {
        FrameRect(dc, &nonClient, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
}

// ---- control painting ----

int ButtonState(HWND button, bool isDefault) {
    if (IsWindowEnabled(button) == FALSE) {
        return 4;  // disabled
    }
    if (SendMessage(button, BM_GETSTATE, 0, 0) & BST_PUSHED) {
        return 3;  // pressed
    }
    if (GetFocus() == button) {
        return 5;  // defaulted look for the focused one
    }
    return isDefault ? 5 : 1;
}

void PaintButton(const DRAWITEMSTRUCT* item) {
    const int state = (item->itemState & ODS_DISABLED) ? 4
                      : (item->itemState & ODS_SELECTED) ? 3
                      : (item->itemState & ODS_DEFAULT) ? 5
                                                        : 1;
    Controls::Draw(Kind::kButton, item->hDC, 1 /* BP_PUSHBUTTON */, state,
                   item->rcItem, nullptr, 96, CLR_INVALID);
    wchar_t label[64] = L"";
    GetWindowTextW(item->hwndItem, label, ARRAYSIZE(label));
    HGDIOBJ old = SelectObject(item->hDC, g_font);
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, (item->itemState & ODS_DISABLED) ? RGB(131, 131, 131)
                                                             : RGB(0, 0, 0));
    RECT rc = item->rcItem;
    DrawTextW(item->hDC, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(item->hDC, old);
    if (item->itemState & ODS_FOCUS) {
        RECT focus = item->rcItem;
        InflateRect(&focus, -4, -4);
        DrawFocusRect(item->hDC, &focus);
    }
}

// Check box / radio button: the mod paints the box, we add the label.
void PaintCheckLike(HWND control, HDC dc, bool radio) {
    RECT rc{};
    GetClientRect(control, &rc);
    const bool checked = SendMessage(control, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool enabled = IsWindowEnabled(control) != FALSE;
    const bool hot = GetFocus() == control;

    int state;
    if (!enabled) {
        state = checked ? 8 : 4;
    } else if (checked) {
        state = hot ? 6 : 5;
    } else {
        state = hot ? 2 : 1;
    }

    const int box = 13;
    RECT boxRect{rc.left, rc.top + (rc.bottom - rc.top - box) / 2, rc.left + box,
                 rc.top + (rc.bottom - rc.top - box) / 2 + box};
    Controls::Draw(Kind::kButton, dc, radio ? 2 /* BP_RADIOBUTTON */
                                            : 3 /* BP_CHECKBOX */,
                   state, boxRect, nullptr, 96, CLR_INVALID);

    wchar_t label[128] = L"";
    GetWindowTextW(control, label, ARRAYSIZE(label));
    RECT textRect = rc;
    textRect.left += box + 6;
    Text(dc, label, textRect, enabled ? RGB(0, 0, 0) : RGB(131, 131, 131),
         g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void PaintGroup(HWND control, HDC dc) {
    RECT rc{};
    GetClientRect(control, &rc);
    Controls::Draw(Kind::kButton, dc, 4 /* BP_GROUPBOX */, 1, rc, nullptr, 96,
                   CLR_INVALID);
    wchar_t label[128] = L"";
    GetWindowTextW(control, label, ARRAYSIZE(label));
    RECT text{rc.left + 8, rc.top, rc.right - 8, rc.top + 14};
    Fill(dc, RECT{text.left - 2, text.top, text.left + 90, text.top + 1},
         RGB(0xEC, 0xE9, 0xD8));
    Text(dc, label, text, RGB(0, 0, 0), g_font, DT_LEFT | DT_TOP | DT_SINGLELINE);
}

void PaintScrollBar(HWND window, HDC dc) {
    RECT client{};
    GetClientRect(window, &client);
    const int width = GetSystemMetrics(SM_CXVSCROLL);
    const int left = client.right - width;
    const int bottom = client.bottom;
    const int arrow = width;

    Controls::Draw(Kind::kScrollBar, dc, 1 /* SBP_ARROWBTN */,
                   1 /* up normal */, RECT{left, 0, left + width, arrow},
                   nullptr, 96, CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 1, 5 /* down normal */,
                   RECT{left, bottom - arrow, left + width, bottom}, nullptr,
                   96, CLR_INVALID);

    const int trackTop = arrow;
    const int trackBottom = bottom - arrow;
    const int trackHeight = trackBottom - trackTop;
    const int thumbHeight = 60;
    const int span = trackHeight - thumbHeight;
    const int thumbTop = trackTop + (span * g_scroll) / 100;

    Controls::Draw(Kind::kScrollBar, dc, 7 /* SBP_UPPERTRACKVERT */, 1,
                   RECT{left, trackTop, left + width, thumbTop}, nullptr, 96,
                   CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 3 /* SBP_THUMBBTNVERT */, 1,
                   RECT{left, thumbTop, left + width, thumbTop + thumbHeight},
                   nullptr, 96, CLR_INVALID);
    Controls::Draw(Kind::kScrollBar, dc, 6 /* SBP_LOWERTRACKVERT */, 1,
                   RECT{left, thumbTop + thumbHeight, left + width, trackBottom},
                   nullptr, 96, CLR_INVALID);
}

void PaintProgress(HWND control, HDC dc) {
    RECT rc{};
    GetClientRect(control, &rc);
    Controls::Draw(Kind::kProgress, dc, 1 /* PP_BAR */, 1, rc, nullptr, 96,
                   CLR_INVALID);
    const int value = static_cast<int>(SendMessage(control, PBM_GETPOS, 0, 0));
    RECT inner = rc;
    InflateRect(&inner, -2, -2);
    const int filled = inner.left + (inner.right - inner.left) * value / 100;
    const int chunk = 9;
    for (int x = inner.left; x + 6 < filled; x += chunk) {
        Controls::Draw(Kind::kProgress, dc, 5 /* PP_CHUNK */, 1,
                       RECT{x, inner.top, std::min(x + chunk - 2, filled), inner.bottom},
                       nullptr, 96, CLR_INVALID);
    }
}

void PaintEdit(HWND control, HDC dc) {
    RECT rc{};
    GetClientRect(control, &rc);
    const bool focused = GetFocus() == control;
    Controls::Draw(Kind::kEdit, dc, 1 /* EP_EDITTEXT */, focused ? 5 : 1, rc,
                   nullptr, 96, CLR_INVALID);
    // The border only, so the control's own text and caret stay put.
    RECT inner = rc;
    InflateRect(&inner, -2, -2);
    Fill(dc, inner, RGB(255, 255, 255));
}

// ---- subclass procedures ----

LRESULT PaintOnly(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                  void (*paint)(HWND, HDC)) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(window, &ps);
            paint(window, dc);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            paint(window, reinterpret_cast<HDC>(wParam));
            return 0;
        }
    }
    return 0;
}

LRESULT CALLBACK CheckProc(HWND window, UINT message, WPARAM wParam,
                           LPARAM lParam) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT || message == WM_PRINTCLIENT) {
        HDC dc = message == WM_PAINT ? [&] {
            HDC from = BeginPaint(window, nullptr);
            return from;
        }() : reinterpret_cast<HDC>(wParam);
        PaintCheckLike(window, dc, false);
        if (message == WM_PAINT) EndPaint(window, nullptr);
        return 0;
    }
    if (message == WM_LBUTTONUP || message == WM_KEYUP || message == WM_SETFOCUS ||
        message == WM_KILLFOCUS) {
        InvalidateRect(window, nullptr, FALSE);
    }
    return CallWindowProc(g_checkProc, window, message, wParam, lParam);
}

LRESULT CALLBACK RadioProc(HWND window, UINT message, WPARAM wParam,
                           LPARAM lParam) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT || message == WM_PRINTCLIENT) {
        HDC dc = message == WM_PAINT ? BeginPaint(window, nullptr)
                                     : reinterpret_cast<HDC>(wParam);
        PaintCheckLike(window, dc, true);
        if (message == WM_PAINT) EndPaint(window, nullptr);
        return 0;
    }
    if (message == WM_LBUTTONUP || message == WM_KEYUP || message == WM_SETFOCUS ||
        message == WM_KILLFOCUS) {
        InvalidateRect(window, nullptr, FALSE);
    }
    return CallWindowProc(g_radioProc, window, message, wParam, lParam);
}

LRESULT CALLBACK GroupProc(HWND window, UINT message, WPARAM wParam,
                           LPARAM lParam) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT || message == WM_PRINTCLIENT) {
        HDC dc = message == WM_PAINT ? BeginPaint(window, nullptr)
                                     : reinterpret_cast<HDC>(wParam);
        PaintGroup(window, dc);
        if (message == WM_PAINT) EndPaint(window, nullptr);
        return 0;
    }
    return CallWindowProc(g_groupProc, window, message, wParam, lParam);
}

LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wParam,
                          LPARAM lParam) {
    if (message == WM_ERASEBKGND) {
        PaintEdit(window, reinterpret_cast<HDC>(wParam));
        return 1;
    }
    if (message == WM_PAINT || message == WM_PRINTCLIENT) {
        LRESULT result = CallWindowProc(g_editProc, window, message, wParam, lParam);
        HDC dc = message == WM_PRINTCLIENT ? reinterpret_cast<HDC>(wParam)
                                          : GetDC(window);
        PaintEdit(window, dc);
        if (message == WM_PRINTCLIENT) {
            HDC text = dc;
            RECT rc{};
            GetClientRect(window, &rc);
            InflateRect(&rc, -2, -2);
            wchar_t text2[256] = L"";
            GetWindowTextW(window, text2, ARRAYSIZE(text2));
            Text(text, text2, rc, RGB(0, 0, 0), g_font,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            ReleaseDC(window, dc);
        }
        return result;
    }
    return CallWindowProc(g_editProc, window, message, wParam, lParam);
}

LRESULT CALLBACK ProgressProc(HWND window, UINT message, WPARAM wParam,
                              LPARAM lParam) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT || message == WM_PRINTCLIENT) {
        HDC dc = message == WM_PAINT ? BeginPaint(window, nullptr)
                                     : reinterpret_cast<HDC>(wParam);
        PaintProgress(window, dc);
        if (message == WM_PAINT) EndPaint(window, nullptr);
        return 0;
    }
    return CallWindowProc(g_progressProc, window, message, wParam, lParam);
}

// ---- window ----

void LayOut(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    const int scrollWidth = GetSystemMetrics(SM_CXVSCROLL);
    client.right -= scrollWidth;

    auto place = [&](int id, int x, int y, int width, int height) {
        if (HWND child = GetDlgItem(window, id)) {
            SetWindowPos(child, nullptr, x, y, width, height,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
    };

    place(kGroup, 12, 10, client.right - 24, 150);
    place(kCheck, 26, 36, 300, 20);
    place(kRadio, 26, 66, 320, 20);
    place(kEdit, 26, 96, 250, 22);
    place(kProgress, 26, 126, 250, 20);
    place(kOk, client.right - 200, client.bottom - 44, 88, 28);
    place(kCancel, client.right - 104, client.bottom - 44, 88, 28);
}

void CreateControls(HWND window) {
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(
        GetWindowLongPtr(window, GWLP_HINSTANCE));

    auto child = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                     int id) {
        return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0,
                               0, 10, 10, window,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                               instance, nullptr);
    };

    child(L"BUTTON", L"Appearance", BS_GROUPBOX, kGroup);
    child(L"BUTTON", L"Use XP fonts", BS_AUTOCHECKBOX | BS_LEFT,
          kCheck);
    child(L"BUTTON", L"Real sizes, for this sign-in only",
          BS_AUTORADIOBUTTON | BS_LEFT | WS_GROUP, kRadio);
    child(L"EDIT", L"Tahoma 8 pt", ES_LEFT | ES_AUTOHSCROLL, kEdit);
    child(PROGRESS_CLASSW, L"", 0, kProgress);
    child(L"BUTTON", L"OK", BS_OWNERDRAW | WS_TABSTOP, kOk);
    child(L"BUTTON", L"Cancel", BS_OWNERDRAW | WS_TABSTOP, kCancel);

    for (int id : {kGroup, kCheck, kRadio, kEdit, kProgress, kOk, kCancel}) {
        SendDlgItemMessage(window, id, WM_SETFONT,
                           reinterpret_cast<WPARAM>(g_font), TRUE);
    }

    g_groupProc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(
        GetDlgItem(window, kGroup), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(GroupProc)));
    g_checkProc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(
        GetDlgItem(window, kCheck), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(CheckProc)));
    g_radioProc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(
        GetDlgItem(window, kRadio), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(RadioProc)));
    g_editProc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(
        GetDlgItem(window, kEdit), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(EditProc)));
    g_progressProc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(
        GetDlgItem(window, kProgress), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(ProgressProc)));

    SendDlgItemMessage(window, kProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            CreateControls(window);
            LayOut(window);
            SetTimer(window, 1, 120, nullptr);
            return 0;
        case WM_SIZE:
            LayOut(window);
            return 0;
        case WM_TIMER: {
            const int value = static_cast<int>(SendDlgItemMessage(
                window, kProgress, PBM_GETPOS, 0, 0));
            SendDlgItemMessage(window, kProgress, PBM_SETPOS,
                               (value + 3) % 101, 0);
            return 0;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (item->CtlType == ODT_BUTTON) {
                PaintButton(item);
                return TRUE;
            }
            return FALSE;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(window, &ps);
            RECT client{};
            GetClientRect(window, &client);
            Fill(dc, client, RGB(0xEC, 0xE9, 0xD8));
            PaintScrollBar(window, dc);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_PRINTCLIENT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            RECT client{};
            GetClientRect(window, &client);
            Fill(dc, client, RGB(0xEC, 0xE9, 0xD8));
            PaintScrollBar(window, dc);
            return 0;
        }
        case WM_NCPAINT:
        case WM_NCACTIVATE: {
            LRESULT result = DefWindowProc(window, message, wParam, lParam);
            if (HDC dc = GetWindowDC(window)) {
                PaintFrame(window, dc);
                ReleaseDC(window, dc);
            }
            return result;
        }
        case WM_NCCALCSIZE: {
            const LRESULT result = DefWindowProc(window, message, wParam, lParam);
            if (wParam) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                const int border = Border();
                const int caption = g_settings.metrics.captionHeight;
                params->rgrc[0].left += border;
                params->rgrc[0].right -= border;
                params->rgrc[0].bottom -= border;
                params->rgrc[0].top += caption;
            }
            return result;
        }
        case WM_NCHITTEST: {
            const LRESULT hit = DefWindowProc(window, message, wParam, lParam);
            if (hit != HTCAPTION) {
                return hit;
            }
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(window, &at);
            RECT client{};
            GetClientRect(window, &client);
            const int border = Border();
            const int caption = g_settings.metrics.captionHeight;
            const int size = caption - 4;
            const int top = border + 2;
            const int right = client.right + 2 * border - border - 2;
            if (at.y >= top && at.y < top + size) {
                if (at.x >= right - size && at.x < right) return HTCLOSE;
                if (at.x >= right - 2 * size && at.x < right - size) return HTMAXBUTTON;
                if (at.x >= right - 3 * size && at.x < right - 2 * size)
                    return HTMINBUTTON;
            }
            return HTCAPTION;
        }
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_CLOSE) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_MOUSEWHEEL: {
            g_scroll -= GET_WHEEL_DELTA_WPARAM(wParam) * 5 / WHEEL_DELTA * 5;
            g_scroll = std::clamp(g_scroll, 0, 100);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == kOk) {
                SetWindowTextW(window, L"Windows XP/2000 Theme Recreation — OK");
                InvalidateRect(window, nullptr, TRUE);
                SendMessage(window, WM_NCPAINT, 1, 0);
            } else if (id == kCancel) {
                DestroyWindow(window);
            } else if (id == kCheck || id == kRadio) {
                InvalidateRect(GetDlgItem(window, id), nullptr, FALSE);
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            SetBkColor(reinterpret_cast<HDC>(wParam), RGB(0xEC, 0xE9, 0xD8));
            return reinterpret_cast<LRESULT>(
                static_cast<HBRUSH>(GetStockObject(NULL_BRUSH)));
        }
        case WM_KEYDOWN: {
            // 1-4 switch style: frame, caption palette and every control.
            if (wParam >= '1' && wParam < '1' + kStyleCount) {
                g_style = static_cast<int>(wParam - '1');
                ApplyStyle(kStyles[g_style].scheme);
                InvalidateRect(window, nullptr, TRUE);
                for (HWND child = GetWindow(window, GW_CHILD); child;
                     child = GetWindow(child, GW_HWNDNEXT)) {
                    InvalidateRect(child, nullptr, TRUE);
                }
                SendMessage(window, WM_NCPAINT, 1, 0);
                SetWindowPos(window, nullptr, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
            return 0;
        }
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

// --shot: open the window off screen, print it (non-client, client and children)
// to a bitmap and save it, which is how this gets checked without a display.
static bool SaveWindow(HWND window, const wchar_t* fileName) {
    RECT windowRect{};
    GetWindowRect(window, &windowRect);
    const int width = windowRect.right - windowRect.left;
    const int height = windowRect.bottom - windowRect.top;

    HDC screen = GetDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldDib = SelectObject(dc, dib);

    // 1. The frame, by the mod.
    PaintFrame(window, dc);

    // 2. The client area, one viewport shift for everything inside it.
    const int border = Border();
    const int caption = g_settings.metrics.captionHeight;
    POINT oldOrigin{};
    SetViewportOrgEx(dc, border, caption, &oldOrigin);
    SendMessage(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc),
                PRF_CLIENT | PRF_ERASEBKGND);

    // 3. Every child, painted by the same functions the live window uses.
    for (HWND child = GetWindow(window, GW_CHILD); child;
         child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rc{};
        GetWindowRect(child, &rc);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rc), 2);
        const int width2 = rc.right - rc.left;
        const int height2 = rc.bottom - rc.top;
        POINT childOrigin{};
        SetViewportOrgEx(dc, border + rc.left, caption + rc.top, &childOrigin);

        switch (GetDlgCtrlID(child)) {
            case kGroup:
                PaintGroup(child, dc);
                break;
            case kCheck:
                PaintCheckLike(child, dc, false);
                break;
            case kRadio:
                PaintCheckLike(child, dc, true);
                break;
            case kEdit:
                PaintEdit(child, dc);
                Text(dc, L"Tahoma 8 pt", RECT{2, 0, width2 - 2, height2},
                     RGB(0, 0, 0), g_font,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                break;
            case kProgress: {
                SendMessage(child, PBM_SETPOS, 62, 0);
                PaintProgress(child, dc);
                break;
            }
            case kOk:
            case kCancel: {
                DRAWITEMSTRUCT item{};
                item.CtlType = ODT_BUTTON;
                item.CtlID = static_cast<UINT>(GetDlgCtrlID(child));
                item.hwndItem = child;
                item.hDC = dc;
                item.rcItem = RECT{0, 0, width2, height2};
                item.itemState = (item.CtlID == kOk) ? ODS_DEFAULT : 0;
                PaintButton(&item);
                break;
            }
        }
        SetViewportOrgEx(dc, oldOrigin.x, oldOrigin.y, nullptr);
    }
    SetViewportOrgEx(dc, oldOrigin.x, oldOrigin.y, nullptr);
    GdiFlush();

    std::vector<uint8_t> rgb(static_cast<size_t>(width) * height * 3, 255);
    const auto* pixels = static_cast<const uint8_t*>(bits);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const uint8_t* from = pixels + (static_cast<size_t>(y) * width + x) * 4;
            uint8_t* to = rgb.data() + (static_cast<size_t>(y) * width + x) * 3;
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
        }
    }

    const std::wstring full = OutputDir() + L"\\" + fileName;
    char path[1024];
    ::WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, path, sizeof(path),
                          nullptr, nullptr);
    const bool ok = png::Write(path, width, height, rgb);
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

    SelectObject(dc, oldDib);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok;
}
int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int show) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);

    const bool shot = commandLine && wcsstr(commandLine, L"--shot");
    if (commandLine && wcsstr(commandLine, L"--base64")) {
        gBase64 = true;
    }

    ApplyStyle(kStyles[0].scheme);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"WindhawkXPControlsDemo";
    if (!RegisterClassExW(&wc)) {
        return 1;
    }

    g_font = MakeFont(L"Tahoma", 8, false);
    g_titleFont = MakeFont(L"Trebuchet MS", 10, true);

    RECT frame{0, 0, kClientWidth, kClientHeight};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND window = CreateWindowExW(
        0, wc.lpszClassName, L"Windows XP/2000 Theme Recreation",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
        instance, nullptr);
    if (!window) {
        return RenderAll() ? 0 : 1;
    }

    SetWindowPos(window, nullptr, 40, 40, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(window, show);
    UpdateWindow(window);
    SendMessage(window, WM_NCPAINT, 1, 0);

    if (shot) {
        SaveWindow(window, L"controls-window.png");
        DestroyWindow(window);
        return 0;
    }

    MSG message{};
    while (GetMessage(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return 0;
}
