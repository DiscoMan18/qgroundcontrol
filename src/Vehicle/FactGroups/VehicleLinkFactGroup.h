/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include "FactGroup.h"

/// Exposes RADIO_STATUS-derived RC link statistics (RSSI, Link Quality, SNR, tx buffer)
/// as selectable Facts, so they can be shown in the customizable telemetry value widgets
/// (e.g. the instrument panel next to the compass on the Fly view).
///
/// RADIO_STATUS only has 4 generic numeric fields (rssi, remrssi, noise, remnoise) - there
/// is no standard MAVLink field dedicated to "Link Quality". Many CRSF/ELRS-to-MAVLink
/// bridges (including this one) therefore repurpose "remrssi" to carry LQ (0-100%) instead
/// of a second RSSI value. The mapping used here is:
///   rssi     -> RADIO_STATUS.rssi     (local/downlink RSSI, dBm)
///   lq       -> RADIO_STATUS.remrssi  (link quality, 0-100%)
///   snr      -> RADIO_STATUS.noise    (signal-to-noise ratio, dB)
///   txBuffer -> RADIO_STATUS.txbuf    (tx buffer fill, %)
class VehicleLinkFactGroup : public FactGroup
{
    Q_OBJECT

    Q_PROPERTY(Fact *rssi        READ rssi        CONSTANT)
    Q_PROPERTY(Fact *lq          READ lq          CONSTANT)
    Q_PROPERTY(Fact *snr         READ snr         CONSTANT)
    Q_PROPERTY(Fact *txBuffer    READ txBuffer    CONSTANT)

public:
    explicit VehicleLinkFactGroup(QObject *parent = nullptr);

    Fact *rssi        () { return &_rssiFact; }
    Fact *lq           () { return &_lqFact; }
    Fact *snr          () { return &_snrFact; }
    Fact *txBuffer     () { return &_txBufferFact; }

    /// Called by Vehicle::_handleRadioStatus with the already-decoded RADIO_STATUS values.
    void updateFromRadioStatus(int rssiDbm, int lqPercent, int snrDb, int txBufPercent);

private:
    Fact _rssiFact      = Fact(0, QStringLiteral("rssi"),     FactMetaData::valueTypeInt32);
    Fact _lqFact        = Fact(0, QStringLiteral("lq"),       FactMetaData::valueTypeInt32);
    Fact _snrFact       = Fact(0, QStringLiteral("snr"),      FactMetaData::valueTypeInt32);
    Fact _txBufferFact  = Fact(0, QStringLiteral("txBuffer"), FactMetaData::valueTypeInt32);
};
