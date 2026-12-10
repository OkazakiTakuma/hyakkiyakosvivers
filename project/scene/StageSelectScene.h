#pragma once

#include <cstdint>
#include "base_scene/BaseScene.h"

#include <array>

/// <summary>プレイヤー選択後に、ゲームプレイで使用する配置パターンを選択します。</summary>
class StageSelectScene : public SVEngine::BaseScene {
public:
	void Initialize() override;
	void Update() override;
	void Draw2D() override;
	void Draw3D() override {}
	void Finalize() override;

private:
	void CreateUi();
	std::string MakeStageDescription(const std::string& stageId) const;

	std::vector<std::string> stageIds_;
	int32_t selectedStageIndex_ = 0;
	std::unique_ptr<SVEngine::Sprite> backgroundSprite_;
	std::array<std::unique_ptr<SVEngine::Sprite>, 3> frameAccentSprites_;
	std::vector<std::unique_ptr<SVEngine::Sprite>> cardBorderSprites_;
	std::vector<std::unique_ptr<SVEngine::Sprite>> cardSprites_;
	std::vector<std::unique_ptr<SVEngine::Sprite>> cardAccentSprites_;
	std::unique_ptr<SVEngine::Entity> titleTextObject_;
	std::unique_ptr<SVEngine::Entity> selectedStageTextObject_;
	std::unique_ptr<SVEngine::Entity> instructionTextObject_;
	std::unique_ptr<SVEngine::Entity> pageTextObject_;
	std::vector<std::unique_ptr<SVEngine::Entity>> stageTextObjects_;
};
