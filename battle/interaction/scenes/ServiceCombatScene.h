#pragma once

namespace cocos2d { class Scene; }

namespace spire {
namespace render { class BattleRenderer; }
cocos2d::Scene* createServiceCombatScene();
const render::BattleRenderer* battlePresentation(cocos2d::Scene* scene);
}
