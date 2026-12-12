#ifndef MOCK_NDS_H
#define MOCK_NDS_H
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
extern u16 timerControl[4];
u16* mockTimerData(int index);
#define TIMER_CR(n) timerControl[n]
#define TIMER_DATA(n) (*mockTimerData(n))
#define BUS_CLOCK 33513982u
#define TIMER_ENABLE 0x80
#define TIMER_CASCADE 4
#define ClockDivider_1024 3
#endif
