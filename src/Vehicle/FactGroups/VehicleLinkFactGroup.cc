/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "VehicleLinkFactGroup.h"

VehicleLinkFactGroup::VehicleLinkFactGroup(QObject *parent)
    : FactGroup(1000, QStringLiteral(":/json/Vehicle/LinkFact.json"), parent)
{
    _addFact(&_rssiFact);
    _addFact(&_lqFact);
    _addFact(&_snrFact);
    _addFact(&_txBufferFact);

    _rssiFact.setRawValue(qQNaN());
    _lqFact.setRawValue(qQNaN());
    _snrFact.setRawValue(qQNaN());
    _txBufferFact.setRawValue(qQNaN());
}

void VehicleLinkFactGroup::updateFromRadioStatus(int rssiDbm, int lqPercent, int snrDb, int txBufPercent)
{
    _rssiFact.setRawValue(rssiDbm);
    _lqFact.setRawValue(lqPercent);
    _snrFact.setRawValue(snrDb);
    _txBufferFact.setRawValue(txBufPercent);

    _setTelemetryAvailable(true);
}
