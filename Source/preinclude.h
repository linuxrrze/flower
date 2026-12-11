#define TC_LINKKEY_JOIN
#define NV_INIT
#define NV_RESTORE


/*
 * Zigbee 3.0 options
 *
 * APP_TCLK_EXCHANGE: request a unique trust center link key after joining, as
 * Zigbee 3.0 requires. Works with current coordinators (Z-Stack 3.x on CC2652/CC1352,
 * EmberZNet). Set to FALSE for coordinators that do not answer the request (e.g.
 * CC2531 with Z-Stack Home 1.2 firmware): the device would otherwise leave the
 * network again after joining.
 */
#ifndef APP_TCLK_EXCHANGE
#define APP_TCLK_EXCHANGE TRUE
#endif
#if !APP_TCLK_EXCHANGE
#define TP2_LEGACY_ZC
#endif

/*
 * APP_LEGACY_CUSTOM_ATTRIBUTES: also expose the raw ADC values as attributes 0x0200/0x0201
 * in the power configuration and soil moisture clusters. They have no manufacturer code,
 * which Zigbee 3.0 requires for non-standard attributes; current Zigbee2MQTT does not use them.
 */
#ifndef APP_LEGACY_CUSTOM_ATTRIBUTES
#define APP_LEGACY_CUSTOM_ATTRIBUTES FALSE
#endif

/*
 * Illuminance: MeasuredValue uses the ZCL encoding 10000 * log10(lux) + 1, which
 * Zigbee2MQTT (m.illuminance) and ZHA decode. Set APP_ILLUMINANCE_RAW_ADC to TRUE to
 * send the raw ADC reading instead, like firmware 2.1.0 and older did.
 *
 * Lux are estimated from the voltage across the phototransistor load resistor (R3*):
 *   lux = U_R3[mV] * ILLUMINANCE_LUX_PER_MV
 * ILLUMINANCE_LUX_PER_MV = 1 / (R3[kOhm] * S[uA/lux]). The default assumes R3 = 10 kOhm
 * and a typical ambient light phototransistor with S = 0.5 uA/lux (0.2 lux/mV). The
 * sensitivity of the phototransistor on your board may differ: calibrate with a lux
 * meter, ILLUMINANCE_LUX_PER_MV = lux_meter / reported_lux * 0.2.
 * Set ILLUMINANCE_ADC_INVERTED to TRUE if the ADC value falls when the light increases
 * (phototransistor on the low side of the divider).
 */
#ifndef APP_ILLUMINANCE_RAW_ADC
#define APP_ILLUMINANCE_RAW_ADC FALSE
#endif
#ifndef ILLUMINANCE_LUX_PER_MV
#define ILLUMINANCE_LUX_PER_MV 0.2
#endif
#ifndef ILLUMINANCE_ADC_INVERTED
#define ILLUMINANCE_ADC_INVERTED FALSE
#endif

//patch sdk
// #define ZDSECMGR_TC_ATTEMPT_DEFAULT_KEY TRUE

#define NWK_AUTO_POLL
#define MULTICAST_ENABLED FALSE

#define ZCL_READ
#define ZCL_WRITE // IdentifyTime is writable
#define ZCL_BASIC
#define ZCL_IDENTIFY
#define ZCL_REPORTING_DEVICE

#define ZSTACK_DEVICE_BUILD (DEVICE_BUILD_ENDDEVICE)

#define DISABLE_GREENPOWER_BASIC_PROXY
#define BDB_FINDING_BINDING_CAPABILITY_ENABLED 1
#define BDB_REPORTING TRUE


#define ISR_KEYINTERRUPT
#define HAL_BUZZER FALSE

#define HAL_LED TRUE
#define HAL_I2C TRUE
#define BLINK_LEDS TRUE


//one of this boards
// #define HAL_BOARD_FLOWER
// #define HAL_BOARD_CHDTECH_DEV

#if !defined(HAL_BOARD_FLOWER) && !defined(HAL_BOARD_CHDTECH_DEV)
#error "Board type must be defined"
#endif

#define BDB_MAX_CLUSTERENDPOINTS_REPORTING 10

// Battery percentage curve. The default (zstack-lib) is the CR2032 discharge curve.
// For 2xAAA alkaline cells use the linear 2.0V..3.3V mapping instead:
// #define ZCL_BATTERY_REPORT_REPORT_CONVERTER(millivolts) getBatteryRemainingPercentageZCL(millivolts)

#define BME280_32BIT_ENABLE
//TODO: refactor ds18b20 driver
#define DS18B20_PORT 1
#define DS18B20_PIN 3

#define TSENS_SBIT P1_3
#define TSENS_BV BV(3)
#define TSENS_DIR P1DIR

#define SOIL_MOISTURE_PORT 0
#define SOIL_MOISTURE_PIN 4

#define LUMOISITY_PORT 0
#define LUMOISITY_PIN 7


#if defined(HAL_BOARD_FLOWER)
#define POWER_SAVING
// #define DO_DEBUG_UART
#elif defined(HAL_BOARD_CHDTECH_DEV)
#define DO_DEBUG_UART
// #define DO_DEBUG_MT

#endif


//i2c bme280
#define OCM_CLK_PORT 0
#define OCM_DATA_PORT 0
#define OCM_CLK_PIN 5
#define OCM_DATA_PIN 6


#ifdef DO_DEBUG_UART
#define HAL_UART TRUE
#define HAL_UART_DMA 1
#define INT_HEAP_LEN (2685 - 0x4B - 0xBB)
#endif

#ifdef DO_DEBUG_MT
#define HAL_UART TRUE
#define HAL_UART_DMA 1
#define HAL_UART_ISR 2
#define INT_HEAP_LEN (2688-0xC4-0x15-0x44-0x20-0x1E)

#define MT_TASK

#define MT_UTIL_FUNC
#define MT_UART_DEFAULT_BAUDRATE HAL_UART_BR_115200
#define MT_UART_DEFAULT_OVERFLOW FALSE

#define ZTOOL_P1

#define MT_APP_FUNC
#define MT_APP_CNF_FUNC
#define MT_SYS_FUNC
#define MT_ZDO_FUNC
#define MT_ZDO_MGMT
#define MT_DEBUG_FUNC

#endif



#if defined(HAL_BOARD_FLOWER)
#define HAL_KEY_P2_INPUT_PINS BV(0)
#elif defined(HAL_BOARD_CHDTECH_DEV)
#define HAL_KEY_P0_INPUT_PINS BV(1)
#define HAL_KEY_P2_INPUT_PINS BV(0)
#endif

#include "hal_board_cfg.h"

#include "stdint.h"
#include "stddef.h"
