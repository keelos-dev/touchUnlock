#pragma once
#include <windows.h>

#include <string>

namespace tu::ui {

// Shows the main window until it is closed. notice: shown in the update line
// (e.g. "已升级到 …"), may be empty.
void RunMainDialog(HINSTANCE instance, const std::wstring& notice);

}  // namespace tu::ui
