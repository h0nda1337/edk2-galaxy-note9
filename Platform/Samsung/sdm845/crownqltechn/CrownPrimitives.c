// SPDX-License-Identifier: BSD-2-Clause-Patent
// Tiny freestanding subset of the EDK2 API used by the read-only FdtLib
// sources. The SEC build uses the normal MdePkg libraries instead.
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>

UINT32 EFIAPI SwapBytes32 (UINT32 V) { return __builtin_bswap32 (V); }
UINT64 EFIAPI SwapBytes64 (UINT64 V) { return __builtin_bswap64 (V); }
UINT64 EFIAPI LShiftU64 (UINT64 V, UINTN N) { return V << N; }

INTN EFIAPI CompareMem (CONST VOID *A, CONST VOID *B, UINTN Size)
{
  CONST UINT8 *Left = A, *Right = B;
  for (UINTN I = 0; I < Size; I++) {
    if (Left[I] != Right[I]) return (INTN)Left[I] - Right[I];
  }
  return 0;
}

VOID *EFIAPI ScanMem8 (CONST VOID *Data, UINTN Size, UINT8 Byte)
{
  CONST UINT8 *Bytes = Data;
  for (UINTN I = 0; I < Size; I++) {
    if (Bytes[I] == Byte) return (VOID *)(Bytes + I);
  }
  return NULL;
}

UINTN EFIAPI AsciiStrnLenS (CONST CHAR8 *S, UINTN N)
{
  UINTN I = 0;
  if (S != NULL) while (I < N && S[I]) I++;
  return I;
}

UINTN EFIAPI AsciiStrLen (CONST CHAR8 *S) { return AsciiStrnLenS (S, MAX_UINTN); }

CHAR8 *EFIAPI AsciiStrStr (CONST CHAR8 *S, CONST CHAR8 *Find)
{
  UINTN Count = AsciiStrLen (Find);
  if (Count == 0) return (CHAR8 *)S;
  for (; *S; S++) {
    UINTN I = 0;
    while (I < Count && S[I] == Find[I]) I++;
    if (I == Count) return (CHAR8 *)S;
  }
  return NULL;
}
