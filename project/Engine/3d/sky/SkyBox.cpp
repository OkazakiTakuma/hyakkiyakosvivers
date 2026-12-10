#include "SkyBox.h"
#include "TextureManager.h"
#include <SrvManager.h>

namespace SVEngine {

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void SkyBox::Initialize(const std::string& filePath) {
	common_ = SkyBoxCommon::GetInstance();
	textureFilePath_ = filePath;
	TextureManager::GetInstance()->LoadTexture(textureFilePath_);

	CreateVertexData();
	CreateConstantBuffers();
	this->camera_ = common_->GetDefaultCamera();
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void SkyBox::Update() {
	if (!common_) {
		common_ = SkyBoxCommon::GetInstance();
	}
	if (!camera_ && common_) {
		camera_ = common_->GetDefaultCamera();
	}
	if (!camera_ || !transformData_) {
		return;
	}

    Vector3 scale = { 500.0f, 500.0f, 500.0f };
    Vector3 rotation = { 0.0f, 0.0f, 0.0f };
    Vector3 translation = { 0.0f, 0.0f, 0.0f };

    Matrix4x4 worldMatrix = MakeAffineMatrix(scale, rotation, translation);

    Matrix4x4 viewMatrix = camera_->GetViewMatrix();

    viewMatrix.m[3][0] = 0.0f;
    viewMatrix.m[3][1] = 0.0f;
    viewMatrix.m[3][2] = 0.0f;
    // ==================================================================

    Matrix4x4 viewProjectionMatrix = Multiply(viewMatrix, camera_->GetProjectionMatrix());

    transformData_->wvp = Multiply(worldMatrix, viewProjectionMatrix);
    transformData_->world = worldMatrix;
}
/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
void SkyBox::Draw() {
	if (!common_ || !vertexResource_ || !indexResource_ || !materialResource_ || !transformResource_ || textureFilePath_.empty()) {
		return;
	}

    common_->SetDraw();
    auto commandList = common_->GetDxCommon()->GetCommandList();

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvHeapComPtr = SrvManager::GetInstance()->GetDescriptorHeap();
    assert(srvHeapComPtr.Get() != nullptr && "Descriptor heap from SrvManager is null.");

    ID3D12DescriptorHeap* ppHeaps[] = { srvHeapComPtr.Get() };
    commandList->SetDescriptorHeaps(_countof(ppHeaps), ppHeaps);

    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);

    commandList->IASetIndexBuffer(&indexBufferView_);

    commandList->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(1, transformResource_->GetGPUVirtualAddress());

    D3D12_GPU_DESCRIPTOR_HANDLE srvHandle = TextureManager::GetInstance()->GetSRVHandleGPU(textureFilePath_);
    assert(srvHandle.ptr != 0 && "Texture GPU descriptor handle is invalid.");

    commandList->SetGraphicsRootDescriptorTable(2, srvHandle);

    commandList->DrawIndexedInstanced(36, 1, 0, 0, 0);
}
/// <summary>
/// VertexData を作成し、利用できる状態にします。
/// </summary>
void SkyBox::CreateVertexData() {
    const float kSize = 1.0f;
    VertexData vertices[] = {
        {{-kSize, -kSize, -kSize, 1.0f}},
        {{-kSize,  kSize, -kSize, 1.0f}},
        {{ kSize,  kSize, -kSize, 1.0f}},
        {{ kSize, -kSize, -kSize, 1.0f}},
        {{-kSize, -kSize,  kSize, 1.0f}},
        {{-kSize,  kSize,  kSize, 1.0f}},
        {{ kSize,  kSize,  kSize, 1.0f}},
        {{ kSize, -kSize,  kSize, 1.0f}},
    };
    uint32_t vertexCount = _countof(vertices);

    vertexResource_ = SkyBoxCommon::GetInstance()->GetDxCommon()->CreateBufferResource(sizeof(VertexData) * vertexCount);
    vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = sizeof(VertexData) * vertexCount;
    vertexBufferView_.StrideInBytes = sizeof(VertexData);

    VertexData* mappedVertexData = nullptr;
    vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedVertexData));
    std::memcpy(mappedVertexData, vertices, sizeof(VertexData) * vertexCount);

    uint16_t indices[] = {
        3, 2, 6, 3, 6, 7,
        4, 5, 1, 4, 1, 0,
        1, 5, 6, 1, 6, 2,
        4, 0, 3, 4, 3, 7,
        0, 1, 2, 0, 2, 3, // 謇句燕
        7, 6, 5, 7, 5, 4
    };
    uint32_t indexCount = _countof(indices);

    indexResource_ = SkyBoxCommon::GetInstance()->GetDxCommon()->CreateBufferResource(sizeof(uint16_t) * indexCount);

    indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
    indexBufferView_.SizeInBytes = sizeof(uint16_t) * indexCount;
    indexBufferView_.Format = DXGI_FORMAT_R16_UINT;

    uint16_t* mappedIndexData = nullptr;
    indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedIndexData));
    std::memcpy(mappedIndexData, indices, sizeof(uint16_t) * indexCount);
}

/// <summary>
/// ConstantBuffers を作成し、利用できる状態にします。
/// </summary>
void SkyBox::CreateConstantBuffers() {
    materialResource_ = SkyBoxCommon::GetInstance()->GetDxCommon()->CreateBufferResource(sizeof(Material));
    materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));

    materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
    materialData_->enableLighting = 0;
    materialData_->uvTransform = MakeIdentity4x4();
    materialData_->shininess = 1.0f;

    transformResource_ = SkyBoxCommon::GetInstance()->GetDxCommon()->CreateBufferResource(sizeof(TransformationMatrix));
    transformResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformData_));

    transformData_->wvp = MakeIdentity4x4();
    transformData_->world = MakeIdentity4x4();
    transformData_->worldInverseTranspose = MakeIdentity4x4();
}

} // namespace SVEngine
