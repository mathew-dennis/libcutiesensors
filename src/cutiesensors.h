#pragma once

#include <QDBusInterface>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QTimer>

#ifdef HAVE_QTSENSORS
#include <QAccelerometer>
#include <QCompass>
#include <QGyroscope>
#include <QLightSensor>
#include <QMagnetometer>
#include <QProximitySensor>
#endif

// Unified sensor backend for Cutie Shell (used by cutie-sensors and future
// cutie-settings pages), modeled directly after libcutiebattery.
//
// Backend priority (Halium-friendly):
//   1. Qt6::Sensors — on Halium/Droidian devices this automatically uses the
//      sensorfw / hybris backend plugin when installed, exposing all 5 sensors.
//   2. iio-sensor-proxy D-Bus (net.hadess.SensorProxy) — automatic fallback
//      for Ambient Light, Proximity, and Compass when QtSensors has no driver.
//   3. Simulation mode (simulationMode = true) — generates smooth synthetic
//      sensor values for UI testing on desktops/VMs without hardware.
//
// Usage in QML:
//   import Cutie.Sensors
//   CutieSensors.accelX
class CutieSensors : public QObject {
	Q_OBJECT
	QML_ELEMENT
	QML_SINGLETON

	// Backend info & simulation toggle
	Q_PROPERTY(QString backendName READ backendName NOTIFY backendChanged)
	Q_PROPERTY(bool simulationMode READ simulationMode WRITE setSimulationMode NOTIFY backendChanged)

	// Accelerometer (m/s^2)
	Q_PROPERTY(bool accelerometerAvailable READ accelerometerAvailable NOTIFY availabilityChanged)
	Q_PROPERTY(bool accelerometerActive READ accelerometerActive WRITE setAccelerometerActive NOTIFY activeChanged)
	Q_PROPERTY(double accelX READ accelX NOTIFY accelerometerChanged)
	Q_PROPERTY(double accelY READ accelY NOTIFY accelerometerChanged)
	Q_PROPERTY(double accelZ READ accelZ NOTIFY accelerometerChanged)

	// Gyroscope (degrees/second)
	Q_PROPERTY(bool gyroscopeAvailable READ gyroscopeAvailable NOTIFY availabilityChanged)
	Q_PROPERTY(bool gyroscopeActive READ gyroscopeActive WRITE setGyroscopeActive NOTIFY activeChanged)
	Q_PROPERTY(double gyroX READ gyroX NOTIFY gyroscopeChanged)
	Q_PROPERTY(double gyroY READ gyroY NOTIFY gyroscopeChanged)
	Q_PROPERTY(double gyroZ READ gyroZ NOTIFY gyroscopeChanged)

	// Magnetometer (microtesla) & Compass heading (degrees 0..360, 0 = North)
	Q_PROPERTY(bool magnetometerAvailable READ magnetometerAvailable NOTIFY availabilityChanged)
	Q_PROPERTY(bool magnetometerActive READ magnetometerActive WRITE setMagnetometerActive NOTIFY activeChanged)
	Q_PROPERTY(double magX READ magX NOTIFY magnetometerChanged)
	Q_PROPERTY(double magY READ magY NOTIFY magnetometerChanged)
	Q_PROPERTY(double magZ READ magZ NOTIFY magnetometerChanged)
	Q_PROPERTY(double azimuth READ azimuth NOTIFY magnetometerChanged)

	// Ambient Light (lux)
	Q_PROPERTY(bool lightAvailable READ lightAvailable NOTIFY availabilityChanged)
	Q_PROPERTY(bool lightActive READ lightActive WRITE setLightActive NOTIFY activeChanged)
	Q_PROPERTY(double lux READ lux NOTIFY lightChanged)

	// Proximity (near = true when an object is close to the earpiece/sensor)
	Q_PROPERTY(bool proximityAvailable READ proximityAvailable NOTIFY availabilityChanged)
	Q_PROPERTY(bool proximityActive READ proximityActive WRITE setProximityActive NOTIFY activeChanged)
	Q_PROPERTY(bool near READ near NOTIFY proximityChanged)

public:
	explicit CutieSensors(QObject *parent = nullptr);
	~CutieSensors() override;

	QString backendName() const { return m_backendName; }
	bool simulationMode() const { return m_simulationMode; }
	void setSimulationMode(bool enabled);

	bool accelerometerAvailable() const { return m_simulationMode || m_accelAvailable; }
	bool accelerometerActive() const { return m_accelActive; }
	void setAccelerometerActive(bool active);
	double accelX() const { return m_accelX; }
	double accelY() const { return m_accelY; }
	double accelZ() const { return m_accelZ; }

	bool gyroscopeAvailable() const { return m_simulationMode || m_gyroAvailable; }
	bool gyroscopeActive() const { return m_gyroActive; }
	void setGyroscopeActive(bool active);
	double gyroX() const { return m_gyroX; }
	double gyroY() const { return m_gyroY; }
	double gyroZ() const { return m_gyroZ; }

	bool magnetometerAvailable() const { return m_simulationMode || m_magAvailable; }
	bool magnetometerActive() const { return m_magActive; }
	void setMagnetometerActive(bool active);
	double magX() const { return m_magX; }
	double magY() const { return m_magY; }
	double magZ() const { return m_magZ; }
	double azimuth() const { return m_azimuth; }

	bool lightAvailable() const { return m_simulationMode || m_lightAvailable; }
	bool lightActive() const { return m_lightActive; }
	void setLightActive(bool active);
	double lux() const { return m_lux; }

	bool proximityAvailable() const { return m_simulationMode || m_proxAvailable; }
	bool proximityActive() const { return m_proxActive; }
	void setProximityActive(bool active);
	bool near() const { return m_near; }

	// Convenience helpers for pages that want to turn everything on or off.
	Q_INVOKABLE void startAll();
	Q_INVOKABLE void stopAll();

Q_SIGNALS:
	void backendChanged();
	void availabilityChanged();
	void activeChanged();
	void accelerometerChanged();
	void gyroscopeChanged();
	void magnetometerChanged();
	void lightChanged();
	void proximityChanged();

private Q_SLOTS:
	void _onSimulationTick();
	void _onIioPropertiesChanged(const QString &interfaceName,
								 const QVariantMap &changedProps,
								 const QStringList &invalidatedProps);

private:
	void _initQtSensors();
	void _initIioSensorProxy();
	void _updateBackendName();
	void _syncSensorStates();

	QString m_backendName;
	bool m_simulationMode = false;
	QTimer m_simTimer;
	double m_simPhase = 0.0;

	// Availability flags
	bool m_accelAvailable = false;
	bool m_gyroAvailable = false;
	bool m_magAvailable = false;
	bool m_lightAvailable = false;
	bool m_proxAvailable = false;

	// Active flags (requested by QML)
	bool m_accelActive = false;
	bool m_gyroActive = false;
	bool m_magActive = false;
	bool m_lightActive = false;
	bool m_proxActive = false;

	// Latest readings
	double m_accelX = 0.0;
	double m_accelY = 0.0;
	double m_accelZ = 9.81;

	double m_gyroX = 0.0;
	double m_gyroY = 0.0;
	double m_gyroZ = 0.0;

	double m_magX = 0.0;
	double m_magY = 25.0;
	double m_magZ = -40.0;
	double m_azimuth = 0.0;

	double m_lux = 0.0;
	bool m_near = false;

	// iio-sensor-proxy fallback state
	bool m_iioAvailable = false;
	bool m_iioLightClaimed = false;
	bool m_iioProxClaimed = false;
	bool m_iioCompassClaimed = false;

#ifdef HAVE_QTSENSORS
	QAccelerometer *m_accelerometer = nullptr;
	QGyroscope *m_gyroscope = nullptr;
	QMagnetometer *m_magnetometer = nullptr;
	QCompass *m_compass = nullptr;
	QLightSensor *m_lightSensor = nullptr;
	QProximitySensor *m_proximitySensor = nullptr;
#endif
};
