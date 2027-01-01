// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <PiPei.h>
#include <Library/ArmMmuLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/PlatformMemoryMapLib.h>
#include <Library/PcdLib.h>
#include "Crown.h"

VOID BuildMemoryTypeInformationHob (VOID);

// Do not assume that total installed RAM describes usable physical ranges.
// PrePi has already removed the stack from the top of the heap.
#define RAM(Base, Length) { Base, Base, Length, ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK }
STATIC ARM_MEMORY_REGION_DESCRIPTOR mMap[] = {
  RAM (CROWN_SCRATCH, EFI_PAGE_SIZE),
  RAM (CROWN_LOG, CROWN_LOG_SIZE),
  RAM (CROWN_VECTORS, EFI_PAGE_SIZE),
  RAM (CROWN_POOL, CROWN_POOL_END - CROWN_POOL),
  RAM (CROWN_FD, CROWN_END - CROWN_FD),
  { 0, 0, 0, 0 }
};

STATIC_ASSERT (FixedPcdGet64 (PcdFdBaseAddress) == CROWN_FD, "FD base mismatch");
STATIC_ASSERT (FixedPcdGet32 (PcdFdSize) == CROWN_END - CROWN_FD, "FD size mismatch");
STATIC_ASSERT (FixedPcdGet64 (PcdCpuVectorBaseAddress) == CROWN_VECTORS, "Vector base mismatch");
STATIC_ASSERT (FixedPcdGet32 (PcdPrePiStackBase) == CROWN_STACK, "Stack base mismatch");
STATIC_ASSERT (FixedPcdGet32 (PcdPrePiStackSize) == CROWN_POOL_END - CROWN_STACK, "Stack size mismatch");
STATIC_ASSERT (FixedPcdGet64 (PcdDeviceTreeStore) == CROWN_SCRATCH, "DT pointer mismatch");

EFI_STATUS EFIAPI MemoryPeim (IN EFI_PHYSICAL_ADDRESS Base, IN UINT64 Size)
{
  RETURN_STATUS Status;
  if (Base != CROWN_POOL || Size != CROWN_POOL_END - CROWN_POOL) {
    return EFI_INVALID_PARAMETER;
  }

  // Only the private pool and the occupied FD are published. The pointer,
  // RAM trace and vectors are mapped but never given to the page allocator.
  BuildResourceDescriptorHob (SYS_MEM, SYS_MEM_CAP, Base, Size);
  BuildResourceDescriptorHob (SYS_MEM, SYS_MEM_CAP, CROWN_FD, CROWN_END - CROWN_FD);
  BuildMemoryAllocationHob (CROWN_FD, CROWN_END - CROWN_FD, EfiBootServicesData);
  Status = ArmConfigureMmu (mMap, NULL, NULL);
  if (RETURN_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CROWN MMU error %r\n", Status));
    return Status;
  }
  DEBUG ((DEBUG_INFO, "CROWN MMU: RAM windows ready\n"));
  BuildMemoryTypeInformationHob ();
  return EFI_SUCCESS;
}
