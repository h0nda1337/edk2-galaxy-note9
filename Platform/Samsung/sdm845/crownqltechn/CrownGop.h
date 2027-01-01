// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef CROWN_GOP_H
#define CROWN_GOP_H

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>

// Android display sizes. Pitch and BGRX are test parameters, not panel data.
// A second protocol key distinguishes the private guarded test buffer.
#define CROWN_RAM_GOP_GUID \
  { 0x0311cd0e, 0x75b8, 0x4cd9, { 0x8a, 0x16, 0x69, 0x83, 0x7e, 0x6e, 0x44, 0x5c } }
#define CROWN_MODE_COUNT    3U
#define CROWN_VIDEO_BYTES   (1472U * 2960U * 4U)
#define CROWN_GUARD_BYTES   EFI_PAGE_SIZE
#define CROWN_VIDEO_ALLOC   (CROWN_VIDEO_BYTES + 2 * CROWN_GUARD_BYTES)
#define CROWN_FILL_GUARD    0xC3
#define CROWN_PAD           0xA5

typedef EFI_GRAPHICS_OUTPUT_BLT_PIXEL CROWN_PIXEL;
typedef EFI_GRAPHICS_OUTPUT_PROTOCOL CROWN_GOP;
typedef EFI_GRAPHICS_OUTPUT_MODE_INFORMATION CROWN_MODE;

typedef struct {
  CROWN_GOP                          Protocol;
  EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE  State;
  CROWN_MODE                         Info;
  UINT8                              *Allocation;
  UINTN                              Bytes;
} CROWN_VIDEO;

EFI_STATUS CrownInitVideo (CROWN_VIDEO *Video, VOID *Memory, UINTN Capacity);
BOOLEAN CrownVideoIntact (CROWN_GOP *Gop);
EFI_STATUS CrownDrawCard (CROWN_GOP *Gop);
EFI_STATUS CrownTestVideo (CROWN_GOP *Gop, UINT32 Mode);

#endif
