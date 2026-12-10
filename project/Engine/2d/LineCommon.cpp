#include <cstdint>
#include "LineCommon.h"
#include "PipelineStateUtility.h"

#include "Logger.h"

#include <cassert>

namespace SVEngine {

using namespace logger;

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
LineCommon* LineCommon::GetInstance() {
	static LineCommon sInstance;
	return &sInstance;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="dxCommon">DirectX 共通処理へアクセスするための参照を指定します。</param>
void LineCommon::Initialize(DirectXCommon* dxCommon) {
	assert(dxCommon);
	dxCommon_ = dxCommon;
	CreatePipelineState();
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void LineCommon::Finalize() {
	rootSignature_.Reset();
	filledTrianglePipelineState_.Reset();
	for (auto& depthPipelineStates : graphicsPipelineStates_) {
		for (auto& pso : depthPipelineStates) {
			pso.Reset();
		}
	}
	dxCommon_ = nullptr;
}

/// <param name="blendMode">描画時に使用するブレンドモードを指定します。</param>
void LineCommon::SetDraw(uint32_t blendMode, bool ignoreDepth) {
	assert(dxCommon_);
	assert(blendMode < kCountOfBlendMode);

	auto commandList = dxCommon_->GetCommandList();
	commandList->SetPipelineState(graphicsPipelineStates_[ignoreDepth ? 1 : 0][blendMode].Get());
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
}

void LineCommon::SetDrawFilledTriangles() {
	auto commandList = dxCommon_->GetCommandList();
	commandList->SetPipelineState(filledTrianglePipelineState_.Get());
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

/// <summary>
/// RootSignature を作成し、利用できる状態にします。
/// </summary>
void LineCommon::CreateRootSignature() {
	D3D12_ROOT_PARAMETER rootParameters[1] = {};
	rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParameters[0].Descriptor.ShaderRegister = 0;

	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
	descriptionRootSignature.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
	descriptionRootSignature.pParameters = rootParameters;
	descriptionRootSignature.NumParameters = _countof(rootParameters);

	rootSignature_ = pipelineStateUtility::CreateRootSignature(dxCommon_->GetDevice().Get(), descriptionRootSignature);
}

/// <summary>
/// PipelineState を作成し、利用できる状態にします。
/// </summary>
void LineCommon::CreatePipelineState() {
	CreateRootSignature();

	D3D12_INPUT_ELEMENT_DESC inputElementDescs[2] = {};
	inputElementDescs[0].SemanticName = "POSITION";
	inputElementDescs[0].Format = DXGI_FORMAT_R32G32B32_FLOAT;
	inputElementDescs[0].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;

	inputElementDescs[1].SemanticName = "COLOR";
	inputElementDescs[1].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
	inputElementDescs[1].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;

	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc{};
	inputLayoutDesc.pInputElementDescs = inputElementDescs;
	inputLayoutDesc.NumElements = _countof(inputElementDescs);

	const D3D12_RASTERIZER_DESC rasterizerDesc = pipelineStateUtility::MakeRasterizerDesc(D3D12_CULL_MODE_NONE);

	auto vertexShaderBlob = dxCommon_->CompileShader(L"Resources/Shader/Line.VS.hlsl", L"vs_6_0");
	auto pixelShaderBlob = dxCommon_->CompileShader(L"Resources/Shader/Line.PS.hlsl", L"ps_6_0");
	assert(vertexShaderBlob != nullptr);
	assert(pixelShaderBlob != nullptr);

	for (int32_t depthMode = 0; depthMode < 2; ++depthMode) {
	for (int32_t i = 0; i < kBlendModeCount; ++i) {
		const D3D12_BLEND_DESC blendDesc =
			pipelineStateUtility::MakeBlendDesc(static_cast<BlendMode>(i));

		const D3D12_DEPTH_STENCIL_DESC depthStencilDesc = pipelineStateUtility::MakeDepthStencilDesc(
		    depthMode == 0, D3D12_DEPTH_WRITE_MASK_ZERO);

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = rootSignature_.Get();
		psoDesc.InputLayout = inputLayoutDesc;
		psoDesc.BlendState = blendDesc;
		psoDesc.RasterizerState = rasterizerDesc;
		psoDesc.VS = { vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize() };
		psoDesc.PS = { pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize() };
		psoDesc.DepthStencilState = depthStencilDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT;
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		HRESULT hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(
			&psoDesc,
			IID_PPV_ARGS(&graphicsPipelineStates_[depthMode][i])
		);
		assert(SUCCEEDED(hr));
		if (depthMode == 0 && i == kBlendModeNormal) {
			// 足元マーカーなどのベタ塗りも、深度テスト付き・深度書き込みなしで描く。
			psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
			hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(
				&psoDesc, IID_PPV_ARGS(filledTrianglePipelineState_.ReleaseAndGetAddressOf()));
			assert(SUCCEEDED(hr));
		}
	}
	}
}

} // namespace SVEngine
