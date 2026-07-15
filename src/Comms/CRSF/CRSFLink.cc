/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "CRSFLink.h"
#include "QGCApplication.h"
#include "QGCLoggingCategory.h"

#include <QtCore/QTimer>
#include <QtNetwork/QUdpSocket>
#include <QtNetwork/QHostAddress>
#include <cmath>

QGC_LOGGING_CATEGORY(CRSFLinkLog, "qgc.comms.crsf.crsflink")

CRSFLink::CRSFLink(SharedLinkConfigurationPtr &config, QObject *parent)
    : LinkInterface(config, parent)
    , _crsfConfig(qobject_cast<const CRSFLinkConfiguration *>(config.get()))
{
    Q_ASSERT(_crsfConfig);

    _parser = new CRSFParser(this);
    (void) connect(_parser, &CRSFParser::frameReceived, this, &CRSFLink::_onFrameReceived);

    // MAVLink bridge: cache each decoded telemetry type as it arrives...
    (void) connect(this, &CRSFLink::gpsUpdated, this, &CRSFLink::_onGpsUpdated);
    (void) connect(this, &CRSFLink::batteryUpdated, this, &CRSFLink::_onBatteryUpdated);
    (void) connect(this, &CRSFLink::attitudeUpdated, this, &CRSFLink::_onAttitudeUpdated);
    (void) connect(this, &CRSFLink::linkStatisticsUpdated, this, &CRSFLink::_onLinkStatisticsUpdated);
    (void) connect(this, &CRSFLink::varioUpdated, this, &CRSFLink::_onVarioUpdated);
    (void) connect(this, &CRSFLink::barometerAltitudeUpdated, this, &CRSFLink::_onBarometerAltitudeUpdated);
    (void) connect(this, &CRSFLink::flightModeUpdated, this, &CRSFLink::_onFlightModeUpdated);

    // ...and periodically synthesize it all into MAVLink messages. 4Hz is comfortably within
    // what a real autopilot would send and fast enough to feel live without spamming.
    _mavlinkBridgeTimer = new QTimer(this);
    _mavlinkBridgeTimer->setInterval(250);
    (void) connect(_mavlinkBridgeTimer, &QTimer::timeout, this, &CRSFLink::_sendMavlinkBridgeMessages);
}

CRSFLink::~CRSFLink()
{
    CRSFLink::disconnect();
}

bool CRSFLink::isConnected() const
{
    return _isConnected;
}

bool CRSFLink::_connect()
{
    switch (_crsfConfig->transportType()) {
    case CRSFLinkConfiguration::Serial:
        return _connectSerial();
    case CRSFLinkConfiguration::Udp:
        return _connectUdp();
    }
    return false;
}

bool CRSFLink::_connectSerial()
{
    _serialPort = new QSerialPort(this);
    _serialPort->setPortName(_crsfConfig->portName());
    _serialPort->setBaudRate(_crsfConfig->baud());
    _serialPort->setDataBits(QSerialPort::Data8);
    _serialPort->setParity(QSerialPort::NoParity);
    _serialPort->setStopBits(QSerialPort::OneStop);
    _serialPort->setFlowControl(QSerialPort::NoFlowControl);

    if (!_serialPort->open(QIODevice::ReadWrite)) {
        qCWarning(CRSFLinkLog) << "Failed to open serial port" << _crsfConfig->portName() << ":" << _serialPort->errorString();
        emit communicationError(tr("CRSF Link Error"), tr("Could not open port %1: %2").arg(_crsfConfig->portName(), _serialPort->errorString()));
        _serialPort->deleteLater();
        _serialPort = nullptr;
        return false;
    }

    (void) connect(_serialPort, &QSerialPort::readyRead, this, &CRSFLink::_onSerialReadyRead);
    (void) connect(_serialPort, &QSerialPort::errorOccurred, this, &CRSFLink::_onSerialErrorOccurred);

    _isConnected = true;
    emit connected();
    qCInfo(CRSFLinkLog) << "CRSF serial link connected on" << _crsfConfig->portName() << "@" << _crsfConfig->baud();
    _mavlinkBridgeTimer->start();
    return true;
}

bool CRSFLink::_connectUdp()
{
    _udpSocket = new QUdpSocket(this);

    const bool bound = _udpSocket->bind(QHostAddress::AnyIPv4, _crsfConfig->udpListenPort(),
                                         QAbstractSocket::ReuseAddressHint | QAbstractSocket::ShareAddress);
    if (!bound) {
        qCWarning(CRSFLinkLog) << "Failed to bind CRSF UDP socket to port" << _crsfConfig->udpListenPort() << ":" << _udpSocket->errorString();
        emit communicationError(tr("CRSF Link Error"), tr("Could not bind UDP port %1: %2").arg(_crsfConfig->udpListenPort()).arg(_udpSocket->errorString()));
        _udpSocket->deleteLater();
        _udpSocket = nullptr;
        return false;
    }

    (void) connect(_udpSocket, &QUdpSocket::readyRead, this, &CRSFLink::_onUdpReadyRead);

    _isConnected = true;
    emit connected();
    qCInfo(CRSFLinkLog) << "CRSF UDP link listening on port" << _crsfConfig->udpListenPort();
    _mavlinkBridgeTimer->start();
    return true;
}

void CRSFLink::disconnect()
{
    if (!_isConnected) {
        return;
    }
    _isConnected = false;

    _mavlinkBridgeTimer->stop();
    _hasGps = false;
    _hasBattery = false;
    _hasAttitude = false;
    _hasLinkStatistics = false;
    _lastFlightMode.clear();

    if (_serialPort) {
        _serialPort->close();
        _serialPort->deleteLater();
        _serialPort = nullptr;
    }
    if (_udpSocket) {
        _udpSocket->close();
        _udpSocket->deleteLater();
        _udpSocket = nullptr;
    }

    emit disconnected();
}

void CRSFLink::_writeBytes(const QByteArray &bytes)
{
    // CRSF is bidirectional in general (telemetry down, RC/parameters up), but this fork only
    // consumes telemetry - QGC never needs to write to a CRSF link, so this is a no-op stub to
    // satisfy the LinkInterface contract.
    Q_UNUSED(bytes);
    qCDebug(CRSFLinkLog) << "_writeBytes() called but CRSFLink is receive-only - ignoring" << bytes.size() << "bytes";
}

void CRSFLink::_onSerialReadyRead()
{
    if (!_serialPort) {
        return;
    }
    const QByteArray data = _serialPort->readAll();
    if (!data.isEmpty()) {
        _parser->addData(data);
    }
}

void CRSFLink::_onSerialErrorOccurred(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError) {
        return;
    }
    qCWarning(CRSFLinkLog) << "Serial port error:" << error << (_serialPort ? _serialPort->errorString() : QString());
    emit communicationError(tr("CRSF Link Error"), _serialPort ? _serialPort->errorString() : tr("Unknown serial error"));
}

void CRSFLink::_onUdpReadyRead()
{
    if (!_udpSocket) {
        return;
    }
    while (_udpSocket->hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(int(_udpSocket->pendingDatagramSize()));
        _udpSocket->readDatagram(datagram.data(), datagram.size());
        if (!datagram.isEmpty()) {
            _parser->addData(datagram);
        }
    }
}

void CRSFLink::_onFrameReceived(quint8 type, const QByteArray &payload)
{
    switch (type) {
    case CRSFFrameType::GPS: {
        CRSFGpsData data;
        if (CRSFGpsData::decode(payload, data)) {
            emit gpsUpdated(data);
        }
        break;
    }
    case CRSFFrameType::BatterySensor: {
        CRSFBatteryData data;
        if (CRSFBatteryData::decode(payload, data)) {
            emit batteryUpdated(data);
        }
        break;
    }
    case CRSFFrameType::Attitude: {
        CRSFAttitudeData data;
        if (CRSFAttitudeData::decode(payload, data)) {
            emit attitudeUpdated(data);
        }
        break;
    }
    case CRSFFrameType::LinkStatistics: {
        CRSFLinkStatisticsData data;
        if (CRSFLinkStatisticsData::decode(payload, data)) {
            emit linkStatisticsUpdated(data);
        }
        break;
    }
    case CRSFFrameType::VarioSensor: {
        CRSFVarioData data;
        if (CRSFVarioData::decode(payload, data)) {
            emit varioUpdated(data);
        }
        break;
    }
    case CRSFFrameType::BarometerAltitude: {
        CRSFBarometerAltitudeData data;
        if (CRSFBarometerAltitudeData::decode(payload, data)) {
            emit barometerAltitudeUpdated(data);
        }
        break;
    }
    case CRSFFrameType::FlightMode: {
        CRSFFlightModeData data;
        if (CRSFFlightModeData::decode(payload, data)) {
            emit flightModeUpdated(data);
        }
        break;
    }
    default:
        qCDebug(CRSFLinkLog) << "Ignoring unhandled CRSF frame type:" << Qt::hex << type;
        break;
    }
}

// ---------------------------------------------------------------------------
// MAVLink bridge
// ---------------------------------------------------------------------------

void CRSFLink::_onGpsUpdated(const CRSFGpsData &data)
{
    _lastGps = data;
    _hasGps = true;
}

void CRSFLink::_onBatteryUpdated(const CRSFBatteryData &data)
{
    _lastBattery = data;
    _hasBattery = true;
}

void CRSFLink::_onAttitudeUpdated(const CRSFAttitudeData &data)
{
    _lastAttitude = data;
    _hasAttitude = true;
}

void CRSFLink::_onLinkStatisticsUpdated(const CRSFLinkStatisticsData &data)
{
    _lastLinkStatistics = data;
    _hasLinkStatistics = true;
}

void CRSFLink::_onVarioUpdated(const CRSFVarioData &data)
{
    // Folded into GLOBAL_POSITION_INT.vz - see _sendGpsMessages(). No immediate send needed;
    // the periodic timer picks up the latest cached value.
    _lastVerticalSpeedMs = data.verticalSpeedMs;
}

void CRSFLink::_onBarometerAltitudeUpdated(const CRSFBarometerAltitudeData &data)
{
    _lastBaroAltitudeMeters = data.altitudeMeters;
    _hasBaroAltitude = true;
}

void CRSFLink::_onFlightModeUpdated(const CRSFFlightModeData &data)
{
    if (data.flightMode != _lastFlightMode) {
        _lastFlightMode = data.flightMode;
        // Sent immediately (not on the periodic timer) so it shows up as a one-off message in
        // QGC's toolbar/messages, the way a real flight-mode-change notification would.
        _sendStatusText(tr("Flight mode: %1").arg(_lastFlightMode));
    }
}

void CRSFLink::_respondWithMavlinkMessage(const mavlink_message_t &msg)
{
    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    const int len = mavlink_msg_to_send_buffer(buffer, &msg);
    const QByteArray bytes(reinterpret_cast<const char *>(buffer), len);
    emit bytesReceived(this, bytes);
}

void CRSFLink::_sendMavlinkBridgeMessages()
{
    // HEARTBEAT is what makes QGC recognize/keep alive a Vehicle on this link - always send
    // it, even before any telemetry has arrived, exactly like a real autopilot would.
    _sendHeartbeat();

    if (_hasGps) {
        _sendGpsMessages();
    }
    if (_hasBattery) {
        _sendBatteryStatus();
    }
    if (_hasAttitude) {
        _sendAttitude();
    }
    if (_hasLinkStatistics) {
        _sendRadioStatus();
    }
}

void CRSFLink::_sendHeartbeat()
{
    mavlink_message_t msg;
    (void) mavlink_msg_heartbeat_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &msg,
        MAV_TYPE_QUADROTOR,
        MAV_AUTOPILOT_GENERIC,
        0,                  // base_mode - unknown, we have no reliable arm/mode source
        0,                  // custom_mode
        MAV_STATE_ACTIVE
    );
    _respondWithMavlinkMessage(msg);
}

void CRSFLink::_sendGpsMessages()
{
    const int32_t lat = static_cast<int32_t>(std::lround(_lastGps.latitudeDeg * 1e7));
    const int32_t lon = static_cast<int32_t>(std::lround(_lastGps.longitudeDeg * 1e7));
    const int32_t altMm = static_cast<int32_t>(std::lround(_lastGps.altitudeMeters * 1000.0));
    const uint16_t cog = static_cast<uint16_t>(std::lround(_lastGps.headingDeg * 100.0)) % 36000;
    const uint16_t groundSpeedCms = static_cast<uint16_t>(std::lround(_lastGps.groundSpeedKmh * (100000.0 / 3600.0))); // km/h -> cm/s

    // GPS_RAW_INT: this is what VehicleGPSFactGroup reads for satellite count/HDOP/fix type,
    // and (as a fallback) vehicle position when GLOBAL_POSITION_INT isn't available yet.
    const uint8_t fixType = (_lastGps.satellites >= 4) ? GPS_FIX_TYPE_3D_FIX
                           : (_lastGps.satellites >= 1) ? GPS_FIX_TYPE_2D_FIX
                           : GPS_FIX_TYPE_NO_FIX;
    mavlink_message_t gpsRawMsg;
    (void) mavlink_msg_gps_raw_int_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &gpsRawMsg,
        0,                  // time_usec - unknown, 0 is treated as "not provided"
        fixType,
        lat,
        lon,
        altMm,
        UINT16_MAX,         // eph (HDOP) - CRSF GPS frame doesn't carry this
        UINT16_MAX,         // epv (VDOP)
        groundSpeedCms,
        cog,
        _lastGps.satellites,
        INT32_MAX,          // alt_ellipsoid - unknown
        UINT32_MAX,         // h_acc - unknown
        UINT32_MAX,         // v_acc - unknown
        UINT32_MAX,         // vel_acc - unknown
        UINT32_MAX,         // hdg_acc - unknown
        UINT16_MAX          // yaw - unknown
    );
    _respondWithMavlinkMessage(gpsRawMsg);

    // GLOBAL_POSITION_INT: the primary position source Vehicle.cc prefers for the map marker.
    // vx/vy are derived from ground speed + heading (we don't have true velocity components);
    // vz comes from the CRSF vario frame if we've seen one (MAVLink NED convention: positive
    // = down, so climbing is negative).
    const double headingRad = _lastGps.headingDeg * M_PI / 180.0;
    const double groundSpeedMs = _lastGps.groundSpeedKmh / 3.6;
    const int16_t vx = static_cast<int16_t>(std::lround(groundSpeedMs * std::cos(headingRad) * 100.0));
    const int16_t vy = static_cast<int16_t>(std::lround(groundSpeedMs * std::sin(headingRad) * 100.0));
    const int16_t vz = static_cast<int16_t>(std::lround(-_lastVerticalSpeedMs * 100.0));

    mavlink_message_t globalPosMsg;
    (void) mavlink_msg_global_position_int_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &globalPosMsg,
        0,                  // time_boot_ms - unknown
        lat,
        lon,
        altMm,
        _hasBaroAltitude ? static_cast<int32_t>(std::lround(_lastBaroAltitudeMeters * 1000.0)) : 0,
        vx,
        vy,
        vz,
        cog                 // hdg
    );
    _respondWithMavlinkMessage(globalPosMsg);
}

void CRSFLink::_sendBatteryStatus()
{
    uint16_t voltages[10];
    voltages[0] = static_cast<uint16_t>(std::lround(_lastBattery.voltageVolts * 1000.0)); // mV
    for (int i = 1; i < 10; ++i) {
        voltages[i] = UINT16_MAX; // "not provided" - only the pack-total is in slot 0
    }
    uint16_t voltagesExt[4] = { 0, 0, 0, 0 };

    mavlink_message_t msg;
    (void) mavlink_msg_battery_status_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &msg,
        0,                                  // id - single battery
        MAV_BATTERY_FUNCTION_ALL,
        MAV_BATTERY_TYPE_LIPO,
        INT16_MAX,                          // temperature - unknown
        voltages,
        static_cast<int16_t>(std::lround(_lastBattery.currentAmps * 100.0)), // centi-amps
        static_cast<int32_t>(_lastBattery.capacityUsedMah),
        -1,                                  // energy_consumed - unknown
        static_cast<int8_t>(_lastBattery.remainingPercent),
        0,                                   // time_remaining - unknown
        MAV_BATTERY_CHARGE_STATE_OK,
        voltagesExt,
        0,                                   // mode
        0                                    // fault_bitmask
    );
    _respondWithMavlinkMessage(msg);
}

void CRSFLink::_sendAttitude()
{
    mavlink_message_t msg;
    (void) mavlink_msg_attitude_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &msg,
        0,                          // time_boot_ms - unknown
        static_cast<float>(_lastAttitude.rollRad),
        static_cast<float>(_lastAttitude.pitchRad),
        static_cast<float>(_lastAttitude.yawRad),
        0.0f, 0.0f, 0.0f            // angular rates - not provided by CRSF
    );
    _respondWithMavlinkMessage(msg);
}

void CRSFLink::_sendRadioStatus()
{
    // NOTE ON CONVENTIONS - this bit is easy to get backwards:
    //   * CRSF carries uplink RSSI as an unsigned "dBm * -1" magnitude on the wire, which our
    //     decoder already converts back into a real (negative) dBm value.
    //   * QGC's own RADIO_STATUS handler (Vehicle::_handleRadioStatus) reads the rssi/remrssi
    //     fields as a SIGNED int8 in dBm: `rssi = (int)(int8_t)rstatus.rssi`. It does NOT expect
    //     the SiK/CRSF magnitude convention (except for actual 3DR SiK radios, which it detects
    //     by sysid/compid and rescales separately).
    // So the dBm value must be written straight through as a signed byte. An earlier version
    // negated it into a positive magnitude, which made a -7 dBm signal display as +7 dBm.
    const int rssiDbm = qBound(-127, _lastLinkStatistics.uplinkRssi1Dbm, 0);
    const uint8_t rssi = static_cast<uint8_t>(static_cast<int8_t>(rssiDbm));

    // remrssi is repurposed to carry Link Quality (0-100%) rather than a second RSSI - CRSF's
    // LQ has no home in RADIO_STATUS otherwise, and LQ is the more actionable number for a
    // pilot. VehicleLinkFactGroup unpacks it accordingly (see Vehicle::_handleRadioStatus).
    const uint8_t remrssi = static_cast<uint8_t>(qBound<int>(0, _lastLinkStatistics.uplinkLinkQuality, 100));

    // noise/remnoise are read by QGC as signed int8 too, so SNR (already signed dB) goes
    // straight through.
    const uint8_t noise = static_cast<uint8_t>(static_cast<int8_t>(qBound(-127, _lastLinkStatistics.uplinkSnrDb, 127)));

    mavlink_message_t msg;
    (void) mavlink_msg_radio_status_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &msg,
        rssi,
        remrssi,
        0,                  // txbuf - unknown
        noise,
        0,                  // remnoise - unknown (0, not 255: 255 reads as -1 dB when signed)
        0,                  // rxerrors - unknown
        0                   // fixed - unknown
    );
    _respondWithMavlinkMessage(msg);
}

void CRSFLink::_sendStatusText(const QString &text, quint8 severity)
{
    char mavText[MAVLINK_MSG_STATUSTEXT_FIELD_TEXT_LEN + 1] = {};
    qstrncpy(mavText, text.toUtf8().constData(), sizeof(mavText));

    mavlink_message_t msg;
    (void) mavlink_msg_statustext_pack_chan(
        kSystemId,
        kComponentId,
        mavlinkChannel(),
        &msg,
        severity,
        mavText,
        0,      // id - single-chunk message
        0       // chunk_seq
    );
    _respondWithMavlinkMessage(msg);
}
