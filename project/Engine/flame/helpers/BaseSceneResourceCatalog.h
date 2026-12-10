#pragma once

#include "../../2d/TextureManager.h"
#include "../../3d/model/Model.h"
#include "../../3d/model/ModelManager.h"
#include "../../base/StringUtility.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace SVEngine {

/// <summary>
/// BaseSceneエディターで選択可能なリソース一覧を構築します。
/// </summary>
namespace baseSceneResourceCatalog {

struct StageModelAsset {
	std::string resourcePath;
	std::string modelName;
	std::string modelDirectory;
};

inline std::string NormalizeResourcePath(const std::filesystem::path& path) {
	std::string result = stringUtility::PathToUtf8(path.lexically_normal());
	std::replace(result.begin(), result.end(), '\\', '/');
	return result;
}

/// <summary>Resources/3d/Stage 配下にある、配置可能な3Dモデルだけを列挙します。</summary>
inline std::vector<StageModelAsset> CollectStageModelAssets() {
	std::vector<StageModelAsset> assets;
	const std::filesystem::path resourceRoot = stringUtility::Utf8ToPath("Resources");
	const std::filesystem::path stageRoot = resourceRoot / "3d" / "Stage";
	std::error_code error;
	if (!std::filesystem::exists(stageRoot, error)) {
		return assets;
	}

	for (std::filesystem::recursive_directory_iterator it(
		stageRoot, std::filesystem::directory_options::skip_permission_denied, error), end;
		it != end; it.increment(error)) {
		if (error) {
			error.clear();
			continue;
		}
		if (!it->is_regular_file(error)) {
			continue;
		}
		std::string extension = stringUtility::PathToUtf8(it->path().extension());
		std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char value) {
			return static_cast<char>(std::tolower(value));
		});
		if (extension != ".obj" && extension != ".gltf" && extension != ".glb") {
			continue;
		}

		const std::filesystem::path relativeDirectory = it->path().parent_path().lexically_relative(resourceRoot);
		StageModelAsset asset;
		asset.resourcePath = NormalizeResourcePath(it->path());
		asset.modelName = stringUtility::PathToUtf8(it->path().filename());
		asset.modelDirectory = "/" + NormalizeResourcePath(relativeDirectory);
		assets.push_back(std::move(asset));
	}
	std::sort(assets.begin(), assets.end(), [](const StageModelAsset& left, const StageModelAsset& right) {
		return left.resourcePath < right.resourcePath;
	});
	return assets;
}

inline const StageModelAsset* FindStageModelAsset(
	const std::vector<StageModelAsset>& assets, const std::string& resourcePath) {
	const auto found = std::find_if(assets.begin(), assets.end(), [&](const StageModelAsset& asset) {
		return asset.resourcePath == resourcePath;
	});
	return found != assets.end() ? &*found : nullptr;
}

inline bool LoadStageModelAsset(const StageModelAsset& asset) {
	auto* models = ModelManager::GetInstance();
	models->LoadModel(asset.modelName, false, asset.modelDirectory, asset.resourcePath);
	const Model* model = models->FindModel(asset.resourcePath);
	return model && model->GetVertexCount() != 0;
}

inline std::vector<std::string> CollectResourceTexturePaths() {
	std::vector<std::string> paths = TextureManager::GetInstance()->GetLoadedTextureNames();
	const std::filesystem::path resourceRoot = stringUtility::Utf8ToPath("Resources");
	if (std::filesystem::exists(resourceRoot)) {
		for (const auto& entry : std::filesystem::recursive_directory_iterator(resourceRoot)) {
			if (!entry.is_regular_file()) {
				continue;
			}
			const std::string extension = stringUtility::PathToUtf8(entry.path().extension());
			if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".dds") {
				continue;
			}
			std::string path = stringUtility::PathToUtf8(entry.path());
			if (std::find(paths.begin(), paths.end(), path) == paths.end()) {
				paths.push_back(path);
			}
		}
	}
	std::sort(paths.begin(), paths.end());
	return paths;
}

inline std::vector<std::string> CollectResourceDdsTexturePaths() {
	std::vector<std::string> paths;
	for (const std::string& path : CollectResourceTexturePaths()) {
		if (stringUtility::Utf8ToPath(path).extension() == L".dds") {
			paths.push_back(path);
		}
	}
	return paths;
}

inline std::vector<std::string> CollectLoadedModelNames(bool isAnimation) {
	std::vector<std::string> result;
	const std::vector<std::string> loadedModels = ModelManager::GetInstance()->GetLoadedModelNames();
	for (const std::string& modelName : loadedModels) {
		Model* model = ModelManager::GetInstance()->FindModel(modelName);
		if (model && model->GetIsAnimation() == isAnimation) {
			result.push_back(modelName);
		}
	}
	return result;
}

inline std::vector<std::string> CollectAllLoadedModelNames() {
	std::vector<std::string> result = ModelManager::GetInstance()->GetLoadedModelNames();
	std::sort(result.begin(), result.end());
	return result;
}

inline std::vector<const char*> MakeLabelPointers(const std::vector<std::string>& labels) {
	std::vector<const char*> result;
	result.reserve(labels.size());
	for (const std::string& label : labels) {
		result.push_back(label.c_str());
	}
	return result;
}

} // namespace baseSceneResourceCatalog

} // namespace SVEngine
