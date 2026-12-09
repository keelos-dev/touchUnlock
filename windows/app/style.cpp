#include "style.h"

#include <string>

namespace tu::ui {
namespace {

constexpr COLORREF kBackground = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF kText = RGB(0x1D, 0x1D, 0x1F);
constexpr COLORREF kSecondary = RGB(0x6E, 0x6E, 0x73);
constexpr COLORREF kGood = RGB(0x1E, 0x8E, 0x3E);
constexpr COLORREF kWarning = RGB(0xB2, 0x6A, 0x00);
constexpr COLORREF kBad = RGB(0xC4, 0x2B, 0x1C);
constexpr COLORREF kAccent = RGB(0x00, 0x67, 0xC0);         // Windows 11 accent blue
constexpr COLORREF kAccentPressed = RGB(0x00, 0x4E, 0x96);
constexpr COLORREF kDisabled = RGB(0xB8, 0xC8, 0xDA);
constexpr double kTitleScale = 1.45;
constexpr int kCornerRadiusDlu = 4;

HFONT DeriveFont(HFONT base, double scale, int weight) {
    LOGFONTW font{};
    GetObjectW(base, sizeof(font), &font);
    font.lfHeight = static_cast<LONG>(font.lfHeight * scale);
    font.lfWeight = weight;
    return CreateFontIndirectW(&font);
}

}  // namespace

Style::~Style() {
    for (HGDIOBJ object : {static_cast<HGDIOBJ>(title_), static_cast<HGDIOBJ>(bold_),
                           static_cast<HGDIOBJ>(background_)}) {
        if (object != nullptr) {
            DeleteObject(object);
        }
    }
}

void Style::Init(HWND dialog) {
    const auto base = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    title_ = DeriveFont(base, kTitleScale, FW_BOLD);
    bold_ = DeriveFont(base, 1.0, FW_SEMIBOLD);
    background_ = CreateSolidBrush(kBackground);
    RECT radius{0, 0, kCornerRadiusDlu, kCornerRadiusDlu};
    MapDialogRect(dialog, &radius);
    cornerRadius_ = radius.right;
}

COLORREF Style::TextColor(Tone tone) {
    switch (tone) {
        case Tone::Secondary:
            return kSecondary;
        case Tone::Good:
            return kGood;
        case Tone::Warning:
            return kWarning;
        case Tone::Bad:
            return kBad;
        default:
            return kText;
    }
}

void Style::DrawPrimaryButton(const DRAWITEMSTRUCT& item) const {
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const COLORREF fill = disabled ? kDisabled : pressed ? kAccentPressed : kAccent;

    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    FillRect(dc, &rect, background_);  // the corners outside the rounded rectangle

    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, fill);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, cornerRadius_ * 2, cornerRadius_ * 2);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    wchar_t text[128];
    GetWindowTextW(item.hwndItem, text, ARRAYSIZE(text));
    HGDIOBJ oldFont = SelectObject(dc, bold_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0xFF, 0xFF, 0xFF));
    DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);

    if ((item.itemState & ODS_FOCUS) != 0 && (item.itemState & ODS_NOFOCUSRECT) == 0) {
        RECT focus = rect;
        InflateRect(&focus, -3, -3);
        DrawFocusRect(dc, &focus);
    }
}

}  // namespace tu::ui
