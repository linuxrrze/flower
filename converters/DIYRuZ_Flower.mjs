// Zigbee2MQTT external converter for DIYRuZ Flower firmware with the runtime
// reporting interval (attribute 0x0203 of msSoilMoisture). Identical to the
// built-in DIYRuZ_Flower definition plus the "report_interval" setting.
// Install: copy to <zigbee2mqtt data>/external_converters/ and restart Zigbee2MQTT.
import * as fz from "zigbee-herdsman-converters/converters/fromZigbee";
import * as exposes from "zigbee-herdsman-converters/lib/exposes";
import * as m from "zigbee-herdsman-converters/lib/modernExtend";
import * as reporting from "zigbee-herdsman-converters/lib/reporting";

const e = exposes.presets;

export default {
    zigbeeModel: ["DIYRuZ_Flower"],
    model: "DIYRuZ_Flower",
    vendor: "DIYRuZ",
    description: "Flower sensor (with adjustable reporting interval)",
    fromZigbee: [fz.temperature, fz.humidity, fz.soil_moisture, fz.pressure, fz.battery],
    toZigbee: [],
    meta: {multiEndpoint: true, multiEndpointSkip: ["humidity"]},
    endpoint: (device) => {
        return {bme: 1, ds: 2};
    },
    configure: async (device, coordinatorEndpoint) => {
        const firstEndpoint = device.getEndpoint(1);
        const secondEndpoint = device.getEndpoint(2);
        await reporting.bind(firstEndpoint, coordinatorEndpoint, [
            "genPowerCfg",
            "msTemperatureMeasurement",
            "msRelativeHumidity",
            "msPressureMeasurement",
            "msSoilMoisture",
        ]);
        await reporting.bind(secondEndpoint, coordinatorEndpoint, ["msTemperatureMeasurement"]);
        const overrides = {min: 0, max: 3600, change: 0};
        await reporting.batteryVoltage(firstEndpoint, overrides);
        await reporting.batteryPercentageRemaining(firstEndpoint, overrides);
        await reporting.temperature(firstEndpoint, overrides);
        await reporting.humidity(firstEndpoint, overrides);
        await reporting.pressureExtended(firstEndpoint, overrides);
        await reporting.soil_moisture(firstEndpoint, overrides);
        await reporting.temperature(secondEndpoint, overrides);
        await firstEndpoint.read("msPressureMeasurement", ["scale"]);
    },
    exposes: [
        e.soil_moisture(),
        e.battery(),
        e.humidity(),
        e.pressure(),
        e.temperature().withEndpoint("ds"),
        e.temperature().withEndpoint("bme"),
    ],
    extend: [
        m.illuminance(),
        m.numeric({
            name: "report_interval",
            cluster: "msSoilMoisture",
            attribute: {ID: 0x0203, type: 0x21}, // uint16, custom attribute of the firmware
            valueMin: 1,
            valueMax: 1440,
            unit: "min",
            description:
                "How often the sensor measures and reports. The sensor sleeps: press its button right before changing this setting.",
            access: "ALL",
            entityCategory: "config",
        }),
    ],
};
