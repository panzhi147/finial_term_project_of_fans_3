#include <memory>

#include <android/log.h>
#include <jni.h>

#include "application/AppDelegate.h"

#define LOG_TAG "SpireCampaign"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

namespace {
std::unique_ptr<AppDelegate> appDelegate;
}

void cocos_android_app_init(JNIEnv*) {
    LOGD("cocos_android_app_init");
    appDelegate = std::make_unique<AppDelegate>();
}
