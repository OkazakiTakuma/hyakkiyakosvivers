#include "GrassInstancingModel.h"

#include "InstancingModelCommon.h"
#include "GameTime.h"
#include "../object/Object3dCommon.h"

namespace SVEngine {

void GrassInstancingModel::Initialize(uint32_t maxInstanceCount) {
	// Instancing.VS.hlsl: 4 pairs of edge vertices plus the tip.
	InstancingModel::Initialize(maxInstanceCount, 1.45f, 9);

	auto* dxCommon = Object3dCommon::GetInstance()->GetDxCommon();
	instanceBuffer_ = dxCommon->CreateBufferResource(sizeof(GrassInstanceData) * maxInstanceCount);
	instanceBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&instanceData_));

	grassResource_ = dxCommon->CreateBufferResource(sizeof(GrassParameter));
	grassResource_->Map(0, nullptr, reinterpret_cast<void**>(&grassData_));
	grassData_->time = 0.0f;
	grassData_->windStrength = 0.08f;
	grassData_->windFrequency = 2.0f;
	grassData_->gustStrength = 0.045f;
	grassData_->interactors.fill({0.0f, 0.0f, 0.0f, 0.0f});
	grassData_->interactorCount = 0;
	grassData_->interactionStrength = 0.72f;
	grassData_->interactionDownward = 0.18f;
	grassData_->padding = 0.0f;
}

void GrassInstancingModel::ClearInteractors() {
	if (grassData_) grassData_->interactorCount = 0;
}

void GrassInstancingModel::AddInteractor(const Vector3& position, float radius) {
	if (!grassData_ || radius <= 0.0f || grassData_->interactorCount >= grassData_->interactors.size()) return;
	grassData_->interactors[grassData_->interactorCount++] = {position.x, position.y, position.z, radius};
}

GrassInstancingModel::~GrassInstancingModel() {
	if (instanceBuffer_) {
		instanceBuffer_->Unmap(0, nullptr);
	}
	if (grassResource_) {
		grassResource_->Unmap(0, nullptr);
	}
	instanceData_ = nullptr;
	grassData_ = nullptr;
}

void GrassInstancingModel::PrepareDraw(ID3D12GraphicsCommandList* commandList) {
	InstancingModelCommon::GetInstance()->SetDraw(writeDepth_);
	grassData_->time += GameTime::GetDeltaTime();
	commandList->SetGraphicsRootShaderResourceView(0, instanceBuffer_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(3, grassResource_->GetGPUVirtualAddress());
}

void GrassInstancingModel::WriteVisibleInstance(
	uint32_t index, const EulerTransform& transform, const Vector3& drawPosition) {
	instanceData_[index].position = drawPosition;
	instanceData_[index].scale = transform.scale.x;
	instanceData_[index].rotationY = transform.rotate.y;
	instanceData_[index].padding[0] = 0.0f;
	instanceData_[index].padding[1] = 0.0f;
	instanceData_[index].padding[2] = 0.0f;
}

} // namespace SVEngine
