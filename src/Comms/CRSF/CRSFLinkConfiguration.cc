/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "CRSFLinkConfiguration.h"

CRSFLinkConfiguration::CRSFLinkConfiguration(const QString &name, QObject *parent)
    : LinkConfiguration(name, parent)
{
}

CRSFLinkConfiguration::CRSFLinkConfiguration(const CRSFLinkConfiguration *copy, QObject *parent)
    : LinkConfiguration(copy, parent)
{
    Q_ASSERT(copy);
    CRSFLinkConfiguration::copyFrom(copy);
}

void CRSFLinkConfiguration::copyFrom(const LinkConfiguration *source)
{
    Q_ASSERT(source);
    LinkConfiguration::copyFrom(source);

    const CRSFLinkConfiguration *const crsfSource = qobject_cast<const CRSFLinkConfiguration *>(source);
    Q_ASSERT(crsfSource);

    setTransportType(crsfSource->transportType());
    setPortName(crsfSource->portName());
    setBaud(crsfSource->baud());
    setUdpListenPort(crsfSource->udpListenPort());
}

void CRSFLinkConfiguration::loadSettings(QSettings &settings, const QString &root)
{
    settings.beginGroup(root);

    setTransportType(static_cast<TransportType>(settings.value("transportType", static_cast<int>(_transportType)).toInt()));
    setPortName(settings.value("portName", _portName).toString());
    setBaud(settings.value("baud", _baud).toInt());
    setUdpListenPort(static_cast<quint16>(settings.value("udpListenPort", _udpListenPort).toUInt()));

    settings.endGroup();
}

void CRSFLinkConfiguration::saveSettings(QSettings &settings, const QString &root) const
{
    settings.beginGroup(root);

    settings.setValue("transportType", static_cast<int>(_transportType));
    settings.setValue("portName", _portName);
    settings.setValue("baud", _baud);
    settings.setValue("udpListenPort", _udpListenPort);

    settings.endGroup();
}

void CRSFLinkConfiguration::setTransportType(TransportType transportType)
{
    if (transportType != _transportType) {
        _transportType = transportType;
        emit transportTypeChanged();
    }
}

void CRSFLinkConfiguration::setPortName(const QString &portName)
{
    if (portName != _portName) {
        _portName = portName;
        emit portNameChanged();
    }
}

void CRSFLinkConfiguration::setBaud(qint32 baud)
{
    if (baud != _baud) {
        _baud = baud;
        emit baudChanged();
    }
}

void CRSFLinkConfiguration::setUdpListenPort(quint16 port)
{
    if (port != _udpListenPort) {
        _udpListenPort = port;
        emit udpListenPortChanged();
    }
}
