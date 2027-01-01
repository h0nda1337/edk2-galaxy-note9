// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Crown.h"
#include "CrownGop.h"

STATIC EFI_STATUS RunGraphics (VOID)
{
  EFI_GUID Private = CROWN_RAM_GOP_GUID;
  CROWN_GOP *Gop, *Ram;
  EFI_STATUS Status;
  UINT32 Mode, Crc;
  EFI_PHYSICAL_ADDRESS Base;

  Status = gBS->LocateProtocol (&Private, NULL, (VOID **)&Ram);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
  if (EFI_ERROR (Status) || Gop != Ram) {
    return EFI_UNSUPPORTED;
  }
  Base = Gop->Mode->FrameBufferBase;
  if (Base < CROWN_POOL + CROWN_GUARD_BYTES || Base > CROWN_STACK - CROWN_VIDEO_BYTES - CROWN_GUARD_BYTES) {
    return EFI_DEVICE_ERROR;
  }
  for (Mode = 0; Mode < CROWN_MODE_COUNT; Mode++) {
    Status = CrownTestVideo (Gop, Mode);
    if (EFI_ERROR (Status) || Gop->Mode->FrameBufferBase != Base) {
      DEBUG ((DEBUG_ERROR, "CROWN GOP: mode %u failed %r\n", Mode, Status));
      return EFI_DEVICE_ERROR;
    }
    // The diagnostic does not dispatch RuntimeDxe. Use BaseLib directly.
    Crc = CalculateCrc32 ((VOID *)(UINTN)Base, Gop->Mode->FrameBufferSize);
    DEBUG ((DEBUG_INFO, "CROWN GOP: %ux%u stride=%u bytes=%u crc=%08x\n",
            Gop->Mode->Info->HorizontalResolution, Gop->Mode->Info->VerticalResolution,
            Gop->Mode->Info->PixelsPerScanLine, (UINT32)Gop->Mode->FrameBufferSize, Crc));
  }
  DEBUG ((DEBUG_INFO, "CROWN GOP PASS: RAM only at 0x%lx\n", Base));
  return EFI_SUCCESS;
}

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
  return EFI_ERROR (Status) ? Status : RunGraphics ();
}
