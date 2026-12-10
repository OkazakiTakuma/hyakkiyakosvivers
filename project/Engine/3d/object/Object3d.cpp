#include "Object3d.h"
#include "../utilities/PrimitiveMeshGenerator.h"
#include "../utilities/SkeletonAnimationUtility.h"
#include "../../2d/TextureManager.h"
#include "../../2d/LineDrawer.h"
#include "../../base/SrvManager.h"
#include "../../base/GameTime.h"
#include "../../base/Logger.h"
#include "../../math/MathConstants.h"
#include "../model/Model.h"
#include "../model/ModelManager.h"
#include "../sky/AtmosphereSystem.h"
#include "Object3dCommon.h"
#include <algorithm>
#include <cmath>

namespace SVEngine {

namespace {
float MoveTowards(float current, float target, float maxDelta)
{
	if (std::fabs(target - current) <= maxDelta) {
		return target;
	}
	return current + (target > current ? maxDelta : -maxDelta);
}

Vector3 GetTranslateFromMatrix(const Matrix4x4& matrix)
{
	return {matrix.m[3][0], matrix.m[3][1], matrix.m[3][2]};
}

void DrawDebugWireSphere(const Vector3& center, float radius, const Vector4& color, bool ignoreDepth = false)
{
	constexpr uint32_t kSegmentCount = 8;

	for (uint32_t index = 0; index < kSegmentCount; ++index) {
		const float currentAngle = MathConstants::kTwoPi * static_cast<float>(index) / static_cast<float>(kSegmentCount);
		const float nextAngle = MathConstants::kTwoPi * static_cast<float>(index + 1) / static_cast<float>(kSegmentCount);

		const float currentCos = std::cos(currentAngle) * radius;
		const float currentSin = std::sin(currentAngle) * radius;
		const float nextCos = std::cos(nextAngle) * radius;
		const float nextSin = std::sin(nextAngle) * radius;

		LineDrawer::GetInstance()->DrawLine(
		    {center.x + currentCos, center.y + currentSin, center.z},
		    {center.x + nextCos, center.y + nextSin, center.z},
		    color,
		    ignoreDepth
		);
		LineDrawer::GetInstance()->DrawLine(
		    {center.x, center.y + currentCos, center.z + currentSin},
		    {center.x, center.y + nextCos, center.z + nextSin},
		    color,
		    ignoreDepth
		);
		LineDrawer::GetInstance()->DrawLine(
		    {center.x + currentCos, center.y, center.z + currentSin},
		    {center.x + nextCos, center.y, center.z + nextSin},
		    color,
		    ignoreDepth
		);
	}
}
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void Object3d::Initialize() {
	Object3dCommon* common = Object3dCommon::GetInstance();
	dxCommon_ = common ? common->GetDxCommon() : nullptr;
	assert(dxCommon_);
	if (!dxCommon_) {
		Logger::Log("Object3d::Initialize failed: DirectXCommon is not initialized.\n");
		return;
	}

	environmentMultiplier_ = 0.0f;

	CreateCombinedBufferResource();
	materialOverrideData_->color = {1.0f, 1.0f, 1.0f, 1.0f};
	materialOverrideData_->enableLighting = 1;
	materialOverrideData_->uvTransform = MakeIdentity4x4();
	materialOverrideData_->shininess = 20.0f;
	materialOverrideData_->emissiveColor = {0.0f, 0.0f, 0.0f};
	materialOverrideData_->emissiveIntensity = 0.0f;

	transform_ = {
		{1.0f, 1.0f, 1.0f},
		{0.0f, 0.0f, 0.0f},
		{0.0f, 0.0f, 0.0f}
	};

	this->camera_ = common->GetDefaultCamera();
	TextureManager::GetInstance()->LoadTexture(envMapTexturePath_);
}
/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
void Object3d::SetEnvironmentMap(const std::string& textureFilePath) {
	envMapTexturePath_ = textureFilePath;

	// =======================================================
	// =======================================================
	environmentMultiplier_ = 1.0f;
}
/// <summary>
/// WVPResource を作成し、利用できる状態にします。
/// </summary>
void Object3d::CreateCombinedBufferResource() {
	combinedBufferResource_ = dxCommon_->CreateBufferResource(kCombinedBufferSize);
	combinedBufferResource_->Map(0, nullptr, reinterpret_cast<void**>(&combinedBufferData_));
	transformationMatrix_ = reinterpret_cast<TransformationMatrix*>(combinedBufferData_ + kWvpOffset);
	directionalLightData_ = reinterpret_cast<DirectionalLight*>(combinedBufferData_ + kLightOffset);
	cameraData_ = reinterpret_cast<CameraForGPU*>(combinedBufferData_ + kCameraOffset);
	pointLightData_ = reinterpret_cast<PointLight*>(combinedBufferData_ + kPointLightOffset);
	materialOverrideData_ = reinterpret_cast<MaterialData*>(combinedBufferData_ + kMaterialOffset);
	shadowMapTransformationMatrix_ = reinterpret_cast<TransformationMatrix*>(combinedBufferData_ + kShadowMapWvpOffset);
	auto* identitySkinning = reinterpret_cast<Matrix4x4*>(combinedBufferData_ + kIdentitySkinningOffset);
	*identitySkinning = MakeIdentity4x4();

	transformationMatrix_->WVP = MakeIdentity4x4();
	transformationMatrix_->world = MakeIdentity4x4();
	transformationMatrix_->WorldInverseTranspose = MakeIdentity4x4();
	transformationMatrix_->lightWVP = MakeIdentity4x4();
	*shadowMapTransformationMatrix_ = *transformationMatrix_;

	cameraData_->worldPosition = {0.0f, 0.0f, 0.0f};
	cameraData_->environmentMultiplier = environmentMultiplier_;
	// 共通GPU型を値初期化し、未設定時は大気遠近法を無効にする。
	cameraData_->atmosphere = {};

	directionalLightData_->color = {1.0f, 1.0f, 1.0f, 1.0f};
	directionalLightData_->direction = Normalize(Vector3(0.0f, -1.0f, 0.0f));
	directionalLightData_->intensity = 1.0f;

	pointLightData_->color = {1.0f, 1.0f, 1.0f, 1.0f};
	pointLightData_->position = {0.0f, 0.0f, 0.0f};
	pointLightData_->intensity = 1.0f;
	pointLightData_->radius = 10.0f;
	pointLightData_->decay = 1.0f;
}

D3D12_GPU_VIRTUAL_ADDRESS Object3d::GetCombinedGpuAddress(size_t offset) const {
	return combinedBufferResource_ ? combinedBufferResource_->GetGPUVirtualAddress() + offset : 0;
}

/// <summary>
/// SkinningPaletteResource を作成し、利用できる状態にします。
/// </summary>
void Object3d::CreateSkinningPaletteResource(uint32_t paletteCount) {
	paletteCount = (std::max)(paletteCount, 1u);
	auto newResource = dxCommon_->CreateBufferResource(sizeof(Matrix4x4) * paletteCount);
	if (!newResource) {
		return;
	}

	Matrix4x4* newPaletteData = nullptr;
	const HRESULT hr = newResource->Map(0, nullptr, reinterpret_cast<void**>(&newPaletteData));
	if (FAILED(hr) || !newPaletteData) {
		return;
	}
	for (uint32_t index = 0; index < paletteCount; ++index) {
		newPaletteData[index] = MakeIdentity4x4();
	}

	if (skinningPaletteResource_ && skinningPaletteData_) {
		skinningPaletteResource_->Unmap(0, nullptr);
	}
	skinningPaletteResource_ = std::move(newResource);
	skinningPaletteData_ = newPaletteData;
	skinningPaletteCapacity_ = paletteCount;
}

void Object3d::UpdateSkinningPaletteResource() {
	if (!model_ || !model_->HasSkinCluster()) {
		return;
	}
	if (!skinningPaletteData_) {
		CreateSkinningPaletteResource(model_->GetSkinningPaletteSize());
	}
	if (!skinningPaletteData_ || skinningPaletteCapacity_ == 0) {
		return;
	}

	const uint32_t requiredPaletteCount = model_->GetSkinningPaletteSize();
	if (requiredPaletteCount > skinningPaletteCapacity_) {
		CreateSkinningPaletteResource(requiredPaletteCount);
	}
	if (!skinningPaletteData_ || requiredPaletteCount > skinningPaletteCapacity_) {
		return;
	}

	model_->BuildSkinningPalette(skeleton_, skinningPalette_);
	const size_t copyCount = (std::min)(skinningPalette_.size(), static_cast<size_t>(skinningPaletteCapacity_));
	if (copyCount == 0) {
		return;
	}
	std::copy_n(skinningPalette_.begin(), copyCount, skinningPaletteData_);
}

/// <summary>
/// Cylinder を作成し、利用できる状態にします。
/// </summary>
/// <param name="radius">半径を指定します。</param>
/// <param name="height">高さを指定します。</param>
void Object3d::CreateCylinder(float radius, float height, uint32_t subdivision, bool createTopCap, bool createBottomCap) {
	PrimitiveMeshGenerator::MeshData mesh = PrimitiveMeshGenerator::GenerateCylinder(
	    radius, height, subdivision, createTopCap, createBottomCap);
	CreatePrimitiveMesh(mesh.vertices, mesh.indices);
}

void Object3d::CreatePlane(float width, float height) {
	PrimitiveMeshGenerator::MeshData mesh = PrimitiveMeshGenerator::GeneratePlane(width, height);
	CreatePrimitiveMesh(mesh.vertices, mesh.indices);
}

void Object3d::CreatePrimitiveMesh(
	const std::vector<VertexData>& vertices,
	const std::vector<uint32_t>& indices) {
	if (vertices.empty() || indices.empty()) {
		cylinderIndexCount_ = 0;
		return;
	}

	cylinderIndexCount_ = (uint32_t)indices.size();

	// -------------------------------------------------------
	// -------------------------------------------------------
	DirectXCommon* dxCommon = dxCommon_;
	if (!dxCommon) {
		return;
	}

	size_t vertexBufferSize = sizeof(VertexData) * vertices.size();
	cylinderVertexResource_ = dxCommon->CreateBufferResource(vertexBufferSize);

	VertexData* vertexData = nullptr;
	cylinderVertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));
	std::memcpy(vertexData, vertices.data(), vertexBufferSize);
	cylinderVertexResource_->Unmap(0, nullptr);

	cylinderVertexBufferView_.BufferLocation = cylinderVertexResource_->GetGPUVirtualAddress();
	cylinderVertexBufferView_.SizeInBytes = static_cast<UINT>(vertexBufferSize);
	cylinderVertexBufferView_.StrideInBytes = sizeof(VertexData);

	size_t indexBufferSize = sizeof(uint32_t) * indices.size();
	cylinderIndexResource_ = dxCommon->CreateBufferResource(indexBufferSize);

	uint32_t* indexData = nullptr;
	cylinderIndexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData));
	std::memcpy(indexData, indices.data(), indexBufferSize);
	cylinderIndexResource_->Unmap(0, nullptr);

	cylinderIndexBufferView_.BufferLocation = cylinderIndexResource_->GetGPUVirtualAddress();
	cylinderIndexBufferView_.SizeInBytes = static_cast<UINT>(indexBufferSize);
	cylinderIndexBufferView_.Format = DXGI_FORMAT_R32_UINT;

	if (!cylinderMaterialResource_) {
		cylinderMaterialResource_ = dxCommon->CreateBufferResource(sizeof(MaterialData));
		cylinderMaterialResource_->Map(0, nullptr, reinterpret_cast<void**>(&cylinderMaterialData_));

		cylinderMaterialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		cylinderMaterialData_->enableLighting = 1;
		cylinderMaterialData_->uvTransform = MakeIdentity4x4();
		cylinderMaterialData_->shininess = 50.0f;
		cylinderMaterialData_->emissiveColor = {0.0f, 0.0f, 0.0f};
		cylinderMaterialData_->emissiveIntensity = 0.0f;
	}
}

/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
void Object3d::SetTexture(const std::string& textureFilePath) {
	TextureManager::GetInstance()->LoadTexture(textureFilePath);
	cylinderTextureHandle_ = TextureManager::GetInstance()->GetSRVHandleGPU(textureFilePath);
	isCylinderTextureSet_ = true;
}

/// <summary>
/// 設定済みモデルの描画テクスチャを変更します。
/// </summary>
/// <param name="textureFilePath">使用するテクスチャのファイルパスを指定します。</param>
void Object3d::SetModelTexture(const std::string& textureFilePath) {
	if (model_) {
		model_->SetTextureFilePath(textureFilePath);
	}
}

/// <summary>
/// 共有Modelの設定は変更せず、このObject3dだけに適用する描画テクスチャを設定します。
/// </summary>
/// <param name="textureFilePath">描画時に優先して使用するテクスチャのパスを指定します。</param>
void Object3d::SetModelTextureOverride(const std::string& textureFilePath) {
	modelTextureOverridePath_ = textureFilePath;
	if (!modelTextureOverridePath_.empty()) {
		TextureManager::GetInstance()->LoadTexture(modelTextureOverridePath_);
	}
}

/// <summary>
/// 設定済みモデルの描画テクスチャパスを取得します。
/// </summary>
/// <returns>モデルのテクスチャパスを返します。</returns>
std::string Object3d::GetModelTextureFilePath() const {
	return model_ ? model_->GetTextureFilePath() : std::string();
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void Object3d::Update() {
	UpdateState(true);
}

void Object3d::SyncRenderState() {
	// カメラ切替や再配置では同じフレームのアニメーション時間を再加算しない。
	UpdateState(false);
}

void Object3d::UpdateState(bool advanceAnimation) {
	if (!transformationMatrix_ || !cameraData_) {
		return;
	}

	// 装備品などは外部で合成済みの行列を優先し、通常オブジェクトは自身のTransformから生成する。
	Matrix4x4 worldMatrix = hasWorldMatrixOverride_
	                           ? worldMatrixOverride_
	                           : MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);

	if (model_) {
		if (HasAnimation()) {
			const float targetBlendWeight = isAnimationPlaying_ ? 1.0f : 0.0f;
			if (advanceAnimation) {
				animationBlendWeight_ = MoveTowards(animationBlendWeight_, targetBlendWeight, animationBlendSpeed_ * GameTime::GetFrameScale60());
			}
			if (advanceAnimation && isAnimationPlaying_) {
				animationTime_ += GameTime::GetDeltaTime();
				animationTime_ = isAnimationLooping_
				                    ? std::fmod(animationTime_, animation_.duration)
				                    : (std::min)(animationTime_, animation_.duration);
			}
			SkeletonAnimationUtility::ApplyAnimation(skeleton_, animation_, animationTime_, animationBlendWeight_);
		}
		// アニメーションの有無に関係なく、シーン演出用のボーン回転を最後に合成する。
		for (const auto& [jointName, rotationOffset] : jointRotationOffsets_) {
			const auto jointIterator = skeleton_.jointMap.find(jointName);
			if (jointIterator == skeleton_.jointMap.end()) {
				continue;
			}
			Joint& joint = skeleton_.joints[jointIterator->second];
			joint.transform.rotate = Normalize(Multiply(rotationOffset, joint.transform.rotate));
		}

		SkeletonAnimationUtility::UpdateMatrices(skeleton_);
		UpdateSkinningPaletteResource();
		const Matrix4x4 modelLocalMatrix = model_->HasSkinCluster()
		    ? MakeIdentity4x4()
		    : hasSkeleton_ && skeleton_.root >= 0 && skeleton_.root < static_cast<int32_t>(skeleton_.joints.size())
		          ? skeleton_.joints[skeleton_.root].skeletonSpaceMatrix
		          : model_->GetRootNode().localMatrix;
		worldMatrix = Multiply(modelLocalMatrix, worldMatrix);
	} else {
		UpdateSkinningPaletteResource();
	}

	if (camera_) {
		cameraData_->worldPosition = camera_->GetTranslate();
		Matrix4x4 wvpMatrix = Multiply(worldMatrix, camera_->GetViewProjectionMatrix());
		transformationMatrix_->WVP = wvpMatrix;
		transformationMatrix_->world = worldMatrix;
		transformationMatrix_->WorldInverseTranspose = Transpose(Inverse(worldMatrix));
	}
	else {
		transformationMatrix_->WVP = worldMatrix;
		transformationMatrix_->world = worldMatrix;
		transformationMatrix_->WorldInverseTranspose = Transpose(Inverse(worldMatrix));
	}


	cameraData_->environmentMultiplier = environmentMultiplier_;
	// 空と3Dモデルが同じ地平線色を参照することで、遠景が背景へ自然に溶けます。
	const AtmosphereSettings& atmosphere = AtmosphereSystem::GetInstance()->GetSettings();
	cameraData_->atmosphere = MakeAerialPerspectiveGpuData(atmosphere);
}

bool Object3d::GetJointSkeletonSpaceMatrix(const std::string& jointName, Matrix4x4& jointMatrix) const {
	// jointMapを使って名前から現在のアニメーション姿勢のボーンを検索する。
	const auto jointIterator = skeleton_.jointMap.find(jointName);
	if (jointIterator == skeleton_.jointMap.end()) {
		return false;
	}

	const int32_t jointIndex = jointIterator->second;
	if (jointIndex < 0 || jointIndex >= static_cast<int32_t>(skeleton_.joints.size())) {
		return false;
	}

	// ワールド変換を含まないため、呼び出し側で任意の親行列と安全に合成できる。
	jointMatrix = skeleton_.joints[jointIndex].skeletonSpaceMatrix;
	return true;
}

bool Object3d::GetJointWorldMatrix(const std::string& jointName, Matrix4x4& jointWorldMatrix) const {
	Matrix4x4 jointMatrix;
	if (!GetJointSkeletonSpaceMatrix(jointName, jointMatrix)) {
		return false;
	}

	// Object3d自身のTransformを最後に一度だけ合成してボーンのワールド行列を作る。
	const Matrix4x4 objectWorldMatrix = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	jointWorldMatrix = Multiply(jointMatrix, objectWorldMatrix);
	return true;
}

std::vector<std::string> Object3d::GetJointNames() const {
	std::vector<std::string> names;
	names.reserve(skeleton_.joints.size());
	for (const Joint& joint : skeleton_.joints) {
		names.push_back(joint.name);
	}
	return names;
}

bool Object3d::HasAnimation() const {
	return model_ && model_->GetIsAnimation() && animation_.duration > 0.0f;
}

bool Object3d::SetAnimation(const std::string& animationName, bool restart) {
	// 同じModelを共有するObject3d同士でも、選択中クリップと再生時刻は個別に保持する。
	if (!model_) {
		return false;
	}
	const Animation* selectedAnimation = model_->FindAnimation(animationName);
	if (!selectedAnimation) {
		return false;
	}
	if (activeAnimationName_ == animationName && !restart) {
		return true;
	}
	animation_ = *selectedAnimation;
	activeAnimationName_ = animationName;
	if (restart) {
		// インスペクターなど明示的な切り替えでは、新クリップを初期姿勢から再生する。
		animationTime_ = 0.0f;
		useInitialSkinningPose_ = false;
		isAnimationPlaying_ = true;
		animationBlendWeight_ = 1.0f;
	}
	return true;
}

const std::vector<std::string>& Object3d::GetAnimationNames() const {
	static const std::vector<std::string> kEmptyAnimationNames;
	return model_ ? model_->GetAnimationNames() : kEmptyAnimationNames;
}

void Object3d::SetAnimationPlaying(bool isPlaying) {
	if (isAnimationPlaying_ == isPlaying) {
		return;
	}

	isAnimationPlaying_ = isPlaying;
	useInitialSkinningPose_ = !isAnimationPlaying_;
	if (isAnimationPlaying_ && animationBlendWeight_ <= 0.0f) {
		animationTime_ = 0.0f;
	}
}

void Object3d::RestartAnimation() {
	animationTime_ = 0.0f;
	useInitialSkinningPose_ = false;
	isAnimationPlaying_ = true;
	animationBlendWeight_ = 1.0f;
	SkeletonAnimationUtility::ApplyAnimation(skeleton_, animation_, animationTime_, animationBlendWeight_);
	SkeletonAnimationUtility::UpdateMatrices(skeleton_);
	UpdateSkinningPaletteResource();
}

void Object3d::ResetAnimationPoseToInitial() {
	animationTime_ = 0.0f;
	useInitialSkinningPose_ = true;
	isAnimationPlaying_ = false;
	animationBlendWeight_ = 0.0f;
	if (model_) {
		skeleton_ = SkeletonAnimationUtility::CreateSkeleton(model_->GetRootNode());
		hasSkeleton_ = !skeleton_.joints.empty();
	}
	SkeletonAnimationUtility::UpdateMatrices(skeleton_);
	UpdateSkinningPaletteResource();
}

/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
void Object3d::Draw() {
	if (!dxCommon_ || !combinedBufferResource_) return;

	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList = dxCommon_->GetCommandList();
	SrvManager::GetInstance()->PreDraw();
	Object3dCommon* common = Object3dCommon::GetInstance();
	transformationMatrix_->lightWVP = Multiply(
	    transformationMatrix_->world, common->GetLightViewProjectionMatrix());
	// isPointLight をシェーダーへ渡し、無効なオブジェクトでは局所光の計算を省略する。
	pointLightData_->enabled = isPointLightSet_ ? 1.0f : 0.0f;

	commandList->SetGraphicsRootConstantBufferView(1, GetCombinedGpuAddress(kWvpOffset));
	commandList->SetGraphicsRootConstantBufferView(2, GetCombinedGpuAddress(kLightOffset));
	commandList->SetGraphicsRootConstantBufferView(4, GetCombinedGpuAddress(kCameraOffset));
	commandList->SetGraphicsRootConstantBufferView(5, GetCombinedGpuAddress(kPointLightOffset));
	const D3D12_GPU_VIRTUAL_ADDRESS skinningAddress = skinningPaletteResource_
		? skinningPaletteResource_->GetGPUVirtualAddress()
		: GetCombinedGpuAddress(kIdentitySkinningOffset);
	commandList->SetGraphicsRootShaderResourceView(7, skinningAddress);
	if (envMapTexturePath_.empty()) {
		envMapTexturePath_ = "Resources/3d/Stage/rostock_laage_airport_4k.dds";
	}
	TextureManager::GetInstance()->LoadTexture(envMapTexturePath_);
	D3D12_GPU_DESCRIPTOR_HANDLE envMapHandle = TextureManager::GetInstance()->GetSRVHandleGPU(envMapTexturePath_);
	commandList->SetGraphicsRootDescriptorTable(6, envMapHandle);

	if (model_) {
		model_->Draw(GetCombinedGpuAddress(kMaterialOffset), modelTextureOverridePath_);
		DrawDebugSkeleton();
	}
	else if (cylinderIndexCount_ > 0) {
		if (cylinderMaterialResource_) {
			commandList->SetGraphicsRootConstantBufferView(0, cylinderMaterialResource_->GetGPUVirtualAddress());
		}
		if (isCylinderTextureSet_) {
			// =======================================================
			// =======================================================
			commandList->SetGraphicsRootDescriptorTable(3, cylinderTextureHandle_);
		}
		commandList->IASetVertexBuffers(0, 1, &cylinderVertexBufferView_);
		commandList->IASetIndexBuffer(&cylinderIndexBufferView_);
		commandList->DrawIndexedInstanced(cylinderIndexCount_, 1, 0, 0, 0);
	}

	// 従来の平面影の代わりに、通常描画済みの形状へ影だけを合成します。
	common->SetShadowReceiverDraw();
	common->BindShadowMap();
	if (model_) {
		model_->Draw(GetCombinedGpuAddress(kMaterialOffset), modelTextureOverridePath_);
	} else if (cylinderIndexCount_ > 0 && isCylinderTextureSet_) {
		commandList->SetGraphicsRootConstantBufferView(0, cylinderMaterialResource_->GetGPUVirtualAddress());
		commandList->SetGraphicsRootDescriptorTable(3, cylinderTextureHandle_);
		commandList->IASetVertexBuffers(0, 1, &cylinderVertexBufferView_);
		commandList->IASetIndexBuffer(&cylinderIndexBufferView_);
		commandList->DrawIndexedInstanced(cylinderIndexCount_, 1, 0, 0, 0);
	}
	common->SetDraw();
}

void Object3d::DrawShadowMap() {
	if (!dxCommon_ || !isShadowEnabled_ || !combinedBufferResource_ || !transformationMatrix_) return;
	auto commandList = dxCommon_->GetCommandList();
	SrvManager::GetInstance()->PreDraw();
	Object3dCommon* common = Object3dCommon::GetInstance();
	common->SetShadowMapDraw();
	// 通常描画で確定したworldを使い、床高ではなくライト空間へ変換します。
	shadowMapTransformationMatrix_->WVP = Multiply(
	    transformationMatrix_->world, common->GetLightViewProjectionMatrix());
	shadowMapTransformationMatrix_->world = transformationMatrix_->world;
	shadowMapTransformationMatrix_->WorldInverseTranspose = transformationMatrix_->WorldInverseTranspose;
	shadowMapTransformationMatrix_->lightWVP = shadowMapTransformationMatrix_->WVP;
	commandList->SetGraphicsRootConstantBufferView(1, GetCombinedGpuAddress(kShadowMapWvpOffset));
	const D3D12_GPU_VIRTUAL_ADDRESS skinningAddress = skinningPaletteResource_
		? skinningPaletteResource_->GetGPUVirtualAddress()
		: GetCombinedGpuAddress(kIdentitySkinningOffset);
	commandList->SetGraphicsRootShaderResourceView(7, skinningAddress);
	if (model_) {
		model_->Draw(GetCombinedGpuAddress(kMaterialOffset), modelTextureOverridePath_);
	} else if (cylinderIndexCount_ > 0 && isCylinderTextureSet_) {
		commandList->SetGraphicsRootConstantBufferView(0, cylinderMaterialResource_->GetGPUVirtualAddress());
		commandList->SetGraphicsRootDescriptorTable(3, cylinderTextureHandle_);
		commandList->IASetVertexBuffers(0, 1, &cylinderVertexBufferView_);
		commandList->IASetIndexBuffer(&cylinderIndexBufferView_);
		commandList->DrawIndexedInstanced(cylinderIndexCount_, 1, 0, 0, 0);
	}
}

void Object3d::DrawDebugSkeleton() {
#ifndef USE_IMGUI
	return;
#else
	if (!isDrawSkeleton_ || !hasSkeleton_ || skeleton_.joints.empty()) {
		return;
	}

	const Matrix4x4 objectWorldMatrix = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	const Vector4 boneColor = {1.0f, 0.85f, 0.1f, 1.0f};
	const Vector4 jointColor = {0.2f, 0.8f, 1.0f, 1.0f};
	const float jointSphereRadius = 0.05f;

	for (const Joint& joint : skeleton_.joints) {
		const Matrix4x4 jointWorldMatrix = Multiply(joint.skeletonSpaceMatrix, objectWorldMatrix);
		const Vector3 jointPosition = GetTranslateFromMatrix(jointWorldMatrix);

		DrawDebugWireSphere(jointPosition, jointSphereRadius, jointColor, true);

		if (!joint.parent) {
			continue;
		}

		const Joint& parent = skeleton_.joints[*joint.parent];
		const Matrix4x4 parentWorldMatrix = Multiply(parent.skeletonSpaceMatrix, objectWorldMatrix);
		const Vector3 parentPosition = GetTranslateFromMatrix(parentWorldMatrix);
		LineDrawer::GetInstance()->DrawLine(parentPosition, jointPosition, boneColor, true);
	}
#endif
}

void Object3d::SetModel(Model* newModel) {
	model_ = newModel;
	hasSkeleton_ = false;
	skeleton_ = {};
	animationTime_ = 0.0f;
	activeAnimationName_.clear();
	isAnimationLooping_ = true;
	jointRotationOffsets_.clear();
	jointRotationOffsetEuler_.clear();
	useInitialSkinningPose_ = false;
	animation_ = {};
	if (model_ && model_->GetIsAnimation() && !model_->GetAnimationNames().empty()) {
		// 保存された指定がないオブジェクトでも、従来どおり先頭クリップを自動再生する。
		SetAnimation(model_->GetAnimationNames().front(), true);
	}
	if (model_) {
		skeleton_ = SkeletonAnimationUtility::CreateSkeleton(model_->GetRootNode());
		hasSkeleton_ = !skeleton_.joints.empty();
		SkeletonAnimationUtility::UpdateMatrices(skeleton_);
		if (model_->HasSkinCluster()) {
			CreateSkinningPaletteResource(model_->GetSkinningPaletteSize());
		} else if (skinningPaletteResource_) {
			if (skinningPaletteData_) skinningPaletteResource_->Unmap(0, nullptr);
			skinningPaletteResource_.Reset();
			skinningPaletteData_ = nullptr;
			skinningPaletteCapacity_ = 0;
		}
		UpdateSkinningPaletteResource();
	}
}

void Object3d::SetModel(const std::string& filePath) {
	SetModel(ModelManager::GetInstance()->FindModel(filePath));
}



/// <summary>
/// 破棄時に必要な解放処理を行います。
/// </summary>
Object3d::~Object3d() {
	if (combinedBufferResource_) combinedBufferResource_->Unmap(0, nullptr);
	if (cylinderMaterialResource_) cylinderMaterialResource_->Unmap(0, nullptr);
	if (skinningPaletteResource_) skinningPaletteResource_->Unmap(0, nullptr);

	combinedBufferResource_.Reset();
	cylinderVertexResource_.Reset();
	cylinderIndexResource_.Reset();
	cylinderMaterialResource_.Reset();
	skinningPaletteResource_.Reset();

	transformationMatrix_ = nullptr;
	shadowMapTransformationMatrix_ = nullptr;
	materialOverrideData_ = nullptr;
	cameraData_ = nullptr;
	directionalLightData_ = nullptr;
	pointLightData_ = nullptr;
	combinedBufferData_ = nullptr;
	cylinderMaterialData_ = nullptr;
	skinningPaletteData_ = nullptr;
	camera_ = nullptr;
	model_ = nullptr;
}

/// <param name="color">色を指定します。</param>
/// <param name="intensity">強度を指定します。</param>
void Object3d::SetDirectionalLight(const Vector4& color, const Vector3& direction, float intensity) {
	if (directionalLightData_) {
		directionalLightData_->color = color;
		directionalLightData_->direction = Normalize(direction);
		directionalLightData_->intensity = intensity;
		// シーン内で共有する影パスも、通常描画と同じ太陽方向へ揃えます。
		Object3dCommon::GetInstance()->SetShadowLightDirection(directionalLightData_->direction);
	}
}

/// <param name="color">色を指定します。</param>
/// <param name="position">位置を指定します。</param>
/// <param name="intensity">強度を指定します。</param>
/// <param name="radius">半径を指定します。</param>
void Object3d::SetPointLight(const Vector4& color, const Vector3& position, float intensity, float radius, float decay) {
	if (pointLightData_) {
		pointLightData_->color = color;
		pointLightData_->position = position;
		pointLightData_->intensity = intensity;
		pointLightData_->radius = radius;
		pointLightData_->decay = decay;
	}
}

void Object3d::SetEnvironmentMultiplier(float multiplier) {
	environmentMultiplier_ = multiplier;
}

} // namespace SVEngine


