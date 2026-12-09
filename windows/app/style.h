#pragma once
#include <windows.h>

// Look of the main window, close to the Mac app: white background, a bold title,
// coloured status lines and one blue button.
namespace tu::ui {

enum class Tone { Neutral, Secondary, Good, Warning, Bad };

class Style {
public:
    Style() = default;
    Style(const Style&) = delete;
    Style& operator=(const Style&) = delete;
    ~Style();

    // Fonts derived from the dialog font; call from WM_INITDIALOG.
    void Init(HWND dialog);

    HFONT titleFont() const { return title_; }
    HBRUSH background() const { return background_; }

    static COLORREF TextColor(Tone tone);

    // WM_DRAWITEM for the BS_OWNERDRAW primary button.
    void DrawPrimaryButton(const DRAWITEMSTRUCT& item) const;

private:
    HFONT title_ = nullptr;
    HFONT bold_ = nullptr;
    HBRUSH background_ = nullptr;
    int cornerRadius_ = 8;
};

}  // namespace tu::ui
