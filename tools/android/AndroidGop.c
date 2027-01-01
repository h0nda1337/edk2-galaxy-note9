// SPDX-License-Identifier: BSD-2-Clause-Patent
// AArch64 JNI bridge. No system libraries, device nodes, files or display IO.
// This single-threaded test uses a Java-owned direct buffer as its backing store.
#include <jni.h>
#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "CrownGop.h"

STATIC CROWN_MODE mQuery;
STATIC BOOLEAN mBusy;

STATIC EFI_STATUS EFIAPI Allocate (EFI_MEMORY_TYPE Type, UINTN Bytes, VOID **Out)
{
  if (Bytes != sizeof (mQuery) || mBusy) {
    return EFI_OUT_OF_RESOURCES;
  }
  mBusy = TRUE;
  *Out = &mQuery;
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI Release (VOID *Data)
{
  if (!mBusy || Data != &mQuery) {
    return EFI_INVALID_PARAMETER;
  }
  mBusy = FALSE;
  return EFI_SUCCESS;
}

STATIC EFI_BOOT_SERVICES mBoot = { .AllocatePool = Allocate, .FreePool = Release };
EFI_BOOT_SERVICES *gBS = &mBoot;

VOID *EFIAPI CopyMem (VOID *D, CONST VOID *S, UINTN N)
{
  UINT8 *Dst = D;
  CONST UINT8 *Src = S;
  if ((UINTN)D > (UINTN)S && (UINTN)D - (UINTN)S < N) {
    while (N > 0) {
      N--;
      Dst[N] = Src[N];
    }
  } else {
    for (UINTN I = 0; I < N; I++) Dst[I] = Src[I];
  }
  return D;
}

// The freestanding compiler may lower structure copies to memcpy.
VOID *memcpy (VOID *D, CONST VOID *S, UINTN N) { return CopyMem (D, S, N); }

VOID *EFIAPI SetMem (VOID *D, UINTN N, UINT8 V)
{
  UINT8 *P = D;
  for (UINTN I = 0; I < N; I++) P[I] = V;
  return D;
}

VOID *EFIAPI ZeroMem (VOID *D, UINTN N) { return SetMem (D, N, 0); }

VOID *EFIAPI SetMem32 (VOID *D, UINTN N, UINT32 V)
{
  UINT32 *P = D;
  for (UINTN I = 0; I < N / 4; I++) P[I] = V;
  return D;
}

INTN EFIAPI CompareMem (CONST VOID *A, CONST VOID *B, UINTN N)
{
  CONST UINT8 *Left = A;
  CONST UINT8 *Right = B;
  for (UINTN I = 0; I < N; I++) {
    if (Left[I] != Right[I]) return (INTN)Left[I] - Right[I];
  }
  return 0;
}

JNIEXPORT jint JNICALL Java_org_crownlab_note9_goptest_CardActivity_paint (
  JNIEnv *Env, jclass Class, jobject Buffer, jint Mode
  )
{
  CROWN_VIDEO Video;
  VOID *Memory = (*Env)->GetDirectBufferAddress (Env, Buffer);
  jlong Size = (*Env)->GetDirectBufferCapacity (Env, Buffer);
  if (Mode < 0 || Mode >= CROWN_MODE_COUNT || Size != CROWN_VIDEO_ALLOC ||
      CrownInitVideo (&Video, Memory, (UINTN)Size) != EFI_SUCCESS ||
      CrownTestVideo (&Video.Protocol, (UINT32)Mode) != EFI_SUCCESS || mBusy) {
    return -1;
  }
  return (jint)Video.Info.PixelsPerScanLine;
}
