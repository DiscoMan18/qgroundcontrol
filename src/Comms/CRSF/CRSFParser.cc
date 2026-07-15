/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "CRSFParser.h"
#include "QGCLoggingCategory.h"

QGC_LOGGING_CATEGORY(CRSFParserLog, "qgc.comms.crsf.crsfparser")

namespace {
// Device addresses that plausibly start a CRSF frame. 0xC8 (flight controller / broadcast)
// is by far the most common for telemetry frames, but some sources use the radio/receiver
// addresses instead - accept all of them as valid frame-start candidates so we don't
// needlessly resync on real frames just because of the address byte used.
constexpr quint8 kCrsfAddrFlightController = 0xC8;
constexpr quint8 kCrsfAddrRadioTransmitter  = 0xEA;
constexpr quint8 kCrsfAddrCrsfTransmitter   = 0xEE;
constexpr quint8 kCrsfAddrCrsfReceiver      = 0xEC;
} // namespace

CRSFParser::CRSFParser(QObject *parent)
    : QObject(parent)
{
}

quint8 CRSFParser::crc8(const char *data, int len)
{
    quint8 crc = 0;
    for (int i = 0; i < len; ++i) {
        crc ^= static_cast<quint8>(data[i]);
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 0x80) ? static_cast<quint8>((crc << 1) ^ 0xD5) : static_cast<quint8>(crc << 1);
        }
    }
    return crc;
}

bool CRSFParser::_isPlausibleAddress(quint8 b)
{
    return (b == kCrsfAddrFlightController) || (b == kCrsfAddrRadioTransmitter) ||
           (b == kCrsfAddrCrsfTransmitter) || (b == kCrsfAddrCrsfReceiver);
}

void CRSFParser::addData(const QByteArray &bytes)
{
    _buffer.append(bytes);
    _tryParse();
}

void CRSFParser::_tryParse()
{
    for (;;) {
        while (!_buffer.isEmpty() && !_isPlausibleAddress(static_cast<quint8>(_buffer.at(0)))) {
            _buffer.remove(0, 1);
            ++_bytesDropped;
        }
        if (_buffer.size() < 2) {
            return; // need at least addr + length byte
        }

        const quint8 length = static_cast<quint8>(_buffer.at(1)); // type + payload + crc
        if (length < kMinFrameLength || length > kMaxFrameLength) {
            // Not a real frame at this offset (or corrupt) - resync by one byte and retry.
            _buffer.remove(0, 1);
            ++_bytesDropped;
            continue;
        }

        const int totalFrameSize = 2 + length; // addr + len + (type + payload + crc)
        if (_buffer.size() < totalFrameSize) {
            return; // wait for more bytes
        }

        const quint8 type = static_cast<quint8>(_buffer.at(2));
        const quint8 receivedCrc = static_cast<quint8>(_buffer.at(totalFrameSize - 1));
        const quint8 computedCrc = crc8(_buffer.constData() + 2, length - 1); // type + payload

        if (receivedCrc != computedCrc) {
            qCDebug(CRSFParserLog) << "CRC mismatch, resyncing - type:" << Qt::hex << type;
            _buffer.remove(0, 1);
            ++_bytesDropped;
            continue;
        }

        const QByteArray payload = _buffer.mid(3, totalFrameSize - 4); // strip addr, len, type, crc
        emit frameReceived(type, payload);

        _buffer.remove(0, totalFrameSize);
    }
}
