#ifndef MOCK_NDS_CARD_H
#define MOCK_NDS_CARD_H
extern u8 cardCommand[8], auxSpiHigh;
u32* mockRomCtrl(void);
u32 mockCardData(void);
#define REG_CARD_COMMAND cardCommand
#define REG_AUXSPICNTH auxSpiHigh
#define REG_ROMCTRL (*mockRomCtrl())
#define REG_CARD_DATA_RD mockCardData()
#define CARD_SPICNTH_ENABLE 0x80
#define CARD_nRESET (1u << 29)
#define CARD_ACTIVATE (1u << 31)
#define CARD_BLK_SIZE(n) ((u32)(n) << 24)
#define CARD_SEC_CMD (1u << 22)
#define CARD_SEC_EN (1u << 14)
#define CARD_SEC_DAT (1u << 13)
#define CARD_DATA_READY (1u << 23)
#endif
