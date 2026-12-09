#pragma once
#include <windows.h>
#include <credentialprovider.h>

#include "common.h"

namespace tu {

// Builds the serialization for the lock screen (packed KERB_INTERACTIVE_UNLOCK_LOGON
// for the Negotiate package). Windows 10 locks with CPUS_LOGON, older ones with
// CPUS_UNLOCK_WORKSTATION; the message type follows the scenario.
// On success the caller (LogonUI) owns pcpcs->rgbSerialization (CoTaskMem).
HRESULT BuildUnlockSerialization(const PendingLogon& logon, CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario,
                                 CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs);

}  // namespace tu
