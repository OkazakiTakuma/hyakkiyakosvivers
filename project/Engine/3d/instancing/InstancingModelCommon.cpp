#include "InstancingModelCommon.h"
#include "PipelineStateUtility.h"
#include <cassert>

namespace SVEngine {

using namespace logger;

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
InstancingModelCommon* InstancingModelCommon::GetInstance() {
    static InstancingModelCommon sInstance;
    return &sInstance;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="dxCommon">DirectX 共通処理へアクセスするための参照を指定します。</param>
void InstancingModelCommon::Initialize(DirectXCommon* dxCommon) {
    assert(dxCommon);
    dxCommon_ = dxCommon;

    CreateRootSignature();
    CreatePipelineState();
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void InstancingModelCommon::Finalize() {
    rootSignature_.Reset();
    pipelineState_.Reset();
    readOnlyDepthPipelineState_.Reset();
    dxCommon_ = nullptr;
}

void InstancingModelCommon::SetDraw(bool writeDepth) {
    auto commandList = dxCommon_->GetCommandList();
    commandList->SetPipelineState(writeDepth ? pipelineState_.Get() : readOnlyDepthPipelineState_.Get());
    // 1: 草が深度を書いた画素、2: 草の色だけを描いた画素。
    commandList->OMSetStencilRef(writeDepth ? 1 : 2);
    commandList->SetGraphicsRootSignature(rootSignature_.Get());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
}

/// <summary>
/// RootSignature を作成し、利用できる状態にします。
/// </summary>
void InstancingModelCommon::CreateRootSignature() {
    D3D12_ROOT_PARAMETER rootParameters[4] = {};
    rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
    rootParameters[0].Descriptor.ShaderRegister = 2;

    rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[1].Descriptor.ShaderRegister = 2;

    rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rootParameters[2].Descriptor.ShaderRegister = 3;

    rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
    rootParameters[3].Descriptor.ShaderRegister = 5;

    D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc{};
    rootSignatureDesc.pParameters = rootParameters;
    rootSignatureDesc.NumParameters = _countof(rootParameters);

    rootSignature_ = pipelineStateUtility::CreateRootSignature(
        dxCommon_->GetDevice().Get(), rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0);
}

/// <summary>
/// PipelineState を作成し、利用できる状態にします。
/// </summary>
void InstancingModelCommon::CreatePipelineState() {
    HRESULT hr;

    auto vertexShaderBlob = dxCommon_->CompileShader(L"Resources/Shader/Instancing.VS.hlsl", L"vs_6_0");
    auto pixelShaderBlob = dxCommon_->CompileShader(L"Resources/Shader/Grass.PS.hlsl", L"ps_6_0");

    assert(vertexShaderBlob != nullptr);
    assert(pixelShaderBlob != nullptr);

    const D3D12_BLEND_DESC blendDesc = pipelineStateUtility::MakeBlendDesc();
	// 薄い葉は裏側からも見えるようにする。
	const D3D12_RASTERIZER_DESC rasterizerDesc = pipelineStateUtility::MakeRasterizerDesc(D3D12_CULL_MODE_NONE);
    D3D12_DEPTH_STENCIL_DESC depthStencilDesc =
        pipelineStateUtility::MakeDepthStencilDesc(TRUE, D3D12_DEPTH_WRITE_MASK_ALL);
    depthStencilDesc.StencilEnable = TRUE;
    depthStencilDesc.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK;
    depthStencilDesc.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;
    depthStencilDesc.FrontFace = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
        D3D12_STENCIL_OP_REPLACE, D3D12_COMPARISON_FUNC_ALWAYS};
    depthStencilDesc.BackFace = depthStencilDesc.FrontFace;

    // パイプラインステート
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
    psoDesc.pRootSignature = rootSignature_.Get();
    psoDesc.BlendState = blendDesc;
    psoDesc.RasterizerState = rasterizerDesc;
    psoDesc.VS = { vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize() };
    psoDesc.PS = { pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize() };
    psoDesc.DepthStencilState = depthStencilDesc;
    psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT;
    psoDesc.SampleDesc.Count = 1;

    hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pipelineState_));
    assert(SUCCEEDED(hr));

    // ゲームプレイでは地形の深度で草を遮蔽し、後続の戦闘描画に草の深度を残さない。
    psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&readOnlyDepthPipelineState_));
    assert(SUCCEEDED(hr));
}

} // namespace SVEngine
