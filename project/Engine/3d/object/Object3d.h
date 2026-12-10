#pragma once
#include "../../base/RenderTypes.h"
#include "../camera/Camera.h"
#include "../sky/AtmosphereSystem.h"
#include "Matrix.h"
#include "Vector.h"
#include "RenderTypes.h"
#include <Windows.h>
#include <cassert>
#include <cstddef>
#include <d3d12.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <wrl.h>

namespace SVEngine {

class Object3dCommon;
class DirectXCommon;
class Model;

/// <summary>
/// 1つの3Dオブジェクトについて、モデル描画、アニメーション、スキニング、ライト設定を管理します。
/// GPUパイプラインの共有管理はObject3dCommonへ委譲します。
/// </summary>
class Object3d {
public:
	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	void Initialize();
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();
	/// <summary>アニメーション時間を進めず、Transform・カメラ・GPU描画情報だけを再同期します。</summary>
	void SyncRenderState();
	/// <summary>
	/// 現在の状態をもとに描画処理を行います。
	/// </summary>
	void Draw();
	/// <summary>このオブジェクトをライト視点の影テクスチャへ描画します。</summary>
	void DrawShadowMap();
	void SetModel(Model* model);
	void SetModel(const std::string& filePath);
	void DrawDebugSkeleton();
	void SetDrawSkeleton(bool isDraw) { isDrawSkeleton_ = isDraw; }
	bool GetDrawSkeleton() const { return isDrawSkeleton_; }
	bool HasSkeleton() const { return hasSkeleton_ && !skeleton_.joints.empty(); }
	bool HasModel() const { return model_ != nullptr; }
	/// <summary>指定ボーンのモデル内（スケルトン空間）行列を取得します。</summary>
	bool GetJointSkeletonSpaceMatrix(const std::string& jointName, Matrix4x4& jointMatrix) const;
	/// <summary>指定ボーンへObject3d自身の変換を合成したワールド行列を取得します。</summary>
	bool GetJointWorldMatrix(const std::string& jointName, Matrix4x4& jointWorldMatrix) const;
	/// <summary>現在のスケルトンに含まれるボーン名を返します。</summary>
	std::vector<std::string> GetJointNames() const;
	/// <summary>通常のTransform計算を使わず、外部で合成したワールド行列を描画へ使用します。</summary>
	void SetWorldMatrixOverride(const Matrix4x4& worldMatrix) {
		worldMatrixOverride_ = worldMatrix;
		hasWorldMatrixOverride_ = true;
	}
	void ClearWorldMatrixOverride() { hasWorldMatrixOverride_ = false; }
	bool HasAnimation() const;
	void SetAnimationPlaying(bool isPlaying);
	bool GetAnimationPlaying() const { return isAnimationPlaying_; }
	/// <summary>アニメーションを終端から先頭へ戻すか設定します。</summary>
	void SetAnimationLooping(bool isLooping) { isAnimationLooping_ = isLooping; }
	bool GetAnimationLooping() const { return isAnimationLooping_; }
	void RestartAnimation();
	void ResetAnimationPoseToInitial();
	bool SetAnimation(const std::string& animationName, bool restart = true);
	const std::string& GetAnimationName() const { return activeAnimationName_; }
	const std::vector<std::string>& GetAnimationNames() const;
	float GetAnimationTime() const { return animationTime_; }
	float GetAnimationDuration() const { return animation_.duration; }
	/// <summary>
	/// 破棄時に必要な解放処理を行います。
	/// </summary>
	~Object3d();

	/// <summary>
	/// Cylinder を作成し、利用できる状態にします。
	/// </summary>
	/// <param name="radius">半径を指定します。</param>
	/// <param name="height">高さを指定します。</param>
	void CreateCylinder(float radius = 1.0f, float height = 2.0f, uint32_t subdivision = 16, bool createTopCap = true, bool createBottomCap = true);
	/// <summary>テクスチャ付き壁面などに使う、両面表示の板ポリゴンを作成します。</summary>
	void CreatePlane(float width = 2.0f, float height = 2.0f);
	/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
	void SetTexture(const std::string& textureFilePath);
	void SetModelTexture(const std::string& textureFilePath);
	/// <summary>共有Modelへ影響させず、このObject3dの描画時だけ使用するテクスチャを設定します。</summary>
	void SetModelTextureOverride(const std::string& textureFilePath);
	std::string GetModelTextureFilePath() const;

	const Vector3& GetTranslate() { return transform_.translate; };
	void SetTranslate(const Vector3& newTransform) { transform_.translate = newTransform; }
	const Vector3& GetRotate() { return transform_.rotate; };
	void SetRotate(const Vector3& newTransformRotate) { transform_.rotate = newTransformRotate; }
	const Vector3& GetScale() { return transform_.scale; };
	void SetScale(const Vector3& newTransformScale) { transform_.scale = newTransformScale; }
	void SetCamera(Camera* cmr) { camera_ = cmr; }
	/// <param name="color">色を指定します。</param>
	/// <param name="intensity">強度を指定します。</param>
	void SetDirectionalLight(const Vector4& color, const Vector3& direction, float intensity);
	/// <param name="color">色を指定します。</param>
	/// <param name="position">位置を指定します。</param>
	/// <param name="intensity">強度を指定します。</param>
	/// <param name="radius">半径を指定します。</param>
	void SetPointLight(const Vector4& color, const Vector3& position, float intensity, float radius, float decay);
	void SetEnvironmentMultiplier(float multiplier);
	void SetColor(const Vector4& color) {
		if (materialOverrideData_) materialOverrideData_->color = color;
		if (cylinderMaterialData_) cylinderMaterialData_->color = color;
	}
	void SetEmission(const Vector3& color, float intensity) {
		if (materialOverrideData_) {
			materialOverrideData_->emissiveColor = color;
			materialOverrideData_->emissiveIntensity = intensity;
		}
		if (cylinderMaterialData_) {
			cylinderMaterialData_->emissiveColor = color;
			cylinderMaterialData_->emissiveIntensity = intensity;
		}
	}
	/// <summary>指定ボーンへ、モデルのバインド姿勢へ加える回転オフセットを設定します。</summary>
	void SetJointRotationOffset(const std::string& jointName, const Quaternion& rotationOffset) {
		jointRotationOffsets_[jointName] = rotationOffset;
	}
	/// <summary>エディター用にボーン回転オフセットをオイラー角（ラジアン）で設定します。</summary>
	void SetJointRotationOffsetEuler(const std::string& jointName, const Vector3& rotation) {
		jointRotationOffsetEuler_[jointName] = rotation;
		const Quaternion x = MakeRotateAxisAngleQuaternion({1.0f, 0.0f, 0.0f}, rotation.x);
		const Quaternion y = MakeRotateAxisAngleQuaternion({0.0f, 1.0f, 0.0f}, rotation.y);
		const Quaternion z = MakeRotateAxisAngleQuaternion({0.0f, 0.0f, 1.0f}, rotation.z);
		jointRotationOffsets_[jointName] = Normalize(Multiply(Multiply(x, y), z));
	}
	Vector3 GetJointRotationOffsetEuler(const std::string& jointName) const {
		const auto iterator = jointRotationOffsetEuler_.find(jointName);
		return iterator != jointRotationOffsetEuler_.end() ? iterator->second : Vector3{};
	}
	/// <summary>登録済みのボーン回転オフセットをすべて解除します。</summary>
	void ClearJointRotationOffsets() {
		jointRotationOffsets_.clear();
		jointRotationOffsetEuler_.clear();
	}
	Vector3 GetEmissionColor() const {
		return materialOverrideData_ ? materialOverrideData_->emissiveColor : Vector3{0.0f, 0.0f, 0.0f};
	}
	float GetEmissionIntensity() const {
		return materialOverrideData_ ? materialOverrideData_->emissiveIntensity : 0.0f;
	}
	void SetLightingEnabled(bool enabled) {
		if (materialOverrideData_) materialOverrideData_->enableLighting = enabled ? 1 : 0;
		if (cylinderMaterialData_) cylinderMaterialData_->enableLighting = enabled ? 1 : 0;
	}
	bool GetLightingEnabled() const {
		return materialOverrideData_ && materialOverrideData_->enableLighting != 0;
	}
	void SetShadowEnabled(bool enabled) { isShadowEnabled_ = enabled; }
	bool GetShadowEnabled() const { return isShadowEnabled_; }
	Vector4 GetColor() const { return materialOverrideData_ ? materialOverrideData_->color : Vector4{1.0f, 1.0f, 1.0f, 1.0f}; }
	void IsPointLightSet(bool isSet) { isPointLightSet_ = isSet; }

	const Vector4 GetLightColor() const { return directionalLightData_ ? directionalLightData_->color : Vector4(0.0f, 0.0f, 0.0f, 1.0f); }
	const Vector3 GetLightDirection() const { return directionalLightData_ ? directionalLightData_->direction : Vector3(0.0f, -1.0f, 0.0f); }
	const float GetLightIntensity() const { return directionalLightData_ ? directionalLightData_->intensity : 0.0f; }
	const Vector4 GetPointLightColor() const { return pointLightData_ ? pointLightData_->color : Vector4(0.0f, 0.0f, 0.0f, 1.0f); }
	const Vector3 GetPointLightPosition() const { return pointLightData_ ? pointLightData_->position : Vector3(0.0f, 0.0f, 0.0f); }
	const float GetPointLightIntensity() const { return pointLightData_ ? pointLightData_->intensity : 0.0f; }
	const float GetPointLightRadius() const { return pointLightData_ ? pointLightData_->radius : 0.0f; }
	const float GetPointLightDecay() const { return pointLightData_ ? pointLightData_->decay : 0.0f; }
	const bool GetIsPointLightSet() const { return isPointLightSet_; }
	const float GetEnvironmentMultiplier() const { return environmentMultiplier_; }
	/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
	void SetEnvironmentMap(const std::string& textureFilePath);

private:
	void CreatePrimitiveMesh(const std::vector<VertexData>& vertices, const std::vector<uint32_t>& indices);
	void UpdateState(bool advanceAnimation);
	DirectXCommon* dxCommon_ = nullptr;
	struct CameraForGPU {
		Vector3 worldPosition;
		float environmentMultiplier;
		// 既存のカメラCBへ共通GPU型を埋め込み、HLSL上の平坦なフィールド配置を維持します。
		AerialPerspectiveGpuData atmosphere;
	};
	static_assert(sizeof(CameraForGPU) == 48, "CameraForGPU must match the HLSL constant-buffer layout.");
	static_assert(offsetof(CameraForGPU, atmosphere) == 16,
		"Object3d atmosphere fields must start at the HLSL cbuffer offset.");
	CameraForGPU* cameraData_ = nullptr;
	/// <summary>
	/// SkinningPaletteResource を作成し、利用できる状態にします。
	/// </summary>
	void CreateSkinningPaletteResource(uint32_t paletteCount);
	void UpdateSkinningPaletteResource();

	TransformationMatrix* transformationMatrix_ = nullptr;
	struct DirectionalLight {
		Vector4 color;
		Vector3 direction;
		float intensity;
	};
	DirectionalLight* directionalLightData_ = nullptr;
	PointLight* pointLightData_ = nullptr;

	// 頻繁に生成される敵・弾ごとのCommittedResource作成を1回にまとめます。
	// Root CBVの開始アドレスは256バイト境界である必要があるため、各領域を固定間隔で配置します。
	static constexpr size_t kConstantBufferStride = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
	static constexpr size_t kWvpOffset = kConstantBufferStride * 0;
	static constexpr size_t kLightOffset = kConstantBufferStride * 1;
	static constexpr size_t kCameraOffset = kConstantBufferStride * 2;
	static constexpr size_t kPointLightOffset = kConstantBufferStride * 3;
	static constexpr size_t kMaterialOffset = kConstantBufferStride * 4;
	static constexpr size_t kShadowMapWvpOffset = kConstantBufferStride * 5;
	static constexpr size_t kIdentitySkinningOffset = kConstantBufferStride * 6;
	static constexpr size_t kCombinedBufferSize = kConstantBufferStride * 7;
	Microsoft::WRL::ComPtr<ID3D12Resource> combinedBufferResource_;
	uint8_t* combinedBufferData_ = nullptr;
	void CreateCombinedBufferResource();
	D3D12_GPU_VIRTUAL_ADDRESS GetCombinedGpuAddress(size_t offset) const;

	Microsoft::WRL::ComPtr<ID3D12Resource> cylinderVertexResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> cylinderIndexResource_;
	D3D12_VERTEX_BUFFER_VIEW cylinderVertexBufferView_{};
	D3D12_INDEX_BUFFER_VIEW cylinderIndexBufferView_{};
	uint32_t cylinderIndexCount_ = 0;

	D3D12_GPU_DESCRIPTOR_HANDLE cylinderTextureHandle_{};
	bool isCylinderTextureSet_ = false;

	struct MaterialData {
		Vector4 color;
		int32_t enableLighting;
		float padding[3];
		Matrix4x4 uvTransform;
		float shininess;
		float padding2[3];
		Vector3 emissiveColor;
		float emissiveIntensity;
	};
	Microsoft::WRL::ComPtr<ID3D12Resource> cylinderMaterialResource_;
	MaterialData* cylinderMaterialData_ = nullptr;
	MaterialData* materialOverrideData_ = nullptr;
	// 既存の平面影と値を共有しない、シャドウマップ専用の変換バッファです。
	TransformationMatrix* shadowMapTransformationMatrix_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> skinningPaletteResource_;
	Matrix4x4* skinningPaletteData_ = nullptr;
	uint32_t skinningPaletteCapacity_ = 0;
	std::vector<Matrix4x4> skinningPalette_;
	// ボーンへ装備を接続する場合など、親子変換を外部で合成した結果を保持する。
	Matrix4x4 worldMatrixOverride_ = MakeIdentity4x4();
	bool hasWorldMatrixOverride_ = false;

	Model* model_ = nullptr;
	// 同じModelを使う別オブジェクトの見た目を変えずに、個別の色表現を行うための上書きパス。
	std::string modelTextureOverridePath_;
	bool isPointLightSet_ = false;
	float environmentMultiplier_ = 1.0f;

	EulerTransform transform_ = {
	    {1.0f, 1.0f, 1.0f},
	    {0.0f, 0.0f, 0.0f},
	    {0.0f, 0.0f, 0.0f}
	};
	Camera* camera_ = nullptr;
	std::string envMapTexturePath_ = "Resources/3d/Stage/rostock_laage_airport_4k.dds";
	float animationTime_ = 0.0f;
	float animationBlendWeight_ = 1.0f;
	float animationBlendSpeed_ = 0.12f;
	Animation animation_;
	std::string activeAnimationName_;
	Skeleton skeleton_;
	bool hasSkeleton_ = false;
	bool isDrawSkeleton_ = false;
	bool isAnimationPlaying_ = true;
	bool isAnimationLooping_ = true;
	bool useInitialSkinningPose_ = false;
	/// <summary>アニメーション適用後に合成する演出用ボーン回転です。</summary>
	std::map<std::string, Quaternion> jointRotationOffsets_;
	std::map<std::string, Vector3> jointRotationOffsetEuler_;
	bool isShadowEnabled_ = true;
	float shadowAlpha_ = 0.35f;
};

} // namespace SVEngine
