#pragma once
#include "Vector.h"
#include "Matrix.h"
#include "camera/Camera.h"
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>
#include"RenderTypes.h"

namespace SVEngine {

class LineDrawer {
public:
    /// <summary>
    /// 共有インスタンスを取得します。
    /// </summary>
    static LineDrawer* GetInstance();

    /// <summary>
    /// 必要なリソースを準備し、オブジェクトを初期化します。
    /// </summary>
    void Initialize();
    /// <summary>
    /// 確保したリソースを解放し、終了処理を行います。
    /// </summary>
    void Finalize();

    /// <param name="color">色を指定します。</param>
    void DrawLine(const Vector3& p1, const Vector3& p2, const Vector4& color, bool ignoreDepth = false);

    /// <summary>深度テスト付きの塗りつぶし三角形を次の描画に追加します。</summary>
    void DrawFilledTriangle(const Vector3& p1, const Vector3& p2, const Vector3& p3, const Vector4& color);

    /// <summary>
    /// 現在の状態をもとに描画処理を行います。
    /// </summary>
    /// <param name="camera">描画や座標変換に使用するカメラを指定します。</param>
    /// <param name="blendMode">描画時に使用するブレンドモードを指定します。</param>
    void Draw(Camera* camera, uint32_t blendMode = kBlendModeNormal);

private:
    LineDrawer() = default;
    ~LineDrawer() = default;

    struct VertexLine {
        Vector3 pos;
        Vector4 color;
    };

    static const uint32_t kMaxLineCount = 4096;
    static constexpr uint32_t kTriangleVertexOffset = kMaxLineCount * 4;
    static constexpr uint32_t kMaxTriangleCount = 64;

    Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
    VertexLine* vertexData_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12Resource> constantBuffer_;
    Matrix4x4* constantData_ = nullptr;

    uint32_t currentLineCount_ = 0;
    uint32_t currentIgnoreDepthLineCount_ = 0;
    uint32_t currentTriangleCount_ = 0;
};

} // namespace SVEngine
