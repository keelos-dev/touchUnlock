#pragma once
#include <windows.h>
#include <credentialprovider.h>

#include "common.h"

namespace tu {

// Builds the CPUS_UNLOCK_WORKSTATION serialization (packed
// KERB_INTERACTIVE_UNLOCK_LOGON for the Negotiate package).
// On success the caller (LogonUI) owns pcpcs->rgbSerialization (CoTaskMem).
HRESULT BuildUnlockSerialization(const PendingLogon& logon,
                                 CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs);

}  // namespace tu
