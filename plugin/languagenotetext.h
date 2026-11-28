// SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
//
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#pragma once
#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>
#include "languageprofile.h"
#include "languageruntime.h"
#include "swiperecorder.h"

// Issue #27, note-only layouts: the words of "swipe does not work in this language" for QML that has no SwipeInputMethod
// (languages where Qt's own input method stays in charge, e.g. Italian). WHY a tiny object of its own: the sentence must be
// the very same one the swipe-capable input method and the Plasma 6.9 front end show (languageprofile.cpp), and "is another
// enabled language really swipe-capable" needs the pack checks that only C++ can do. Asked once per shown note, never per touch.
class LanguageNoteText : public QObject
{
    Q_OBJECT
    QML_ELEMENT
public:
    explicit LanguageNoteText(QObject *parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE QString text(const QStringList &enabledLocales) const
    {
        return swipekb::unsupportedLanguageNote(enabledLocales, [](const QString &l) {
            return swipekb::localeCanSwipe(l, SwipeRecorder::modelDir());
        }, swipekb::runningInOpenSwipeFlatpak());
    }
};
