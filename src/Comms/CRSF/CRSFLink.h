/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QLoggingCategory>

#include "CRSFLinkConfiguration.h"
#include "CRSFParser.h"
#include "CRSFTelemetry.h"
#include "LinkInterface.h"
#include "MAVLinkLib.h"

// Qt 6.8+ supports SerialPort on Android, same as SerialLink.h
#if defined(Q_OS_ANDROID) && !defined(QGC_USE_QT_SERIAL_ON_ANDROID)
    #include "qserialport.h"
#else
    #include <QtSerialPort/QSerialPort>
#endif

class QUdpSocket;
class QTimer;

Q_DECLARE_LOGGING_CATEGORY(CRSFLinkLog)

/// A native CRSF (Crossfire/ExpressLRS) telemetry link. Reads raw CRSF bytes from either a
/// serial port or a UDP socket (per its CRSFLinkConfiguration::transportType()), decodes
/// telemetry frames via CRSFParser/CRSFTelemetry, and translates them into synthetic MAVLink
/// messages (HEARTBEAT, GPS_RAW_INT, GLOBAL_POSITION_INT, BATTERY_STATUS, ATTITUDE,
/// RADIO_STATUS, STATUSTEXT) fed into the normal bytesReceived() pipeline. This lets the rest
/// of QGC (map, compass, battery indicator, "Link" telemetry widget, etc.) work completely
/// unmodified, exactly as if a real MAVLink-speaking autopilot were connected.
class CRSFLink : public LinkInterface
{
    Q_OBJECT

public:
    explicit CRSFLink(SharedLinkConfigurationPtr &config, QObject *parent = nullptr);
    virtual ~CRSFLink();

    bool isConnected() const override;

public slots:
    void disconnect() override;

signals:
    void gpsUpdated(const CRSFGpsData &data);
    void batteryUpdated(const CRSFBatteryData &data);
    void attitudeUpdated(const CRSFAttitudeData &data);
    void linkStatisticsUpdated(const CRSFLinkStatisticsData &data);
    void varioUpdated(const CRSFVarioData &data);
    void barometerAltitudeUpdated(const CRSFBarometerAltitudeData &data);
    void flightModeUpdated(const CRSFFlightModeData &data);

private slots:
    void _onSerialReadyRead();
    void _onSerialErrorOccurred(QSerialPort::SerialPortError error);
    void _onUdpReadyRead();
    void _onFrameReceived(quint8 type, const QByteArray &payload);

    // MAVLink bridge - cache the latest decoded telemetry, and periodically synthesize it
    // into MAVLink messages (see _sendMavlinkBridgeMessages()).
    void _onGpsUpdated(const CRSFGpsData &data);
    void _onBatteryUpdated(const CRSFBatteryData &data);
    void _onAttitudeUpdated(const CRSFAttitudeData &data);
    void _onLinkStatisticsUpdated(const CRSFLinkStatisticsData &data);
    void _onVarioUpdated(const CRSFVarioData &data);
    void _onBarometerAltitudeUpdated(const CRSFBarometerAltitudeData &data);
    void _onFlightModeUpdated(const CRSFFlightModeData &data);
    void _sendMavlinkBridgeMessages();

private:
    bool _connect() override;
    void _writeBytes(const QByteArray &bytes) override;

    bool _connectSerial();
    bool _connectUdp();

    void _respondWithMavlinkMessage(const mavlink_message_t &msg);
    void _sendHeartbeat();
    void _sendGpsMessages();
    void _sendBatteryStatus();
    void _sendAttitude();
    void _sendRadioStatus();
    void _sendStatusText(const QString &text, quint8 severity = MAV_SEVERITY_INFO);

    const CRSFLinkConfiguration *_crsfConfig = nullptr;
    CRSFParser *_parser = nullptr;

    QSerialPort *_serialPort = nullptr;
    QUdpSocket *_udpSocket = nullptr;

    bool _isConnected = false;

    // Synthetic MAVLink identity for this link. There is no real autopilot to ask, so these
    // are fixed, arbitrary values - MAV_AUTOPILOT_GENERIC keeps QGC's generic firmware plugin
    // active (avoids assuming ArduPilot/PX4-specific message behavior we can't actually back
    // with real data).
    static constexpr quint8 kSystemId = 1;
    static constexpr quint8 kComponentId = MAV_COMP_ID_AUTOPILOT1;

    QTimer *_mavlinkBridgeTimer = nullptr;

    CRSFGpsData _lastGps;
    CRSFBatteryData _lastBattery;
    CRSFAttitudeData _lastAttitude;
    CRSFLinkStatisticsData _lastLinkStatistics;
    QString _lastFlightMode;
    double _lastVerticalSpeedMs = 0.0;
    double _lastBaroAltitudeMeters = 0.0;

    bool _hasGps = false;
    bool _hasBattery = false;
    bool _hasAttitude = false;
    bool _hasLinkStatistics = false;
    bool _hasBaroAltitude = false;
};
