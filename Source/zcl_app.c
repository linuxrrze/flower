
#include "AF.h"
#include "OSAL.h"
#include "OSAL_Clock.h"
#include "OSAL_PwrMgr.h"
#include "ZComDef.h"
#include "ZDApp.h"
#include "ZDNwkMgr.h"
#include "ZDObject.h"
#if !APP_ILLUMINANCE_RAW_ADC
#include "math.h"
#endif

#include "nwk_util.h"
#include "zcl.h"
#include "zcl_app.h"
#include "zcl_diagnostic.h"
#include "zcl_general.h"
#include "zcl_lighting.h"
#include "zcl_ms.h"

#include "bdb.h"
#include "bdb_interface.h"
#include "gp_interface.h"

#include "Debug.h"

#include "OnBoard.h"

/* HAL */
#include "bme280.h"
#include "ds18b20.h"
#include "hal_adc.h"
#include "hal_drivers.h"
#include "hal_i2c.h"
#include "hal_key.h"
#include "hal_led.h"

#include "battery.h"
#include "commissioning.h"
#include "factory_reset.h"
#include "utils.h"
#include "version.h"

/*********************************************************************
 * MACROS
 */
#define HAL_KEY_CODE_RELEASE_KEY HAL_KEY_CODE_NOKEY

// use led4 as output pin, osal will shitch it low when go to PM
#define POWER_ON_SENSORS()                                                                                                                 \
    do {                                                                                                                                   \
        HAL_TURN_ON_LED4();                                                                                                                \
        st(T3CTL |= BV(4););                                                                                                               \
        IO_PUD_PORT(OCM_CLK_PORT, IO_PUP);                                                                                                 \
        IO_PUD_PORT(OCM_DATA_PORT, IO_PUP);                                                                                                \
        IO_PUD_PORT(DS18B20_PORT, IO_PUP);                                                                                                 \
    } while (0)
#define POWER_OFF_SENSORS()                                                                                                                \
    do {                                                                                                                                   \
        HAL_TURN_OFF_LED4();                                                                                                               \
        st(T3CTL &= ~BV(4); T3CTL |= BV(2););                                                                                              \
        IO_PUD_PORT(OCM_CLK_PORT, IO_PDN);                                                                                                 \
        IO_PUD_PORT(OCM_DATA_PORT, IO_PDN);                                                                                                \
        IO_PUD_PORT(DS18B20_PORT, IO_PDN);                                                                                                 \
    } while (0)

/*********************************************************************
 * CONSTANTS
 */

/*********************************************************************
 * TYPEDEFS
 */

/*********************************************************************
 * GLOBAL VARIABLES
 */

byte zclApp_TaskID;

/*********************************************************************
 * GLOBAL FUNCTIONS
 */

/*********************************************************************
 * LOCAL VARIABLES
 */

static uint8 currentSensorsReadingPhase = 0;
static uint16 zclApp_ReportIntervalMinutes = APP_REPORT_INTERVAL_DEFAULT;

afAddrType_t inderect_DstAddr = {.addrMode = (afAddrMode_t)AddrNotPresent, .endPoint = 0, .addr.shortAddr = 0};
// Upper bound for the BME280 measurement wait (forced mode, current oversampling needs ~46ms)
#define BME280_MAX_MEAS_DELAY_US ((uint32)100000)

static BME280_INTF_RET_TYPE zclApp_BME280_I2CRead(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr);
static BME280_INTF_RET_TYPE zclApp_BME280_I2CWrite(uint8_t reg_addr, const uint8_t *reg_data, uint32_t len, void *intf_ptr);
static void zclApp_BME280_DelayUs(uint32_t period, void *intf_ptr);

static uint8 bme_i2c_addr = BME280_I2C_ADDR_PRIM;
struct bme280_data bme_results;
struct bme280_dev bme_dev = {.intf = BME280_I2C_INTF,
                             .intf_ptr = &bme_i2c_addr,
                             .read = zclApp_BME280_I2CRead,
                             .write = zclApp_BME280_I2CWrite,
                             .delay_us = zclApp_BME280_DelayUs};
/*********************************************************************
 * LOCAL FUNCTIONS
 */
static void zclApp_HandleKeys(byte shift, byte keys);
static void zclApp_Report(void);

static void zclApp_ReadSensors(void);
static void zclApp_InitBME280(struct bme280_dev *dev);
static void zclApp_ReadBME280(struct bme280_dev *dev);
static void zclApp_ReadDS18B20(void);
static void zclApp_ReadLumosity(void);
static void zclApp_ReadSoilHumidity(void);
static void zclApp_InitPWM(void);
static void zclApp_ProcessIdentifyTimeChange(uint8 endpoint);
static ZStatus_t zclApp_ReadWriteAttrCB(uint16 clusterId, uint16 attrId, uint8 oper, uint8 *pValue, uint16 *pLen);
static void zclApp_BasicResetCB(void);
static void zclApp_RestoreConfig(void);
static void zclApp_SaveConfig(void);
static void zclApp_StartReportTimer(void);
#if !APP_ILLUMINANCE_RAW_ADC
static uint16 zclApp_IlluminanceToZcl(uint16 rawAdc, uint16 supplyMillivolts);
#endif

/*********************************************************************
 * ZCL General Profile Callback table
 */
static zclGeneral_AppCallbacks_t zclApp_CmdCallbacks = {
    zclApp_BasicResetCB, // Basic Cluster Reset command
    NULL, // Identify Trigger Effect command
    NULL, // On/Off cluster commands
    NULL, // On/Off cluster enhanced command Off with Effect
    NULL, // On/Off cluster enhanced command On with Recall Global Scene
    NULL, // On/Off cluster enhanced command On with Timed Off
    NULL, // RSSI Location command
    NULL  // RSSI Location Response command
};

void zclApp_Init(byte task_id) {
    IO_IMODE_PORT_PIN(SOIL_MOISTURE_PORT, SOIL_MOISTURE_PIN, IO_TRI); // tri state p0.4 (soil humidity pin)
    IO_IMODE_PORT_PIN(LUMOISITY_PORT, LUMOISITY_PIN, IO_TRI);         // tri state p0.7 (lumosity pin)
    IO_PUD_PORT(OCM_CLK_PORT, IO_PUP);
    IO_PUD_PORT(OCM_DATA_PORT, IO_PUP);
    IO_PUD_PORT(DS18B20_PORT, IO_PUP);
    POWER_OFF_SENSORS();

    HalI2CInit();
    zclApp_InitPWM();
    // The trust center link key exchange (Zigbee 3.0) is configured in zstack-lib/commissioning.c,
    // see APP_TCLK_EXCHANGE in preinclude.h

    zclApp_TaskID = task_id;

    zclGeneral_RegisterCmdCallbacks(1, &zclApp_CmdCallbacks);
    zcl_registerAttrList(zclApp_FirstEP.EndPoint, zclApp_AttrsFirstEPCount, zclApp_AttrsFirstEP);
    bdb_RegisterSimpleDescriptor(&zclApp_FirstEP);

    zcl_registerAttrList(zclApp_SecondEP.EndPoint, zclApp_AttrsSecondEPCount, zclApp_AttrsSecondEP);
    bdb_RegisterSimpleDescriptor(&zclApp_SecondEP);

    zcl_registerForMsg(zclApp_TaskID);
    // attributes without data pointer (the reporting interval) are read and written through this callback
    zcl_registerReadWriteCB(zclApp_FirstEP.EndPoint, zclApp_ReadWriteAttrCB, NULL);
    // the stack counts IdentifyTime down and calls back on every change
    bdb_RegisterIdentifyTimeChangeCB(zclApp_ProcessIdentifyTimeChange);

    // Register for all key events - This app will handle all key events
    RegisterForKeys(zclApp_TaskID);
    LREP("Started build %s \r\n", zclApp_DateCodeNT);

    zclApp_RestoreConfig();
    zclApp_StartReportTimer();
}

uint16 zclApp_event_loop(uint8 task_id, uint16 events) {
    afIncomingMSGPacket_t *MSGpkt;

    (void)task_id; // Intentionally unreferenced parameter
    if (events & SYS_EVENT_MSG) {
        while ((MSGpkt = (afIncomingMSGPacket_t *)osal_msg_receive(zclApp_TaskID))) {
            switch (MSGpkt->hdr.event) {
            case KEY_CHANGE:
                zclApp_HandleKeys(((keyChange_t *)MSGpkt)->state, ((keyChange_t *)MSGpkt)->keys);
                break;
            case ZCL_INCOMING_MSG:
                if (((zclIncomingMsg_t *)MSGpkt)->attrCmd) {
                    osal_mem_free(((zclIncomingMsg_t *)MSGpkt)->attrCmd);
                }
                break;

            default:
                break;
            }
            // Release the memory
            osal_msg_deallocate((uint8 *)MSGpkt);
        }
        // return unprocessed events
        return (events ^ SYS_EVENT_MSG);
    }

    if (events & APP_REPORT_EVT) {
        LREPMaster("APP_REPORT_EVT\r\n");
        zclApp_Report();
        return (events ^ APP_REPORT_EVT);
    }

    if (events & APP_SAVE_CONFIG_EVT) {
        LREPMaster("APP_SAVE_CONFIG_EVT\r\n");
        zclApp_SaveConfig();
        return (events ^ APP_SAVE_CONFIG_EVT);
    }

    if (events & APP_READ_SENSORS_EVT) {
        LREPMaster("APP_READ_SENSORS_EVT\r\n");
        zclApp_ReadSensors();
        return (events ^ APP_READ_SENSORS_EVT);
    }

    // Discard unknown events
    return 0;
}

static uint8 zclApp_IsValidReportInterval(uint16 minutes) {
    return minutes >= APP_REPORT_INTERVAL_MIN && minutes <= APP_REPORT_INTERVAL_MAX;
}

static void zclApp_StartReportTimer(void) {
    LREP("Report interval %d min\r\n", zclApp_ReportIntervalMinutes);
    osal_start_reload_timer(zclApp_TaskID, APP_REPORT_EVT, (uint32)zclApp_ReportIntervalMinutes * 60000UL);
}

static void zclApp_RestoreConfig(void) {
    uint16 minutes = APP_REPORT_INTERVAL_DEFAULT;
    // creates the item with the default value on first boot
    if (osal_nv_item_init(NV_APP_REPORT_INTERVAL, sizeof(minutes), &minutes) == SUCCESS) {
        osal_nv_read(NV_APP_REPORT_INTERVAL, 0, sizeof(minutes), &minutes);
    }
    zclApp_ReportIntervalMinutes = zclApp_IsValidReportInterval(minutes) ? minutes : APP_REPORT_INTERVAL_DEFAULT;
}

static void zclApp_SaveConfig(void) {
    osal_nv_write(NV_APP_REPORT_INTERVAL, 0, sizeof(zclApp_ReportIntervalMinutes), &zclApp_ReportIntervalMinutes);
    zclApp_StartReportTimer();
}

// Basic cluster "Reset to Factory Defaults" command
static void zclApp_BasicResetCB(void) {
    LREPMaster("BasicResetCB\r\n");
    zclApp_ReportIntervalMinutes = APP_REPORT_INTERVAL_DEFAULT;
    zclApp_SaveConfig();
}

/*
 * Storage of attributes registered with a NULL data pointer. Only the
 * reporting interval uses this; writes outside the allowed range are
 * answered with INVALID_VALUE. The value is saved and the timer restarted
 * shortly after the write, outside the ZCL message processing.
 */
static ZStatus_t zclApp_ReadWriteAttrCB(uint16 clusterId, uint16 attrId, uint8 oper, uint8 *pValue, uint16 *pLen) {
    uint16 minutes;
    if (clusterId != SOIL_HUMIDITY || attrId != ATTRID_APP_REPORT_INTERVAL) {
        return ZCL_STATUS_UNSUPPORTED_ATTRIBUTE;
    }
    switch (oper) {
    case ZCL_OPER_LEN:
        *pLen = sizeof(uint16);
        return ZSuccess;
    case ZCL_OPER_READ:
        pValue[0] = LO_UINT16(zclApp_ReportIntervalMinutes);
        pValue[1] = HI_UINT16(zclApp_ReportIntervalMinutes);
        if (pLen != NULL) {
            *pLen = sizeof(uint16);
        }
        return ZSuccess;
    case ZCL_OPER_WRITE:
        minutes = BUILD_UINT16(pValue[0], pValue[1]);
        if (!zclApp_IsValidReportInterval(minutes)) {
            return ZCL_STATUS_INVALID_VALUE;
        }
        zclApp_ReportIntervalMinutes = minutes;
        osal_start_timerEx(zclApp_TaskID, APP_SAVE_CONFIG_EVT, APP_SAVE_CONFIG_DELAY);
        return ZSuccess;
    default:
        return ZFailure;
    }
}

static void zclApp_ProcessIdentifyTimeChange(uint8 endpoint) {
    uint16 identifyTime = (endpoint == zclApp_SecondEP.EndPoint) ? zclApp_IdentifyTimeSecondEP : zclApp_IdentifyTimeFirstEP;
    LREP("Identify endpoint=%d time=%d\r\n", endpoint, identifyTime);
    if (identifyTime > 0) {
        HalLedBlink(HAL_LED_1, 0, 50, 500); // 0 blinks = until stopped
    } else {
        HalLedSet(HAL_LED_1, HAL_LED_MODE_OFF);
    }
}

static void zclApp_HandleKeys(byte portAndAction, byte keyCode) {
    LREP("zclApp_HandleKeys portAndAction=0x%X keyCode=0x%X\r\n", portAndAction, keyCode);
    zclFactoryResetter_HandleKeys(portAndAction, keyCode);
    zclCommissioning_HandleKeys(portAndAction, keyCode);
    if (portAndAction & HAL_KEY_PRESS) {
        LREPMaster("Key press\r\n");
        osal_start_timerEx(zclApp_TaskID, APP_REPORT_EVT, 200);
    }
}
/*
 * Square wave for the capacitive soil sensor: Timer 3 channel 1 on P1_4,
 * toggled on compare, counting up/down between 0 and T3CC0.
 */
static void zclApp_InitPWM(void) {
    PERCFG &= ~(0x20); // Timer 3 I/O location: alternative 1 (ch0 = P1_3, ch1 = P1_4)
    P2SEL |= 0x20;     // PRI2P1: Timer 3 has priority over USART1 on port 1
    P2DIR |= 0xC0;     // PRIP0 = 11: port 0 peripheral priority Timer 1 ch2-3 (unchanged from original firmware)
    P1SEL |= BV(4);    // P1_4: peripheral function (Timer 3 channel 1)
    P1DIR |= BV(4);    // P1_4: output

    T3CTL &= ~BV(4); // Stop timer 3 (if it was running)
    T3CTL |= BV(2);  // Clear timer 3
    T3CTL &= ~0x08;  // Disable Timer 3 overflow interrupts
    T3CTL |= 0x03;   // Timer 3 mode = 3 - Up/Down

    T3CCTL1 &= ~0x40; // Disable channel 1 interrupts
    T3CCTL1 |= BV(2); // Ch1 mode = compare
    T3CCTL1 |= BV(4); // Ch1 output compare mode = toggle on compare

    T3CTL &= ~(BV(7) | BV(6) | BV(5)); // Prescaler divider = 1 (tick frequency 32MHz)
    T3CC0 = 4;                         // Up/down period: counts 0..4..0
}

static void zclApp_ReadSensors(void) {
    LREP("currentSensorsReadingPhase %d\r\n", currentSensorsReadingPhase);
    /**
     * FYI: split reading sensors into phases, so single call wouldn't block processor
     * for extensive ammount of time
     *
     * Sensors are powered from the LED4 pin, which HAL turns off when the device
     * enters power mode 2. APP_SENSORS_PHASE_DELAY must therefore stay below the
     * minimum sleep time of hal_sleep.c (MIN_SLEEP_TIME, 14ms), otherwise the
     * sensors lose power between phases.
     * */
    HalLedSet(HAL_LED_1, HAL_LED_MODE_BLINK);
    switch (currentSensorsReadingPhase++) {
    case 0:
        POWER_ON_SENSORS();
        // give the sensor supply and the soil/light RC networks a phase to settle
        break;

    case 1:
        zclBattery_Report();
        zclApp_ReadLumosity();
        zclApp_ReadSoilHumidity();
        break;
    case 2:
        zclApp_InitBME280(&bme_dev);
        break;

    case 3:
        zclApp_ReadDS18B20();
        break;
    default:
        POWER_OFF_SENSORS();
        currentSensorsReadingPhase = 0;
        break;
    }
    if (currentSensorsReadingPhase != 0) {
        osal_start_timerEx(zclApp_TaskID, APP_READ_SENSORS_EVT, APP_SENSORS_PHASE_DELAY);
    }
}

static void zclApp_ReadSoilHumidity(void) {
    zclApp_SoilHumiditySensor_MeasuredValueRawAdc = adcReadSampled(SOIL_MOISTURE_PIN, HAL_ADC_RESOLUTION_14, HAL_ADC_REF_AVDD, 5);
    // FYI: https://docs.google.com/spreadsheets/d/1qrFdMTo0ZrqtlGUoafeB3hplhU3GzDnVWuUK4M9OgNo/edit?usp=sharing
    uint16 soilHumidityMinRangeAir = (uint16)AIR_COMPENSATION_FORMULA(zclBattery_RawAdc);
    uint16 soilHumidityMaxRangeWater = (uint16)WATER_COMPENSATION_FORMULA(zclBattery_RawAdc);
    LREP("soilHumidityMinRangeAir=%d soilHumidityMaxRangeWater=%d\r\n", soilHumidityMinRangeAir, soilHumidityMaxRangeWater);
    zclApp_SoilHumiditySensor_MeasuredValue =
        (uint16)mapRange(soilHumidityMinRangeAir, soilHumidityMaxRangeWater, 0.0, 10000.0, zclApp_SoilHumiditySensor_MeasuredValueRawAdc);
    LREP("ReadSoilHumidity raw=%d mapped=%d\r\n", zclApp_SoilHumiditySensor_MeasuredValueRawAdc, zclApp_SoilHumiditySensor_MeasuredValue);

    bdb_RepChangedAttrValue(zclApp_FirstEP.EndPoint, SOIL_HUMIDITY, ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE);
}

static void zclApp_ReadDS18B20(void) {
    int16 temp = readTemperature();
    if (temp != DS18B20_INVALID_TEMPERATURE) {
        zclApp_DS18B20_MeasuredValue = temp;
        LREP("ReadDS18B20 t=%d\r\n", zclApp_DS18B20_MeasuredValue);
        bdb_RepChangedAttrValue(zclApp_SecondEP.EndPoint, TEMP, ATTRID_MS_TEMPERATURE_MEASURED_VALUE);
    } else {
        LREPMaster("ReadDS18B20 error\r\n");
    }
}

#if !APP_ILLUMINANCE_RAW_ADC
// Positive full scale of a 14-bit single-ended reading from HalAdcRead
#define ADC_14BIT_FULL_SCALE 8191.0

/*
 * ZCL illuminance encoding: MeasuredValue = 10000 * log10(lux) + 1,
 * 0 = too low to be measured, 0xFFFF = invalid (so at most 0xFFFE).
 * Lux are estimated from the voltage across the phototransistor load resistor,
 * see ILLUMINANCE_LUX_PER_MV in preinclude.h. The ADC reference is AVDD, so the
 * reading is relative to the supply voltage.
 */
static uint16 zclApp_IlluminanceToZcl(uint16 rawAdc, uint16 supplyMillivolts) {
    double ratio = (double)rawAdc / ADC_14BIT_FULL_SCALE;
    double lux, value;
    if (ratio > 1.0) {
        ratio = 1.0;
    }
#if ILLUMINANCE_ADC_INVERTED
    ratio = 1.0 - ratio;
#endif
    lux = ratio * (double)supplyMillivolts * ILLUMINANCE_LUX_PER_MV;
    if (lux < 1.0) {
        return 0;
    }
    value = 10000.0 * log10(lux) + 1.0;
    if (value > 65534.0) {
        value = 65534.0;
    }
    return (uint16)(value + 0.5);
}
#endif

static void zclApp_ReadLumosity(void) {
    zclApp_IlluminanceSensor_MeasuredValueRawAdc = adcReadSampled(LUMOISITY_PIN, HAL_ADC_RESOLUTION_14, HAL_ADC_REF_AVDD, 5);
#if APP_ILLUMINANCE_RAW_ADC
    // legacy: raw ADC reading instead of the ZCL encoding
    zclApp_IlluminanceSensor_MeasuredValue = zclApp_IlluminanceSensor_MeasuredValueRawAdc;
#else
    // zclBattery_Voltage (0.1 V) is the supply voltage, measured just before in the same phase
    zclApp_IlluminanceSensor_MeasuredValue =
        zclApp_IlluminanceToZcl(zclApp_IlluminanceSensor_MeasuredValueRawAdc, (uint16)zclBattery_Voltage * 100);
#endif
    bdb_RepChangedAttrValue(zclApp_FirstEP.EndPoint, ILLUMINANCE, ATTRID_MS_ILLUMINANCE_MEASURED_VALUE);
    LREP("IlluminanceSensor_MeasuredValue value=%d\r\n", zclApp_IlluminanceSensor_MeasuredValue);
}

static void _delay_us(uint16 microSecs) {
    while (microSecs--) {
        asm("NOP");
        asm("NOP");
        asm("NOP");
        asm("NOP");
        asm("NOP");
        asm("NOP");
        asm("NOP");
        asm("NOP");
    }
}

static void zclApp_BME280_DelayUs(uint32_t period, void *intf_ptr) {
    (void)intf_ptr;
    while (period > 0xFFFF) {
        _delay_us(0xFFFF);
        period -= 0xFFFF;
    }
    _delay_us((uint16)period);
}

static BME280_INTF_RET_TYPE zclApp_BME280_I2CRead(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr) {
    return I2C_ReadMultByte(*(uint8 *)intf_ptr, reg_addr, reg_data, (uint16)len);
}

static BME280_INTF_RET_TYPE zclApp_BME280_I2CWrite(uint8_t reg_addr, const uint8_t *reg_data, uint32_t len, void *intf_ptr) {
    return I2C_WriteMultByte(*(uint8 *)intf_ptr, reg_addr, (uint8 *)reg_data, (uint16)len);
}

/*
 * The sensor is power-cycled for every reading, so it is used in forced mode:
 * one measurement, then it goes back to sleep by itself. The IIR filter would
 * only see a single sample after power-up, so it is off.
 */
static void zclApp_InitBME280(struct bme280_dev *dev) {
    struct bme280_settings settings;
    uint32_t req_delay = 0;
    int8_t rslt = bme280_init(dev);
    if (rslt == BME280_OK) {
        rslt = bme280_get_sensor_settings(&settings, dev);
    }
    if (rslt == BME280_OK) {
        settings.osr_h = BME280_OVERSAMPLING_1X;
        settings.osr_p = BME280_OVERSAMPLING_16X;
        settings.osr_t = BME280_OVERSAMPLING_2X;
        settings.filter = BME280_FILTER_COEFF_OFF;
        rslt = bme280_set_sensor_settings(BME280_SEL_OSR_PRESS | BME280_SEL_OSR_TEMP | BME280_SEL_OSR_HUM | BME280_SEL_FILTER,
                                          &settings, dev);
    }
    if (rslt == BME280_OK) {
        rslt = bme280_set_sensor_mode(BME280_POWERMODE_FORCED, dev);
    }
    if (rslt == BME280_OK) {
        rslt = bme280_cal_meas_delay(&req_delay, &settings);
    }
    if (rslt == BME280_OK) {
        if (req_delay > BME280_MAX_MEAS_DELAY_US) {
            req_delay = BME280_MAX_MEAS_DELAY_US;
        }
        dev->delay_us(req_delay, dev->intf_ptr);
        zclApp_ReadBME280(dev);
    } else {
        LREP("ReadBME280 init error %d\r\n", rslt);
    }
}
static void zclApp_ReadBME280(struct bme280_dev *dev) {
    int8_t rslt = bme280_get_sensor_data(BME280_ALL, &bme_results, dev);
    if (rslt == BME280_OK) {
        zclApp_Temperature_Sensor_MeasuredValue = (int16)bme_results.temperature;
        // ScaledValue = 10^Scale * Pa, Scale is fixed at -1
        zclApp_PressureSensor_ScaledValue = (int16)(bme_results.pressure / 10);
        zclApp_PressureSensor_MeasuredValue = bme_results.pressure / 100;
        LREP("ReadBME280 t=%ld, p=%ld h=%ld\r\n", bme_results.temperature, bme_results.pressure, bme_results.humidity);
        zclApp_HumiditySensor_MeasuredValue = (uint16)(bme_results.humidity * 100 / 1024);
        bdb_RepChangedAttrValue(zclApp_FirstEP.EndPoint, TEMP, ATTRID_MS_TEMPERATURE_MEASURED_VALUE);
        bdb_RepChangedAttrValue(zclApp_FirstEP.EndPoint, PRESSURE, ATTRID_MS_PRESSURE_MEASUREMENT_MEASURED_VALUE);
        bdb_RepChangedAttrValue(zclApp_FirstEP.EndPoint, HUMIDITY, ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE);
    } else {
        LREP("ReadBME280 read error %d\r\n", rslt);
    }
}
static void zclApp_Report(void) { osal_start_timerEx(zclApp_TaskID, APP_READ_SENSORS_EVT, APP_SENSORS_PHASE_DELAY); }

/****************************************************************************
****************************************************************************/
