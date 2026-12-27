#include "application/AppDelegate.h"
#include "audio/include/AudioEngine.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"

USING_NS_CC;

static cocos2d::Size designResolutionSize = cocos2d::Size(1280, 720);

AppDelegate::AppDelegate() = default;
AppDelegate::~AppDelegate() {
    cocos2d::experimental::AudioEngine::end();
}

void AppDelegate::initGLContextAttrs() {
    GLContextAttrs glContextAttrs = {8, 8, 8, 8, 24, 8, 0};
    GLView::setGLContextAttrs(glContextAttrs);
}

bool AppDelegate::applicationDidFinishLaunching() {
    auto director = Director::getInstance();
    auto glview = director->getOpenGLView();
    if (!glview) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
        glview = GLViewImpl::createWithRect("MySpire | Campaign",
                                            cocos2d::Rect(0, 0, designResolutionSize.width, designResolutionSize.height),
                                            1.0f,
                                            true);
#else
        glview = GLViewImpl::create("MySpire | Campaign");
#endif
        director->setOpenGLView(glview);
    }

    director->setDisplayStats(false);
    director->setAnimationInterval(1.0f / 60.0f);
    glview->setDesignResolutionSize(designResolutionSize.width, designResolutionSize.height, ResolutionPolicy::SHOW_ALL);

    auto fu = FileUtils::getInstance();
    // Native scenes use the upstream pixel sizes. The team board explicitly
    // resolves Resources/images so its higher-resolution artwork stays intact.
    fu->addSearchPath("Resources");
    fu->addSearchPath("Resources/campaign", true);

    std::string err;
    if (!spire::SceneNavigator::instance().run().loadTeamCatalog("Resources/data",err)) {
        MessageBoxA(nullptr, err.c_str(), "Battle content", MB_OK);
        return false;
    }

    spire::SceneNavigator::instance().loadSettings();
    spire::SceneNavigator::instance().gotoTitle();
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground() {
    Director::getInstance()->startAnimation();
    spire::SceneNavigator::instance().requestCoopResync();
}
