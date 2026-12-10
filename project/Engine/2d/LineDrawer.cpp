#include "LineDrawer.h"
#include "LineCommon.h"
#include <cassert>

namespace SVEngine {

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
LineDrawer* LineDrawer::GetInstance() {
    static LineDrawer sInstance;
    return &sInstance;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void LineDrawer::Initialize() {
    DirectXCommon* dxCommon = LineCommon::GetInstance()->GetDxCommon();
    assert(dxCommon);

    constexpr uint32_t kVertexCapacity = kTriangleVertexOffset + kMaxTriangleCount * 3;
    vertexResource_ = dxCommon->CreateBufferResource(sizeof(VertexLine) * kVertexCapacity);
    vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = sizeof(VertexLine) * kVertexCapacity;
    vertexBufferView_.StrideInBytes = sizeof(VertexLine);
    vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

    constantBuffer_ = dxCommon->CreateBufferResource(sizeof(Matrix4x4));
    constantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&constantData_));
}

/// <param name="color">色を指定します。</param>
void LineDrawer::DrawLine(const Vector3& p1, const Vector3& p2, const Vector4& color, bool ignoreDepth) {
    uint32_t& lineCount = ignoreDepth ? currentIgnoreDepthLineCount_ : currentLineCount_;
    if (lineCount >= kMaxLineCount) return;

    const uint32_t queueOffset = ignoreDepth ? kMaxLineCount * 2 : 0;
    uint32_t index = queueOffset + lineCount * 2;
    // 蟋狗せ
    vertexData_[index].pos = p1;
    vertexData_[index].color = color;
    vertexData_[index + 1].pos = p2;
    vertexData_[index + 1].color = color;

    lineCount++;
}

void LineDrawer::DrawFilledTriangle(const Vector3& p1, const Vector3& p2, const Vector3& p3, const Vector4& color) {
    if (currentTriangleCount_ >= kMaxTriangleCount) return;

    const uint32_t index = kTriangleVertexOffset + currentTriangleCount_ * 3;
    vertexData_[index] = {p1, color};
    vertexData_[index + 1] = {p2, color};
    vertexData_[index + 2] = {p3, color};
    ++currentTriangleCount_;
}

/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
/// <param name="camera">描画や座標変換に使用するカメラを指定します。</param>
/// <param name="blendMode">描画時に使用するブレンドモードを指定します。</param>
void LineDrawer::Draw(Camera* camera, uint32_t blendMode) {
    if (currentLineCount_ == 0 && currentIgnoreDepthLineCount_ == 0 && currentTriangleCount_ == 0) return;

    *constantData_ = camera->GetViewProjectionMatrix();

    auto commandList = LineCommon::GetInstance()->GetDxCommon()->GetCommandList();

    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    if (currentLineCount_ > 0) {
        LineCommon::GetInstance()->SetDraw(blendMode, false);
        commandList->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());
        commandList->DrawInstanced(currentLineCount_ * 2, 1, 0, 0);
    }

    if (currentIgnoreDepthLineCount_ > 0) {
        LineCommon::GetInstance()->SetDraw(blendMode, true);
        commandList->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());
        commandList->DrawInstanced(currentIgnoreDepthLineCount_ * 2, 1, kMaxLineCount * 2, 0);
    }

    if (currentTriangleCount_ > 0) {
        LineCommon::GetInstance()->SetDrawFilledTriangles();
        commandList->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());
        commandList->DrawInstanced(currentTriangleCount_ * 3, 1, kTriangleVertexOffset, 0);
    }

    currentLineCount_ = 0;
    currentIgnoreDepthLineCount_ = 0;
    currentTriangleCount_ = 0;
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void LineDrawer::Finalize() {
    if (vertexResource_) vertexResource_->Unmap(0, nullptr);
    if (constantBuffer_) constantBuffer_->Unmap(0, nullptr);
}

} // namespace SVEngine
