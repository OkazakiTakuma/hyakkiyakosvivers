#include <cstdint>
#include "DebugBattleScene.h"

#ifdef USE_IMGUI
#include "ImGuiManager.h"
#include "repositories/EnemyStatusRepository.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <utility>

using namespace SVEngine;

namespace {
constexpr std::array kStageBosses{"Stage1Boss", "Stage2Boss", "Stage3Boss"};
}

void DebugBattleScene::Initialize() {
	enemyTypes_ = LoadEnemyTypeNames();
	enemyIndex_ = (std::clamp)(enemyIndex_, 0, (std::max)(0, static_cast<int32_t>(enemyTypes_.size()) - 1));
	LoadPresets();
	presetIndex_ = (std::clamp)(presetIndex_, 0, (std::max)(0, static_cast<int32_t>(presets_.size()) - 1));
	SetGameplayMode(GameplayMode::kPlaying);
}

void DebugBattleScene::LoadPresets() {
	std::ifstream input("Resources/Data/Scenes/DEBUG_BATTLE_presets.json");
	if (!input) {
		return;
	}
	const auto data = nlohmann::json::parse(input, nullptr, false);
	if (!data.is_array()) {
		return;
	}
	for (const auto& entry : data) {
		try {
			Preset preset;
			preset.name = entry.at("name").get<std::string>();
			const auto& spawns = entry.at("spawns");
			if (preset.name.empty() || !spawns.is_array() || spawns.empty() || spawns.size() > 8) {
				continue;
			}
			for (const auto& spawn : spawns) {
				SpawnCommand command;
				command.enemyType = spawn.at("enemyType").get<std::string>();
				command.bossEntrance = spawn.value("bossEntrance", false);
				command.arenaWalls = spawn.value("arenaWalls", true);
				command.count = (std::clamp)(spawn.value("count", 1), 1, 20);
				command.distance = (std::clamp)(spawn.value("distance", 6.0f), 1.0f, 20.0f);
				command.spacing = (std::clamp)(spawn.value("spacing", 2.0f), 0.5f, 4.0f);
				if (std::find(enemyTypes_.begin(), enemyTypes_.end(), command.enemyType) == enemyTypes_.end() ||
					(command.bossEntrance && (spawns.size() != 1 ||
						std::find(kStageBosses.begin(), kStageBosses.end(), command.enemyType) == kStageBosses.end()))) {
					break;
				}
				preset.spawns.push_back(std::move(command));
			}
			if (preset.spawns.size() == spawns.size()) {
				presets_.push_back(std::move(preset));
			}
		} catch (const nlohmann::json::exception&) {
			// 他のプリセットと手動生成は引き続き使える。
		}
	}
}

void DebugBattleScene::QueueReplayFrom(const DebugBattleScene& previous, bool usePreset) {
	enemyIndex_ = previous.enemyIndex_;
	bossIndex_ = previous.bossIndex_;
	presetIndex_ = previous.presetIndex_;
	count_ = previous.count_;
	distance_ = previous.distance_;
	spacing_ = previous.spacing_;
	arenaWalls_ = previous.arenaWalls_;
	pendingSpawns_ = usePreset ? previous.presets_[presetIndex_].spawns : previous.lastSpawns_;
}

void DebugBattleScene::Update() {
	if (GetGameplayMode() != GameplayMode::kPlaying) {
		return;
	}
	auto* player = FindActivePlayer();
	if (!player || !player->GetOwner()) {
		return;
	}
	if (IsPlayerDefeated()) {
		SetGameplayMode(GameplayMode::kFinished);
		return;
	}
	if (std::exchange(healRequested_, false)) {
		player->SetCurrentHealth(player->GetMaxHealth());
	}
	if (!pendingSpawns_.empty()) {
		lastSpawns_ = std::exchange(pendingSpawns_, {});
		for (const auto& command : lastSpawns_) {
			Spawn(command, *player->GetOwner());
		}
	}
}

void DebugBattleScene::Spawn(const SpawnCommand& command, Entity& player) {
	if (std::find(enemyTypes_.begin(), enemyTypes_.end(), command.enemyType) == enemyTypes_.end()) {
		return;
	}
	if (command.bossEntrance) {
		if (HasRuntimeBossEncounter()) {
			return;
		}
		EnemySpawnPointComponent::BossEncounterSettings settings;
		settings.enemyTypeName = command.enemyType;
		settings.arenaWallsEnabled = command.arenaWalls;
		StartBossEncounter(settings, &player);
	} else {
		const auto& transform = player.GetTransform();
		const float yaw = transform.rotate.y;
		const Vector3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
		const Vector3 right{std::cos(yaw), 0.0f, -std::sin(yaw)};
		const Vector3 center = transform.translate + command.distance * forward;
		for (int32_t i = 0; i < command.count; ++i) {
			const float offset = (i - (command.count - 1) * 0.5f) * command.spacing;
			CreateRuntimeEnemy(command.enemyType, center + offset * right, &player);
		}
	}
}

DebugBattleScene::Action DebugBattleScene::DrawControls(bool scenePlaying, bool sceneChanging) {
	Action action = Action::kNone;
	ImGui::SetNextWindowSize(ImVec2(390.0f, 0.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("デバッグ戦闘###Debug Battle")) {
		const bool defeated = IsPlayerDefeated();
		const bool canSpawn = scenePlaying && !sceneChanging && !defeated &&
			GetGameplayMode() == GameplayMode::kPlaying && pendingSpawns_.empty();
		if (defeated) {
			ImGui::TextUnformatted("戦闘不能。リセットまたは再戦で再開できます。");
		} else if (!scenePlaying) {
			ImGui::TextUnformatted("エディターツールバーから再生してください。");
		}

		ImGui::SeparatorText("敵を追加");
		if (!enemyTypes_.empty()) {
			const char* label = enemyTypes_[enemyIndex_].c_str();
			if (ImGui::BeginCombo("敵タイプ", label)) {
				for (int32_t i = 0; i < static_cast<int32_t>(enemyTypes_.size()); ++i) {
					if (ImGui::Selectable(enemyTypes_[i].c_str(), i == enemyIndex_)) {
						enemyIndex_ = i;
					}
				}
				ImGui::EndCombo();
			}
		}
		ImGui::SliderInt("数", &count_, 1, 20);
		ImGui::SliderFloat("前方距離", &distance_, 1.0f, 20.0f, "%.1f");
		ImGui::SliderFloat("横間隔", &spacing_, 0.5f, 4.0f, "%.1f");
		ImGui::BeginDisabled(!canSpawn || enemyTypes_.empty());
		if (ImGui::Button("追加する")) {
			pendingSpawns_.push_back({enemyTypes_[enemyIndex_], count_, distance_, spacing_});
		}
		ImGui::EndDisabled();

		ImGui::SeparatorText("ボス遭遇");
		ImGui::Combo("ステージボス", &bossIndex_, kStageBosses.data(), static_cast<int32_t>(kStageBosses.size()));
		ImGui::Checkbox("アリーナ壁", &arenaWalls_);
		const bool bossDefined = std::find(enemyTypes_.begin(), enemyTypes_.end(), kStageBosses[bossIndex_]) != enemyTypes_.end();
		ImGui::BeginDisabled(!canSpawn || !pendingSpawns_.empty() || HasRuntimeBossEncounter() || !bossDefined);
		if (ImGui::Button("登場演出付きで開始")) {
			pendingSpawns_.push_back({kStageBosses[bossIndex_], 1, 0.0f, 0.0f, true, arenaWalls_});
		}
		ImGui::EndDisabled();
		ImGui::TextDisabled("ボス戦を開始すると場にいる敵が退場します。");

		if (!presets_.empty()) {
			ImGui::SeparatorText("プリセット");
			if (ImGui::BeginCombo("対戦条件", presets_[presetIndex_].name.c_str())) {
				for (int32_t i = 0; i < static_cast<int32_t>(presets_.size()); ++i) {
					if (ImGui::Selectable(presets_[i].name.c_str(), i == presetIndex_)) {
						presetIndex_ = i;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::BeginDisabled(sceneChanging);
			if (ImGui::Button("初期状態から開始")) {
				action = Action::kStartPreset;
			}
			ImGui::EndDisabled();
		}

		ImGui::Separator();
		ImGui::BeginDisabled(!canSpawn);
		if (ImGui::Button("全回復")) {
			healRequested_ = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(sceneChanging);
		if (ImGui::Button("リセット")) {
			action = Action::kReset;
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(lastSpawns_.empty());
		if (ImGui::Button("直前の設定で再戦")) {
			action = Action::kRetry;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("タイトルへ")) {
			action = Action::kExit;
		}
		ImGui::EndDisabled();
	}
	ImGui::End();
	return action;
}
#endif
