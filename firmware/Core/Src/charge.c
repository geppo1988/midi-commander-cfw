/*
 * charge.c
 *
 * The NiMH charging mode of the stock MeloAudio firmware, ported from its
 * machine code (TSMIDI2.0, AUG-2019; function at 0x08003bb4 of the dump in
 * harvie256's repository, backup/dumped_firmware.bin). Same pins, same
 * thresholds, same order of tests, so it drives the pedal's own charging
 * circuit exactly as the stock firmware did:
 *
 *   PC10  charger enable, open drain, active low (released = off)
 *   PC0   charger status, pulled up: low while the cells take current
 *   PA1   ADC1 ch1, the USB supply through a divider
 *   PC5   ADC1 ch15, the cells
 *   VREFINT (ch17, 1.20 V) makes the readings ratiometric:
 *         v = 120 * adc / adc_vref, in 10 mV at the pin
 *
 * Entered with Bank Up held and Bank Down up at power on, as on the stock
 * pedal. It never returns; switching off leaves it. The rest of the firmware
 * never touches PC10, so outside this mode the charger stays off.
 *
 * One addition to the stock logic: a cap on the charging time (CHG_MAX_S),
 * after which the charger is switched off as when the cells are full.
 */

#include "charge.h"
#include "main.h"
#include "ssd1306.h"

#define PIN_OUT_OD		(0x6U)		// output, open drain, 2 MHz

#define CHG_EN_PORT		GPIOC
#define CHG_EN_PIN		GPIO_PIN_10
#define CHG_ST_PORT		GPIOC
#define CHG_ST_PIN		GPIO_PIN_0
#define ADC_CH_VUSB		(1U)		// PA1
#define ADC_CH_VBAT		(15U)		// PC5
#define ADC_CH_VREF		(17U)		// VREFINT

// Thresholds of the stock firmware, in 10 mV at the pin
#define VUSB_MIN		(305U)		// below: no USB power
#define VBAT_NOCELL		(295U)		// status high and cells this high: none in
// Stock: 2.75 V, which is where two NiMH rest right after a full charge, so a
// pedal left in this mode topped them up again every few minutes
#define VBAT_RESTART	(260U)		// full, and fallen below: charge again
// Not the stock test. The stock firmware calls the cells not rechargeable
// when they read 2.98 V within 20 minutes of charging, read with the charging
// current flowing, which puts the pin some 0.3 V over the cells: half charged
// NiMH cells (IKEA LADDA at 2.6 V) tripped it at once. The cells are judged
// at rest instead, charger off, before charging: two NiMH stay under about
// 2.85 V even full, two fresh alkaline cells read 3.1 V and more.
#define VBAT_ALKALINE	(298U)		// at rest, this or more: not NiMH
#define CHG_MAX_S		(5UL * 3600UL)	// not in the stock firmware: a cap

enum { ST_CHARGE, ST_NO_USB, ST_NO_CELLS, ST_CHARGING, ST_FULL, ST_NOT_NIMH };

static uint16_t vusb, vbat;

bool charge_requested(void)
{
	// Bank Up is SW_5 (PB10), Bank Down SW_E (PA6), both pulled up
	return !(SW_5_GPIO_Port->IDR & SW_5_Pin) && (SW_E_GPIO_Port->IDR & SW_E_Pin);
}

static uint32_t read_ch(uint32_t ch)
{
	uint32_t v = 0;
	adc_sample(ch, &v);
	return v;
}

#define BARS_CHARGING	(1)		// level held up, the next bar blinking, time shown
#define BARS_EMPTY		(2)		// no cells: an empty battery
#define BARS_FULL		(3)		// charged: all eight bars, 100 %
#define BARS_USB		(4)		// no USB: the bottom line shows the USB reading

static uint8_t usb_low;			// readings in a row under VUSB_MIN
static uint8_t topup;			// charging again after FULL: a refusal means still full, not "no cells"

// A full charge from empty: about 3 hours for 800 mAh, as the stock manual
// says. The progress while charging is estimated from it.
#define CHG_FULL_MIN	(180U)

static uint32_t charge_start;	// HAL_GetTick() when charging began
static uint16_t vrest;			// the cells at rest, charger off, just before charging
static uint8_t start_pct;		// their level then

// Both readings, ratiometric to VREFINT, then the screen:
//   top     the state, and the level in % on the right
//   middle  the stock firmware's battery, eight bars
//   bottom  the cells' voltage, and while charging the time it has run, h:mm
// At rest the level is read from the voltage, 2.20 V empty to 2.80 V full.
// While charging the voltage says little (the current lifts 2.63 V at rest to
// 3.01 V within seconds), so the level is the one at rest when charging began
// plus the time it has run against CHG_FULL_MIN, held at 99 % until the
// charger itself says full. An estimate; the bottom line shows the time left.
// Columns 0-1 are not shown on these displays (SSD1306_WIDTH 130), so
// everything stays between x 4 and 125.
// Averaged over 128 samples a millisecond apart (the stock firmware smooths
// them as x += (new - x) / 32 every millisecond): a charger that pulses would
// otherwise read at its peaks, and the level would jump. Waits ms before returning.
static uint8_t rest_pct(uint16_t v)
{
	int p = (int)v - 220;
	return (p <= 0) ? 0 : (p >= 60) ? 100 : (uint8_t)(p * 100 / 60);
}

static void step(const char *what, uint32_t ms, uint8_t mode)
{
	static uint8_t frame;
	uint32_t ref = 1, b = 0, u = 0;
	for(uint8_t i = 0; i < 128; i++){
		ref += read_ch(ADC_CH_VREF);
		b += read_ch(ADC_CH_VBAT);
		u += read_ch(ADC_CH_VUSB);		// averaged too: it dips as the charger draws
		HAL_Delay(1);
	}
	vbat = (uint16_t)(120U * b / ref);
	vusb = (uint16_t)(120U * u / ref);
	usb_low = (vusb < VUSB_MIN) ? (uint8_t)(usb_low + 1U) : 0U;

	uint8_t pct = rest_pct(vbat);
	uint32_t m = (HAL_GetTick() - charge_start) / 60000U;	// minutes charging
	if(mode == BARS_EMPTY) pct = 0;
	if(mode == BARS_FULL) pct = 100;		// the charger said so
	if(mode == BARS_CHARGING){
		uint32_t e = start_pct + m * 100U / CHG_FULL_MIN;
		pct = (uint8_t)((e > 99U) ? 99U : e);
		m = CHG_FULL_MIN * (100U - pct) / 100U;				// minutes left, about
	}
	uint8_t bars = (uint8_t)((pct * 8U + 50U) / 100U);

	ssd1306_Fill(Black);
	ssd1306_SetCursor(4, 1);
	ssd1306_WriteString((char *)what, Font_7x10, White);
	char t[6] = { ' ', ' ', ' ', '%', 0, 0 };
	if(pct >= 100) t[0] = '1';
	if(pct >= 10) t[1] = (char)('0' + pct / 10U % 10U);
	t[2] = (char)('0' + pct % 10U);
	ssd1306_SetCursor(97, 1);
	ssd1306_WriteString(t, Font_7x10, White);

	// Body with a thick border and rounded corners, the cap on the right
	ssd1306_FillRect(16, 13, 88, 40, White);
	ssd1306_FillRect(19, 16, 82, 34, Black);
	ssd1306_FillRect(104, 24, 6, 18, White);
	ssd1306_DrawPixel(16, 13, Black);
	ssd1306_DrawPixel(103, 13, Black);
	ssd1306_DrawPixel(16, 52, Black);
	ssd1306_DrawPixel(103, 52, Black);
	// While charging, the bar being filled blinks
	uint8_t n = bars + ((mode == BARS_CHARGING && bars < 8 && (frame++ & 1)) ? 1 : 0);
	for(uint8_t i = 0; i < n; i++) ssd1306_FillRect(22 + i * 10, 19, 7, 28, White);

	// Bottom line: "2.71V" and, while charging, "~1:23" left
	uint16_t sv = (mode == BARS_USB) ? vusb : vbat;
	char v[13] = { (char)('0' + sv / 100U % 10U), '.', (char)('0' + sv / 10U % 10U),
			(char)('0' + sv % 10U), 'V', 0 };
	if(mode == BARS_CHARGING){
		v[5] = ' '; v[6] = ' '; v[7] = '~';
		v[8] = (char)('0' + m / 60U % 10U); v[9] = ':';
		v[10] = (char)('0' + m % 60U / 10U); v[11] = (char)('0' + m % 10U); v[12] = 0;
	}
	ssd1306_SetCursor(4, 55);
	ssd1306_WriteString(v, Font_6x8, White);
	ssd1306_UpdateScreen();
	HAL_Delay(ms);
}

static bool status_high(void)
{
	return (CHG_ST_PORT->IDR & CHG_ST_PIN) != 0;
}

void charge_mode(void)
{
	// Released before it is an output, so the charger never blips on
	CHG_EN_PORT->BSRR = CHG_EN_PIN | CHG_ST_PIN;	// PC10 released, PC0 pulled up
	gpio_config(CHG_EN_PORT, CHG_EN_PIN, PIN_OUT_OD);
	gpio_config(CHG_ST_PORT, CHG_ST_PIN, PIN_IN_PULL);
	ADC1->CR2 |= ADC_CR2_TSVREFE;			// VREFINT on channel 17

	// The stock firmware's first state: a moment on screen before charging
	step("CHARGE", 3500, 0);

	// Judged at rest, charger off: fresh alkaline cells read 3.1 V and more
	uint8_t state = (vbat >= VBAT_ALKALINE) ? ST_NOT_NIMH
			: (vusb < VUSB_MIN) ? ST_NO_USB : ST_CHARGE;

	for(;;){
		IWDG->KR = 0xAAAA;
		// As the stock firmware: on while starting, charging and waiting for
		// cells (they show by taking current), off otherwise
		if(state == ST_NO_USB || state >= ST_FULL) CHG_EN_PORT->BSRR = CHG_EN_PIN;

		switch(state){
		case ST_CHARGE:
			if(CHG_EN_PORT->ODR & CHG_EN_PIN){	// charger still off: a reading at rest
				vrest = vbat;
				start_pct = rest_pct(vrest);
			}
			CHG_EN_PORT->BRR = CHG_EN_PIN;		// pulled low: charging
			step("START", 500, 0);
			if(usb_low >= 3U) state = ST_NO_USB;
			else if(status_high()){ if(vbat >= VBAT_NOCELL) state = topup ? ST_FULL : ST_NO_CELLS; }
			else {
				state = ST_CHARGING; charge_start = HAL_GetTick(); topup = 0;
			}
			break;

		case ST_NO_USB:
			step("NO USB", 1000, BARS_USB);
			if(vusb >= VUSB_MIN) state = ST_CHARGE;
			break;

		case ST_NO_CELLS:
			step("NO CELLS", 600, BARS_EMPTY);
			if(!status_high()) state = ST_CHARGE;
			break;

		case ST_CHARGING: {
			step("CHARGING", 500, BARS_CHARGING);
			uint32_t secs = (HAL_GetTick() - charge_start) / 1000U;
			if(usb_low >= 3U) state = ST_NO_USB;		// three readings in a row, about 2 s
			else if(status_high() || secs >= CHG_MAX_S) state = ST_FULL;
			break;
		}

		case ST_FULL:
			step("FULL", 1000, BARS_FULL);
			if(vbat < VBAT_RESTART){ state = ST_CHARGE; topup = 1; }
			break;

		default:	// ST_NOT_NIMH: stays until switched off
			step("NOT NIMH!", 1000, 0);
			break;
		}
	}
}
