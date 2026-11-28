// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
//
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

// Issue #27: the words of the "swipe does not work in this language" note, and when it may exist at all.
// WHY a real SwipeInputMethod: the rule "only for an unsupported language, never in a password field" lives there.
#include <QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <memory>
#include <QtVirtualKeyboard/QVirtualKeyboardInputContext>
#include <QtVirtualKeyboard/QVirtualKeyboardInputEngine>
#include "swipeinputmethod.h"

class LanguageNoteTest : public QObject {
    Q_OBJECT
    QQmlEngine qml;
    std::unique_ptr<QObject> root;
    QQuickWindow window;
    QVirtualKeyboardInputContext *ic = nullptr;
    // A text field in a real (offscreen) window so the input method has an input item, as in the keyboard.
    bool build(const QByteArray &hints) {
        QQmlComponent component(&qml);
        component.setData("import QtQuick\nimport QtQuick.VirtualKeyboard\nItem { width: 400; height: 200\n"
            "property QtObject context: InputContext\n function focusEditor() { editor.forceActiveFocus() }\n"
            "TextInput { id: editor; width: 300; height: 50; focus: true; inputMethodHints: " + hints + " } }", QUrl());
        root.reset(component.create());
        if (!root) { qWarning() << component.errorString(); return false; }
        window.resize(400, 200);
        qobject_cast<QQuickItem *>(root.get())->setParentItem(window.contentItem()); window.show();
        if (!QMetaObject::invokeMethod(root.get(), "focusEditor")) return false;
        ic = qobject_cast<QVirtualKeyboardInputContext *>(root->property("context").value<QObject *>());
        return ic && QTest::qWaitFor([&] { return ic->inputItem() != nullptr; });
    }
    const QStringList enLocales{"en_US"}, itOnly{"it_IT"}, itAndFr{"it_IT", "fr_FR"};
    void useLocale(SwipeInputMethod &im, const QString &locale, const QString &layout = "qwerty") {
        im.setPhysicalLayout(layout); im.setInputMode(locale, QVirtualKeyboardInputEngine::InputMode::Latin);
    }
private slots:
    void init() { qunsetenv("FLATPAK_ID"); }
    void wording() {
        QVERIFY(build("Qt.ImhNone"));
        SwipeInputMethod im; ic->inputEngine()->setInputMethod(&im);
        const auto detach = qScopeGuard([&] { ic->inputEngine()->setInputMethod(nullptr); });
        useLocale(im, "it_IT");
        QCOMPARE(im.profileSnapshot().unavailableReason, QString("Unsupported language"));
        QVERIFY(im.languageNoteApplicable());
        // Another swipe language is switchable: point at the globe key.
        const QString switchable = im.languageNote(itAndFr);
        QVERIFY2(switchable.contains("Swipe works in English, Spanish, French and German."), qPrintable(switchable));
        QVERIFY(switchable.contains(QString::fromUtf8("\xF0\x9F\x8C\x90")));
        QVERIFY(!switchable.contains("System Settings"));
        // Nothing to switch to on the desktop build: point at System Settings.
        const QString desktop = im.languageNote(itOnly);
        QVERIFY2(desktop.contains("System Settings"), qPrintable(desktop));
        QVERIFY(!desktop.contains("keyboard's language settings"));
        // Inside a Flatpak that page does not reach the keyboard.
        qputenv("FLATPAK_ID", "org.example.test");
        const QString flatpak = im.languageNote(itOnly);
        QVERIFY2(flatpak.contains("keyboard's language settings"), qPrintable(flatpak));
        QVERIFY(!flatpak.contains("System Settings"));
        // Regional spellings of a supported language count as switchable.
        QVERIFY(im.languageNote({"pl_PL", "de_DE"}).contains("Tap"));
    }
    void silentWhenSwipingWorksOrForOtherReasons() {
        QVERIFY(build("Qt.ImhNone"));
        SwipeInputMethod im; ic->inputEngine()->setInputMethod(&im);
        const auto detach = qScopeGuard([&] { ic->inputEngine()->setInputMethod(nullptr); });
        // A non-Latin script or input mode: a different reason, and a different problem.
        useLocale(im, "sr_Cyrl_RS");
        QVERIFY(!im.languageNoteApplicable());
        QVERIFY(im.languageNote(itOnly).isEmpty());
        im.setInputMode("it_IT", QVirtualKeyboardInputEngine::InputMode::Cyrillic);
        QVERIFY(!im.languageNoteApplicable());
        // A layout the swipe engine does not know.
        useLocale(im, "it_IT", "unknown");
        QVERIFY(!im.languageNoteApplicable());
        // Supported language: swiping may be on or off for pack reasons, never "unsupported language".
        useLocale(im, "de_DE", "qwertz");
        QVERIFY(!im.languageNoteApplicable());
        QVERIFY(im.languageNote(itOnly).isEmpty());
    }
    void silentInPasswordFields() {
        QVERIFY(build("Qt.ImhHiddenText | Qt.ImhSensitiveData"));
        SwipeInputMethod im; ic->inputEngine()->setInputMethod(&im);
        const auto detach = qScopeGuard([&] { ic->inputEngine()->setInputMethod(nullptr); });
        useLocale(im, "it_IT");
        QCOMPARE(im.profileSnapshot().unavailableReason, QString("Unsupported language"));
        QVERIFY(!im.languageNoteApplicable());
        QVERIFY(im.languageNote(itAndFr).isEmpty());
    }
};
QTEST_MAIN(LanguageNoteTest)
#include "tst_languagenote.moc"
