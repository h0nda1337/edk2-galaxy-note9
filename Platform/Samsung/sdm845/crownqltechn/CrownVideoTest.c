// SPDX-License-Identifier: BSD-2-Clause-Patent
// Tests the private, guarded RAM target only. Never call on a panel GOP.
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "CrownGop.h"

BOOLEAN CrownVideoIntact (CROWN_GOP *Gop)
{
  CROWN_MODE *Info = Gop->Mode->Info;
  UINT8 *Frame = (UINT8 *)(UINTN)Gop->Mode->FrameBufferBase;
  UINT8 *First = Frame - CROWN_GUARD_BYTES;
  UINTN Pitch = Info->PixelsPerScanLine * 4;
  UINTN X, Y;
  for (X = 0; X < CROWN_GUARD_BYTES; X++) {
    if (First[X] != CROWN_FILL_GUARD ||
        Frame[Gop->Mode->FrameBufferSize + X] != CROWN_FILL_GUARD) {
      return FALSE;
    }
  }
  for (Y = 0; Y < Info->VerticalResolution; Y++) {
    for (X = Info->HorizontalResolution * 4; X < Pitch; X++) {
      if (Frame[Y * Pitch + X] != CROWN_PAD) {
        return FALSE;
      }
    }
  }
  return TRUE;
}

#define EXPECT(expr) do { if (!(expr)) return EFI_DEVICE_ERROR; } while (0)

EFI_STATUS CrownTestVideo (CROWN_GOP *Gop, UINT32 Mode)
{
  CROWN_MODE *Info = NULL;
  CROWN_PIXEL Source[4][6], Output[4][6], Black = { 0, 0, 0, 0 };
  CROWN_PIXEL Color = { 0x24, 0x85, 0xEC, 0 };
  UINTN Size = 0, W, H, X, Y;
  EFI_STATUS Status;
  STATIC CONST UINT32 Widths[] = { 1440, 1080, 720 };
  STATIC CONST UINT32 Heights[] = { 2960, 2220, 1480 };
  STATIC CONST UINT32 Strides[] = { 1472, 1088, 768 };

  EXPECT (Gop != NULL && Mode < ARRAY_SIZE (Widths) && Gop->Mode->MaxMode == CROWN_MODE_COUNT);
  EXPECT (Gop->QueryMode (Gop, CROWN_MODE_COUNT, &Size, &Info) == EFI_INVALID_PARAMETER);
  EXPECT (Gop->SetMode (Gop, CROWN_MODE_COUNT) == EFI_UNSUPPORTED);
  Status = Gop->QueryMode (Gop, Mode, &Size, &Info);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  EXPECT (Info != NULL && Size == sizeof (*Info));
  W = Info->HorizontalResolution;
  H = Info->VerticalResolution;
  EXPECT (W == Widths[Mode] && H == Heights[Mode] && Info->PixelsPerScanLine == Strides[Mode]);
  EXPECT (Info->PixelFormat == PixelBlueGreenRedReserved8BitPerColor);
  EXPECT (Gop->SetMode (Gop, Mode) == EFI_SUCCESS && Gop->Mode->Mode == Mode);
  EXPECT (CompareMem (Info, Gop->Mode->Info, Size) == 0);
  EXPECT (gBS->FreePool (Info) == EFI_SUCCESS);
  EXPECT (Gop->Mode->FrameBufferSize == H * Strides[Mode] * 4);

  // SetMode clears the last visible pixel. A 1x1 fill must reach it.
  EXPECT (Gop->Blt (Gop, &Output[0][0], EfiBltVideoToBltBuffer, W-1, H-1, 0, 0, 1, 1, 0) == EFI_SUCCESS);
  EXPECT (CompareMem (&Output[0][0], &Black, sizeof (Black)) == 0);
  EXPECT (Gop->Blt (Gop, &Color, EfiBltVideoFill, 0, 0, W-1, H-1, 1, 1, 0) == EFI_SUCCESS);
  EXPECT (Gop->Blt (Gop, &Output[0][0], EfiBltVideoToBltBuffer, W-1, H-1, 0, 0, 1, 1, 0) == EFI_SUCCESS);
  EXPECT (CompareMem (&Output[0][0], &Color, sizeof (Color)) == 0);

  // Transfer a subrectangle, move it over itself in both directions and read it back.
  for (Y = 0; Y < 4; Y++) {
    for (X = 0; X < 6; X++) {
      Source[Y][X] = Color;
      Source[Y][X].Blue = (UINT8)(X + 16 * Y);
    }
  }
  ZeroMem (Output, sizeof (Output));
  EXPECT (Gop->Blt (Gop, &Source[0][0], EfiBltBufferToVideo, 1, 1, 3, 4, 4, 3, sizeof (Source[0])) == EFI_SUCCESS);
  EXPECT (Gop->Blt (Gop, NULL, EfiBltVideoToVideo, 3, 4, 4, 5, 4, 3, 0) == EFI_SUCCESS);
  EXPECT (Gop->Blt (Gop, NULL, EfiBltVideoToVideo, 4, 5, 3, 4, 4, 3, 0) == EFI_SUCCESS);
  EXPECT (Gop->Blt (Gop, &Output[0][0], EfiBltVideoToBltBuffer, 3, 4, 1, 1, 4, 3, sizeof (Output[0])) == EFI_SUCCESS);
  for (Y = 1; Y < 4; Y++) {
    EXPECT (CompareMem (&Source[Y][1], &Output[Y][1], 4 * sizeof (Color)) == 0);
    EXPECT (Output[Y][0].Red == 0 && Output[Y][5].Red == 0);
  }
  EXPECT (Gop->Blt (Gop, &Color, EfiBltVideoFill, 0, 0, W-1, H-1, 2, 1, 0) == EFI_INVALID_PARAMETER);
  EXPECT (Gop->Blt (Gop, &Color, EfiBltVideoFill, 0, 0, 0, 0, 0, 1, 0) == EFI_INVALID_PARAMETER);
  EXPECT (Gop->Blt (Gop, NULL, EfiBltVideoToVideo, 0, H, 0, 0, 1, 1, 0) == EFI_INVALID_PARAMETER);
  EXPECT (Gop->Blt (Gop, &Color, EfiBltBufferToVideo, 0, 0, 0, 0, 2, 1, 4) == EFI_INVALID_PARAMETER);
  EXPECT (Gop->Blt (Gop, NULL, EfiBltVideoFill, 0, 0, 0, 0, 1, 1, 0) == EFI_INVALID_PARAMETER);
  EXPECT (CrownVideoIntact (Gop));
  Status = CrownDrawCard (Gop);
  EXPECT (!EFI_ERROR (Status) && CrownVideoIntact (Gop));
  return EFI_SUCCESS;
}
