// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
//
// SPDX-License-Identifier: MIT

#include "predictionpolicy.h"
#include <QVariant>
#include <QtGlobal>

PredictionPolicy readPredictionPolicy(const QObject *source, bool nativeStock, quint64 localEpoch)
{
    PredictionPolicy unavailable;
    unavailable.source = PredictionPolicySource::Unavailable;
    if (!source) return unavailable;
    // WHY property PRESENCE wins, even malformed/denied/unknown versions: native
    // history must never become a fallback around an explicit bridge veto.
    const bool bridgePresent = source->metaObject()->indexOfProperty("swipePredictionPolicy") >= 0
        || source->dynamicPropertyNames().contains("swipePredictionPolicy");
    if (!bridgePresent) {
        if (nativeStock && QByteArray(source->metaObject()->className()) == "InputListenerItem") {
            auto native = unavailable;
            native.source = PredictionPolicySource::OwnedHistory;
            native.revision = localEpoch; // local reset identity, NOT a Wayland context/revision
            return native;
        }
        return unavailable;
    }
    const auto value = source->property("swipePredictionPolicy");
    if (value.metaType() != QMetaType::fromType<QVariantMap>()) return unavailable;
    const auto map = value.toMap();
    // WHY strict types: QVariant("false").toBool() is true. Permission must not
    // be reconstructed from strings, missing properties or a lossy Qt hint.
    for (const auto *key : {"contentTypeReceived", "completionAllowed", "syntheticNoPredictiveText"})
        if (map.value(key).metaType() != QMetaType::fromType<bool>()) return unavailable;
    for (const auto *key : {"version", "purpose"})
        if (map.value(key).metaType() != QMetaType::fromType<int>()) return unavailable;
    for (const auto *key : {"contextId", "revision"})
        if (map.value(key).metaType() != QMetaType::fromType<qulonglong>()) return unavailable;
    PredictionPolicy policy{map.value("version").toInt(), map.value("contextId").toULongLong(), map.value("revision").toULongLong(),
        map.value("contentTypeReceived").toBool(), map.value("purpose").toInt(),
        map.value("completionAllowed").toBool(), map.value("syntheticNoPredictiveText").toBool()};
    // TEMP (test build, owner request): Chromium/Edge only reports the raw COMPLETION content hint when the page
    // allows autocomplete, so many web fields show no suggestions. SWIPEKB_IGNORE_COMPLETION_VETO=1 opts in, for a
    // test build only, to treating a missing COMPLETION bit as permission. It lifts nothing else: the field must
    // have a live context with a received content type, HIDDEN_TEXT/SENSITIVE_DATA (0xc0) stay a veto, and the
    // caller still applies every Qt deny hint (digits, URL, e-mail, hidden, sensitive, password). Default is off.
    if (!policy.completionAllowed && qEnvironmentVariable("SWIPEKB_IGNORE_COMPLETION_VETO") == QStringLiteral("1")
        && policy.contextId != 0 && policy.contentTypeReceived) {
        const auto raw = map.value("rawHints");
        if (raw.metaType().id() == QMetaType::UInt || raw.metaType().id() == QMetaType::Int)
            if (!(raw.toUInt() & 0xc0))
                policy.completionAllowed = true;
    }
    return policy;
}
