#ifndef CYCLODS_H
#define CYCLODS_H

#ifdef __cplusplus
extern "C" {
#endif

u32 exeflashcmd(u32 a, u8 b, bool c, bool d, bool e, bool f);

void FlashEnable();

void waitforflash();
void flasherase(u32 addr);
void writeopen();
void flashwrite(u8 Byte, u32 addr);
void writeclose();

u8 readbyte(u32 addr);
void readar(u8* dest, uint src, uint size);
void writear(u8* src, uint destoffset, uint size);

#ifdef __cplusplus
}
#endif

#endif // CYCLODS_H

