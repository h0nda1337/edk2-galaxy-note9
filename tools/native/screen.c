// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host the unmodified RAM GOP and its self-test at EL0. Only two memory
// allocation calls are supplied in the test Boot Services table.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef NULL  // EDK II provides its own definition.
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "CrownGop.h"

static EFI_STATUS EFIAPI Allocate (EFI_MEMORY_TYPE Type, UINTN Bytes, VOID **Result)
{
  *Result = malloc (Bytes);
  return *Result ? EFI_SUCCESS : EFI_OUT_OF_RESOURCES;
}

static EFI_STATUS EFIAPI Release (VOID *Data)
{
  free (Data);
  return EFI_SUCCESS;
}

static EFI_BOOT_SERVICES Services = { .AllocatePool = Allocate, .FreePool = Release };
EFI_BOOT_SERVICES *gBS = &Services;

VOID *EFIAPI CopyMem (VOID *D, CONST VOID *S, UINTN Bytes) { return memmove (D, S, Bytes); }
VOID *EFIAPI ZeroMem (VOID *D, UINTN Bytes) { return memset (D, 0, Bytes); }
VOID *EFIAPI SetMem (VOID *D, UINTN Bytes, UINT8 V) { return memset (D, V, Bytes); }
INTN EFIAPI CompareMem (CONST VOID *A, CONST VOID *B, UINTN Bytes) { return memcmp (A, B, Bytes); }

VOID *EFIAPI SetMem32 (VOID *D, UINTN Bytes, UINT32 V)
{
  UINT32 *P = D;
  for (UINTN I = 0; I < Bytes / 4; I++) {
    P[I] = V;
  }
  return D;
}

int main (int argc, char **argv)
{
  CROWN_VIDEO Video = { 0 };
  UINT8 *Allocation;
  UINT32 Mode;
  int Result = 1;
  if (argc != 2 || argv[1][0] < '0' || argv[1][0] >= '0' + CROWN_MODE_COUNT || argv[1][1]) {
    return 2;
  }
  Mode = argv[1][0] - '0';
  Allocation = malloc (CROWN_VIDEO_ALLOC);
  if (Allocation == NULL) {
    return 3;
  }
  // Refuse to initialize with a buffer one byte too short.
  if (CrownInitVideo (&Video, Allocation, CROWN_VIDEO_ALLOC - 1) == EFI_OUT_OF_RESOURCES &&
      CrownInitVideo (&Video, Allocation, CROWN_VIDEO_ALLOC) == EFI_SUCCESS &&
      CrownTestVideo (&Video.Protocol, Mode) == EFI_SUCCESS &&
      fwrite (Allocation + CROWN_GUARD_BYTES, 1, Video.State.FrameBufferSize, stdout) ==
      Video.State.FrameBufferSize && fflush (stdout) == 0) {
    Result = 0;
  }
  free (Allocation);
  return Result;
}
