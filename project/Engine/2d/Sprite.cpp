#include "Sprite.h"
#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WinApp.h"

namespace SVEngine {

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
void Sprite::Initialize(const std::string& textureFilePath) {
	SpriteCommon* common = SpriteCommon::GetInstance();
	if (common == nullptr) {
		assert(false && "SpriteCommon instance does not exist.");
	}

	DirectXCommon* dxCommon = common->GetDxCommon();
	if (dxCommon == nullptr) {
		assert(false && "SpriteCommon is not initialized. dxCommon is null.");
	}
	indexResource_ = dxCommon->CreateBufferResource(sizeof(uint32_t) * 6);
	assert(indexResource_ != nullptr);
	indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
	indexBufferView_.SizeInBytes = sizeof(uint32_t) * 6;
	indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
	indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData_));

	vertexResource_ = dxCommon->CreateBufferResource(sizeof(VertexData) * 4);
	assert(vertexResource_ != nullptr);
	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = sizeof(VertexData) * 4;
	vertexBufferView_.StrideInBytes = sizeof(VertexData);
	vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

	materialResource_ = dxCommon->CreateBufferResource(sizeof(Material));
	assert(materialResource_ != nullptr);
	materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
	materialData_->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	materialData_->enableLighting = false;
	materialData_->uvTransform = MakeIdentity4x4();

	transformationMatrixResource_ = dxCommon->CreateBufferResource(sizeof(TransformationMatrix));
	assert(transformationMatrixResource_ != nullptr);
	transformationMatrixResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformationMatrixData_));
	transformationMatrixData_->WVP = MakeIdentity4x4();
	transformationMatrixData_->world = MakeIdentity4x4();
	transformationMatrixData_->WorldInverseTranspose = MakeIdentity4x4();

	size_ = {640.0f, 360.0f};
	textureFilePath_ = textureFilePath;
	TextureManager::GetInstance()->LoadTexture(textureFilePath_);
	textureIndex_ = TextureManager::GetInstance()->GetTextureIndexByFilePath(textureFilePath);
	AdjustTextureSize();
}

/// <summary>
/// 使用するテクスチャを変更します。
/// </summary>
/// <param name="textureFilePath">使用するテクスチャのファイルパスを指定します。</param>
void Sprite::SetTexture(const std::string& textureFilePath) {
	textureFilePath_ = textureFilePath;
	TextureManager::GetInstance()->LoadTexture(textureFilePath_);
	textureIndex_ = TextureManager::GetInstance()->GetTextureIndexByFilePath(textureFilePath_);
	AdjustTextureSize();
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void Sprite::Update() {
	indexData_[0] = 0;
	indexData_[1] = 1;
	indexData_[2] = 2;
	indexData_[3] = 1;
	indexData_[4] = 3;
	indexData_[5] = 2;

	float left = 0.0f - anchorPoint_.x;
	float right = 1.0f - anchorPoint_.x;
	float top = 0.0f - anchorPoint_.y;
	float bottom = 1.0f - anchorPoint_.y;

	if (isFlipX_)
		std::swap(left, right);
	if (isFlipY_)
		std::swap(top, bottom);

	const DirectX::TexMetadata& metadata = TextureManager::GetInstance()->GetTextureMetadata(textureFilePath_);
	float uLeft = textureLeftTop_.x / static_cast<float>(metadata.width);
	float uRight = (textureLeftTop_.x + textureSize_.x) / static_cast<float>(metadata.width);
	float vTop = textureLeftTop_.y / static_cast<float>(metadata.height);
	float vBottom = (textureLeftTop_.y + textureSize_.y) / static_cast<float>(metadata.height);

	vertexData_[0].position = {left, bottom, 0.0f, 1.0f};
	vertexData_[0].texcoord = {uLeft, vBottom};
	vertexData_[1].position = {left, top, 0.0f, 1.0f};
	vertexData_[1].texcoord = {uLeft, vTop};
	vertexData_[2].position = {right, bottom, 0.0f, 1.0f};
	vertexData_[2].texcoord = {uRight, vBottom};
	vertexData_[3].position = {right, top, 0.0f, 1.0f};
	vertexData_[3].texcoord = {uRight, vTop};

	transform_.scale = {size_.x, size_.y, 1.0f};
	Matrix4x4 worldMatrix = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	Matrix4x4 viewMatrix = MakeIdentity4x4();
	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	const float screenWidth = dxCommon ? static_cast<float>(dxCommon->GetRenderWidth()) : static_cast<float>(WinApp::kClientWidth);
	const float screenHeight = dxCommon ? static_cast<float>(dxCommon->GetRenderHeight()) : static_cast<float>(WinApp::kClientHeight);
	Matrix4x4 projectionMatrix = MakeOrthographicMatrix(0.0f, 0.0f, screenWidth, screenHeight, 0.0f, 100.0f);
	transformationMatrixData_->WVP = Multiply(worldMatrix, Multiply(viewMatrix, projectionMatrix));
	transformationMatrixData_->world = worldMatrix;
	transformationMatrixData_->WorldInverseTranspose = worldMatrix;
	materialData_->uvTransform = MakeAffineMatrix(uvTransform_.scale, uvTransform_.rotate, uvTransform_.translate);

}

/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
void Sprite::Draw() {
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList = SpriteCommon::GetInstance()->GetDxCommon()->GetCommandList();


	commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
	commandList->IASetIndexBuffer(&indexBufferView_);
	commandList->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(1, transformationMatrixResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(3, TextureManager::GetInstance()->GetSRVHandleGPU(textureFilePath_));
	commandList->DrawIndexedInstanced(6, 1, 0, 0, 0);
}

/// <summary>
/// 破棄時に必要な解放処理を行います。
/// </summary>
Sprite::~Sprite() {
	if (indexResource_)
		indexResource_->Unmap(0, nullptr);
	if (vertexResource_)
		vertexResource_->Unmap(0, nullptr);
	if (materialResource_)
		materialResource_->Unmap(0, nullptr);
	if (transformationMatrixResource_)
		transformationMatrixResource_->Unmap(0, nullptr);

	indexResource_.Reset();
	vertexResource_.Reset();
	materialResource_.Reset();
	transformationMatrixResource_.Reset();
}

void Sprite::AdjustTextureSize() {
	const DirectX::TexMetadata& metadata = TextureManager::GetInstance()->GetTextureMetadata(textureFilePath_);
	textureSize_ = {static_cast<float>(metadata.width), static_cast<float>(metadata.height)};
	size_ = textureSize_;
}

} // namespace SVEngine
