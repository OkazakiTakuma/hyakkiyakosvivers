#include <cstdint>
#include "base_scene/BaseScene.h"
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

void BaseScene::DrawParticleEmitterInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	if (!selectedObject) {
		return;
	}

	ParticleEmitterComponent* emitter = selectedObject->GetComponent<ParticleEmitterComponent>();
	if (!emitter) {
		return;
	}

	ImGui::Separator();
	ImGui::Text("パーティクルエミッター");

	const std::vector<std::string> particlePresets = particlePresetRepository::LoadNames();
	if (!particlePresets.empty()) {
		if (selectedParticlePresetIndex_ >= static_cast<int32_t>(particlePresets.size())) {
			selectedParticlePresetIndex_ = 0;
		}

		std::vector<const char*> presetLabels;
		presetLabels.reserve(particlePresets.size());
		for (const std::string& presetName : particlePresets) {
			presetLabels.push_back(presetName.c_str());
		}

		ImGui::Combo("プリセット", &selectedParticlePresetIndex_, presetLabels.data(), static_cast<int32_t>(presetLabels.size()));
		if (ImGui::Button("プリセットを適用")) {
			ParticlePresetData preset;
			// JSONに無い項目は現在値を維持し、旧プリセットも同じ見た目で適用する。
			CaptureParticlePreset(emitter, preset);
			if (particlePresetRepository::Load(particlePresets[selectedParticlePresetIndex_], preset)) {
				ApplyParticlePreset(emitter, preset);
			}
		}
	} else {
		ImGui::Text("パーティクルプリセットがありません。");
	}

	if (particlePresetNameBuffer_[0] == '\0') {
		const std::string currentGroupName = emitter->GetGroupName();
		const size_t copyLength = currentGroupName.size() < particlePresetNameBuffer_.size() - 1 ? currentGroupName.size() : particlePresetNameBuffer_.size() - 1;
		std::memcpy(particlePresetNameBuffer_.data(), currentGroupName.data(), copyLength);
		particlePresetNameBuffer_[copyLength] = '\0';
	}
	ImGui::InputText("プリセット名", particlePresetNameBuffer_.data(), particlePresetNameBuffer_.size());
	if (ImGui::Button("プリセットを保存")) {
		ParticlePresetData preset;
		if (CaptureParticlePreset(emitter, preset)) {
			particlePresetRepository::Save(particlePresetNameBuffer_.data(), preset);
		}
	}

	const std::vector<std::string> textures = CollectResourceTexturePaths();
	if (!textures.empty()) {
		int32_t textureIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(textures.size()); index++) {
			if (textures[index] == emitter->GetTextureFilePath()) {
				textureIndex = index;
				break;
			}
		}
		std::vector<const char*> textureLabels = MakeLabelPointers(textures);
		if (ImGui::Combo("パーティクルテクスチャ", &textureIndex, textureLabels.data(), static_cast<int32_t>(textureLabels.size()))) {
			emitter->SetTexture(textures[textureIndex]);
		}
	}

	bool isActive = emitter->GetIsActive();
	if (ImGui::Checkbox("エミッターを有効化", &isActive)) {
		emitter->SetIsActive(isActive);
	}

	float frequency = emitter->GetFrequency();
	if (ImGui::DragFloat("放出間隔", &frequency, 0.01f, 0.0f, 10.0f)) {
		emitter->SetFrequency(frequency);
	}

	ParticleEmitParam param = emitter->GetParam();
	int32_t count = static_cast<int32_t>(param.count);
	if (ImGui::DragInt("放出数", &count, 1.0f, 0, static_cast<int32_t>(ParticleManager::kMaxParticle))) {
		param.count = static_cast<uint32_t>(count);
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat("寿命（秒）", &param.lifeTime, 0.01f, 0.01f, 30.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Particle Scale", &param.scale.x, 0.05f, 0.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("End Scale", &param.endScale.x, 0.05f, 0.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Random Position", &param.randomPositionRange.x, 0.05f, 0.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Base Velocity", &param.baseVelocity.x, 0.05f, -100.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Random Velocity", &param.randomVelocityRange.x, 0.05f, 0.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Acceleration", &param.acceleration.x, 0.05f, -100.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Base Rotate", &param.baseRotate.x, 0.05f, -10.0f, 10.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::Checkbox("ランダム回転", &param.isRandomRotate)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Random Rotate Range", &param.randomRotateRange.x, 0.05f, 0.0f, 10.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::DragFloat3("Random Scale", &param.randomScaleRange.x, 0.05f, 0.0f, 100.0f)) {
		emitter->SetParam(param);
	}
	if (ImGui::Checkbox("ビルボード", &param.isBillboard)) {
		emitter->SetParam(param);
	}
	if (ImGui::Checkbox("渦巻き運動", &param.isVortex)) {
		emitter->SetParam(param);
	}
	// 渦運動を使わないエミッターでは専用項目を隠し、通常パーティクルの編集を簡潔に保つ。
	if (param.isVortex) {
		if (ImGui::DragFloat("渦の角速度", &param.vortexAngularSpeed, 0.1f, -30.0f, 30.0f)) {
			emitter->SetParam(param);
		}
		if (ImGui::DragFloat("渦の下部半径", &param.vortexBaseRadius, 0.05f, 0.0f, 100.0f)) {
			emitter->SetParam(param);
		}
		if (ImGui::DragFloat("渦の上部半径", &param.vortexTopRadius, 0.05f, 0.0f, 100.0f)) {
			emitter->SetParam(param);
		}
		if (ImGui::DragFloat("渦の高さ", &param.vortexHeight, 0.05f, 0.01f, 100.0f)) {
			emitter->SetParam(param);
		}
	}
	if (ImGui::ColorEdit4("Start Color", &param.color.x)) {
		emitter->SetParam(param);
	}
	if (ImGui::ColorEdit4("End Color", &param.endColor.x)) {
		emitter->SetParam(param);
	}
	emitter->SetParam(param);

	int32_t meshType = static_cast<int32_t>(emitter->GetMeshType());
	const char* meshTypeLabels[] = {"四角形", "リング", "円柱"};
	if (ImGui::Combo("メッシュの種類", &meshType, meshTypeLabels, _countof(meshTypeLabels))) {
		emitter->SetMeshType(static_cast<ParticleMeshType>(meshType));
	}

	int32_t blendMode = static_cast<int32_t>(emitter->GetBlendMode());
	const char* blendModeLabels[] = {"なし", "通常", "加算", "減算", "乗算", "スクリーン"};
	if (ImGui::Combo("合成モード", &blendMode, blendModeLabels, _countof(blendModeLabels))) {
		emitter->SetBlendMode(static_cast<BlendMode>(blendMode));
	}

	if (ImGui::Button("試しに放出")) {
		emitter->Emit();
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// PointLightComponentの編集UIを描画します。
/// </summary>
void BaseScene::DrawPointLightInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	if (!selectedObject) {
		return;
	}

	PointLightComponent* pointLight = selectedObject->GetComponent<PointLightComponent>();
	ImGui::Separator();
	if (!pointLight) {
		if (ImGui::Button("点光源を追加")) {
			selectedObject->AddComponent<PointLightComponent>();
		}
		return;
	}

	ImGui::Text("点光源");
	if (ImGui::Button("点光源を削除")) {
		selectedObject->RemoveComponent<PointLightComponent>();
		return;
	}

	bool useMaterialColor = pointLight->GetUseMaterialEmissionColor();
	if (ImGui::Checkbox("マテリアルの発光色を使用", &useMaterialColor)) {
		pointLight->SetUseMaterialEmissionColor(useMaterialColor);
	}
	Vector4 color = pointLight->GetColor();
	if (!useMaterialColor && ImGui::ColorEdit4("Light Color", &color.x)) {
		pointLight->SetColor(color);
	}
	float intensity = pointLight->GetIntensity();
	if (ImGui::DragFloat("光の強度", &intensity, 0.05f, 0.0f, 100.0f)) {
		pointLight->SetIntensity(intensity);
	}
	float radius = pointLight->GetRadius();
	if (ImGui::DragFloat("光の半径", &radius, 0.1f, 0.01f, 1000.0f)) {
		pointLight->SetRadius(radius);
	}
	float decay = pointLight->GetDecay();
	if (ImGui::DragFloat("光の減衰", &decay, 0.01f, 0.0f, 10.0f)) {
		pointLight->SetDecay(decay);
	}
	Vector3 positionOffset = pointLight->GetPositionOffset();
	if (ImGui::DragFloat3("Light Position Offset", &positionOffset.x, 0.05f)) {
		pointLight->SetPositionOffset(positionOffset);
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// 夕日や魔法球など、発光物の周囲へ重ねる2層Haloを編集します。
/// </summary>
void BaseScene::DrawGlowBillboardInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	if (!selectedObject) {
		return;
	}

	GlowBillboardComponent* glow = selectedObject->GetComponent<GlowBillboardComponent>();
	ImGui::Separator();
	if (!glow) {
		if (ImGui::Button("発光ビルボードを追加")) {
			selectedObject->AddComponent<GlowBillboardComponent>();
		}
		return;
	}

	ImGui::Text("発光ビルボード");
	if (ImGui::Button("発光ビルボードを削除")) {
		selectedObject->RemoveComponent<GlowBillboardComponent>();
		return;
	}

	// 内側は輪郭の明るいにじみ、外側は大きく薄い光輪として個別調整する。
	Vector4 innerColor = glow->GetInnerColor();
	if (ImGui::ColorEdit4("Halo Inner Color", &innerColor.x)) {
		glow->SetInnerColor(innerColor);
	}
	Vector4 outerColor = glow->GetOuterColor();
	if (ImGui::ColorEdit4("Halo Outer Color", &outerColor.x)) {
		glow->SetOuterColor(outerColor);
	}

	float innerSize = glow->GetInnerSize();
	if (ImGui::DragFloat("光輪の内側の大きさ", &innerSize, 0.05f, 0.01f, 1000.0f)) {
		glow->SetInnerSize(innerSize);
	}
	float outerSize = glow->GetOuterSize();
	if (ImGui::DragFloat("光輪の外側の大きさ", &outerSize, 0.05f, 0.01f, 1000.0f)) {
		glow->SetOuterSize(outerSize);
	}

	float innerIntensity = glow->GetInnerIntensity();
	if (ImGui::DragFloat("光輪の内側の強度", &innerIntensity, 0.005f, 0.0f, 4.0f)) {
		glow->SetInnerIntensity(innerIntensity);
	}
	float outerIntensity = glow->GetOuterIntensity();
	if (ImGui::DragFloat("光輪の外側の強度", &outerIntensity, 0.005f, 0.0f, 4.0f)) {
		glow->SetOuterIntensity(outerIntensity);
	}

	// 脈動量を小さく保つと、魔法球ではなく静かな夕日の揺らぎとして見える。
	float pulseAmount = glow->GetPulseAmount();
	if (ImGui::DragFloat("光輪の明滅幅", &pulseAmount, 0.001f, 0.0f, 0.5f)) {
		glow->SetPulseAmount(pulseAmount);
	}
	float pulseSpeed = glow->GetPulseSpeed();
	if (ImGui::DragFloat("光輪の明滅速度", &pulseSpeed, 0.01f, 0.0f, 20.0f)) {
		glow->SetPulseSpeed(pulseSpeed);
	}

	Vector3 positionOffset = glow->GetPositionOffset();
	if (ImGui::DragFloat3("Halo Position Offset", &positionOffset.x, 0.01f)) {
		glow->SetPositionOffset(positionOffset);
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// コライダーコンポーネントの編集UIを描画します。
/// </summary>
void BaseScene::DrawOBBColliderInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	if (!selectedObject) {
		return;
	}

	OBBColliderComponent* collider = selectedObject->GetComponent<OBBColliderComponent>();
	SphereColliderComponent* sphereCollider = selectedObject->GetComponent<SphereColliderComponent>();
	ImGui::Separator();
	if (!collider) {
		if (ImGui::Button("OBBコライダーを追加")) {
			selectedObject->AddComponent<OBBColliderComponent>();
		}
	} else {
		ImGui::Text("OBBコライダー");
		if (ImGui::Button("OBBコライダーを削除")) {
			selectedObject->RemoveComponent<OBBColliderComponent>();
			collider = nullptr;
		}
	}

	if (!sphereCollider) {
		if (ImGui::Button("球コライダーを追加")) {
			selectedObject->AddComponent<SphereColliderComponent>();
		}
	} else {
		ImGui::Text("球コライダー");
		if (ImGui::Button("球コライダーを削除")) {
			selectedObject->RemoveComponent<SphereColliderComponent>();
			sphereCollider = nullptr;
		}
	}

	if (!collider && !sphereCollider) {
		return;
	}

	if (collider) {
		ImGui::Separator();
		ImGui::Text("OBB設定");
		Vector3 centerOffset = collider->GetCenterOffset();
		if (ImGui::DragFloat3("OBB Center", &centerOffset.x, 0.05f)) {
			collider->SetCenterOffset(centerOffset);
		}

		Vector3 halfSize = collider->GetHalfSize();
		if (ImGui::DragFloat3("OBB Half Size", &halfSize.x, 0.05f, 0.0f, 1000.0f)) {
			collider->SetHalfSize(halfSize);
		}
		Vector3 fullSize = {halfSize.x * 2.0f, halfSize.y * 2.0f, halfSize.z * 2.0f};
		if (ImGui::DragFloat3("OBB Size", &fullSize.x, 0.1f, 0.0f, 2000.0f)) {
			collider->SetHalfSize({fullSize.x * 0.5f, fullSize.y * 0.5f, fullSize.z * 0.5f});
		}

		bool isDrawDebug = collider->GetDrawDebug();
		if (ImGui::Checkbox("OBBコライダーを表示", &isDrawDebug)) {
			collider->SetDrawDebug(isDrawDebug);
		}
		// 有効にすると、衝突時にこの OBB のオーナーを重なり分だけ押し戻します。
		bool isPushBackEnabled = collider->GetPushBackEnabled();
		if (ImGui::Checkbox("OBBで押し戻す", &isPushBackEnabled)) {
			collider->SetPushBackEnabled(isPushBackEnabled);
		}
		bool playerOnly = collider->GetPlayerOnly();
		if (ImGui::Checkbox("プレイヤーのみ判定", &playerOnly)) {
			collider->SetPlayerOnly(playerOnly);
		}
		ImGui::Text("OBBの衝突：%s", collider->IsColliding() ? "衝突あり" : "なし");
	}

	if (sphereCollider) {
		ImGui::Separator();
		ImGui::Text("球コライダー設定");
		Vector3 centerOffset = sphereCollider->GetCenterOffset();
		if (ImGui::DragFloat3("Sphere Center", &centerOffset.x, 0.05f)) {
			sphereCollider->SetCenterOffset(centerOffset);
		}

		float radius = sphereCollider->GetRadius();
		if (ImGui::DragFloat("球の半径", &radius, 0.05f, 0.0f, 1000.0f)) {
			sphereCollider->SetRadius(radius);
		}

		bool isDrawDebug = sphereCollider->GetDrawDebug();
		if (ImGui::Checkbox("球コライダーを表示", &isDrawDebug)) {
			sphereCollider->SetDrawDebug(isDrawDebug);
		}
		// 有効にすると、衝突時にこの Sphere のオーナーを重なり分だけ押し戻します。
		bool isPushBackEnabled = sphereCollider->GetPushBackEnabled();
		if (ImGui::Checkbox("球で押し戻す", &isPushBackEnabled)) {
			sphereCollider->SetPushBackEnabled(isPushBackEnabled);
		}
		ImGui::Text("球の衝突：%s", sphereCollider->IsColliding() ? "衝突あり" : "なし");
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// カメラコンポーネントの編集UIを描画します。
/// </summary>
void BaseScene::DrawCameraInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	CameraComponent* cameraComponent = selectedObject->GetComponent<CameraComponent>();
	if (!cameraComponent) {
		return;
	}

	ImGui::Separator();
	ImGui::Text("カメラ");

	const bool isActive = selectedObject->GetName() == sceneEditorState_.GetActiveCameraName();
	if (isActive) {
		ImGui::Text("使用中のカメラ");
	} else if (ImGui::Button("使用するカメラに設定")) {
		SetActiveCameraObject(selectedObject);
	}

	float fovY = cameraComponent->GetFovY();
	if (ImGui::SliderAngle("視野角", &fovY, 1.0f, 120.0f)) {
		cameraComponent->SetFovY(fovY);
	}
	float nearClip = cameraComponent->GetNearClip();
	if (ImGui::DragFloat("近クリップ距離", &nearClip, 0.01f, 0.001f, 100.0f)) {
		cameraComponent->SetNearClip(nearClip);
	}
	float farClip = cameraComponent->GetFarClip();
	if (ImGui::DragFloat("遠クリップ距離", &farClip, 1.0f, 1.0f, 10000.0f)) {
		cameraComponent->SetFarClip(farClip);
	}
	Vector3 localOffset = cameraComponent->GetLocalOffset();
	if (ImGui::DragFloat3("Camera Local Offset", &localOffset.x, 0.1f)) {
		cameraComponent->SetLocalOffset(localOffset);
	}
	Vector3 followOffset = cameraComponent->GetFollowOffset();
	if (ImGui::DragFloat3("Follow Offset", &followOffset.x, 0.1f)) {
		cameraComponent->SetFollowOffset(followOffset);
	}
	bool overrideRotationEnabled = cameraComponent->GetOverrideRotationEnabled();
	if (ImGui::Checkbox("カメラの回転を固定", &overrideRotationEnabled)) {
		cameraComponent->SetOverrideRotationEnabled(overrideRotationEnabled);
	}
	Vector3 overrideRotation = cameraComponent->GetOverrideRotation();
	bool overrideRotationChanged = false;
	overrideRotationChanged |= ImGui::SliderAngle("固定X回転", &overrideRotation.x, -180.0f, 180.0f);
	overrideRotationChanged |= ImGui::SliderAngle("固定Y回転", &overrideRotation.y, -180.0f, 180.0f);
	overrideRotationChanged |= ImGui::SliderAngle("固定Z回転", &overrideRotation.z, -180.0f, 180.0f);
	if (overrideRotationChanged) {
		cameraComponent->SetOverrideRotation(overrideRotation);
	}
	if (ImGui::Button("真上からの視点に設定")) {
		cameraComponent->SetLocalOffset({0.0f, 15.0f, 0.0f});
		cameraComponent->SetFollowOffset({0.0f, 15.0f, 0.0f});
		cameraComponent->SetOverrideRotationEnabled(true);
		cameraComponent->SetOverrideRotation({mathConstants::kPi * 0.5f, 0.0f, 0.0f});
		cameraComponent->SetFovY(0.75f);
		cameraComponent->SetFarClip(1000.0f);
	}

	std::vector<std::string> linkLabels;
	linkLabels.push_back("なし");
	int32_t currentLinkIndex = 0;
	for (const auto& object : sceneObjects_) {
		if (object.get() == selectedObject) {
			continue;
		}
		linkLabels.push_back(object->GetName());
		if (cameraComponent->GetFollowTarget() == object.get() || cameraComponent->GetFollowTargetName() == object->GetName()) {
			currentLinkIndex = static_cast<int32_t>(linkLabels.size()) - 1;
		}
	}

	std::vector<const char*> linkLabelPtrs;
	linkLabelPtrs.reserve(linkLabels.size());
	for (const std::string& label : linkLabels) {
		linkLabelPtrs.push_back(label.c_str());
	}

	if (ImGui::Combo("追従対象", &currentLinkIndex, linkLabelPtrs.data(), static_cast<int32_t>(linkLabelPtrs.size()))) {
		if (currentLinkIndex == 0) {
			cameraComponent->SetFollowTarget(nullptr);
		} else {
			cameraComponent->SetFollowTarget(FindObjectByName(linkLabels[currentLinkIndex]));
		}
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// 選択中オブジェクトを操作するギズモを描画します。
/// </summary>
void BaseScene::DrawEditorGizmo() {
#ifdef USE_IMGUI
	if (!isGizmoEnabled_ || !sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		return;
	}

	Camera* camera = Object3dCommon::GetInstance()->GetDefaultCamera();
	if (!camera) {
		return;
	}

	Entity* selectedObject = sceneObjects_[sceneEditorState_.GetSelectedObjectIndex()].get();
	EulerTransform& transform = selectedObject->GetTransform();

	// ギズモの描画・入力範囲を、ドッキングされた GameView の表示領域に合わせます。
	// GameView がまだ初期化されていない場合は、メインビューポート全体を代替領域として使用します。
	ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImVec2 viewportPos = ImGuiManager::GetInstance()->GetGameViewContentPosition();
	ImVec2 viewportSize = ImGuiManager::GetInstance()->GetGameViewContentSize();
	if (viewportSize.x <= 1.0f || viewportSize.y <= 1.0f) {
		viewportPos = viewport ? viewport->Pos : ImVec2(0.0f, 0.0f);
		viewportSize = viewport ? viewport->Size : ImGui::GetIO().DisplaySize;
	}

	// ImGuizmo は行列を受け取るため、オブジェクトの各変換要素を操作用行列へ合成します。
	// 回転角はエンジン側ではラジアン、ImGuizmo 側では度数法として扱います。
	Matrix4x4 objectMatrix{};
	float translation[3] = {transform.translate.x, transform.translate.y, transform.translate.z};
	float rotation[3] = {
	    baseSceneEditorGeometry::ToDegrees(transform.rotate.x),
	    baseSceneEditorGeometry::ToDegrees(transform.rotate.y),
	    baseSceneEditorGeometry::ToDegrees(transform.rotate.z)
	};
	float scale[3] = {transform.scale.x, transform.scale.y, transform.scale.z};
	ImGuizmo::RecomposeMatrixFromComponents(translation, rotation, scale, &objectMatrix.m[0][0]);

	ImGuizmo::BeginFrame();
	ImGuizmo::SetOrthographic(false);
	ImGuizmo::SetDrawlist(ImGui::GetForegroundDrawList(viewport));
	ImGuizmo::SetAlternativeWindow(ImGuiManager::GetInstance()->GetGameViewWindow());
	ImGuizmo::SetRect(viewportPos.x, viewportPos.y, viewportSize.x, viewportSize.y);

	// インスペクターで選択された操作を ImGuizmo の操作種別へ対応付けます。
	// スケールはワールド軸で操作すると行列が歪むため、ローカル座標系に固定します。
	const Matrix4x4& viewMatrix = camera->GetViewMatrix();
	const Matrix4x4& projectionMatrix = camera->GetProjectionMatrix();
	const ImGuizmo::OPERATION gizmoOperations[] = {
	    ImGuizmo::TRANSLATE,
	    ImGuizmo::ROTATE,
	    ImGuizmo::SCALE
	};
	const int32_t operationIndex = gizmoOperationIndex_ >= 0 && gizmoOperationIndex_ < _countof(gizmoOperations) ? gizmoOperationIndex_ : 0;
	const ImGuizmo::MODE gizmoMode = gizmoOperations[operationIndex] == ImGuizmo::SCALE ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

	// 操作中に更新された行列を再分解し、選択中オブジェクトの Transform へ反映します。
	if (ImGuizmo::Manipulate(&viewMatrix.m[0][0], &projectionMatrix.m[0][0], gizmoOperations[operationIndex], gizmoMode, &objectMatrix.m[0][0])) {
		ImGuizmo::DecomposeMatrixToComponents(&objectMatrix.m[0][0], translation, rotation, scale);
		transform.translate = {translation[0], translation[1], translation[2]};
		transform.rotate = {
		    baseSceneEditorGeometry::ToRadians(rotation[0]),
		    baseSceneEditorGeometry::ToRadians(rotation[1]),
		    baseSceneEditorGeometry::ToRadians(rotation[2])
		};
		transform.scale = {scale[0], scale[1], scale[2]};
	}
#endif
}

/// <summary>
/// エディタ用スカイボックスを生成または再読み込みします。
/// </summary>
void SceneEditorSkyBox::Reset() {
	enabled_ = false;
	selectedTextureIndex_ = 0;
	textureFilePath_.clear();
	skyBox_.reset();
}

void SceneEditorSkyBox::Update() {
	if (skyBox_) {
		skyBox_->Update();
	}
}

void SceneEditorSkyBox::Draw() {
	if (enabled_ && skyBox_) {
		skyBox_->Draw();
	}
}

void SceneEditorSkyBox::Restore(bool enabled, const std::string& textureFilePath) {
	enabled_ = enabled;
	Load(textureFilePath);
}

void SceneEditorSkyBox::Load(const std::string& textureFilePath) {
	if (textureFilePath.empty()) {
		skyBox_.reset();
		textureFilePath_.clear();
		return;
	}

	TextureManager::GetInstance()->LoadTexture(textureFilePath);
	auto skyBox = std::make_unique<SkyBox>();
	skyBox->Initialize(textureFilePath);
	skyBox_ = std::move(skyBox);
	textureFilePath_ = textureFilePath;
}

void SceneEditorSkyBox::DrawControls() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("スカイボックス###SkyBox", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}

	AtmosphereSettings& atmosphere = AtmosphereSystem::GetInstance()->GetSettings();
	ImGui::TextUnformatted("プロシージャル大気");
	ImGui::Checkbox("大気表現を有効化", &atmosphere.enabled);
	if (!atmosphere.enabled) {
		ImGui::BeginDisabled();
	}
	// 方向は常に単位ベクトルへ戻し、円盤位置と平行光源の強度計算を安定させます。
	if (ImGui::DragFloat3("Sun Direction", &atmosphere.sunDirection.x, 0.005f, -1.0f, 1.0f)) {
		atmosphere.sunDirection = Normalize(atmosphere.sunDirection);
	}
	ImGui::SliderFloat("太陽の視半径", &atmosphere.sunAngularRadius, 0.002f, 0.06f, "%.3f");
	ImGui::SliderFloat("太陽のHDR輝度", &atmosphere.sunIntensity, 0.0f, 30.0f);
	ImGui::ColorEdit3("Rayleigh Color", &atmosphere.rayleighColor.x);
	ImGui::SliderFloat("レイリー散乱の強度", &atmosphere.rayleighStrength, 0.0f, 4.0f);
	ImGui::ColorEdit3("Mie Color", &atmosphere.mieColor.x);
	ImGui::SliderFloat("ミー散乱の強度", &atmosphere.mieStrength, 0.0f, 0.5f);
	ImGui::SliderFloat("ミー散乱の方向性", &atmosphere.mieG, 0.0f, 0.98f);
	ImGui::SliderFloat("大気の密度", &atmosphere.atmosphereDensity, 0.0f, 4.0f);
	ImGui::ColorEdit3("Horizon Fog Color", &atmosphere.horizonColor.x);
	ImGui::SliderFloat("距離による霧の密度", &atmosphere.distanceFogDensity, 0.0f, 0.08f, "%.3f");
	ImGui::SliderFloat("高さによる霧の密度", &atmosphere.heightFogDensity, 0.0f, 1.0f);
	ImGui::SliderFloat("空気遠近法", &atmosphere.aerialPerspectiveStrength, 0.0f, 2.0f);
	if (!atmosphere.enabled) {
		ImGui::EndDisabled();
	}
	ImGui::Separator();

	ImGui::Checkbox("スカイボックスを有効化", &enabled_);

	const std::vector<std::string> ddsTextures = CollectResourceDdsTexturePaths();
	if (ddsTextures.empty()) {
		ImGui::Text("Resources内にDDSテクスチャがありません。");
		if (ImGui::Button("スカイボックスをクリア")) {
			Load("");
			enabled_ = false;
		}
		return;
	}

	if (!textureFilePath_.empty()) {
		for (int32_t index = 0; index < static_cast<int32_t>(ddsTextures.size()); ++index) {
			if (ddsTextures[index] == textureFilePath_) {
				selectedTextureIndex_ = index;
				break;
			}
		}
	}
	if (selectedTextureIndex_ >= static_cast<int32_t>(ddsTextures.size())) {
		selectedTextureIndex_ = 0;
	}

	std::vector<const char*> textureLabels = MakeLabelPointers(ddsTextures);
	ImGui::Combo("DDSテクスチャ", &selectedTextureIndex_, textureLabels.data(), static_cast<int32_t>(textureLabels.size()));

	if (ImGui::Button("スカイボックスを作成")) {
		Load(ddsTextures[selectedTextureIndex_]);
		enabled_ = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("スカイボックスを削除")) {
		Load("");
		enabled_ = false;
	}

	if (!textureFilePath_.empty()) {
		ImGui::Text("現在：%s", textureFilePath_.c_str());
	} else {
		ImGui::Text("現在：なし");
	}
#endif
}

std::string BaseScene::MakeUniqueObjectName(const std::string& baseName) const {
	return baseName + "_" + std::to_string(nextObjectId_);
}

} // namespace SVEngine


