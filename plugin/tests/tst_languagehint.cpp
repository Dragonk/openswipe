// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
//
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

// Issue #27: in a language that cannot swipe, a clear swipe shows a note and drops the stray stock letter; a tap, a
// drifting tap and a swipe-capable language never see anything. Driven through real touch events like the spacebar test.
#include <QtTest>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtVirtualKeyboard/QVirtualKeyboardAbstractInputMethod>
#include <QtVirtualKeyboard/QVirtualKeyboardInputContext>
#include <QtVirtualKeyboard/QVirtualKeyboardInputEngine>
#include <memory>

// Stand-in input method: cannot swipe (isReady false) and says whether the note applies. Records typed keys.
class NoSwipeMethod : public QVirtualKeyboardAbstractInputMethod {
    Q_OBJECT
public:
    bool applicable = true;
    QStringList lastLocales;
    QList<int> keys;
    QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &) override { return {QVirtualKeyboardInputEngine::InputMode::Latin}; }
    bool setInputMode(const QString &, QVirtualKeyboardInputEngine::InputMode) override { return true; }
    bool setTextCase(QVirtualKeyboardInputEngine::TextCase) override { return true; }
    bool keyEvent(Qt::Key key, const QString &, Qt::KeyboardModifiers) override { keys.append(key); return false; }
    bool ready = false;
    Q_INVOKABLE bool isReady() const { return ready; }
    Q_INVOKABLE bool isReadyForLayout(const QVariantList &) const { return false; }
    Q_INVOKABLE void finishSwipe(const QVariantList &, const QVariantList &, int) {}
    Q_INVOKABLE bool languageNoteApplicable() const { return applicable; }
    Q_INVOKABLE QString languageNote(const QStringList &locales) { lastLocales = locales; return QStringLiteral("NOTE-TEXT"); }
};

class LanguageHintTest : public QObject {
    Q_OBJECT
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QObject> root, layer;
    QVirtualKeyboardInputContext *ic = nullptr;
    NoSwipeMethod method;
    QPointingDevice *touch = nullptr;
    // 40 px wide keys, rows 50 px high: row 0 is "qwertyuiop", row 1 "asdfghjkl".
    bool build() {
        QQmlComponent fixture(&engine);
        fixture.setData(R"(
            import QtQuick
            import QtQuick.VirtualKeyboard
            import QtQuick.VirtualKeyboard.Settings
            Item { width: 800; height: 260
                property var context: InputContext
                // WHY these two: the real Keyboard item has alternativeKeys (the layer finds its host through it) and owns
                // a "wordCandidateView" list; the note is placed over that list when it has height.
                property var alternativeKeys: ({active: false})
                property real barHeight: 40
                property alias editor: editor
                property alias bar: bar
                function activeNow() { return VirtualKeyboardSettings.activeLocales.length > 0
                    ? VirtualKeyboardSettings.activeLocales : VirtualKeyboardSettings.availableLocales }
                ListView { id: bar; objectName: "wordCandidateView"; y: 220; width: 800; height: parent.barHeight }
                TextInput { id: editor; x: 0; y: 230; width: 10; height: 10; focus: true }
                property alias touch: touch
                property alias layout: layout
                property int resets: 0
                // A stand-in guess under the bar: a tap that reaches it would type a word. The note must never let that happen.
                property int guessTaps: 0
                MouseArea { objectName: "hiddenGuess"; x: 0; y: 220; width: 800; height: parent.barHeight; onClicked: parent.guessTaps++ }
                Item { id: layout; width: 800; height: 220
                    Repeater { model: 26
                        delegate: Item { required property int index
                            readonly property string rows: "qwertyuiopasdfghjklzxcvbnm"
                            property int key: 0x41; property string text: rows[index]
                            x: (index < 10 ? index : index < 19 ? index - 10 : index - 19) * 40
                            y: index < 10 ? 0 : index < 19 ? 50 : 100; width: 40; height: 50 } }
                    // Non-letter keys of the bottom row: Space, Backspace, Shift (none can start a swipe).
                    Item { x: 300; y: 150; width: 200; height: 50; property int key: Qt.Key_Space; property string text: " " }
                    Item { x: 600; y: 150; width: 100; height: 50; property int key: Qt.Key_Backspace; property string text: "" }
                    Item { x: 700; y: 150; width: 100; height: 50; property int key: Qt.Key_Shift; property string text: "" }
                }
                MultiPointTouchArea { id: touch; anchors.fill: layout
                    property bool down: false
                    function keyOnPoint(px, py) { return layout.childAt(px, py) }
                    // Qt's stock behaviour, imitated: the key under the finger is typed on release unless reset() dropped it.
                    function reset() { down = false; parent.resets++ }
                    onPressed: (pts) => { down = true }
                    onReleased: (pts) => { if (down) InputContext.inputEngine.virtualKeyClick(Qt.Key_A, "a", 0); down = false }
                }
            }
        )", QUrl());
        root.reset(fixture.create());
        if (!root) { qWarning() << fixture.errorString(); return false; }
        auto *item = qobject_cast<QQuickItem *>(root.get());
        window.resize(800, 260); item->setParentItem(window.contentItem());
        window.show(); window.requestActivate();
        if (!QTest::qWaitForWindowExposed(&window)) return false;
        ic = qvariant_cast<QVirtualKeyboardInputContext *>(root->property("context"));
        ic->inputEngine()->setInputMethod(&method);
        QQmlComponent capture(&engine, QUrl::fromLocalFile(QStringLiteral(SWIPEKB_CAPTURE_SOURCE)));
        layer.reset(capture.createWithInitialProperties({{"layoutItem", root->property("layout")}, {"touchArea", root->property("touch")}}));
        if (!layer) { qWarning() << capture.errorString(); return false; }
        touch = QTest::createTouchDevice();
        return true;
    }
    QQuickItem *note() const { return layer->findChild<QQuickItem *>("swipeLanguageNote", Qt::FindChildrenRecursively)
                                  ?: window.contentItem()->findChild<QQuickItem *>("swipeLanguageNote"); }
    bool noteVisible() const { auto *n = note(); return n && n->isVisible(); }
    bool hintWatching() const { return layer->property("hintId").toInt() != -1; }
    int resets() const { return root->property("resets").toInt(); }
    // The centre of letter key `col` in row `row`.
    static QPoint at(int row, int col) { return QPoint(col * 40 + 20, row * 50 + 25); }
    void press(QPoint p) { QTest::touchEvent(&window, touch).press(0, p, &window); }
    void move(QPoint p) { QTest::touchEvent(&window, touch).move(0, p, &window); }
    void lift(QPoint p) { QTest::touchEvent(&window, touch).release(0, p, &window); QTest::qWait(25); }
    // Moves in 4 px strides so every key on the way is really touched.
    void dragTo(QPoint from, QPoint to) {
        const int n = qMax(1, int(QLineF(from, to).length() / 4));
        for (int i = 1; i <= n; ++i) move(QPoint(from.x() + (to.x() - from.x()) * i / n, from.y() + (to.y() - from.y()) * i / n));
        QTest::qWait(25);
    }
private slots:
    void init() { method.keys.clear(); method.applicable = true; method.lastLocales.clear(); QMetaObject::invokeMethod(layer ? layer.get() : nullptr, "hideLanguageNote"); }
    void initTestCase() { QVERIFY(build()); }
    void cleanupTestCase() { ic->inputEngine()->setInputMethod(nullptr); }

    void aTapTypesItsLetterAndShowsNothing() {
        const int before = resets();
        press(at(1, 3)); lift(at(1, 3));
        QCOMPARE(method.keys.size(), 1);
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
    }
    void aDriftingTapStillTypesItsLetterAndShowsNothing() {
        const int before = resets();
        // Slides off its key onto one neighbour: 2 different keys, below the 3-key bar for "a swipe".
        press(at(1, 3)); dragTo(at(1, 3), at(1, 4)); lift(at(1, 4));
        QCOMPARE(method.keys.size(), 1);
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
    }
    void aClearSwipeShowsTheNoteAndDropsTheStrayLetter() {
        const int before = resets();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QCOMPARE(method.keys.size(), 0);                    // the stray letter was not typed
        QCOMPARE(resets(), before + 1);                     // Qt's hold on the key dropped exactly once
        QCOMPARE(int(ic->inputEngine()->activeKey()), int(Qt::Key_unknown));
        QVERIFY(noteVisible());
        QCOMPARE(note()->findChild<QQuickItem *>("swipeLanguageNoteText")->property("text").toString(), QString("NOTE-TEXT"));
    }
    void theNoteNeverTypesItsWordsAndOverTheGuessBarSwallowsTaps() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QCOMPARE(note()->y(), 220.0);                       // over the guess bar
        QVERIFY(note()->isEnabled());                       // it catches the tap itself...
        QVERIFY(note()->acceptedMouseButtons() == Qt::NoButton);   // ...through its own catcher, never as a guess
        const int typed = method.keys.size();
        // Review finding: a tap on the note used to fall onto a HIDDEN guess underneath and insert a word nobody could see.
        const QPoint onNote(400, 240);
        press(onNote); lift(onNote);
        QCOMPARE(root->property("guessTaps").toInt(), 0);   // the hidden guess never saw the tap
        QCOMPARE(method.keys.size(), typed);                // and nothing was typed
        QVERIFY(!noteVisible());                            // the tap dismissed the note
    }
    void aTapOutsideTheNoteStillReachesTheGuessBar() {
        // The swallow is only while the note is up: once it is gone the bar works as always.
        QVERIFY(!noteVisible());
        const int before = root->property("guessTaps").toInt();
        press(QPoint(400, 240)); lift(QPoint(400, 240));
        QCOMPARE(root->property("guessTaps").toInt(), before + 1);
    }
    void aChangingGuessListRemovesTheNoteCoveringIt() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QObject *bar = root->property("bar").value<QObject *>();
        bar->setProperty("model", 3);                       // the candidate list changes (count 0 -> 3)
        QTRY_VERIFY_WITH_TIMEOUT(!noteVisible(), 1000);
        bar->setProperty("model", 0);
    }
    void overTheKeysTheNoteIgnoresTouchesSoTheyReachTheKeys() {
        root->setProperty("barHeight", 0);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QCOMPARE(note()->y(), 0.0);
        QVERIFY(!note()->isEnabled());                      // today's behaviour: touches pass through to the keys
        const int before = method.keys.size();
        press(at(0, 1)); lift(at(0, 1));                    // a tap at the top row, where the note is drawn
        QVERIFY(!noteVisible());                            // dismissed by the touch area as before
        QCOMPARE(method.keys.size(), before + 1);           // and that key typed
        root->setProperty("barHeight", 40);
    }
    void theNoteGoesAwayOnTheNextPress() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        press(at(0, 1)); lift(at(0, 1));
        QVERIFY(!noteVisible());
        QCOMPARE(method.keys.size(), 1);                    // and that tap typed normally
    }
    void theNoteGoesAwayByItself() {
        layer->setProperty("languageNoteMs", 80);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!noteVisible(), 2000);
        layer->setProperty("languageNoteMs", 6000);
    }
    void nothingHappensWhenTheNoteDoesNotApply() {
        method.applicable = false;                          // password field, missing pack, non-Latin mode...
        const int before = resets();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);                         // stock handling untouched
        QCOMPARE(method.keys.size(), 1);
    }
    void aVerticalScrubAcrossRowsAlsoCounts() {
        press(at(0, 2)); dragTo(at(0, 2), at(2, 4)); lift(at(2, 4));
        QVERIFY(noteVisible());
    }

    void theNoteIsPlacedOverTheGuessBarWhenItHasHeight() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QCOMPARE(note()->y(), 220.0);
        QVERIFY(note()->height() >= 40.0);
    }
    void aZeroHeightGuessBarStillGivesAVisibleNote() {
        // Review finding 1: the bar exists but has no height; the note must still be visible when the letter is swallowed.
        root->setProperty("barHeight", 0);
        const int before = resets();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QCOMPARE(resets(), before + 1);
        QVERIFY(noteVisible());
        QCOMPARE(note()->y(), 0.0);                         // over the top row of the keyboard instead
        QVERIFY(note()->height() > 0.0);
        root->setProperty("barHeight", 40);
    }
    void withNoPlaceForTheNoteTheLetterIsNotSwallowed() {
        // No keyboard item can be found (alternativeKeys gone): nowhere to show the note, so the letter must type.
        root->setProperty("alternativeKeys", QVariant());
        const int before = resets();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
        QCOMPARE(method.keys.size(), 1);
        root->setProperty("alternativeKeys", QVariantMap{{"active", false}});
    }
    void aFingerJitteringAcrossThreeKeysWithoutMovingStillTypesItsLetter() {
        // Review finding 2: lands where four keys meet and wobbles over three of them, moving a few pixels in total.
        const int before = resets();
        press(QPoint(159, 49)); move(QPoint(161, 49)); move(QPoint(161, 51)); move(QPoint(159, 51));
        QTest::qWait(25);
        lift(QPoint(159, 51));
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
        QCOMPARE(method.keys.size(), 1);
    }
    void theLocalesHandedToTheNoteAreTheKeyboardsActiveOnes() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QStringList expect;
        QVariant v;
        QMetaObject::invokeMethod(root.get(), "activeNow", Q_RETURN_ARG(QVariant, v));
        for (const auto &x : v.toStringList()) expect << x;
        QCOMPARE(method.lastLocales, expect);
    }
    void nothingHappensInPasswordFields() {
        // The QML gate itself (not only the input method's): fake input method says "applies", the field says "password".
        QObject *editor = qvariant_cast<QObject *>(root->property("editor"));
        editor->setProperty("inputMethodHints", int(Qt::ImhHiddenText | Qt::ImhSensitiveData));
        QTRY_VERIFY(int(ic->inputMethodHints()) & Qt::ImhHiddenText);
        const int before = resets();
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
        QCOMPARE(method.keys.size(), 1);
        editor->setProperty("inputMethodHints", int(Qt::ImhNone));
        QTRY_VERIFY(!(int(ic->inputMethodHints()) & Qt::ImhHiddenText));
    }
    void aTapAtTheNotesPositionTypesTheKeyUnderItNeverTheNote() {
        root->setProperty("barHeight", 0);                  // note over the top row, where taps can reach
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        const QPoint inside(note()->x() + 100, note()->y() + 10);
        press(inside); lift(inside);
        QVERIFY(!noteVisible());                            // the touch dismissed it
        QCOMPARE(method.keys.size(), 1);                    // and typed only the ordinary key beneath
        root->setProperty("barHeight", 40);
    }
    void whenSwipingWorksNothingNewHappens() {
        method.ready = true;
        const int before = resets();
        press(at(1, 3));
        QVERIFY(!hintWatching());
        dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
        method.ready = false;
    }
    void aSwipeStartingOnSpaceBackspaceOrShiftIsNotWatched() {
        for (const QPoint start : {QPoint(400, 175), QPoint(650, 175), QPoint(750, 175)}) {
            const int before = resets();
            press(start);
            QVERIFY(!hintWatching());
            dragTo(start, QPoint(100, 125)); dragTo(QPoint(100, 125), QPoint(100, 25));
            QVERIFY(!hintWatching());
            lift(QPoint(100, 25));
            QVERIFY(!noteVisible());
            // Space has its own older cursor-slide handling that may drop Qt's press; the hint watcher must add nothing.
            if (start.x() != 400) QCOMPARE(resets(), before);
        }
    }
    void aSecondFingerEndsTheWatchAndNothingIsSwallowed() {
        const int before = resets();
        press(at(1, 3));
        QVERIFY(hintWatching());
        QTest::touchEvent(&window, touch).press(1, at(0, 9), &window).stationary(0);
        QVERIFY(!hintWatching());
        for (int col = 4; col <= 8; ++col)
            QTest::touchEvent(&window, touch).move(0, at(1, col), &window).stationary(1);
        QTest::touchEvent(&window, touch).release(0, at(1, 8), &window).release(1, at(0, 9), &window);
        QTest::qWait(25);
        QVERIFY(!noteVisible());
        QCOMPARE(resets(), before);
    }
    // Last on purpose: it destroys the layer.
    void aLayerDestroyedWhileTheNoteIsShownLeavesNothingBehind() {
        layer->setProperty("languageNoteMs", 200);
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        layer.reset();                                      // timer still running
        QVERIFY(!window.contentItem()->findChild<QQuickItem *>("swipeLanguageNote"));
        QTest::qWait(300);                                  // the timer must not fire into a dead layer
    }
};
QTEST_MAIN(LanguageHintTest)
#include "tst_languagehint.moc"
