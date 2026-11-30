/*
 * power.h
 *
 * What powers the pedal, for the small icon at the top right of the bank
 * screen: the USB plug, or the two AAA cells and roughly how full they are.
 */

#ifndef INC_POWER_H_
#define INC_POWER_H_

#include <stdint.h>

#define POWER_USB	(4)	// power_state(): on USB (the cells are not used)
				// 0..3: on the cells, that many bars

void power_init(void);
void power_task(void);		// from the main loop: a reading every few seconds
uint8_t power_state(void);
void power_readings(uint16_t *vusb, uint16_t *vbat);	// the last ones, 10 mV at the pin

#endif /* INC_POWER_H_ */
