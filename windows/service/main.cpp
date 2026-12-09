// TouchUnlockService: receives Touch ID-signed unlock requests from the Mac and
// hands the stored credential to TouchUnlockCredProv via a SYSTEM-only pipe.
#include <winsock2.h>
#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cwchar>

#include "commands.h"
#include "log.h"
#include "net_server.h"
#include "pipe_server.h"
#include "protocol.h"
#include "version.h"
#include "wake.h"

namespace {

using tu::kServiceName;
using tu::kTcpPort;

SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
HANDLE g_stopEvent = nullptr;

// Runs both servers until g_stopEvent is signalled.
bool RunServers() {
    tu::PipeServer pipes;
    if (!pipes.Start()) {
        return false;
    }
    tu::WakeNotifier wake(pipes);
    if (!wake.Start()) {
        tu::log::Write(L"wake: not available; unlocking from the Mac still works");
    }
    tu::NetServer net(pipes);
    net.SetOnMacAsking([&wake] { wake.NoteMacAsking(); });
    if (!net.Start(kTcpPort)) {
        wake.Stop();
        return false;
    }
    WaitForSingleObject(g_stopEvent, INFINITE);
    net.Stop();  // first: it notifies `wake`
    wake.Stop();
    pipes.Stop();
    return true;
}

void ReportStatus(DWORD state, DWORD exitCode = NO_ERROR) {
    SERVICE_STATUS status{};
    status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    status.dwCurrentState = state;
    status.dwControlsAccepted = state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0;
    status.dwWin32ExitCode = exitCode;
    SetServiceStatus(g_statusHandle, &status);
}

DWORD WINAPI ServiceCtrlHandler(DWORD control, DWORD, LPVOID, LPVOID) {
    if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
        ReportStatus(SERVICE_STOP_PENDING);
        SetEvent(g_stopEvent);
        return NO_ERROR;
    }
    return control == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}

void WINAPI ServiceMain(DWORD, LPWSTR*) {
    g_statusHandle = RegisterServiceCtrlHandlerExW(kServiceName, ServiceCtrlHandler, nullptr);
    if (g_statusHandle == nullptr) {
        return;
    }
    ReportStatus(SERVICE_RUNNING);
    tu::log::Write(std::wstring(L"service started, version ") + tu::kVersion);
    const bool ok = RunServers();
    tu::log::Write(ok ? L"service stopped" : L"service failed to start servers");
    ReportStatus(SERVICE_STOPPED, ok ? NO_ERROR : ERROR_SERVICE_SPECIFIC_ERROR);
}

BOOL WINAPI ConsoleCtrlHandler(DWORD) {
    SetEvent(g_stopEvent);
    return TRUE;
}

int RunConsole() {
    tu::log::EnableConsole();
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
    tu::log::Write(std::wstring(L"console mode, version ") + tu::kVersion + L", Ctrl+C to stop");
    return RunServers() ? 0 : 1;
}

void PrintUsage() {
    fwprintf(stdout,
             L"Usage (run as administrator):\n"
             L"  TouchUnlockService set-credential <user>     store the local account password\n"
             L"  TouchUnlockService pair <base64-public-key>  pair a Mac by hand (normally the Mac app\n"
             L"                                               finds this PC and you accept a dialog)\n"
             L"  TouchUnlockService unpair                    forget the paired Mac (keeps the password)\n"
             L"  TouchUnlockService status                    show configuration\n"
             L"  TouchUnlockService clear                     remove public key and password\n"
             L"  TouchUnlockService run                       run in console for debugging\n"
             L"Without arguments it runs as the Windows service (installed by TouchUnlock.exe).\n");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    // UTF-16 for a real console, UTF-8 when redirected to a pipe or file.
    const auto modeFor = [](DWORD stdHandle) {
        return GetFileType(GetStdHandle(stdHandle)) == FILE_TYPE_CHAR ? _O_U16TEXT : _O_U8TEXT;
    };
    _setmode(_fileno(stdout), modeFor(STD_OUTPUT_HANDLE));
    _setmode(_fileno(stderr), modeFor(STD_ERROR_HANDLE));

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return 1;
    }
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    int rc = 0;
    if (argc == 1) {
        SERVICE_TABLE_ENTRYW table[] = {{const_cast<LPWSTR>(kServiceName), ServiceMain},
                                        {nullptr, nullptr}};
        if (!StartServiceCtrlDispatcherW(table)) {
            PrintUsage();
            rc = 1;
        }
    } else if (argc == 3 && wcscmp(argv[1], L"pair") == 0) {
        rc = tu::commands::Pair(argv[2]);
    } else if (argc == 3 && wcscmp(argv[1], L"set-credential") == 0) {
        rc = tu::commands::SetCredential(argv[2]);
    } else if (argc == 2 && wcscmp(argv[1], L"unpair") == 0) {
        rc = tu::commands::Unpair();
    } else if (argc == 2 && wcscmp(argv[1], L"status") == 0) {
        rc = tu::commands::Status();
    } else if (argc == 2 && wcscmp(argv[1], L"clear") == 0) {
        rc = tu::commands::Clear();
    } else if (argc == 2 && wcscmp(argv[1], L"run") == 0) {
        rc = RunConsole();
    } else {
        PrintUsage();
        rc = 1;
    }

    CloseHandle(g_stopEvent);
    WSACleanup();
    return rc;
}
