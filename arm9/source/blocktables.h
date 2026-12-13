#ifndef BLOCKTABLES_H
#define BLOCKTABLES_H

#include <nds/ndstypes.h>

#ifdef __cplusplus
extern "C" {
#endif

ALIGN(16) extern u32 arm7BlockTable[0x200];
ALIGN(16) extern u32 arm9BlockTable[0x200];
ALIGN(16) extern u32 twl9BlockTable[0x200];

#ifdef __cplusplus
}
#endif

#endif

