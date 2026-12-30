#include "cutiesensors.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusReply>
#include <QDebug>
#include <QtMath>
#include <cmath>

namespace {

constexpr const char *kIioService = "net.hadess.SensorProxy";
constexpr const char *kIioPath = "/net/hadess/SensorProxy";
constexpr const char *kIioInterface = "net.hadess.SensorProxy";
constexpr const char *kCompassPath = "/net/hadess/SensorProxy/Compass";
constexpr const char *kCompassInterface = "net.hadess.SensorProxy.Compass";
constexpr const char *kPropsInterface = "org.freedesktop.DBus.Properties";

constexpr double kRadToDeg = 57.29577951308232;

} // namespace

CutieSensors::CutieSensors(QObject *parent)
	: QObject(parent)
{
	_initQtSensors();
	_initIioSensorProxy();
	_updateBackendName();

	// 50ms (~20 Hz) timer used only when simulationMode is enabled.
	m_simTimer.setInterval(50);
	connect(&m_simTimer, &QTimer::timeout, this, &CutieSensors::_onSimulationTick);
}

CutieSensors::~CutieSensors()
{
	stopAll();
}

void CutieSensors::_initQtSensors()
{
#ifdef HAVE_QTSENSORS
	// On Halium/Droidian devices, Qt6::Sensors automatically picks up the
	// sensorfw / hybris backend when installed (e.g. qtsensors-sensorfw-plugin).
	m_accelerometer = new QAccelerometer(this);
	m_accelerometer->setDataRate(30);
	m_accelAvailable = m_accelerometer->connectToBackend();
	connect(m_accelerometer, &QAccelerometer::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_accelerometer->reading()) {
			m_accelX = r->x();
			m_accelY = r->y();
			m_accelZ = r->z();
			Q_EMIT accelerometerChanged();
		}
	});

	m_gyroscope = new QGyroscope(this);
	m_gyroscope->setDataRate(30);
	m_gyroAvailable = m_gyroscope->connectToBackend();
	connect(m_gyroscope, &QGyroscope::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_gyroscope->reading()) {
			m_gyroX = r->x();
			m_gyroY = r->y();
			m_gyroZ = r->z();
			Q_EMIT gyroscopeChanged();
		}
	});

	m_magnetometer = new QMagnetometer(this);
	m_magnetometer->setDataRate(20);
	const bool magOk = m_magnetometer->connectToBackend();
	connect(m_magnetometer, &QMagnetometer::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_magnetometer->reading()) {
			// Qt returns Tesla; convert to microtesla (uT) for readability.
			m_magX = r->x() * 1e6;
			m_magY = r->y() * 1e6;
			m_magZ = r->z() * 1e6;
			// If QCompass is not active, compute a simple tilt-uncompensated heading.
			if (!m_compass || !m_compass->isActive()) {
				double deg = qAtan2(m_magX, m_magY) * kRadToDeg;
				if (deg < 0.0) deg += 360.0;
				m_azimuth = deg;
			}
			Q_EMIT magnetometerChanged();
		}
	});

	m_compass = new QCompass(this);
	m_compass->setDataRate(20);
	const bool compassOk = m_compass->connectToBackend();
	connect(m_compass, &QCompass::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_compass->reading()) {
			m_azimuth = r->azimuth();
			Q_EMIT magnetometerChanged();
		}
	});
	m_magAvailable = magOk || compassOk;

	m_lightSensor = new QLightSensor(this);
	m_lightAvailable = m_lightSensor->connectToBackend();
	connect(m_lightSensor, &QLightSensor::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_lightSensor->reading()) {
			m_lux = r->lux();
			Q_EMIT lightChanged();
		}
	});

	m_proximitySensor = new QProximitySensor(this);
	m_proxAvailable = m_proximitySensor->connectToBackend();
	connect(m_proximitySensor, &QProximitySensor::readingChanged, this, [this]() {
		if (m_simulationMode) return;
		if (auto *r = m_proximitySensor->reading()) {
			m_near = r->close();
			Q_EMIT proximityChanged();
		}
	});
#endif
}

void CutieSensors::_initIioSensorProxy()
{
	QDBusConnection bus = QDBusConnection::systemBus();
	if (!bus.isConnected() || !bus.interface()->isServiceRegistered(QLatin1String(kIioService)))
		return;

	m_iioAvailable = true;

	QDBusInterface proxy(
		QLatin1String(kIioService),
		QLatin1String(kIioPath),
		QLatin1String(kIioInterface),
		bus);

	if (!m_lightAvailable && proxy.property("HasAmbientLight").toBool())
		m_lightAvailable = true;
	if (!m_proxAvailable && proxy.property("HasProximity").toBool())
		m_proxAvailable = true;

	QDBusInterface compassProxy(
		QLatin1String(kIioService),
		QLatin1String(kCompassPath),
		QLatin1String(kCompassInterface),
		bus);
	if (!m_magAvailable && compassProxy.property("HasCompass").toBool())
		m_magAvailable = true;

	bus.connect(
		QLatin1String(kIioService),
		QLatin1String(kIioPath),
		QLatin1String(kPropsInterface),
		QStringLiteral("PropertiesChanged"),
		this,
		SLOT(_onIioPropertiesChanged(QString, QVariantMap, QStringList)));

	bus.connect(
		QLatin1String(kIioService),
		QLatin1String(kCompassPath),
		QLatin1String(kPropsInterface),
		QStringLiteral("PropertiesChanged"),
		this,
		SLOT(_onIioPropertiesChanged(QString, QVariantMap, QStringList)));
}

void CutieSensors::_onIioPropertiesChanged(const QString &interfaceName,
										   const QVariantMap &changedProps,
										   const QStringList &invalidatedProps)
{
	Q_UNUSED(interfaceName)
	Q_UNUSED(invalidatedProps)
	if (m_simulationMode)
		return;

	if (changedProps.contains(QStringLiteral("LightLevel"))) {
		m_lux = changedProps.value(QStringLiteral("LightLevel")).toDouble();
		Q_EMIT lightChanged();
	}
	if (changedProps.contains(QStringLiteral("ProximityNear"))) {
		m_near = changedProps.value(QStringLiteral("ProximityNear")).toBool();
		Q_EMIT proximityChanged();
	}
	if (changedProps.contains(QStringLiteral("CompassHeading"))) {
		m_azimuth = changedProps.value(QStringLiteral("CompassHeading")).toDouble();
		Q_EMIT magnetometerChanged();
	}
}

void CutieSensors::_updateBackendName()
{
	if (m_simulationMode) {
		m_backendName = QStringLiteral("Simulation (Demo)");
		return;
	}

	const bool anyQt = m_accelAvailable || m_gyroAvailable || m_magAvailable
		|| m_lightAvailable || m_proxAvailable;

#ifdef HAVE_QTSENSORS
	if (anyQt && m_iioAvailable)
		m_backendName = QStringLiteral("QtSensors (Halium/sensorfw) + iio-sensor-proxy");
	else if (anyQt)
		m_backendName = QStringLiteral("QtSensors (Halium/sensorfw)");
	else if (m_iioAvailable)
		m_backendName = QStringLiteral("iio-sensor-proxy");
	else
		m_backendName = QStringLiteral("No hardware sensors detected");
#else
	m_backendName = m_iioAvailable
		? QStringLiteral("iio-sensor-proxy")
		: QStringLiteral("No hardware sensors (QtSensors not linked)");
#endif
}

void CutieSensors::setSimulationMode(bool enabled)
{
	if (m_simulationMode == enabled)
		return;

	m_simulationMode = enabled;
	_updateBackendName();
	_syncSensorStates();

	Q_EMIT backendChanged();
	Q_EMIT availabilityChanged();
}

void CutieSensors::setAccelerometerActive(bool active)
{
	if (m_accelActive == active)
		return;
	m_accelActive = active;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::setGyroscopeActive(bool active)
{
	if (m_gyroActive == active)
		return;
	m_gyroActive = active;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::setMagnetometerActive(bool active)
{
	if (m_magActive == active)
		return;
	m_magActive = active;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::setLightActive(bool active)
{
	if (m_lightActive == active)
		return;
	m_lightActive = active;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::setProximityActive(bool active)
{
	if (m_proxActive == active)
		return;
	m_proxActive = active;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::startAll()
{
	m_accelActive = true;
	m_gyroActive = true;
	m_magActive = true;
	m_lightActive = true;
	m_proxActive = true;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::stopAll()
{
	m_accelActive = false;
	m_gyroActive = false;
	m_magActive = false;
	m_lightActive = false;
	m_proxActive = false;
	_syncSensorStates();
	Q_EMIT activeChanged();
}

void CutieSensors::_syncSensorStates()
{
	const bool anyActive = m_accelActive || m_gyroActive || m_magActive
		|| m_lightActive || m_proxActive;

	if (m_simulationMode) {
		if (anyActive && !m_simTimer.isActive())
			m_simTimer.start();
		else if (!anyActive && m_simTimer.isActive())
			m_simTimer.stop();
	} else if (m_simTimer.isActive()) {
		m_simTimer.stop();
	}

#ifdef HAVE_QTSENSORS
	auto setQt = [this](QSensor *s, bool want) {
		if (!s) return;
		if (!m_simulationMode && want) {
			if (!s->isActive()) s->start();
		} else {
			if (s->isActive()) s->stop();
		}
	};

	setQt(m_accelerometer, m_accelActive);
	setQt(m_gyroscope, m_gyroActive);
	setQt(m_magnetometer, m_magActive);
	setQt(m_compass, m_magActive);
	setQt(m_lightSensor, m_lightActive);
	setQt(m_proximitySensor, m_proxActive);
#endif

	// Claim or release iio-sensor-proxy sensors only when needed.
	if (m_iioAvailable) {
		QDBusConnection bus = QDBusConnection::systemBus();
		auto callIio = [&bus](const char *path, const char *iface, const char *method) {
			QDBusMessage msg = QDBusMessage::createMethodCall(
				QLatin1String(kIioService), QLatin1String(path),
				QLatin1String(iface), QLatin1String(method));
			bus.asyncCall(msg);
		};

		const bool wantLight = !m_simulationMode && m_lightActive;
		if (wantLight != m_iioLightClaimed) {
			callIio(kIioPath, kIioInterface, wantLight ? "ClaimLight" : "ReleaseLight");
			m_iioLightClaimed = wantLight;
		}

		const bool wantProx = !m_simulationMode && m_proxActive;
		if (wantProx != m_iioProxClaimed) {
			callIio(kIioPath, kIioInterface, wantProx ? "ClaimProximity" : "ReleaseProximity");
			m_iioProxClaimed = wantProx;
		}

		const bool wantCompass = !m_simulationMode && m_magActive;
		if (wantCompass != m_iioCompassClaimed) {
			callIio(kCompassPath, kCompassInterface, wantCompass ? "ClaimCompass" : "ReleaseCompass");
			m_iioCompassClaimed = wantCompass;
		}
	}
}

void CutieSensors::_onSimulationTick()
{
	m_simPhase += 0.05;

	if (m_accelActive) {
		// Smooth figure-8 tilt so the ball rolls into corners and bounces.
		m_accelX = 5.5 * qSin(m_simPhase * 1.1);
		m_accelY = 5.5 * qCos(m_simPhase * 0.85);
		m_accelZ = qSqrt(qMax(0.0, 96.2 - m_accelX * m_accelX - m_accelY * m_accelY));
		Q_EMIT accelerometerChanged();
	}

	if (m_gyroActive) {
		m_gyroX = 35.0 * qSin(m_simPhase * 0.9);
		m_gyroY = 45.0 * qCos(m_simPhase * 0.7);
		m_gyroZ = 25.0 * qSin(m_simPhase * 0.5);
		Q_EMIT gyroscopeChanged();
	}

	if (m_magActive) {
		m_azimuth = std::fmod(m_simPhase * 18.0, 360.0);
		if (m_azimuth < 0.0) m_azimuth += 360.0;
		const double rad = qDegreesToRadians(m_azimuth);
		m_magX = 32.0 * qSin(rad);
		m_magY = 32.0 * qCos(rad);
		m_magZ = -38.0;
		Q_EMIT magnetometerChanged();
	}

	if (m_lightActive) {
		m_lux = 250.0 + 230.0 * qSin(m_simPhase * 0.6);
		Q_EMIT lightChanged();
	}

	if (m_proxActive) {
		const bool newNear = qSin(m_simPhase * 0.7) > 0.35;
		if (newNear != m_near) {
			m_near = newNear;
			Q_EMIT proximityChanged();
		}
	}
}
