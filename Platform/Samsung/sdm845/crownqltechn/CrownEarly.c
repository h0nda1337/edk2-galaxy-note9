// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/PcdLib.h>
#include <libfdt.h>
#include "Crown.h"

STATIC UINT64 CellPair (CONST fdt32_t *Cells)
{
  return LShiftU64 (fdt32_to_cpu (Cells[0]), 32) | fdt32_to_cpu (Cells[1]);
}

STATIC BOOLEAN Conflict (UINT64 Start, UINT64 Size)
{
  if (Size == 0) {
    return FALSE;
  }
  return Size > MAX_UINT64 - Start ||
         (Start < CROWN_END && Start + Size > CROWN_SCRATCH);
}

STATIC BOOLEAN InitrdFits (CONST VOID *Tree)
{
  INT32 Node = fdt_path_offset (Tree, "/chosen");
  INT32 A, B;
  CONST fdt32_t *First;
  CONST fdt32_t *Last;
  UINT64 Start, End;

  if (Node < 0) {
    return Node == -FDT_ERR_NOTFOUND;
  }
  First = fdt_getprop (Tree, Node, "linux,initrd-start", &A);
  Last  = fdt_getprop (Tree, Node, "linux,initrd-end", &B);
  if (A == -FDT_ERR_NOTFOUND && B == -FDT_ERR_NOTFOUND) {
    return TRUE;
  }
  if (First == NULL || Last == NULL || A != B || (A != 4 && A != 8)) {
    return FALSE;
  }
  Start = A == 4 ? fdt32_to_cpu (*First) : CellPair (First);
  End = B == 4 ? fdt32_to_cpu (*Last) : CellPair (Last);
  return End >= Start && !Conflict (Start, End - Start);
}

// FWC1 passes one complete v17 tree. Run before relocation and again in SEC.
STATIC BOOLEAN ValidLayout (CONST VOID *Tree)
{
  UINT32 Total, Struct, Strings, Reserve;
  if (fdt_check_header (Tree) != 0 || fdt_magic (Tree) != FDT_MAGIC ||
      fdt_version (Tree) != 17) {
    return FALSE;
  }
  Total = fdt_totalsize (Tree);
  Struct = fdt_off_dt_struct (Tree);
  Strings = fdt_off_dt_strings (Tree);
  Reserve = fdt_off_mem_rsvmap (Tree);
  return Total >= sizeof (struct fdt_header) && Total <= 0x200000 &&
         Reserve >= sizeof (struct fdt_header) && !(Reserve & 7) &&
         Reserve < Struct && !(Struct & 3) && Struct < Strings && Strings <= Total &&
         fdt_size_dt_struct (Tree) <= Strings - Struct &&
         fdt_size_dt_strings (Tree) <= Total - Strings;
}


enum {
  CrownReady = 1, CrownLoadAddress, CrownHeader, CrownInitrd, CrownCompatible,
  CrownModel, CrownSoc, CrownBoard, CrownRamEncoding, CrownRamCoverage,
  CrownReserveTable, CrownReservedBus, CrownRegEncoding, CrownCollision
};

STATIC UINT32 CheckTree (CONST VOID *Tree)
{
  INT32 Node, Parent, Len, I, Num;
  CONST fdt32_t *Reg;
  CONST CHAR8 *Model;
  STATIC CONST CHAR8 Prefix[] = "Samsung CROWNQLTE CHN HK PROJECT Rev";
  UINT64 Start, Size;
  UINT64 Covered = CROWN_SCRATCH;
  UINT64 Next;
  INT32 Pass;

  if (!ValidLayout (Tree)) {
    return CrownHeader;
  }
  if (!InitrdFits (Tree)) {
    return CrownInitrd;
  }
  if (fdt_address_cells (Tree, 0) != 2 || fdt_size_cells (Tree, 0) != 2 ||
      fdt_node_check_compatible (Tree, 0, "qcom,sdm845") != 0) {
    return CrownCompatible;
  }
  Model = fdt_getprop (Tree, 0, "model", &Len);
  if (Model == NULL || Len != sizeof (Prefix) + 2 || Model[Len-1] != 0 ||
      CompareMem (Model, Prefix, sizeof (Prefix) - 1) != 0) {
    return CrownModel;
  }
  Reg = fdt_getprop (Tree, 0, "qcom,msm-id", &Len);
  if (Reg == NULL || Len != 8 || fdt32_to_cpu (Reg[0]) != 321 ||
      fdt32_to_cpu (Reg[1]) != 0x20001) {
    return CrownSoc;
  }
  Reg = fdt_getprop (Tree, 0, "qcom,board-id", &Len);
  if (Reg == NULL || Len != 8 || fdt32_to_cpu (Reg[0]) != 8) {
    return CrownBoard;
  }
  I = fdt32_to_cpu (Reg[1]);
  if ((I != 3 && I != 5 && I != 6 && I != 10) ||
      Model[sizeof (Prefix) - 1] != '0' + I / 10 || Model[sizeof (Prefix)] != '0' + I % 10) {
    return CrownBoard;
  }
  DEBUG ((DEBUG_INFO, "CROWN DT: %a\n", Model));
  Node = fdt_path_offset (Tree, "/memory");
  if (Node < 0) {
    return CrownRamEncoding;
  }
  Reg = fdt_getprop (Tree, Node, "reg", &Len);
  // A live SM-N9600 exposed a 32-byte memory/reg. With 2+2 cells that
  // encodes two banks. Require continuous coverage regardless of order.
  // Bound the number of scans and never sum sizes across a hole.
  if (Reg == NULL || Len <= 0 || Len % 16 != 0 || Len / 16 > 64) {
    return CrownRamEncoding;
  }
  for (Pass = 0; Pass < Len / 16 && Covered < CROWN_END; Pass++) {
    Next = Covered;
    for (I = 0; I < Len / 4; I += 4) {
      Start = CellPair (Reg + I);
      Size = CellPair (Reg + I + 2);
      if (Size > MAX_UINT64 - Start) {
        return CrownRamEncoding;
      }
      if (Start <= Covered && Start + Size > Next) {
        Next = Start + Size;
      }
    }
    if (Next == Covered) {
      break;
    }
    Covered = Next;
  }
  if (Covered < CROWN_END) {
    DEBUG ((DEBUG_ERROR, "CROWN no RAM coverage\n"));
    return CrownRamCoverage;
  }
  Num = (fdt_off_dt_struct (Tree) - fdt_off_mem_rsvmap (Tree)) / 16;
  for (I = 0; I < Num; I++) {
    if (fdt_get_mem_rsv (Tree, I, &Start, &Size) != 0 || Conflict (Start, Size)) {
      return CrownReserveTable;
    }
    if (Size == 0) {
      break;
    }
  }
  if (I == Num) {
    return CrownReserveTable;
  }
  Parent = fdt_path_offset (Tree, "/reserved-memory");
  if (Parent < 0 || fdt_address_cells (Tree, Parent) != 2 ||
      fdt_size_cells (Tree, Parent) != 2) {
    return CrownReservedBus;
  }
  fdt_getprop (Tree, Parent, "ranges", &Len);
  if (Len != 0) {
    return CrownReservedBus;
  }
  for (Node = fdt_first_subnode (Tree, Parent); Node >= 0; Node = fdt_next_subnode (Tree, Node)) {
    Reg = fdt_getprop (Tree, Node, "reg", &Len);
    if (Reg == NULL && Len == -FDT_ERR_NOTFOUND) {
      continue; // A size-only request has no fixed physical address.
    }
    if (Reg == NULL || Len <= 0 || Len % 16 != 0) {
      return CrownRegEncoding;
    }
    for (I = 0; I < Len / 4; I += 4) {
      if (Conflict (CellPair (Reg + I), CellPair (Reg + I + 2))) {
        DEBUG ((DEBUG_ERROR, "CROWN conflicting reservation\n"));
        return CrownCollision;
      }
    }
  }
  return Node == -FDT_ERR_NOTFOUND ? CrownReady : CrownRegEncoding;
}

UINT32 CrownPreflight (UINT64 Address)
{
  if (Address < 0x80000000ULL || Address > 0x85400000ULL || (Address & 7) != 0) {
    return CrownHeader;
  }
  return CheckTree ((CONST VOID *)(UINTN)Address);
}

#ifndef CROWN_SHIM
VOID PlatformInitialize (VOID)
{
  UINT64 Address = *(volatile UINT64 *)(UINTN)FixedPcdGet64 (PcdDeviceTreeStore);
  *(volatile UINT32 *)(UINTN)CROWN_LOG = 0;
  DEBUG ((DEBUG_INFO, "CROWN SEC: SM-N9600 FDT=0x%lx\n", Address));
  if (CrownPreflight (Address) != CrownReady) {
    DEBUG ((DEBUG_ERROR, "CROWN SEC REJECT\n"));
    CpuDeadLoop ();
  }
  DEBUG ((DEBUG_INFO, "CROWN SEC PASS\n"));
}
#endif
