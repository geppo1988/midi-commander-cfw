/*
 * charge.h
 *
 * NiMH charging mode, as the stock MeloAudio firmware has it: hold Bank Up
 * (not Bank Down) while switching on, with two AAA NiMH cells in and USB
 * power connected.
 */

#ifndef INC_CHARGE_H_
#define INC_CHARGE_H_

#include <stdbool.h>

// Bank Up held and Bank Down up, read once at power on
bool charge_requested(void);

// The charging mode. It never returns: switch the pedal off to leave it.
void charge_mode(void);

#endif /* INC_CHARGE_H_ */
