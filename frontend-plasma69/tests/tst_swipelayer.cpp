// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

// Issue #27 on Plasma 6.9: the real SwipeLayer.qml, driven with real touch events over fake keys, with a fake controller
// that cannot swipe. A clear swipe (3+ different letter keys) shows a display-only note and drops the first key's press;
// a tap and a drifting tap show nothing and are left to KDE.
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

class FakeController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(bool fieldAllowsSwipe READ fieldAllowsSwipe NOTIFY stateChanged)
    Q_PROPERTY(bool undoArmed READ undoArmed NOTIFY stateChanged)
    Q_PROPERTY(bool autoSpaceArmed READ autoSpaceArmed NOTIFY stateChanged)
    Q_PROPERTY(QStringList candidates READ candidates NOTIFY candidatesChanged)
public:
    bool applicable = true;
    QStringList lastIds;
    bool ready() const { return false; }
    bool fieldAllowsSwipe() const { return false; }
    bool undoArmed() const { return false; }
    bool autoSpaceArmed() const { return false; }
    QStringList candidates() const { return {}; }
    Q_INVOKABLE bool languageNoteApplicable() const { return applicable; }
    Q_INVOKABLE QString languageNote(const QStringList &ids) { lastIds = ids; return QStringLiteral("NOTE-TEXT"); }
    Q_INVOKABLE bool readyForKeys(const QVariantList &) const { return false; }
    Q_INVOKABLE int beginSwipe() { return -1; }
    Q_INVOKABLE void finishSwipe(const QVariantList &, const QVariantList &, int) {}
    Q_INVOKABLE void keyPressed(int, const QString &) {}
    Q_INVOKABLE void keyClicked(int, const QString &) {}
    Q_INVOKABLE void claimedKey(int, const QString &) {}
    Q_INVOKABLE void slideCursor(int) {}
Q_SIGNALS:
    void readyChanged();
    void stateChanged();
    void candidatesChanged();
    void gestureInvalidated();
};

class SwipeLayerTest : public QObject
{
    Q_OBJECT
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QObject> root, layer;
    FakeController controller;
    QPointingDevice *touch = nullptr;

    // 40 x 50 px letter keys, rows "qwertyuiop" / "asdfghjkl". Each key has a touch area like KDE's, which counts a cancel.
    bool build()
    {
        engine.addImportPath(QStringLiteral(SWIPEKB_QML_DIR));
        QQmlComponent fixture(&engine);
        fixture.setData(R"(
            import QtQuick
            Item { width: 800; height: 160
                property alias layout: layout
                property alias keyboard: keyboard
                property int cancels: 0
                Item { id: keyboard; property string layoutType: "main"; property var keyboardController: ({ activeLayoutIds: ["org.kde.plasma.keyboard.it_IT/mobile-qwerty", "org.kde.plasma.keyboard.de_DE/mobile-qwertz"] }); property var alternativeKeys: ({active: false}) }
                property int stripTaps: 0
                Item { id: layout; y: 60; width: 800; height: 100
                    // Stand-in for OpenSwipe's suggestion row (zero height = not shown). Its cell is tappable, like the real one.
                    Item { id: strip; objectName: "swipeSuggestionStrip"; y: -60; width: 800; height: 0
                        property alias cell: cell
                        MouseArea { id: cell; anchors.fill: parent; onClicked: keyboard.parent.stripTaps++ } }
                    Repeater { model: 19
                        delegate: Item { id: k; required property int index
                            readonly property string rows: "qwertyuiopasdfghjkl"
                            property int key: 0x41; property string text: rows[index]; property string commitText: rows[index]
                            property bool pressedVisual: false
                            signal clicked()
                            x: (index < 10 ? index : index - 10) * 40; y: index < 10 ? 0 : 50; width: 40; height: 50
                            MultiPointTouchArea { anchors.fill: parent; signal pressStarted(); property Item keyItem: k
                                onCanceled: root_cancel() ; function root_cancel() { k.parent.parent.cancels++ } } } }
                }
            }
        )", QUrl());
        root.reset(fixture.create());
        if (!root) { qWarning() << fixture.errorString(); return false; }
        auto *item = qobject_cast<QQuickItem *>(root.get());
        window.resize(800, 160); item->setParentItem(window.contentItem());
        window.show(); window.requestActivate();
        if (!QTest::qWaitForWindowExposed(&window)) return false;
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport SwipeKeyboard69\nSwipeLayer { }", QUrl());
        layer.reset(comp.createWithInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                                      {"layoutItem", root->property("layout")}, {"keyboard", root->property("keyboard")}}));
        if (!layer) { qWarning() << comp.errorString(); return false; }
        qobject_cast<QQuickItem *>(layer.get())->setParentItem(item);
        touch = QTest::createTouchDevice();
        return true;
    }
    QQuickItem *note() const { return layer->findChild<QQuickItem *>("swipeLanguageNote"); }
    bool noteVisible() const { auto *n = note(); return n && n->isVisible(); }
    int cancels() const { return root->property("cancels").toInt(); }
    // The centre of letter key `col` in row `row` (the keys start 60 px down).
    static QPoint at(int row, int col) { return QPoint(col * 40 + 20, 60 + row * 50 + 25); }
    void press(QPoint p) { QTest::touchEvent(&window, touch).press(0, p, &window); }
    void move(QPoint p) { QTest::touchEvent(&window, touch).move(0, p, &window); }
    void lift(QPoint p) { QTest::touchEvent(&window, touch).release(0, p, &window); QTest::qWait(25); }
    void dragTo(QPoint from, QPoint to)
    {
        const int n = qMax(1, int(QLineF(from, to).length() / 4));
        for (int i = 1; i <= n; ++i) move(QPoint(from.x() + (to.x() - from.x()) * i / n, from.y() + (to.y() - from.y()) * i / n));
        QTest::qWait(25);
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(build()); }
    void init() { controller.applicable = true; controller.lastIds.clear(); QMetaObject::invokeMethod(layer.get(), "hideNote"); }

    void aTapShowsNothing()
    {
        press(at(1, 3)); lift(at(1, 3));
        QVERIFY(!noteVisible());
        QCOMPARE(cancels(), 0);
    }
    void aDriftingTapShowsNothingAndKeepsKdesPress()
    {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 4)); lift(at(1, 4));     // two different keys only
        QVERIFY(!noteVisible());
        QCOMPARE(cancels(), 0);
    }
    void aFingerJitteringAcrossThreeKeysWithoutMovingShowsNothing()
    {
        // Review finding 2: landing where four keys meet and wobbling over three of them is a tap, not a swipe.
        press(QPoint(159, 60 + 49)); move(QPoint(161, 60 + 49)); move(QPoint(161, 60 + 51)); move(QPoint(159, 60 + 51));
        QTest::qWait(25);
        lift(QPoint(159, 60 + 51));
        QVERIFY(!noteVisible());
        QCOMPARE(cancels(), 0);
    }
    void aClearSwipeShowsTheNoteAndDropsTheFirstKeysPress()
    {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QCOMPARE(note()->findChild<QQuickItem *>("swipeLanguageNoteText")->property("text").toString(), QStringLiteral("NOTE-TEXT"));
        QVERIFY(cancels() >= 1);                                          // KDE's key was told to forget the press
        // The enabled layouts were handed over, so the note can point at the globe key.
        QCOMPARE(controller.lastIds.size(), 2);
    }
    void theNoteNeverTakesInputOverKeysAndSwallowsTapsOverTheSuggestionRow()
    {
        // Over the keys (no suggestion row): touches pass through, as before.
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QVERIFY(!note()->isEnabled());
        // Over a real suggestion row: the note must catch the tap itself; a tap must never reach a hidden suggestion.
        QMetaObject::invokeMethod(layer.get(), "hideNote");
        auto *strip = root->findChild<QQuickItem *>("swipeSuggestionStrip");
        strip->setHeight(60);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QCOMPARE(note()->y(), 0.0);
        QVERIFY(note()->isEnabled());
        press(QPoint(400, 20)); lift(QPoint(400, 20));
        QCOMPARE(root->property("stripTaps").toInt(), 0);   // the hidden suggestion never saw the tap
        QVERIFY(!noteVisible());                            // and the tap dismissed the note
        press(QPoint(400, 20)); lift(QPoint(400, 20));
        QCOMPARE(root->property("stripTaps").toInt(), 1);   // with the note gone the row works as always
        strip->setHeight(0);
    }
    void newSuggestionsRemoveTheNoteCoveringThem()
    {
        auto *strip = root->findChild<QQuickItem *>("swipeSuggestionStrip");
        strip->setHeight(60);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        Q_EMIT controller.candidatesChanged();
        QVERIFY(!noteVisible());
        strip->setHeight(0);
    }
    void theNoteGoesAwayOnTheNextPressAndByItself()
    {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        press(at(0, 1)); lift(at(0, 1));
        QVERIFY(!noteVisible());
        layer->setProperty("languageNoteMs", 80);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!noteVisible(), 2000);
        layer->setProperty("languageNoteMs", 6000);
    }
    void nothingHappensWhenTheNoteDoesNotApply()
    {
        controller.applicable = false;   // password field, missing pack, another script...
        const int before = cancels();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(!noteVisible());
        QCOMPARE(cancels(), before);
    }
};
QTEST_MAIN(SwipeLayerTest)
#include "tst_swipelayer.moc"
