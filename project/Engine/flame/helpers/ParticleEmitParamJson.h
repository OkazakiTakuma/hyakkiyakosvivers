#pragma once

#include "helpers/SceneJsonUtility.h"
#include "RenderTypes.h"

namespace SVEngine {

/// <summary>ParticleEmitParamの全フィールドを一元的にJSON変換します。</summary>
namespace particleEmitParamJson {

inline nlohmann::json ToJson(const ParticleEmitParam& param) {
	nlohmann::json json;
	json["count"] = param.count;
	json["lifeTime"] = param.lifeTime;
	json["scale"] = sceneJsonUtility::Vector3ToJson(param.scale);
	json["endScale"] = sceneJsonUtility::Vector3ToJson(param.endScale);
	json["baseVelocity"] = sceneJsonUtility::Vector3ToJson(param.baseVelocity);
	json["randomVelocityRange"] = sceneJsonUtility::Vector3ToJson(param.randomVelocityRange);
	json["acceleration"] = sceneJsonUtility::Vector3ToJson(param.acceleration);
	json["randomPositionRange"] = sceneJsonUtility::Vector3ToJson(param.randomPositionRange);
	json["baseRotate"] = sceneJsonUtility::Vector3ToJson(param.baseRotate);
	json["isRandomRotate"] = param.isRandomRotate;
	json["randomRotateRange"] = sceneJsonUtility::Vector3ToJson(param.randomRotateRange);
	json["color"] = sceneJsonUtility::Vector4ToJson(param.color);
	json["endColor"] = sceneJsonUtility::Vector4ToJson(param.endColor);
	json["randomScaleRange"] = sceneJsonUtility::Vector3ToJson(param.randomScaleRange);
	json["isBillboard"] = param.isBillboard;
	json["isVortex"] = param.isVortex;
	json["vortexAngularSpeed"] = param.vortexAngularSpeed;
	json["vortexBaseRadius"] = param.vortexBaseRadius;
	json["vortexTopRadius"] = param.vortexTopRadius;
	json["vortexHeight"] = param.vortexHeight;
	return json;
}

inline ParticleEmitParam FromJson(const nlohmann::json& json, const ParticleEmitParam& fallback) {
	// 欠けたフィールドは既存値を維持し、古いシーン・プリセットとの互換性を保つ。
	ParticleEmitParam param = fallback;
	if (!json.is_object()) return param;
	param.count = json.value("count", param.count);
	param.lifeTime = json.value("lifeTime", param.lifeTime);
	param.scale = sceneJsonUtility::JsonToVector3(json.value("scale", nlohmann::json::array()), param.scale);
	param.endScale = sceneJsonUtility::JsonToVector3(json.value("endScale", nlohmann::json::array()), param.endScale);
	param.baseVelocity = sceneJsonUtility::JsonToVector3(json.value("baseVelocity", nlohmann::json::array()), param.baseVelocity);
	param.randomVelocityRange = sceneJsonUtility::JsonToVector3(json.value("randomVelocityRange", nlohmann::json::array()), param.randomVelocityRange);
	param.acceleration = sceneJsonUtility::JsonToVector3(json.value("acceleration", nlohmann::json::array()), param.acceleration);
	param.randomPositionRange = sceneJsonUtility::JsonToVector3(json.value("randomPositionRange", nlohmann::json::array()), param.randomPositionRange);
	param.baseRotate = sceneJsonUtility::JsonToVector3(json.value("baseRotate", nlohmann::json::array()), param.baseRotate);
	param.isRandomRotate = json.value("isRandomRotate", param.isRandomRotate);
	param.randomRotateRange = sceneJsonUtility::JsonToVector3(json.value("randomRotateRange", nlohmann::json::array()), param.randomRotateRange);
	param.color = sceneJsonUtility::JsonToVector4(json.value("color", nlohmann::json::array()), param.color);
	param.endColor = sceneJsonUtility::JsonToVector4(json.value("endColor", nlohmann::json::array()), param.endColor);
	param.randomScaleRange = sceneJsonUtility::JsonToVector3(json.value("randomScaleRange", nlohmann::json::array()), param.randomScaleRange);
	param.isBillboard = json.value("isBillboard", param.isBillboard);
	param.isVortex = json.value("isVortex", param.isVortex);
	param.vortexAngularSpeed = json.value("vortexAngularSpeed", param.vortexAngularSpeed);
	param.vortexBaseRadius = json.value("vortexBaseRadius", param.vortexBaseRadius);
	param.vortexTopRadius = json.value("vortexTopRadius", param.vortexTopRadius);
	param.vortexHeight = json.value("vortexHeight", param.vortexHeight);
	return param;
}

} // namespace particleEmitParamJson

} // namespace SVEngine
