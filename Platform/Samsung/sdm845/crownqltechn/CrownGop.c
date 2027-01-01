// SPDX-License-Identifier: BSD-2-Clause-Patent
// A single RAM-backed GOP, shared by the DXE driver and the Android EL0 test.
// No physical display address, MMIO access or panel commands.
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "CrownGop.h"

#define MODE(W,H,P) { 0, W, H, PixelBlueGreenRedReserved8BitPerColor, { 0,0,0,0 }, P }
STATIC CONST CROWN_MODE mModes[] = {
  MODE (1440, 2960, 1472), MODE (1080, 2220, 1088), MODE (720, 1480, 768)
};
STATIC_ASSERT (ARRAY_SIZE (mModes) == CROWN_MODE_COUNT, "GOP mode count");
STATIC_ASSERT (sizeof (CROWN_PIXEL) == 4, "Expected 32-bit BGRX pixels");
STATIC_ASSERT (OFFSET_OF (CROWN_VIDEO, Protocol) == 0, "Protocol must be first");

STATIC EFI_STATUS EFIAPI Query (
  CROWN_GOP *This, UINT32 Number, UINTN *SizeOfInfo, CROWN_MODE **Info
  )
{
  EFI_STATUS Status;
  if (This == NULL || Number >= ARRAY_SIZE (mModes) || SizeOfInfo == NULL || Info == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  Status = gBS->AllocatePool (EfiBootServicesData, sizeof (**Info), (VOID **)Info);
  if (!EFI_ERROR (Status)) {
    CopyMem (*Info, &mModes[Number], sizeof (**Info));
    *SizeOfInfo = sizeof (**Info);
  }
  return Status;
}

STATIC EFI_STATUS EFIAPI SelectMode (CROWN_GOP *This, UINT32 Number)
{
  CROWN_VIDEO *Video = (CROWN_VIDEO *)This;
  CONST CROWN_MODE *Info;
  UINTN Bytes, Pitch, Y;
  UINT8 *Frame;

  if (Video == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (Number >= ARRAY_SIZE (mModes)) {
    return EFI_UNSUPPORTED;
  }
  Info = &mModes[Number];
  Pitch = Info->PixelsPerScanLine * sizeof (CROWN_PIXEL);
  Bytes = Pitch * Info->VerticalResolution;
  if (Bytes > Video->Bytes - 2 * CROWN_GUARD_BYTES) {
    return EFI_OUT_OF_RESOURCES;
  }
  Frame = Video->Allocation + CROWN_GUARD_BYTES;
  Video->Info = *Info;
  Video->State.Mode = Number;
  Video->State.FrameBufferBase = (UINTN)Frame;
  Video->State.FrameBufferSize = Bytes;
  SetMem (Video->Allocation, CROWN_GUARD_BYTES, CROWN_FILL_GUARD);
  SetMem (Frame + Bytes, CROWN_GUARD_BYTES, CROWN_FILL_GUARD);
  // Clear visible pixels to black. Mark padding to catch incorrect line pitch.
  for (Y = 0; Y < Info->VerticalResolution; Y++) {
    UINTN Visible = Info->HorizontalResolution * sizeof (CROWN_PIXEL);
    ZeroMem (Frame, Visible);
    SetMem (Frame + Visible, Pitch - Visible, CROWN_PAD);
    Frame += Pitch;
  }
  return EFI_SUCCESS;
}

STATIC BOOLEAN Fits (UINTN Pos, UINTN Size, UINTN Limit)
{
  return Pos < Limit && Size <= Limit - Pos;
}

STATIC BOOLEAN BufferFits (UINTN X, UINTN Y, UINTN W, UINTN H, UINTN Stride)
{
  // Stride is in pixels. Keep the largest byte offset representable.
  return Fits (X, W, Stride) && Fits (Y, H, MAX_UINTN / sizeof (CROWN_PIXEL) / Stride);
}

STATIC EFI_STATUS EFIAPI Blt (
  CROWN_GOP *This, CROWN_PIXEL *Buffer, EFI_GRAPHICS_OUTPUT_BLT_OPERATION Op,
  UINTN Sx, UINTN Sy, UINTN Dx, UINTN Dy, UINTN W, UINTN H, UINTN Delta
  )
{
  CROWN_VIDEO *Video = (CROWN_VIDEO *)This;
  UINTN Pitch, Stride, Row, Width, Height;
  CROWN_PIXEL *Frame;
  UINT32 Color = 0;
  if (Video == NULL || W == 0 || H == 0 || (UINTN)Op >= EfiGraphicsOutputBltOperationMax ||
      (Op != EfiBltVideoToVideo && Buffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }
  Width = Video->Info.HorizontalResolution;
  Height = Video->Info.VerticalResolution;
  Pitch = Video->Info.PixelsPerScanLine;
  Frame = (CROWN_PIXEL *)(UINTN)Video->State.FrameBufferBase;
  if (Op != EfiBltVideoToBltBuffer && (!Fits (Dx, W, Width) || !Fits (Dy, H, Height))) {
    return EFI_INVALID_PARAMETER;
  }
  if ((Op == EfiBltVideoToVideo || Op == EfiBltVideoToBltBuffer) &&
      (!Fits (Sx, W, Width) || !Fits (Sy, H, Height))) {
    return EFI_INVALID_PARAMETER;
  }
  Stride = Delta == 0 ? W : Delta / sizeof (CROWN_PIXEL);
  if (Op == EfiBltBufferToVideo || Op == EfiBltVideoToBltBuffer) {
    if (Stride == 0 || Delta % sizeof (CROWN_PIXEL) != 0 ||
        !(Op == EfiBltBufferToVideo ? BufferFits (Sx, Sy, W, H, Stride) :
                                     BufferFits (Dx, Dy, W, H, Stride))) {
      return EFI_INVALID_PARAMETER;
    }
  }
  if (Op == EfiBltVideoFill) {
    CopyMem (&Color, Buffer, sizeof (Color));
  }
  for (Row = 0; Row < H; Row++) {
    // Copy a downward overlapping rectangle bottom-up. CopyMem handles X overlap.
    UINTN N = (Op == EfiBltVideoToVideo && Dy > Sy) ? H - Row - 1 : Row;
    if (Op == EfiBltVideoToBltBuffer) {
      CopyMem (Buffer + (Dy + N) * Stride + Dx, Frame + (Sy + N) * Pitch + Sx, W * 4);
    } else {
      CROWN_PIXEL *Dest = Frame + (Dy + N) * Pitch + Dx;
      if (Op == EfiBltVideoFill) {
        SetMem32 (Dest, W * 4, Color);
      } else if (Op == EfiBltBufferToVideo) {
        CopyMem (Dest, Buffer + (Sy + N) * Stride + Sx, W * 4);
      } else {
        CopyMem (Dest, Frame + (Sy + N) * Pitch + Sx, W * 4);
      }
    }
  }
  return EFI_SUCCESS;
}

EFI_STATUS CrownInitVideo (CROWN_VIDEO *Video, VOID *Memory, UINTN Capacity)
{
  if (Video == NULL || Memory == NULL || ((UINTN)Memory & 3) != 0) {
    return EFI_INVALID_PARAMETER;
  }
  if (Capacity < CROWN_VIDEO_ALLOC) {
    return EFI_OUT_OF_RESOURCES;
  }
  Video->Allocation = Memory;
  Video->Bytes = Capacity;
  Video->State.MaxMode = ARRAY_SIZE (mModes);
  Video->State.SizeOfInfo = sizeof (Video->Info);
  Video->State.Info = &Video->Info;
  Video->Protocol.Mode = &Video->State;
  Video->Protocol.QueryMode = Query;
  Video->Protocol.SetMode = SelectMode;
  Video->Protocol.Blt = Blt;
  return SelectMode (&Video->Protocol, 0);
}
