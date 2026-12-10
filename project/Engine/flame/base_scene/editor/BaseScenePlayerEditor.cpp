#include <cstdint>
#include "base_scene/BaseScene.h"
#include "data/PlayerAttackLevel.h"
#include "StringUtility.h"
#include "helpers/BaseSceneEditorGeometry.h"
#include "helpers/BaseSceneResourceCatalog.h"
#include "repositories/EnemyStatusRepository.h"
#include "repositories/ParticlePresetRepository.h"
#include "repositories/PlayerStatusRepository.h"

#include <array>

#ifdef USE_IMGUI
#include "../../../../../imgui/ImGuizmo.h"
#include <cctype>
#include <limits>
#endif
#include "base_scene/details/BaseSceneEditorDetails.h"

namespace SVEngine {

#ifdef USE_IMGUI
using namespace baseSceneEditorDetails;
using namespace baseSceneResourceCatalog;
#endif

void BaseScene::DrawPlayerInspector() {
#ifdef USE_IMGUI
	if (!ImGui::Begin("プレイヤーの詳細###Player Inspector")) {
		ImGui::End();
		return;
	}
	if (!sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		ImGui::Text("プレイヤーが選択されていません。");
		ImGui::End();
		return;
	}

	Entity* selectedObject = sceneObjects_[sceneEditorState_.GetSelectedObjectIndex()].get();
	PlayerComponent* player = selectedObject->GetComponent<PlayerComponent>();
	if (!player) {
		ImGui::Text("選択中のオブジェクトにプレイヤーコンポーネントがありません。");
		ImGui::End();
		return;
	}

	ImGui::Text("%s", selectedObject->GetName().c_str());
	const float currentHealth = player->GetCurrentHealth();
	const float maxHealth = player->GetMaxHealth();
	const float healthRate = maxHealth > 0.0f ? currentHealth / maxHealth : 0.0f;
	ImGui::Text("現在HP：%.1f / %.1f", currentHealth, maxHealth);
	ImGui::ProgressBar(healthRate, ImVec2(-1.0f, 0.0f));
	ImGui::Separator();

	std::vector<std::string> playerTypes = LoadPlayerTypeNames();
	int32_t currentPlayerTypeIndex = 0;
	for (int32_t index = 0; index < static_cast<int32_t>(playerTypes.size()); ++index) {
		if (playerTypes[index] == player->GetPlayerTypeName()) {
			currentPlayerTypeIndex = index;
			break;
		}
	}
	if (!playerTypes.empty()) {
		std::vector<const char*> playerTypeLabels = MakeLabelPointers(playerTypes);
		if (ImGui::Combo("プレイヤータイプ", &currentPlayerTypeIndex, playerTypeLabels.data(), static_cast<int32_t>(playerTypeLabels.size()))) {
			const std::string& selectedTypeName = playerTypes[currentPlayerTypeIndex];
			player->SetPlayerTypeName(selectedTypeName);
			std::fill(playerTypeNameBuffer_.begin(), playerTypeNameBuffer_.end(), '\0');
			const size_t copyLength = (std::min)(selectedTypeName.size(), playerTypeNameBuffer_.size() - 1);
			std::memcpy(playerTypeNameBuffer_.data(), selectedTypeName.data(), copyLength);
			PlayerStats stats = LoadPlayerStats(selectedTypeName);
			player->ApplyStats(stats, ApplyPlayerStatusItems(stats, LoadPlayerStatusItemDefinitions()));
			selectedObject->GetTransform().scale = {stats.sizeScale, stats.sizeScale, stats.sizeScale};
			if (PlayerAttackComponent* attack = selectedObject->GetComponent<PlayerAttackComponent>()) {
				ApplyPlayerAttackSlots(attack, stats, LoadPlayerAttackDefinitions());
			}
			if (Object3dComponent* object3dComponent = selectedObject->GetComponent<Object3dComponent>()) {
				if (!stats.modelFilePath.empty() && ModelManager::GetInstance()->FindModel(stats.modelFilePath)) {
					object3dComponent->SetModel(stats.modelFilePath);
					object3dComponent->SetDrawSkeleton(stats.isAnimationModel);
				}
			}
		}
	}

	Vector3 spawnPoint = player->GetSpawnPoint();
	if (ImGui::DragFloat3("Spawn Point", &spawnPoint.x, 0.1f)) {
		player->SetSpawnPoint(spawnPoint);
	}
	if (ImGui::Button("現在位置を出現地点に設定")) {
		player->SetSpawnPoint(selectedObject->GetTransform().translate);
	}
	ImGui::SameLine();
	if (ImGui::Button("出現地点へ戻す")) {
		player->ResetToSpawnPoint();
	}
	if (ImGui::Button("出現地点を保存")) {
		SaveEditorObjects();
	}

	DrawPlayerStatsInspector(selectedObject, player);

	ImGui::End();
#endif
}

void BaseScene::DrawPlayerStatsInspector(Entity* selectedObject, PlayerComponent* player) {
#ifdef USE_IMGUI
	PlayerStats stats = player->GetBaseStats();
	bool statsChanged = false;
	bool statusSlotsChanged = false;
	if (playerTypeNameBuffer_[0] == '\0') {
		const std::string& currentTypeName = player->GetPlayerTypeName();
		const size_t copyLength = (std::min)(currentTypeName.size(), playerTypeNameBuffer_.size() - 1);
		std::memcpy(playerTypeNameBuffer_.data(), currentTypeName.data(), copyLength);
		playerTypeNameBuffer_[copyLength] = '\0';
	}
	ImGui::InputText("プレイヤータイプ名", playerTypeNameBuffer_.data(), playerTypeNameBuffer_.size());
	statsChanged |= ImGui::DragFloat("基本HP", &stats.baseHealth, 1.0f, 0.0f, 100000.0f);
	statsChanged |= ImGui::DragFloat("HP（%）", &stats.health, 1.0f, 0.0f, 100000.0f);
	statsChanged |= ImGui::DragFloat("攻撃力", &stats.attack, 1.0f, 0.0f, 100000.0f);
	statsChanged |= ImGui::DragFloat("防御力", &stats.defense, 1.0f, 0.0f, 10000.0f);
	statsChanged |= ImGui::DragFloat("基本移動速度", &stats.baseSpeed, 0.001f, 0.0f, 100.0f);
	statsChanged |= ImGui::DragFloat("移動速度（%）", &stats.speed, 1.0f, 0.0f, 100000.0f);
	statsChanged |= ImGui::DragFloat("攻撃速度", &stats.attackSpeed, 1.0f, 0.0f, 100000.0f);
	statsChanged |= ImGui::DragFloat("攻撃範囲", &stats.attackSize, 1.0f, 0.0f, 100000.0f);
	if (ImGui::DragFloat("大きさの倍率", &stats.sizeScale, 0.05f, 0.1f, 10.0f)) {
		selectedObject->GetTransform().scale = {stats.sizeScale, stats.sizeScale, stats.sizeScale};
		statsChanged = true;
	}
	statsChanged |= ImGui::DragFloat("被ダメージ後の無敵時間（秒）", &stats.damageInvincibilityDuration, 0.05f, 0.0f, 60.0f);
	statsChanged |= ImGui::DragInt("レベル", &stats.level, 1.0f, 1, 100000);
	statsChanged |= ImGui::DragInt("経験値", &stats.experience, 1.0f, 0, 100000000);
	const int32_t nextLevelExperience = PlayerComponent::GetRequiredExperienceForNextLevel(stats.level);
	if (nextLevelExperience == (std::numeric_limits<int32_t>::max)()) {
		ImGui::Text("経験値：最大レベル");
	} else {
		ImGui::Text("次のレベルまでの経験値：%d / %d", stats.experience, nextLevelExperience);
	}
	statsChanged |= ImGui::DragFloat("経験値補正（%）", &stats.experienceCorrection, 1.0f, 0.0f, 100000.0f);
	ImGui::Text("最大HP：%.1f", stats.baseHealth * (stats.health / 100.0f));
	ImGui::Text("適用後の移動速度：%.3f", stats.baseSpeed * (stats.speed / 100.0f));
	float editedCurrentHealth = player->GetCurrentHealth();
	if (ImGui::DragFloat("現在HPを編集", &editedCurrentHealth, 1.0f, 0.0f, player->GetMaxHealth())) {
		player->SetCurrentHealth(editedCurrentHealth);
	}
	if (!isPlayerAttackCacheLoaded_) {
		ReloadPlayerAttackInspectorCache();
	}
	std::vector<std::string> attackLevels = GetPlayerAttackLevels();
	const std::vector<std::string>& attackNames = cachedPlayerAttackNames_;
	if (!attackNames.empty()) {
		std::vector<std::string> attackSlotLabels;
		attackSlotLabels.reserve(attackNames.size() + 1);
		attackSlotLabels.push_back("なし");
		attackSlotLabels.insert(attackSlotLabels.end(), attackNames.begin(), attackNames.end());
		std::vector<const char*> attackLabels = MakeLabelPointers(attackSlotLabels);
		std::vector<const char*> attackLevelLabels = MakeLabelPointers(attackLevels);
		if (ImGui::CollapsingHeader("攻撃スロット###Attack Slots", ImGuiTreeNodeFlags_DefaultOpen)) {
			for (int32_t slotIndex = 0; slotIndex < static_cast<int32_t>(stats.attackSlots.size()); ++slotIndex) {
				ImGui::PushID(slotIndex);
				PlayerAttackSlot& slot = stats.attackSlots[slotIndex];
				ImGui::Separator();
				ImGui::Text("スロット %d", slotIndex + 1);
				if (ImGui::Checkbox("有効", &slot.enabled)) {
					statsChanged = true;
				}
				int32_t attackIndex = 0;
				for (int32_t index = 0; index < static_cast<int32_t>(attackNames.size()); ++index) {
					if (attackNames[index] == slot.attackName) {
						attackIndex = index + 1;
						break;
					}
				}
				if (ImGui::Combo("攻撃力", &attackIndex, attackLabels.data(), static_cast<int32_t>(attackLabels.size()))) {
					slot.attackName = attackIndex <= 0 ? "" : attackNames[attackIndex - 1];
					if (slot.attackName.empty()) {
						slot.enabled = false;
					}
					statsChanged = true;
				}
				int32_t attackLevelIndex = 0;
				for (int32_t index = 0; index < static_cast<int32_t>(attackLevels.size()); ++index) {
					if (attackLevels[index] == slot.attackLevel) {
						attackLevelIndex = index;
						break;
					}
				}
				if (ImGui::Combo("レベル", &attackLevelIndex, attackLevelLabels.data(), static_cast<int32_t>(attackLevelLabels.size()))) {
					slot.attackLevel = attackLevels[attackLevelIndex];
					statsChanged = true;
				}
				ImGui::PopID();
			}
		}
	}

	if (ImGui::CollapsingHeader("能力強化スロット###Status Slots", ImGuiTreeNodeFlags_DefaultOpen)) {
		std::vector<std::string> statusItemNames = LoadPlayerStatusItemNames();
		std::vector<std::string> statusSlotLabels;
		statusSlotLabels.reserve(statusItemNames.size() + 1);
		statusSlotLabels.push_back("なし");
		statusSlotLabels.insert(statusSlotLabels.end(), statusItemNames.begin(), statusItemNames.end());
		std::vector<const char*> statusLabels = MakeLabelPointers(statusSlotLabels);
		std::vector<std::string> statusLevels = GetPlayerStatusItemLevels();
		std::vector<const char*> statusLevelLabels = MakeLabelPointers(statusLevels);
		for (int32_t slotIndex = 0; slotIndex < static_cast<int32_t>(stats.statusSlots.size()); ++slotIndex) {
			ImGui::PushID(1000 + slotIndex);
			PlayerStatusSlot& slot = stats.statusSlots[slotIndex];
			ImGui::Separator();
			ImGui::Text("能力強化スロット %d", slotIndex + 1);
			if (ImGui::Checkbox("有効", &slot.enabled)) {
				if (slot.statusName.empty()) {
					slot.enabled = false;
				}
				statsChanged = true;
				statusSlotsChanged = true;
			}

			int32_t statusIndex = 0;
			for (int32_t index = 0; index < static_cast<int32_t>(statusItemNames.size()); ++index) {
				if (statusItemNames[index] == slot.statusName) {
					statusIndex = index + 1;
					break;
				}
			}
			if (ImGui::Combo("能力強化アイテム", &statusIndex, statusLabels.data(), static_cast<int32_t>(statusLabels.size()))) {
				slot.statusName = statusIndex <= 0 ? "" : statusItemNames[statusIndex - 1];
				if (slot.statusName.empty()) {
					slot.enabled = false;
				} else {
					slot.enabled = true;
				}
				statsChanged = true;
				statusSlotsChanged = true;
			}
			int32_t statusLevelIndex = 0;
			for (int32_t index = 0; index < static_cast<int32_t>(statusLevels.size()); ++index) {
				if (statusLevels[index] == slot.level) {
					statusLevelIndex = index;
					break;
				}
			}
			if (ImGui::Combo("レベル", &statusLevelIndex, statusLevelLabels.data(), static_cast<int32_t>(statusLevelLabels.size()))) {
				slot.level = statusLevels[statusLevelIndex];
				if (!slot.statusName.empty()) {
					slot.enabled = true;
				}
				statsChanged = true;
				statusSlotsChanged = true;
			}
			ImGui::PopID();
		}
	}
	const PlayerStats appliedStatusStats = ApplyPlayerStatusItems(
		stats, LoadPlayerStatusItemDefinitions());
	if (ImGui::CollapsingHeader("適用後の能力値###Applied Status", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Text("基本HP：%.1f", appliedStatusStats.baseHealth);
		ImGui::Text("HP（%%）：%.1f", appliedStatusStats.health);
		ImGui::Text("最大HP：%.1f", appliedStatusStats.baseHealth * (appliedStatusStats.health / 100.0f));
		ImGui::Text("攻撃力：%.1f", appliedStatusStats.attack);
		ImGui::Text("防御力：%.1f", appliedStatusStats.defense);
		ImGui::Text("基本移動速度：%.3f", appliedStatusStats.baseSpeed);
		ImGui::Text("移動速度（%%）：%.1f", appliedStatusStats.speed);
		ImGui::Text("適用後の移動速度：%.3f", appliedStatusStats.baseSpeed * (appliedStatusStats.speed / 100.0f));
		ImGui::Text("攻撃速度：%.1f", appliedStatusStats.attackSpeed);
		ImGui::Text("攻撃範囲：%.1f", appliedStatusStats.attackSize);
		ImGui::Text("大きさの倍率：%.2f", appliedStatusStats.sizeScale);
		ImGui::Text("被ダメージ後の無敵時間：%.2f 秒", appliedStatusStats.damageInvincibilityDuration);
		ImGui::Text("経験値補正（%%）：%.1f", appliedStatusStats.experienceCorrection);
	}

	DrawPlayerPersistenceInspector(selectedObject, player, stats, statsChanged, statusSlotsChanged);
#else
	(void)selectedObject;
	(void)player;
#endif
}

void BaseScene::DrawPlayerPersistenceInspector(Entity* selectedObject, PlayerComponent* player, PlayerStats& stats, bool& statsChanged, bool statusSlotsChanged) {
#ifdef USE_IMGUI
	if (ImGui::CollapsingHeader("能力強化アイテム設定###Status Item Settings")) {
		static int32_t sSelectedStatusItemIndex = 0;
		static std::array<char, 128> sStatusItemNameBuffer{};
		static PlayerStatusItemStats sEditingStatusItemStats{};
		static std::string sEditingStatusItemName;
		static bool sIsEditingStatusItemLoaded = false;
		std::vector<std::string> statusItemNames = LoadPlayerStatusItemNames();
		if (sSelectedStatusItemIndex >= static_cast<int32_t>(statusItemNames.size())) {
			sSelectedStatusItemIndex = 0;
		}
		std::vector<const char*> statusItemLabels = MakeLabelPointers(statusItemNames);
		if (!statusItemLabels.empty() && ImGui::Combo("アイテム", &sSelectedStatusItemIndex, statusItemLabels.data(), static_cast<int32_t>(statusItemLabels.size()))) {
			std::fill(sStatusItemNameBuffer.begin(), sStatusItemNameBuffer.end(), '\0');
			sIsEditingStatusItemLoaded = false;
		}

		const std::string selectedItemName = statusItemNames.empty() ? "AttackUp" : statusItemNames[sSelectedStatusItemIndex];
		if (!sIsEditingStatusItemLoaded || sEditingStatusItemName != selectedItemName) {
			sEditingStatusItemStats = LoadPlayerStatusItemStats(selectedItemName);
			sEditingStatusItemName = selectedItemName;
			sIsEditingStatusItemLoaded = true;
		}
		if (sStatusItemNameBuffer[0] == '\0') {
			const size_t copyLength = (std::min)(sEditingStatusItemStats.name.size(), sStatusItemNameBuffer.size() - 1);
			std::memcpy(sStatusItemNameBuffer.data(), sEditingStatusItemStats.name.data(), copyLength);
			sStatusItemNameBuffer[copyLength] = '\0';
		}
		ImGui::InputText("アイテム名", sStatusItemNameBuffer.data(), sStatusItemNameBuffer.size());

		const char* typeLabels[] = {"攻撃力", "HP", "攻撃速度", "移動速度", "防御力", "攻撃範囲", "経験値"};
		int32_t typeIndex = static_cast<int32_t>(sEditingStatusItemStats.type);
		if (ImGui::Combo("種類", &typeIndex, typeLabels, _countof(typeLabels))) {
			sEditingStatusItemStats.type = static_cast<PlayerStatusItemType>(typeIndex);
		}
		for (int32_t levelIndex = 0; levelIndex < static_cast<int32_t>(sEditingStatusItemStats.levelAmounts.size()); ++levelIndex) {
			// 効果量と同じレベル単位で、選択カードの文章・画像も編集する。
			ImGui::PushID(2000 + levelIndex);
			ImGui::DragFloat(("Lv" + std::to_string(levelIndex + 1) + "の補正量").c_str(), &sEditingStatusItemStats.levelAmounts[levelIndex], 1.0f, 0.0f, 100000.0f);
			InputTextMultilineString(("Lv" + std::to_string(levelIndex + 1) + "の選択時の説明").c_str(), sEditingStatusItemStats.levelDescriptions[levelIndex]);
			SelectionTextureCombo(("Lv" + std::to_string(levelIndex + 1) + "の選択画像").c_str(), sEditingStatusItemStats.levelTextureFilePaths[levelIndex]);
			ImGui::PopID();
		}
		if (ImGui::Button("能力強化アイテムを保存")) {
			const std::string saveItemName = sStatusItemNameBuffer.data();
			sEditingStatusItemStats.name = saveItemName.empty() ? selectedItemName : saveItemName;
			SavePlayerStatusItemStats(sEditingStatusItemStats.name, sEditingStatusItemStats);
			// 保存直後の画像を右上HUDへ反映するため、ステータス画像キャッシュを破棄する。
			gameplayHud_.InvalidateStatusTextures();
			player->ApplyStats(stats, ApplyPlayerStatusItems(stats, LoadPlayerStatusItemDefinitions()));
			std::fill(sStatusItemNameBuffer.begin(), sStatusItemNameBuffer.end(), '\0');
			sIsEditingStatusItemLoaded = false;
		}
	}

	const std::vector<std::string> loadedModels = CollectAllLoadedModelNames();
	if (!loadedModels.empty()) {
		// 登録済みモデルから選択し、設定値とシーン上の表示モデルを同時に更新する。
		int32_t modelIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(loadedModels.size()); index++) {
			if (loadedModels[index] == stats.modelFilePath) {
				modelIndex = index;
				break;
			}
		}

		std::vector<std::string> modelLabels;
		modelLabels.reserve(loadedModels.size());
		for (const std::string& modelName : loadedModels) {
			Model* model = ModelManager::GetInstance()->FindModel(modelName);
			modelLabels.push_back(model && model->GetIsAnimation() ? "［アニメーション］" + modelName : "［モデル］" + modelName);
		}
		std::vector<const char*> loadedModelLabels = MakeLabelPointers(modelLabels);
		if (ImGui::Combo("プレイヤーモデル", &modelIndex, loadedModelLabels.data(), static_cast<int32_t>(loadedModelLabels.size()))) {
			const std::string& modelFilePath = loadedModels[modelIndex];
			Model* model = ModelManager::GetInstance()->FindModel(modelFilePath);
			const bool isAnimationModel = model && model->GetIsAnimation();
			stats.modelFilePath = modelFilePath;
			stats.isAnimationModel = isAnimationModel;
			statsChanged = true;
			if (Object3dComponent* object3dComponent = selectedObject->GetComponent<Object3dComponent>()) {
				object3dComponent->SetModel(modelFilePath);
				object3dComponent->SetDrawSkeleton(isAnimationModel);
			}
		}
		ImGui::Text("現在のプレイヤーモデル：%s", stats.modelFilePath.empty() ? "なし" : stats.modelFilePath.c_str());
	} else {
		ImGui::Text("読み込み済みモデルがありません。");
	}

	if (statsChanged) {
		// ステータススロットはJSONへ即時保存せず、現在シーン上のプレイヤーにだけ反映する。
		player->ApplyStats(stats, ApplyPlayerStatusItems(stats, LoadPlayerStatusItemDefinitions()));
		if (PlayerAttackComponent* attack = selectedObject->GetComponent<PlayerAttackComponent>()) {
			ApplyPlayerAttackSlots(attack, stats, LoadPlayerAttackDefinitions());
		}
	}
	if (statusSlotsChanged) {
		ImGui::Text("能力強化スロットは現在のプレイヤーにのみ適用されます。");
	}
	const std::string currentTypeName = player->GetPlayerTypeName();
	const std::string editedTypeName = playerTypeNameBuffer_.data();
	if (ImGui::Button("プレイヤータイプを保存・改名")) {
		if (editedTypeName.empty()) {
			playerTypeEditMessage_ = "プレイヤータイプ名を入力してください。";
		} else {
			PlayerStats saveStats = player->GetBaseStats();
			saveStats.name = editedTypeName;
			player->ApplyStats(
				saveStats,
				ApplyPlayerStatusItems(saveStats, LoadPlayerStatusItemDefinitions()));
			if (editedTypeName == currentTypeName) {
				// 名前が同じ場合は能力値や使用モデルなどの編集内容だけを保存する。
				SavePlayerStats(currentTypeName, saveStats);
				playerTypeEditMessage_ = "プレイヤータイプを保存しました：" + currentTypeName;
			} else if (RenamePlayerStats(currentTypeName, editedTypeName, saveStats)) {
				// シーン内にある同タイプのプレイヤー参照も新しい名前へ揃える。
				for (const auto& object : sceneObjects_) {
					if (PlayerComponent* scenePlayer = object->GetComponent<PlayerComponent>();
					    scenePlayer && scenePlayer->GetPlayerTypeName() == currentTypeName) {
						scenePlayer->SetPlayerTypeName(editedTypeName);
					}
				}
				playerTypeEditMessage_ = "プレイヤータイプを改名しました：" + editedTypeName;
			} else {
				playerTypeEditMessage_ = "改名できませんでした。同じ名前が使われている可能性があります。";
			}
		}
	}
	ImGui::SameLine();
	// Default は設定ファイル欠損時にも使う基準タイプなので削除させない。
	const bool canDeletePlayerType = currentTypeName != "Default";
	if (!canDeletePlayerType) {
		ImGui::BeginDisabled();
	}
	if (ImGui::Button("プレイヤータイプを削除")) {
		ImGui::OpenPopup("プレイヤータイプの削除###Delete Player Type?");
	}
	if (!canDeletePlayerType) {
		ImGui::EndDisabled();
	}
	if (ImGui::BeginPopupModal("プレイヤータイプの削除###Delete Player Type?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("「%s」を削除しますか？", currentTypeName.c_str());
		ImGui::TextDisabled("このタイプを使うプレイヤーは既定のタイプに切り替わります。");
		if (ImGui::Button("削除", ImVec2(120.0f, 0.0f))) {
			if (DeletePlayerStats(currentTypeName)) {
				// 削除したタイプへの参照を残さないよう、対象プレイヤーへDefault設定を適用する。
				const PlayerStats defaultStats = LoadPlayerStats("Default");
				for (const auto& object : sceneObjects_) {
					PlayerComponent* scenePlayer = object->GetComponent<PlayerComponent>();
					if (!scenePlayer || scenePlayer->GetPlayerTypeName() != currentTypeName) {
						continue;
					}
					scenePlayer->SetPlayerTypeName("Default");
					scenePlayer->ApplyStats(
						defaultStats,
						ApplyPlayerStatusItems(defaultStats, LoadPlayerStatusItemDefinitions()));
					if (PlayerAttackComponent* attack = object->GetComponent<PlayerAttackComponent>()) {
						ApplyPlayerAttackSlots(
							attack, defaultStats, LoadPlayerAttackDefinitions());
					}
					if (Object3dComponent* object3d = object->GetComponent<Object3dComponent>()) {
						if (!defaultStats.modelFilePath.empty() &&
						    !ModelManager::GetInstance()->FindModel(defaultStats.modelFilePath)) {
							ModelManager::GetInstance()->LoadModel(
								defaultStats.modelFilePath, defaultStats.isAnimationModel, defaultStats.modelDirectory);
						}
						if (Model* model = ModelManager::GetInstance()->FindModel(defaultStats.modelFilePath)) {
							object3d->SetModel(defaultStats.modelFilePath);
							object3d->SetDrawSkeleton(model->GetIsAnimation());
						}
					}
				}
				std::fill(playerTypeNameBuffer_.begin(), playerTypeNameBuffer_.end(), '\0');
				const std::string defaultTypeName = "Default";
				std::memcpy(playerTypeNameBuffer_.data(), defaultTypeName.data(), defaultTypeName.size());
				selectedPlayerTypeIndex_ = 0;
				playerTypeEditMessage_ = "プレイヤータイプを削除しました：" + currentTypeName;
			} else {
				playerTypeEditMessage_ = "削除できませんでした。";
			}
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("キャンセル", ImVec2(120.0f, 0.0f))) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (!playerTypeEditMessage_.empty()) {
		ImGui::TextWrapped("%s", playerTypeEditMessage_.c_str());
	}

#else
	(void)selectedObject;
	(void)player;
	(void)stats;
	(void)statsChanged;
	(void)statusSlotsChanged;
#endif
}

void BaseScene::ReloadPlayerAttackInspectorCache() {
	cachedPlayerAttackNames_ = LoadPlayerAttackNames();
	if (cachedPlayerAttackNames_.empty()) {
		cachedPlayerAttackNames_.push_back("Straight");
	}
	cachedPlayerAttackStats_.clear();
	cachedPlayerAttackStats_.reserve(cachedPlayerAttackNames_.size());
	for (const std::string& attackName : cachedPlayerAttackNames_) {
		cachedPlayerAttackStats_.push_back(LoadPlayerAttackStats(attackName));
	}
	if (selectedPlayerAttackTypeIndex_ >= static_cast<int32_t>(cachedPlayerAttackNames_.size())) {
		selectedPlayerAttackTypeIndex_ = 0;
	}
	std::fill(playerAttackNameBuffer_.begin(), playerAttackNameBuffer_.end(), '\0');
	isPlayerAttackCacheLoaded_ = true;
}

PlayerAttackStats* BaseScene::FindCachedPlayerAttackStats(const std::string& attackName) {
	if (!isPlayerAttackCacheLoaded_) {
		ReloadPlayerAttackInspectorCache();
	}
	const std::string targetName = attackName.empty() ? "Straight" : attackName;
	for (PlayerAttackStats& stats : cachedPlayerAttackStats_) {
		if (stats.name == targetName) {
			return &stats;
		}
	}
	return nullptr;
}

void BaseScene::DrawPlayerAttackInspector() {
#ifdef USE_IMGUI
	if (!ImGui::Begin("プレイヤー攻撃の詳細###Player Attack Inspector")) {
		ImGui::End();
		return;
	}

	if (!isPlayerAttackCacheLoaded_) {
		ReloadPlayerAttackInspectorCache();
	}
	if (ImGui::Button("読み込み")) {
		ReloadPlayerAttackInspectorCache();
	}
	ImGui::SameLine();
	ImGui::Text("参照元：%s", kPlayerAttackStatusFilePath);

	if (selectedPlayerAttackTypeIndex_ >= static_cast<int32_t>(cachedPlayerAttackNames_.size())) {
		selectedPlayerAttackTypeIndex_ = 0;
	}

	std::vector<const char*> attackLabels = MakeLabelPointers(cachedPlayerAttackNames_);
	if (ImGui::Combo("攻撃タイプ", &selectedPlayerAttackTypeIndex_, attackLabels.data(), static_cast<int32_t>(attackLabels.size()))) {
		std::fill(playerAttackNameBuffer_.begin(), playerAttackNameBuffer_.end(), '\0');
	}
	PlayerAttackStats* attackStats = selectedPlayerAttackTypeIndex_ < static_cast<int32_t>(cachedPlayerAttackStats_.size()) ? &cachedPlayerAttackStats_[selectedPlayerAttackTypeIndex_] : nullptr;
	if (!attackStats) {
		ImGui::Text("攻撃データがありません。");
		ImGui::End();
		return;
	}

	if (playerAttackNameBuffer_[0] == '\0') {
		const size_t copyLength = (std::min)(attackStats->name.size(), playerAttackNameBuffer_.size() - 1);
		std::memcpy(playerAttackNameBuffer_.data(), attackStats->name.data(), copyLength);
		playerAttackNameBuffer_[copyLength] = '\0';
	}
	ImGui::InputText("攻撃名", playerAttackNameBuffer_.data(), playerAttackNameBuffer_.size());

	std::vector<std::string> levelNames = GetPlayerAttackLevels();
	if (selectedPlayerAttackLevelIndex_ >= static_cast<int32_t>(levelNames.size())) {
		selectedPlayerAttackLevelIndex_ = 0;
	}
	std::vector<const char*> levelLabels = MakeLabelPointers(levelNames);
	ImGui::Combo("レベル", &selectedPlayerAttackLevelIndex_, levelLabels.data(), static_cast<int32_t>(levelLabels.size()));

	PlayerAttackLevelStats* selectedLevel = nullptr;
	for (PlayerAttackLevelStats& levelStats : attackStats->levels) {
		if (levelStats.level == levelNames[selectedPlayerAttackLevelIndex_]) {
			selectedLevel = &levelStats;
			break;
		}
	}
	if (!selectedLevel) {
		attackStats->levels.push_back(MakeDefaultPlayerAttackLevelStats(levelNames[selectedPlayerAttackLevelIndex_]));
		selectedLevel = &attackStats->levels.back();
	}

	bool changed = false;
	// 表示名とは独立した安定IDから、発射アルゴリズムを選択する。
	static constexpr std::array<const char*, 9> kAttackPatternIds = {
		"default", "magatama", "orbit", "poison_cloud", "flame_field",
		"sky_laser", "boomerang", "ricochet", "claw_slash"};
	static constexpr std::array<const char*, kAttackPatternIds.size()> kAttackPatternLabels = {
		"標準", "勾玉", "周回", "毒雲", "炎の範囲攻撃",
		"空からのレーザー", "ブーメラン", "跳弾", "爪の斬撃"};
	int32_t patternIndex = 0;
	for (int32_t index = 0; index < static_cast<int32_t>(kAttackPatternIds.size()); ++index) {
		if (attackStats->patternId == kAttackPatternIds[index]) {
			patternIndex = index;
			break;
		}
	}
	if (ImGui::Combo("攻撃パターン", &patternIndex, kAttackPatternLabels.data(),
		static_cast<int32_t>(kAttackPatternLabels.size()))) {
		attackStats->patternId = kAttackPatternIds[patternIndex];
		changed = true;
	}
	if (ImGui::CollapsingHeader("上位進化の条件###Super Condition", ImGuiTreeNodeFlags_DefaultOpen)) {
		std::vector<std::string> statusItemNames = LoadPlayerStatusItemNames();
		std::vector<std::string> statusItemLabels;
		statusItemLabels.reserve(statusItemNames.size() + 1);
		statusItemLabels.push_back("なし");
		statusItemLabels.insert(statusItemLabels.end(), statusItemNames.begin(), statusItemNames.end());
		int32_t statusItemIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(statusItemNames.size()); ++index) {
			if (statusItemNames[index] == attackStats->superConditionStatusName) {
				statusItemIndex = index + 1;
				break;
			}
		}
		std::vector<const char*> statusItemLabelPointers = MakeLabelPointers(statusItemLabels);
		if (ImGui::Combo("必要な能力強化アイテム", &statusItemIndex, statusItemLabelPointers.data(), static_cast<int32_t>(statusItemLabelPointers.size()))) {
			attackStats->superConditionStatusName = statusItemIndex == 0 ? "" : statusItemNames[statusItemIndex - 1];
			changed = true;
		}

		std::vector<std::string> statusLevels = GetPlayerStatusItemLevels();
		int32_t statusLevelIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(statusLevels.size()); ++index) {
			if (statusLevels[index] == attackStats->superConditionStatusLevel) {
				statusLevelIndex = index;
				break;
			}
		}
		std::vector<const char*> statusLevelLabels = MakeLabelPointers(statusLevels);
		if (ImGui::Combo("必要な強化レベル", &statusLevelIndex, statusLevelLabels.data(), static_cast<int32_t>(statusLevelLabels.size()))) {
			attackStats->superConditionStatusLevel = statusLevels[statusLevelIndex];
			changed = true;
		}
		if (attackStats->superConditionStatusName.empty()) {
			ImGui::TextDisabled("上位進化は無効です。");
		} else {
			ImGui::TextWrapped("%s をレベル %s 以上で装備すると上位レベルを使用します。", attackStats->superConditionStatusName.c_str(), attackStats->superConditionStatusLevel.c_str());
		}
	}
	ImGui::Separator();
	changed |= InputTextMultilineString("選択時の説明", selectedLevel->choiceDescription);
	if (playerAttackLevel::IsSuper(selectedLevel->level)) {
		// Superは見た目を区別できるよう、通常レベルとは別の画像を保持する。
		changed |= SelectionTextureCombo("上位進化の選択画像", selectedLevel->choiceTextureFilePath);
	} else {
		// Lv1～5は攻撃ごとの共通画像を編集し、レベル変更による画像差を作らない。
		changed |= SelectionTextureCombo("選択画像（レベル1～5）", attackStats->choiceTextureFilePath);
	}
	ImGui::TextDisabled("このレベルが候補に出たときに表示します。空欄の場合は既定の説明を使います。");
	changed |= ImGui::DragFloat("攻撃力", &selectedLevel->attack, 1.0f, 0.0f, 100000.0f);
	changed |= ImGui::DragFloat("移動速度", &selectedLevel->speed, 0.01f, 0.0f, 100.0f);
	changed |= ImGui::DragFloat("大きさ（%）", &selectedLevel->size, 1.0f, 0.0f, 100000.0f);
	changed |= ImGui::DragInt("発射数", &selectedLevel->shotCount, 1.0f, 1, 32);
	// 弾数を変更した直後も、角度と発射位置を同じ弾番号で編集できるよう配列数を同期する。
	while (static_cast<int32_t>(selectedLevel->angles.size()) < selectedLevel->shotCount) {
		selectedLevel->angles.push_back(0.0f);
	}
	while (static_cast<int32_t>(selectedLevel->angles.size()) > selectedLevel->shotCount) {
		selectedLevel->angles.pop_back();
	}
	while (static_cast<int32_t>(selectedLevel->spawnOffsets.size()) < selectedLevel->shotCount) {
		selectedLevel->spawnOffsets.push_back(
		    selectedLevel->spawnOffsets.empty() ? Vector3{0.0f, 0.5f, 1.2f} : selectedLevel->spawnOffsets.back());
	}
	while (static_cast<int32_t>(selectedLevel->spawnOffsets.size()) > selectedLevel->shotCount) {
		selectedLevel->spawnOffsets.pop_back();
	}
	for (int32_t index = 0; index < selectedLevel->shotCount; ++index) {
		// 角度と位置を弾ごとに隣接表示し、同じ番号の設定であることを分かりやすくする。
		std::string label = "Shot Angle " + std::to_string(index + 1);
		changed |= ImGui::DragFloat(label.c_str(), &selectedLevel->angles[index], 1.0f, -180.0f, 180.0f);
		label = "Shot " + std::to_string(index + 1) + " Spawn Offset";
		changed |= ImGui::DragFloat3(label.c_str(), &selectedLevel->spawnOffsets[index].x, 0.05f, -100.0f, 100.0f);
	}
	ImGui::TextDisabled("ローカル座標：Xは右、Yは上、Zは前");

	const std::vector<std::string> loadedModels = CollectAllLoadedModelNames();
	if (!loadedModels.empty()) {
		int32_t modelIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(loadedModels.size()); ++index) {
			if (loadedModels[index] == selectedLevel->modelFilePath) {
				modelIndex = index;
				break;
			}
		}
		std::vector<const char*> modelLabels = MakeLabelPointers(loadedModels);
		if (ImGui::Combo("攻撃モデル", &modelIndex, modelLabels.data(), static_cast<int32_t>(modelLabels.size()))) {
			selectedLevel->modelFilePath = loadedModels[modelIndex];
			changed = true;
		}
	} else {
		ImGui::Text("読み込み済みモデルがありません。");
	}
	changed |= ImGui::Checkbox("追尾", &selectedLevel->homing);
	changed |= ImGui::SliderFloat("追尾精度", &selectedLevel->homingAccuracy, 0.0f, 1.0f);
	changed |= ImGui::DragFloat("攻撃間隔", &selectedLevel->attackInterval, 0.01f, 0.01f, 100.0f);
	changed |= ImGui::DragFloat("寿命（秒）", &selectedLevel->lifeTime, 0.01f, 0.01f, 100.0f);
	changed |= ImGui::DragFloat("移動距離", &selectedLevel->travelDistance, 0.1f, 0.1f, 1000.0f);
	changed |= ImGui::DragInt("貫通回数", &selectedLevel->pierceCount, 1.0f, 0, 1000);
	changed |= ImGui::SliderInt("ノックバック", &selectedLevel->knockback, 0, 3);
	ImGui::TextDisabled("0：なし、1：弱、2：中、3：強");
	changed |= ImGui::Checkbox("無限貫通", &selectedLevel->infinitePierce);

	const std::string currentAttackName = cachedPlayerAttackNames_[selectedPlayerAttackTypeIndex_];
	if (changed) {
		attackStats->name = currentAttackName;
		for (const auto& object : sceneObjects_) {
			PlayerAttackComponent* attack = object->GetComponent<PlayerAttackComponent>();
			if (attack) {
				attack->UpdateAttackStatsByName(currentAttackName, *attackStats);
			}
		}
	}
	if (ImGui::Button("攻撃タイプを保存")) {
		const std::string saveName = playerAttackNameBuffer_.data();
		const std::string finalName = saveName.empty() ? currentAttackName : saveName;
		attackStats->name = finalName;
		SavePlayerAttackStats(finalName, *attackStats);
		gameplayHud_.InvalidateAttackTextures();
		cachedPlayerAttackNames_[selectedPlayerAttackTypeIndex_] = finalName;
		std::fill(playerAttackNameBuffer_.begin(), playerAttackNameBuffer_.end(), '\0');
	}

	ImGui::End();
#endif
}

} // namespace SVEngine


