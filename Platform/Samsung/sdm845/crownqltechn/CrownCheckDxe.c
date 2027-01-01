// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <PiDxe.h>
#include <Library/DxeServicesLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Crown.h"

STATIC EFI_STATUS RunProbe (EFI_HANDLE Parent)
{
  EFI_GUID File = { 0x7e9593a3, 0xdd7a, 0x44ea, { 0x84, 0x8a, 0xfb, 0x39, 0xa5, 0x66, 0xce, 0xfe } };
  EFI_HANDLE App = NULL;
  VOID *Buffer = NULL;
  UINTN Size = 0;
  EFI_STATUS Status;

  Status = GetSectionFromAnyFv (&File, EFI_SECTION_PE32, 0, &Buffer, &Size);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gBS->LoadImage (FALSE, Parent, NULL, Buffer, Size, &App);
  gBS->FreePool (Buffer);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  return gBS->StartImage (App, NULL, NULL);
}

EFI_STATUS EFIAPI CrownCheckEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_PHYSICAL_ADDRESS Page = 0;
  EFI_STATUS Status;
  volatile UINT64 *Probe;
  BOOLEAN Ok = FALSE;

  DEBUG ((DEBUG_INFO, "CROWN DXE: boot services online\n"));
  Status = gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, 1, &Page);
  if (!EFI_ERROR (Status) && Page >= CROWN_POOL && Page <= CROWN_STACK - EFI_PAGE_SIZE) {
    Probe = (volatile UINT64 *)(UINTN)Page;
    *Probe = 0x43524F574E445845ULL;
    MemoryFence ();
    Ok = (*Probe == 0x43524F574E445845ULL);
    *Probe = 0;
    Status = gBS->FreePages (Page, 1);
    Ok = Ok && !EFI_ERROR (Status);
  }
  DEBUG ((DEBUG_INFO, "CROWN DXE: page=0x%lx status=%r\n", Page, Status));
  if (Ok) {
    Status = RunProbe (ImageHandle);
    DEBUG ((DEBUG_INFO, "CROWN DXE: StartImage returned %r\n", Status));
    Ok = !EFI_ERROR (Status);
  }
  if (Ok) {
    DEBUG ((DEBUG_INFO, "CROWN DXE PASS\n"));
  } else {
    DEBUG ((DEBUG_ERROR, "CROWN DXE FAIL\n"));
  }
  // There is intentionally no BDS, disk or reset path in this image.
  CpuDeadLoop ();
  return EFI_ABORTED;
}
