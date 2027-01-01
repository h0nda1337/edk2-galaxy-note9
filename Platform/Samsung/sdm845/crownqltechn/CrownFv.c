// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <PiPei.h>
#include <Library/HobLib.h>
#include <Library/PcdLib.h>
#include "Crown.h"

// Do not publish the generic SDM845 vendor information block at 0x9FFFF000.
EFI_STATUS EFIAPI PlatformPeim (VOID)
{
  BuildFvHob (FixedPcdGet64 (PcdFvBaseAddress), FixedPcdGet32 (PcdFvSize));
  return EFI_SUCCESS;
}
