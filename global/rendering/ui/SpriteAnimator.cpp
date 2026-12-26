#include "global/rendering/ui/SpriteAnimator.h"
#include "json/document.h"
#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace spire {

namespace {

void spawnProceduralVfx(const std::string& vfxKey,
                        Node* parent,
                        const Vec2& pos,
                        int zOrder,
                        float scale,
                        bool flipX) {
    if (!parent) return;
    const float dir = flipX ? -1.0f : 1.0f;

    auto* root = Node::create();
    root->setPosition(pos);
    root->setScale(scale);
    root->setCascadeOpacityEnabled(true);

    auto* dn = DrawNode::create();
    root->addChild(dn, 0);

    if (vfxKey == "vfx_slash_fire") {
        // Blazing crimson-gold broadsword arc
        for (int i = 0; i < 14; ++i) {
            const float t0 = static_cast<float>(i) / 14.0f;
            const float t1 = static_cast<float>(i + 1) / 14.0f;
            const float a0 = -0.85f + t0 * 1.95f;
            const float a1 = -0.85f + t1 * 1.95f;
            const Vec2 p0(dir * std::cos(a0) * 62.0f, std::sin(a0) * 58.0f);
            const Vec2 p1(dir * std::cos(a1) * 62.0f, std::sin(a1) * 58.0f);
            dn->drawSegment(p0, p1, 6.0f, Color4F(1.0f, 0.36f, 0.14f, 0.90f));
            dn->drawSegment(p0 * 0.92f, p1 * 0.92f, 2.8f, Color4F(1.0f, 0.92f, 0.56f, 0.96f));
        }
        for (int i = 0; i < 7; ++i) {
            const float ang = static_cast<float>(i) * 0.89f;
            dn->drawDot(Vec2(dir * std::cos(ang) * 32.0f, std::sin(ang) * 28.0f), 3.4f, Color4F(1.0f, 0.78f, 0.25f, 0.92f));
        }
    } else if (vfxKey == "vfx_slash_poison") {
        // Agile twin emerald venom cross-slashes
        dn->drawSegment(Vec2(-52.0f * dir, -44.0f), Vec2(54.0f * dir, 44.0f), 3.8f, Color4F(0.22f, 0.95f, 0.42f, 0.95f));
        dn->drawSegment(Vec2(-44.0f * dir, -36.0f), Vec2(46.0f * dir, 36.0f), 1.8f, Color4F(0.84f, 1.0f, 0.88f, 0.98f));
        dn->drawSegment(Vec2(-48.0f * dir, 40.0f), Vec2(50.0f * dir, -38.0f), 3.6f, Color4F(0.32f, 0.88f, 0.32f, 0.92f));
        dn->drawSegment(Vec2(-38.0f * dir, 30.0f), Vec2(40.0f * dir, -28.0f), 1.6f, Color4F(0.85f, 1.0f, 0.72f, 0.95f));
        for (int i = 0; i < 6; ++i) {
            const float a = static_cast<float>(i) * 1.0472f + 0.2f;
            dn->drawDot(Vec2(std::cos(a) * 30.0f, std::sin(a) * 26.0f), 3.2f, Color4F(0.42f, 1.0f, 0.48f, 0.88f));
        }
    } else if (vfxKey == "vfx_slash_necro") {
        // Amethyst soul-scythe reap crescent + spirit wisps
        for (int i = 0; i < 12; ++i) {
            const float t0 = static_cast<float>(i) / 12.0f;
            const float t1 = static_cast<float>(i + 1) / 12.0f;
            const float a0 = 2.3f - t0 * 2.1f;
            const float a1 = 2.3f - t1 * 2.1f;
            const Vec2 p0(dir * std::cos(a0) * 58.0f, std::sin(a0) * 52.0f);
            const Vec2 p1(dir * std::cos(a1) * 58.0f, std::sin(a1) * 52.0f);
            dn->drawSegment(p0, p1, 5.2f, Color4F(0.68f, 0.30f, 0.98f, 0.92f));
            dn->drawSegment(p0 * 0.88f, p1 * 0.88f, 2.2f, Color4F(0.75f, 0.95f, 1.0f, 0.96f));
        }
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i) * 1.25f;
            dn->drawCircle(Vec2(std::cos(a) * 26.0f, std::sin(a) * 22.0f), 4.5f, 0.0f, 10, false, Color4F(0.78f, 0.48f, 1.0f, 0.85f));
        }
    } else if (vfxKey == "vfx_slash_astral") {
        // Royal cyan-gold starlight crescent + four-point star flare
        dn->drawCircle(Vec2::ZERO, 34.0f, 0.0f, 24, false, Color4F(0.45f, 0.88f, 1.0f, 0.88f));
        dn->drawSegment(Vec2(-64.0f, 0.0f), Vec2(64.0f, 0.0f), 2.8f, Color4F(1.0f, 0.88f, 0.45f, 0.95f));
        dn->drawSegment(Vec2(0.0f, -54.0f), Vec2(0.0f, 54.0f), 2.8f, Color4F(0.55f, 0.94f, 1.0f, 0.95f));
        dn->drawSegment(Vec2(-48.0f * dir, -34.0f), Vec2(52.0f * dir, 42.0f), 4.4f, Color4F(0.38f, 0.82f, 1.0f, 0.92f));
        dn->drawDot(Vec2::ZERO, 8.0f, Color4F(1.0f, 0.96f, 0.78f, 0.96f));
    } else if (vfxKey == "vfx_shield_ward") {
        // Azure kinetic shield barrier wave
        Vec2 hex[6];
        for (int i = 0; i < 6; ++i) {
            const float a = static_cast<float>(i) * 1.0471975f;
            hex[i] = Vec2(std::cos(a) * 46.0f, std::sin(a) * 46.0f);
        }
        dn->drawPoly(hex, 6, true, Color4F(0.38f, 0.86f, 1.0f, 0.95f));
        dn->drawCircle(Vec2::ZERO, 56.0f, 0.0f, 28, false, Color4F(0.62f, 0.94f, 1.0f, 0.80f));
    } else {
        // Triple beast claw gouge & impact embers ("vfx_monster_claw" or generic)
        for (int k = -1; k <= 1; ++k) {
            const float off = static_cast<float>(k) * 18.0f;
            dn->drawSegment(Vec2(-46.0f * dir, -28.0f + off), Vec2(46.0f * dir, 36.0f + off), 3.6f, Color4F(1.0f, 0.28f, 0.24f, 0.94f));
            dn->drawSegment(Vec2(-36.0f * dir, -20.0f + off), Vec2(36.0f * dir, 28.0f + off), 1.6f, Color4F(1.0f, 0.90f, 0.78f, 0.96f));
        }
        dn->drawCircle(Vec2::ZERO, 28.0f, 0.0f, 20, false, Color4F(1.0f, 0.54f, 0.30f, 0.84f));
    }

    root->setScale(scale * 0.58f);
    parent->addChild(root, zOrder);
    root->runAction(Sequence::create(
        Spawn::create(
            EaseExponentialOut::create(ScaleTo::create(0.20f, scale * 1.38f)),
            Sequence::create(DelayTime::create(0.06f), FadeOut::create(0.16f), nullptr),
            nullptr),
        RemoveSelf::create(),
        nullptr));
}

struct ResolvedClipLayout {
    std::string texturePath;
    int cols = 6;
    int rows = 3;
    float frameW = 256.0f;
    float frameH = 256.0f;
};

ResolvedClipLayout resolveClipLayout(const ActorAnimSpec& spec, const SpriteClipSpec* clip) {
    ResolvedClipLayout out{spec.texturePath, spec.cols, spec.rows, spec.frameW, spec.frameH};
    if (!clip) return out;
    if (!clip->texturePath.empty()) out.texturePath = clip->texturePath;
    if (clip->cols > 0) out.cols = clip->cols;
    if (clip->rows > 0) out.rows = clip->rows;
    if (clip->frameW > 0.0f) out.frameW = clip->frameW;
    if (clip->frameH > 0.0f) out.frameH = clip->frameH;
    return out;
}

} // namespace

SpriteAnimLibrary& SpriteAnimLibrary::instance() {
    static SpriteAnimLibrary lib;
    return lib;
}

void SpriteAnimLibrary::reload() {
    loaded_ = false;
    actors_.clear();
    vfx_.clear();
    ensureLoaded();
}

void SpriteAnimLibrary::ensureLoaded() const {
    if (loaded_) return;
    loaded_ = true;

    const std::string content = FileUtils::getInstance()->getStringFromFile("data/animations.json");
    if (content.empty()) return;

    rapidjson::Document doc;
    doc.Parse(content.c_str());
    if (doc.HasParseError() || !doc.IsObject()) return;

    if (doc.HasMember("actors") && doc["actors"].IsObject()) {
        for (auto it = doc["actors"].MemberBegin(); it != doc["actors"].MemberEnd(); ++it) {
            if (!it->value.IsObject()) continue;
            ActorAnimSpec spec;
            spec.key = it->name.GetString();
            const auto& v = it->value;
            if (v.HasMember("texture") && v["texture"].IsString()) spec.texturePath = v["texture"].GetString();
            if (v.HasMember("cols") && v["cols"].IsInt()) spec.cols = std::max(1, v["cols"].GetInt());
            if (v.HasMember("rows") && v["rows"].IsInt()) spec.rows = std::max(1, v["rows"].GetInt());
            if (v.HasMember("frameW") && v["frameW"].IsNumber()) spec.frameW = v["frameW"].GetFloat();
            if (v.HasMember("frameH") && v["frameH"].IsNumber()) spec.frameH = v["frameH"].GetFloat();

            if (v.HasMember("clips") && v["clips"].IsObject()) {
                for (auto cit = v["clips"].MemberBegin(); cit != v["clips"].MemberEnd(); ++cit) {
                    if (!cit->value.IsObject()) continue;
                    SpriteClipSpec cs;
                    const auto& cv = cit->value;
                    if (cv.HasMember("start") && cv["start"].IsInt()) cs.start = cv["start"].GetInt();
                    if (cv.HasMember("count") && cv["count"].IsInt()) cs.count = std::max(1, cv["count"].GetInt());
                    if (cv.HasMember("fps") && cv["fps"].IsNumber()) cs.fps = std::max(1.0f, cv["fps"].GetFloat());
                    if (cv.HasMember("loop") && cv["loop"].IsBool()) cs.loop = cv["loop"].GetBool();
                    if (cv.HasMember("pingPong") && cv["pingPong"].IsBool()) cs.pingPong = cv["pingPong"].GetBool();
                    if (cv.HasMember("hitFrame") && cv["hitFrame"].IsInt()) cs.hitFrame = cv["hitFrame"].GetInt();
                    if (cv.HasMember("texture") && cv["texture"].IsString()) cs.texturePath = cv["texture"].GetString();
                    if (cv.HasMember("cols") && cv["cols"].IsInt()) cs.cols = std::max(1, cv["cols"].GetInt());
                    if (cv.HasMember("rows") && cv["rows"].IsInt()) cs.rows = std::max(1, cv["rows"].GetInt());
                    if (cv.HasMember("frameW") && cv["frameW"].IsNumber()) cs.frameW = cv["frameW"].GetFloat();
                    if (cv.HasMember("frameH") && cv["frameH"].IsNumber()) cs.frameH = cv["frameH"].GetFloat();
                    spec.clips[cit->name.GetString()] = cs;
                }
            }

            if (!spec.texturePath.empty()) {
                actors_[spec.key] = std::move(spec);
            }
        }
    }

    if (doc.HasMember("vfx") && doc["vfx"].IsObject()) {
        for (auto it = doc["vfx"].MemberBegin(); it != doc["vfx"].MemberEnd(); ++it) {
            if (!it->value.IsObject()) continue;
            VfxAnimSpec vs;
            vs.key = it->name.GetString();
            const auto& v = it->value;
            if (v.HasMember("texture") && v["texture"].IsString()) vs.texturePath = v["texture"].GetString();
            if (v.HasMember("cols") && v["cols"].IsInt()) vs.cols = std::max(1, v["cols"].GetInt());
            if (v.HasMember("rows") && v["rows"].IsInt()) vs.rows = std::max(1, v["rows"].GetInt());
            if (v.HasMember("frameW") && v["frameW"].IsNumber()) vs.frameW = v["frameW"].GetFloat();
            if (v.HasMember("frameH") && v["frameH"].IsNumber()) vs.frameH = v["frameH"].GetFloat();
            if (v.HasMember("fps") && v["fps"].IsNumber()) vs.fps = std::max(1.0f, v["fps"].GetFloat());
            if (v.HasMember("count") && v["count"].IsInt()) vs.count = std::max(1, v["count"].GetInt());
            if (v.HasMember("additive") && v["additive"].IsBool()) vs.additive = v["additive"].GetBool();
            if (!vs.texturePath.empty()) {
                vfx_[vs.key] = std::move(vs);
            }
        }
    }
}

const ActorAnimSpec* SpriteAnimLibrary::findActor(const std::string& spriteKey) const {
    ensureLoaded();
    auto it = actors_.find(spriteKey);
    return (it == actors_.end()) ? nullptr : &it->second;
}

const VfxAnimSpec* SpriteAnimLibrary::findVfx(const std::string& vfxKey) const {
    ensureLoaded();
    auto it = vfx_.find(vfxKey);
    return (it == vfx_.end()) ? nullptr : &it->second;
}

SpriteFrame* SpriteAnimLibrary::buildIdleFrame(const ActorAnimSpec& spec) const {
    auto it = spec.clips.find("idle");
    const SpriteClipSpec* idleClip = (it != spec.clips.end()) ? &it->second : nullptr;
    const ResolvedClipLayout layout = resolveClipLayout(spec, idleClip);
    auto* tex = Director::getInstance()->getTextureCache()->addImage(layout.texturePath);
    if (!tex) return nullptr;
    const int idx = idleClip ? std::max(0, idleClip->start) : 0;
    const int col = idx % std::max(1, layout.cols);
    const int row = idx / std::max(1, layout.cols);
    return SpriteFrame::createWithTexture(tex, Rect(col * layout.frameW, row * layout.frameH, layout.frameW, layout.frameH));
}

ActionInterval* SpriteAnimLibrary::buildClipAction(const ActorAnimSpec& spec,
                                                   const std::string& clipName,
                                                   float speedScale) const {
    auto it = spec.clips.find(clipName);
    if (it == spec.clips.end()) return nullptr;

    const SpriteClipSpec& clip = it->second;
    const ResolvedClipLayout layout = resolveClipLayout(spec, &clip);
    auto* tex = Director::getInstance()->getTextureCache()->addImage(layout.texturePath);
    if (!tex) return nullptr;

    const int maxFrames = std::max(1, layout.cols * layout.rows);
    Vector<SpriteFrame*> frames;

    auto pushIdx = [&](int idx) {
        if (idx < 0 || idx >= maxFrames) return;
        const int col = idx % std::max(1, layout.cols);
        const int row = idx / std::max(1, layout.cols);
        auto* sf = SpriteFrame::createWithTexture(tex, Rect(col * layout.frameW, row * layout.frameH, layout.frameW, layout.frameH));
        if (sf) frames.pushBack(sf);
    };

    for (int i = 0; i < clip.count; ++i) {
        pushIdx(clip.start + i);
    }
    if (clip.pingPong && clip.count > 2) {
        for (int i = clip.count - 2; i >= 1; --i) {
            pushIdx(clip.start + i);
        }
    }
    if (frames.empty()) return nullptr;

    const float delay = 1.0f / std::max(1.0f, clip.fps * std::max(0.25f, speedScale));
    auto* anim = Animation::createWithSpriteFrames(frames, delay);
    return Animate::create(anim);
}

void SpriteAnimLibrary::spawnVfxOnce(const std::string& vfxKey,
                                     Node* parent,
                                     const Vec2& pos,
                                     int zOrder,
                                     float scale,
                                     bool flipX,
                                     const Color3B& tint) const {
    if (!parent) return;
    if (const VfxAnimSpec* vs = findVfx(vfxKey)) {
        if (auto* tex = Director::getInstance()->getTextureCache()->addImage(vs->texturePath)) {
            Vector<SpriteFrame*> frames;
            for (int i = 0; i < vs->count; ++i) {
                const int col = i % vs->cols;
                const int row = i / vs->cols;
                if (row >= vs->rows) break;
                frames.pushBack(SpriteFrame::createWithTexture(
                    tex, Rect(col * vs->frameW, row * vs->frameH, vs->frameW, vs->frameH)));
            }
            if (!frames.empty()) {
                auto* sp = Sprite::createWithSpriteFrame(frames.front());
                sp->setPosition(pos);
                sp->setScale(scale);
                sp->setFlippedX(flipX);
                sp->setColor(tint);
                if (vs->additive) {
                    sp->setBlendFunc(BlendFunc::ADDITIVE);
                }
                parent->addChild(sp, zOrder);
                auto* anim = Animation::createWithSpriteFrames(frames, 1.0f / std::max(1.0f, vs->fps));
                sp->runAction(Sequence::create(Animate::create(anim), RemoveSelf::create(), nullptr));
                return;
            }
        }
    }
    spawnProceduralVfx(vfxKey, parent, pos, zOrder, scale, flipX);
}

} // namespace spire
