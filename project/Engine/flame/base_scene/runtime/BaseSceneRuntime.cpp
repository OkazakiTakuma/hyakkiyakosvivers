#include <cstdint>
#include "base_scene/BaseScene.h"
#include "AudioManager.h"
#include "helpers/BaseSceneCollisionHelpers.h"
#include "helpers/BaseSceneEditorGeometry.h"
#include "repositories/EnemyStatusRepository.h"
#include "repositories/ParticlePresetRepository.h"
#include "MathConstants.h"
#include "model/ModelManager.h"
#include "PostEffect.h"
#include "repositories/PlayerStatusRepository.h"
#include "SceneManager.h"
#include "StringUtility.h"
#include "particle/TrailRenderer.h"
#include "helpers/SceneUiUtility.h"
#include "LineDrawer.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>
#include <random>
#include <unordered_set>
#include <Xinput.h>
#ifdef USE_IMGUI
#include "../../../../../imgui/ImGuizmo.h"
#endif

namespace SVEngine {

void BaseScene::ApplyCamera(Camera* camera) {
	if (!camera) {
		return;
	}

	const float clientWidth = static_cast<float>(Input::GetInstance()->GetClientWidth());
	const float clientHeight = static_cast<float>(Input::GetInstance()->GetClientHeight());
	float aspectRatio = clientWidth > 0.0f && clientHeight > 0.0f ? clientWidth / clientHeight : 1.0f;
#ifdef USE_IMGUI
	const float gameViewAspectRatio = ImGuiManager::GetInstance()->GetGameViewAspectRatio();
	if ((!sceneManager_ || !sceneManager_->IsDemoPlayActive()) && gameViewAspectRatio > 0.0f) {
		aspectRatio = gameViewAspectRatio;
	}
#endif
	camera->SetAspectRatio(aspectRatio);
	camera->Update();
	Object3dCommon::GetInstance()->SetDefaultCamera(camera);
	SkyBoxCommon::GetInstance()->SetDefaultCamera(camera);
	ParticleManager::GetInstance()->SetCamera(camera);
	for (const auto& object : sceneObjects_) {
		if (Object3dComponent* object3dComponent = object->GetComponent<Object3dComponent>()) {
			if (!object3dComponent->IsEnabled()) continue;
			object3dComponent->SetCamera(camera);
			// カメラ変更は描画情報だけを同期し、アニメーション時間を再加算しない。
			object3dComponent->SyncRenderState();
		}
	}
}

/// <summary>
/// 現在選択されているアクティブカメラを反映します。
/// </summary>
void BaseScene::ApplyActiveCamera() {
	if (wavePlacementCamera_) {
		ApplyCamera(&*wavePlacementCamera_);
		return;
	}
	if (!sceneEditorState_.HasActiveCamera()) {
		ApplyCamera(fallbackCamera_);
		return;
	}

	Entity* cameraObject = FindObjectByName(sceneEditorState_.GetActiveCameraName());
	if (!cameraObject) {
		sceneEditorState_.ClearActiveCamera();
		ApplyCamera(fallbackCamera_);
		return;
	}

	CameraComponent* cameraComponent = cameraObject->GetComponent<CameraComponent>();
	if (!cameraComponent || !cameraComponent->IsEnabled() || !cameraComponent->GetCamera()) {
		sceneEditorState_.ClearActiveCamera();
		ApplyCamera(fallbackCamera_);
		return;
	}

	cameraComponent->Update();
	ApplyCamera(cameraComponent->GetCamera());
}

/// <summary>
/// カメラの追従対象リンクを名前から解決します。
/// </summary>
void BaseScene::ResolveCameraLinks() {
	for (Entity* object : sceneObjects_.GetEntitiesWith<CameraComponent>()) {
		CameraComponent* cameraComponent = object->GetComponent<CameraComponent>();
		if (!cameraComponent || !cameraComponent->IsEnabled() || cameraComponent->GetFollowTargetName().empty()) {
			continue;
		}
		Entity* resolvedTarget = cameraComponent->GetFollowTarget();
		if (resolvedTarget && resolvedTarget != object &&
		    resolvedTarget->GetName() == cameraComponent->GetFollowTargetName()) {
			// 削除時と設定名変更時に参照が解除されるため、有効なリンクは再検索しない。
			continue;
		}

		Entity* target = FindObjectByName(cameraComponent->GetFollowTargetName());
		// 解決失敗時も古いアドレスを残さず、名前だけを次回の再解決用に維持する。
		cameraComponent->SetResolvedFollowTarget(target != object ? target : nullptr);
	}
}

void BaseScene::ResolveEnemySpawnPointLinks() {
	Entity* firstPlayer = nullptr;
	bool searchedFirstPlayer = false;
	auto findFirstPlayer = [&]() -> Entity* {
		if (!searchedFirstPlayer) {
			searchedFirstPlayer = true;
			const auto& players = sceneObjects_.GetEntitiesWith<PlayerComponent>();
			firstPlayer = players.empty() ? nullptr : players.front();
		}
		return firstPlayer;
	};

	for (Entity* object : sceneObjects_.GetEntitiesWith<EnemySpawnPointComponent>()) {
		EnemySpawnPointComponent* spawnPoint = object->GetComponent<EnemySpawnPointComponent>();
		if (!spawnPoint || !spawnPoint->IsEnabled()) {
			continue;
		}

		Entity* target = spawnPoint->GetTarget();
		const bool targetLinkIsValid = target &&
			(spawnPoint->GetTargetName().empty() || target->GetName() == spawnPoint->GetTargetName());
		if (!targetLinkIsValid) {
			target = spawnPoint->GetTargetName().empty()
				? findFirstPlayer()
				: FindObjectByName(spawnPoint->GetTargetName());
		}
		if (target && target != spawnPoint->GetTarget()) {
			spawnPoint->SetTarget(target);
			if (spawnPoint->GetTargetName().empty()) {
				spawnPoint->SetTargetName(target->GetName());
			}
		} else if (!target) {
			spawnPoint->SetTarget(nullptr);
		}

		Camera* camera = spawnPoint->GetCamera();
		if (!camera && !spawnPoint->GetCameraName().empty()) {
			Entity* cameraObject = FindObjectByName(spawnPoint->GetCameraName());
			CameraComponent* cameraComponent = cameraObject ? cameraObject->GetComponent<CameraComponent>() : nullptr;
			if (cameraComponent && cameraComponent->IsEnabled()) {
				camera = cameraComponent->GetCamera();
			}
		}
		if (!camera && Object3dCommon::GetInstance()) {
			camera = Object3dCommon::GetInstance()->GetDefaultCamera();
		}
		spawnPoint->SetCamera(camera);
	}
}

void BaseScene::ResolveEnemyLinks() {
	Entity* firstPlayer = nullptr;
	bool searchedFirstPlayer = false;
	auto findFirstPlayer = [&]() -> Entity* {
		if (!searchedFirstPlayer) {
			searchedFirstPlayer = true;
			const auto& players = sceneObjects_.GetEntitiesWith<PlayerComponent>();
			firstPlayer = players.empty() ? nullptr : players.front();
		}
		return firstPlayer;
	};

	for (Entity* object : sceneObjects_.GetEntitiesWith<EnemyComponent>()) {
		EnemyComponent* enemy = object->GetComponent<EnemyComponent>();
		if (!enemy || !enemy->IsEnabled()) {
			continue;
		}

		Entity* target = enemy->GetTarget();
		const bool targetLinkIsValid = target &&
			(enemy->GetTargetName().empty() || target->GetName() == enemy->GetTargetName());
		if (!targetLinkIsValid) {
			target = enemy->GetTargetName().empty()
				? findFirstPlayer()
				: FindObjectByName(enemy->GetTargetName());
		}
		if (target && target != enemy->GetTarget()) {
			enemy->SetTarget(target);
			if (enemy->GetTargetName().empty()) {
				enemy->SetTargetName(target->GetName());
			}
		} else if (!target) {
			enemy->SetTarget(nullptr);
		}
	}
}

void BaseScene::BeginRuntimeBossEncounter(const Entity& boss) {
	enemySpawnSystem_.BeginBossEncounter(boss.GetName());
	AudioManager::GetInstance().PlayEvent(SoundEvent::kBossAppear);
}

std::optional<BaseScene::WavePlaytestCamera> BaseScene::GetWavePlaytestCamera() const {
	const auto* player = FindActivePlayer();
	const Entity* cameraObject = FindObjectByName(sceneEditorState_.GetActiveCameraName());
	const auto* component = cameraObject ? cameraObject->GetComponent<CameraComponent>() : nullptr;
	if (!player || !player->GetOwner() || !component || !component->IsEnabled() || !component->GetCamera()) {
		return std::nullopt;
	}
	// カメラの値をスナップショットとして取得し、テストのプレイヤー位置に相対化する。
	Camera camera = *component->GetCamera();
	return WavePlaytestCamera{
		camera.GetTranslate() - player->GetOwner()->GetTransform().translate,
		camera.GetRotate(), camera.GetFovY(), camera.GetNearClip(), camera.GetFarClip()};
}

void BaseScene::InitializeWavePlaytest(const EnemyWave& wave, const std::string& playerType,
	const WavePlaytestCamera& cameraSettings, bool editPlacement) {
	ModelManager::GetInstance()->LoadModel("terrain.obj", false, "/3d/Stage/Terrain");
	if (auto* floor = CreateEditorObject(EditorCreateType::kLoadedModel, "terrain.obj")) {
		// テスト中は地形の衝突を入れず、配置したウェーブの動きを確認できる平面を表示する。
		float halfExtent = editPlacement ? 160.0f : 40.0f;
		for (const auto& member : wave) {
			halfExtent = (std::max)(halfExtent, (std::max)(std::fabs(member.offset.x), std::fabs(member.offset.z)) + 12.0f);
		}
		floor->GetTransform().scale = {halfExtent / 10.0f, 0.01f, halfExtent / 10.0f};
		floor->GetTransform().translate.y = -0.05f;
		floor->Update();
	}

	Entity* player = CreateEditorObject(EditorCreateType::kPlayer, playerType);
	if (!player) {
		return;
	}
	if (auto* model = player->GetComponent<Object3dComponent>()) {
		model->SetDrawSkeleton(false);
	}
	if (auto* camera = player->GetComponent<CameraComponent>()) {
		camera->SetLocalOffset(cameraSettings.offset);
		camera->SetOverrideRotation(cameraSettings.rotation);
		camera->SetFovY(cameraSettings.fovY);
		camera->SetNearClip(cameraSettings.nearClip);
		camera->SetFarClip(cameraSettings.farClip);
	}
	const Vector3 origin = player->GetTransform().translate;
	if (editPlacement) {
		wavePlacementCamera_.emplace();
		wavePlacementCamera_->SetTranslate(origin + cameraSettings.offset);
		wavePlacementCamera_->SetRotate(cameraSettings.rotation);
		wavePlacementCamera_->SetFovY(cameraSettings.fovY);
		wavePlacementCamera_->SetNearClip(cameraSettings.nearClip);
		wavePlacementCamera_->SetFarClip((std::max)(cameraSettings.farClip, 250.0f));
		SyncWavePlacementEnemies(wave, player);
	} else {
		for (const auto& member : wave) {
			CreateRuntimeEnemy(member.enemyType, origin + member.offset, player, {}, &member);
		}
	}
	sceneEditorState_.ClearSelection();
	ApplyActiveCamera();
}

void BaseScene::SyncWavePlacementEnemies(const EnemyWave& wave, Entity* player) {
	const bool rebuild = wave.size() != wavePlacementEnemies_.size() ||
		!std::equal(wave.begin(), wave.end(), wavePlacementEnemies_.begin(),
			[](const EnemyWaveMember& member, const WavePlacementEnemy& placement) {
				return member.enemyType == placement.type;
			});
	const Vector3 origin = player->GetTransform().translate;
	if (rebuild) {
		if (!wavePlacementEnemies_.empty()) {
			SpriteCommon::GetInstance()->GetDxCommon()->FlushGPU();
			sceneObjects_.erase(std::remove_if(sceneObjects_.begin(), sceneObjects_.end(),
				[](const std::unique_ptr<Entity>& object) { return object->GetComponent<EnemyComponent>() != nullptr; }),
				sceneObjects_.end());
		}
		wavePlacementEnemies_.clear();
		wavePlacementDraggedIndex_ = -1;
		for (const auto& member : wave) {
			auto* object = CreateRuntimeEnemy(member.enemyType, origin + member.offset, player, {}, &member);
			wavePlacementEnemies_.push_back({object, member.enemyType, LoadEnemyStats(member.enemyType).sizeScale});
		}
	}
	for (size_t index = 0; index < wave.size(); ++index) {
		const auto& member = wave[index];
		const auto& placement = wavePlacementEnemies_[index];
		const float scale = 0.75f * (member.stats ? member.stats->sizeScale : placement.defaultSize);
		auto& transform = placement.object->GetTransform();
		transform.scale = {scale, scale, scale};
		transform.translate = origin + member.offset;
		if (auto* model = placement.object->GetComponent<Object3dComponent>()) {
			model->SetCamera(&*wavePlacementCamera_);
			model->SyncRenderState();
		}
	}
}

void BaseScene::StartBossEncounter(
	const EnemySpawnPointComponent::BossEncounterSettings& bossSettings, Entity* player) {
	if (player) {
		// ボス生成より先にプレイヤーを戦闘位置へ移し、落下速度を残さない。
		player->GetTransform().translate = bossSettings.playerWarpPosition;
		if (GravityComponent* gravity = player->GetComponent<GravityComponent>()) {
			gravity->ResetVelocity();
		}
	}

	// ボス戦へ通常敵や途中の中ボスを持ち越さないよう、全EnemyComponentを即時除去する。
	// erase中はunique_ptrの並び替えが発生するため、事前走査で全参照を安全に解除する。
	for (const auto& object : sceneObjects_) {
		if (object->GetComponent<EnemyComponent>()) {
			ClearEntityReferences(object.get());
		}
	}
	sceneObjects_.erase(
	    std::remove_if(sceneObjects_.begin(), sceneObjects_.end(), [](const std::unique_ptr<Entity>& object) {
		    return object->GetComponent<EnemyComponent>() != nullptr;
	    }),
	    sceneObjects_.end()
	);
	sceneEditorState_.ClearSelection();
	for (const auto& object : sceneObjects_) {
		if (EnemySpawnPointComponent* spawnPoint = object->GetComponent<EnemySpawnPointComponent>()) {
			spawnPoint->SetBossEncounterActive(true);
		}
	}
	CreateBossArenaWalls(bossSettings);

	Entity* bossObject = CreateRuntimeEnemy(bossSettings.enemyTypeName, bossSettings.bossPosition, player);
	if (bossObject) {
		activeBossArena_ = bossSettings;
		BeginRuntimeBossEncounter(*bossObject);
		BeginBossEntrancePresentation(*bossObject, player);
	}
}

void BaseScene::UpdateEnemySpawning() {
	EnemySpawnUpdateResult updateResult = enemySpawnSystem_.Update(
		sceneObjects_,
		IsLevelUpSelectionActive(),
		!bossAcquisitionOfferQueue_.empty());
	if (updateResult.stageCleared) {
		if (!sceneManager_ || !sceneManager_->IsDebugBattleActive()) {
			gameplaySession_.MarkStageCleared();
		}
		return;
	}

	if (updateResult.hasBossEncounterRequest) {
		const auto& request = updateResult.bossEncounter;
		StartBossEncounter(request.settings, request.player);
		return;
	}

	for (const EnemySpawnRequest& request : updateResult.enemyRequests) {
		Vector3 spawnPosition = request.position;
		// ステージ2では画面外の生成候補も上下の壁より内側へ収める。
		if (!request.waveMember && sceneManager_ && sceneManager_->GetSelectedGameplayStageId() == "stage2") {
			constexpr float kStage2SpawnLimitZ = 8.5f;
			spawnPosition.z = std::clamp(spawnPosition.z, -kStage2SpawnLimitZ, kStage2SpawnLimitZ);
		}
		CreateRuntimeEnemy(request.enemyTypeName, spawnPosition, request.target, request.statMultipliers, request.waveMember);
	}
}

namespace {
constexpr float kBossEntranceDuration = 2.65f;

float BossEntranceSaturate(float value) {
	return (std::clamp)(value, 0.0f, 1.0f);
}

float BossEntranceSmoothStep(float value) {
	value = BossEntranceSaturate(value);
	return value * value * (3.0f - 2.0f * value);
}
}

void BaseScene::BeginBossEntrancePresentation(Entity& boss, Entity* player) {
	bossEntrancePresentation_.active = true;
	bossEntrancePresentation_.bossObjectName = boss.GetName();
	bossEntrancePresentation_.playerObjectName = player ? player->GetName() : "";
	bossEntrancePresentation_.elapsedSeconds = 0.0f;
	if (Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera()) {
		bossEntrancePresentation_.cameraFovY = camera->GetFovY();
	}
	bossEntrancePresentation_.finalTransform = boss.GetTransform();

	EulerTransform entranceTransform = bossEntrancePresentation_.finalTransform;
	entranceTransform.translate.y += 5.5f;
	entranceTransform.rotate.y += mathConstants::kPi;
	entranceTransform.scale = 0.22f * entranceTransform.scale;
	boss.GetTransform() = entranceTransform;
	if (Object3dComponent* object3d = boss.GetComponent<Object3dComponent>()) {
		object3d->SyncRenderState();
	}

	if (!bossEntranceBarSprite_) {
		bossEntranceBarSprite_ = sceneUiUtility::CreateColorSprite();
		bossEntranceAccentSprite_ = sceneUiUtility::CreateColorSprite();
		bossEntranceTitleTextObject_ = sceneUiUtility::CreateHeadingText(
			"強敵出現", 52.0f, {1.0f, 0.88f, 0.70f, 1.0f}, DWRITE_FONT_WEIGHT_BOLD);
	}
	SetGameplayMode(GameplayMode::kIntro);
}

void BaseScene::UpdateBossEntrancePresentation() {
	if (!bossEntrancePresentation_.active) {
		return;
	}

	Entity* boss = FindObjectByName(bossEntrancePresentation_.bossObjectName);
	if (!boss) {
		if (Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera()) {
			camera->SetFovY(bossEntrancePresentation_.cameraFovY);
		}
		bossEntrancePresentation_ = {};
		PostEffect::GetInstance()->SetCinematicRadialBlur(0.0f);
		SetGameplayMode(GameplayMode::kPlaying);
		return;
	}

	bossEntrancePresentation_.elapsedSeconds += GameTime::GetUnscaledDeltaTime();
	const float normalizedTime = BossEntranceSaturate(
		bossEntrancePresentation_.elapsedSeconds / kBossEntranceDuration);
	const float descent = BossEntranceSmoothStep((normalizedTime - 0.08f) / 0.58f);
	const float remaining = 1.0f - descent;
	const float impactPulse = std::sin(BossEntranceSaturate((normalizedTime - 0.58f) / 0.20f) * mathConstants::kPi);

	EulerTransform transform = bossEntrancePresentation_.finalTransform;
	transform.translate.y += remaining * remaining * 5.5f;
	transform.rotate.y += remaining * mathConstants::kPi;
	const float scale = 0.22f + descent * 0.78f + impactPulse * 0.10f;
	transform.scale = scale * bossEntrancePresentation_.finalTransform.scale;
	boss->GetTransform() = transform;
	if (Object3dComponent* object3d = boss->GetComponent<Object3dComponent>()) {
		object3d->SyncRenderState();
	}

	// 通常の追従カメラを先に反映した後、このフレームだけボスへ寄った構図で上書きする。
	Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera();
	if (camera) {
		Entity* player = bossEntrancePresentation_.playerObjectName.empty()
			? nullptr
			: FindObjectByName(bossEntrancePresentation_.playerObjectName);
		Vector3 cameraSide = player
			? player->GetTransform().translate - bossEntrancePresentation_.finalTransform.translate
			: Vector3{0.0f, 0.0f, -1.0f};
		cameraSide.y = 0.0f;
		if (Length(cameraSide) <= mathConstants::kDirectionEpsilon) {
			cameraSide = {0.0f, 0.0f, -1.0f};
		} else {
			cameraSide = Normalize(cameraSide);
		}
		const float cameraPullback = 7.0f + (1.0f - normalizedTime) * 1.4f;
		const Vector3 cameraPosition = bossEntrancePresentation_.finalTransform.translate +
			cameraPullback * cameraSide + Vector3{0.0f, 3.2f, 0.0f};
		const Vector3 focus = bossEntrancePresentation_.finalTransform.translate + Vector3{0.0f, 0.85f, 0.0f};
		const Vector3 lookDirection = Normalize(focus - cameraPosition);
		camera->SetTranslate(cameraPosition);
		camera->SetRotate({
			-std::asin((std::clamp)(lookDirection.y, -1.0f, 1.0f)),
			std::atan2(lookDirection.x, lookDirection.z),
			0.0f});
		camera->SetFovY(0.50f - impactPulse * 0.06f);
		camera->Update();
	}

	PostEffect::GetInstance()->SetCinematicRadialBlur(impactPulse * 0.22f);
	if (normalizedTime >= 1.0f) {
		boss->GetTransform() = bossEntrancePresentation_.finalTransform;
		if (Object3dComponent* object3d = boss->GetComponent<Object3dComponent>()) {
			object3d->SyncRenderState();
		}
		bossEntrancePresentation_.active = false;
		PostEffect::GetInstance()->SetCinematicRadialBlur(0.0f);
		SetGameplayMode(GameplayMode::kPlaying);
		if (Camera* defaultCamera = Object3dCommon::GetInstance()->GetDefaultCamera()) {
			defaultCamera->SetFovY(bossEntrancePresentation_.cameraFovY);
		}
		ApplyActiveCamera();
	}
}

void BaseScene::DrawBossEntranceWorldEffect() {
	if (!bossEntrancePresentation_.active) {
		return;
	}
	const Entity* boss = FindObjectByName(bossEntrancePresentation_.bossObjectName);
	if (!boss) {
		return;
	}
	const float normalizedTime = BossEntranceSaturate(
		bossEntrancePresentation_.elapsedSeconds / kBossEntranceDuration);
	const float ringProgress = BossEntranceSmoothStep((normalizedTime - 0.48f) / 0.34f);
	if (ringProgress <= 0.0f || ringProgress >= 1.0f) {
		return;
	}

	constexpr int32_t kSegments = 56;
	const Vector3 center = bossEntrancePresentation_.finalTransform.translate + Vector3{0.0f, 0.045f, 0.0f};
	for (int32_t ring = 0; ring < 3; ++ring) {
		const float localProgress = BossEntranceSaturate(ringProgress - ring * 0.11f);
		const float radius = 0.7f + localProgress * (4.8f + ring * 0.8f);
		const float alpha = (1.0f - localProgress) * (0.72f - ring * 0.14f);
		const Vector4 color{1.0f, 0.24f + ring * 0.12f, 0.08f, alpha};
		Vector3 previous = center + Vector3{0.0f, 0.0f, radius};
		for (int32_t segment = 1; segment <= kSegments; ++segment) {
			const float angle = mathConstants::kTwoPi * segment / kSegments;
			const Vector3 point = center + radius * Vector3{std::sin(angle), 0.0f, std::cos(angle)};
			LineDrawer::GetInstance()->DrawLine(previous, point, color, true);
			previous = point;
		}
	}
}

void BaseScene::DrawBossEntrancePresentation2D() {
	if (!bossEntrancePresentation_.active || !bossEntranceBarSprite_ ||
		!bossEntranceAccentSprite_ || !bossEntranceTitleTextObject_) {
		return;
	}
	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (!dxCommon) {
		return;
	}
	const float width = static_cast<float>(dxCommon->GetRenderWidth());
	const float height = static_cast<float>(dxCommon->GetRenderHeight());
	const float normalizedTime = BossEntranceSaturate(
		bossEntrancePresentation_.elapsedSeconds / kBossEntranceDuration);
	const float fadeIn = BossEntranceSmoothStep(normalizedTime / 0.12f);
	const float fadeOut = 1.0f - BossEntranceSmoothStep((normalizedTime - 0.80f) / 0.20f);
	const float alpha = fadeIn * fadeOut;
	const float barHeight = height * 0.105f * fadeIn;

	SpriteCommon::GetInstance()->SetDraw(kBlendModeNormal);
	sceneUiUtility::DrawColorSprite(
		bossEntranceBarSprite_.get(), 0.0f, 0.0f, width, barHeight,
		{0.025f, 0.004f, 0.008f, 0.94f * alpha});
	sceneUiUtility::DrawColorSprite(
		bossEntranceBarSprite_.get(), 0.0f, height - barHeight, width, barHeight,
		{0.025f, 0.004f, 0.008f, 0.94f * alpha});
	sceneUiUtility::DrawColorSprite(
		bossEntranceAccentSprite_.get(), width * 0.23f, height * 0.69f,
		width * 0.54f, 2.0f + 2.0f * fadeIn,
		{1.0f, 0.18f, 0.05f, 0.82f * alpha});

	bossEntranceTitleTextObject_->GetTransform().translate = {width * 0.5f, height * 0.76f, 0.0f};
	if (TextComponent* text = bossEntranceTitleTextObject_->GetComponent<TextComponent>()) {
		text->SetColor({1.0f, 0.90f, 0.74f, alpha});
		text->SetFontSize(48.0f + 8.0f * (1.0f - fadeIn));
	}
	bossEntranceTitleTextObject_->Draw2D();
}

namespace {
constexpr const char* kBossArenaWallPrefix = "__BossArenaWall_";
}

void BaseScene::CreateBossArenaWalls(const EnemySpawnPointComponent::BossEncounterSettings& settings) {
	RemoveBossArenaWalls();
	if (!settings.arenaWallsEnabled) {
		return;
	}

	const float extent = (std::max)(2.0f, settings.arenaHalfExtent);
	const float height = (std::max)(0.5f, settings.arenaWallHeight);
	const float thickness = (std::max)(0.1f, settings.arenaWallThickness);
	const Vector3 center = settings.bossPosition;

	struct WallPlacement {
		const char* suffix;
		Vector3 position;
		Vector3 scale;
		Vector3 tangent;
	};
	const std::array<WallPlacement, 4> placements = {{
		{"North", {center.x, center.y + height * 0.5f, center.z + extent + thickness * 0.5f},
		 {extent + thickness, height * 0.5f, thickness * 0.5f}, {1.0f, 0.0f, 0.0f}},
		{"South", {center.x, center.y + height * 0.5f, center.z - extent - thickness * 0.5f},
		 {extent + thickness, height * 0.5f, thickness * 0.5f}, {1.0f, 0.0f, 0.0f}},
		{"East", {center.x + extent + thickness * 0.5f, center.y + height * 0.5f, center.z},
		 {thickness * 0.5f, height * 0.5f, extent + thickness}, {0.0f, 0.0f, 1.0f}},
		{"West", {center.x - extent - thickness * 0.5f, center.y + height * 0.5f, center.z},
		 {thickness * 0.5f, height * 0.5f, extent + thickness}, {0.0f, 0.0f, 1.0f}}
	}};
	const float barrierHalfLength = extent + thickness;

	for (const WallPlacement& placement : placements) {
		auto wall = std::make_unique<Entity>();
		wall->SetName(std::string(kBossArenaWallPrefix) + placement.suffix);
		wall->SetEditorType("RuntimeBossArenaWall");
		wall->GetTransform().translate = placement.position;
		wall->GetTransform().scale = placement.scale;

		OBBColliderComponent* collider = wall->AddComponent<OBBColliderComponent>();
		collider->SetHalfSize({1.0f, 1.0f, 1.0f});
		collider->SetPushBackEnabled(false);
		collider->SetDrawDebug(false);

		wall->Update();
		sceneObjects_.push_back(std::move(wall));

		// 添付の透過グラデーション画像を壁面全体へ貼り、光の筋が連なる結界として表示する。
		auto barrierVisual = std::make_unique<Entity>();
		barrierVisual->SetName(std::string(kBossArenaWallPrefix) + placement.suffix + "_Visual");
		barrierVisual->SetEditorType("RuntimeBossArenaVisual");
		barrierVisual->GetTransform().translate = placement.position;
		barrierVisual->GetTransform().rotate = placement.tangent.x != 0.0f
			? Vector3{}
			: Vector3{0.0f, mathConstants::kPi * 0.5f, 0.0f};
		barrierVisual->GetTransform().scale = {barrierHalfLength, height * 0.5f, 1.0f};

		Object3dComponent* visual = barrierVisual->AddComponent<Object3dComponent>();
		visual->CreatePlane(2.0f, 2.0f);
		visual->SetTexture("Resources/2d/Sprite/gradationLine.png");
		visual->SetColor({0.24f, 0.72f, 1.0f, 0.82f});
		visual->SetEmission({0.08f, 0.48f, 1.0f}, 2.4f);
		visual->SetLightingEnabled(false);
		visual->SetShadowEnabled(false);

		barrierVisual->Update();
		sceneObjects_.push_back(std::move(barrierVisual));
	}
}

void BaseScene::UpdateBossArenaWalls() {
	if (activeBossArena_ && !enemySpawnSystem_.IsBossAlive(sceneObjects_)) {
		RemoveBossArenaWalls();
		activeBossArena_.reset();
	}
}

void BaseScene::ConstrainPlayersToBossArena() {
	if (!activeBossArena_ || !activeBossArena_->arenaWallsEnabled) {
		return;
	}

	const auto* activeSettings = &*activeBossArena_;
	const float extent = (std::max)(2.0f, activeSettings->arenaHalfExtent);
	const float arenaMinX = activeSettings->bossPosition.x - extent;
	const float arenaMaxX = activeSettings->bossPosition.x + extent;
	const float arenaMinZ = activeSettings->bossPosition.z - extent;
	const float arenaMaxZ = activeSettings->bossPosition.z + extent;

	for (Entity* player : sceneObjects_.GetEntitiesWith<PlayerComponent>()) {
		const PlayerComponent* playerComponent = player ? player->GetComponent<PlayerComponent>() : nullptr;
		if (!playerComponent || !playerComponent->IsEnabled()) {
			continue;
		}

		// プレイヤーが持つすべての有効コライダーを囲むXZ範囲を求める。
		CollisionSpatialGrid::Bounds playerBounds{};
		bool hasBounds = false;
		if (const OBBColliderComponent* obb = player->GetComponent<OBBColliderComponent>();
		    obb && obb->IsEnabled()) {
			playerBounds = CollisionSpatialGrid::FromOBB(obb->GetWorldOBB());
			hasBounds = true;
		}
		if (const SphereColliderComponent* sphere = player->GetComponent<SphereColliderComponent>();
		    sphere && sphere->IsEnabled()) {
			const CollisionSpatialGrid::Bounds sphereBounds =
				CollisionSpatialGrid::FromSphere(sphere->GetWorldSphere());
			playerBounds = hasBounds
				? CollisionSpatialGrid::Merge(playerBounds, sphereBounds)
				: sphereBounds;
			hasBounds = true;
		}
		if (!hasBounds) {
			const Vector3 position = player->GetTransform().translate;
			playerBounds = CollisionSpatialGrid::FromCenterRadius(position, 0.0f);
		}

		Vector3 correction{};
		const float boundsWidth = playerBounds.maxX - playerBounds.minX;
		const float boundsDepth = playerBounds.maxZ - playerBounds.minZ;
		if (boundsWidth > extent * 2.0f) {
			correction.x = activeSettings->bossPosition.x -
				(playerBounds.minX + playerBounds.maxX) * 0.5f;
		} else if (playerBounds.minX < arenaMinX) {
			correction.x = arenaMinX - playerBounds.minX;
		} else if (playerBounds.maxX > arenaMaxX) {
			correction.x = arenaMaxX - playerBounds.maxX;
		}
		if (boundsDepth > extent * 2.0f) {
			correction.z = activeSettings->bossPosition.z -
				(playerBounds.minZ + playerBounds.maxZ) * 0.5f;
		} else if (playerBounds.minZ < arenaMinZ) {
			correction.z = arenaMinZ - playerBounds.minZ;
		} else if (playerBounds.maxZ > arenaMaxZ) {
			correction.z = arenaMaxZ - playerBounds.maxZ;
		}

		player->GetTransform().translate = player->GetTransform().translate + correction;
	}
}

void BaseScene::RemoveBossArenaWalls() {
	sceneObjects_.erase(
		std::remove_if(sceneObjects_.begin(), sceneObjects_.end(), [](const std::unique_ptr<Entity>& object) {
			return object && object->GetName().rfind(kBossArenaWallPrefix, 0) == 0;
		}),
		sceneObjects_.end());
}

void BaseScene::UpdateLoopingTerrain() {
	if (!sceneManager_) {
		return;
	}

	const std::string& stageId = sceneManager_->GetSelectedGameplayStageId();
	// ステージ1はX/Z両方向、ステージ2は壁に沿ったX方向だけを20単位で循環させる。
	const bool wrapsBothAxes = stageId == "default";
	const bool wrapsHorizontally = stageId == "stage2";
	const bool isStage2 = stageId == "stage2";
	if (!wrapsBothAxes && !wrapsHorizontally) {
		return;
	}

	Entity* playerObject = nullptr;
	Entity* centerTerrain = nullptr;
	for (const auto& object : sceneObjects_) {
		if (object->GetComponent<PlayerComponent>()) {
			playerObject = object.get();
		}
		if (object->GetName() == "terrain_7") {
			centerTerrain = object.get();
		}
	}
	if (!playerObject || !centerTerrain) {
		return;
	}

	// プレイヤーが中央タイルの端を越えた分だけ、地形側をタイル1枚分ずつ送る。
	// プレイヤー・敵・弾・ドロップなどのワールド座標は一切変更しない。
	constexpr float kHalfWidth = 10.0f;
	const float width = kHalfWidth * 2.0f;
	const Vector3 playerPosition = playerObject->GetTransform().translate;
	const Vector3 terrainPosition = centerTerrain->GetTransform().translate;
	Vector3 shift{};
	// 1フレームで複数タイル分移動しても、プレイヤーを囲む位置まで追い付かせる。
	while (playerPosition.x > terrainPosition.x + shift.x + kHalfWidth) shift.x += width;
	while (playerPosition.x < terrainPosition.x + shift.x - kHalfWidth) shift.x -= width;
	if (wrapsBothAxes) {
		constexpr float kHalfDepth = 10.0f;
		constexpr float kDepth = kHalfDepth * 2.0f;
		while (playerPosition.z > terrainPosition.z + shift.z + kHalfDepth) shift.z += kDepth;
		while (playerPosition.z < terrainPosition.z + shift.z - kHalfDepth) shift.z -= kDepth;
	}

	if (shift.x == 0.0f && shift.z == 0.0f) {
		return;
	}

	// 床の9タイルに加え、ステージ2では壁と和風背景も同じ量だけ送り、
	// ループ境界を越えても街並みの相対配置が崩れないようにする。
	auto isLoopingTerrain = [isStage2](const Entity* target) {
		if (!target) return false;
		const std::string& name = target->GetName();
		return name == "terrain_7" ||
		    name.rfind("terrain_loop_", 0) == 0 ||
		    (isStage2 && name.rfind("stage2_", 0) == 0);
	};

	for (const auto& object : sceneObjects_) {
		Entity* target = object.get();
		if (isLoopingTerrain(target)) {
			target->GetTransform().translate = target->GetTransform().translate + shift;
			// 通常のObject3d更新後に再配置するため、描画行列だけは同フレーム中に同期する。
			if (Object3dComponent* object3d = target->GetComponent<Object3dComponent>()) {
				object3d->SyncRenderState();
			}
		}
	}
}

void BaseScene::UpdateEditorObjectPicking() {
#ifdef USE_IMGUI
	constexpr int32_t kLeftMouseButton = 0;
	Input* input = Input::GetInstance();
	if (!input->TriggerMouseButton(kLeftMouseButton)) {
		return;
	}
	if (ImGuizmo::IsOver() || ImGuizmo::IsUsing()) {
		return;
	}

	Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera();
	if (!camera) {
		return;
	}

	ImGuiViewport* mainViewport = ImGui::GetMainViewport();
	const ImVec2 gameViewPosition = ImGuiManager::GetInstance()->GetGameViewContentPosition();
	const ImVec2 gameViewSize = ImGuiManager::GetInstance()->GetGameViewContentSize();
	const float viewportOriginX = mainViewport ? mainViewport->Pos.x : 0.0f;
	const float viewportOriginY = mainViewport ? mainViewport->Pos.y : 0.0f;
	const float viewLeft = gameViewSize.x > 1.0f ? gameViewPosition.x - viewportOriginX : 0.0f;
	const float viewTop = gameViewSize.y > 1.0f ? gameViewPosition.y - viewportOriginY : 0.0f;
	const float width = gameViewSize.x > 1.0f ? gameViewSize.x : static_cast<float>(input->GetClientWidth());
	const float height = gameViewSize.y > 1.0f ? gameViewSize.y : static_cast<float>(input->GetClientHeight());
	const float mouseX = static_cast<float>(input->GetMouseClientX());
	const float mouseY = static_cast<float>(input->GetMouseClientY());
	if (mouseX < viewLeft || mouseX > viewLeft + width || mouseY < viewTop || mouseY > viewTop + height) {
		return;
	}

	const float ndcX = ((mouseX - viewLeft) / width) * 2.0f - 1.0f;
	const float ndcY = 1.0f - ((mouseY - viewTop) / height) * 2.0f;
	const Matrix4x4 inverseViewProjection = Inverse(camera->GetViewProjectionMatrix());
	const Vector3 nearPoint = baseSceneEditorGeometry::TransformCoord({ndcX, ndcY, 0.0f}, inverseViewProjection);
	const Vector3 farPoint = baseSceneEditorGeometry::TransformCoord({ndcX, ndcY, 1.0f}, inverseViewProjection);
	const Vector3 rayDirection = Normalize(farPoint - nearPoint);

	int32_t hitIndex = -1;
	float nearestDistance = 100000.0f;
	for (int32_t index = 0; index < static_cast<int32_t>(sceneObjects_.size()); ++index) {
		float distance = 0.0f;
		if (baseSceneEditorGeometry::IntersectRayToOBB(nearPoint, rayDirection, baseSceneEditorGeometry::MakePickOBB(sceneObjects_[index].get()), distance) && distance < nearestDistance) {
			nearestDistance = distance;
			hitIndex = index;
		}
	}

	if (hitIndex >= 0) {
		sceneEditorState_.SelectObject(hitIndex);
	}
#endif
}

/// <summary>
/// エディタ用カメラのマウス操作を更新します。
/// </summary>
void BaseScene::UpdateEditorCameraControl() {
#ifdef USE_IMGUI
	constexpr int32_t kLeftMouseButton = 0;
	constexpr int32_t kMiddleMouseButton = 2;
	constexpr float kRotateSpeed = 0.004f;
	constexpr float kPanSpeed = 0.0015f;

	Input* input = Input::GetInstance();
	const bool isLeftDragging = input->PushMouseButton(kLeftMouseButton);
	const bool isMiddleDragging = input->PushMouseButton(kMiddleMouseButton);
	if (ImGui::GetIO().WantCaptureMouse || (!isLeftDragging && !isMiddleDragging)) {
		return;
	}
	if (isLeftDragging && (ImGuizmo::IsOver() || ImGuizmo::IsUsing())) {
		return;
	}

	const float moveX = static_cast<float>(input->GetMouseMoveX());
	const float moveY = static_cast<float>(input->GetMouseMoveY());
	if (moveX == 0.0f && moveY == 0.0f) {
		return;
	}

	const int32_t selectedObjectIndex = sceneEditorState_.GetSelectedObjectIndex();
	Entity* selectedObject =
	    sceneEditorState_.HasValidSelection(sceneObjects_.size())
	        ? sceneObjects_[selectedObjectIndex].get()
	        : nullptr;

	Entity* activeCameraObject = FindObjectByName(sceneEditorState_.GetActiveCameraName());
	EulerTransform* cameraTransform = nullptr;
	Camera* fallbackCamera = nullptr;
	Vector3 cameraPosition{};
	Vector3 cameraRotate{};

	CameraComponent* activeCameraComponent =
	    activeCameraObject ? activeCameraObject->GetComponent<CameraComponent>() : nullptr;
	if (activeCameraComponent && activeCameraComponent->IsEnabled()) {
		cameraTransform = &activeCameraObject->GetTransform();
		cameraPosition = cameraTransform->translate;
		cameraRotate = cameraTransform->rotate;
	} else if (baseSceneEditorGeometry::TryGetCameraTransform(fallbackCamera_, cameraPosition, cameraRotate)) {
		fallbackCamera = fallbackCamera_;
	} else {
		return;
	}

	if (isMiddleDragging) {
		const float pitchDelta = moveY * kRotateSpeed;
		const float yawDelta = moveX * kRotateSpeed;
		if (selectedObject) {
			const Vector3 target = selectedObject->GetTransform().translate;
			Vector3 offset = cameraPosition - target;
			if (Length(offset) > mathConstants::kDirectionEpsilon) {
				const Vector3 worldUp{0.0f, 1.0f, 0.0f};
				offset = baseSceneEditorGeometry::RotateAroundAxis(offset, worldUp, yawDelta);

				Vector3 right = Cross(worldUp, Normalize(offset));
				if (Length(right) > mathConstants::kDirectionEpsilon) {
					offset = baseSceneEditorGeometry::RotateAroundAxis(offset, right, pitchDelta);
				}
				cameraPosition = target + offset;
			}
		}

		cameraRotate.x += pitchDelta;
		cameraRotate.y += yawDelta;
	} else if (isLeftDragging) {
		const Matrix4x4 rotateMatrix = MakeRotateXYZMatrix(cameraRotate);
		const Vector3 rightAxis{rotateMatrix.m[0][0], rotateMatrix.m[0][1], rotateMatrix.m[0][2]};
		const Vector3 upAxis{rotateMatrix.m[1][0], rotateMatrix.m[1][1], rotateMatrix.m[1][2]};
		const Vector3 right = Normalize(rightAxis);
		const Vector3 up = Normalize(upAxis);
		float distanceScale = 10.0f;
		if (selectedObject) {
			distanceScale = Length(cameraPosition - selectedObject->GetTransform().translate);
			if (distanceScale < 1.0f) {
				distanceScale = 1.0f;
			}
		}
		cameraPosition = cameraPosition + (moveX * distanceScale * kPanSpeed) * right - (moveY * distanceScale * kPanSpeed) * up;
	}

	if (cameraTransform) {
		cameraTransform->translate = cameraPosition;
		cameraTransform->rotate = cameraRotate;
	} else if (fallbackCamera) {
		fallbackCamera->SetTranslate(cameraPosition);
		fallbackCamera->SetRotate(cameraRotate);
	}
#endif
}

/// <summary>
/// 指定したオブジェクトのカメラをアクティブカメラに設定します。
/// </summary>

void BaseScene::SetActiveCameraObject(Entity* object) {
	CameraComponent* cameraComponent = object ? object->GetComponent<CameraComponent>() : nullptr;
	if (!cameraComponent || !cameraComponent->IsEnabled()) {
		return;
	}

	sceneEditorState_.SetActiveCameraName(object->GetName());
	ApplyActiveCamera();
}

/// <summary>
/// 最初に見つかった有効なカメラオブジェクトを返します。
/// </summary>
Entity* BaseScene::FindFirstCameraObject() {
	for (const auto& object : sceneObjects_) {
		CameraComponent* cameraComponent = object->GetComponent<CameraComponent>();
		if (cameraComponent && cameraComponent->IsEnabled()) {
			return object.get();
		}
	}
	return nullptr;
}

/// <summary>
/// 名前に一致するシーンオブジェクトを検索します。
/// </summary>
Entity* BaseScene::FindObjectByName(const std::string& name) const {
	return sceneObjects_.FindByName(name);
}

} // namespace SVEngine


