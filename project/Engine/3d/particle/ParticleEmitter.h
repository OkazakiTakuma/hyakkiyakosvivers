#pragma once
#include "RenderTypes.h"
#include <string>
#include <vector>
#pragma warning(push)
#pragma warning(disable: 26495)
#include <json.hpp>
#pragma warning(pop)

namespace SVEngine {

class ParticleManager;

class ParticleEmitter {
public:

	/// <summary>
	/// パーティクルを発生させます。
	/// </summary>
	void EmitLightning(const Vector3& targetPosition);

	ParticleEmitter();

	/// <param name="deltaTime">前フレームからの経過時間を指定します。</param>
	void Update(float deltaTime);

	void Emit();

	void SetGroupName(const std::string& name) { groupName_ = name; }
	void SetTranslate(const Vector3& translate) { transform_.translate = translate; }
	/// 発生周期を変更した直後に、変更前の経過時間による連続発生が起きないようタイマーも初期化します。
	void SetFrequency(float frequency) {
		frequency_ = frequency;
		frequencyTimer_ = 0.0f;
	}

	void SetEmitParam(const ParticleEmitParam& param) { emitParam_ = param; }
	void SetScale(const Vector3& scale) { emitParam_.scale = scale; }
	void SetBaseVelocity(const Vector3& velocity) { emitParam_.baseVelocity = velocity; }
	void SetRandomVelocityRange(const Vector3& range) { emitParam_.randomVelocityRange = range; }
	void SetRandomPositionRange(const Vector3& range) { emitParam_.randomPositionRange = range; }
	void SetLifeTime(float lifeTime) { emitParam_.lifeTime = lifeTime; }
	/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
	void SetTexture(const std::string& textureFilePath);
	void SetBaseRotate(const Vector3& baseRotate) { emitParam_.baseRotate = baseRotate; }
	void SetIsActive(bool isActive) { isActive_ = isActive; }
	void SetBlendMode(BlendMode mode) { blendMode_ = mode; }
	void SetParam(const ParticleEmitParam& param) { emitParam_ = param; }
	void SetMeshType(ParticleMeshType type) { meshType_ = type; }
	float GetFrequency() const { return frequency_; }
	Vector3 GetTranslate() const { return transform_.translate; }
	Vector3 GetScale() const { return emitParam_.scale; }
	Vector3 GetBaseVelocity() const { return emitParam_.baseVelocity; }
	Vector3 GetRandomVelocityRange() const { return emitParam_.randomVelocityRange; }
	Vector3 GetRandomPositionRange() const { return emitParam_.randomPositionRange; }
	float GetLifeTime() const { return emitParam_.lifeTime; }
	std::string GetTextureFilePath() const { return textureFilePath_; }
	Vector3 GetBaseRotate() const { return emitParam_.baseRotate; }
	bool GetIsRandomRotate() const { return emitParam_.isRandomRotate; }
	Vector3 GetRandomRotateRange() const { return emitParam_.randomRotateRange; }
	Vector4 GetColor() const { return emitParam_.color; }
	Vector3 GetRandomScaleRange() const { return emitParam_.randomScaleRange; }
	uint32_t GetCount() const { return emitParam_.count; }
	bool GetIsBillboard() const { return emitParam_.isBillboard; }
	const ParticleEmitParam& GetParam() const { return emitParam_; }
	std::string GetGroupName() const { return groupName_; }
	bool GetIsActive() const { return isActive_; }
	BlendMode GetBlendMode() const { return blendMode_; }
	ParticleMeshType GetMeshType() const { return meshType_; }

	/// <summary>
	/// ToJson を保存します。
	/// </summary>
	void SaveToJson(const std::string& filePath = "Resources/Data/emit_status.json");
	/// <summary>
	/// FromJson を読み込み、内部データへ反映します。
	/// </summary>
	void LoadFromJson(const std::string& filePath = "Resources/Data/emit_status.json");

private:
	std::string groupName_;
	EulerTransform transform_;
	uint32_t count_;
	float frequency_;
	float frequencyTimer_;
	std::string textureFilePath_;
	bool isActive_;
	BlendMode blendMode_ = kBlendModeNormal;
	ParticleMeshType meshType_ = kMeshTypeQuad;
	struct LightningLine {
		Vector3 start;
		Vector3 end;
		Vector4 color;
		float lifeTime;
		float currentTime;
	};
	std::vector<LightningLine> lightningLines_;
	ParticleEmitParam emitParam_;
};

} // namespace SVEngine
