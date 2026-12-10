#include "SceneFactory.h"
#include "DebugBattleScene.h"
#include <TitleScene.h>
#include <GamePlayScene.h>
#include <PlayerSelectScene.h>
#include <StageSelectScene.h>
#include <ResultScene.h>
#include <ShopScene.h>

using namespace SVEngine;

/// <summary>
/// Scene を作成し、利用できる状態にします。
/// </summary>
/// <param name="sceneName">対象となるシーン名を指定します。</param>
std::unique_ptr<BaseScene> SceneFactory::CreateScene(const std::string& sceneName) { 
#ifdef USE_IMGUI
	if (sceneName == "DEBUG_BATTLE") {
		return std::make_unique<DebugBattleScene>();
	}
#endif
	if (sceneName == "TITLE") {
		return std::make_unique<TitleScene>();
	}
	if (sceneName == "GAMEPLAY") {
		return std::make_unique<GamePlayScene>();
	}
	if (sceneName == "PLAYER_SELECT") {
		return std::make_unique<PlayerSelectScene>();
	}
	if (sceneName == "STAGE_SELECT") {
		return std::make_unique<StageSelectScene>();
	}
	// ゲームプレイ終了時に保存された戦績を表示するリザルトシーンを生成する。
	if (sceneName == "RESULT") {
		return std::make_unique<ResultScene>();
	}
	// タイトルメニューから指定されるショップ専用シーンを生成する。
	if (sceneName == "SHOP") {
		return std::make_unique<ShopScene>();
	}

	return nullptr;
}

