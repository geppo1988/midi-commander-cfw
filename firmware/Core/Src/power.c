/*
 * power.c
 *
 * What powers the pedal, read every few seconds, for the icon at the top right
 * of the bank screen (display.c, mark_put): the USB plug, or the AAA cells with
 * three bars to two, one or none.
 *
 * The same readings as the charging mode (charge.c): PA1 (ADC1 ch1) the USB
 * supply through a divider, PC5 (ch15) the cells, VREFINT (ch17, 1.20 V) to make
 * them ratiometric, v = 120 * adc / adc_vref in 10 mV at the pin. On USB the
 * pedal takes nothing from the cells (the stock manual), and nothing charges
 * them outside the charging mode: the icon then says only that it is on USB.
 *
 * The bars are for two NiMH cells under the pedal's own load, which reads them
 * about 0.3 V under their rest voltage (MP-100: 2.74 V at rest, 2.44 V running
 * on them, just charged): three bars from 2.38 V, two from 2.25 V, one from
 * 2.12 V. A bar is gained or lost only 30 mV past its threshold, so the icon
 * does not flicker on one; USB on or off shows at the next reading (the USB
 * pin reads 3.29 V with the cable, 2.42 V without: the 3.05 V threshold is
 * well clear of both).
 */

#include "power.h"
#include "main.h"
#include "display.h"

#define POWER_EVERY_MS	(3000U)
#define POWER_SAMPLES	(16U)
#define VUSB_MIN	(305U)		// as charge.c: under it, no USB power
#define VBAT_3		(238U)		// three bars from 2.38 V, under load
#define VBAT_2		(225U)
#define VBAT_1		(212U)
#define VBAT_HYST	(3U)		// 30 mV past a threshold to move

static uint8_t state = 0xFF;		// none until the first reading
static uint32_t next_at = 0;
static uint16_t last_vusb, last_vbat;

void power_readings(uint16_t *vusb, uint16_t *vbat)
{
	*vusb = last_vusb;
	*vbat = last_vbat;
}

void power_init(void)
{
	gpio_config(GPIOA, GPIO_PIN_1, PIN_ANALOG);
	gpio_config(GPIOC, GPIO_PIN_5, PIN_ANALOG);
	ADC1->CR2 |= ADC_CR2_TSVREFE;		// VREFINT on channel 17
}

uint8_t power_state(void)
{
	return state == 0xFF ? POWER_USB : state;
}

static uint32_t sum_of(uint32_t ch)
{
	uint32_t sum = 0, v;
	for(uint8_t i = 0; i < POWER_SAMPLES; i++){
		v = 0;
		adc_sample(ch, &v);
		sum += v;
	}
	return sum;
}

void power_task(void)
{
	uint32_t now = HAL_GetTick();
	if((int32_t)(now - next_at) < 0) return;
	next_at = now + POWER_EVERY_MS;

	uint32_t ref = sum_of(17U) | 1U;
	uint32_t vusb = 120U * sum_of(1U) / ref;
	uint32_t vbat = 120U * sum_of(15U) / ref;
	adc_stop();				// off between readings, as expression.c leaves it
	last_vusb = (uint16_t)vusb;
	last_vbat = (uint16_t)vbat;
#ifdef POWER_DEBUG
	display_request_refresh();
#endif

	uint8_t s;
	if(vusb >= VUSB_MIN){
		s = POWER_USB;
	} else {
		static const uint16_t at[3] = { VBAT_1, VBAT_2, VBAT_3 };
		s = (vbat >= VBAT_3) ? 3 : (vbat >= VBAT_2) ? 2 : (vbat >= VBAT_1) ? 1 : 0;
		if(state <= 3){
			// Within 30 mV of the threshold between them: the bars stay as they are
			if(s > state && vbat < at[s - 1] + VBAT_HYST) s = state;
			if(s < state && vbat + VBAT_HYST >= at[state - 1]) s = state;
		}
	}
	if(s != state){
		state = s;
		display_request_refresh();
	}
}
