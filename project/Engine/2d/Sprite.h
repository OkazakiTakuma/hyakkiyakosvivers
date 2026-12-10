#pragma once
#include "Matrix.h"
#include "Vector.h"
#include "RenderTypes.h"
#include <Windows.h>
#include <d3d12.h>
#include <string>
#include <wrl.h>

namespace SVEngine {

class Sprite {
public:
	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	/// <param name="textureFilePath">使用するテクスチャまたはモデルのファイルパスを指定します。</param>
	void Initialize(const std::string& textureFilePath);
	/// <summary>
	/// 使用するテクスチャを変更します。
	/// </summary>
	/// <param name="textureFilePath">使用するテクスチャのファイルパスを指定します。</param>
	void SetTexture(const std::string& textureFilePath);
	const std::string& GetTextureFilePath() const { return textureFilePath_; }
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();
	/// <summary>
	/// 現在の状態をもとに描画処理を行います。
	/// </summary>
	void Draw();

	const EulerTransform& GetTransform() { return transform_; };
	void SetTransform(const EulerTransform& newTransform) { transform_ = newTransform; }
	const EulerTransform& GetUVTransform() { return uvTransform_; }
	void SetUVTransform(const EulerTransform& newUVTransform) { uvTransform_ = newUVTransform; }
	const Vector4& GetColor() const { return materialData_->color; }
	void SetColor(const Vector4& newColor) { materialData_->color = newColor; }
	const Vector2 GetSize() const { return size_; }
	void SetSize(const Vector2& newSize) { size_ = newSize; }
	const Vector2& GetAnchorPoint() const { return anchorPoint_; }
	void SetAnchorPoint(const Vector2& newAnchorPoint) { anchorPoint_ = newAnchorPoint; }
	const bool GetIsFlipX() const { return isFlipX_; }
	void SetIsFlipX(bool flipX) { isFlipX_ = flipX; }
	const bool GetIsFlipY() const { return isFlipY_; }
	void SetIsFlipY(bool flipY) { isFlipY_ = flipY; }
	const Vector2& GetTextureLeftTop() const { return textureLeftTop_; }
	void SetTextureLeftTop(const Vector2& leftTop) { textureLeftTop_ = leftTop; }
	const Vector2& GetTextureSize() const { return textureSize_; }
	void SetTextureSize(const Vector2& size) { textureSize_ = size; }

	/// <summary>
	/// 破棄時に必要な解放処理を行います。
	/// </summary>
	~Sprite();

private:
	struct Material {
		Vector4 color;
		int32_t enableLighting;
		float padding[3];
		Matrix4x4 uvTransform;
	};

	

	std::string textureFilePath_;
	uint32_t* indexData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
	D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
	VertexData* vertexData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
	Material* materialData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> transformationMatrixResource_;

	EulerTransform transform_{
	    {1.0f, 1.0f, 1.0f},
        {0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f}
    };
	EulerTransform uvTransform_{
	    {1.0f, 1.0f, 1.0f},
        {0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f}
    };


	TransformationMatrix* transformationMatrixData_ = nullptr;
	Vector2 size_ = {0, 0};
	uint32_t textureIndex_ = 0;
	Vector2 anchorPoint_ = {0.0f, 0.0f};
	bool isFlipX_ = false;
	bool isFlipY_ = false;
	Vector2 textureLeftTop_ = {0.0f, 0.0f};
	Vector2 textureSize_ = {512.0f, 512.0f};

	void AdjustTextureSize();
};

} // namespace SVEngine
