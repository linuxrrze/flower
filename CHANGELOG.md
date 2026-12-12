# Changelog

## 3.0.0

First release of the [linuxrrze/flower](https://github.com/linuxrrze/flower) fork, based on the original
[diyruz/flower](https://github.com/diyruz/flower) 2.1.0 (July 2021). Model ID, endpoints and the attributes
Zigbee2MQTT reads are unchanged, so the built-in Zigbee2MQTT definition (`DIYRuZ_Flower`) keeps working.

The firmware now reports its version: Zigbee2MQTT shows **3.0.0** as firmware version (Basic cluster
SWBuildID) and the build date as firmware date (DateCode). Earlier versions sent the build date in both.

### Upgrading

- **Flash** `DIYRuZ_Flower.hex`, e.g. `cc-tool -e -w DIYRuZ_Flower.hex` with a CC Debugger.
- **Pair the sensor again** in Zigbee2MQTT: `-e` erases the chip, including the network data. After pairing, the
  sensor requests its own Zigbee 3.0 link key (see below; check "Known limitations" if you use a CC2531 coordinator).
- **Optional:** copy `converters/DIYRuZ_Flower.mjs` to `external_converters/` in your Zigbee2MQTT data folder for
  the new `report_interval` setting. Everything else works with the built-in definition.
  Remove any old external `DIYRuZ_Flower.js` from earlier releases: the built-in definition replaces it.

### Fixes

- **Battery percentage was always 100 %**: the limits were compared in the wrong unit.
  The percentage now follows the battery voltage.
- **DS18B20 temperatures below 0 °C (and above 64 °C) were wrong**, e.g. −10 °C showed as −73.81 °C.
  The driver also checks the CRC now, waits for the conversion to finish instead of guessing, and retries once.
- **DS18B20 errors were sent as 0.01 °C**, a valid-looking reading. They are no longer reported.
- **Pressing the button drained the battery**: it set a 1 ms poll rate that was only reset on the next join, so a
  joined sensor stayed awake. The poll rate is now reset after a key press and after recovering a lost parent.
- **BME280**: a 16-bit integer overflow in the measurement delay. The old driver only worked because two overflows
  cancelled out; with the current driver it would have waited about 72 minutes. The wait is now also capped at
  100 ms. The sensor uses forced mode without IIR filter, matching its power-cycling for every reading.
- **Light sensor**: read one step after the sensors are powered, so the reading has settled.

### New

- **Zigbee 3.0**:
  - the sensor requests a unique trust center link key after joining (build option `APP_TCLK_EXCHANGE`, on by default)
  - Identify cluster on both endpoints: the LED blinks while identifying
  - ClusterRevision on every cluster, Min/MaxMeasuredValue on every measurement cluster, ZCL version 3,
    Basic cluster on endpoint 2
- **Illuminance in lux**: reported in the standard ZCL encoding (10000 × log10(lux) + 1), estimated from the
  phototransistor voltage and the supply voltage, so Zigbee2MQTT shows plausible lux values. Before, the raw ADC
  value was sent and Zigbee2MQTT converted it as if it were the ZCL encoding.
  Calibration factor `ILLUMINANCE_LUX_PER_MV`; build option `APP_ILLUMINANCE_RAW_ADC` restores the old raw value.
- **Reporting interval adjustable at runtime**: 1 to 1440 minutes, default 30, kept across reboots, reset by
  "reset to factory defaults". Custom attribute 0x0203 of the soil moisture cluster (uint16, minutes), the same id as
  in the Bacchus777 fork. In Zigbee2MQTT as `report_interval` with the external converter; press the sensor's button
  right before changing it, so it is awake.

### Changed

- The raw ADC attributes 0x0200/0x0201 of the soil moisture cluster are only included with the build option
  `APP_LEGACY_CUSTOM_ATTRIBUTES` (off by default). Zigbee2MQTT does not use them.
- Bosch BME280 SensorAPI updated to v3.5.1. zstack-lib now comes from
  [linuxrrze/zstack-lib](https://github.com/linuxrrze/zstack-lib) (the fixes above, not yet upstream).
- The submodules use HTTPS URLs, so cloning needs no GitHub SSH key.
- The outdated external Zigbee2MQTT converter was removed; Zigbee2MQTT supports the sensor natively.

### Building

- Builds with IAR EW8051 10.30 and newer: the project defines the `?B`/`?IE` linker labels these versions need.
  Tested with EW8051 10.40.1 and TI Z-Stack 3.0.2.
- New: build on Linux with Wine, `tools/build-with-wine.sh`, step by step in
  [docs/building-with-wine.md](docs/building-with-wine.md).

### Known limitations

- If a sensor fails, its last value stays in Zigbee2MQTT, and a missing DS18B20 shows 0 °C. Reporting errors needs
  Zigbee2MQTT changes; see [docs/potential-improvements.md](docs/potential-improvements.md) for this and other ideas.
- Coordinators without Zigbee 3.0 link key exchange (e.g. CC2531 with Z-Stack Home 1.2 firmware): the sensor leaves
  the network right after joining. Build with `APP_TCLK_EXCHANGE=FALSE` for these.

## 2.1.0 and earlier

See the original repository's [releases](https://github.com/diyruz/flower/releases).
