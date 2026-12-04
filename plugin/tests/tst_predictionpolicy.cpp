// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
//
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include <QtTest>
#include "predictionpolicy.h"
class PolicyObject : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap swipePredictionPolicy MEMBER data NOTIFY swipePredictionPolicyChanged)
public:
    QVariantMap data;
signals:
    void swipePredictionPolicyChanged();
};
class PredictionPolicyTest : public QObject {
    Q_OBJECT
private slots:
    void absentOrMalformedFailsClosed() {
        QVERIFY(!readPredictionPolicy(nullptr).completionAllowed);
        QObject object; QVERIFY(!readPredictionPolicy(&object).completionAllowed);
        PolicyObject bridge;
        bridge.data = {{"version",1},{"contextId",quint64(4)},{"revision",quint64(7)},
            {"contentTypeReceived",true},{"purpose",0},{"completionAllowed",true},{"syntheticNoPredictiveText",true}};
        auto p = readPredictionPolicy(&bridge); QCOMPARE(p.version,1); QVERIFY(p.completionAllowed);
        bridge.data["completionAllowed"] = QStringLiteral("false");
        QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);
        bridge.data.remove("purpose"); QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);
    }

    // TEMP (test build): the opt-in override only lifts a missing COMPLETION hint and must keep every safety veto.
    void completionVetoOverrideIsOptInAndKeepsTheSensitiveVeto()
    {
        PolicyObject bridge;
        bridge.data = {{"version",1},{"contextId",quint64(4)},{"revision",quint64(7)},
            {"contentTypeReceived",true},{"purpose",0},{"rawHints",uint(0)},
            {"completionAllowed",false},{"syntheticNoPredictiveText",true}};
        qunsetenv("SWIPEKB_IGNORE_COMPLETION_VETO");
        QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);

        qputenv("SWIPEKB_IGNORE_COMPLETION_VETO", "1");
        QVERIFY(readPredictionPolicy(&bridge).completionAllowed);

        bridge.data["rawHints"] = uint(0x40);   // HIDDEN_TEXT stays a veto
        QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);
        bridge.data["rawHints"] = uint(0x80);   // SENSITIVE_DATA stays a veto
        QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);
        bridge.data["rawHints"] = uint(0x2);    // spellcheck only: no hidden/sensitive bit
        QVERIFY(readPredictionPolicy(&bridge).completionAllowed);

        bridge.data["contentTypeReceived"] = false;
        QVERIFY(!readPredictionPolicy(&bridge).completionAllowed);

        qunsetenv("SWIPEKB_IGNORE_COMPLETION_VETO");
    }
};
QTEST_GUILESS_MAIN(PredictionPolicyTest)
#include "tst_predictionpolicy.moc"
