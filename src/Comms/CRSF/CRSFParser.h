/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(CRSFParserLog)

/// Parses a raw CRSF (Crossfire/ExpressLRS) byte stream into individual, CRC-validated
/// frames. This class is purely about the framing/CRC layer - it knows nothing about serial
/// ports, UDP sockets, or what any particular frame type's payload means. Feed it bytes as
/// they arrive (from any transport) via addData(), and it emits frameReceived() for each
/// valid frame found.
///
/// Frame layout (see the CRSF protocol specification):
///   [addr][len][type][payload...][crc8]
///     addr:  device address / sync byte (0xC8 for flight controller broadcast, but other
///            addresses such as 0xEA/0xEE/0xEC are also seen depending on the source device)
///     len:   number of bytes following, i.e. sizeof(type) + sizeof(payload) + sizeof(crc8)
///     crc8:  CRC-8/DVB-S2 (polynomial 0xD5) over [type][payload...]
class CRSFParser : public QObject
{
    Q_OBJECT

public:
    explicit CRSFParser(QObject *parent = nullptr);

    /// Feed newly-received bytes (from serial, UDP, or any other transport) into the parser.
    /// Complete, CRC-valid frames found in the accumulated buffer are emitted synchronously
    /// via frameReceived() before this call returns.
    void addData(const QByteArray &bytes);

    /// Total number of bytes that had to be discarded while resynchronizing (garbage,
    /// truncated frames, or CRC failures). Not fatal - just useful for diagnosing a noisy
    /// link - exposed mainly for future telemetry/debugging, not required for normal use.
    quint64 bytesDropped() const { return _bytesDropped; }

    /// Standalone CRC-8/DVB-S2 (poly 0xD5), matching the official CRSF spec reference table.
    static quint8 crc8(const char *data, int len);

signals:
    /// Emitted once per successfully parsed, CRC-valid frame.
    ///     @param type     CRSF frame type byte (e.g. 0x02 GPS, 0x08 Battery, 0x14 Link
    ///                     Statistics, 0x1E Attitude - see CRSFTelemetry.h for decoders)
    ///     @param payload  Frame payload only (address, length, type, and CRC already
    ///                     stripped)
    void frameReceived(quint8 type, const QByteArray &payload);

private:
    void _tryParse();
    static bool _isPlausibleAddress(quint8 b);

    QByteArray _buffer;
    quint64 _bytesDropped = 0;

    static constexpr int kMinFrameLength = 2;  ///< type + crc, empty payload
    static constexpr int kMaxFrameLength = 62; ///< CRSF_MAX_PAYLOAD_LEN-ish sanity bound
};
