#pragma once

// Administrative command-line commands (run from an elevated prompt).
namespace tu::commands {

int Pair(const wchar_t* base64PublicKey);
int SetCredential(const wchar_t* user);
int Unpair();
int Status();
int Clear();

}  // namespace tu::commands
