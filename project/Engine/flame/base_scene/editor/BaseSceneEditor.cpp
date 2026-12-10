#include <cstdint>
#include "base_scene/BaseScene.h"
#include "StringUtility.h"
#include "helpers/BaseSceneEditorGeometry.h"
#include "helpers/BaseSceneResourceCatalog.h"
#include "repositories/EnemyStatusRepository.h"
#include "repositories/ParticlePresetRepository.h"
#include "repositories/PlayerStatusRepository.h"

#include <array>
#include <cmath>

#ifdef USE_IMGUI
#include "../../../../../imgui/ImGuizmo.h"
#include <cctype>
#include <limits>
#endif
#include "base_scene/details/BaseSceneEditorDetails.h"
#include "services/PlayerAssembler.h"

namespace SVEngine {

using namespace baseSceneResourceCatalog;
#ifdef USE_IMGUI
using namespace baseSceneEditorDetails;
#endif

Entity* BaseScene::CreateEditorObject(EditorCreateType type, const std::string& modelFilePath) {
	auto object = std::make_unique<Entity>();
	object->SetEditorType(baseSceneEditorGeometry::EditorCreateTypeName(type));

	/// <summary>生成タイプと初期化処理を対応付ける型消去登録です。</summary>
	struct EditorObjectRegistration {
		EditorCreateType type;
		bool (*initialize)(BaseScene& scene, Entity& object, const std::string& resourceName);
	};

	// 新しい生成タイプはこの表へ登録し、継承階層を増やさず生成手順だけを差し替える。
	static const std::array<EditorObjectRegistration, 14> kRegistrations = {{
		{EditorCreateType::kEmpty, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("Empty"));
			return true;
		}},
		{EditorCreateType::kObject3dSphere, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("Sphere"));
			ModelManager::GetInstance()->LoadModel("sphere.obj");
			object.AddComponent<Object3dComponent>()->SetModel("sphere.obj");
			return true;
		}},
		{EditorCreateType::kObject3dCylinder, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("Cylinder"));
			Object3dComponent* object3d = object.AddComponent<Object3dComponent>();
			object3d->CreateCylinder(1.0f, 2.0f, 16, true, true);
			object3d->SetTexture("Resources/2d/Sprite/gradationLine.png");
			return true;
		}},
		{EditorCreateType::kObject3dCylinderOpen, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("OpenCylinder"));
			Object3dComponent* object3d = object.AddComponent<Object3dComponent>();
			object3d->CreateCylinder(1.0f, 2.0f, 16, false, false);
			object3d->SetTexture("Resources/2d/Sprite/gradationLine.png");
			return true;
		}},
		{EditorCreateType::kSprite, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			const std::string spriteBaseName = resourceName.empty()
				? "Sprite" : stringUtility::PathToUtf8(stringUtility::Utf8ToPath(resourceName).stem());
			object.SetName(scene.MakeUniqueObjectName(spriteBaseName.empty() ? "Sprite" : spriteBaseName));
			SpriteComponent* sprite = object.AddComponent<SpriteComponent>();
			const std::vector<std::string> textures = CollectResourceTexturePaths();
			const std::string textureFilePath = !resourceName.empty()
				? resourceName
				: textures.empty() ? "Resources/2d/Sprite/uvChecker.png"
					: textures[(std::min)(scene.selectedTextureIndex_, static_cast<int32_t>(textures.size()) - 1)];
			TextureManager::GetInstance()->LoadTexture(textureFilePath);
			sprite->Initialize(textureFilePath);
			object.GetTransform().scale = {100.0f, 100.0f, 1.0f};
			sprite->SetSize({100.0f, 100.0f});
			return true;
		}},
		{EditorCreateType::kText, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("Text"));
			TextComponent* text = object.AddComponent<TextComponent>();
			text->SetText("Text");
			text->SetFontName("Default");
			text->SetFontSize(32.0f);
			object.GetTransform().translate = {100.0f, 100.0f, 0.0f};
			return true;
		}},
		{EditorCreateType::kLoadedModel, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			if (resourceName.empty()) {
				return false;
			}
			if (resourceName.starts_with("Resources/3d/Stage/") &&
				!ModelManager::GetInstance()->FindModel(resourceName)) {
				const auto assets = CollectStageModelAssets();
				const auto* asset = FindStageModelAsset(assets, resourceName);
				if (!asset || !LoadStageModelAsset(*asset)) {
					return false;
				}
			}
			if (!ModelManager::GetInstance()->FindModel(resourceName)) {
				return false;
			}
			object.SetName(scene.MakeUniqueObjectName(stringUtility::PathToUtf8(stringUtility::Utf8ToPath(resourceName).stem())));
			object.SetEditorType("LoadedModel:" + resourceName);
			object.AddComponent<Object3dComponent>()->SetModel(resourceName);
			return true;
		}},
		{EditorCreateType::kAnimatedModel, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			if (resourceName.empty() || !ModelManager::GetInstance()->FindModel(resourceName)) {
				return false;
			}
			object.SetName(scene.MakeUniqueObjectName(stringUtility::PathToUtf8(stringUtility::Utf8ToPath(resourceName).stem())));
			object.SetEditorType("AnimatedModel:" + resourceName);
			Object3dComponent* object3d = object.AddComponent<Object3dComponent>();
			object3d->SetModel(resourceName);
			object3d->SetDrawSkeleton(true);
			return true;
		}},
		{EditorCreateType::kCamera, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("Camera"));
			object.AddComponent<CameraComponent>()->SetFovY(0.45f);
			object.GetTransform().translate = {0.0f, 4.0f, -10.0f};
			return true;
		}},
		{EditorCreateType::kPointLight, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("PointLight"));
			ModelManager::GetInstance()->LoadModel("sphere.obj");
			Object3dComponent* object3d = object.AddComponent<Object3dComponent>();
			object3d->SetModel("sphere.obj");
			object3d->IsPointLightSet(true);
			object3d->SetPointLight({1.0f, 1.0f, 1.0f, 1.0f}, object.GetTransform().translate, 1.0f, 10.0f, 1.0f);
			object.GetTransform().scale = {0.25f, 0.25f, 0.25f};
			return true;
		}},
		{EditorCreateType::kParticleEmitter, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			object.SetName(scene.MakeUniqueObjectName("ParticleEmitter"));
			ParticleEmitterComponent* emitter = object.AddComponent<ParticleEmitterComponent>();
			const std::string groupName = object.GetName();
			ParticlePresetData preset;
			// プリセット未指定時は、従来と同じ円形テクスチャで新規エミッターを作る。
			preset.textureFilePath = "Resources/2d/Sprite/circle.png";
			const bool hasPreset = particlePresetRepository::Load(resourceName, preset);
			if (!ParticleManager::GetInstance()->HasGroup(groupName)) {
				ParticleManager::GetInstance()->CreateParticleGroup(
					groupName, preset.textureFilePath, preset.meshType);
			}
			emitter->SetGroupName(groupName);
			if (hasPreset) {
				ApplyParticlePreset(emitter, preset);
			} else {
				emitter->SetTexture(preset.textureFilePath);
				emitter->SetMeshType(preset.meshType);
				emitter->SetFrequency(0.0f);
				ParticleEmitParam param = emitter->GetParam();
				param.count = 10;
				param.lifeTime = 1.0f;
				param.scale = {1.0f, 1.0f, 1.0f};
				param.endScale = {0.0f, 0.0f, 0.0f};
				param.randomPositionRange = {0.5f, 0.5f, 0.5f};
				param.randomVelocityRange = {0.5f, 0.5f, 0.5f};
				emitter->SetParam(param);
			}
			return true;
		}},
		{EditorCreateType::kPlayer, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			const std::string playerTypeName = resourceName.empty() ? "Default" : resourceName;
			PlayerStats playerStats = LoadPlayerStats(playerTypeName);
			object.SetName(scene.MakeUniqueObjectName(playerTypeName.empty() ? "Player" : playerTypeName));
			PlayerComponent* player = object.AddComponent<PlayerComponent>();
			PlayerAttackComponent* attack = object.AddComponent<PlayerAttackComponent>();
			ApplyPlayerDefinition(
				player,
				attack,
				playerTypeName,
				playerStats,
				ApplyPlayerStatusItems(playerStats, LoadPlayerStatusItemDefinitions()),
				LoadPlayerAttackDefinitions());
			object.GetTransform().scale = {playerStats.sizeScale, playerStats.sizeScale, playerStats.sizeScale};
			player->SetSpawnPoint(object.GetTransform().translate);

			Object3dComponent* object3d = object.AddComponent<Object3dComponent>();
			std::string playerModelFilePath = playerStats.modelFilePath;
			if (!playerModelFilePath.empty() && !ModelManager::GetInstance()->FindModel(playerModelFilePath)) {
				// プレイヤー定義のモデル種別と配置先を使い、エディタ生成でも実行時と同じ読込条件にする。
				ModelManager::GetInstance()->LoadModel(playerModelFilePath, playerStats.isAnimationModel, playerStats.modelDirectory);
			}
			if (playerModelFilePath.empty() || !ModelManager::GetInstance()->FindModel(playerModelFilePath)) {
				ModelManager::GetInstance()->LoadModel("sphere.obj");
				playerModelFilePath = "sphere.obj";
				playerStats.modelFilePath = playerModelFilePath;
				player->ApplyStats(
					playerStats,
					ApplyPlayerStatusItems(playerStats, LoadPlayerStatusItemDefinitions()));
			}
			object3d->SetModel(playerModelFilePath);
			Model* playerModel = ModelManager::GetInstance()->FindModel(playerModelFilePath);
			const bool isAnimationModel = playerModel && playerModel->GetIsAnimation();
			object3d->SetDrawSkeleton(isAnimationModel);
			player->SetModelFilePath(playerModelFilePath, isAnimationModel);

			OBBColliderComponent* collider = object.AddComponent<OBBColliderComponent>();
			collider->SetHalfSize({0.5f, 1.0f, 0.5f});
			collider->SetCenterOffset({0.0f, 1.0f, 0.0f});
			collider->SetPushBackEnabled(true);
			CameraComponent* camera = object.AddComponent<CameraComponent>();
			camera->SetLocalOffset({0.0f, 15.0f, 0.0f});
			camera->SetOverrideRotationEnabled(true);
			camera->SetOverrideRotation({mathConstants::kPi * 0.5f, 0.0f, 0.0f});
			camera->SetFovY(0.75f);
			camera->SetFarClip(1000.0f);
			return true;
		}},
		{EditorCreateType::kEnemySpawnPoint, [](BaseScene& scene, Entity& object, const std::string&) {
			object.SetName(scene.MakeUniqueObjectName("EnemySpawnPoint"));
			object.AddComponent<EnemySpawnPointComponent>();
			return true;
		}},
		{EditorCreateType::kEnemy, [](BaseScene& scene, Entity& object, const std::string& resourceName) {
			const std::string enemyTypeName = resourceName.empty() ? "Default" : resourceName;
			const EnemyStats enemyStats = LoadEnemyStats(enemyTypeName);
			object.SetName(scene.MakeUniqueObjectName(enemyTypeName));
			object.SetEditorType("Enemy");
			EnemyComponent* enemy = object.AddComponent<EnemyComponent>();
			enemy->SetEnemyTypeName(enemyTypeName);
			enemy->ApplyStats(enemyStats);
			ModelManager::GetInstance()->LoadModel("sphere.obj");
			object.AddComponent<Object3dComponent>()->SetModel("sphere.obj");
			const float enemyScale = 0.75f * enemyStats.sizeScale;
			object.GetTransform().scale = {enemyScale, enemyScale, enemyScale};
			OBBColliderComponent* collider = object.AddComponent<OBBColliderComponent>();
			collider->SetHalfSize({0.4f, 0.4f, 0.4f});
			collider->SetPushBackEnabled(true);
			return true;
		}}
	}};

	const EditorObjectRegistration* selectedRegistration = nullptr;
	for (const EditorObjectRegistration& registration : kRegistrations) {
		if (registration.type == type) {
			selectedRegistration = &registration;
			break;
		}
	}
	if (!selectedRegistration || !selectedRegistration->initialize(*this, *object, modelFilePath)) {
		return nullptr;
	}

	object->Update();
	sceneObjects_.push_back(std::move(object));
	sceneEditorState_.SelectLastOrClear(sceneObjects_.size());
	if (type == EditorCreateType::kPlayer || (type == EditorCreateType::kCamera && !sceneEditorState_.HasActiveCamera())) {
		SetActiveCameraObject(sceneObjects_.back().get());
	}
	++nextObjectId_;
	return sceneObjects_.back().get();
}

/// <summary>
/// 現在選択中のエディタオブジェクトを削除します。
/// </summary>
void BaseScene::DeleteSelectedEditorObject() {
	if (!sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		return;
	}
	const int32_t selectedObjectIndex = sceneEditorState_.GetSelectedObjectIndex();

	const bool deletesActiveCamera =
	    sceneEditorState_.HasActiveCamera() &&
	    sceneObjects_[selectedObjectIndex]->GetName() == sceneEditorState_.GetActiveCameraName();
	const std::string deletedObjectName = sceneObjects_[selectedObjectIndex]->GetName();
	// 所有オブジェクトを破棄する前に、残るComponentから対象への非所有参照を解除する。
	ClearEntityReferences(sceneObjects_[selectedObjectIndex].get());
	sceneObjects_.erase(sceneObjects_.begin() + selectedObjectIndex);
	for (const auto& object : sceneObjects_) {
		if (object->GetParentName() == deletedObjectName) {
			TrySetObjectParent(object.get(), "");
		}
	}
	sceneEditorState_.ClampSelection(sceneObjects_.size());

	if (deletesActiveCamera) {
		Entity* nextCamera = FindFirstCameraObject();
		if (nextCamera) {
			SetActiveCameraObject(nextCamera);
		} else {
			sceneEditorState_.ClearActiveCamera();
			ApplyCamera(fallbackCamera_);
		}
	}
}

/// <summary>
/// シーン内オブジェクトの階層ウィンドウを描画します。
/// </summary>
void BaseScene::DrawEditorHierarchy() {
#ifdef USE_IMGUI
	ImGui::Begin("コンポーネント管理###Component Manager");

	sceneEditorSkyBox_.DrawControls();
	ImGui::Separator();
	DrawEditorCameraSelector();
	ImGui::Separator();

	const char* createLabels[] = {"空のオブジェクト", "球", "ふた付き円柱", "ふたなし円柱", "スプライト", "テキスト", "モデル", "アニメーションモデル", "カメラ", "点光源", "パーティクルエミッター", "プレイヤー", "敵の出現地点", "敵"};
	int32_t createTypeIndex = static_cast<int32_t>(createType_);
	if (ImGui::Combo("種類", &createTypeIndex, createLabels, _countof(createLabels))) {
		createType_ = static_cast<EditorCreateType>(createTypeIndex);
	}

	std::string selectedModelFilePath;
	std::string selectedParticlePresetName;
	std::string selectedEnemyTypeName = "Default";
	std::string selectedPlayerTypeName = "Default";
	if (createType_ == EditorCreateType::kSprite) {
		const std::vector<std::string> textures = CollectResourceTexturePaths();
		if (textures.empty()) {
			ImGui::Text("テクスチャがありません。");
		} else {
			if (selectedTextureIndex_ >= static_cast<int32_t>(textures.size())) {
				selectedTextureIndex_ = 0;
			}
			std::vector<const char*> textureLabels = MakeLabelPointers(textures);
			ImGui::Combo("テクスチャ", &selectedTextureIndex_, textureLabels.data(), static_cast<int32_t>(textureLabels.size()));
		}
	}
	if (createType_ == EditorCreateType::kLoadedModel) {
		const std::vector<std::string> loadedModels = CollectLoadedModelNames(false);
		if (loadedModels.empty()) {
			ImGui::Text("読み込み済みモデルがありません。");
		} else {
			if (selectedLoadedModelIndex_ >= static_cast<int32_t>(loadedModels.size())) {
				selectedLoadedModelIndex_ = 0;
			}

			std::vector<const char*> loadedModelLabels = MakeLabelPointers(loadedModels);
			ImGui::Combo("モデル", &selectedLoadedModelIndex_, loadedModelLabels.data(), static_cast<int32_t>(loadedModelLabels.size()));
			selectedModelFilePath = loadedModels[selectedLoadedModelIndex_];
		}
	}
	if (createType_ == EditorCreateType::kAnimatedModel) {
		const std::vector<std::string> loadedModels = CollectLoadedModelNames(true);
		if (loadedModels.empty()) {
			ImGui::Text("読み込み済みのアニメーションモデルがありません。");
		} else {
			if (selectedAnimatedModelIndex_ >= static_cast<int32_t>(loadedModels.size())) {
				selectedAnimatedModelIndex_ = 0;
			}

			std::vector<const char*> loadedModelLabels = MakeLabelPointers(loadedModels);
			ImGui::Combo("アニメーションモデル", &selectedAnimatedModelIndex_, loadedModelLabels.data(), static_cast<int32_t>(loadedModelLabels.size()));
			selectedModelFilePath = loadedModels[selectedAnimatedModelIndex_];
		}
	}
	if (createType_ == EditorCreateType::kParticleEmitter) {
		const std::vector<std::string> particlePresets = particlePresetRepository::LoadNames();
		if (particlePresets.empty()) {
			ImGui::Text("パーティクルプリセットがありません。");
		} else {
			if (selectedParticlePresetIndex_ >= static_cast<int32_t>(particlePresets.size())) {
				selectedParticlePresetIndex_ = 0;
			}

			std::vector<const char*> presetLabels;
			presetLabels.reserve(particlePresets.size());
			for (const std::string& presetName : particlePresets) {
				presetLabels.push_back(presetName.c_str());
			}
			ImGui::Combo("パーティクルプリセット", &selectedParticlePresetIndex_, presetLabels.data(), static_cast<int32_t>(presetLabels.size()));
			selectedParticlePresetName = particlePresets[selectedParticlePresetIndex_];
		}
	}
	if (createType_ == EditorCreateType::kPlayer) {
		const std::vector<std::string> playerTypes = LoadPlayerTypeNames();
		if (playerTypes.empty()) {
			ImGui::Text("プレイヤータイプがありません。");
		} else {
			if (selectedPlayerTypeIndex_ >= static_cast<int32_t>(playerTypes.size())) {
				selectedPlayerTypeIndex_ = 0;
			}
			std::vector<const char*> playerTypeLabels = MakeLabelPointers(playerTypes);
			ImGui::Combo("プレイヤータイプを作成", &selectedPlayerTypeIndex_, playerTypeLabels.data(), static_cast<int32_t>(playerTypeLabels.size()));
			selectedPlayerTypeName = playerTypes[selectedPlayerTypeIndex_];
			const PlayerStats previewStats = LoadPlayerStats(selectedPlayerTypeName);
			ImGui::Text("モデル：%s", previewStats.modelFilePath.empty() ? "なし" : previewStats.modelFilePath.c_str());
			ImGui::Text("HP：%.1f  攻撃力：%.1f  移動速度：%.3f",
			    previewStats.baseHealth * (previewStats.health / 100.0f),
			    previewStats.attack,
			    previewStats.baseSpeed * (previewStats.speed / 100.0f));
		}
	}
	if (createType_ == EditorCreateType::kEnemy) {
		const std::vector<std::string> enemyTypes = LoadEnemyTypeNames();
		if (enemyTypes.empty()) {
			ImGui::Text("敵の種類がありません。");
		} else {
			if (selectedEnemyTypeIndex_ >= static_cast<int32_t>(enemyTypes.size())) {
				selectedEnemyTypeIndex_ = 0;
			}
			std::vector<const char*> enemyTypeLabels = MakeLabelPointers(enemyTypes);
			ImGui::Combo("敵の種類", &selectedEnemyTypeIndex_, enemyTypeLabels.data(), static_cast<int32_t>(enemyTypeLabels.size()));
			selectedEnemyTypeName = enemyTypes[selectedEnemyTypeIndex_];
		}
	}

	const char* createButtonLabel = createType_ == EditorCreateType::kPlayer ? "プレイヤーを作成" : "作成";
	if (ImGui::Button(createButtonLabel)) {
		std::string createArgument = selectedModelFilePath;
		if (createType_ == EditorCreateType::kParticleEmitter) {
			createArgument = selectedParticlePresetName;
		} else if (createType_ == EditorCreateType::kPlayer) {
			createArgument = selectedPlayerTypeName;
		} else if (createType_ == EditorCreateType::kEnemy) {
			createArgument = selectedEnemyTypeName;
		}
		CreateEditorObject(createType_, createArgument);
	}
	ImGui::SameLine();
	const bool canDelete = sceneEditorState_.HasValidSelection(sceneObjects_.size());
	if (!canDelete) {
		ImGui::BeginDisabled();
	}
	if (ImGui::Button("削除")) {
		DeleteSelectedEditorObject();
	}
	if (!canDelete) {
		ImGui::EndDisabled();
	}

	if (ImGui::Button("配置を保存")) {
		SaveEditorObjects();
	}
	ImGui::SameLine();
	if (ImGui::Button("配置を読み込み")) {
		LoadEditorObjects();
	}

	ImGui::Separator();
	std::function<void(const std::string&, int32_t)> drawChildren = [&](const std::string& parentName, int32_t depth) {
		for (int32_t index = 0; index < static_cast<int32_t>(sceneObjects_.size()); ++index) {
			if (sceneObjects_[index]->GetParentName() != parentName) {
				continue;
			}

			const bool isSelected = sceneEditorState_.GetSelectedObjectIndex() == index;
			std::string label(depth * 2, ' ');
			label += sceneObjects_[index]->GetName();
			if (sceneEditorState_.HasActiveCamera() && sceneObjects_[index]->GetName() == sceneEditorState_.GetActiveCameraName()) {
				label += " [Active Camera]";
			}
			if (ImGui::Selectable(label.c_str(), isSelected)) {
				sceneEditorState_.SelectObject(index);
				selectedInspectorComponentIndex_ = 0;
			}
			drawChildren(sceneObjects_[index]->GetName(), depth + 1);
		}
	};
	drawChildren("", 0);

	ImGui::End();
#endif
}

#ifdef USE_IMGUI
namespace {
struct StageThumbnailVertex {
	float x;
	float y;
	float depth;
};

struct StageThumbnailTriangle {
	ImVec2 points[3];
	float depth;
	ImU32 color;
};

StageThumbnailVertex ProjectStageThumbnailVertex(const Vector4& position) {
	constexpr float kYaw = -0.72f;
	constexpr float kPitch = 0.48f;
	const float yawX = std::cos(kYaw) * position.x - std::sin(kYaw) * position.z;
	const float yawZ = std::sin(kYaw) * position.x + std::cos(kYaw) * position.z;
	const float pitchY = std::cos(kPitch) * position.y - std::sin(kPitch) * yawZ;
	const float pitchZ = std::sin(kPitch) * position.y + std::cos(kPitch) * yawZ;
	return {yawX, -pitchY, pitchZ};
}

/// <summary>モデルの実頂点からドラッグ元用の軽量な形状サムネイルを描きます。</summary>
void DrawStageModelThumbnail(Model* model, const ImVec2& topLeft, const ImVec2& size) {
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImVec2 bottomRight(topLeft.x + size.x, topLeft.y + size.y);
	drawList->AddRectFilled(topLeft, bottomRight, IM_COL32(24, 28, 34, 255), 5.0f);
	drawList->AddRect(topLeft, bottomRight, IM_COL32(74, 83, 96, 255), 5.0f);
	if (!model || model->GetModelData().vertices.empty()) {
		drawList->AddText(ImVec2(topLeft.x + 7.0f, topLeft.y + size.y * 0.5f - 7.0f),
			IM_COL32(210, 110, 110, 255), "Preview unavailable");
		return;
	}

	const ModelData& data = model->GetModelData();
	std::vector<StageThumbnailVertex> projected;
	projected.reserve(data.vertices.size());
	float minX = (std::numeric_limits<float>::max)();
	float minY = (std::numeric_limits<float>::max)();
	float maxX = (std::numeric_limits<float>::lowest)();
	float maxY = (std::numeric_limits<float>::lowest)();
	for (const VertexData& vertex : data.vertices) {
		const StageThumbnailVertex point = ProjectStageThumbnailVertex(vertex.position);
		projected.push_back(point);
		minX = (std::min)(minX, point.x);
		minY = (std::min)(minY, point.y);
		maxX = (std::max)(maxX, point.x);
		maxY = (std::max)(maxY, point.y);
	}
	const float extentX = (std::max)(maxX - minX, 0.0001f);
	const float extentY = (std::max)(maxY - minY, 0.0001f);
	const float padding = 7.0f;
	const float scale = (std::min)((size.x - padding * 2.0f) / extentX, (size.y - padding * 2.0f) / extentY);
	const float offsetX = topLeft.x + (size.x - extentX * scale) * 0.5f - minX * scale;
	const float offsetY = topLeft.y + (size.y - extentY * scale) * 0.5f - minY * scale;

	const size_t triangleCount = !data.indices.empty() ? data.indices.size() / 3 : data.vertices.size() / 3;
	const size_t triangleStep = (std::max)(size_t{1}, triangleCount / size_t{1800});
	std::vector<StageThumbnailTriangle> triangles;
	triangles.reserve((std::min)(triangleCount, size_t{1800}));
	for (size_t triangleIndex = 0; triangleIndex < triangleCount; triangleIndex += triangleStep) {
		uint32_t vertexIndices[3]{};
		for (int32_t corner = 0; corner < 3; ++corner) {
			vertexIndices[corner] = !data.indices.empty()
				? data.indices[triangleIndex * 3 + corner]
				: static_cast<uint32_t>(triangleIndex * 3 + corner);
		}
		if (vertexIndices[0] >= projected.size() || vertexIndices[1] >= projected.size() ||
			vertexIndices[2] >= projected.size()) {
			continue;
		}
		StageThumbnailTriangle triangle{};
		float normalY = 0.0f;
		float normalZ = 0.0f;
		for (int32_t corner = 0; corner < 3; ++corner) {
			const StageThumbnailVertex& point = projected[vertexIndices[corner]];
			triangle.points[corner] = {offsetX + point.x * scale, offsetY + point.y * scale};
			triangle.depth += point.depth / 3.0f;
			normalY += data.vertices[vertexIndices[corner]].normal.y / 3.0f;
			normalZ += data.vertices[vertexIndices[corner]].normal.z / 3.0f;
		}
		const float shade = std::clamp(0.50f + normalY * 0.32f - normalZ * 0.14f, 0.22f, 1.0f);
		triangle.color = IM_COL32(
			static_cast<int32_t>(86.0f * shade), static_cast<int32_t>(174.0f * shade),
			static_cast<int32_t>(126.0f * shade), 255);
		triangles.push_back(triangle);
	}
	std::sort(triangles.begin(), triangles.end(), [](const StageThumbnailTriangle& left, const StageThumbnailTriangle& right) {
		return left.depth > right.depth;
	});
	for (const StageThumbnailTriangle& triangle : triangles) {
		drawList->AddTriangleFilled(triangle.points[0], triangle.points[1], triangle.points[2], triangle.color);
	}
	for (const StageThumbnailTriangle& triangle : triangles) {
		drawList->AddTriangle(triangle.points[0], triangle.points[1], triangle.points[2], IM_COL32(20, 35, 29, 72), 0.55f);
	}
}
}
#endif

void BaseScene::DrawEditorProjectAssets() {
#ifdef USE_IMGUI
	if (!ImGui::Begin("プロジェクト###Project")) {
		ImGui::End();
		return;
	}

	ImGui::TextWrapped("Resources/3d/Stage のモデルだけをゲーム画面へ配置できます。");
	ImGui::TextDisabled("一覧の形状を確認し、ドラッグ中はゲーム画面でも半透明表示します。");
	ImGui::Separator();

	const std::vector<StageModelAsset> stageAssets = CollectStageModelAssets();
	if (stageAssets.empty()) {
		ImGui::Text("Stageモデルがありません。");
	}
	for (const StageModelAsset& asset : stageAssets) {
		ImGui::PushID(asset.resourcePath.c_str());
		Model* model = LoadStageModelAsset(asset) ? ModelManager::GetInstance()->FindModel(asset.resourcePath) : nullptr;
		const std::string parentName = stringUtility::PathToUtf8(
			stringUtility::Utf8ToPath(asset.resourcePath).parent_path().filename());
		ImGui::BeginGroup();
		const ImVec2 thumbnailTopLeft = ImGui::GetCursorScreenPos();
		const ImVec2 thumbnailSize(112.0f, 92.0f);
		ImGui::InvisibleButton("##StageModelThumbnail", thumbnailSize);
		DrawStageModelThumbnail(model, thumbnailTopLeft, thumbnailSize);
		if (model && ImGui::BeginDragDropSource()) {
			ImGui::SetDragDropPayload("CG2_STAGE_MODEL", asset.resourcePath.c_str(), asset.resourcePath.size() + 1);
			const ImVec2 dragPreviewTopLeft = ImGui::GetCursorScreenPos();
			DrawStageModelThumbnail(model, dragPreviewTopLeft, ImVec2(150.0f, 120.0f));
			ImGui::Dummy(ImVec2(150.0f, 120.0f));
			ImGui::Text("%s", asset.modelName.c_str());
			ImGui::EndDragDropSource();
		}
		if (ImGui::IsItemHovered()) {
			ImGui::BeginTooltip();
			const ImVec2 tooltipTopLeft = ImGui::GetCursorScreenPos();
			DrawStageModelThumbnail(model, tooltipTopLeft, ImVec2(220.0f, 176.0f));
			ImGui::Dummy(ImVec2(220.0f, 176.0f));
			ImGui::Text("%s", asset.modelName.c_str());
			ImGui::TextDisabled("%s", asset.resourcePath.c_str());
			ImGui::EndTooltip();
		}
		ImGui::TextWrapped("%s", asset.modelName.c_str());
		ImGui::TextDisabled("%s", parentName.c_str());
		ImGui::EndGroup();
		const float contentRight = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
		if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + thumbnailSize.x < contentRight) {
			ImGui::SameLine();
		}
		ImGui::PopID();
	}

	ImGui::End();
#endif
}

namespace {
bool CalculateStagePlacementPosition(float normalizedX, float normalizedY, Vector3& outPosition) {
	Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera();
	if (!camera) {
		return false;
	}
	const float ndcX = normalizedX * 2.0f - 1.0f;
	const float ndcY = 1.0f - normalizedY * 2.0f;
	const Matrix4x4 inverseViewProjection = Inverse(camera->GetViewProjectionMatrix());
	const Vector3 nearPoint = baseSceneEditorGeometry::TransformCoord({ndcX, ndcY, 0.0f}, inverseViewProjection);
	const Vector3 farPoint = baseSceneEditorGeometry::TransformCoord({ndcX, ndcY, 1.0f}, inverseViewProjection);
	const Vector3 rayDirection = Normalize(farPoint - nearPoint);
	if (std::fabs(rayDirection.y) < 0.0001f) {
		return false;
	}
	const float distance = -nearPoint.y / rayDirection.y;
	if (!std::isfinite(distance) || distance < 0.0f || distance > Length(farPoint - nearPoint)) {
		return false;
	}
	outPosition = nearPoint + distance * rayDirection;
	outPosition.y = 0.0f;
	return true;
}
}

void BaseScene::UpdateStageAssetDragPreview() {
#ifdef USE_IMGUI
	auto* editor = ImGuiManager::GetInstance();
	const ImGuiPayload* payload = ImGui::GetDragDropPayload();
	if (!editor->IsGameViewAssetTargetHovered() || !ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
		!payload || !payload->IsDataType("CG2_STAGE_MODEL") || !payload->Data || payload->DataSize <= 0) {
		return;
	}

	std::string resourcePath(static_cast<const char*>(payload->Data), static_cast<size_t>(payload->DataSize));
	if (!resourcePath.empty() && resourcePath.back() == '\0') {
		resourcePath.pop_back();
	}
	const ImVec2 viewPosition = editor->GetGameViewContentPosition();
	const ImVec2 viewSize = editor->GetGameViewContentSize();
	const ImVec2 mouse = ImGui::GetMousePos();
	Vector3 position{};
	if (!CalculateStagePlacementPosition(
		(mouse.x - viewPosition.x) / viewSize.x, (mouse.y - viewPosition.y) / viewSize.y, position)) {
		return;
	}

	Model* model = ModelManager::GetInstance()->FindModel(resourcePath);
	if (!model || !model->GetVertexCount()) {
		return;
	}
	if (!stageAssetPreview_) {
		stageAssetPreview_ = std::make_unique<Entity>();
		Object3dComponent* object3d = stageAssetPreview_->AddComponent<Object3dComponent>();
		object3d->SetColor({0.65f, 1.0f, 0.72f, 0.48f});
		object3d->SetShadowEnabled(false);
	}
	auto* object3d = stageAssetPreview_->GetComponent<Object3dComponent>();
	if (stageAssetPreviewPath_ != resourcePath) {
		object3d->SetModel(model);
		stageAssetPreviewPath_ = resourcePath;
	}
	stageAssetPreview_->GetTransform().translate = position;
	object3d->SetCamera(Object3dCommon::GetInstance()->GetDefaultCamera());
	object3d->SyncRenderState();
	stageAssetPreviewVisible_ = true;
#endif
}

void BaseScene::HandleGameViewAssetDrop() {
#ifdef USE_IMGUI
	ImGuiManager::DroppedAssetPayload payload;
	Vector3 position{};
	if (!ImGuiManager::GetInstance()->ConsumeDroppedAsset(payload) ||
		payload.type != ImGuiManager::DroppedAssetPayload::Type::kStageModel ||
		!CalculateStagePlacementPosition(payload.normalizedX, payload.normalizedY, position)) {
		return;
	}
	const auto assets = CollectStageModelAssets();
	const auto* asset = FindStageModelAsset(assets, payload.path);
	if (asset && LoadStageModelAsset(*asset)) {
		if (auto* object = CreateEditorObject(EditorCreateType::kLoadedModel, asset->resourcePath)) {
			object->GetTransform().translate = position;
			object->GetComponent<Object3dComponent>()->SyncRenderState();
			selectedInspectorComponentIndex_ = 0;
		}
	}
#endif
}

/// <summary>
/// 使用するカメラを選択するUIを描画します。
/// </summary>
void BaseScene::DrawEditorCameraSelector() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("メインカメラ###Main Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}

	std::vector<std::string> cameraNames;
	cameraNames.push_back("Fallback Camera");
	int32_t currentCameraIndex = 0;
	for (const auto& object : sceneObjects_) {
		CameraComponent* cameraComponent = object ? object->GetComponent<CameraComponent>() : nullptr;
		if (!cameraComponent || !cameraComponent->IsEnabled()) {
			continue;
		}
		cameraNames.push_back(object->GetName());
		if (sceneEditorState_.HasActiveCamera() && object->GetName() == sceneEditorState_.GetActiveCameraName()) {
			currentCameraIndex = static_cast<int32_t>(cameraNames.size()) - 1;
		}
	}

	std::vector<const char*> cameraLabels = MakeLabelPointers(cameraNames);
	if (ImGui::Combo("使用中のカメラ", &currentCameraIndex, cameraLabels.data(), static_cast<int32_t>(cameraLabels.size()))) {
		if (currentCameraIndex == 0) {
			sceneEditorState_.ClearActiveCamera();
			ApplyCamera(fallbackCamera_);
		} else {
			Entity* cameraObject = FindObjectByName(cameraNames[currentCameraIndex]);
			SetActiveCameraObject(cameraObject);
			sceneEditorState_.ClearSelection();
			for (int32_t index = 0; index < static_cast<int32_t>(sceneObjects_.size()); ++index) {
				if (sceneObjects_[index].get() == cameraObject) {
					sceneEditorState_.SelectObject(index);
					selectedInspectorComponentIndex_ = 0;
					break;
				}
			}
		}
	}

	if (!sceneEditorState_.HasActiveCamera()) {
		ImGui::Text("現在：予備カメラ");
	} else {
		ImGui::Text("現在：%s", sceneEditorState_.GetActiveCameraName().c_str());
	}
#endif
}

void BaseScene::DrawEditorInspector() {
#ifdef USE_IMGUI
	ImGui::Begin("コンポーネント詳細###Component Inspector");

	if (!sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		ImGui::Text("オブジェクトが選択されていません。");
		ImGui::End();
		return;
	}

	Entity* selectedObject = sceneObjects_[sceneEditorState_.GetSelectedObjectIndex()].get();
	ImGui::Text("%s", selectedObject->GetName().c_str());
	ImGui::Separator();

	EulerTransform& transform = selectedObject->GetTransform();
	ImGui::DragFloat3("Position", &transform.translate.x, 0.1f);
	ImGui::SliderAngle("X回転", &transform.rotate.x);
	ImGui::SliderAngle("Y回転", &transform.rotate.y);
	ImGui::SliderAngle("Z回転", &transform.rotate.z);
	ImGui::DragFloat3("Scale", &transform.scale.x, 0.1f, 0.01f, 1000.0f);
	ImGui::Checkbox("ギズモを有効化", &isGizmoEnabled_);
	const char* gizmoOperationLabels[] = {"移動", "回転", "大きさ"};
	ImGui::Combo("ギズモの操作", &gizmoOperationIndex_, gizmoOperationLabels, _countof(gizmoOperationLabels));

	std::vector<std::string> parentLabels;
	parentLabels.push_back("なし");
	int32_t currentParentIndex = 0;
	for (const auto& object : sceneObjects_) {
		if (!CanSetObjectParent(selectedObject, object->GetName())) {
			continue;
		}
		parentLabels.push_back(object->GetName());
		if (selectedObject->GetParentName() == object->GetName()) {
			currentParentIndex = static_cast<int32_t>(parentLabels.size()) - 1;
		}
	}
	std::vector<const char*> parentLabelPtrs = MakeLabelPointers(parentLabels);
	if (ImGui::Combo("親オブジェクト", &currentParentIndex, parentLabelPtrs.data(), static_cast<int32_t>(parentLabelPtrs.size()))) {
		// 自己参照と子孫への接続を検証するHierarchy API以外から親を書き換えない。
		TrySetObjectParent(selectedObject, currentParentIndex == 0 ? "" : parentLabels[currentParentIndex]);
	}

	std::vector<std::string> componentLabels;
	std::vector<std::pair<const EditorComponentRegistration*, EntityComponent*>> registeredComponents;
	componentLabels.push_back("トランスフォーム");
	for (const EditorComponentRegistration& registration : GetEditorComponentRegistrations()) {
		if (EntityComponent* component = registration.find(selectedObject)) {
			componentLabels.push_back(registration.metadata->displayName);
			registeredComponents.push_back({&registration, component});
		}
	}
	if (selectedInspectorComponentIndex_ >= static_cast<int32_t>(componentLabels.size())) {
		selectedInspectorComponentIndex_ = 0;
	}
	std::vector<const char*> componentLabelPtrs = MakeLabelPointers(componentLabels);
	ImGui::Combo("コンポーネントを編集", &selectedInspectorComponentIndex_, componentLabelPtrs.data(), static_cast<int32_t>(componentLabelPtrs.size()));

	const std::string selectedComponentId = selectedInspectorComponentIndex_ == 0
		? "" : registeredComponents[selectedInspectorComponentIndex_ - 1].first->metadata->id;

	auto drawComponentEnabledCheckbox = [](const char* label, EntityComponent* component) {
		if (!component) {
			return;
		}
		bool isComponentEnabled = component->IsEnabled();
		if (ImGui::Checkbox(label, &isComponentEnabled)) {
			component->SetEnabled(isComponentEnabled);
		}
	};
	ImGui::Separator();
	ImGui::Text("コンポーネントを有効化");
	for (const auto& [registration, component] : registeredComponents) {
		// 表示名はComponentTypeMetadataを正本とし、Inspector固有の重複ラベルを持たない。
		const std::string label = std::string(registration->metadata->displayName) + "を有効化";
		drawComponentEnabledCheckbox(label.c_str(), component);
	}
	ImGui::Separator();
	ImGui::Text("オブジェクトの重力");
	GravityComponent* gravity = selectedObject->GetComponent<GravityComponent>();
	bool useGravity = gravity != nullptr;
	if (ImGui::Checkbox("重力を使う", &useGravity)) {
		if (useGravity) {
			gravity = selectedObject->AddComponent<GravityComponent>();
		} else {
			selectedObject->RemoveComponent<GravityComponent>();
			gravity = nullptr;
		}
	}
	if (gravity) {
		float gravityStrength = gravity->GetStrength();
		if (ImGui::DragFloat("重力の強さ", &gravityStrength, 0.1f, 0.0f, 200.0f)) {
			gravity->SetStrength(gravityStrength);
		}
		if (ImGui::Button("落下速度をリセット")) {
			gravity->ResetVelocity();
		}
	}

	if (componentLabels.size() == 1) {
		ImGui::Text("追加コンポーネントがありません。");
	}
	DrawSelectedComponentInspector(selectedObject, selectedComponentId);
	DrawPointLightInspector(selectedObject);
	DrawGlowBillboardInspector(selectedObject);
	DrawEnemySpawnPointInspector(selectedObject);
	DrawOBBColliderInspector(selectedObject);

	ImGui::End();
#endif
}

void BaseScene::DrawSelectedComponentInspector(Entity* selectedObject, const std::string& selectedComponentId) {
#ifdef USE_IMGUI
	if (Object3dComponent* object3dComponent = selectedObject->GetComponent<Object3dComponent>()) {
		if (selectedComponentId == componentTypes::kObject3d.id || object3dComponent->HasModel() || object3dComponent->HasSkeleton()) {
			ImGui::Separator();
			const bool object3dHeaderOpen = ImGui::CollapsingHeader("3Dオブジェクト・モデル設定###Object3d / Model Settings", ImGuiTreeNodeFlags_DefaultOpen);
			if (object3dHeaderOpen) {
				Vector4 materialColor = object3dComponent->GetColor();
				if (ImGui::ColorEdit4("Material Color", &materialColor.x)) {
					object3dComponent->SetColor(materialColor);
				}
				Vector3 emissionColor = object3dComponent->GetEmissionColor();
				float emissionIntensity = object3dComponent->GetEmissionIntensity();
				bool emissionChanged = ImGui::ColorEdit3("Emission Color", &emissionColor.x);
				emissionChanged |= ImGui::DragFloat("発光強度", &emissionIntensity, 0.05f, 0.0f, 100.0f);
				if (emissionChanged) {
					object3dComponent->SetEmission(emissionColor, emissionIntensity);
				}
				bool receiveLighting = object3dComponent->GetLightingEnabled();
				if (ImGui::Checkbox("照明の影響を受ける", &receiveLighting)) {
					object3dComponent->SetLightingEnabled(receiveLighting);
				}
				bool castShadow = object3dComponent->GetShadowEnabled();
				if (ImGui::Checkbox("影を落とす", &castShadow)) {
					object3dComponent->SetShadowEnabled(castShadow);
				}
				if (object3dComponent->HasSkeleton()) {
					ImGui::Text("スケルトン：あり");
					bool isDrawSkeleton = object3dComponent->GetDrawSkeleton();
					if (ImGui::Checkbox("ボーンのデバッグ表示", &isDrawSkeleton)) {
						object3dComponent->SetDrawSkeleton(isDrawSkeleton);
					}
				} else {
					ImGui::Text("スケルトン：なし");
				}
				if (object3dComponent->HasAnimation()) {
					// モデル内の全クリップを列挙し、オブジェクト単位で再生クリップを切り替える。
					const std::vector<std::string>& animationNames = object3dComponent->GetAnimationNames();
					if (!animationNames.empty()) {
						int32_t currentAnimationIndex = 0;
						for (int32_t animationIndex = 0; animationIndex < static_cast<int32_t>(animationNames.size()); ++animationIndex) {
							if (animationNames[animationIndex] == object3dComponent->GetAnimationName()) {
								currentAnimationIndex = animationIndex;
								break;
							}
						}
						std::vector<const char*> animationLabels = MakeLabelPointers(animationNames);
						if (ImGui::Combo("アニメーションクリップ", &currentAnimationIndex, animationLabels.data(), static_cast<int32_t>(animationLabels.size()))) {
							object3dComponent->SetAnimation(animationNames[currentAnimationIndex], true);
						}
						ImGui::Text("クリップ数：%d", static_cast<int32_t>(animationNames.size()));
					}
					bool isAnimationPlaying = object3dComponent->GetAnimationPlaying();
					if (ImGui::Checkbox("アニメーションを再生", &isAnimationPlaying)) {
						object3dComponent->SetAnimationPlaying(isAnimationPlaying);
					}
					ImGui::SameLine();
					if (ImGui::Button("アニメーションを最初から再生")) {
						object3dComponent->RestartAnimation();
					}
					ImGui::SameLine();
					if (ImGui::Button("初期姿勢")) {
						object3dComponent->SetAnimationPlaying(false);
						object3dComponent->ResetAnimationPoseToInitial();
					}
					ImGui::Text(
					    "アニメーション時間：%.2f / %.2f",
					    object3dComponent->GetAnimationTime(),
					    object3dComponent->GetAnimationDuration()
					);
				}

				const std::vector<std::string> textures = CollectResourceTexturePaths();
				if (!textures.empty()) {
					int32_t textureIndex = 0;
					const std::string currentTexture = object3dComponent->GetModelTextureFilePath();
					for (int32_t index = 0; index < static_cast<int32_t>(textures.size()); index++) {
						if (textures[index] == currentTexture) {
							textureIndex = index;
							break;
						}
					}
					std::vector<const char*> textureLabels = MakeLabelPointers(textures);
					if (ImGui::Combo("モデルのテクスチャ", &textureIndex, textureLabels.data(), static_cast<int32_t>(textureLabels.size()))) {
						object3dComponent->SetModelTexture(textures[textureIndex]);
					}
					if (currentTexture.empty()) {
						ImGui::Text("現在のモデルテクスチャ：なし");
					} else {
						ImGui::Text("現在のモデルテクスチャ：%s", currentTexture.c_str());
					}
				} else {
					ImGui::Text("選択できるテクスチャがありません。");
				}

				if (selectedComponentId == componentTypes::kObject3d.id) {
					bool isPointLight = object3dComponent->GetIsPointLightSet();
					if (ImGui::Checkbox("点光源を使う", &isPointLight)) {
						object3dComponent->IsPointLightSet(isPointLight);
					}
					Vector4 pointColor = object3dComponent->GetPointLightColor();
					Vector3 pointPosition = object3dComponent->GetPointLightPosition();
					float pointIntensity = object3dComponent->GetPointLightIntensity();
					float pointRadius = object3dComponent->GetPointLightRadius();
					float pointDecay = object3dComponent->GetPointLightDecay();
					bool pointChanged = false;
					pointChanged |= ImGui::ColorEdit4("Point Color", &pointColor.x);
					pointChanged |= ImGui::DragFloat3("Point Position", &pointPosition.x, 0.05f);
					pointChanged |= ImGui::DragFloat("点光源の強度", &pointIntensity, 0.05f, 0.0f, 100.0f);
					pointChanged |= ImGui::DragFloat("点光源の半径", &pointRadius, 0.05f, 0.0f, 1000.0f);
					pointChanged |= ImGui::DragFloat("点光源の減衰", &pointDecay, 0.01f, 0.0f, 10.0f);
					if (pointChanged) {
						object3dComponent->SetPointLight(pointColor, pointPosition, pointIntensity, pointRadius, pointDecay);
					}
				}
			}
			// ボーンポーズ編集はモデル設定に埋め込まず、右側インスペクターの独立セクションとして表示する。
			// これによりモデル設定を閉じても、選択中モデルのポーズ操作へすぐアクセスできる。
			if (object3dComponent->HasSkeleton()) {
				ImGui::Separator();
				if (ImGui::CollapsingHeader("ボーン姿勢編集###Bone Pose Editor", ImGuiTreeNodeFlags_DefaultOpen)) {
					const std::vector<std::string> jointNames = object3dComponent->GetJointNames();
					static int32_t sSelectedJointIndex = 0;
					if (sSelectedJointIndex >= static_cast<int32_t>(jointNames.size())) {
						sSelectedJointIndex = 0;
					}
					if (!jointNames.empty()) {
						std::vector<const char*> jointLabels = MakeLabelPointers(jointNames);
						ImGui::Combo("ボーン", &sSelectedJointIndex, jointLabels.data(), static_cast<int32_t>(jointLabels.size()));
						const std::string& selectedJointName = jointNames[sSelectedJointIndex];
						Vector3 jointRotation = object3dComponent->GetJointRotationOffsetEuler(selectedJointName);
						bool rotationChanged = false;
						rotationChanged |= ImGui::SliderAngle("ボーンのX回転", &jointRotation.x, -180.0f, 180.0f);
						rotationChanged |= ImGui::SliderAngle("ボーンのY回転", &jointRotation.y, -180.0f, 180.0f);
						rotationChanged |= ImGui::SliderAngle("ボーンのZ回転", &jointRotation.z, -180.0f, 180.0f);
						if (rotationChanged) {
							object3dComponent->SetJointRotationOffsetEuler(selectedJointName, jointRotation);
						}
						if (ImGui::Button("ボーン姿勢の上書きを解除")) {
							object3dComponent->ClearJointRotationOffsets();
						}
					} else {
						ImGui::TextDisabled("ジョイントがありません。");
					}
				}
			}
		}
	}
	if (SpriteComponent* spriteComponent = selectedObject->GetComponent<SpriteComponent>(); spriteComponent && selectedComponentId == componentTypes::kSprite.id) {
		ImGui::Separator();
		ImGui::Text("スプライト");
		const std::vector<std::string> textures = CollectResourceTexturePaths();
		if (!textures.empty()) {
			int32_t textureIndex = 0;
			for (int32_t index = 0; index < static_cast<int32_t>(textures.size()); index++) {
				if (textures[index] == spriteComponent->GetTextureFilePath()) {
					textureIndex = index;
					break;
				}
			}
			std::vector<const char*> textureLabels = MakeLabelPointers(textures);
			if (ImGui::Combo("テクスチャ", &textureIndex, textureLabels.data(), static_cast<int32_t>(textureLabels.size()))) {
				spriteComponent->SetTexture(textures[textureIndex]);
			}
		}
		Vector4 color = spriteComponent->GetColor();
		if (ImGui::ColorEdit4("Color", &color.x)) {
			spriteComponent->SetColor(color);
		}
		Vector2 size = spriteComponent->GetSize();
		if (ImGui::DragFloat2("Size", &size.x, 1.0f, 1.0f, 4096.0f)) {
			spriteComponent->SetSize(size);
		}
	}
	if (TextComponent* textComponent = selectedObject->GetComponent<TextComponent>()) {
		ImGui::Separator();
		if (ImGui::CollapsingHeader("テキスト###TextComponent", ImGuiTreeNodeFlags_DefaultOpen)) {
			const std::string currentText = textComponent->GetText();
			const size_t copyLength = (std::min)(currentText.size(), textEditBuffer_.size() - 1);
			std::memcpy(textEditBuffer_.data(), currentText.data(), copyLength);
			textEditBuffer_[copyLength] = '\0';
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::InputTextMultiline("テキスト", textEditBuffer_.data(), textEditBuffer_.size(), ImVec2(0.0f, 80.0f))) {
				textComponent->SetText(textEditBuffer_.data());
			}

			std::vector<std::string> fontNames = ImGuiManager::GetInstance()->GetAvailableFontNames();
			if (fontNames.empty()) {
				fontNames.push_back("Default");
			}
			int32_t fontIndex = 0;
			for (int32_t index = 0; index < static_cast<int32_t>(fontNames.size()); ++index) {
				if (fontNames[index] == textComponent->GetFontName()) {
					fontIndex = index;
					break;
				}
			}
			std::vector<const char*> fontLabels = MakeLabelPointers(fontNames);
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::Combo("フォント", &fontIndex, fontLabels.data(), static_cast<int32_t>(fontLabels.size()))) {
				textComponent->SetFontName(fontNames[fontIndex]);
			}

			float fontSize = textComponent->GetFontSize();
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::DragFloat("フォントサイズ", &fontSize, 1.0f, 1.0f, 256.0f)) {
				textComponent->SetFontSize(fontSize);
			}

			const char* anchorLabels[] = {
			    "左上",
			    "上中央",
			    "右上",
			    "左中央",
			    "中央",
			    "右中央",
			    "左下",
			    "下中央",
			    "右下"
			};
			int32_t anchorIndex = static_cast<int32_t>(textComponent->GetAnchor());
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::Combo("基準位置", &anchorIndex, anchorLabels, _countof(anchorLabels))) {
				textComponent->SetAnchor(static_cast<TextComponent::Anchor>(anchorIndex));
			}

			Vector4 color = textComponent->GetColor();
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::ColorEdit4("Color", &color.x)) {
				textComponent->SetColor(color);
			}
		}
	}
	if (selectedObject->GetComponent<CameraComponent>() && selectedComponentId == componentTypes::kCamera.id) {
		DrawCameraInspector(selectedObject);
	}
	if (selectedObject->GetComponent<ParticleEmitterComponent>()) {
		DrawParticleEmitterInspector(selectedObject);
	}

#else
	(void)selectedObject;
	(void)selectedComponentId;
#endif
}

} // namespace SVEngine


