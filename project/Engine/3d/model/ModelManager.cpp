#include "ModelManager.h"
#include "Model.h"
#include "ModelCommon.h"
#include <cassert>
#include <unordered_map>

namespace {

// Keep the model names used as keys by scene data and gameplay code.
const std::unordered_map<std::string, std::string> kBundledModelDirectories = {
		{"enemy_bomber.gltf", "/3d/Enemy/Bomber"},
		{"enemy_charger.gltf", "/3d/Enemy/Charger"},
		{"enemy_chaser.gltf", "/3d/Enemy/Chaser"},
		{"enemy_drop.obj", "/3d/Enemy/Drop"},
		{"enemy_shooter.gltf", "/3d/Enemy/Shooter"},
		{"grass.obj", "/3d/Stage/Terrain"},
		{"magatama.gltf", "/3d/Player/Magatama"},
		{"oonusa_handle.obj", "/3d/Player/Oonusa"},
		{"oonusa_shide.obj", "/3d/Player/Oonusa"},
		{"oonusa_tie.obj", "/3d/Player/Oonusa"},
		{"orbit_yinyang_base.obj", "/3d/Player/Orbit"},
		{"orbit_yinyang_dark.obj", "/3d/Player/Orbit"},
		{"ricochet_ofuda_mark.obj", "/3d/Player/Ricochet"},
		{"ricochet_ofuda_paper.obj", "/3d/Player/Ricochet"},
		{"sphere.obj", "/3d/Player/Sphere"},
};

}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="dxCommon">DirectX 共通処理へアクセスするための参照を指定します。</param>
void ModelManager::Initialize(DirectXCommon* dxCommon) {
	assert(dxCommon);
	if (!modelCommon) {
		modelCommon = std::make_unique<ModelCommon>();
	}
	modelCommon->Initialize(dxCommon);
}

void ModelManager::EnsureInitialized(DirectXCommon* dxCommon) {
	assert(dxCommon);
	if (!modelCommon || modelCommon->GetDxCommon() != dxCommon) {
		Initialize(dxCommon);
	}
}

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
ModelManager* ModelManager::GetInstance() {
	static ModelManager instance;
	return &instance;
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void ModelManager::Finalize() {
	models.clear();
	modelCommon.reset();
}

/// <summary>
/// Model を読み込み、内部データへ反映します。
/// </summary>
void ModelManager::LoadModel(const std::string& filePath, bool isAnimation, const std::string& directoryPath,
	const std::string& cacheKey) {
	const std::string& key = cacheKey.empty() ? filePath : cacheKey;
	if (models.contains(key)) {
		return;
	}
	std::unique_ptr<Model> model = std::make_unique<Model>();
	const auto bundledDirectory = kBundledModelDirectories.find(filePath);
	const std::string& modelDirectory = (directoryPath.empty() || directoryPath == "/") &&
			bundledDirectory != kBundledModelDirectories.end()
		? bundledDirectory->second
		: directoryPath;
	model->Initialize(modelCommon.get(), "Resources" + modelDirectory, filePath, isAnimation);
	models.emplace(key, std::move(model));
}

/// <summary>
/// Model を検索して取得します。
/// </summary>
Model* ModelManager::FindModel(const std::string& filePath) {
	const auto modelIt = models.find(filePath);
	return modelIt != models.end() ? modelIt->second.get() : nullptr;
}

std::vector<std::string> ModelManager::GetLoadedModelNames() const {
	std::vector<std::string> modelNames;
	modelNames.reserve(models.size());
	for (const auto& [name, model] : models) {
		modelNames.push_back(name);
	}
	return modelNames;
}
