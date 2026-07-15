/****************************************************************************
 *
 * Copyright (C) 2018 Pinecone Inc. All rights reserved.
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QString>
#include <QtCore/QLoggingCategory>

#include <jni.h>

Q_DECLARE_LOGGING_CATEGORY(AndroidInterfaceLog)

namespace AndroidInterface
{
    bool cleanJavaException();
    jclass getActivityClass();
    void setNativeMethods();
    void jniLogDebug(JNIEnv *envA, jobject thizA, jstring messageA);
    void jniLogWarning(JNIEnv *envA, jobject thizA, jstring messageA);
    bool checkStoragePermissions();
    QString getSDCardPath();
    void setKeepScreenOn(bool on);

    /// AX12: prevents the Android keyboard from taking over the screen with its own (stale)
    /// editor in landscape - see QGCActivity.disableFullscreenIme(). Safe to call repeatedly;
    /// returns false if Qt's EditText isn't in the view hierarchy yet.
    bool disableFullscreenIme();

    /// AX12 DIAGNOSTIC: dumps Qt's hidden EditText (class name + fields), so the fullscreen-IME
    /// fix can be aimed at the right internal field rather than a guessed name.
    QString imeDiagnostics();

    constexpr const char *kJniQGCActivityClassName = "org/mavlink/qgroundcontrol/QGCActivity";
};
