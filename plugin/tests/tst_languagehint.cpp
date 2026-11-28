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
    Q_INVOKABLE bool isReady() const { return false; }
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
            Item { width: 800; height: 260
                property var context: InputContext
                property alias touch: touch
                property alias layout: layout
                property int resets: 0
                Item { id: layout; width: 800; height: 220
                    Repeater { model: 26
                        delegate: Item { required property int index
                            readonly property string rows: "qwertyuiopasdfghjklzxcvbnm"
                            property int key: 0x41; property string text: rows[index]
                            x: (index < 10 ? index : index < 19 ? index - 10 : index - 19) * 40
                            y: index < 10 ? 0 : index < 19 ? 50 : 100; width: 40; height: 50 } }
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
    void theNoteNeverTakesInput() {
        press(at(1, 3)); dragTo(at(1, 3), at(1, 7)); lift(at(1, 7));
        QVERIFY(noteVisible());
        QVERIFY(!note()->isEnabled());                      // cannot be pressed, so its words can never be typed
        QVERIFY(note()->acceptedMouseButtons() == Qt::NoButton);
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
};
QTEST_MAIN(LanguageHintTest)
#include "tst_languagehint.moc"
