#include "GamePlayScene.h"
#include "AudioManager.h"
#include "SceneManager.h"
#include "helpers/SceneUiUtility.h"
#include "repositories/PlayerStatusRepository.h"
#include <cstring>
#include <model/ModelManager.h>
#include "GameTime.h"
#include "LineDrawer.h"
#include "MathConstants.h"
#include "PostEffect.h"
#include <Xinput.h>
#include <algorithm>
#include <cmath>

using namespace SVEngine;

namespace {
constexpr const char* kStartFogTexturePath = "Resources/2d/Sprite/Fog/fog_transition.png";
constexpr const char* kStartMessageTexturePath = "Resources/2d/UI/game_start_hajime.png";
constexpr float kStartPresentationDuration = 1.75f;
constexpr float kDefeatPresentationDuration = 2.75f;

void DrawPlayerFacingMarker(const EulerTransform& transform) {
	constexpr int kRingSegments = 48;
	constexpr float kRingRadius = 0.85f;
	constexpr float kFootOffset = 0.035f;
	const Vector4 ringColor{0.88f, 0.73f, 0.50f, 0.38f};
	const Vector4 arrowOutline{0.07f, 0.025f, 0.012f, 0.94f};
	const Vector4 arrowFill{0.89f, 0.64f, 0.29f, 0.96f};
	const Vector3 center = transform.translate + Vector3{0.0f, kFootOffset, 0.0f};
	LineDrawer* lines = LineDrawer::GetInstance();

	Vector3 previous = center + Vector3{0.0f, 0.0f, kRingRadius};
	for (int segment = 1; segment <= kRingSegments; ++segment) {
		const float angle = MathConstants::kTwoPi * segment / kRingSegments;
		const Vector3 point = center + kRingRadius * Vector3{std::sin(angle), 0.0f, std::cos(angle)};
		lines->DrawLine(previous, point, ringColor);
		previous = point;
	}

	// 入力方向ではなく、攻撃にも使われるプレイヤーの向きにそろえる。
	const float yaw = transform.rotate.y;
	const Vector3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
	const Vector3 right{forward.z, 0.0f, -forward.x};
	const Vector3 base = center + (kRingRadius + 0.08f) * forward;
	const Vector3 leftCorner = base - 0.24f * right;
	const Vector3 rightCorner = base + 0.24f * right;
	const Vector3 tip = base + 0.47f * forward;
	lines->DrawFilledTriangle(leftCorner, rightCorner, tip, arrowOutline);

	// 明るい斬撃の上でも輪郭が残るよう、内側に金色を重ねる。
	const Vector3 centroid = (1.0f / 3.0f) * (leftCorner + rightCorner + tip);
	constexpr float kFillScale = 0.67f;
	lines->DrawFilledTriangle(
		centroid + kFillScale * (leftCorner - centroid),
		centroid + kFillScale * (rightCorner - centroid),
		centroid + kFillScale * (tip - centroid),
		arrowFill);
}

float Saturate(float value) {
	return (std::clamp)(value, 0.0f, 1.0f);
}

float SmoothStep01(float value) {
	value = Saturate(value);
	return value * value * (3.0f - 2.0f * value);
}

float EaseOutCubic(float value) {
	const float inverse = 1.0f - Saturate(value);
	return 1.0f - inverse * inverse * inverse;
}

#ifdef USE_IMGUI
float ClampLayoutValue(float value, float minValue, float maxValue) {
	if (maxValue < minValue) {
		return maxValue;
	}
	if (value < minValue) {
		return minValue;
	}
	if (value > maxValue) {
		return maxValue;
	}
	return value;
}

struct EditorLayout {
	ImVec2 hierarchyPos;
	ImVec2 hierarchySize;
	ImVec2 inspectorPos;
	ImVec2 inspectorSize;
	ImVec2 particlePos;
	ImVec2 particleSize;
};

/// <summary>
/// EditorLayout を生成して返します。
/// </summary>
EditorLayout MakeEditorLayout() {
	const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
	const float width = displaySize.x > 0.0f ? displaySize.x : 1280.0f;
	const float height = displaySize.y > 0.0f ? displaySize.y : 720.0f;
	const float leftWidth = ClampLayoutValue(width * 0.18f, 140.0f, width * 0.35f);
	const float rightWidth = ClampLayoutValue(width * 0.24f, 180.0f, width * 0.40f);
	const float bottomHeight = ClampLayoutValue(height * 0.24f, 120.0f, height * 0.40f);
	const float centerWidth = width - leftWidth - rightWidth;
	const float mainHeight = height - bottomHeight;

	EditorLayout layout{};
	layout.hierarchyPos = ImVec2(0.0f, 0.0f);
	layout.hierarchySize = ImVec2(leftWidth, mainHeight > 1.0f ? mainHeight : 1.0f);
	layout.inspectorPos = ImVec2(width - rightWidth, 0.0f);
	layout.inspectorSize = ImVec2(rightWidth, height);
	layout.particlePos = ImVec2(leftWidth, mainHeight);
	layout.particleSize = ImVec2(centerWidth > 1.0f ? centerWidth : 1.0f, bottomHeight);
	return layout;
}

bool BeginEditorPanel(const char* name, const ImVec2& pos, const ImVec2& size) {
#ifdef IMGUI_HAS_DOCK
	(void)pos;
	(void)size;
	return ImGui::Begin(name);
#else
	const ImGuiWindowFlags flags =
	    ImGuiWindowFlags_NoMove |
	    ImGuiWindowFlags_NoCollapse |
	    ImGuiWindowFlags_NoSavedSettings;

	ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	return ImGui::Begin(name, nullptr, flags);
#endif
}
#endif

using SceneUiUtility::CreateColorSprite;
using SceneUiUtility::CreateTextObject;
using SceneUiUtility::DrawColorSprite;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void GamePlayScene::Initialize() {
	LoadSceneModels();
	atmosphereSky_ = std::make_unique<AtmosphereSky>();
	atmosphereSky_->Initialize();
	InitializePauseMenu();
	InitializeControlGuide();
	TextureManager::GetInstance()->LoadTexture(kStartFogTexturePath);
	for (auto& fogSprite : startFogSprites_) {
		fogSprite = std::make_unique<Sprite>();
		fogSprite->Initialize(kStartFogTexturePath);
		fogSprite->SetAnchorPoint({0.0f, 0.0f});
	}
	startWhiteSprite_ = CreateColorSprite();
	TextureManager::GetInstance()->LoadTexture(kStartMessageTexturePath);
	startMessageSprite_ = std::make_unique<Sprite>();
	startMessageSprite_->Initialize(kStartMessageTexturePath);
	startMessageSprite_->SetAnchorPoint({0.5f, 0.5f});
	startMessageSprite_->SetColor({1.0f, 1.0f, 1.0f, 0.0f});
	startPresentationInitialized_ = false;
	// SceneManagerの遷移中はゲームプレイ側のUpdateが止まるため、描画だけ先に白で覆って
	// 開始演出が初回更新される前のステージを露出させない。
	startPresentationActive_ = true;
	startPresentationElapsed_ = 0.0f;
	startFogAlpha_ = 1.0f;
	startWhiteAlpha_ = 1.0f;
	startPresentationPlayer_ = nullptr;
	defeatPresentationActive_ = false;
	defeatTransitionRequested_ = false;
	defeatPresentationElapsed_ = 0.0f;
	defeatPresentationPlayer_ = nullptr;
	defeatMessageTextObject_ = CreateTextObject("力尽きた……", 48.0f);

	std::vector<std::string> allTextures = {
			"Resources/2d/Sprite/circle.png",
			"Resources/2d/Sprite/uvChecker.png",
			"Resources/3d/Stage/rostock_laage_airport_4k.dds",
			"Resources/2d/Sprite/gradationLine.png",
			"Resources/3d/Stage/Terrain/grass_replacement.png",
			"Resources/3d/Stage/Sand/sand.png"
	};

	availableTextures_.clear();

	for (const auto& path : allTextures) {
		TextureManager::GetInstance()->LoadTexture(path);

		if (path.find(".png") != std::string::npos) {
			availableTextures_.push_back(path);
		}
	}

	spriteComponent_ = nullptr;
	modelComponent_ = nullptr;
	sphereComponent_ = nullptr;
	cylinderComponent_ = nullptr;
	currentParticleIndex_ = 0;
	ParticleManager::GetInstance()->ClearGroups();
}

/// <summary>
/// SceneModels を読み込み、内部データへ反映します。
/// </summary>
void GamePlayScene::LoadSceneModels() {
	ModelManager::GetInstance()->LoadModel("walk.gltf", true, "/3d/Player/Human");
	// 全プレイヤー定義を走査し、追加キャラクターの本体と右手装備もコード変更なしで事前読込する。
	for (const std::string& playerTypeName : LoadPlayerTypeNames()) {
		const PlayerStats stats = LoadPlayerStats(playerTypeName);
		if (!stats.modelFilePath.empty() && !ModelManager::GetInstance()->FindModel(stats.modelFilePath)) {
			ModelManager::GetInstance()->LoadModel(stats.modelFilePath, stats.isAnimationModel, stats.modelDirectory);
		}
		if (!stats.rightHandEquipmentModelFilePath.empty() &&
		    !ModelManager::GetInstance()->FindModel(stats.rightHandEquipmentModelFilePath)) {
			ModelManager::GetInstance()->LoadModel(
				stats.rightHandEquipmentModelFilePath, false, stats.rightHandEquipmentModelDirectory);
		}
	}
	ModelManager::GetInstance()->LoadModel("enemy_drop.obj");
	ModelManager::GetInstance()->LoadModel("sphere.obj");
	ModelManager::GetInstance()->LoadModel("terrain.obj", false, "/3d/Stage/Terrain");
	ModelManager::GetInstance()->LoadModel("sand.obj", false, "/3d/Stage/Sand");
	// ステージ2の和風街並みを構成する軽量な建築用プリミティブ。
	ModelManager::GetInstance()->LoadModel("japanese_block.obj", false, "/3d/Stage/Stage2Japanese");
	ModelManager::GetInstance()->LoadModel("japanese_roof.obj", false, "/3d/Stage/Stage2Japanese");
	// ステージ3の屋敷内装。床・壁・ふすまを専用モデルと質感で構成する。
	ModelManager::GetInstance()->LoadModel("mansion_tatami_floor.obj", false, "/3d/Stage/Stage3Mansion");
	ModelManager::GetInstance()->LoadModel("mansion_corridor_floor.obj", false, "/3d/Stage/Stage3Mansion");
	ModelManager::GetInstance()->LoadModel("mansion_wall.obj", false, "/3d/Stage/Stage3Mansion");
	ModelManager::GetInstance()->LoadModel("mansion_fusuma_panel.obj", false, "/3d/Stage/Stage3Mansion");
	ModelManager::GetInstance()->LoadModel("mansion_fusuma_frame.obj", false, "/3d/Stage/Stage3Mansion");
	// 周期を保ちながら、見下ろしたときにも葉が重なる密度にする。
	constexpr int kGrassSide = 833;
	constexpr int kGrassInstanceCount = kGrassSide * kGrassSide;
	constexpr float kGrassLoopPeriod = 76.63f;
	constexpr float kSpacing = kGrassLoopPeriod / kGrassSide;
	constexpr float kJitter = kSpacing * 0.4f;
	instancingModel_ = std::make_unique<GrassInstancingModel>();
	instancingModel_->Initialize(kGrassInstanceCount);
	instancingModel_->SetDepthWriteEnabled(false);
	// 元の草原一辺を1周期とし、カメラの周囲だけをワールド座標と無関係に繰り返す。
	// 半周期（約38.3）を描画距離（35）より大きく保ち、折り返しを視界外で行う。
	instancingModel_->SetLoopPeriod(kGrassLoopPeriod, kGrassLoopPeriod);

	const float offset = (kGrassSide - 1) * kSpacing * 0.5f;
	for (int z = 0; z < kGrassSide; ++z) {
		for (int x = 0; x < kGrassSide; ++x) {
			EulerTransform transform{};
			// 格子を少し崩し、人工的な並びに見えないようにする。
			const float jitterX = std::sin(x * 12.9898f + z * 78.233f) * kJitter;
			const float jitterZ = std::sin(x * 39.3467f + z * 11.135f) * kJitter;
			transform.translate = {
				 x * kSpacing - offset + jitterX,
				 0.0f,
				 z * kSpacing - offset + jitterZ
			};
			transform.rotate = {0.0f, std::sin(x * 4.1f + z * 7.3f) * 3.14159265f, 0.0f};
			const float scale = 0.65f + (std::sin(x * 3.7f + z * 5.9f) * 0.10f + 0.10f);
			transform.scale = {scale, scale, scale};
			instancingModel_->AddInstance(transform);
		}
	}
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void GamePlayScene::Update() {
	const bool isDemo = GetSceneManager()->IsDemoPlayActive();
	UpdateControlGuideDevice();
	// 配置JSONはInitialize後に読み込まれるため、最初の更新でプレイヤーを捕捉して開始演出へ入る。
	if (!startPresentationInitialized_) {
		if (isDemo) {
			startPresentationInitialized_ = true;
			startPresentationActive_ = false;
			UpdateStartFogFade(1.0f);
			SetGameplayMode(GameplayMode::Playing);
		} else {
			BeginStartPresentation();
		}
	}
	ApplyStageLighting();
	if (startPresentationActive_) {
		UpdateStartPresentation();
		ImGuiUpdate();
		return;
	}
	if (defeatPresentationActive_) {
		UpdateDefeatPresentation();
		ImGuiUpdate();
		return;
	}
	// ステージボスの登場中は共通演出だけを進め、ポーズ入力やシーン固有更新を受け付けない。
	if (GetGameplayMode() == GameplayMode::Intro) {
		ImGuiUpdate();
		return;
	}
	// クリア時は従来どおり即座に戦績を確定する。死亡時だけ倒れ込み演出を挟む。
	if (IsStageCleared()) {
		SetGameplayMode(GameplayMode::Finished);
		const StageResultData resultData = GetStageResultData();
		// 自動デモのクリアは進行データへ記録せず、通常プレイの開放状態を変えない。
		if (!GetSceneManager()->IsDemoPlayActive()) {
			GetSceneManager()->RecordGameplayStageClear(GetSceneManager()->GetSelectedGameplayStageId());
		}
		// Gは取得時点で所持金へ保存済みなので、ここではリザルト表示用の戦績だけを渡す。
		// 終了時にAddMoneyを呼ばないことで、取得時と終了時の二重加算を防止する。
		GetSceneManager()->SetStageResultData(resultData);
		// Finishedで止めたゲーム時間を戻し、SceneManagerの遷移タイマーを進める。
		GameTime::SetPaused(false);
		GetSceneManager()->ChangeScene("RESULT");
		return;
	}
	if (isDemo) {
		UpdateParticleDemo();
		return;
	}
	if (IsPlayerDefeated()) {
		BeginDefeatPresentation();
		return;
	}
	if (IsLevelUpSelectionActive()) {
		ImGuiUpdate();
		return;
	}
	Input* input = Input::GetInstance();
	if (GetGameplayMode() == GameplayMode::Paused) {
		UpdatePauseMenu();
		ImGuiUpdate();
		return;
	}
	if (input->TriggerKey(DIK_ESCAPE) || input->TriggerGamepadButton(XINPUT_GAMEPAD_START)) {
		SetPauseMenuOpen(true);
		ImGuiUpdate();
		return;
	}
	if (skyBox_) {
		skyBox_->Update();
	}

	const float deltaTime = GameTime::GetDeltaTime();

	for (auto& emitter : emitters_) {
		emitter->Update(deltaTime);
	}
	Object3dCommon::GetInstance()->GetDefaultCamera()->Update();
	if (object3dObject_) {
		object3dObject_->Update();
	}

	if (cylinderGameObject_) {
		cylinderGameObject_->Update();
	}
	if (spriteObject_) {
		spriteObject_->Update();
	}
	for (auto& spriteObject : spriteObjects_) {
		spriteObject->Update();
	}
	for (auto& s : spriteComponents_) {
		s->SetSize({ 100.0f, 100.0f });
	}
	if (sphereGameObject_) {
		sphereGameObject_->Update();
	}
	if (Input::GetInstance()->TriggerKey(DIK_A)) {
		Vector3 targetPos = { 0.0f, -5.0f, 10.0f };

		for (auto& emitter : emitters_) {
			if (emitter->GetGroupName() == "Lightning") {
				emitter->SetTranslate({ 0.0f, 10.0f, 10.0f });
				emitter->EmitLightning(targetPos);
			}
		}
	}
	if (Input::GetInstance()->TriggerKey(DIK_S)) {
		for (auto& emitter : emitters_) {
			if (emitter->GetGroupName() == "Slash") {
				emitter->SetTranslate({0.0f, 2.0f, 5.0f});
				emitter->Emit();
			}
		}
	}
	ImGuiUpdate();
}

void GamePlayScene::BeginDefeatPresentation() {
	defeatPresentationActive_ = true;
	defeatTransitionRequested_ = false;
	defeatPresentationElapsed_ = 0.0f;
	defeatPresentationPlayer_ = nullptr;
	SetGameplayMode(GameplayMode::Finished);

	for (Entity* object : GetMutableSceneObjects()) {
		if (!object || !object->GetComponent<PlayerComponent>()) continue;
		defeatPresentationPlayer_ = object;
		if (Object3dComponent* object3d = object->GetComponent<Object3dComponent>()) {
			const PlayerComponent* player = object->GetComponent<PlayerComponent>();
			// プレイヤー定義から敗北演出のクリップ名を取得し、タイプ名による分岐をなくす。
			const std::string animationName = player ? LoadPlayerStats(player->GetPlayerTypeName()).gameplayDefeatAnimationName : "";
			if (!animationName.empty() && object3d->SetAnimation(animationName, true)) {
				object3d->SetAnimationLooping(false);
				// 死亡判定フレームから先頭姿勢を反映し、歩行姿勢が一瞬残るのを防ぐ。
				object3d->RestartAnimation();
			} else {
				// 専用クリップを持たない追加キャラクターでも、歩行姿勢のまま倒れ続けないよう停止する。
				object3d->SetAnimationPlaying(false);
			}
		}
		break;
	}
}

void GamePlayScene::UpdateParticleDemo() {
	Entity* playerObject = demoPlayerName_.empty() ? nullptr : FindObjectByName(demoPlayerName_);
	if (!playerObject) {
		for (Entity* object : GetMutableSceneObjects()) {
			if (auto* attack = object->GetComponent<PlayerAttackComponent>()) attack->SetEnabled(false);
			if (auto* collider = object->GetComponent<OBBColliderComponent>()) collider->SetDrawDebug(false);
			if (object->GetComponent<PlayerComponent>()) playerObject = object;
		}
		if (!playerObject) return;

		demoPlayerName_ = playerObject->GetName();
		playerObject->GetTransform().translate = {0.0f, 0.0f, 4.5f};
		if (auto* model = playerObject->GetComponent<Object3dComponent>()) model->SetDrawSkeleton(false);
		if (auto* gravity = playerObject->GetComponent<GravityComponent>()) gravity->ResetVelocity();
		Entity* bomber = CreateRuntimeEnemy("SelfDestruct", {1.8f, 0.0f, 4.5f}, playerObject);
		bomber->GetComponent<OBBColliderComponent>()->SetDrawDebug(false);
		demoBomberName_ = bomber->GetName();
	}

	auto* player = playerObject->GetComponent<PlayerComponent>();
	const Vector3 position = playerObject->GetTransform().translate;
	if (auto* camera = playerObject->GetComponent<CameraComponent>()) {
		// 巫女に寄りすぎず、足元の爆発や中央のボスを同じ画面に収める。
		camera->SetLocalOffset({-0.75f * position.x, 18.0f, -4.7f - 0.8f * position.z});
	}
	const float dt = GameTime::GetDeltaTime();
	demoPhaseElapsed_ += dt;

	if (demoBossName_.empty()) {
		Entity* bomberObject = FindObjectByName(demoBomberName_);
		auto* bomber = bomberObject ? bomberObject->GetComponent<EnemyComponent>() : nullptr;
		if (bomber && bomber->GetCurrentHealth() > 0.0f) {
			// 導火線が点いたら横へ離れる。自爆処理は敵自身が行う。
			const bool escaping = bomber->GetSelfDestructProgress() >= 0.12f && position.x > -4.0f;
			player->SetDemoMove(escaping ? Vector3{-0.115f, 0.0f, 0.0f} : Vector3{});
			demoPhaseElapsed_ = 0.0f;
			return;
		}
		player->SetDemoMove({});
		demoParticleCue_ = "自爆の閃光・爆炎・火花・衝撃波";
		if (demoPhaseElapsed_ < 1.0f) return;

		Entity* boss = CreateRuntimeEnemy("Stage2Boss", {0.0f, 0.0f, 0.0f}, playerObject);
		boss->GetComponent<OBBColliderComponent>()->SetDrawDebug(false);
		boss->GetComponent<EnemyComponent>()->SetGentleDefeatBlur(true);
		demoBossName_ = boss->GetName();
		BeginRuntimeBossEncounter(*boss);
		demoDodgeTarget_ = position;
		demoParticleCue_ = "ステージ2ボス　拡散竜巻の予兆";
		return;
	}

	Entity* bossObject = FindObjectByName(demoBossName_);
	auto* boss = bossObject ? bossObject->GetComponent<EnemyComponent>() : nullptr;
	if (!boss) {
		player->SetDemoMove({});
		return;
	}
	const bool bossDefeated = boss->GetCurrentHealth() <= 0.0f;
	if (!bossDefeated && demoShownPatterns_ < 3 && boss->GetTornadoPatternIndex() != demoShownPatterns_) {
		// 実際の発射でパターン番号が進む。3種類目は 2 から 0 に戻る。
		++demoShownPatterns_;
		demoPhaseElapsed_ = 0.0f;
		demoShotFired_ = false;
		constexpr Vector3 kDodgeTargets[] = {{-6.0f, 0.0f, 7.0f}, {4.0f, 0.0f, 6.0f}, {-4.5f, 0.0f, 4.5f}};
		demoDodgeTarget_ = kDodgeTargets[demoShownPatterns_ - 1];
	}

	Vector3 toTarget = demoDodgeTarget_ - position;
	toTarget.y = 0.0f;
	constexpr float kDodgeSpeed = 0.12f;
	const float distance = Length(toTarget);
	const Vector3 desired = distance > 0.05f
		? (std::min)(kDodgeSpeed, distance / (std::max)(GameTime::GetFrameScale60(), 1.0f)) * Normalize(toTarget)
		: Vector3{};
	Vector3 dodge = desired;
	if (dt > 0.0f && demoShownPatterns_ > 0) {
		// 敵弾の軌道を短時間だけ外挿し、進みたい方向に近く、竜巻と距離を取れる方向を選ぶ。
		const auto objects = GetMutableSceneObjects();
		constexpr Vector3 kDirections[] = {{1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1},
			{0.707f,0,0.707f}, {0.707f,0,-0.707f}, {-0.707f,0,0.707f}, {-0.707f,0,-0.707f}};
		const auto score = [&](const Vector3& velocity) {
			float clearance = 1.25f;
			const Vector3 end = position + 6.0f * velocity;
			if (std::abs(end.x) > 8.3f || end.z < 2.0f || end.z > 8.3f) return -100.0f;
			for (const Entity* object : objects) {
				const auto* projectile = object->GetComponent<EnemyAttackEntityComponent>();
				if (!projectile || projectile->IsExpired()) continue;
				const Vector3 current = object->GetTransform().translate;
				const Vector3 projectileVelocity = (1.0f / (std::max)(dt, 0.001f)) *
					(current - projectile->GetPreviousPosition());
				for (const float seconds : {0.10f, 0.25f, 0.45f}) {
					const Vector3 separation = position + (GameTime::kReferenceFrameRate * seconds) * velocity -
						(current + seconds * projectileVelocity);
					const float gap = std::hypot(separation.x, separation.z) - projectile->GetSize() - 0.8f;
					clearance = (std::min)(clearance, gap);
				}
			}
			return clearance - 1.3f * Length(velocity - desired);
		};
		float bestScore = score(dodge);
		for (const Vector3& direction : kDirections) {
			const Vector3 candidate = kDodgeSpeed * direction;
			const float candidateScore = score(candidate);
			if (candidateScore > bestScore) {
				bestScore = candidateScore;
				dodge = candidate;
			}
		}
	}
	player->SetDemoMove(dodge);
	if (bossDefeated) {
		// 撃破演出中も残っている竜巻の軌道を見て回避を続ける。
		demoParticleCue_ = "勾玉が命中　ボス撃破の爆散";
		return;
	}
	if (demoShownPatterns_ == 0) return;

	constexpr const char* kPatternCues[] = {
		"拡散竜巻　外へ広がる竜巻を回避",
		"包囲収束竜巻　輪が閉じる前に回避",
		"巨大追尾竜巻　引きつけて横へ回避"
	};
	constexpr const char* kAttackCues[] = {
		"拡散竜巻を回避しながら勾玉で反撃",
		"包囲収束竜巻を回避しながら勾玉で反撃",
		"巨大追尾竜巻をかわし、勾玉でとどめ"
	};
	const bool finishing = demoShownPatterns_ == 3;
	const float shotDelay = finishing ? 2.0f : 0.65f;
	demoParticleCue_ = demoShotFired_ ? kAttackCues[demoShownPatterns_ - 1] : kPatternCues[demoShownPatterns_ - 1];
	if (demoPhaseElapsed_ >= shotDelay && !demoShotFired_) {
		const float health = boss->GetCurrentHealth();
		FireDemoMagatama(*playerObject, *bossObject, finishing ? health : health * 0.18f, demoShownPatterns_ - 1);
		demoShotFired_ = true;
	} else if (finishing && demoPhaseElapsed_ >= shotDelay + 3.2f) {
		demoPhaseElapsed_ = shotDelay;
		demoShotFired_ = false;
	}
}

void GamePlayScene::FireDemoMagatama(Entity& player, const Entity& boss, float damage, int colorIndex) {
	PlayerAttackShotRequest shot{};
	shot.attackName = "ArcHoming";
	shot.level = "1";
	shot.position = player.GetTransform().translate;
	shot.position.y = boss.GetTransform().translate.y + 0.30f;
	const Vector3 toBoss = boss.GetTransform().translate - shot.position;
	const float yaw = std::atan2(toBoss.x, toBoss.z);
	const float launchYaw = yaw + (colorIndex == 1 ? -0.48f : 0.48f);
	shot.direction = {std::sin(launchYaw), 0.0f, std::cos(launchYaw)};
	shot.attack = damage;
	shot.speed = 0.24f;
	shot.size = 0.62f;
	shot.lifeTime = 3.0f;
	shot.modelFilePath = "magatama.gltf";
	shot.homing = true;
	shot.homingAccuracy = 0.20f;
	shot.motionType = PlayerAttackEntityMotionType::Magatama;
	shot.sourceOwner = &player;
	shot.colorIndex = colorIndex;
	CreateRuntimePlayerAttackEntity(shot);
}

void GamePlayScene::UpdateDefeatPresentation() {
	defeatPresentationElapsed_ += GameTime::GetUnscaledDeltaTime();
	// 倒れ始めに合わせて遠景から霧を押し込み、最後は足元まで濃霧で満たす。
	const float fogProgress = SmoothStep01(Saturate((defeatPresentationElapsed_ - 0.42f) / 1.75f));
	PostEffect::GetInstance()->SetFogSettings(
		fogProgress > 0.002f,
		{0.30f, 0.34f, 0.40f, 0.42f + fogProgress * 0.50f},
		0.24f + fogProgress * 1.76f,
		0.62f,
		5.6f,
		0.48f + fogProgress * 0.42f,
		0.28f + fogProgress * 0.72f,
		0.036f,
		(1.0f - fogProgress) * 9.0f,
		6.0f + (1.0f - fogProgress) * 38.0f,
		true);

	if (defeatPresentationPlayer_) {
		if (Object3dComponent* object3d = defeatPresentationPlayer_->GetComponent<Object3dComponent>()) {
			// 世界は停止したまま、この専用BINだけを実時間相当で進める。
			GameTime::SetPaused(false);
			object3d->Update();
			GameTime::SetPaused(true);
		}
	}

	if (defeatPresentationElapsed_ < kDefeatPresentationDuration || defeatTransitionRequested_) return;

	const StageResultData resultData = GetStageResultData();
	if (GetSceneManager()) {
		GetSceneManager()->SetStageResultData(resultData);
		// Finishedで止めたゲーム時間を戻し、SceneManagerのフェードを進める。
		GameTime::SetPaused(false);
		GetSceneManager()->ChangeScene("RESULT", SceneTransitionType::Fade, 0.35f, 0.35f);
		defeatTransitionRequested_ = true;
	}
}

void GamePlayScene::ApplyStageLighting() {
	if (!GetSceneManager()) return;

	const std::string& stageId = GetSceneManager()->GetSelectedGameplayStageId();
	Vector3 lightDirection{};
	Vector4 lightColor{};
	float lightIntensity = 0.0f;
	if (stageId == "default") {
		const AtmosphereSettings& atmosphere = AtmosphereSystem::GetInstance()->GetSettings();
		const Vector3 sunDirection = Normalize(atmosphere.sunDirection);
		lightDirection = {-sunDirection.x, -sunDirection.y, -sunDirection.z};
		// 低い夕陽の暖色を残しながら、戦闘中の輪郭と地形の起伏が潰れない明るさにします。
		lightColor = {1.0f, 0.48f, 0.20f, 1.0f};
		lightIntensity = 0.92f;
	} else if (stageId == "stage2") {
		// 夜の暗さを保ちつつ、青い月明かりで敵と街並みの輪郭を判別できるようにします。
		lightDirection = Normalize(Vector3{0.35f, -0.80f, 0.25f});
		lightColor = {0.38f, 0.52f, 0.82f, 1.0f};
		lightIntensity = 0.48f;
	} else if (stageId == "stage3") {
		// 屋敷内の燭台を引き立てる、冷たく弱い月明かり。暗部でも敵の輪郭は失わない。
		lightDirection = Normalize(Vector3{-0.28f, -0.88f, 0.18f});
		lightColor = {0.34f, 0.40f, 0.58f, 1.0f};
		lightIntensity = 0.38f;
	} else {
		return;
	}
	for (Entity* object : GetMutableSceneObjects()) {
		if (!object) continue;
		if (Object3dComponent* object3d = object->GetComponent<Object3dComponent>()) {
			object3d->SetDirectionalLight(lightColor, lightDirection, lightIntensity);
		}
	}
	if (instancingModel_) {
		instancingModel_->SetDirectionalLight(lightColor, lightDirection, lightIntensity);
	}
}

void GamePlayScene::BeginStartPresentation() {
	startPresentationInitialized_ = true;
	startPresentationActive_ = true;
	startPresentationElapsed_ = 0.0f;
	startPresentationPlayer_ = nullptr;
	startPresentationStyle_ = "pop";

	for (Entity* object : GetMutableSceneObjects()) {
		if (object && object->GetComponent<PlayerComponent>()) {
			startPresentationPlayer_ = object;
			startPresentationBaseTransform_ = object->GetTransform();
			PlayerComponent* player = object->GetComponent<PlayerComponent>();
			// 同じ定義からクリップ名と移動スタイルを取得し、演出全体をタイプ名から独立させる。
			const PlayerStats playerStats = LoadPlayerStats(player->GetPlayerTypeName());
			startPresentationStyle_ = playerStats.entrancePresentationStyle;
			if (Object3dComponent* object3d = object->GetComponent<Object3dComponent>()) {
				// プレイヤー定義から開始演出のクリップ名を取得し、新規タイプもデータ追加だけで対応する。
				const std::string& animationName = playerStats.gameplayStartAnimationName;
				if (!animationName.empty() && object3d->SetAnimation(animationName, true)) {
					object3d->SetAnimationLooping(false);
					object3d->SetAnimationPlaying(true);
				}
			}
			break;
		}
	}

	// SceneManagerにはエディタ用の最低限の更新だけをさせ、敵・攻撃・生存時間を進めない。
	SetGameplayMode(GameplayMode::Intro);
	UpdateStartFogFade(0.0f);
}

void GamePlayScene::UpdateStartPresentation() {
	startPresentationElapsed_ += GameTime::GetUnscaledDeltaTime();
	const float normalizedTime = Saturate(startPresentationElapsed_ / kStartPresentationDuration);
	const float entranceProgress = EaseOutCubic(Saturate(normalizedTime / 0.78f));
	const float remaining = 1.0f - entranceProgress;
	UpdateStartFogFade(normalizedTime);

	if (startPresentationPlayer_) {
		EulerTransform transform = startPresentationBaseTransform_;
		if (startPresentationStyle_ == "shrine_descent") {
			// 霧の上から静かに降り、少し回りながら定位置へ着地する。
			transform.translate.y += remaining * remaining * 3.2f;
			transform.rotate.y += remaining * 0.65f;
			const float scale = 0.84f + entranceProgress * 0.16f;
			transform.scale = scale * startPresentationBaseTransform_.scale;
		} else if (startPresentationStyle_ == "aerial_dash") {
			// 左奥から高速で飛び込み、着地直前に正面へ向き直る。
			transform.translate.x -= remaining * 4.2f;
			transform.translate.y += remaining * 1.15f;
			transform.translate.z += remaining * 1.4f;
			transform.rotate.y -= remaining * 1.15f;
		} else if (startPresentationStyle_ == "cat_jump") {
			// 右側から弧を描いて跳び込み、着地時に一度だけ身体を縮める。
			const float jumpArc = std::sin(entranceProgress * 3.14159265f);
			transform.translate.x += remaining * 2.2f;
			transform.translate.y += -remaining * 0.55f + jumpArc * 1.45f;
			transform.rotate.z -= remaining * 0.28f;
			transform.scale.x *= 0.78f + entranceProgress * 0.22f + jumpArc * 0.08f;
			transform.scale.y *= 0.70f + entranceProgress * 0.30f + jumpArc * 0.17f;
			transform.scale.z = transform.scale.x;
		} else {
			const float scale = 0.75f + entranceProgress * 0.25f;
			transform.scale = scale * startPresentationBaseTransform_.scale;
			transform.translate.y += remaining * 1.2f;
		}

		startPresentationPlayer_->GetTransform() = transform;
		// 世界全体を止めたまま、変更したTransformだけを描画オブジェクトへ同期する。
		if (Object3dComponent* object3d = startPresentationPlayer_->GetComponent<Object3dComponent>()) {
			// 戦闘時間は止めつつ、この専用骨格アニメーションだけ実時間で進める。
			GameTime::SetPaused(false);
			object3d->Update();
			GameTime::SetPaused(true);
		}
	}

	if (startPresentationElapsed_ >= kStartPresentationDuration) {
		if (startPresentationPlayer_) {
			startPresentationPlayer_->GetTransform() = startPresentationBaseTransform_;
			if (Object3dComponent* object3d = startPresentationPlayer_->GetComponent<Object3dComponent>()) {
				// 専用クリップの最終姿勢を残さず、通常の歩行クリップへ戻して待機させる。
				if (object3d->SetAnimation("歩行", true)) {
					object3d->SetAnimationLooping(true);
					object3d->SetAnimationPlaying(false);
				}
				object3d->Update();
			}
		}
		startPresentationActive_ = false;
		UpdateStartFogFade(1.0f);
		SetGameplayMode(GameplayMode::Playing);
	}
}

void GamePlayScene::UpdateStartFogFade(float normalizedTime) {
	// 開始直後から濃霧を用意し、晴れ始めるまでは不透明な白幕で完全に覆う。
	// 白幕が退いた時点で濃霧が見えるため、ステージが一度露出してから霧が増える逆転を防ぐ。
	const float fadeOutCoverage = 1.0f - SmoothStep01((normalizedTime - 0.18f) / 0.66f);
	const float coverage = fadeOutCoverage;
	const float clearProgress = 1.0f - coverage;
	const float frontMistVisibility = SmoothStep01((coverage - 0.80f) / 0.16f);
	startFogAlpha_ = frontMistVisibility;
	// 晴れ始めから短時間だけ白を退かせ、真っ白→濃霧→視界開放の順に見せる。
	startWhiteAlpha_ = 1.0f - SmoothStep01((normalizedTime - 0.18f) / 0.12f);

	// 粒量と密度を落としながら霧の開始距離を奥へ送り、近景から順に視界を開く。
	PostEffect::GetInstance()->SetFogSettings(
		coverage > 0.002f,
		{0.78f, 0.84f, 0.91f, 0.92f * coverage},
		1.72f * coverage * coverage,
		0.30f + clearProgress * 0.28f,
		7.2f + clearProgress * 2.8f,
		0.74f,
		0.92f * coverage,
		0.052f,
		clearProgress * 14.0f,
		18.0f + clearProgress * 46.0f,
		true);
}

void GamePlayScene::InitializePauseMenu() {
	SetGameplayMode(GameplayMode::Playing);
	selectedPauseMenuItem_ = static_cast<int>(PauseMenuItem::Resume);
	pauseOverlaySprite_ = CreateColorSprite();
	pausePanelSprite_ = std::make_unique<Sprite>();
	pausePanelSprite_->Initialize("Resources/2d/UI/World/level_up_ofuda_card.png");
	pauseSelectionSprite_ = std::make_unique<Sprite>();
	pauseSelectionSprite_->Initialize("Resources/2d/UI/World/shrine_menu_plaque.png");
	pauseSelectionSprite_->SetTextureLeftTop({0.0f, 170.0f});
	pauseSelectionSprite_->SetTextureSize({2172.0f, 380.0f});
	pauseTitleTextObject_ = CreateTextObject("一時休息", 46.0f);
	pauseMenuTextObjects_.clear();
	pauseMenuTextObjects_.push_back(CreateTextObject("ゲームに戻る", 29.0f));
	pauseMenuTextObjects_.push_back(CreateTextObject("ステージをやり直す", 29.0f));
	pauseMenuTextObjects_.push_back(CreateTextObject("ステージ選択へ戻る", 29.0f));
	pauseInstructionTextObject_ = CreateTextObject(
	    "W / S・上下キー: 選択    Space / Enter・Pad A: 決定    Esc・Pad Start / B: 戻る", 17.0f);
}

void GamePlayScene::SetPauseMenuOpen(bool isOpen) {
	if (isOpen) {
		selectedPauseMenuItem_ = static_cast<int>(PauseMenuItem::Resume);
	}
	// ポーズ状態も共通GameplayModeへ集約し、レベルアップ画面との同時成立を防ぐ。
	SetGameplayMode(isOpen ? GameplayMode::Paused : GameplayMode::Playing);
}

void GamePlayScene::UpdatePauseMenu() {
	Input* input = Input::GetInstance();
	const int itemCount = static_cast<int>(PauseMenuItem::Count);
	if (input->TriggerKey(DIK_W) || input->TriggerKey(DIK_UP) || input->TriggerGamepadUp()) {
		selectedPauseMenuItem_ = (selectedPauseMenuItem_ + itemCount - 1) % itemCount;
	}
	if (input->TriggerKey(DIK_S) || input->TriggerKey(DIK_DOWN) || input->TriggerGamepadDown()) {
		selectedPauseMenuItem_ = (selectedPauseMenuItem_ + 1) % itemCount;
	}
	if (input->TriggerKey(DIK_ESCAPE) || input->TriggerGamepadButton(XINPUT_GAMEPAD_START) ||
	    input->TriggerGamepadButton(XINPUT_GAMEPAD_B)) {
		SetPauseMenuOpen(false);
		return;
	}
	if (!input->TriggerKey(DIK_SPACE) && !input->TriggerKey(DIK_RETURN) &&
	    !input->TriggerGamepadButton(XINPUT_GAMEPAD_A)) {
		return;
	}

	AudioManager::GetInstance().PlayEvent(SoundEvent::UiDecide);
	switch (static_cast<PauseMenuItem>(selectedPauseMenuItem_)) {
	case PauseMenuItem::Resume:
		SetPauseMenuOpen(false);
		break;
	case PauseMenuItem::Retry:
		SetPauseMenuOpen(false);
		if (GetSceneManager()) GetSceneManager()->ChangeScene("GAMEPLAY");
		break;
	case PauseMenuItem::StageSelect:
		SetPauseMenuOpen(false);
		if (GetSceneManager()) GetSceneManager()->ChangeScene("STAGE_SELECT");
		break;
	case PauseMenuItem::Count:
		break;
	}
}

/// <summary>
/// スカイボックスの描画処理を行います。
/// </summary>
void GamePlayScene::DrawSkyBox() {
	if (atmosphereSky_) {
		atmosphereSky_->Draw();
	}
	BaseScene::DrawSkyBox();
	if (isShowSkyBox_ && skyBox_) {
		 skyBox_->Draw();
	}
}

/// <summary>
/// 2D 要素の描画処理を行います。
/// </summary>
void GamePlayScene::Draw2D() {
	if (isShowSprite_ && spriteObject_) {
		spriteObject_->Draw();
	}

	if (isShowSprites_) {
		for (auto& spriteObject : spriteObjects_) {
			spriteObject->Draw();
		}
	}

	DrawControlGuide();
}

void GamePlayScene::InitializeControlGuide() {
	constexpr std::array<std::array<const char*, 3>, 2> kIconPaths{{
		{"Resources/2d/UI/Controls/wasd.png", "Resources/2d/UI/Controls/mouse_left.png", "Resources/2d/UI/Controls/escape.png"},
		{"Resources/2d/UI/Controls/left_stick.png", "Resources/2d/UI/Controls/right_stick.png", "Resources/2d/UI/Controls/menu.png"}
	}};
	for (size_t device = 0; device < kIconPaths.size(); ++device) {
		for (size_t row = 0; row < kIconPaths[device].size(); ++row) {
			auto& icon = controlGuideIcons_[device][row];
			icon = std::make_unique<Sprite>();
			icon->Initialize(kIconPaths[device][row]);
		}
	}

	constexpr std::array<const char*, 3> kActionLabels = {"移動", "向き", "ポーズ"};
	for (size_t index = 0; index < kActionLabels.size(); ++index) {
		controlGuideActionTextObjects_[index] = CreateTextObject(
			kActionLabels[index], 18.0f, TextComponent::Anchor::CenterLeft);
		controlGuideActionTextObjects_[index]->GetComponent<TextComponent>()->SetColor(
			{0.96f, 0.94f, 0.88f, 1.0f});
	}
}

void GamePlayScene::UpdateControlGuideDevice() {
	Input* input = Input::GetInstance();
	if (!input) return;

	bool keyboardOrMouseUsed = input->GetMouseMoveX() != 0 || input->GetMouseMoveY() != 0 ||
		input->GetMouseWheelDelta() != 0;
	for (int button = 0; button < 8 && !keyboardOrMouseUsed; ++button) {
		keyboardOrMouseUsed = input->PushMouseButton(button);
	}
	for (int key = 0; key < 256 && !keyboardOrMouseUsed; ++key) {
		keyboardOrMouseUsed = input->PushKey(static_cast<BYTE>(key));
	}

	const Vector3 leftStick = input->GetGamepadLeftStick();
	const Vector3 rightStick = input->GetGamepadRightStick();
	bool gamepadUsed = std::fabs(leftStick.x) > 0.01f || std::fabs(leftStick.z) > 0.01f ||
		std::fabs(rightStick.x) > 0.01f || std::fabs(rightStick.z) > 0.01f;
	constexpr std::array<WORD, 14> kGamepadButtons = {
		XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN,
		XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT,
		XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_BACK,
		XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB,
		XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER,
		XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y
	};
	for (WORD button : kGamepadButtons) {
		gamepadUsed = gamepadUsed || input->TriggerGamepadButton(button);
	}

	if (gamepadUsed) {
		controlGuideUsesGamepad_ = true;
	} else if (keyboardOrMouseUsed) {
		controlGuideUsesGamepad_ = false;
	}
}

void GamePlayScene::DrawControlGuide() {
	// 演出・選択・ポーズ中はそれぞれの専用UIへ視線を集めるため、通常プレイ中だけ表示する。
	if (!controlGuideActionTextObjects_.front() || GetGameplayMode() != GameplayMode::Playing ||
	    startPresentationActive_ || defeatPresentationActive_ || IsLevelUpSelectionActive() ||
	    (GetSceneManager() && GetSceneManager()->IsDemoPlayActive())) {
		return;
	}

	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (!dxCommon) return;
	const float screenWidth = static_cast<float>(dxCommon->GetRenderWidth());
	const float screenHeight = static_cast<float>(dxCommon->GetRenderHeight());
	constexpr float kGuideWidth = 168.0f;
	constexpr float kGuideHeight = 154.0f;
	constexpr float kRightMargin = 8.0f;
	// 画面下端から36pxの位置にある経験値バーの上へ、6px空けて配置する。
	constexpr float kBottomMargin = 42.0f;
	const float guideX = (std::max)(12.0f, screenWidth - kRightMargin - kGuideWidth);
	const float guideY = (std::max)(12.0f, screenHeight - kBottomMargin - kGuideHeight);
	const float guideWidth = (std::min)(kGuideWidth, screenWidth - guideX - kRightMargin);

	SpriteCommon::GetInstance()->SetDraw(kBlendModeNormal);

	constexpr float kIconCenterXOffset = 47.0f;
	constexpr float kActionTextOffset = 90.0f;
	constexpr float kIconWidth = 64.0f;
	constexpr float kIconHeight = 40.0f;
	constexpr float kFirstRowCenterY = 30.0f;
	constexpr float kRowGap = 46.0f;
	const auto& icons = controlGuideIcons_[controlGuideUsesGamepad_ ? 1 : 0];
	for (size_t index = 0; index < controlGuideActionTextObjects_.size(); ++index) {
		const float rowCenterY = guideY + kFirstRowCenterY + static_cast<float>(index) * kRowGap;
		DrawColorSprite(icons[index].get(), guideX + kIconCenterXOffset - kIconWidth * 0.5f,
			rowCenterY - kIconHeight * 0.5f, kIconWidth, kIconHeight, {1.0f, 1.0f, 1.0f, 1.0f});

		Entity* actionText = controlGuideActionTextObjects_[index].get();
		actionText->GetTransform().translate = {guideX + kActionTextOffset, rowCenterY, 0.0f};
		actionText->GetComponent<TextComponent>()->SetLayoutBounds(
			(std::max)(1.0f, guideWidth - kActionTextOffset - 12.0f), kIconHeight);
		actionText->Draw2D();
	}
}

void GamePlayScene::DrawOverlay2D() {
	if (startPresentationActive_) {
		DrawStartPresentation();
		return;
	}
	if (defeatPresentationActive_) {
		DrawDefeatPresentation();
		return;
	}
	if (GetGameplayMode() != GameplayMode::Paused || !pauseOverlaySprite_ || !pausePanelSprite_ || !pauseSelectionSprite_) {
		return;
	}
	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (!dxCommon) return;
	const float screenWidth = static_cast<float>(dxCommon->GetRenderWidth());
	const float screenHeight = static_cast<float>(dxCommon->GetRenderHeight());
	const float panelWidth = (std::min)(520.0f, screenWidth - 50.0f);
	const float panelHeight = (std::min)(500.0f, screenHeight - 40.0f);
	const float panelX = (screenWidth - panelWidth) * 0.5f;
	const float panelY = (screenHeight - panelHeight) * 0.5f;
	const float itemWidth = panelWidth - 80.0f;
	const float itemHeight = 58.0f;
	const float firstItemY = panelY + 125.0f;
	const float itemGap = 14.0f;

	SpriteCommon::GetInstance()->SetDraw(kBlendModeNormal);
	DrawColorSprite(pauseOverlaySprite_.get(), 0.0f, 0.0f, screenWidth, screenHeight, {0.025f, 0.006f, 0.025f, 0.76f});
	DrawColorSprite(pausePanelSprite_.get(), panelX, panelY, panelWidth, panelHeight, {1.0f, 0.98f, 0.90f, 1.0f});
	const float selectedY = firstItemY + selectedPauseMenuItem_ * (itemHeight + itemGap);
	DrawColorSprite(pauseSelectionSprite_.get(), panelX + 40.0f, selectedY, itemWidth, itemHeight,
	    {1.0f, 0.96f, 0.82f, 1.0f});

	pauseTitleTextObject_->GetTransform().translate = {screenWidth * 0.5f, panelY + 72.0f, 0.0f};
	pauseTitleTextObject_->GetComponent<TextComponent>()->SetColor({0.52f, 0.07f, 0.035f, 1.0f});
	pauseTitleTextObject_->Draw2D();
	for (int index = 0; index < static_cast<int>(pauseMenuTextObjects_.size()); ++index) {
		Entity* textObject = pauseMenuTextObjects_[index].get();
		textObject->GetTransform().translate = {
		    screenWidth * 0.5f, firstItemY + index * (itemHeight + itemGap) + itemHeight * 0.5f, 0.0f};
		TextComponent* itemText = textObject->GetComponent<TextComponent>();
		itemText->SetLayoutBounds((std::max)(1.0f, itemWidth - 64.0f), itemHeight - 10.0f);
		itemText->SetColor(
		    index == selectedPauseMenuItem_ ? Vector4{0.50f, 0.055f, 0.025f, 1.0f} : Vector4{0.20f, 0.16f, 0.12f, 1.0f});
		textObject->Draw2D();
	}
	// 御札下端の朱模様より上へ操作案内を置き、装飾と文字を重ねない。
	pauseInstructionTextObject_->GetTransform().translate = {screenWidth * 0.5f, panelY + panelHeight - 76.0f, 0.0f};
	pauseInstructionTextObject_->GetComponent<TextComponent>()->SetColor({0.24f, 0.19f, 0.14f, 1.0f});
	pauseInstructionTextObject_->Draw2D();
}

void GamePlayScene::DrawDefeatPresentation() {
	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (!dxCommon || !pauseOverlaySprite_ || !defeatMessageTextObject_) return;
	const float screenWidth = static_cast<float>(dxCommon->GetRenderWidth());
	const float screenHeight = static_cast<float>(dxCommon->GetRenderHeight());
	const float fogProgress = SmoothStep01(Saturate((defeatPresentationElapsed_ - 0.48f) / 1.55f));
	const float darkness = SmoothStep01(Saturate((defeatPresentationElapsed_ - 1.72f) / 0.90f));
	const float textAlpha = SmoothStep01(Saturate((defeatPresentationElapsed_ - 1.52f) / 0.48f));

	SpriteCommon::GetInstance()->SetDraw(kBlendModeNormal);
	// 左右と下から速度の異なる霧を重ね、単純な白フェードではなく包み込まれる動きを作る。
	const float fogAlpha[] = {0.82f, 0.64f, 0.48f};
	const float fogOffsetX[] = {-0.38f, 0.34f, -0.10f};
	const float fogOffsetY[] = {0.04f, -0.06f, 0.28f};
	const float fogUvSpeedX[] = {-0.16f, 0.13f, -0.22f};
	const float fogUvSpeedY[] = {0.07f, 0.10f, -0.05f};
	for (size_t index = 0; index < startFogSprites_.size(); ++index) {
		Sprite* fogSprite = startFogSprites_[index].get();
		if (!fogSprite) continue;
		EulerTransform transform = fogSprite->GetTransform();
		transform.translate = {
			screenWidth * fogOffsetX[index] * (1.0f - fogProgress),
			screenHeight * fogOffsetY[index] * (1.0f - fogProgress), 0.0f};
		fogSprite->SetTransform(transform);
		fogSprite->SetSize({screenWidth * 1.18f, screenHeight * 1.18f});
		fogSprite->SetColor({0.72f, 0.77f, 0.84f, fogProgress * fogAlpha[index]});
		EulerTransform uvTransform = fogSprite->GetUVTransform();
		uvTransform.scale = {0.92f + index * 0.31f, 1.12f + index * 0.18f, 1.0f};
		uvTransform.translate = {
			defeatPresentationElapsed_ * fogUvSpeedX[index],
			defeatPresentationElapsed_ * fogUvSpeedY[index], 0.0f};
		fogSprite->SetUVTransform(uvTransform);
		fogSprite->Update();
		fogSprite->Draw();
	}
	// 霧が十分にプレイヤーを隠してから黒へ落とし、倒れ姿が急に消えないようにする。
	DrawColorSprite(pauseOverlaySprite_.get(), 0.0f, 0.0f, screenWidth, screenHeight,
		{0.012f, 0.016f, 0.024f, darkness});
	defeatMessageTextObject_->GetTransform().translate = {screenWidth * 0.5f, screenHeight * 0.42f, 0.0f};
	defeatMessageTextObject_->GetComponent<TextComponent>()->SetColor({0.92f, 0.86f, 0.86f, textAlpha});
	defeatMessageTextObject_->Draw2D();
}

void GamePlayScene::DrawStartPresentation() {
	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (!dxCommon) return;
	const float screenWidth = static_cast<float>(dxCommon->GetRenderWidth());
	const float screenHeight = static_cast<float>(dxCommon->GetRenderHeight());
	const float normalizedTime = Saturate(startPresentationElapsed_ / kStartPresentationDuration);

	SpriteCommon::GetInstance()->SetDraw(kBlendModeNormal);
	const float fogScales[3][2] = {{0.90f, 1.34f}, {1.32f, 0.94f}, {1.80f, 1.55f}};
	const float fogSpeeds[3][2] = {{-0.20f, 0.10f}, {0.17f, 0.14f}, {-0.25f, -0.08f}};
	const float fogStrengths[3] = {0.82f, 0.62f, 0.42f};
	for (size_t index = 0; index < startFogSprites_.size(); ++index) {
		Sprite* sprite = startFogSprites_[index].get();
		if (!sprite) continue;
		EulerTransform transform = sprite->GetTransform();
		transform.translate = {0.0f, 0.0f, 0.0f};
		sprite->SetTransform(transform);
		sprite->SetSize({screenWidth, screenHeight});
		sprite->SetColor({1.0f, 1.0f, 1.0f, startFogAlpha_ * fogStrengths[index]});
		EulerTransform uvTransform = sprite->GetUVTransform();
		uvTransform.scale = {fogScales[index][0], fogScales[index][1], 1.0f};
		uvTransform.translate = {
			startPresentationElapsed_ * fogSpeeds[index][0],
			startPresentationElapsed_ * fogSpeeds[index][1], 0.0f};
		sprite->SetUVTransform(uvTransform);
		sprite->Update();
		sprite->Draw();
	}
	// 霧画像より手前に単色白を描き、晴れ始める前は模様や背景を一切見せない。
	if (startWhiteAlpha_ > 0.0f) {
		DrawColorSprite(startWhiteSprite_.get(), 0.0f, 0.0f, screenWidth, screenHeight,
			{1.0f, 1.0f, 1.0f, startWhiteAlpha_});
	}

	if (!startMessageSprite_) return;
	// 着地の余韻で「始め！」を一度だけ強く出し、操作開始までに消す。
	const float textIn = SmoothStep01((normalizedTime - 0.60f) / 0.10f);
	const float textOut = 1.0f - SmoothStep01((normalizedTime - 0.84f) / 0.14f);
	const float textAlpha = textIn * textOut;
	const float textScale = 0.72f + EaseOutCubic(textIn) * 0.28f;
	const float textureWidth = (std::min)(screenWidth * 0.52f, 620.0f);
	EulerTransform messageTransform = startMessageSprite_->GetTransform();
	messageTransform.translate = {screenWidth * 0.5f, screenHeight * 0.42f, 0.0f};
	startMessageSprite_->SetTransform(messageTransform);
	startMessageSprite_->SetSize({textureWidth * textScale, textureWidth * 0.5f * textScale});
	startMessageSprite_->SetColor({1.0f, 1.0f, 1.0f, textAlpha});
	startMessageSprite_->Update();
	startMessageSprite_->Draw();
}

/// <summary>
/// 3D 要素の描画処理を行います。
/// </summary>
void GamePlayScene::Draw3D() {
	if (isShowObject3D_ && object3dObject_) {
		object3dObject_->Draw();
	}

	if (isShowCylinder_ && cylinderGameObject_) {
		cylinderGameObject_->Draw();
	}

	if (isShowSphere_ && sphereGameObject_) {
		sphereGameObject_->Draw();
	}

	if (isShowInstancing_ && instancingModel_) {
		if (Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera()) {
			UpdateGrassInteractors(camera->GetTranslate());
			std::optional<InstancingModel::ExcludedAreaXZ> excludedArea;
			if (GetSceneManager() && GetSceneManager()->GetActiveGameplayStageId() == "stage3") {
				// 屋敷の床は40×40。風や踏み込みで曲がった葉が入り込まないよう、外周に余白を加える。
				excludedArea = InstancingModel::ExcludedAreaXZ{-21.0f, 21.0f, -21.0f, 21.0f};
			}
			instancingModel_->Draw(camera, excludedArea);
		}
	}

	if (!startPresentationActive_ && !defeatPresentationActive_) {
		const PlayerComponent* player = FindActivePlayer();
		if (player && player->GetOwner() && player->GetCurrentHealth() > 0.0f) {
			DrawPlayerFacingMarker(player->GetOwner()->GetTransform());
		}
	}
}

void GamePlayScene::UpdateGrassInteractors(const Vector3& cameraPosition) {
	instancingModel_->ClearInteractors();

	const PlayerComponent* player = FindActivePlayer();
	const Entity* playerObject = player ? player->GetOwner() : nullptr;
	const Vector3 focusPosition = playerObject ? playerObject->GetTransform().translate : cameraPosition;
	size_t enemyLimit = GrassInstancingModel::kMaxInteractors;
	if (playerObject && player->GetCurrentHealth() > 0.0f) {
		instancingModel_->AddInteractor(focusPosition, 1.15f);
		--enemyLimit;
	}

	struct NearbyEnemy {
		const Entity* object;
		float distanceSquared;
	};
	std::vector<NearbyEnemy> nearbyEnemies;
	for (const Entity* object : GetSceneObjects()) {
		const EnemyComponent* enemy = object ? object->GetComponent<EnemyComponent>() : nullptr;
		if (!enemy || !enemy->IsEnabled() || enemy->GetCurrentHealth() <= 0.0f) continue;
		const Vector3 offset = object->GetTransform().translate - focusPosition;
		const float distanceSquared = offset.x * offset.x + offset.z * offset.z;
		if (distanceSquared <= 28.0f * 28.0f) nearbyEnemies.push_back({object, distanceSquared});
	}
	const size_t enemyCount = (std::min)(nearbyEnemies.size(), enemyLimit);
	std::partial_sort(nearbyEnemies.begin(), nearbyEnemies.begin() + enemyCount, nearbyEnemies.end(), [](const NearbyEnemy& a, const NearbyEnemy& b) {
		return a.distanceSquared < b.distanceSquared;
	});
	for (size_t i = 0; i < enemyCount; ++i) {
		const EulerTransform& transform = nearbyEnemies[i].object->GetTransform();
		const float scale = (std::max)(std::abs(transform.scale.x), std::abs(transform.scale.z));
		instancingModel_->AddInteractor(transform.translate, std::clamp(scale * 0.85f, 0.75f, 4.0f));
	}
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void GamePlayScene::Finalize() {
	SetPauseMenuOpen(false);
	if (atmosphereSky_) {
		atmosphereSky_->Finalize();
		atmosphereSky_.reset();
	}
	// 演出途中でシーンが破棄された場合も、深度霧を次のシーンへ残さない。
	if (startPresentationActive_ || defeatPresentationActive_) {
		UpdateStartFogFade(1.0f);
	}
	for (auto& fogSprite : startFogSprites_) fogSprite.reset();
	startWhiteSprite_.reset();
	startMessageSprite_.reset();
	startPresentationPlayer_ = nullptr;
	defeatPresentationActive_ = false;
	defeatTransitionRequested_ = false;
	defeatPresentationPlayer_ = nullptr;
	defeatMessageTextObject_.reset();
	pauseOverlaySprite_.reset();
	pausePanelSprite_.reset();
	pauseSelectionSprite_.reset();
	pauseTitleTextObject_.reset();
	pauseMenuTextObjects_.clear();
	pauseInstructionTextObject_.reset();
	controlGuideIcons_ = {};
	for (auto& actionText : controlGuideActionTextObjects_) actionText.reset();
	BaseScene::Finalize();
	spriteComponent_ = nullptr;
	spriteComponents_.clear();
	emitters_.clear();
	modelComponent_ = nullptr;
	sphereComponent_ = nullptr;
	cylinderComponent_ = nullptr;
	spriteObject_.reset();
	spriteObjects_.clear();
	emitterObjects_.clear();
	ParticleManager::GetInstance()->ClearGroups();
	object3dObject_.reset();
	sphereGameObject_.reset();
	cylinderGameObject_.reset();
	instancingModel_.reset();
	skyBox_.reset();
}

/// <summary>
/// ImGui によるデバッグ用 UI の表示と編集処理を行います。
/// </summary>
void GamePlayScene::ImGuiUpdate() {
#ifdef USE_IMGUI
	cameraPosition_ = Object3dCommon::GetInstance()->GetDefaultCamera()->GetTranslate();
	cameraRotation_ = Object3dCommon::GetInstance()->GetDefaultCamera()->GetRotate();
	if (!ImGui::GetIO().WantCaptureMouse) {
		const float wheelZoomSpeed = 0.01f;
		cameraPosition_.z += static_cast<float>(Input::GetInstance()->GetMouseWheelDelta()) * wheelZoomSpeed;
	}

	const EditorLayout editorLayout = MakeEditorLayout();

	if (BeginEditorPanel("ヒエラルキー###Hierarchy", editorLayout.hierarchyPos, editorLayout.hierarchySize)) {
		ImGui::Text("シーンの表示設定");
		ImGui::Separator();

		ImGui::Checkbox("スカイボックスを表示", &isShowSkyBox_);
		ImGui::Checkbox("メインスプライトを表示", &isShowSprite_);
		ImGui::Checkbox("追加スプライトを表示", &isShowSprites_);
		ImGui::Checkbox("平面を表示", &isShowObject3D_);
		ImGui::Checkbox("草を表示", &isShowInstancing_);
		ImGui::Checkbox("球を表示", &isShowSphere_);
		ImGui::Checkbox("円柱を表示", &isShowCylinder_);
		ImGui::Checkbox("パーティクルを表示", &isShowParticles_);

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Text("システム情報");
		ImGui::Text("フレームレート：%.1f FPS", ImGui::GetIO().Framerate);
		ImGui::Text("フレーム時間：%.3f ms", 1000.0f / ImGui::GetIO().Framerate);

		static bool showDemoWindow = false;
		ImGui::Checkbox("ImGuiのデモを表示", &showDemoWindow);
		if (showDemoWindow) {
			ImGui::ShowDemoWindow(&showDemoWindow);
		}
	}
	ImGui::End();

	if (BeginEditorPanel("インスペクター###Inspector", editorLayout.inspectorPos, editorLayout.inspectorSize)) {
		if (ImGui::CollapsingHeader("カメラ設定###Camera Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("camera pos", &cameraPosition_.x, 0.1f);
			ImGui::SliderAngle("カメラのX回転", &cameraRotation_.x);
			ImGui::SliderAngle("カメラのY回転", &cameraRotation_.y);
			ImGui::SliderAngle("カメラのZ回転", &cameraRotation_.z);
		}
	}
	ImGui::End();

	if (BeginEditorPanel("パーティクルエディター###Particle Editor", editorLayout.particlePos, editorLayout.particleSize)) {
		if (emitters_.empty()) {
			ImGui::Text("パーティクルエミッターがありません。");
		} else {
			std::vector<const char*> emitterNames;
			for (const auto& emitter : emitters_) {
				emitterNames.push_back(emitter->GetGroupName().c_str());
			}

			if (currentParticleIndex_ >= static_cast<int>(emitters_.size())) {
				currentParticleIndex_ = 0;
			}
			ImGui::Combo("対象パーティクル", &currentParticleIndex_, emitterNames.data(), static_cast<int>(emitterNames.size()));
			ImGui::Separator();

			auto& targetEmitter = emitters_[currentParticleIndex_];
			ParticleEmitParam param = targetEmitter->GetParam();
			ImGui::Text("編集中：%s", targetEmitter->GetGroupName().c_str());
			ImGui::DragFloat("寿命（秒）", &param.lifeTime, 0.01f, 0.1f, 20.0f);
			ImGui::DragFloat3("Start Scale", &param.scale.x, 0.01f);
			ImGui::DragFloat3("End Scale", &param.endScale.x, 0.01f);
			ImGui::ColorEdit4("Start Color", &param.color.x);
			ImGui::ColorEdit4("End Color", &param.endColor.x);
			targetEmitter->SetParam(param);

			if (ImGui::Button("試しに放出", ImVec2(120, 30))) {
				targetEmitter->Emit();
			}
		}
	}
	ImGui::End();

	Object3dCommon::GetInstance()->GetDefaultCamera()->SetTranslate(cameraPosition_);
	Object3dCommon::GetInstance()->GetDefaultCamera()->SetRotate(cameraRotation_);
	return;

	spriteTransform_ = spriteComponent_->GetTransform();
	spriteUVTransform_ = spriteComponent_->GetUVTransform();
	spriteColor_ = spriteComponent_->GetColor();
	spriteSize_ = spriteComponent_->GetSize();
	spriteAnchor_ = spriteComponent_->GetAnchorPoint();
	isFlipX_ = spriteComponent_->GetIsFlipX();
	isFlipY_ = spriteComponent_->GetIsFlipY();
	textureLeftTop_ = spriteComponent_->GetTextureLeftTop();
	textureSize_ = spriteComponent_->GetTextureSize();

	modelPosition_ = modelComponent_->GetTranslate();
	modelRotation_ = modelComponent_->GetRotate();
	modelScale_ = modelComponent_->GetScale();
	lightColor_ = modelComponent_->GetLightColor();
	lightDirection_ = modelComponent_->GetLightDirection();
	lightIntensity_ = modelComponent_->GetLightIntensity();
	float	environmentMultiplier = modelComponent_->GetEnvironmentMultiplier();

	Vector3 spherePosition = sphereComponent_->GetTranslate();
	Vector3 sphereRotation = sphereComponent_->GetRotate();
	Vector3 sphereScale = sphereComponent_->GetScale();

	Vector4 pointLightColor = modelComponent_->GetPointLightColor();
	Vector3 pointLightPosition = modelComponent_->GetPointLightPosition();
	float pointLightIntensity = modelComponent_->GetPointLightIntensity();
	float pointLightRadius = modelComponent_->GetPointLightRadius();
	float pointLightDecay = modelComponent_->GetPointLightDecay();
	bool isPointLightSet = modelComponent_->GetIsPointLightSet();
	const EditorLayout layout = MakeEditorLayout();

	if (BeginEditorPanel("ヒエラルキー###Hierarchy", layout.hierarchyPos, layout.hierarchySize)) {
		ImGui::Text("シーンの表示設定");
		ImGui::Separator();

		ImGui::Checkbox("スカイボックスを表示", &isShowSkyBox_);
		ImGui::Checkbox("メインスプライトを表示", &isShowSprite_);
		ImGui::Checkbox("追加スプライトを表示", &isShowSprites_);
		ImGui::Checkbox("平面を表示", &isShowObject3D_);
		ImGui::Checkbox("インスタンシングモデルを表示", &isShowInstancing_);
		ImGui::Checkbox("球を表示", &isShowSphere_);
		ImGui::Checkbox("円柱を表示", &isShowCylinder_);
		ImGui::Checkbox("パーティクルを表示", &isShowParticles_);

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Text("システム情報");
		ImGui::Text("フレームレート：%.1f FPS", ImGui::GetIO().Framerate);
		ImGui::Text("フレーム時間：%.3f ms", 1000.0f / ImGui::GetIO().Framerate);

		static bool showDemoWindow = false;
		ImGui::Checkbox("ImGuiのデモを表示", &showDemoWindow);
		if (showDemoWindow) {
			ImGui::ShowDemoWindow(&showDemoWindow);
		}
	}
	ImGui::End();

	if (BeginEditorPanel("インスペクター###Inspector", layout.inspectorPos, layout.inspectorSize)) {
		if (ImGui::CollapsingHeader("カメラ設定###Camera Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("camera pos", &cameraPosition_.x, 0.1f);
			ImGui::SliderAngle("カメラのX回転", &cameraRotation_.x);
			ImGui::SliderAngle("カメラのY回転", &cameraRotation_.y);
			ImGui::SliderAngle("カメラのZ回転", &cameraRotation_.z);
		}

		if (ImGui::CollapsingHeader("モデル設定###Model Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("model pos", &modelPosition_.x, 0.1f);
			ImGui::SliderAngle("モデルのX回転", &modelRotation_.x);
			ImGui::SliderAngle("モデルのY回転", &modelRotation_.y);
			ImGui::SliderAngle("モデルのZ回転", &modelRotation_.z);
			ImGui::DragFloat3("model scale", &modelScale_.x, 0.1f);
			ImGui::DragFloat("環境光の倍率", &environmentMultiplier, 0.01f, 0.0f, 1.0f);
			ImGui::DragFloat3("sphere pos", &spherePosition.x, 0.1f);
			ImGui::DragFloat3("sphere rotate", &sphereRotation.x, 0.1f);
			ImGui::DragFloat3("sphere scale", &sphereScale.x, 0.1f);
		}

		if (ImGui::CollapsingHeader("スプライト設定###Sprite Settings")) {
			ImGui::DragFloat2("sprite pos", &spriteTransform_.translate.x, 0.3f);
			ImGui::SliderAngle("スプライトの回転", &spriteTransform_.rotate.z);
			ImGui::DragFloat2("sprite scale", &spriteSize_.x, 0.3f);
			ImGui::ColorEdit4("sprite color", &spriteColor_.x);
			ImGui::DragFloat2("anchor point", &spriteAnchor_.x, 0.01f, 0.0f, 1.0f);
			ImGui::DragFloat2("texture left top", &textureLeftTop_.x, 1.0f, 0.0f, 512.0f);
			ImGui::DragFloat2("texture size", &textureSize_.x, 1.0f, 0.0f, 512.0f);
			ImGui::Checkbox("左右反転", &isFlipX_);
			ImGui::Checkbox("上下反転", &isFlipY_);
			ImGui::DragFloat2("UV translate", &spriteUVTransform_.translate.x, 0.01f, -10.0f, 10.0f);
			ImGui::DragFloat2("UV scale", &spriteUVTransform_.scale.x, 0.01f, 0.0f, 10.0f);
			ImGui::SliderAngle("UV回転", &spriteUVTransform_.rotate.z);
		}

		if (ImGui::CollapsingHeader("光の設定###Light Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::ColorEdit4("light color", &lightColor_.x);
			ImGui::DragFloat3("light direction", &lightDirection_.x, 0.1f, -1.0f, 1.0f);
			ImGui::DragFloat("光の強度", &lightIntensity_, 0.1f, 0.0f, 10.0f);
			ImGui::Checkbox("点光源を有効化", &isPointLightSet);
			ImGui::ColorEdit4("point light color", &pointLightColor.x);
			ImGui::DragFloat3("point light position", &pointLightPosition.x, 0.1f);
			ImGui::DragFloat("点光源の強度", &pointLightIntensity, 0.1f, 0.0f, 10.0f);
			ImGui::DragFloat("点光源の半径", &pointLightRadius, 0.1f, 0.0f, 20.0f);
			ImGui::DragFloat("点光源の減衰", &pointLightDecay, 0.1f, 0.0f, 10.0f);
			ImGui::DragFloat("環境光の倍率", &environmentMultiplier, 0.01f, 0.0f, 1.0f);
		}
	}
	ImGui::End();

	BeginEditorPanel("パーティクルエディター###Particle Editor", layout.particlePos, layout.particleSize);

	std::vector<const char*> emitterNames;
	for (const auto& emitter : emitters_) {
		emitterNames.push_back(emitter->GetGroupName().c_str());
	}

	ImGui::Combo("対象パーティクル", &currentParticleIndex_, emitterNames.data(), static_cast<int>(emitterNames.size()));

	ImGui::Separator();

	if (!emitters_.empty() && currentParticleIndex_ < emitters_.size()) {
		auto& targetEmitter = emitters_[currentParticleIndex_];

		ParticleEmitParam param = targetEmitter->GetParam();

		ImGui::Text("編集中：%s", targetEmitter->GetGroupName().c_str());

		if (ImGui::CollapsingHeader("基本設定###1. Basic Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
			bool isActive = targetEmitter->GetIsActive();
			if (ImGui::Checkbox("描画と更新を有効化", &isActive)) {
				targetEmitter->SetIsActive(isActive);
			}

			int count = static_cast<int>(param.count);
			if (ImGui::DragInt("放出数", &count, 1, 0, static_cast<int>(ParticleManager::kMaxParticle))) {
				param.count = static_cast<uint32_t>(count);
			}

			float frequency = targetEmitter->GetFrequency();
			if (ImGui::DragFloat("放出間隔（秒）", &frequency, 0.01f, 0.01f, 10.0f)) {
				targetEmitter->SetFrequency(frequency);
			}
			ImGui::Separator();

			ImGui::DragFloat("寿命（秒）", &param.lifeTime, 0.01f, 0.1f, 20.0f);
			
			ImGui::Checkbox("ビルボード化", &param.isBillboard);

			ImGui::DragFloat3("Random Pos Range", &param.randomPositionRange.x, 0.01f);
			ImGui::Text("テクスチャ");

			std::vector<const char*> textureNames;
			for (const auto& path : availableTextures_) {
				textureNames.push_back(path.c_str());
			}

			int currentTexIndex = 0;
			std::string currentPath = targetEmitter->GetTextureFilePath();
			for (int i = 0; i < availableTextures_.size(); ++i) {
				if (availableTextures_[i] == currentPath) {
					currentTexIndex = i;
					break;
				}
			}

			if (ImGui::Combo("パーティクルテクスチャ", &currentTexIndex, textureNames.data(), static_cast<int>(textureNames.size()))) {
				targetEmitter->SetTexture(availableTextures_[currentTexIndex]);
			}

			ImGui::Separator();
			ImGui::Text("合成モード");
			const char* blendModeNames[] = { "なし", "通常", "加算", "減算", "乗算", "スクリーン" };

			int currentBlendMode = static_cast<int>(targetEmitter->GetBlendMode());

			if (ImGui::Combo("##BlendMode", &currentBlendMode, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
				BlendMode newMode = static_cast<BlendMode>(currentBlendMode);
				targetEmitter->SetBlendMode(newMode);

				ParticleManager::GetInstance()->SetGroupBlendMode(targetEmitter->GetGroupName(), newMode);
			}
			ImGui::Text("メッシュの種類");
			const char* meshTypeNames[] = { "四角形", "リング" };

			int currentMeshType = static_cast<int>(targetEmitter->GetMeshType());

			if (ImGui::Combo("##MeshType", &currentMeshType, meshTypeNames, IM_ARRAYSIZE(meshTypeNames))) {
				ParticleMeshType newType = static_cast<ParticleMeshType>(currentMeshType);
				targetEmitter->SetMeshType(newType);

			}
			ImGui::Separator();
		}

		if (ImGui::CollapsingHeader("移動と物理###2. Movement & Physics", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("Base Velocity", &param.baseVelocity.x, 0.01f);
			ImGui::DragFloat3("Random Vel Range", &param.randomVelocityRange.x, 0.01f);

			ImGui::DragFloat3("Acceleration", &param.acceleration.x, 0.001f);
		}

		if (ImGui::CollapsingHeader("大きさと色###3. Scale & Color", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Text("大きさ");
			ImGui::DragFloat3("Start Scale", &param.scale.x, 0.01f);
			ImGui::DragFloat3("End Scale", &param.endScale.x, 0.01f);
			ImGui::DragFloat3("Random Scale Range", &param.randomScaleRange.x, 0.01f);

			ImGui::Spacing();

			ImGui::Text("色");
			ImGui::ColorEdit4("Start Color", &param.color.x);
			ImGui::ColorEdit4("End Color", &param.endColor.x);
		}

		if (ImGui::CollapsingHeader("回転###4. Rotation")) {
			ImGui::DragFloat3("Base Rotate", &param.baseRotate.x, 0.01f);
			ImGui::Checkbox("ランダム回転を有効化", &param.isRandomRotate);
			if (param.isRandomRotate) {
				ImGui::DragFloat3("Random Rot Range", &param.randomRotateRange.x, 0.01f);
			}
		}

		targetEmitter->SetParam(param);

		ImGui::Separator();

		if (ImGui::Button("試しに放出", ImVec2(120, 30))) {
			targetEmitter->Emit();
		}
	}

	ImGui::Separator();

	if (ImGui::Button("すべてJSONに保存", ImVec2(150, 40))) {
		for (auto& emitter : emitters_) {
			emitter->SaveToJson("Resources/Data/emit_status.json");
		}
	}

	ImGui::End();

	sphereComponent_->SetTranslate(spherePosition);
	sphereComponent_->SetRotate(sphereRotation);
	sphereComponent_->SetScale(sphereScale);
	modelComponent_->IsPointLightSet(isPointLightSet);
	sphereComponent_->IsPointLightSet(isPointLightSet);

	modelComponent_->SetPointLight(pointLightColor, pointLightPosition, pointLightIntensity, pointLightRadius, pointLightDecay);
	sphereComponent_->SetPointLight(pointLightColor, pointLightPosition, pointLightIntensity, pointLightRadius, pointLightDecay);
	modelComponent_->SetEnvironmentMultiplier(environmentMultiplier);

	Object3dCommon::GetInstance()->GetDefaultCamera()->SetTranslate(cameraPosition_);
	Object3dCommon::GetInstance()->GetDefaultCamera()->SetRotate(cameraRotation_);
	modelComponent_->SetTranslate(modelPosition_);
	modelComponent_->SetRotate(modelRotation_);
	modelComponent_->SetScale(modelScale_);
	spriteComponent_->SetIsFlipX(isFlipX_);
	spriteComponent_->SetIsFlipY(isFlipY_);
	spriteComponent_->SetAnchorPoint(spriteAnchor_);
	spriteComponent_->SetTransform(spriteTransform_);
	spriteComponent_->SetUVTransform(spriteUVTransform_);
	spriteComponent_->SetColor(spriteColor_);
	spriteComponent_->SetSize(spriteSize_);
	spriteComponent_->SetTextureLeftTop(textureLeftTop_);
	spriteComponent_->SetTextureSize(textureSize_);
	modelComponent_->SetDirectionalLight(lightColor_, lightDirection_, lightIntensity_);
	sphereComponent_->SetDirectionalLight(lightColor_, lightDirection_, lightIntensity_);
#endif
}


