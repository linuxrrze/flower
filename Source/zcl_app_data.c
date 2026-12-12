#include "AF.h"
#include "OSAL.h"
#include "ZComDef.h"
#include "ZDConfig.h"

#include "zcl.h"
#include "zcl_general.h"
#include "zcl_ms.h"
#include "zcl_ha.h"

#include "zcl_app.h"

#include "battery.h"
#include "version.h"
/*********************************************************************
 * CONSTANTS
 */

#define APP_DEVICE_VERSION 2
#define APP_FLAGS 0

#define APP_HWVERSION 1
// ZCL revision 7 (Zigbee 3.0)
#define APP_ZCLVERSION 3

/*
 * ClusterRevision of each cluster (attribute 0xFFFD, mandatory on every cluster
 * in Zigbee 3.0). The firmware implements the base attribute set of each cluster.
 */
#define APP_CLUSTER_REVISION_BASIC 1
#define APP_CLUSTER_REVISION_IDENTIFY 1
#define APP_CLUSTER_REVISION_POWER_CFG 1
#define APP_CLUSTER_REVISION_ILLUMINANCE 1
#define APP_CLUSTER_REVISION_TEMPERATURE 1
#define APP_CLUSTER_REVISION_PRESSURE 1
#define APP_CLUSTER_REVISION_HUMIDITY 1
#define APP_CLUSTER_REVISION_SOIL_MOISTURE 1

/*********************************************************************
 * TYPEDEFS
 */

/*********************************************************************
 * MACROS
 */
#define RW (ACCESS_CONTROL_READ | ACCESS_CONTROL_WRITE)
#define IDENTIFY ZCL_CLUSTER_ID_GEN_IDENTIFY

#define ATTRID_MIN_MEASURED_VALUE 0x0001 // same id in all measurement clusters used here
#define ATTRID_MAX_MEASURED_VALUE 0x0002

/*********************************************************************
 * GLOBAL VARIABLES
 */

// Global attributes
const uint16 zclApp_clusterRevision_basic = APP_CLUSTER_REVISION_BASIC;
const uint16 zclApp_clusterRevision_identify = APP_CLUSTER_REVISION_IDENTIFY;
const uint16 zclApp_clusterRevision_powerCfg = APP_CLUSTER_REVISION_POWER_CFG;
const uint16 zclApp_clusterRevision_illuminance = APP_CLUSTER_REVISION_ILLUMINANCE;
const uint16 zclApp_clusterRevision_temperature = APP_CLUSTER_REVISION_TEMPERATURE;
const uint16 zclApp_clusterRevision_pressure = APP_CLUSTER_REVISION_PRESSURE;
const uint16 zclApp_clusterRevision_humidity = APP_CLUSTER_REVISION_HUMIDITY;
const uint16 zclApp_clusterRevision_soilMoisture = APP_CLUSTER_REVISION_SOIL_MOISTURE;

// Identify cluster, one IdentifyTime per endpoint (seconds, counted down by the stack)
uint16 zclApp_IdentifyTimeFirstEP = 0;
uint16 zclApp_IdentifyTimeSecondEP = 0;

int16 zclApp_Temperature_Sensor_MeasuredValue = 0;
int16 zclApp_PressureSensor_MeasuredValue = 0;
int16 zclApp_PressureSensor_ScaledValue = 0;
int8 zclApp_PressureSensor_Scale = -1;

uint16 zclApp_HumiditySensor_MeasuredValue = 0;

uint16 zclApp_SoilHumiditySensor_MeasuredValue = 0;
uint16 zclApp_SoilHumiditySensor_MeasuredValueRawAdc = 0;

int16 zclApp_DS18B20_MeasuredValue = 0;

uint16 zclApp_IlluminanceSensor_MeasuredValue = 0;
uint16 zclApp_IlluminanceSensor_MeasuredValueRawAdc = 0;

// Measurement ranges (MinMeasuredValue / MaxMeasuredValue, mandatory)
const int16 zclApp_Temperature_Bme280_Min = -4000;  // BME280: -40..85 degC
const int16 zclApp_Temperature_Bme280_Max = 8500;
const int16 zclApp_Temperature_Ds18b20_Min = -5500; // DS18B20: -55..125 degC
const int16 zclApp_Temperature_Ds18b20_Max = 12500;
const int16 zclApp_Pressure_Min = 300;              // BME280: 300..1100 hPa (MeasuredValue unit 0.1 kPa = 1 hPa)
const int16 zclApp_Pressure_Max = 1100;
const uint16 zclApp_Percent_Min = 0;                // relative humidity and soil moisture, 0.01 %
const uint16 zclApp_Percent_Max = 10000;
const uint16 zclApp_Illuminance_Unknown = 0xFFFF;   // range depends on R3 and the phototransistor

// Basic Cluster
const uint8 zclApp_HWRevision = APP_HWVERSION;
const uint8 zclApp_ZCLVersion = APP_ZCLVERSION;
const uint8 zclApp_ApplicationVersion = 4; // 1.x: 2, 2.x: 3, 3.x: 4
const uint8 zclApp_StackVersion = 4;

//{lenght, 'd', 'a', 't', 'a'}
const uint8 zclApp_ManufacturerName[] = {9, 'm', 'o', 'd', 'k', 'a', 'm', '.', 'r', 'u'};
const uint8 zclApp_ModelId[] = {13, 'D', 'I', 'Y', 'R', 'u', 'Z', '_', 'F', 'l', 'o', 'w', 'e', 'r'};
const uint8 zclApp_PowerSource = POWER_SOURCE_BATTERY;
// ZCL character string (length byte + characters, no terminator) built from APP_VERSION_STRING
const struct {
    uint8 len;
    char str[sizeof(APP_VERSION_STRING) - 1];
} zclApp_SwBuildId = {sizeof(APP_VERSION_STRING) - 1, APP_VERSION_STRING};

/*********************************************************************
 * ATTRIBUTE DEFINITIONS - Uses REAL cluster IDs
 */

CONST zclAttrRec_t zclApp_AttrsFirstEP[] = {
    {BASIC, {ATTRID_BASIC_ZCL_VERSION, ZCL_UINT8, R, (void *)&zclApp_ZCLVersion}},
    {BASIC, {ATTRID_BASIC_APPL_VERSION, ZCL_UINT8, R, (void *)&zclApp_ApplicationVersion}},
    {BASIC, {ATTRID_BASIC_STACK_VERSION, ZCL_UINT8, R, (void *)&zclApp_StackVersion}},
    {BASIC, {ATTRID_BASIC_HW_VERSION, ZCL_UINT8, R, (void *)&zclApp_HWRevision}},
    {BASIC, {ATTRID_BASIC_MANUFACTURER_NAME, ZCL_DATATYPE_CHAR_STR, R, (void *)zclApp_ManufacturerName}},
    {BASIC, {ATTRID_BASIC_MODEL_ID, ZCL_DATATYPE_CHAR_STR, R, (void *)zclApp_ModelId}},
    {BASIC, {ATTRID_BASIC_DATE_CODE, ZCL_DATATYPE_CHAR_STR, R, (void *)zclApp_DateCode}},
    {BASIC, {ATTRID_BASIC_POWER_SOURCE, ZCL_DATATYPE_ENUM8, R, (void *)&zclApp_PowerSource}},
    {BASIC, {ATTRID_BASIC_SW_BUILD_ID, ZCL_DATATYPE_CHAR_STR, R, (void *)&zclApp_SwBuildId}},
    {BASIC, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_basic}},

    {IDENTIFY, {ATTRID_IDENTIFY_TIME, ZCL_UINT16, RW, (void *)&zclApp_IdentifyTimeFirstEP}},
    {IDENTIFY, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_identify}},

    {POWER_CFG, {ATTRID_POWER_CFG_BATTERY_VOLTAGE, ZCL_UINT8, RR, (void *)&zclBattery_Voltage}},
/**
 * FYI: calculating battery percentage can be tricky, since this device can be powered from 2xAA or 1xCR2032 batteries
 * */
    {POWER_CFG, {ATTRID_POWER_CFG_BATTERY_PERCENTAGE_REMAINING, ZCL_UINT8, RR, (void *)&zclBattery_PercentageRemainig}},
#if APP_LEGACY_CUSTOM_ATTRIBUTES
    {POWER_CFG, {ATTRID_POWER_CFG_BATTERY_VOLTAGE_RAW_ADC, ZCL_UINT16, RR, (void *)&zclBattery_RawAdc}},
#endif
    {POWER_CFG, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_powerCfg}},

    {ILLUMINANCE, {ATTRID_MS_ILLUMINANCE_MEASURED_VALUE, ZCL_UINT16, RR, (void *)&zclApp_IlluminanceSensor_MeasuredValue}},
    {ILLUMINANCE, {ATTRID_MIN_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Illuminance_Unknown}},
    {ILLUMINANCE, {ATTRID_MAX_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Illuminance_Unknown}},
    {ILLUMINANCE, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_illuminance}},

    {TEMP, {ATTRID_MS_TEMPERATURE_MEASURED_VALUE, ZCL_INT16, RR, (void *)&zclApp_Temperature_Sensor_MeasuredValue}},
    {TEMP, {ATTRID_MIN_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Temperature_Bme280_Min}},
    {TEMP, {ATTRID_MAX_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Temperature_Bme280_Max}},
    {TEMP, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_temperature}},

    {PRESSURE, {ATTRID_MS_PRESSURE_MEASUREMENT_MEASURED_VALUE, ZCL_INT16, RR, (void *)&zclApp_PressureSensor_MeasuredValue}},
    {PRESSURE, {ATTRID_MIN_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Pressure_Min}},
    {PRESSURE, {ATTRID_MAX_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Pressure_Max}},
    {PRESSURE, {ATTRID_MS_PRESSURE_MEASUREMENT_SCALED_VALUE, ZCL_INT16, RR, (void *)&zclApp_PressureSensor_ScaledValue}},
    {PRESSURE, {ATTRID_MS_PRESSURE_MEASUREMENT_SCALE, ZCL_INT8, R, (void *)&zclApp_PressureSensor_Scale}},
    {PRESSURE, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_pressure}},

    {HUMIDITY, {ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE, ZCL_UINT16, RR, (void *)&zclApp_HumiditySensor_MeasuredValue}},
    {HUMIDITY, {ATTRID_MIN_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Percent_Min}},
    {HUMIDITY, {ATTRID_MAX_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Percent_Max}},
    {HUMIDITY, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_humidity}},

    {SOIL_HUMIDITY, {ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE, ZCL_UINT16, RR, (void *)&zclApp_SoilHumiditySensor_MeasuredValue}},
    {SOIL_HUMIDITY, {ATTRID_MIN_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Percent_Min}},
    {SOIL_HUMIDITY, {ATTRID_MAX_MEASURED_VALUE, ZCL_UINT16, R, (void *)&zclApp_Percent_Max}},
#if APP_LEGACY_CUSTOM_ATTRIBUTES
/**
 * FYI: ATTRID_POWER_CFG_BATTERY_VOLTAGE_RAW_ADC and ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE_RAW_ADC
 * can be used to calculate relative humidity in converter
*/
    {SOIL_HUMIDITY, {ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE_RAW_ADC, ZCL_UINT16, RR, (void *)&zclApp_SoilHumiditySensor_MeasuredValueRawAdc}},
    {SOIL_HUMIDITY, {ATTRID_MS_RELATIVE_HUMIDITY_MEASURED_VALUE_BATTERY_RAW_ADC, ZCL_UINT16, RR, (void *)&zclBattery_RawAdc}},
#endif
    // reporting interval in minutes, stored by zclApp_ReadWriteAttrCB (NULL data pointer)
    {SOIL_HUMIDITY, {ATTRID_APP_REPORT_INTERVAL, ZCL_UINT16, RW, NULL}},
    {SOIL_HUMIDITY, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_soilMoisture}}
};


CONST zclAttrRec_t zclApp_AttrsSecondEP[] = {
    {BASIC, {ATTRID_BASIC_ZCL_VERSION, ZCL_UINT8, R, (void *)&zclApp_ZCLVersion}},
    {BASIC, {ATTRID_BASIC_MANUFACTURER_NAME, ZCL_DATATYPE_CHAR_STR, R, (void *)zclApp_ManufacturerName}},
    {BASIC, {ATTRID_BASIC_MODEL_ID, ZCL_DATATYPE_CHAR_STR, R, (void *)zclApp_ModelId}},
    {BASIC, {ATTRID_BASIC_POWER_SOURCE, ZCL_DATATYPE_ENUM8, R, (void *)&zclApp_PowerSource}},
    {BASIC, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_basic}},

    {IDENTIFY, {ATTRID_IDENTIFY_TIME, ZCL_UINT16, RW, (void *)&zclApp_IdentifyTimeSecondEP}},
    {IDENTIFY, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_identify}},

    {TEMP, {ATTRID_MS_TEMPERATURE_MEASURED_VALUE, ZCL_INT16, RR, (void *)&zclApp_DS18B20_MeasuredValue}},
    {TEMP, {ATTRID_MIN_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Temperature_Ds18b20_Min}},
    {TEMP, {ATTRID_MAX_MEASURED_VALUE, ZCL_INT16, R, (void *)&zclApp_Temperature_Ds18b20_Max}},
    {TEMP, {ATTRID_CLUSTER_REVISION, ZCL_UINT16, R, (void *)&zclApp_clusterRevision_temperature}}
};
uint8 CONST zclApp_AttrsSecondEPCount = (sizeof(zclApp_AttrsSecondEP) / sizeof(zclApp_AttrsSecondEP[0]));
uint8 CONST zclApp_AttrsFirstEPCount = (sizeof(zclApp_AttrsFirstEP) / sizeof(zclApp_AttrsFirstEP[0]));


const cId_t zclApp_InClusterListFirstEP[] = {ZCL_CLUSTER_ID_GEN_BASIC, IDENTIFY, POWER_CFG, ILLUMINANCE, TEMP, PRESSURE, HUMIDITY, SOIL_HUMIDITY};
const cId_t zclApp_InClusterListSecondEP[] = {ZCL_CLUSTER_ID_GEN_BASIC, IDENTIFY, TEMP};

#define APP_MAX_INCLUSTERS_FIRST_EP (sizeof(zclApp_InClusterListFirstEP) / sizeof(zclApp_InClusterListFirstEP[0]))
#define APP_MAX_INCLUSTERS_SECOND_EP (sizeof(zclApp_InClusterListSecondEP) / sizeof(zclApp_InClusterListSecondEP[0]))

SimpleDescriptionFormat_t zclApp_FirstEP = {
    1,                                                  //  int Endpoint;
    ZCL_HA_PROFILE_ID,                                  //  uint16 AppProfId[2];
    ZCL_HA_DEVICEID_SIMPLE_SENSOR,                      //  uint16 AppDeviceId[2];
    APP_DEVICE_VERSION,                                 //  int   AppDevVer:4;
    APP_FLAGS,                                          //  int   AppFlags:4;
    APP_MAX_INCLUSTERS_FIRST_EP,                        //  byte  AppNumInClusters;
    (cId_t *)zclApp_InClusterListFirstEP,               //  byte *pAppInClusterList;
    0,                                                  //  byte  AppNumOutClusters;
    (cId_t *)NULL                                       //  byte *pAppOutClusterList;  
};


SimpleDescriptionFormat_t zclApp_SecondEP = {
    2,                                                  //  int Endpoint;
    ZCL_HA_PROFILE_ID,                                  //  uint16 AppProfId[2];
    ZCL_HA_DEVICEID_SIMPLE_SENSOR,                      //  uint16 AppDeviceId[2];
    APP_DEVICE_VERSION,                                 //  int   AppDevVer:4;
    APP_FLAGS,                                          //  int   AppFlags:4;
    APP_MAX_INCLUSTERS_SECOND_EP,                       //  byte  AppNumInClusters;
    (cId_t *)zclApp_InClusterListSecondEP,              //  byte *pAppInClusterList;
    0,                                                  //  byte  AppNumOutClusters;
    (cId_t *)NULL                                       //  byte *pAppOutClusterList;
};
