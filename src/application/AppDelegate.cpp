#include "application/AppDelegate.h"
#include "audio/include/AudioEngine.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"
#include "shared/EventLog.h"
#include <filesystem>
#include <fstream>
#include <vector>

USING_NS_CC;

static cocos2d::Size designResolutionSize = cocos2d::Size(1280, 720);

namespace {

std::string stageBundledDataIfNeeded() {
    auto* fu = FileUtils::getInstance();
    {
        std::ifstream test("Resources/data/cards.json", std::ios::binary);
        if (test.good()) {
            return "Resources/data";
        }
    }
    const std::string root = fu->getWritablePath() + "bundled_data";
    const std::string dataDir = root + "/data";
    const std::string modsDir = root + "/mods";
    std::error_code ec;
    std::filesystem::create_directories(dataDir, ec);
    std::filesystem::create_directories(modsDir, ec);

    static const char* kTables[] = {
        "cards.json", "characters.json", "encounters.json", "events.json",
        "monsters.json", "potions.json", "relics.json"
    };
    for (const char* file : kTables) {
        Data raw = fu->getDataFromFile(std::string("Resources/data/") + file);
        if (raw.isNull()) {
            raw = fu->getDataFromFile(std::string("data/") + file);
        }
        if (raw.isNull()) {
            CCLOG("Failed to read bundled data table: %s", file);
            continue;
        }
        std::ofstream ofs(dataDir + "/" + file, std::ios::binary | std::ios::trunc);
        if (ofs) {
            ofs.write(reinterpret_cast<const char*>(raw.getBytes()), static_cast<std::streamsize>(raw.getSize()));
        }
    }
    return dataDir;
}

} // namespace

AppDelegate::AppDelegate() = default;
AppDelegate::~AppDelegate() {
#if COCOS2D_VERSION >= 0x00040000
    cocos2d::AudioEngine::end();
#else
    cocos2d::experimental::AudioEngine::end();
#endif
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

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    spire::journal::openInDirectory(fu->getWritablePath() + "logs");
#endif

    const std::string dataDir = stageBundledDataIfNeeded();
    spire::SceneNavigator::instance().setContentDataDir(dataDir);

    std::string err;
    if (!spire::SceneNavigator::instance().run().loadTeamCatalog(dataDir, err)) {
#ifdef _WIN32
        MessageBoxA(nullptr, err.c_str(), "Battle content", MB_OK);
#else
        CCLOG("Battle content error: %s", err.c_str());
        cocos2d::ccMessageBox(err.c_str(), "Battle content");
#endif
        return false;
    }

    spire::SceneNavigator::instance().loadSettings();
    spire::SceneNavigator::instance().gotoTitle();
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    Director::getInstance()->stopAnimation();
#if COCOS2D_VERSION >= 0x00040000
    cocos2d::AudioEngine::pauseAll();
#else
    cocos2d::experimental::AudioEngine::pauseAll();
#endif
}

void AppDelegate::applicationWillEnterForeground() {
    Director::getInstance()->startAnimation();
#if COCOS2D_VERSION >= 0x00040000
    cocos2d::AudioEngine::resumeAll();
#else
    cocos2d::experimental::AudioEngine::resumeAll();
#endif
    spire::SceneNavigator::instance().requestCoopResync();
}
