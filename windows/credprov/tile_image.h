#pragma once
#include <windows.h>

namespace tu {

// The provider's icon in "Sign-in options": a white fingerprint glyph (Segoe MDL2
// Assets) on Windows blue. The caller (LogonUI) owns the bitmap. nullptr on failure.
HBITMAP CreateTileImage();

}  // namespace tu
