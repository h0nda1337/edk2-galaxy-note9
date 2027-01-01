// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Base.h>
#include <Library/BaseLib.h>
#include <Library/SerialPortLib.h>
#include "Crown.h"

// Single boot CPU. Preserve the log when DXE initializes its library instance.
// The count is the number of committed bytes immediately following it.
RETURN_STATUS EFIAPI SerialPortInitialize (VOID) { return RETURN_SUCCESS; }

UINTN EFIAPI SerialPortWrite (IN UINT8 *Buffer, IN UINTN Count)
{
  volatile UINT32 *Used = (volatile UINT32 *)(UINTN)CROWN_LOG;
  volatile UINT8 *Text = (volatile UINT8 *)(Used + 1);
  UINT32 Offset = *Used;
  UINTN I;

  if (Buffer == NULL || Offset >= CROWN_LOG_SIZE - sizeof (*Used)) {
    return 0;
  }
  Count = MIN (Count, CROWN_LOG_SIZE - sizeof (*Used) - Offset);
  for (I = 0; I < Count; I++) {
    Text[Offset + I] = Buffer[I];
  }
  MemoryFence ();
  *Used = Offset + (UINT32)Count;
  return Count;
}

UINTN EFIAPI SerialPortRead (OUT UINT8 *Buffer, IN UINTN Count) { return 0; }
BOOLEAN EFIAPI SerialPortPoll (VOID) { return FALSE; }
RETURN_STATUS EFIAPI SerialPortSetControl (IN UINT32 Control) { return RETURN_UNSUPPORTED; }
RETURN_STATUS EFIAPI SerialPortGetControl (OUT UINT32 *Control) { return RETURN_UNSUPPORTED; }
RETURN_STATUS EFIAPI SerialPortSetAttributes (
  IN OUT UINT64 *BaudRate, IN OUT UINT32 *ReceiveFifoDepth,
  IN OUT UINT32 *Timeout, IN OUT EFI_PARITY_TYPE *Parity,
  IN OUT UINT8 *DataBits, IN OUT EFI_STOP_BITS_TYPE *StopBits
  )
{
  return RETURN_UNSUPPORTED;
}
