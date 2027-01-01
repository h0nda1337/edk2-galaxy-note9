// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Protocol/DevicePath.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Crown.h"
#include "CrownGop.h"

STATIC CROWN_VIDEO mVideo;
STATIC EFI_GUID mRamGopGuid = CROWN_RAM_GOP_GUID;
STATIC struct {
  VENDOR_DEVICE_PATH Vendor;
  EFI_DEVICE_PATH_PROTOCOL End;
} mPath = {
  { { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0x78b7b0c4, 0x2b9c, 0x46be, { 0x99, 0xd0, 0x6f, 0xcb, 0xf1, 0x0b, 0xef, 0x24 } } },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

EFI_STATUS EFIAPI CrownGopEntry (EFI_HANDLE Image, EFI_SYSTEM_TABLE *System)
{
  EFI_PHYSICAL_ADDRESS Address = 0;
  EFI_HANDLE Handle = NULL;
  EFI_STATUS Status;
  UINTN Pages = EFI_SIZE_TO_PAGES (CROWN_VIDEO_ALLOC);
  Status = gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, Pages, &Address);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  // Only accept pages from the board's own Boot Services pool.
  if (Address < CROWN_POOL || Address > CROWN_STACK - EFI_PAGES_TO_SIZE (Pages)) {
    Status = EFI_DEVICE_ERROR;
  } else {
    Status = CrownInitVideo (&mVideo, (VOID *)(UINTN)Address, EFI_PAGES_TO_SIZE (Pages));
  }
  if (!EFI_ERROR (Status)) {
    Status = gBS->InstallMultipleProtocolInterfaces (
                    &Handle, &gEfiDevicePathProtocolGuid, &mPath,
                    &gEfiGraphicsOutputProtocolGuid, &mVideo.Protocol,
                    &mRamGopGuid, &mVideo.Protocol, NULL);
  }
  if (EFI_ERROR (Status)) {
    gBS->FreePages (Address, Pages);
  }
  DEBUG ((DEBUG_INFO, "CROWN GOP: RAM only, install %r\n", Status));
  return Status;
}
