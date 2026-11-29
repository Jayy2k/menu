#pragma once

// Fallback memory flag values (FreeBSD/PS4 numbering) in case the
// toolchain headers don't define the POSIX names.
#ifndef PROT_READ
#define PROT_READ  0x01
#endif
#ifndef PROT_WRITE
#define PROT_WRITE 0x02
#endif
#ifndef PROT_EXEC
#define PROT_EXEC  0x04
#endif

// Flexible-memory maps on PS4 take flags = 0, so these resolve to 0.
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS 0
#endif
#ifndef MAP_PRIVATE
#define MAP_PRIVATE 0
#endif