# libcutiesensors

QML module (`import Cutie.Sensors`) exposing device sensors to **cutie-sensors** and future **cutie-settings** pages, modeled directly after `libcutiebattery`.

## How it works on Halium / Linux

1. **Primary (Halium / Droidian):** Uses `Qt6::Sensors`, which automatically connects to Halium's `sensorfw` / `hybris` sensor backend when `qtsensors-sensorfw-plugin` (or equivalent) is installed.
2. **Fallback:** Automatically uses `iio-sensor-proxy` (`net.hadess.SensorProxy` on the system D-Bus) for ambient light, proximity, and compass if `Qt6::Sensors` does not report them.
3. **Demo / Simulation Mode:** Set `CutieSensors.simulationMode = true` to test UI animations on desktops or VMs without hardware sensors.

## QML Usage

```qml
import Cutie.Sensors

// Turn on only the sensors your page needs:
Component.onCompleted: CutieSensors.accelerometerActive = true
Component.onDestruction: CutieSensors.accelerometerActive = false

// Read live values:
// CutieSensors.accelX, accelY, accelZ
// CutieSensors.gyroX, gyroY, gyroZ
// CutieSensors.magX, magY, magZ, azimuth
// CutieSensors.lux
// CutieSensors.near
```
