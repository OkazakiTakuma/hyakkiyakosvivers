#include "LineDrawer.h"
#include "LineCommon.h"
#include <cassert>

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
LineDrawer* LineDrawer::GetInstance() {
    static LineDrawer instance;
    return &instance;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void LineDrawer::Initialize() {
    DirectXCommon* dxCommon = LineCommon::GetInstance()->GetDxCommon();
    assert(dxCommon);

    constexpr uint32_t vertexCapacity = kTriangleVertexOffset + kMaxTriangleCount * 3;
    vertexResource = dxCommon->CreateBufferResource(sizeof(VertexLine) * vertexCapacity);
    vertexBufferView.BufferLocation = vertexResource->GetGPUVirtualAddress();
    vertexBufferView.SizeInBytes = sizeof(VertexLine) * vertexCapacity;
    vertexBufferView.StrideInBytes = sizeof(VertexLine);
    vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));

    constBuffer = dxCommon->CreateBufferResource(sizeof(Matrix4x4));
    constBuffer->Map(0, nullptr, reinterpret_cast<void**>(&constData));
}

/// <param name="color">色を指定します。</param>
void LineDrawer::DrawLine(const Vector3& p1, const Vector3& p2, const Vector4& color, bool ignoreDepth) {
    uint32_t& lineCount = ignoreDepth ? currentIgnoreDepthLineCount_ : currentLineCount_;
    if (lineCount >= kMaxLineCount) return;

    const uint32_t queueOffset = ignoreDepth ? kMaxLineCount * 2 : 0;
    uint32_t index = queueOffset + lineCount * 2;
    // 蟋狗せ
    vertexData[index].pos = p1;
    vertexData[index].color = color;
    vertexData[index + 1].pos = p2;
    vertexData[index + 1].color = color;

    lineCount++;
}

void LineDrawer::DrawFilledTriangle(const Vector3& p1, const Vector3& p2, const Vector3& p3, const Vector4& color) {
    if (currentTriangleCount_ >= kMaxTriangleCount) return;

    const uint32_t index = kTriangleVertexOffset + currentTriangleCount_ * 3;
    vertexData[index] = {p1, color};
    vertexData[index + 1] = {p2, color};
    vertexData[index + 2] = {p3, color};
    ++currentTriangleCount_;
}

/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
/// <param name="camera">描画や座標変換に使用するカメラを指定します。</param>
/// <param name="blendMode">描画時に使用するブレンドモードを指定します。</param>
void LineDrawer::Draw(Camera* camera, uint32_t blendMode) {
    if (currentLineCount_ == 0 && currentIgnoreDepthLineCount_ == 0 && currentTriangleCount_ == 0) return;

    *constData = camera->GetViewProjectionMatrix();

    auto commandList = LineCommon::GetInstance()->GetDxCommon()->GetCommandList();

    commandList->IASetVertexBuffers(0, 1, &vertexBufferView);
    if (currentLineCount_ > 0) {
        LineCommon::GetInstance()->SetDraw(blendMode, false);
        commandList->SetGraphicsRootConstantBufferView(0, constBuffer->GetGPUVirtualAddress());
        commandList->DrawInstanced(currentLineCount_ * 2, 1, 0, 0);
    }

    if (currentIgnoreDepthLineCount_ > 0) {
        LineCommon::GetInstance()->SetDraw(blendMode, true);
        commandList->SetGraphicsRootConstantBufferView(0, constBuffer->GetGPUVirtualAddress());
        commandList->DrawInstanced(currentIgnoreDepthLineCount_ * 2, 1, kMaxLineCount * 2, 0);
    }

    if (currentTriangleCount_ > 0) {
        LineCommon::GetInstance()->SetDrawFilledTriangles();
        commandList->SetGraphicsRootConstantBufferView(0, constBuffer->GetGPUVirtualAddress());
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
    if (vertexResource) vertexResource->Unmap(0, nullptr);
    if (constBuffer) constBuffer->Unmap(0, nullptr);
}
