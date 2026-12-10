#pragma once
#include "../camera/Camera.h"
#include "SkyBoxCommon.h"
#include "RenderTypes.h"
#include <string>
#include <wrl.h>

namespace SVEngine {

class SkyBox {
public:
	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	void Initialize(const std::string& filePath);
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();
	/// <summary>
	/// 現在の状態をもとに描画処理を行います。
	/// </summary>
	void Draw();

private:
	/// <summary>
	/// VertexData を作成し、利用できる状態にします。
	/// </summary>
	void CreateVertexData();
	/// <summary>
	/// ConstantBuffers を作成し、利用できる状態にします。
	/// </summary>
	void CreateConstantBuffers();

	SkyBoxCommon* common_ = nullptr;
	std::string textureFilePath_;

	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
	D3D12_INDEX_BUFFER_VIEW indexBufferView_{};

	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
	Material* materialData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> transformResource_;
	TransformationMatrix* transformData_ = nullptr;
	Camera* camera_ = nullptr;
};

} // namespace SVEngine
