// SPDX-License-Identifier: BSD-2-Clause-Patent
// Run the same pre-relocation C checks on an AArch64 userspace CPU.
// No privileged operations. 0x83000000 is only a process virtual address.
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

extern uint32_t CrownPreflight(uint64_t address);
enum { LIMIT = 2 * 1024 * 1024 };

int main(void) {
    void *hint = (void *)(uintptr_t)0x83000000;
    unsigned char *buf = mmap(hint, LIMIT, PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buf != hint) {
        if (buf != MAP_FAILED) munmap(buf, LIMIT);
        fputs("Requested test address not available\n", stderr);
        return 2;
    }
    size_t bytes = 0;
    while (bytes < LIMIT) {
        ssize_t got = read(STDIN_FILENO, buf + bytes, LIMIT - bytes);
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) return 3;
        if (got == 0) break;
        bytes += (size_t)got;
    }
    unsigned char extra;
    if (bytes < 40 || (bytes == LIMIT && read(STDIN_FILENO, &extra, 1) != 0)) return 4;
    uint32_t declared = ((uint32_t)buf[4] << 24) | ((uint32_t)buf[5] << 16) |
                        ((uint32_t)buf[6] << 8) | buf[7];
    if (declared > bytes || declared < 40) return 5;
    if (mprotect(buf, LIMIT, PROT_READ) != 0) return 6;
    uint32_t result = CrownPreflight((uintptr_t)buf);
    printf("CROWN EL0 bytes=%zu verdict=%u\n", bytes, result);
    munmap(buf, LIMIT);
    return 0;
}
