// SPDX-License-Identifier: BSD-2-Clause-Patent
// Original portrait test card drawn through the UEFI GOP. All coordinates
// refer to a 720 x 1480 grid, scaled at rectangle boundaries to avoid seams.
#include <Uefi.h>
#include "CrownGop.h"

typedef struct {
  CROWN_GOP *Gop;
  UINTN     Width;
  EFI_STATUS Status;
} CANVAS;

#define WHITE   0xEFF7FF
#define DIM     0x89A5BC
#define TEAL    0x41E5B0
#define BLUE    0x528DFF
#define ORANGE  0xFF9862
#define DARK    0x091422
#define PANEL   0x102339
#define RULE    0x29445E

STATIC VOID Rect (CANVAS *C, UINTN X, UINTN Y, UINTN W, UINTN H, UINT32 Rgb)
{
  CROWN_PIXEL Pixel;
  UINTN Left = X * C->Width / 720;
  UINTN Top = Y * C->Width / 720;
  UINTN Right = (X + W) * C->Width / 720;
  UINTN Bottom = (Y + H) * C->Width / 720;
  if (EFI_ERROR (C->Status)) {
    return;
  }
  Pixel.Red = (UINT8)(Rgb >> 16);
  Pixel.Green = (UINT8)(Rgb >> 8);
  Pixel.Blue = (UINT8)Rgb;
  Pixel.Reserved = 0;
  C->Status = C->Gop->Blt (C->Gop, &Pixel, EfiBltVideoFill, 0, 0, Left, Top,
                            Right - Left, Bottom - Top, 0);
}

// Five-column diagnostic lettering. Each row uses the low five bits.
STATIC CONST struct {
  CHAR8 Name;
  UINT8 Row[7];
} mLetters[] = {
  { '0', { 14,17,19,21,25,17,14 } }, { '1', { 4,12,4,4,4,4,14 } },
  { '2', { 14,17,1,2,4,8,31 } },     { '3', { 30,1,1,14,1,1,30 } },
  { '4', { 2,6,10,18,31,2,2 } },     { '5', { 31,16,16,30,1,1,30 } },
  { '6', { 14,16,16,30,17,17,14 } }, { '7', { 31,1,2,4,8,8,8 } },
  { '8', { 14,17,17,14,17,17,14 } }, { '9', { 14,17,17,15,1,1,14 } },
  { 'A', { 14,17,17,31,17,17,17 } }, { 'B', { 30,17,17,30,17,17,30 } },
  { 'C', { 15,16,16,16,16,16,15 } }, { 'D', { 30,17,17,17,17,17,30 } },
  { 'E', { 31,16,16,30,16,16,31 } }, { 'F', { 31,16,16,30,16,16,16 } },
  { 'G', { 15,16,16,23,17,17,15 } }, { 'H', { 17,17,17,31,17,17,17 } },
  { 'I', { 31,4,4,4,4,4,31 } },      { 'K', { 17,18,20,24,20,18,17 } },
  { 'L', { 16,16,16,16,16,16,31 } }, { 'M', { 17,27,21,21,17,17,17 } },
  { 'N', { 17,25,21,21,19,17,17 } }, { 'O', { 14,17,17,17,17,17,14 } },
  { 'P', { 30,17,17,30,16,16,16 } }, { 'R', { 30,17,17,30,20,18,17 } },
  { 'S', { 15,16,16,14,1,1,30 } },   { 'T', { 31,4,4,4,4,4,4 } },
  { 'U', { 17,17,17,17,17,17,14 } }, { 'V', { 17,17,17,17,17,10,4 } },
  { 'W', { 17,17,17,21,21,21,10 } }, { 'X', { 17,17,10,4,10,17,17 } },
  { '-', { 0,0,0,31,0,0,0 } },       { '/', { 1,1,2,4,8,16,16 } },
  { '.', { 0,0,0,0,0,6,6 } },        { ' ', { 0,0,0,0,0,0,0 } }
};

STATIC VOID Text (CANVAS *C, UINTN X, UINTN Y, UINTN Scale, UINT32 Color, CONST CHAR8 *S)
{
  UINTN I, R, Col;
  for (; *S; S++, X += 6 * Scale) {
    for (I = 0; I < ARRAY_SIZE (mLetters); I++) {
      if (mLetters[I].Name == *S) {
        break;
      }
    }
    if (I == ARRAY_SIZE (mLetters)) {
      C->Status = EFI_UNSUPPORTED;
      return;
    }
    for (R = 0; R < 7; R++) {
      for (Col = 0; Col < 5; Col++) {
        if (mLetters[I].Row[R] & (16U >> Col)) {
          Rect (C, X + Col * Scale, Y + R * Scale, Scale, Scale, Color);
        }
      }
    }
  }
}

EFI_STATUS CrownDrawCard (CROWN_GOP *Gop)
{
  STATIC CONST UINT32 Bars[] = { 0xFFFFFF,0xFFFF00,0x00FFFF,0x00FF00,0xFF00FF,0xFF0000,0x0000FF,0 };
  STATIC CONST CHAR8 *Sizes[] = { "1440 X 2960", "1080 X 2220", "720 X 1480" };
  STATIC CONST CHAR8 *Strides[] = { "1472 PX", "1088 PX", "768 PX" };
  UINT32 Mode = Gop->Mode->Mode;
  CANVAS C = { Gop, Gop->Mode->Info->HorizontalResolution, EFI_SUCCESS };
  UINTN I, J;
  if (Mode >= ARRAY_SIZE (Sizes)) {
    return EFI_UNSUPPORTED;
  }

  Rect (&C, 0, 0, 720, 1480, DARK);
  Rect (&C, 52, 60, 20, 20, TEAL);
  Text (&C, 90, 60, 3, WHITE, "NOTE 9");
  Text (&C, 526, 60, 3, DIM, "SM-N9600");
  Rect (&C, 52, 116, 616, 2, RULE);
  Text (&C, 52, 182, 17, WHITE, "EDK II");
  Text (&C, 54, 344, 4, TEAL, "GOP  /  RAM TEST");
  Rect (&C, 52, 432, 616, 448, PANEL);
  // A square grid, center lines and two rings expose stretch and clipping.
  for (I = 0; I < 11; I++) {
    Rect (&C, 80 + I * 56, 460, 1, 392, RULE);
  }
  for (I = 0; I < 8; I++) {
    Rect (&C, 80, 460 + I * 56, 560, 1, RULE);
  }
  Rect (&C, 80, 655, 560, 2, BLUE);
  Rect (&C, 359, 460, 2, 392, BLUE);
  for (I = 0; I <= 144; I += 2) {
    for (J = 0; J <= 144; J += 2) {
      UINTN D = I * I + J * J;
      UINT32 Color;
      if (D <= 144 * 144 && D >= 140 * 140) {
        Color = TEAL;
      } else if (D <= 96 * 96 && D >= 94 * 94) {
        Color = WHITE;
      } else {
        continue;
      }
      Rect (&C, 359 + I, 655 + J, 2, 2, Color);
      Rect (&C, 359 - I, 655 + J, 2, 2, Color);
      Rect (&C, 359 + I, 655 - J, 2, 2, Color);
      Rect (&C, 359 - I, 655 - J, 2, 2, Color);
    }
  }
  Rect (&C, 340, 636, 40, 40, DARK);
  Rect (&C, 350, 646, 20, 20, ORANGE);
  for (I = 0; I < 8; I++) {
    Rect (&C, 52 + I * 77, 904, 77, 68, Bars[I]);
  }
  for (I = 0; I < 28; I++) {
    Rect (&C, 52 + I * 22, 980, 22, 28, (UINT32)(I * 255 / 27) * 0x010101U);
  }
  Text (&C, 52, 1080, 3, DIM, "MODE");
  Text (&C, 382, 1080, 3, DIM, "STRIDE");
  Text (&C, 52, 1126, 4, WHITE, Sizes[Mode]);
  Text (&C, 382, 1126, 4, WHITE, Strides[Mode]);
  Text (&C, 52, 1218, 3, DIM, "FORMAT");
  Text (&C, 382, 1218, 3, DIM, "CPU");
  Text (&C, 52, 1264, 4, WHITE, "BGRX 32");
  Text (&C, 382, 1264, 4, WHITE, "AARCH64");
  Rect (&C, 52, 1354, 616, 2, RULE);
  Text (&C, 52, 1398, 3, TEAL, "CROWN");
  Text (&C, 508, 1398, 3, DIM, "LAB / 0.4");
  return C.Status;
}
