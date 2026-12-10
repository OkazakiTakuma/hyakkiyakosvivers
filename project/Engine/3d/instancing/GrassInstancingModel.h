#pragma once

#include "InstancingModel.h"
#include <array>

namespace SVEngine {

/// <summary>風で揺れる草を描画する、草専用のインスタンシングレンダラーです。</summary>
class GrassInstancingModel final : public InstancingModel {
public:
	static constexpr uint32_t kMaxInteractors = 16;
	void Initialize(uint32_t maxInstanceCount);
	~GrassInstancingModel() override;
	void SetDepthWriteEnabled(bool enabled) { writeDepth_ = enabled; }

	void SetWind(float strength, float frequency) {
		if (!grassData_) return;
		grassData_->windStrength = strength;
		grassData_->windFrequency = frequency;
	}
	/// <summary>草を押し分けるキャラクター位置を、このフレーム用に破棄します。</summary>
	void ClearInteractors();
	/// <summary>草を押し分けるキャラクターを追加します。上限を超えた分は無視します。</summary>
	void AddInteractor(const Vector3& position, float radius);

protected:
	void PrepareDraw(ID3D12GraphicsCommandList* commandList) override;
	void WriteVisibleInstance(
		uint32_t index, const EulerTransform& transform, const Vector3& drawPosition) override;

private:
	struct GrassInstanceData {
		Vector3 position;
		float scale;
		float rotationY;
		float padding[3];
	};
	static_assert(sizeof(GrassInstanceData) == 32, "GrassInstanceData must match the HLSL structured-buffer layout.");

	struct GrassParameter {
		float time;
		float windStrength;
		float windFrequency;
		float gustStrength;
		std::array<Vector4, kMaxInteractors> interactors;
		uint32_t interactorCount;
		float interactionStrength;
		float interactionDownward;
		float padding;
	};
	static_assert(sizeof(GrassParameter) == 288, "GrassParameter must match the HLSL constant-buffer layout.");

	Microsoft::WRL::ComPtr<ID3D12Resource> grassResource_;
	GrassParameter* grassData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> instanceBuffer_;
	GrassInstanceData* instanceData_ = nullptr;
	bool writeDepth_ = true;
};

} // namespace SVEngine
