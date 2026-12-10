#pragma once

#ifdef USE_IMGUI
#include <cstdint>
#include "base_scene/BaseScene.h"

class DebugBattleScene final : public SVEngine::BaseScene {
public:
	enum class Action { kNone, kReset, kRetry, kStartPreset, kExit };

	void Initialize() override;
	void Update() override;
	Action DrawControls(bool scenePlaying, bool sceneChanging);
	void QueueReplayFrom(const DebugBattleScene& previous, bool usePreset);

private:
	struct SpawnCommand {
		std::string enemyType;
		int32_t count = 1;
		float distance = 6.0f;
		float spacing = 2.0f;
		bool bossEntrance = false;
		bool arenaWalls = true;
	};
	struct Preset {
		std::string name;
		std::vector<SpawnCommand> spawns;
	};

	void LoadPresets();
	void Spawn(const SpawnCommand& command, SVEngine::Entity& player);

	std::vector<std::string> enemyTypes_;
	std::vector<Preset> presets_;
	int32_t enemyIndex_ = 0;
	int32_t bossIndex_ = 0;
	int32_t presetIndex_ = 0;
	int32_t count_ = 1;
	float distance_ = 6.0f;
	float spacing_ = 2.0f;
	bool arenaWalls_ = true;
	bool healRequested_ = false;
	std::vector<SpawnCommand> pendingSpawns_;
	std::vector<SpawnCommand> lastSpawns_;
};
#endif
