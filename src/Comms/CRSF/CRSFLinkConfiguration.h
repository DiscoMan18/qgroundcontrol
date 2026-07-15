/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include "LinkConfiguration.h"

/// Settings for a native CRSF (Crossfire/ExpressLRS) telemetry link. Unlike the other link
/// types, this does not carry MAVLink directly - it decodes raw CRSF telemetry frames (see
/// CRSFParser/CRSFTelemetry) and synthesizes MAVLink messages internally so the rest of QGC
/// (map, compass, battery indicator, etc.) works unmodified.
///
/// Two transports are supported:
///   Serial: a local serial port (e.g. "ttyS1") carrying a raw CRSF byte stream.
///   Udp:    a UDP socket receiving raw CRSF frames as datagram payloads (e.g. from an ELRS
///           backpack/PortaPack broadcasting telemetry over Wi-Fi).
class CRSFLinkConfiguration : public LinkConfiguration
{
    Q_OBJECT

    Q_PROPERTY(TransportType transportType READ transportType WRITE setTransportType NOTIFY transportTypeChanged)
    Q_PROPERTY(QString       portName      READ portName      WRITE setPortName      NOTIFY portNameChanged)
    Q_PROPERTY(qint32        baud          READ baud          WRITE setBaud          NOTIFY baudChanged)
    Q_PROPERTY(quint16       udpListenPort READ udpListenPort WRITE setUdpListenPort NOTIFY udpListenPortChanged)

public:
    enum TransportType {
        Serial,
        Udp,
    };
    Q_ENUM(TransportType)

    explicit CRSFLinkConfiguration(const QString &name, QObject *parent = nullptr);
    explicit CRSFLinkConfiguration(const CRSFLinkConfiguration *copy, QObject *parent = nullptr);
    virtual ~CRSFLinkConfiguration() = default;

    LinkType type() const override { return LinkConfiguration::TypeCRSF; }
    void copyFrom(const LinkConfiguration *source) override;
    void loadSettings(QSettings &settings, const QString &root) override;
    void saveSettings(QSettings &settings, const QString &root) const override;
    QString settingsURL() const override { return QStringLiteral("CRSFSettings.qml"); }
    QString settingsTitle() const override { return tr("CRSF Telemetry Link Settings"); }

    TransportType transportType() const { return _transportType; }
    void setTransportType(TransportType transportType);

    /// For Serial transport: the serial port name (e.g. "ttyS1", not a full /dev/ path).
    QString portName() const { return _portName; }
    void setPortName(const QString &portName);

    /// For Serial transport: baud rate. AX12 relay default is 460800.
    qint32 baud() const { return _baud; }
    void setBaud(qint32 baud);

    /// For Udp transport: local port to listen on for incoming CRSF datagrams.
    quint16 udpListenPort() const { return _udpListenPort; }
    void setUdpListenPort(quint16 port);

signals:
    void transportTypeChanged();
    void portNameChanged();
    void baudChanged();
    void udpListenPortChanged();

private:
    TransportType _transportType = Serial;
    QString _portName = QStringLiteral("ttyS1");
    qint32 _baud = 460800;
    /// The port the ELRS TX backpack actually broadcasts CRSF telemetry to (confirmed against
    /// real hardware). Note this is also the standard MAVLink GCS port - the backpack reuses it
    /// for the CRSF-over-UDP forwarding added in Backpack PR #211, so this is not a mistake.
    /// The previous default (14551) was an arbitrary pick: the link would connect happily and
    /// then sit there receiving nothing at all.
    quint16 _udpListenPort = 14550;
};
