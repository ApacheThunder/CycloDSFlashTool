#ifndef CYCLODS_H
#define CYCLODS_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FLASH_FAULT_NONE,
    FLASH_FAULT_DATA_READY,
    FLASH_FAULT_BUSY
} FlashFaultKind;

typedef enum {
    FLASH_OP_ENABLE,
    FLASH_OP_ERASE,
    FLASH_OP_PROGRAM_OPEN,
    FLASH_OP_PROGRAM,
    FLASH_OP_PROGRAM_CLOSE,
    FLASH_OP_READ
} FlashOperation;

typedef struct {
    FlashFaultKind kind;
    FlashOperation operation;
    uint32_t address;     // operation target, even when stock polls address zero
    uint32_t busAddress;  // address actually sent with the stalled transfer
    uint32_t first;
    uint32_t last;
} FlashFault;

const FlashFault* flashFault(void);
uint32_t flashTicks(void);
uint32_t flashTicksPerSecond(void);
void FlashEnable(void);

void flasherase(uint32_t addr);
void writeopen(void);
void flashwrite(uint8_t Byte, uint32_t addr);
void writeclose(void);

uint8_t readbyte(uint32_t addr);
void readar(uint8_t* dest, uint32_t src, uint32_t size);

#ifdef __cplusplus
}
#endif

#endif // CYCLODS_H

