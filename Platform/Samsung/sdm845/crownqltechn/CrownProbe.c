// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Crown.h"

// Verify the memory map returned to an actual EDK2 application. All conventional
// pages must belong to the private heap, excluding the live SEC stack.
EFI_STATUS EFIAPI UefiMain (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_MEMORY_DESCRIPTOR *Map = NULL;
  EFI_MEMORY_DESCRIPTOR *Entry;
  UINTN Bytes = 0, Key, Stride, Offset;
  UINT32 Version;
  EFI_STATUS Status;
  UINT64 FreePages = 0;

  Status = gBS->GetMemoryMap (&Bytes, Map, &Key, &Stride, &Version);
  if (Status != EFI_BUFFER_TOO_SMALL || Stride < sizeof (*Map) || Bytes > 0x100000 ||
      Stride > 0x1000) {
    return EFI_DEVICE_ERROR;
  }
  Bytes += 8 * Stride;
  Status = gBS->AllocatePool (EfiLoaderData, Bytes, (VOID **)&Map);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gBS->GetMemoryMap (&Bytes, Map, &Key, &Stride, &Version);
  if (!EFI_ERROR (Status)) {
    if (Stride < sizeof (*Map) || Bytes % Stride != 0 ||
        Version != EFI_MEMORY_DESCRIPTOR_VERSION) {
      Status = EFI_INCOMPATIBLE_VERSION;
    } else {
      for (Offset = 0; Offset < Bytes; Offset += Stride) {
        Entry = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Map + Offset);
        if (Entry->Type != EfiConventionalMemory) {
          continue;
        }
        if (Entry->PhysicalStart < CROWN_POOL || Entry->PhysicalStart >= CROWN_STACK ||
            Entry->NumberOfPages > (CROWN_STACK - Entry->PhysicalStart) / EFI_PAGE_SIZE) {
          Status = EFI_DEVICE_ERROR;
          break;
        }
        FreePages += Entry->NumberOfPages;
      }
      if (FreePages == 0) {
        Status = EFI_OUT_OF_RESOURCES;
      }
    }
  }
  gBS->FreePool (Map);
  DEBUG ((DEBUG_INFO, "CROWN APP: GetMemoryMap %r, free pages=%lu\n", Status, FreePages));
  return Status;
}
