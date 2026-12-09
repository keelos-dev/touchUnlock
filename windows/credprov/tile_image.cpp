#include "tile_image.h"

namespace tu {
namespace {

constexpr int kSize = 128;
constexpr COLORREF kBackground = RGB(0x00, 0x78, 0xD7);  // Windows accent blue
constexpr COLORREF kForeground = RGB(0xFF, 0xFF, 0xFF);
constexpr wchar_t kGlyphFont[] = L"Segoe MDL2 Assets";
constexpr wchar_t kFingerprintGlyph[] = L"";
constexpr int kGlyphHeight = 80;

}  // namespace

HBITMAP CreateTileImage() {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = kSize;
    info.bmiHeader.biHeight = -kSize;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;    // no alpha channel to get wrong
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap == nullptr) {
        return nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc == nullptr) {
        DeleteObject(bitmap);
        return nullptr;
    }
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

    RECT rect{0, 0, kSize, kSize};
    HBRUSH brush = CreateSolidBrush(kBackground);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);

    HFONT font = CreateFontW(-kGlyphHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH, kGlyphFont);
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kForeground);
    DrawTextW(dc, kFingerprintGlyph, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
    DeleteObject(font);

    SelectObject(dc, oldBitmap);
    DeleteDC(dc);
    return bitmap;
}

}  // namespace tu
