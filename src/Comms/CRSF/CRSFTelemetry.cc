/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "CRSFTelemetry.h"

namespace {
// CRSF multi-byte fields are big-endian (network byte order).
quint16 be16(const uchar *p) { return quint16((p[0] << 8) | p[1]); }
qint16  sbe16(const uchar *p) { return qint16(be16(p)); }
quint32 be24(const uchar *p) { return quint32((p[0] << 16) | (p[1] << 8) | p[2]); }
qint32  sbe32(const uchar *p)
{
    return qint32((quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]));
}
} // namespace

bool CRSFGpsData::decode(const QByteArray &payload, CRSFGpsData &out)
{
    if (payload.size() != 15) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(payload.constData());
    out.latitudeDeg    = sbe32(p + 0) / 1e7;
    out.longitudeDeg   = sbe32(p + 4) / 1e7;
    out.groundSpeedKmh = be16(p + 8) / 10.0;
    out.headingDeg     = be16(p + 10) / 100.0;
    // CRSF encodes altitude with a +1000m offset so it can represent below-sea-level values
    // in an unsigned field.
    out.altitudeMeters = double(int(be16(p + 12)) - 1000);
    out.satellites     = static_cast<quint8>(payload.at(14));
    return true;
}

bool CRSFBatteryData::decode(const QByteArray &payload, CRSFBatteryData &out)
{
    if (payload.size() != 8) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(payload.constData());
    out.voltageVolts      = be16(p + 0) / 10.0;
    out.currentAmps        = be16(p + 2) / 10.0;
    out.capacityUsedMah    = be24(p + 4);
    out.remainingPercent   = static_cast<quint8>(payload.at(7));
    return true;
}

bool CRSFAttitudeData::decode(const QByteArray &payload, CRSFAttitudeData &out)
{
    if (payload.size() != 6) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(payload.constData());
    out.pitchRad = sbe16(p + 0) / 10000.0;
    out.rollRad  = sbe16(p + 2) / 10000.0;
    out.yawRad   = sbe16(p + 4) / 10000.0;
    return true;
}

bool CRSFLinkStatisticsData::decode(const QByteArray &payload, CRSFLinkStatisticsData &out)
{
    if (payload.size() != 10) {
        return false;
    }
    // IMPORTANT: the CRSF spec documents the RSSI bytes as an unsigned "dBm * -1" magnitude,
    // and Betaflight's reference decoder reads them that way (rssiDbm = -1 * uplink_RSSI_1).
    // ELRS does NOT do that - it writes a plain signed int8 dBm. Verified against raw frames
    // from an ELRS TX backpack: byte0 = 0xE8 reads as a perfectly sane -24 dBm when signed,
    // versus an impossible -232 dBm under the spec's magnitude reading. Every other field in
    // the same frame (ANT, RF mode, TX power index, downlink LQ/SNR) matched the radio's own
    // display exactly, so this is a value-encoding difference, not a misaligned frame.
    out.uplinkRssi1Dbm        = int(static_cast<qint8>(payload.at(0)));
    out.uplinkRssi2Dbm        = int(static_cast<qint8>(payload.at(1)));
    out.uplinkLinkQuality     = static_cast<quint8>(payload.at(2));
    out.uplinkSnrDb           = int(static_cast<qint8>(payload.at(3)));
    out.activeAntenna         = static_cast<quint8>(payload.at(4));
    out.rfMode                = static_cast<quint8>(payload.at(5));
    out.uplinkTxPowerEnum     = static_cast<quint8>(payload.at(6));
    out.downlinkRssiDbm       = int(static_cast<qint8>(payload.at(7)));
    out.downlinkLinkQuality   = static_cast<quint8>(payload.at(8));
    out.downlinkSnrDb         = int(static_cast<qint8>(payload.at(9)));
    return true;
}

bool CRSFVarioData::decode(const QByteArray &payload, CRSFVarioData &out)
{
    if (payload.size() != 2) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(payload.constData());
    out.verticalSpeedMs = sbe16(p) / 100.0; // wire units are cm/s
    return true;
}

bool CRSFBarometerAltitudeData::decode(const QByteArray &payload, CRSFBarometerAltitudeData &out)
{
    if (payload.size() < 2) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(payload.constData());
    const quint16 packed = be16(p);
    if (packed & 0x8000) {
        // Meters mode: low 15 bits are whole meters, no offset.
        out.altitudeMeters = double(packed & 0x7FFF);
    } else {
        // Decimeters mode: low 15 bits are decimeters, offset by +10000 (allows negative
        // altitudes down to -1000m to be represented in an otherwise-unsigned field).
        out.altitudeMeters = (int(packed) - 10000) / 10.0;
    }
    return true;
}

bool CRSFFlightModeData::decode(const QByteArray &payload, CRSFFlightModeData &out)
{
    if (payload.isEmpty()) {
        return false;
    }
    // Null-terminated ASCII string - find the terminator (if the sender omitted it, or it got
    // truncated, just use the whole payload rather than failing outright).
    int nullIndex = payload.indexOf('\0');
    const QByteArray text = (nullIndex >= 0) ? payload.left(nullIndex) : payload;
    out.flightMode = QString::fromLatin1(text).trimmed();
    return !out.flightMode.isEmpty();
}
