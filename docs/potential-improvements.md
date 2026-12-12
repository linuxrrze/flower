# Potential improvements

Data the sensor measures or could measure that does not reach Zigbee2MQTT / Home Assistant yet.
**None of these items works with an unmodified Zigbee2MQTT**: each one needs a change to the device definition,
either in the external converter `converters/DIYRuZ_Flower.mjs` (a file in Zigbee2MQTT's data folder,
no change to Zigbee2MQTT's code) or in the built-in definition in
[zigbee-herdsman-converters](https://github.com/Koenkk/zigbee-herdsman-converters) (`src/devices/diyruz.ts`, via pull request).
The firmware alone is complete for stock Zigbee2MQTT: everything it can show without converter support is used.

Checked against zigbee-herdsman-converters 26.141.0 (December 2026).

## Overview

| # | Item | Firmware change | Zigbee2MQTT change | Effort |
|---|---|---|---|---|
| 1 | Battery voltage as entity | none | add a voltage expose | small |
| 2 | Identify button | none | add `m.identify()` | small |
| 3 | Report sensor errors as "invalid" | yes | custom handling of invalid values in 4 clusters | medium |
| 4 | Raw soil readings and calibration | yes | expose raw value and calibration settings | medium |
| 5 | Chip temperature | yes | add the Device Temperature converter | small |

## 1. Battery voltage as an entity

**Now:** the firmware reports `batteryVoltage` (genPowerCfg 0x0020, 0.1 V). Zigbee2MQTT's `fz.battery` already puts
it into the MQTT message as `voltage` (mV), but the definition only exposes `e.battery()`. So there is no voltage
sensor in Home Assistant and nothing in Zigbee2MQTT's Exposes tab. The voltage is the better battery indicator:
the percentage is computed from it.

**Firmware:** no change.

**Zigbee2MQTT modification required:** add `e.voltage()` to `exposes`. Reporting of the voltage is already
configured by the existing `configure` (`reporting.batteryVoltage`).

## 2. Identify button

**Now:** since the Zigbee 3.0 changes the firmware implements the Identify cluster on both endpoints: an Identify
command blinks the LED. Without a button it can only be used from Zigbee2MQTT's developer console.

**Firmware:** no change.

**Zigbee2MQTT modification required:** add `m.identify()` to `extend`. This adds an "identify" button
(Zigbee2MQTT UI and Home Assistant). As with every setting, the sleeping sensor only receives it while awake
(right after a button press or around a report).

## 3. Report sensor errors as "invalid"

**Now:** if the DS18B20 or the BME280 fails, the error only goes to the debug log and the value is not updated:

- a sensor failing during operation: the last value is re-sent with every periodic report and looks valid forever;
- a sensor that never worked, or is not fitted: the value stays at its start value 0. A missing DS18B20 shows
  **0.00 °C**, a failed BME280 0 °C, 0 % and 0 hPa.

**Firmware change:** on a failed reading, set the measured value to the ZCL "invalid" value and report it:
temperature and pressure `0x8000`, humidity `0xFFFF`; likewise at start-up until the first good reading.
Optionally a small custom attribute with one "OK" bit per sensor (BME280, DS18B20).

**Zigbee2MQTT modification required:** the stock converters do not recognise the invalid values (checked in
26.141.0, `converters/fromZigbee`):

| Converter | Shows `0x8000` / `0xFFFF` as |
|---|---|
| `fz.temperature` | −327.68 °C |
| `fz.pressure` (uses `scaledValue`) | −327.68 hPa |
| `fz.soil_moisture` | 655.35 % |
| `m.illuminance()` | a meaningless huge lux value |
| `fz.humidity` | dropped (only 0–100 % is accepted), the only one that already works |

So the definition needs its own `fromZigbee` converters that publish `null` (no value) for the invalid values,
and the optional status attribute needs an expose (for example a binary "problem" sensor per sensor).
**Do not change the firmware without the converter**: with stock Zigbee2MQTT the invalid values would look worse
than today's stale ones. A firmware-only change for humidity alone was considered and left out: a broken BME280
would still show 0 °C and 0 hPa.

## 4. Raw soil readings and calibration

**Now:** the firmware measures the raw ADC values of the soil probe and the battery, but sends them only when built
with `APP_LEGACY_CUSTOM_ATTRIBUTES` (off by default; attributes 0x0200 and 0x0201 of msSoilMoisture). The
"dry air" and "in water" end points behind 0–100 % soil moisture are fixed in `Source/zcl_app.h`
(`AIR_COMPENSATION_FORMULA`, `WATER_COMPENSATION_FORMULA`, compensated by the battery voltage). Soil and probes
differ, so the percentage can be off for a given pot.

**Firmware change:** always provide the raw soil value as a custom attribute (read only), and add two writable
calibration attributes (raw value in dry air and in water, stored in NV like the reporting interval, with a
"use built-in formula" default). Possibly a "calibrate now: dry" / "calibrate now: wet" command that stores the
current raw value.

**Zigbee2MQTT modification required:** expose the raw value (`m.numeric`, read only) and the calibration
values (`m.numeric`, writable, entity category "config"), like `report_interval` in the external converter.
Without that, calibration is only possible through the developer console.

## 5. Chip temperature

**Now:** not measured. The CC2530 has a built-in temperature sensor.

**Firmware change:** read it (ADC channel for the internal temperature sensor) and report it in the Device
Temperature Configuration cluster (0x0002, `currentTemperature`).

**Zigbee2MQTT modification required:** add the cluster to the definition (`m.deviceTemperature()`, or
`fz.device_temperature` plus an expose and reporting configuration).

Low value: the BME280 measures the ambient temperature more accurately. Mainly useful as a diagnostic.

## Already available without changes

- `linkquality`: Zigbee2MQTT adds it to every message.
- Firmware version and build date (Basic cluster `swBuildId` / `dateCode`): shown in the device's information
  in Zigbee2MQTT.
- `illuminance_raw`: switch on the device option "illuminance_raw" in Zigbee2MQTT.
- `report_interval`: with the external converter `converters/DIYRuZ_Flower.mjs` (see README, "Reporting interval").

## Two ways to make the Zigbee2MQTT side happen

1. **External converter** `converters/DIYRuZ_Flower.mjs` in this repository: one file in Zigbee2MQTT's
   `external_converters/` folder; it is needed anyway for `report_interval`. Can be done right away together with the
   firmware changes.
2. **Pull request to zigbee-herdsman-converters**: then every Zigbee2MQTT user gets the changes with a normal
   update, without the external file. The maintainers decide whether and when it is merged. The definition must
   stay compatible with sensors running the original firmware (for example only add exposes whose attributes the old
   firmware also has, or check the firmware build date).
