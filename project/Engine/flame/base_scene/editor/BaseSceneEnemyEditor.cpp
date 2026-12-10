#include <cstdint>
#include "base_scene/BaseScene.h"
#include "SceneManager.h"
#include "StringUtility.h"
#include "helpers/BaseSceneEditorGeometry.h"
#include "helpers/BaseSceneResourceCatalog.h"
#include "repositories/EnemyStatusRepository.h"
#include "repositories/EnemyWaveRepository.h"
#include "repositories/ParticlePresetRepository.h"
#include "repositories/PlayerStatusRepository.h"

#include <array>
#include <deque>
#include <unordered_map>

#ifdef USE_IMGUI
#include "../../../../../imgui/ImGuizmo.h"
#include "../../../../../imgui/imgui_internal.h"
#include <cctype>
#include <limits>
#endif
#include "base_scene/details/BaseSceneEditorDetails.h"

namespace SVEngine {

#ifdef USE_IMGUI
using namespace baseSceneEditorDetails;
using namespace baseSceneResourceCatalog;
#endif

#ifdef USE_IMGUI
namespace {

EnemyWave waveEditorDraft;

void DrawWaveSchedules(EnemySpawnPointComponent& spawnPoint) {
	if (!ImGui::CollapsingHeader("ウェーブ出現予定###Wave Schedules", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}
	const auto& library = enemyWaveRepository::CachedLibrary();
	auto schedules = spawnPoint.GetWaveSchedules();
	bool changed = false;
	ImGui::Text("経過時間：%.2f 秒", spawnPoint.GetElapsedTimeSeconds());
	ImGui::BeginDisabled(library.waves.empty());
	if (ImGui::Button("ウェーブ予定を追加")) {
		schedules.push_back({library.waves.begin()->first, 0.0f});
		changed = true;
	}
	ImGui::EndDisabled();
	if (library.waves.empty()) {
		ImGui::TextDisabled("先にウェーブエディターでウェーブを保存してください。");
	}
	int32_t removeIndex = -1;
	for (int32_t index = 0; index < static_cast<int32_t>(schedules.size()); ++index) {
		auto& schedule = schedules[index];
		ImGui::PushID(index);
		if (ImGui::BeginCombo("ウェーブ", schedule.waveName.c_str())) {
			for (const auto& [name, members] : library.waves) {
				if (ImGui::Selectable(name.c_str(), name == schedule.waveName)) {
					schedule.waveName = name;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		if (!library.waves.contains(schedule.waveName)) {
			ImGui::TextDisabled("保存済みウェーブが見つかりません。");
		}
		changed |= ImGui::DragFloat("出現時刻（秒）", &schedule.timeSeconds, 0.1f, 0.0f, 36000.0f);
		if (ImGui::SmallButton("ウェーブ予定を削除")) {
			removeIndex = index;
		}
		ImGui::PopID();
	}
	if (removeIndex >= 0) {
		schedules.erase(schedules.begin() + removeIndex);
		changed = true;
	}
	if (changed) {
		spawnPoint.SetWaveSchedules(std::move(schedules));
	}
}

std::optional<std::array<Vector3, 4>> GetWaveCameraFootprint(Camera* camera, const Entity* player) {
	if (!camera || !player) {
		return std::nullopt;
	}
	const Vector3 center = player->GetTransform().translate;
	const Matrix4x4 inverse = Inverse(camera->GetViewProjectionMatrix());
	constexpr std::array<Vector2, 4> kNdcCorners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
	std::array<Vector3, 4> footprint{};
	for (size_t index = 0; index < kNdcCorners.size(); ++index) {
		const auto& corner = kNdcCorners[index];
		const Vector3 nearPoint = Transformation({corner.x, corner.y, 0.0f}, inverse);
		const Vector3 farPoint = Transformation({corner.x, corner.y, 1.0f}, inverse);
		const Vector3 ray = farPoint - nearPoint;
		if (std::fabs(ray.y) <= mathConstants::kNormalizationEpsilon) {
			return std::nullopt;
		}
		const float t = (center.y - nearPoint.y) / ray.y;
		footprint[index] = nearPoint + t * ray - center;
		if (t < 0.0f || !std::isfinite(footprint[index].x) || !std::isfinite(footprint[index].z)) {
			return std::nullopt;
		}
	}
	return footprint;
}

struct WavePreview {
	std::optional<float> time;
	bool playing = false;
};

struct WaveUndoEntry {
	EnemyWave members;
	std::vector<bool> rangeSelection;
	std::array<char, 256> name;
	int32_t selected;
};

Vector3 GetWavePlacementDirection(const EnemyWaveMember& member) {
	if (member.motion.moveSeconds <= 0.0f) {
		return {};
	}
	switch (member.motion.type) {
	case EnemyWaveMotion::kTowardPlayer:
		return {-member.offset.x, 0.0f, -member.offset.z};
	case EnemyWaveMotion::kLinear:
		return GetEnemyWaveLinearDirection(member.motion.directionDegrees);
	case EnemyWaveMotion::kOrbitPlayer:
		// 実行時の周回式を開始位置で微分したXZ方向。
		return member.motion.orbitDegreesPerSecond * Vector3{member.offset.z, 0.0f, -member.offset.x};
	case EnemyWaveMotion::kStationary:
		return {};
	}
	return {};
}

void DrawWaveDirectionArrow(ImDrawList* draw, const ImVec2& point, const ImVec2& forward,
	float startDistance, float tipDistance, ImU32 color) {
	const ImVec2 start{point.x + forward.x * startDistance, point.y + forward.y * startDistance};
	const ImVec2 tip{point.x + forward.x * tipDistance, point.y + forward.y * tipDistance};
	const ImVec2 headBase{tip.x - forward.x * 8.0f, tip.y - forward.y * 8.0f};
	draw->AddLine(start, headBase, color, 2.0f);
	draw->AddTriangleFilled(tip,
		{headBase.x - forward.y * 4.0f, headBase.y + forward.x * 4.0f},
		{headBase.x + forward.y * 4.0f, headBase.y - forward.x * 4.0f}, color);
}

void DrawWavePreviewControls(WavePreview& preview, const EnemyWave& wave) {
	if (wave.empty()) {
		preview = {};
		ImGui::TextDisabled("敵を追加するとデモを再生できます。");
		return;
	}
	float duration = 0.0f;
	for (const auto& member : wave) {
		duration = (std::max)(duration, member.motion.despawnSeconds);
	}
	if (preview.time) {
		*preview.time = (std::min)(*preview.time + (preview.playing ? ImGui::GetIO().DeltaTime : 0.0f), duration);
		if (*preview.time >= duration) {
			preview.playing = false;
		}
	}

	if (ImGui::Button(preview.playing ? "デモを一時停止" : "デモを再生")) {
		if (!preview.playing && (!preview.time || *preview.time >= duration)) {
			preview.time = 0.0f;
		}
		preview.playing = !preview.playing;
	}
	if (preview.time) {
		ImGui::SameLine();
		if (ImGui::Button("最初に戻す")) {
			preview.time = 0.0f;
		}
		ImGui::SameLine();
		if (ImGui::Button("配置編集に戻る")) {
			preview = {};
			return;
		}
		if (ImGui::SliderFloat("再生位置（秒）", &*preview.time, 0.0f, duration, "%.2f", ImGuiSliderFlags_NoInput)) {
			preview.playing = false;
		}
	}
}

void DrawWavePlacement(EnemyWave& wave, int32_t& selected, std::vector<bool>& rangeSelection, float& halfRange,
	const std::optional<std::array<Vector3, 4>>& footprint, const WavePreview& preview, auto&& rememberEdit) {
	const float availableWidth = (std::max)(1.0f, ImGui::GetContentRegionAvail().x);
	const float gameAspect = ImGuiManager::GetInstance()->GetGameViewAspectRatio();
	const float aspect = gameAspect > 0.0f ? gameAspect : 16.0f / 9.0f;
	const float height = (std::min)(250.0f, availableWidth / aspect);
	const ImVec2 size{height * aspect, height};
	std::unordered_map<std::string, float> defaultSpeeds;
	const auto positionAt = [&](const EnemyWaveMember& member, float time) {
		const float moveTime = (std::min)(time, member.motion.moveSeconds);
		if (moveTime <= 0.0f) {
			return member.offset;
		}
		float speed = 0.0f;
		if (member.motion.type == EnemyWaveMotion::kTowardPlayer || member.motion.type == EnemyWaveMotion::kLinear) {
			if (member.stats) {
				speed = member.stats->speed;
			} else {
				auto [entry, added] = defaultSpeeds.try_emplace(member.enemyType, 0.0f);
				if (added) {
					entry->second = LoadEnemyStats(member.enemyType).speed;
				}
				speed = entry->second;
			}
		}
		const Vector3 center{};
		return AdvanceEnemyWaveMotion(member.motion, member.offset, member.offset, &center, speed, moveTime, moveTime);
	};
	ImGui::SetNextItemWidth(120.0f);
	ImGui::DragFloat("プレビュー範囲", &halfRange, 0.5f, 2.0f, 5000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
	if (availableWidth >= 395.0f) {
		ImGui::SameLine();
	}
	if (ImGui::Button("カメラ範囲と敵を画面に収める")) {
		halfRange = 2.0f;
		const auto include = [&](const Vector3& point) {
			const float extent = (std::max)(std::fabs(point.x) * size.y / size.x, std::fabs(point.z));
			halfRange = (std::max)(halfRange, extent * 1.15f);
		};
		if (footprint) {
			for (const auto& point : *footprint) {
				include(point);
			}
		}
		for (const auto& member : wave) {
			include(member.offset);
			if (preview.time && member.motion.type == EnemyWaveMotion::kLinear) {
				include(positionAt(member, member.motion.despawnSeconds));
			}
			if (preview.time && member.motion.type == EnemyWaveMotion::kOrbitPlayer && member.motion.moveSeconds > 0.0f) {
				const float radius = std::hypot(member.offset.x, member.offset.z);
				include({radius, 0.0f, radius});
			}
		}
	}
	ImGui::TextDisabled("%s", preview.time
		? "原点にプレイヤーを固定して、移動と時間切れの消滅を再生します。"
		: "マーカーをドラッグで移動。空白からドラッグ（または Shift＋ドラッグ）で範囲選択。");
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availableWidth - size.x) * 0.5f);
	const ImVec2 topLeft = ImGui::GetCursorScreenPos();
	const ImVec2 bottomRight{topLeft.x + size.x, topLeft.y + size.y};
	const ImVec2 origin{topLeft.x + size.x * 0.5f, topLeft.y + size.y * 0.5f};
	const float scale = size.y / (2.0f * halfRange);
	const auto toScreen = [&](const Vector3& point) {
		return ImVec2{origin.x + point.x * scale, origin.y - point.z * scale};
	};

	ImGui::InvisibleButton("##WavePlacement", size);
	static bool sDraggingMarker = false;
	static std::optional<ImVec2> sRangeStart;
	ImVec2 rangeMin{};
	ImVec2 rangeMax{};
	bool showRange = false;
	const auto inRange = [&](const ImVec2& point) {
		return point.x >= rangeMin.x && point.x <= rangeMax.x &&
			point.y >= rangeMin.y && point.y <= rangeMax.y;
	};
	if (preview.time) {
		sDraggingMarker = false;
		sRangeStart.reset();
	} else if (ImGui::IsItemActivated()) {
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const int32_t previousSelection = selected;
		int32_t hit = -1;
		float closest = 12.0f * 12.0f;
		if (!ImGui::GetIO().KeyShift) {
			for (int32_t index = 0; index < static_cast<int32_t>(wave.size()); ++index) {
				const auto point = toScreen(wave[index].offset);
				const float dx = point.x - mouse.x;
				const float dy = point.y - mouse.y;
				const float distance = dx * dx + dy * dy;
				if (distance < closest || (distance == closest && index == previousSelection)) {
					closest = distance;
					hit = index;
				}
			}
		}
		sDraggingMarker = hit >= 0;
		sRangeStart.reset();
		if (sDraggingMarker) {
			selected = hit;
		} else {
			sRangeStart = mouse;
		}
	} else if (ImGui::IsItemActive() && sDraggingMarker && selected >= 0) {
		const ImVec2 delta = ImGui::GetIO().MouseDelta;
		if (delta.x != 0.0f || delta.y != 0.0f) {
			rememberEdit(true);
			wave[selected].offset.x += delta.x / scale;
			wave[selected].offset.z -= delta.y / scale;
		}
	}
	if (sRangeStart && (ImGui::IsItemActive() || ImGui::IsItemDeactivated())) {
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const ImVec2 end{
			std::clamp(mouse.x, topLeft.x, bottomRight.x),
			std::clamp(mouse.y, topLeft.y, bottomRight.y)};
		rangeMin = {(std::min)(sRangeStart->x, end.x), (std::min)(sRangeStart->y, end.y)};
		rangeMax = {(std::max)(sRangeStart->x, end.x), (std::max)(sRangeStart->y, end.y)};
		const bool isBox = rangeMax.x - rangeMin.x >= 4.0f || rangeMax.y - rangeMin.y >= 4.0f;
		showRange = ImGui::IsItemActive() && isBox;
		if (ImGui::IsItemDeactivated()) {
			if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::IsMousePosValid()) {
				for (size_t index = 0; index < wave.size(); ++index) {
					rangeSelection[index] = isBox && inRange(toScreen(wave[index].offset));
				}
			}
			sRangeStart.reset();
		}
	}

	auto* draw = ImGui::GetWindowDrawList();
	draw->PushClipRect(topLeft, bottomRight, true);
	draw->AddRectFilled(topLeft, bottomRight, IM_COL32(22, 27, 36, 255));
	if (footprint) {
		std::array<ImVec2, 4> points{};
		for (size_t index = 0; index < points.size(); ++index) {
			points[index] = toScreen((*footprint)[index]);
		}
		draw->AddConvexPolyFilled(points.data(), 4, IM_COL32(21, 100, 135, 85));
		draw->AddPolyline(points.data(), 4, IM_COL32(88, 192, 231, 255), 2.0f, ImDrawFlags_Closed);
	}
	constexpr ImU32 kXAxisColor = IM_COL32(255, 132, 132, 220);
	constexpr ImU32 kZAxisColor = IM_COL32(152, 179, 255, 220);
	draw->AddLine({topLeft.x, origin.y}, {bottomRight.x, origin.y}, kXAxisColor);
	draw->AddLine({origin.x, topLeft.y}, {origin.x, bottomRight.y}, kZAxisColor);
	draw->AddText({bottomRight.x - ImGui::CalcTextSize("+X").x - 8.0f, origin.y + 4.0f}, kXAxisColor, "+X");
	draw->AddText({origin.x + 5.0f, topLeft.y + 44.0f}, kZAxisColor, "+Z");
	if (showRange) {
		draw->AddRectFilled(rangeMin, rangeMax, IM_COL32(110, 210, 255, 35));
		draw->AddRect(rangeMin, rangeMax, IM_COL32(110, 210, 255, 235));
	}
	for (int32_t index = 0; index < static_cast<int32_t>(wave.size()); ++index) {
		const auto& member = wave[index];
		if (preview.time && *preview.time >= member.motion.despawnSeconds) {
			continue;
		}
		const ImVec2 point = toScreen(preview.time ? positionAt(member, *preview.time) : member.offset);
		const bool inSelection = !preview.time && (showRange ? inRange(point) : rangeSelection[index]);
		const ImU32 color = index == selected ? IM_COL32(255, 194, 85, 255) : IM_COL32(240, 114, 123, 255);
		if (inSelection) {
			draw->AddCircle(point, 8.0f, IM_COL32(110, 210, 255, 255), 0, 2.0f);
		}
		const std::string label = std::to_string(index + 1);
		float labelX = point.x + 8.0f;
		if (member.motion.type == EnemyWaveMotion::kLinear &&
			(!preview.time || *preview.time < member.motion.moveSeconds)) {
			const Vector3 direction = GetEnemyWaveLinearDirection(member.motion.directionDegrees);
			const ImVec2 forward{direction.x, -direction.z};
			DrawWaveDirectionArrow(draw, point, forward, 0.0f, 30.0f, color);
			if (forward.x > 0.0f) {
				labelX = point.x - ImGui::CalcTextSize(label.c_str()).x - 8.0f;
			}
		}
		draw->AddCircleFilled(point, 5.0f, color);
		draw->AddText({labelX, point.y - 8.0f}, color, label.c_str());
	}
	draw->AddCircle(origin, 8.0f, IM_COL32_WHITE, 0, 2.0f);
	draw->AddText({topLeft.x + 8.0f, topLeft.y + 6.0f}, IM_COL32_WHITE, "プレイヤーの基準位置（X=0、Z=0）");
	draw->AddText({topLeft.x + 8.0f, topLeft.y + 24.0f}, IM_COL32(130, 209, 240, 255),
		footprint ? "プレイヤーの高さでのカメラ範囲" : "カメラ範囲を取得できません");
	draw->PopClipRect();
}

void DrawWaveRangeAlignment(EnemyWave& wave, const std::vector<bool>& rangeSelection,
	bool previewActive, auto&& rememberEdit) {
	const auto count = std::count(rangeSelection.begin(), rangeSelection.end(), true);
	const auto align = [&](float Vector3::* coordinate) {
		double sum = 0.0;
		std::optional<float> first;
		bool alreadyAligned = true;
		for (size_t index = 0; index < wave.size(); ++index) {
			if (!rangeSelection[index]) {
				continue;
			}
			const float value = wave[index].offset.*coordinate;
			sum += value;
			if (!first) {
				first = value;
			} else if (value != *first) {
				alreadyAligned = false;
			}
		}
		if (alreadyAligned) {
			return;
		}
		const float average = static_cast<float>(sum / static_cast<double>(count));
		rememberEdit(false);
		for (size_t index = 0; index < wave.size(); ++index) {
			if (rangeSelection[index]) {
				wave[index].offset.*coordinate = average;
			}
		}
	};

	ImGui::BeginDisabled(count < 2 || previewActive);
	if (ImGui::Button("X座標を平均にそろえる")) {
		align(&Vector3::x);
	}
	ImGui::SameLine();
	if (ImGui::Button("Z座標を平均にそろえる")) {
		align(&Vector3::z);
	}
	ImGui::EndDisabled();
}

std::string WaveMemberLabel(int32_t index, const EnemyWaveMember& member) {
	return std::to_string(index + 1) + ". " + member.enemyType;
}

void CopyWaveAbilityValues(EnemyStats& target, const EnemyStats& source) {
	// 能力値だけをコピーし、適用先のモデルと敵タイプ固有の設定を維持する。
	target.health = source.health;
	target.attack = source.attack;
	target.speed = source.speed;
	target.experience = source.experience;
	target.knockbackResistance = source.knockbackResistance;
	target.sizeScale = source.sizeScale;
	target.healthItemDropChance = source.healthItemDropChance;
	target.collectExperienceItemDropChance = source.collectExperienceItemDropChance;
	target.healthItemHealAmount = source.healthItemHealAmount;
	target.dropsBossUpgrade = source.dropsBossUpgrade;
}

void DrawWaveBulkEdit(EnemyWave& wave, int32_t sourceIndex, const std::vector<bool>& rangeSelection, auto&& rememberEdit) {
	static std::vector<bool> sTargets;
	static bool sAllEnemies = true;
	static bool sCopyType = false;
	static bool sCopyStats = true;
	static bool sCopyMovement = true;
	static bool sCopyMoveTime = true;
	static bool sCopyDespawnTime = true;
	static bool sCopyPiercing = true;
	static int32_t sAppliedCount = 0;

	ImGui::BeginDisabled(wave.size() < 2);
	if (ImGui::Button("設定を一括適用")) {
		sTargets = rangeSelection;
		sAllEnemies = std::none_of(sTargets.begin(), sTargets.end(), [](bool checked) { return checked; });
		sTargets[sourceIndex] = false;
		sAppliedCount = 0;
		ImGui::OpenPopup("敵の設定を一括適用");
	}
	ImGui::EndDisabled();
	const auto rangeCount = std::count(rangeSelection.begin(), rangeSelection.end(), true);
	if (rangeCount > 0) {
		ImGui::SameLine();
		ImGui::TextDisabled("範囲選択中 %d 体", static_cast<int32_t>(rangeCount));
	}
	if (!ImGui::BeginPopup("敵の設定を一括適用")) {
		return;
	}

	const auto& source = wave[sourceIndex];
	ImGui::Text("コピー元  %s", WaveMemberLabel(sourceIndex, source).c_str());
	ImGui::Checkbox("ほかの敵すべてに適用", &sAllEnemies);
	int32_t targetCount = static_cast<int32_t>(wave.size()) - 1;
	if (!sAllEnemies) {
		targetCount = 0;
		const float listHeight = ImGui::GetFrameHeightWithSpacing() *
			static_cast<float>((std::min)(static_cast<int32_t>(wave.size()) - 1, 6));
		if (ImGui::BeginChild("##BulkTargets", {320.0f, listHeight}, ImGuiChildFlags_Borders)) {
			for (int32_t index = 0; index < static_cast<int32_t>(wave.size()); ++index) {
				if (index == sourceIndex) {
					continue;
				}
				bool checked = sTargets[index];
				ImGui::Checkbox(WaveMemberLabel(index, wave[index]).c_str(), &checked);
				sTargets[index] = checked;
			}
		}
		ImGui::EndChild();
		for (int32_t index = 0; index < static_cast<int32_t>(wave.size()); ++index) {
			if (index != sourceIndex && sTargets[index]) {
				++targetCount;
			}
		}
	}

	ImGui::Separator();
	ImGui::Checkbox("敵の種類", &sCopyType);
	ImGui::Checkbox("能力値（HP・移動速度など）", &sCopyStats);
	ImGui::Checkbox("移動方式・方向・角速度", &sCopyMovement);
	ImGui::Checkbox("移動時間", &sCopyMoveTime);
	ImGui::Checkbox("消滅までの時間", &sCopyDespawnTime);
	ImGui::Checkbox("弾の貫通を阻止", &sCopyPiercing);
	ImGui::TextDisabled("初期位置と周回半径は各敵の設定を使用します。");
	const bool hasSettings = sCopyType || sCopyStats || sCopyMovement || sCopyMoveTime || sCopyDespawnTime || sCopyPiercing;
	ImGui::BeginDisabled(targetCount == 0 || !hasSettings);
	const std::string applyLabel = std::to_string(targetCount) + " 体に適用###ApplyWaveBulk";
	if (ImGui::Button(applyLabel.c_str())) {
		rememberEdit(false);
		EnemyStats sourceStats;
		if (sCopyStats) {
			sourceStats = source.stats ? *source.stats : LoadEnemyStats(source.enemyType);
		}
		for (int32_t index = 0; index < static_cast<int32_t>(wave.size()); ++index) {
			if (index == sourceIndex || (!sAllEnemies && !sTargets[index])) {
				continue;
			}
			auto& target = wave[index];
			if (sCopyType && target.enemyType != source.enemyType) {
				target.enemyType = source.enemyType;
				if (target.stats) {
					auto newTypeStats = LoadEnemyStats(target.enemyType);
					if (!sCopyStats) {
						CopyWaveAbilityValues(newTypeStats, *target.stats);
					}
					target.stats = std::move(newTypeStats);
				}
			}
			if (sCopyStats) {
				if (!target.stats) {
					target.stats = LoadEnemyStats(target.enemyType);
				}
				CopyWaveAbilityValues(*target.stats, sourceStats);
			}
			if (sCopyMovement) {
				target.motion.type = source.motion.type;
				target.motion.directionDegrees = source.motion.directionDegrees;
				target.motion.orbitDegreesPerSecond = source.motion.orbitDegreesPerSecond;
			}
			if (sCopyMoveTime) {
				target.motion.moveSeconds = source.motion.moveSeconds;
			}
			if (sCopyDespawnTime) {
				target.motion.despawnSeconds = source.motion.despawnSeconds;
			}
			if (sCopyPiercing) {
				target.motion.blocksPiercing = source.motion.blocksPiercing;
			}
		}
		sAppliedCount = targetCount;
	}
	ImGui::EndDisabled();
	if (sAppliedCount > 0) {
		ImGui::TextWrapped("%d 体の下書きに適用しました。", sAppliedCount);
	}
	ImGui::EndPopup();
}

} // namespace
#endif

void BaseScene::OpenEnemyWaveEditor() {
#ifdef USE_IMGUI
	if (sceneManager_) {
		sceneManager_->RequestWavePlaytest(waveEditorDraft);
	}
#endif
}

void BaseScene::DrawEnemyWaveEditor() {
#ifdef USE_IMGUI
	auto& draft = waveEditorDraft;
	static std::vector<bool> sRangeSelection;
	static std::array<char, 256> sNameBuffer{};
	static int32_t sSelected = -1;
	static float sPreviewRange = 20.0f;
	static WavePreview sPreview;
	static std::string sSaveMessage;
	static std::deque<WaveUndoEntry> sUndoHistory;
	static ImGuiID sContinuousEditId = 0;
	static std::optional<ImVec2> sWorldRangeStart;
	static bool sWorldDragFromEmpty = false;
	const auto rememberEdit = [&](bool continuous) {
		// 同じ入力欄やマーカーを操作し続けている間は、最初の変更だけを履歴に残す。
		const bool editingItem = continuous && (ImGui::IsItemActive() || ImGui::IsItemDeactivated());
		const ImGuiID itemId = editingItem ? ImGui::GetItemID() : 0;
		if (itemId != 0 && itemId == sContinuousEditId && !ImGui::IsItemActivated()) {
			return;
		}
		sContinuousEditId = itemId;
		constexpr size_t kMaxUndoEntries = 32;
		if (sUndoHistory.size() >= kMaxUndoEntries) {
			sUndoHistory.pop_front();
		}
		sUndoHistory.push_back({draft, sRangeSelection, sNameBuffer, sSelected});
		sSaveMessage.clear();
	};
	const auto undo = [&]() {
		if (sUndoHistory.empty()) {
			return;
		}
		auto entry = std::move(sUndoHistory.back());
		sUndoHistory.pop_back();
		draft = std::move(entry.members);
		sRangeSelection = std::move(entry.rangeSelection);
		sNameBuffer = entry.name;
		sSelected = entry.selected;
		sContinuousEditId = 0;
		sPreview = {};
		sSaveMessage.clear();
		sWorldRangeStart.reset();
		wavePlacementDraggedIndex_ = -1;
	};

	Entity* placementPlayer = nullptr;
	Camera* playbackCamera = nullptr;
	auto* gui = ImGuiManager::GetInstance();
	const ImVec2 view = gui->GetGameViewContentPosition();
	const ImVec2 size = gui->GetGameViewContentSize();
	const ImVec2 viewEnd{view.x + size.x, view.y + size.y};
	const auto project = [&](const Vector3& point) -> std::optional<ImVec2> {
		const auto cameraPoint = Transformation(point, wavePlacementCamera_->GetViewMatrix());
		if (cameraPoint.z < wavePlacementCamera_->GetNearClip() ||
		    cameraPoint.z > wavePlacementCamera_->GetFarClip()) {
			return std::nullopt;
		}
		const auto ndc = Transformation(cameraPoint, wavePlacementCamera_->GetProjectionMatrix());
		return ImVec2{view.x + (ndc.x + 1.0f) * size.x * 0.5f,
			view.y + (1.0f - ndc.y) * size.y * 0.5f};
	};
	std::optional<ImRect> worldRange;
	if (wavePlacementCamera_) {
		if (auto* player = FindActivePlayer()) {
			placementPlayer = player->GetOwner();
		}
	}
	if (placementPlayer) {
		const auto* gameView = gui->GetGameViewWindow();
		const auto& context = *ImGui::GetCurrentContext();
		const bool hovered = gameView && context.HoveredWindow == gameView;
		const bool gameFocused = gameView && context.NavWindow == gameView;
		const auto& io = ImGui::GetIO();
		const Vector3 previousPosition = wavePlacementCamera_->GetTranslate();
		Vector3 position = previousPosition;
		if ((gameFocused || hovered) && !ImGui::IsAnyItemActive()) {
			const float step = 16.0f * io.DeltaTime;
			const float yaw = wavePlacementCamera_->GetRotate().y;
			const Vector3 right{std::cos(yaw), 0.0f, -std::sin(yaw)};
			const Vector3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
			const int32_t lateral = ImGui::IsKeyDown(ImGuiKey_RightArrow) - ImGui::IsKeyDown(ImGuiKey_LeftArrow);
			const int32_t depth = ImGui::IsKeyDown(ImGuiKey_UpArrow) - ImGui::IsKeyDown(ImGuiKey_DownArrow);
			position = position + (step * lateral) * right + (step * depth) * forward;
			if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) {
				undo();
				SyncWavePlacementEnemies(draft, placementPlayer);
			}
		}
		if (hovered && io.KeyCtrl && io.MouseWheel != 0.0f) {
			position.y = std::clamp(position.y + io.MouseWheel * 2.0f, 3.0f, 120.0f);
		}
		if (position.x != previousPosition.x || position.y != previousPosition.y || position.z != previousPosition.z) {
			wavePlacementCamera_->SetTranslate(position);
			ApplyCamera(&*wavePlacementCamera_);
		}

		if (auto* camera = placementPlayer->GetComponent<CameraComponent>()) {
			playbackCamera = camera->GetCamera();
			playbackCamera->SetAspectRatio(wavePlacementCamera_->GetAspectRatio());
			camera->Update();
		}
		const Vector3 origin = placementPlayer->GetTransform().translate;
		const ImVec2 mouse = io.MousePos;
		const bool overCanvas = hovered && size.x > 1.0f && size.y > 1.0f &&
			mouse.x >= view.x && mouse.x < view.x + size.x && mouse.y >= view.y && mouse.y < view.y + size.y;
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && wavePlacementDraggedIndex_ >= 0 &&
				sWorldDragFromEmpty && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left)) {
				std::fill(sRangeSelection.begin(), sRangeSelection.end(), false);
			}
			wavePlacementDraggedIndex_ = -1;
		}
		const bool beginsDrag = overCanvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
		if (beginsDrag) {
			sWorldRangeStart.reset();
			sWorldDragFromEmpty = false;
			wavePlacementDraggedIndex_ = -1;
		}
		if (overCanvas && ((beginsDrag && !io.KeyShift) || wavePlacementDraggedIndex_ >= 0)) {
			const float x = 2.0f * (mouse.x - view.x) / size.x - 1.0f;
			const float y = 1.0f - 2.0f * (mouse.y - view.y) / size.y;
			const auto inverse = Inverse(wavePlacementCamera_->GetViewProjectionMatrix());
			const Vector3 rayStart = Transformation({x, y, 0.0f}, inverse);
			const Vector3 ray = Normalize(Transformation({x, y, 1.0f}, inverse) - rayStart);
			if (std::fabs(ray.y) > mathConstants::kDirectionEpsilon) {
				const auto pointAtHeight = [&](float yPosition) -> std::optional<Vector3> {
					const float distance = (yPosition - rayStart.y) / ray.y;
					// 斜めから見下ろすカメラでは、地平線より上のレイが配置面に届かない。
					if (distance < 0.0f) {
						return std::nullopt;
					}
					return rayStart + distance * ray;
				};
				if (beginsDrag) {
					float nearest = (std::numeric_limits<float>::max)();
					for (int32_t index = 0; index < static_cast<int32_t>(wavePlacementEnemies_.size()); ++index) {
						auto* object = wavePlacementEnemies_[index].object;
						float distance = 0.0f;
						if (baseSceneEditorGeometry::IntersectRayToOBB(rayStart, ray,
							baseSceneEditorGeometry::MakePickOBB(object), distance) && distance < nearest) {
							nearest = distance;
							wavePlacementDraggedIndex_ = index;
						}
					}
					if (wavePlacementDraggedIndex_ < 0) {
						const auto firstSelected = std::find(sRangeSelection.begin(), sRangeSelection.end(), true);
						if (firstSelected != sRangeSelection.end()) {
							wavePlacementDraggedIndex_ = static_cast<int32_t>(firstSelected - sRangeSelection.begin());
							sWorldDragFromEmpty = true;
						}
					}
					if (wavePlacementDraggedIndex_ >= 0) {
						const auto& offset = draft[wavePlacementDraggedIndex_].offset;
						if (!sWorldDragFromEmpty && !sRangeSelection[wavePlacementDraggedIndex_]) {
							sSelected = wavePlacementDraggedIndex_;
						}
						if (const auto point = pointAtHeight(origin.y + offset.y)) {
							wavePlacementDragOffset_ = origin + offset - *point;
							wavePlacementDragRecorded_ = false;
						} else {
							wavePlacementDraggedIndex_ = -1;
						}
					}
				} else if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
					auto& offset = draft[wavePlacementDraggedIndex_].offset;
					if (const auto point = pointAtHeight(origin.y + offset.y)) {
						const auto next = *point + wavePlacementDragOffset_ - origin;
						const float deltaX = next.x - offset.x;
						const float deltaZ = next.z - offset.z;
						if (deltaX != 0.0f || deltaZ != 0.0f) {
							if (!wavePlacementDragRecorded_) {
								rememberEdit(false);
								wavePlacementDragRecorded_ = true;
							}
							if (sRangeSelection[wavePlacementDraggedIndex_]) {
								for (size_t index = 0; index < draft.size(); ++index) {
									if (sRangeSelection[index]) {
										draft[index].offset.x += deltaX;
										draft[index].offset.z += deltaZ;
									}
								}
							}
							offset.x = next.x;
							offset.z = next.z;
						}
					}
				}
			}
		}
		if (beginsDrag && wavePlacementDraggedIndex_ < 0) {
			sWorldRangeStart = mouse;
		}
		if (sWorldRangeStart && gameView && size.x > 1.0f && size.y > 1.0f && ImGui::IsMousePosValid()) {
			const ImVec2 end{std::clamp(mouse.x, view.x, viewEnd.x), std::clamp(mouse.y, view.y, viewEnd.y)};
			const ImRect bounds{
				{(std::min)(sWorldRangeStart->x, end.x), (std::min)(sWorldRangeStart->y, end.y)},
				{(std::max)(sWorldRangeStart->x, end.x), (std::max)(sWorldRangeStart->y, end.y)}};
			const bool hasArea = bounds.GetWidth() >= 4.0f || bounds.GetHeight() >= 4.0f;
			if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
				for (size_t index = 0; index < draft.size(); ++index) {
					const auto center = project(origin + draft[index].offset);
					sRangeSelection[index] = hasArea && center && bounds.Contains(*center);
				}
			} else if (hasArea) {
				worldRange = bounds;
			}
		}
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			sWorldRangeStart.reset();
		}
	} else {
		sWorldRangeStart.reset();
	}

	const auto drawPlacementGuides = [&]() {
		if (!placementPlayer) {
			return;
		}
		SyncWavePlacementEnemies(draft, placementPlayer);
		const Vector3 origin = placementPlayer->GetTransform().translate;
		if (!gui->GetGameViewWindow()) {
			return;
		}
		auto* draw = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
		draw->PushClipRect(view, viewEnd, true);
		constexpr ImU32 kCyan = IM_COL32(77, 226, 255, 255);
		if (worldRange) {
			draw->AddRectFilled(worldRange->Min, worldRange->Max, IM_COL32(77, 226, 255, 55));
			draw->AddRect(worldRange->Min, worldRange->Max, kCyan, 0.0f, 2.0f);
		}
		const auto line = [&](const ImVec2& from, const ImVec2& to) {
			draw->AddLine(from, to, IM_COL32(14, 36, 51, 230), 4.0f);
			draw->AddLine(from, to, kCyan, 2.0f);
		};
		const auto footprint = GetWaveCameraFootprint(playbackCamera, placementPlayer);
		if (footprint) {
			for (size_t corner = 0; corner < footprint->size(); ++corner) {
				const auto from = project(origin + (*footprint)[corner]);
				const auto to = project(origin + (*footprint)[(corner + 1) % footprint->size()]);
				if (from && to) {
					line(*from, *to);
				}
			}
		}
		if (const auto center = project(origin)) {
			line({center->x - 8.0f, center->y}, {center->x + 8.0f, center->y});
			line({center->x, center->y - 8.0f}, {center->x, center->y + 8.0f});
		}
		for (size_t index = 0; index < draft.size(); ++index) {
			const auto& member = draft[index];
			const Vector3 position = origin + member.offset;
			if (const auto point = project(position)) {
				if (worldRange ? worldRange->Contains(*point) : sRangeSelection[index]) {
					draw->AddCircle(*point, 13.0f, kCyan, 0, 2.0f);
				}
				const Vector3 direction = GetWavePlacementDirection(member);
				const float length = Length(direction);
				if (length > mathConstants::kDirectionEpsilon) {
					if (const auto ahead = project(position + (1.0f / length) * direction)) {
						const ImVec2 delta{ahead->x - point->x, ahead->y - point->y};
						const float screenLength = std::hypot(delta.x, delta.y);
						if (screenLength > mathConstants::kDirectionEpsilon) {
							const ImVec2 forward{delta.x / screenLength, delta.y / screenLength};
							constexpr ImU32 kArrowColor = IM_COL32(255, 208, 96, 255);
							DrawWaveDirectionArrow(draw, *point, forward, 15.0f, 38.0f, kArrowColor);
						}
					}
				}
			}
		}
		if (sSelected >= 0) {
			if (const auto point = project(origin + draft[sSelected].offset)) {
				draw->AddCircle(*point, 10.0f, IM_COL32(255, 194, 85, 255), 0, 2.0f);
			}
		}
		draw->PopClipRect();
	};
	if (!gui->BeginWaveWorkspacePanel()) {
		drawPlacementGuides();
		return;
	}
	if (!placementPlayer) {
		ImGui::TextWrapped("再生中です。変更するには「配置編集に戻る」を押してください。");
	}
	ImGui::BeginDisabled(!placementPlayer);
	ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.47f);
	const bool shortcutUndo = placementPlayer && !ImGui::IsAnyItemActive() &&
		ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z);
	ImGui::BeginDisabled(sUndoHistory.empty());
	const bool undoClicked = ImGui::Button("元に戻す (Ctrl+Z)");
	ImGui::EndDisabled();
	if (undoClicked || shortcutUndo) {
		undo();
	}

	const auto& library = enemyWaveRepository::CachedLibrary();
	ImGui::TextUnformatted("保存したウェーブを読み込み");
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::BeginCombo("##SavedWave", "ウェーブを選択")) {
		for (const auto& [name, members] : library.waves) {
			if (ImGui::Selectable(name.c_str())) {
				rememberEdit(false);
				draft = members;
				sRangeSelection.assign(draft.size(), false);
				sPreview = {};
				sNameBuffer.fill('\0');
				std::copy_n(name.begin(), (std::min)(name.size(), sNameBuffer.size() - 1), sNameBuffer.begin());
				sSelected = draft.empty() ? -1 : 0;
				sSaveMessage.clear();
			}
		}
		ImGui::EndCombo();
	}
	auto editedName = sNameBuffer;
	ImGui::TextUnformatted("ウェーブ名");
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::InputText("##WaveName", editedName.data(), editedName.size())) {
		rememberEdit(true);
		sNameBuffer = editedName;
	}
	const std::string waveName = sNameBuffer.data();
	ImGui::BeginDisabled(draft.empty() || waveName.find_first_not_of(" \t\r\n") == std::string::npos);
	if (ImGui::Button(library.waves.contains(waveName) ? "ウェーブを上書き" : "ウェーブを保存")) {
		sSaveMessage = enemyWaveRepository::Save(waveName, draft)
			? "Resources/Data/enemy_waves.json に保存しました。"
			: "保存できませんでした。Resources/Data/enemy_waves.json と書き込み権限を確認してください。";
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("ウェーブを新規作成")) {
		if (!draft.empty() || sNameBuffer.front() != '\0') {
			rememberEdit(false);
		}
		draft.clear();
		sRangeSelection.clear();
		sPreview = {};
		sNameBuffer.fill('\0');
		sSelected = -1;
		sSaveMessage.clear();
	}
	if (placementPlayer) {
		ImGui::TextWrapped("3D画面：Shift＋ドラッグで範囲選択。選択中は空白や選択済みの敵をドラッグするとまとめて移動します。空白をクリックで選択解除。矢印キーでカメラ移動、Ctrl＋ホイールで高さ調整。");
		ImGui::TextDisabled("水色の枠は再生時の視野、黄色の矢印は敵の進行方向です。");
	}
	if (!sSaveMessage.empty()) {
		ImGui::TextWrapped("%s", sSaveMessage.c_str());
	}
	if (!library.valid) {
		ImGui::TextWrapped("Resources/Data/enemy_waves.json を読み込めませんでした。");
	}

	Entity* player = nullptr;
	if (sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		const auto& object = sceneObjects_[sceneEditorState_.GetSelectedObjectIndex()];
		if (const auto* spawnPoint = object->GetComponent<EnemySpawnPointComponent>()) {
			player = spawnPoint->GetTarget();
		}
	}
	const auto& players = sceneObjects_.GetEntitiesWith<PlayerComponent>();
	if (!player && !players.empty()) {
		player = players.front();
	}
	Camera* camera = playbackCamera ? playbackCamera : Object3dCommon::GetInstance()->GetDefaultCamera();
	if (ImGui::CollapsingHeader("XZプレビュー")) {
		DrawWavePreviewControls(sPreview, draft);
		DrawWavePlacement(draft, sSelected, sRangeSelection, sPreviewRange, GetWaveCameraFootprint(camera, player), sPreview, rememberEdit);
	}
	DrawWaveRangeAlignment(draft, sRangeSelection, sPreview.time.has_value(), rememberEdit);

	if (ImGui::Button("敵を追加")) {
		rememberEdit(false);
		draft.emplace_back();
		sRangeSelection.push_back(false);
		draft.back().offset = {0.0f, 0.0f, 4.0f};
		sSelected = static_cast<int32_t>(draft.size()) - 1;
	}
	if (sSelected >= 0) {
		ImGui::SameLine();
		if (ImGui::Button("敵を複製")) {
			rememberEdit(false);
			auto copy = draft[sSelected];
			copy.offset.x += 1.0f;
			draft.push_back(std::move(copy));
			sRangeSelection.push_back(false);
			sSelected = static_cast<int32_t>(draft.size()) - 1;
		}
		ImGui::SameLine();
		if (ImGui::Button("敵を削除")) {
			rememberEdit(false);
			draft.erase(draft.begin() + sSelected);
			sRangeSelection.erase(sRangeSelection.begin() + sSelected);
			sSelected = (std::min)(sSelected, static_cast<int32_t>(draft.size()) - 1);
		}
	}
	if (sSelected >= 0) {
		if (ImGui::BeginCombo("選択中の敵", WaveMemberLabel(sSelected, draft[sSelected]).c_str())) {
			for (int32_t index = 0; index < static_cast<int32_t>(draft.size()); ++index) {
				if (ImGui::Selectable(WaveMemberLabel(index, draft[index]).c_str(), index == sSelected)) {
					sSelected = index;
				}
			}
			ImGui::EndCombo();
		}
		DrawWaveBulkEdit(draft, sSelected, sRangeSelection, rememberEdit);
		auto member = draft[sSelected];
		bool memberChanged = false;
		const auto recordWidgetChange = [&](bool changed, bool continuous = false) {
			if (changed) {
				rememberEdit(continuous);
				memberChanged = true;
			}
			return changed;
		};
		ImGui::PushID(sSelected);
		if (ImGui::BeginCombo("敵の種類", member.enemyType.c_str())) {
			for (const auto& type : LoadEnemyTypeNames()) {
				if (ImGui::Selectable(type.c_str(), type == member.enemyType) && type != member.enemyType) {
					recordWidgetChange(true);
					member.enemyType = type;
					member.stats.reset();
				}
			}
			ImGui::EndCombo();
		}
		float positionXZ[] = {member.offset.x, member.offset.z};
		if (recordWidgetChange(ImGui::DragFloat2("Relative Position (X, Z)", positionXZ, 0.1f), true)) {
			member.offset.x = positionXZ[0];
			member.offset.z = positionXZ[1];
		}
		auto& motion = member.motion;
		const char* motions[] = {"静止", "プレイヤーに接近", "直進", "プレイヤーの周囲を回る"};
		int32_t motionIndex = static_cast<int32_t>(motion.type);
		if (recordWidgetChange(ImGui::Combo("移動方式", &motionIndex, motions, IM_ARRAYSIZE(motions)))) {
			motion.type = static_cast<EnemyWaveMotion>(motionIndex);
		}
		if (motion.type == EnemyWaveMotion::kLinear) {
			recordWidgetChange(ImGui::DragFloat("方向（度、0＝+Z）", &motion.directionDegrees, 1.0f), true);
		} else if (motion.type == EnemyWaveMotion::kOrbitPlayer) {
			recordWidgetChange(ImGui::DragFloat("角速度（度/秒）", &motion.orbitDegreesPerSecond, 1.0f), true);
			float radius = std::hypot(member.offset.x, member.offset.z);
			if (recordWidgetChange(ImGui::DragFloat("周回半径", &radius, 0.1f, 0.0f, 5000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp), true)) {
				const float angle = std::atan2(member.offset.x, member.offset.z);
				member.offset.x = radius * std::sin(angle);
				member.offset.z = radius * std::cos(angle);
			}
		}
		if (motion.type != EnemyWaveMotion::kStationary) {
			recordWidgetChange(ImGui::DragFloat("移動時間（秒）", &motion.moveSeconds, 0.1f, 0.0f, 36000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp), true);
		}
		recordWidgetChange(ImGui::DragFloat("消滅までの時間（秒）", &motion.despawnSeconds, 0.1f, 0.01f, 36000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp), true);
		recordWidgetChange(ImGui::Checkbox("弾の貫通を阻止", &motion.blocksPiercing));
		bool overrideStats = member.stats.has_value();
		if (recordWidgetChange(ImGui::Checkbox("敵の能力値を上書き", &overrideStats))) {
			if (overrideStats) {
				member.stats = LoadEnemyStats(member.enemyType);
			} else {
				member.stats.reset();
			}
		}
		if (member.stats) {
			auto& stats = *member.stats;
			constexpr auto kClampSlider = ImGuiSliderFlags_AlwaysClamp;
			recordWidgetChange(ImGui::DragFloat("HP", &stats.health, 1.0f, 0.01f, 1000000.0f, "%.2f", kClampSlider), true);
			recordWidgetChange(ImGui::DragFloat("接触ダメージ", &stats.attack, 0.1f, 0.0f, 100000.0f, "%.2f", kClampSlider), true);
			recordWidgetChange(ImGui::DragFloat("移動速度（60 Hzの1フレームあたり）", &stats.speed, 0.001f, 0.0f, 100.0f, "%.3f", kClampSlider), true);
			recordWidgetChange(ImGui::DragInt("経験値", &stats.experience, 1.0f, 0, 100000, "%d", kClampSlider), true);
			recordWidgetChange(ImGui::DragInt("ノックバック耐性", &stats.knockbackResistance, 1.0f, 0, 3, "%d", kClampSlider), true);
			recordWidgetChange(ImGui::DragFloat("大きさの倍率", &stats.sizeScale, 0.01f, 0.1f, 100.0f, "%.2f", kClampSlider), true);
			recordWidgetChange(ImGui::SliderFloat("回復アイテムのドロップ率", &stats.healthItemDropChance, 0.0f, 1.0f), true);
			recordWidgetChange(ImGui::SliderFloat("経験値回収アイテムのドロップ率", &stats.collectExperienceItemDropChance, 0.0f, 1.0f), true);
			recordWidgetChange(ImGui::DragFloat("回復アイテムの回復量", &stats.healthItemHealAmount, 0.1f, 0.0f, 100000.0f, "%.2f", kClampSlider), true);
			recordWidgetChange(ImGui::Checkbox("ボス強化アイテムを落とす", &stats.dropsBossUpgrade));
		}
		if (memberChanged) {
			draft[sSelected] = std::move(member);
		}
		ImGui::PopID();
	}
	if (!ImGui::IsAnyItemActive()) {
		sContinuousEditId = 0;
	}
	ImGui::PopItemWidth();
	ImGui::EndDisabled();
	gui->EndWaveWorkspacePanel();
	drawPlacementGuides();
#endif
}

void BaseScene::DrawEnemySpawnPointInspector(Entity* selectedObject) {
#ifdef USE_IMGUI
	if (EnemySpawnPointComponent* enemySpawnPoint = selectedObject->GetComponent<EnemySpawnPointComponent>()) {
		ImGui::Separator();
		ImGui::Text("敵の出現地点");

		std::vector<std::string> targetLabels;
		targetLabels.push_back("最初のプレイヤーを自動選択");
		int32_t currentTargetIndex = 0;
		for (const auto& object : sceneObjects_) {
			if (!object->GetComponent<PlayerComponent>()) {
				continue;
			}
			targetLabels.push_back(object->GetName());
			if (enemySpawnPoint->GetTargetName() == object->GetName()) {
				currentTargetIndex = static_cast<int32_t>(targetLabels.size()) - 1;
			}
		}
		std::vector<const char*> targetLabelPtrs = MakeLabelPointers(targetLabels);
		if (ImGui::Combo("対象プレイヤー", &currentTargetIndex, targetLabelPtrs.data(), static_cast<int32_t>(targetLabelPtrs.size()))) {
			enemySpawnPoint->SetTargetName(currentTargetIndex == 0 ? "" : targetLabels[currentTargetIndex]);
			enemySpawnPoint->SetTarget(nullptr);
		}

		std::vector<std::string> cameraLabels;
		cameraLabels.push_back("使用中のカメラ");
		int32_t currentCameraIndex = 0;
		for (const auto& object : sceneObjects_) {
			if (!object->GetComponent<CameraComponent>()) {
				continue;
			}
			cameraLabels.push_back(object->GetName());
			if (enemySpawnPoint->GetCameraName() == object->GetName()) {
				currentCameraIndex = static_cast<int32_t>(cameraLabels.size()) - 1;
			}
		}
		std::vector<const char*> cameraLabelPtrs = MakeLabelPointers(cameraLabels);
		if (ImGui::Combo("参照カメラ", &currentCameraIndex, cameraLabelPtrs.data(), static_cast<int32_t>(cameraLabelPtrs.size()))) {
			enemySpawnPoint->SetCameraName(currentCameraIndex == 0 ? "" : cameraLabels[currentCameraIndex]);
			enemySpawnPoint->SetCamera(nullptr);
		}

		std::vector<std::string> enemyTypes = LoadEnemyTypeNames();
		int32_t currentEnemyTypeIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(enemyTypes.size()); ++index) {
			if (enemyTypes[index] == enemySpawnPoint->GetEnemyTypeName()) {
				currentEnemyTypeIndex = index;
				break;
			}
		}
		if (!enemyTypes.empty()) {
			std::vector<const char*> enemyTypeLabels = MakeLabelPointers(enemyTypes);
			if (ImGui::Combo("出現する敵の種類", &currentEnemyTypeIndex, enemyTypeLabels.data(), static_cast<int32_t>(enemyTypeLabels.size()))) {
				enemySpawnPoint->SetEnemyTypeName(enemyTypes[currentEnemyTypeIndex]);
				enemySpawnPoint->ResetSpawnTimer();
			}
		}
		bool spawnEnabled = enemySpawnPoint->GetSpawnEnabled();
		if (ImGui::Checkbox("出現を有効化", &spawnEnabled)) {
			enemySpawnPoint->SetSpawnEnabled(spawnEnabled);
			enemySpawnPoint->ResetSpawnTimer();
		}

		int32_t spawnCount = enemySpawnPoint->GetSpawnCount();
		if (ImGui::DragInt("出現数", &spawnCount, 1.0f, 1, 64)) {
			enemySpawnPoint->SetSpawnCount(spawnCount);
		}

		ImGui::Separator();
		if (ImGui::CollapsingHeader("出現予定###Spawn Schedules", ImGuiTreeNodeFlags_DefaultOpen)) {
			auto schedules = enemySpawnPoint->GetSpawnSchedules();
			bool schedulesChanged = false;
			ImGui::Text("経過時間：%.2f 秒", enemySpawnPoint->GetElapsedTimeSeconds());
			if (ImGui::Button("出現タイマーをリセット")) {
				enemySpawnPoint->ResetSpawnTimer();
			}
			ImGui::SameLine();
			if (ImGui::Button("出現予定を追加")) {
				EnemySpawnPointComponent::SpawnSchedule schedule;
				schedule.enemyTypeName = !enemyTypes.empty() ? enemyTypes.front() : enemySpawnPoint->GetEnemyTypeName();
				schedules.push_back(schedule);
				schedulesChanged = true;
			}

			int32_t removeScheduleIndex = -1;
			for (int32_t scheduleIndex = 0; scheduleIndex < static_cast<int32_t>(schedules.size()); ++scheduleIndex) {
				auto& schedule = schedules[scheduleIndex];
				ImGui::PushID(scheduleIndex);
				ImGui::Separator();
				ImGui::Text("出現予定 %d", scheduleIndex + 1);

				if (!enemyTypes.empty()) {
					int32_t scheduleEnemyTypeIndex = 0;
					for (int32_t enemyTypeIndex = 0; enemyTypeIndex < static_cast<int32_t>(enemyTypes.size()); ++enemyTypeIndex) {
						if (enemyTypes[enemyTypeIndex] == schedule.enemyTypeName) {
							scheduleEnemyTypeIndex = enemyTypeIndex;
							break;
						}
					}
					std::vector<const char*> scheduleEnemyTypeLabels = MakeLabelPointers(enemyTypes);
					if (ImGui::Combo("敵の種類", &scheduleEnemyTypeIndex, scheduleEnemyTypeLabels.data(), static_cast<int32_t>(scheduleEnemyTypeLabels.size()))) {
						schedule.enemyTypeName = enemyTypes[scheduleEnemyTypeIndex];
						schedulesChanged = true;
					}
				}

				if (ImGui::DragFloat("開始時刻（秒）", &schedule.startTimeSeconds, 0.1f, 0.0f, 36000.0f)) {
					schedule.startTimeSeconds = (std::max)(0.0f, schedule.startTimeSeconds);
					schedule.endTimeSeconds = (std::max)(schedule.startTimeSeconds, schedule.endTimeSeconds);
					schedulesChanged = true;
				}
				if (ImGui::DragFloat("終了時刻（秒）", &schedule.endTimeSeconds, 0.1f, schedule.startTimeSeconds, 36000.0f)) {
					schedule.endTimeSeconds = (std::max)(schedule.startTimeSeconds, schedule.endTimeSeconds);
					schedulesChanged = true;
				}
				if (ImGui::DragInt("間隔（フレーム）", &schedule.spawnIntervalFrames, 1.0f, 1, 360000)) {
					schedule.spawnIntervalFrames = (std::max)(1, schedule.spawnIntervalFrames);
					schedulesChanged = true;
				}
				if (ImGui::DragInt("1回あたりの出現数", &schedule.spawnAmount, 1.0f, 1, 64)) {
					schedule.spawnAmount = std::clamp(schedule.spawnAmount, 1, 64);
					schedulesChanged = true;
				}
				if (ImGui::Checkbox("経過時間による補正を適用", &schedule.applyTimeScaling)) {
					schedulesChanged = true;
				}
				// 中ボスのような時刻イベントは、一度だけ生成する設定にできる。
				if (ImGui::Checkbox("一度だけ出現", &schedule.spawnOnce)) {
					schedulesChanged = true;
				}
				if (ImGui::Button("出現予定を削除")) {
					removeScheduleIndex = scheduleIndex;
				}
				ImGui::PopID();
			}

			if (removeScheduleIndex >= 0) {
				schedules.erase(schedules.begin() + removeScheduleIndex);
				schedulesChanged = true;
			}
			if (schedulesChanged) {
				enemySpawnPoint->SetSpawnSchedules(schedules);
			}

			if (schedules.empty() && enemySpawnPoint->GetWaveSchedules().empty()) {
				ImGui::TextDisabled("出現予定がないため、通常の毎分出現数を使用します。");
			} else {
				ImGui::TextDisabled("出現予定を設定すると、敵の種類と毎分出現数の通常設定より優先されます。");
			}
		}

		ImGui::Separator();
		DrawWaveSchedules(*enemySpawnPoint);

		if (ImGui::CollapsingHeader("経過時間による敵の強化###Enemy Time Scaling", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::TextDisabled("倍率は有効な出現予定から敵が出現した時点で確定します。");
			auto tiers = enemySpawnPoint->GetTimeScalingTiers();
			if (ImGui::Button("補正段階を追加")) {
				EnemySpawnPointComponent::TimeScalingTier tier;
				if (!tiers.empty()) {
					tier = tiers.back();
					tier.startTimeSeconds += 60.0f;
				}
				tiers.push_back(tier);
			}

			int32_t removeTierIndex = -1;
			bool tiersChanged = false;
			for (int32_t tierIndex = 0; tierIndex < static_cast<int32_t>(tiers.size()); ++tierIndex) {
				auto& tier = tiers[tierIndex];
				ImGui::PushID(10000 + tierIndex);
				ImGui::Separator();
				ImGui::Text("補正段階 %d", tierIndex + 1);
				tiersChanged |= ImGui::DragFloat("開始時刻（秒）", &tier.startTimeSeconds, 1.0f, 0.0f, 36000.0f);
				tiersChanged |= ImGui::DragFloat("HP倍率", &tier.multipliers.healthMultiplier, 0.01f, 0.0f, 100.0f);
				tiersChanged |= ImGui::DragFloat("移動速度倍率", &tier.multipliers.speedMultiplier, 0.01f, 0.0f, 100.0f);
				tiersChanged |= ImGui::DragFloat("経験値倍率", &tier.multipliers.experienceMultiplier, 0.01f, 0.0f, 100.0f);
				if (ImGui::Button("補正段階を削除")) {
					removeTierIndex = tierIndex;
				}
				ImGui::PopID();
			}
			if (removeTierIndex >= 0) {
				tiers.erase(tiers.begin() + removeTierIndex);
				tiersChanged = true;
			}
			if (tiersChanged) {
				enemySpawnPoint->SetTimeScalingTiers(tiers);
			}
		}

		ImGui::Separator();
		// 最終ボス専用イベントの時刻、種類、出現座標、プレイヤーワープ座標を編集する。
		if (ImGui::CollapsingHeader("ボス戦###Boss Encounter", ImGuiTreeNodeFlags_DefaultOpen)) {
			auto bossSettings = enemySpawnPoint->GetBossEncounterSettings();
			bool bossSettingsChanged = false;
			bossSettingsChanged |= ImGui::Checkbox("ボス戦を有効化", &bossSettings.enabled);
			if (ImGui::DragFloat("ボス出現時刻（秒）", &bossSettings.triggerTimeSeconds, 0.1f, 0.0f, 36000.0f)) {
				bossSettings.triggerTimeSeconds = (std::max)(0.0f, bossSettings.triggerTimeSeconds);
				bossSettingsChanged = true;
			}

			if (!enemyTypes.empty()) {
				int32_t bossEnemyTypeIndex = 0;
				for (int32_t enemyTypeIndex = 0; enemyTypeIndex < static_cast<int32_t>(enemyTypes.size()); ++enemyTypeIndex) {
					if (enemyTypes[enemyTypeIndex] == bossSettings.enemyTypeName) {
						bossEnemyTypeIndex = enemyTypeIndex;
						break;
					}
				}
				std::vector<const char*> bossEnemyTypeLabels = MakeLabelPointers(enemyTypes);
				if (ImGui::Combo("ボスの種類", &bossEnemyTypeIndex, bossEnemyTypeLabels.data(), static_cast<int32_t>(bossEnemyTypeLabels.size()))) {
					bossSettings.enemyTypeName = enemyTypes[bossEnemyTypeIndex];
					bossSettingsChanged = true;
				}
			}
			bossSettingsChanged |= ImGui::DragFloat3("Boss Position", &bossSettings.bossPosition.x, 0.1f);
			bossSettingsChanged |= ImGui::DragFloat3("Player Warp Position", &bossSettings.playerWarpPosition.x, 0.1f);
			bossSettingsChanged |= ImGui::Checkbox("戦闘エリアに壁を作成", &bossSettings.arenaWallsEnabled);
			if (bossSettings.arenaWallsEnabled) {
				bossSettingsChanged |= ImGui::DragFloat("戦闘エリアの半幅", &bossSettings.arenaHalfExtent, 0.1f, 2.0f, 100.0f);
				bossSettingsChanged |= ImGui::DragFloat("戦闘エリアの壁の高さ", &bossSettings.arenaWallHeight, 0.1f, 0.5f, 20.0f);
				bossSettingsChanged |= ImGui::DragFloat("戦闘エリアの壁の厚さ", &bossSettings.arenaWallThickness, 0.05f, 0.1f, 5.0f);
				ImGui::TextDisabled("半幅10で20×20の地形タイル1枚分です。");
			}
			const char* bossState = enemySpawnPoint->IsBossEncounterActive()
			    ? "Active (normal spawn timer paused)"
			    : enemySpawnPoint->IsBossEncounterTriggered() ? "Finished" : "Waiting";
			ImGui::Text("状態：%s", bossState);
			ImGui::TextDisabled("ボスが出現する直前にプレイヤーをワープさせます。");
			if (bossSettingsChanged) {
				enemySpawnPoint->SetBossEncounterSettings(bossSettings);
			}
		}

		float outerMargin = enemySpawnPoint->GetOuterMargin();
		if (ImGui::DragFloat("画面外の余白", &outerMargin, 0.1f, 0.0f, 1000.0f)) {
			enemySpawnPoint->SetOuterMargin(outerMargin);
		}
		float minimumRadius = enemySpawnPoint->GetMinimumRadius();
		if (ImGui::DragFloat("最小半径", &minimumRadius, 0.1f, 0.0f, 1000.0f)) {
			enemySpawnPoint->SetMinimumRadius(minimumRadius);
		}
		float groundY = enemySpawnPoint->GetGroundY();
		if (ImGui::DragFloat("地面のY座標", &groundY, 0.1f, -1000.0f, 1000.0f)) {
			enemySpawnPoint->SetGroundY(groundY);
		}
		float pointHeight = enemySpawnPoint->GetPointHeight();
		if (ImGui::DragFloat("点光源の高さ", &pointHeight, 0.05f, -1000.0f, 1000.0f)) {
			enemySpawnPoint->SetPointHeight(pointHeight);
		}
		bool drawDebug = enemySpawnPoint->GetDrawDebug();
		if (ImGui::Checkbox("出現範囲のデバッグ表示", &drawDebug)) {
			enemySpawnPoint->SetDrawDebug(drawDebug);
		}
		float debugPointSize = enemySpawnPoint->GetDebugPointSize();
		if (ImGui::DragFloat("デバッグ表示の点の大きさ", &debugPointSize, 0.05f, 0.01f, 100.0f)) {
			enemySpawnPoint->SetDebugPointSize(debugPointSize);
		}
		ImGui::Text("出現地点数：%d", static_cast<int32_t>(enemySpawnPoint->GetSpawnPoints().size()));
	}
#else
	(void)selectedObject;
#endif
}

/// <summary>
/// パーティクルエミッターコンポーネントの編集UIを描画します。
/// </summary>
void BaseScene::DrawEnemyInspector() {
#ifdef USE_IMGUI
	if (!ImGui::Begin("敵の詳細###Enemy Inspector")) {
		ImGui::End();
		return;
	}
	if (!sceneEditorState_.HasValidSelection(sceneObjects_.size())) {
		ImGui::Text("敵が選択されていません。");
		ImGui::End();
		return;
	}

	Entity* selectedObject = sceneObjects_[sceneEditorState_.GetSelectedObjectIndex()].get();
	EnemyComponent* enemy = selectedObject->GetComponent<EnemyComponent>();
	if (!enemy) {
		ImGui::Text("選択中のオブジェクトに敵コンポーネントがありません。");
		ImGui::End();
		return;
	}

	auto updateTypeNameBuffer = [this](const std::string& typeName) {
		std::fill(enemyTypeNameBuffer_.begin(), enemyTypeNameBuffer_.end(), '\0');
		const size_t copyLength = (std::min)(typeName.size(), enemyTypeNameBuffer_.size() - 1);
		std::memcpy(enemyTypeNameBuffer_.data(), typeName.data(), copyLength);
	};
	if (enemyInspectorObjectName_ != selectedObject->GetName()) {
		enemyInspectorObjectName_ = selectedObject->GetName();
		updateTypeNameBuffer(enemy->GetEnemyTypeName());
	}

	ImGui::Text("%s", selectedObject->GetName().c_str());
	bool isEnabled = enemy->IsEnabled();
	if (ImGui::Checkbox("有効", &isEnabled)) {
		enemy->SetEnabled(isEnabled);
	}
	const float maxHealth = enemy->GetStats().health;
	const float healthRate = maxHealth > 0.0f ? enemy->GetCurrentHealth() / maxHealth : 0.0f;
	ImGui::Text("現在HP：%.1f / %.1f", enemy->GetCurrentHealth(), maxHealth);
	ImGui::ProgressBar(healthRate, ImVec2(-1.0f, 0.0f));
	ImGui::Separator();

	std::vector<std::string> targetLabels = {"Auto First Player"};
	int32_t currentTargetIndex = 0;
	for (const auto& object : sceneObjects_) {
		if (!object->GetComponent<PlayerComponent>()) {
			continue;
		}
		targetLabels.push_back(object->GetName());
		if (enemy->GetTargetName() == object->GetName()) {
			currentTargetIndex = static_cast<int32_t>(targetLabels.size()) - 1;
		}
	}
	std::vector<const char*> targetLabelPointers = MakeLabelPointers(targetLabels);
	if (ImGui::Combo("対象プレイヤー", &currentTargetIndex, targetLabelPointers.data(), static_cast<int32_t>(targetLabelPointers.size()))) {
		enemy->SetTargetName(currentTargetIndex == 0 ? "" : targetLabels[currentTargetIndex]);
		enemy->SetTarget(nullptr);
	}

	std::vector<std::string> enemyTypes = LoadEnemyTypeNames();
	int32_t currentEnemyTypeIndex = 0;
	for (int32_t index = 0; index < static_cast<int32_t>(enemyTypes.size()); ++index) {
		if (enemyTypes[index] == enemy->GetEnemyTypeName()) {
			currentEnemyTypeIndex = index;
			break;
		}
	}
	if (!enemyTypes.empty()) {
		std::vector<const char*> enemyTypeLabels = MakeLabelPointers(enemyTypes);
		if (ImGui::Combo("敵の種類", &currentEnemyTypeIndex, enemyTypeLabels.data(), static_cast<int32_t>(enemyTypeLabels.size()))) {
			const std::string& selectedTypeName = enemyTypes[currentEnemyTypeIndex];
			enemy->SetEnemyTypeName(selectedTypeName);
			const EnemyStats selectedStats = LoadEnemyStats(selectedTypeName);
			enemy->ApplyStats(selectedStats);
			const float enemyScale = 0.75f * selectedStats.sizeScale;
			selectedObject->GetTransform().scale = {enemyScale, enemyScale, enemyScale};
			updateTypeNameBuffer(selectedTypeName);
		}
	}

	EnemyStats stats = enemy->GetStats();
	bool statsChanged = false;
	statsChanged |= ImGui::DragFloat("HP", &stats.health, 0.1f, 0.0f, 10000.0f);
	statsChanged |= ImGui::DragFloat("攻撃力", &stats.attack, 0.1f, 0.0f, 10000.0f);
	statsChanged |= ImGui::DragFloat("移動速度", &stats.speed, 0.001f, 0.0f, 100.0f);
	statsChanged |= ImGui::SliderInt("ノックバック耐性", &stats.knockbackResistance, 0, 3);
	ImGui::TextDisabled("武器によるノックバックの強さを指定した段階分下げます。");
	if (ImGui::DragFloat("大きさの倍率", &stats.sizeScale, 0.05f, 0.1f, 10.0f)) {
		const float enemyScale = 0.75f * stats.sizeScale;
		selectedObject->GetTransform().scale = {enemyScale, enemyScale, enemyScale};
		statsChanged = true;
	}
	const char* behaviorLabels[] = {
		"追跡", "射撃", "突進", "夜叉ボス", "自爆", "竜巻ボス", "連射", "結界ボス", "ドッペルゲンガー"};
	int32_t behaviorIndex = static_cast<int32_t>(stats.behavior);
	if (ImGui::Combo("行動タイプ", &behaviorIndex, behaviorLabels, IM_ARRAYSIZE(behaviorLabels))) {
		stats.behavior = static_cast<EnemyBehaviorType>(behaviorIndex);
		statsChanged = true;
	}
	if (stats.behavior == EnemyBehaviorType::kShooter || stats.behavior == EnemyBehaviorType::kBurstShooter ||
		stats.behavior == EnemyBehaviorType::kBarrierBoss) {
		statsChanged |= ImGui::DragFloat("射撃間隔", &stats.shootingInterval, 0.01f, 0.05f, 1000.0f);
		statsChanged |= ImGui::DragFloat("維持する距離", &stats.preferredDistance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("距離の許容範囲", &stats.distanceTolerance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("弾の速度", &stats.projectileSpeed, 0.005f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("弾の大きさ", &stats.projectileSize, 0.01f, 0.01f, 100.0f);
		statsChanged |= ImGui::DragFloat("弾の寿命", &stats.projectileLifeTime, 0.1f, 0.0f, 1000.0f);
		if (stats.behavior == EnemyBehaviorType::kBurstShooter || stats.behavior == EnemyBehaviorType::kBarrierBoss) {
			statsChanged |= ImGui::DragInt("連射数", &stats.burstShotCount, 1.0f, 1, 31);
			statsChanged |= ImGui::SliderAngle("連射の弾間隔", &stats.burstSpreadAngle, 0.0f, 45.0f);
		}
		if (stats.behavior == EnemyBehaviorType::kBarrierBoss) {
			ImGui::SeparatorText("収縮する結界");
			statsChanged |= ImGui::DragFloat("結界の開始距離", &stats.bossTornadoTriggerDistance, 0.1f, 0.0f, 1000.0f);
			statsChanged |= ImGui::DragFloat("結界の予兆時間", &stats.bossTornadoWindup, 0.05f, 0.0f, 100.0f);
			statsChanged |= ImGui::DragFloat("結界の硬直時間", &stats.bossTornadoRecovery, 0.05f, 0.0f, 100.0f);
			statsChanged |= ImGui::DragInt("結界の球の数", &stats.bossConvergingTornadoCount, 1.0f, 1, 24);
			statsChanged |= ImGui::DragFloat("結界の初期半径", &stats.bossConvergingTornadoInitialRadius, 0.1f, 0.0f, 100.0f);
			statsChanged |= ImGui::DragFloat("結界の角速度", &stats.bossConvergingTornadoAngularSpeed, 0.1f, -20.0f, 20.0f);
			statsChanged |= ImGui::DragFloat("結界の収縮速度", &stats.bossConvergingTornadoRadialSpeed, 0.001f, 0.0f, 5.0f);
			statsChanged |= ImGui::DragFloat("結界の球の大きさ", &stats.bossConvergingTornadoSize, 0.05f, 0.01f, 10.0f);
			statsChanged |= ImGui::DragFloat("結界の持続時間", &stats.bossConvergingTornadoLifeTime, 0.1f, 0.0f, 30.0f);
			statsChanged |= ImGui::DragFloat("結界の攻撃倍率", &stats.bossConvergingTornadoAttackMultiplier, 0.05f, 0.0f, 10.0f);
		}
	} else if (stats.behavior == EnemyBehaviorType::kCharger) {
		statsChanged |= ImGui::DragFloat("突進開始距離", &stats.chargeTriggerDistance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("突進の予兆時間", &stats.chargeDuration, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("ダッシュ速度", &stats.dashSpeed, 0.005f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("ダッシュ時間", &stats.dashDuration, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("ダッシュ後の硬直時間", &stats.dashRecovery, 0.05f, 0.0f, 100.0f);
	} else if (stats.behavior == EnemyBehaviorType::kSelfDestruct) {
		statsChanged |= ImGui::DragFloat("自爆の開始距離", &stats.selfDestructTriggerDistance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("爆発までの時間", &stats.selfDestructFuseDuration, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("爆発半径", &stats.selfDestructRadius, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::Checkbox("プレイヤーの前方に出現", &stats.selfDestructSpawnInFront);
		if (stats.selfDestructSpawnInFront) {
			statsChanged |= ImGui::DragFloat("前方への出現距離", &stats.selfDestructSpawnDistance, 0.1f, 0.0f, 1000.0f);
		}
	} else if (stats.behavior == EnemyBehaviorType::kTornadoBoss) {
		statsChanged |= ImGui::DragFloat("竜巻の開始距離", &stats.bossTornadoTriggerDistance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("竜巻の予兆時間", &stats.bossTornadoWindup, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("竜巻の硬直時間", &stats.bossTornadoRecovery, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragInt("竜巻の数", &stats.bossTornadoCount, 1.0f, 1, 16);
		statsChanged |= ImGui::DragFloat("竜巻の初期半径", &stats.bossTornadoInitialRadius, 0.1f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("竜巻の角速度", &stats.bossTornadoAngularSpeed, 0.1f, -20.0f, 20.0f);
		statsChanged |= ImGui::DragFloat("竜巻の半径方向の速度", &stats.bossTornadoRadialSpeed, 0.005f, 0.0f, 5.0f);
		statsChanged |= ImGui::DragFloat("竜巻の大きさ", &stats.bossTornadoSize, 0.05f, 0.01f, 10.0f);
		statsChanged |= ImGui::DragFloat("竜巻の寿命", &stats.bossTornadoLifeTime, 0.1f, 0.0f, 30.0f);
		statsChanged |= ImGui::DragFloat("竜巻の攻撃倍率", &stats.bossTornadoAttackMultiplier, 0.05f, 0.0f, 10.0f);
		ImGui::SeparatorText("収束竜巻パターン");
		statsChanged |= ImGui::DragInt("収束竜巻の数", &stats.bossConvergingTornadoCount, 1.0f, 1, 24);
		statsChanged |= ImGui::DragFloat("収束竜巻の初期半径", &stats.bossConvergingTornadoInitialRadius, 0.1f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("収束竜巻の角速度", &stats.bossConvergingTornadoAngularSpeed, 0.1f, -20.0f, 20.0f);
		statsChanged |= ImGui::DragFloat("収束竜巻の半径方向の速度", &stats.bossConvergingTornadoRadialSpeed, 0.005f, 0.0f, 5.0f);
		statsChanged |= ImGui::DragFloat("収束竜巻の大きさ", &stats.bossConvergingTornadoSize, 0.05f, 0.01f, 10.0f);
		statsChanged |= ImGui::DragFloat("収束竜巻の寿命", &stats.bossConvergingTornadoLifeTime, 0.1f, 0.0f, 30.0f);
		statsChanged |= ImGui::DragFloat("収束竜巻の攻撃倍率", &stats.bossConvergingTornadoAttackMultiplier, 0.05f, 0.0f, 10.0f);
		ImGui::SeparatorText("巨大追尾竜巻パターン");
		statsChanged |= ImGui::DragFloat("巨大竜巻の速度", &stats.bossGiantTornadoSpeed, 0.005f, 0.0f, 5.0f);
		statsChanged |= ImGui::DragFloat("巨大竜巻の大きさ", &stats.bossGiantTornadoSize, 0.1f, 0.01f, 20.0f);
		statsChanged |= ImGui::DragFloat("巨大竜巻の寿命", &stats.bossGiantTornadoLifeTime, 0.1f, 0.0f, 30.0f);
		statsChanged |= ImGui::DragFloat("巨大竜巻の攻撃倍率", &stats.bossGiantTornadoAttackMultiplier, 0.05f, 0.0f, 10.0f);
		statsChanged |= ImGui::DragFloat("巨大竜巻の出現オフセット", &stats.bossGiantTornadoSpawnOffset, 0.1f, 0.0f, 100.0f);
	} else if (stats.behavior == EnemyBehaviorType::kNightSlashBoss) {
		// 連続斬りの開始距離、予兆、移動、切り返し、フィニッシュを個別に調整する。
		statsChanged |= ImGui::DragFloat("連続攻撃の開始距離", &stats.comboTriggerDistance, 0.1f, 0.0f, 1000.0f);
		statsChanged |= ImGui::DragFloat("連続攻撃の予兆時間", &stats.comboWindup, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("連続攻撃のダッシュ速度", &stats.comboDashSpeed, 0.005f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("連続攻撃のダッシュ時間", &stats.comboDashDuration, 0.01f, 0.01f, 100.0f);
		statsChanged |= ImGui::DragFloat("斬撃の停止時間", &stats.comboSlashPause, 0.01f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("連続攻撃後の硬直時間", &stats.comboRecovery, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragFloat("横方向オフセット", &stats.comboSideOffset, 0.05f, 0.0f, 100.0f);
		statsChanged |= ImGui::DragInt("ダッシュ回数", &stats.comboDashCount, 1.0f, 1, 12);
		statsChanged |= ImGui::DragFloat("とどめの速度倍率", &stats.finisherSpeedMultiplier, 0.05f, 1.0f, 5.0f);
		// 連続斬り後に循環する全方位弾幕と扇状弾幕の共通パラメーター。
		ImGui::SeparatorText("遠距離攻撃パターン");
		statsChanged |= ImGui::DragFloat("遠距離攻撃の予兆時間", &stats.bossRangedWindup, 0.05f, 0.0f, 10.0f);
		statsChanged |= ImGui::DragFloat("遠距離攻撃の波の間隔", &stats.bossRangedInterval, 0.01f, 0.01f, 10.0f);
		statsChanged |= ImGui::DragInt("遠距離攻撃の波数", &stats.bossRangedWaves, 1.0f, 1, 20);
		statsChanged |= ImGui::DragInt("放射状の弾数", &stats.bossRadialShotCount, 1.0f, 1, 64);
		statsChanged |= ImGui::DragInt("狙い撃ちの扇状弾数", &stats.bossAimedShotCount, 1.0f, 1, 31);
		statsChanged |= ImGui::SliderAngle("狙い撃ちの弾間隔", &stats.bossAimedSpreadAngle, 0.0f, 45.0f);
		statsChanged |= ImGui::DragFloat("弾の攻撃倍率", &stats.bossProjectileAttackMultiplier, 0.05f, 0.0f, 5.0f);
		statsChanged |= ImGui::DragFloat("ボス弾の速度", &stats.projectileSpeed, 0.005f, 0.0f, 5.0f);
		statsChanged |= ImGui::DragFloat("ボス弾の大きさ", &stats.projectileSize, 0.01f, 0.01f, 5.0f);
		statsChanged |= ImGui::DragFloat("ボス弾の寿命", &stats.projectileLifeTime, 0.1f, 0.0f, 30.0f);
	}
	statsChanged |= ImGui::DragFloat("毎分出現数", &stats.spawnsPerMinute, 0.1f, 0.0f, 10000.0f);
	statsChanged |= ImGui::DragInt("経験値を落とす", &stats.experience, 1.0f, 0, 100000);
	statsChanged |= ImGui::SliderFloat("回復アイテムのドロップ率", &stats.healthItemDropChance, 0.0f, 1.0f, "%.2f");
	statsChanged |= ImGui::SliderFloat("経験値回収アイテムのドロップ率", &stats.collectExperienceItemDropChance, 0.0f, 1.0f, "%.2f");
	statsChanged |= ImGui::DragFloat("回復アイテムの回復量", &stats.healthItemHealAmount, 1.0f, 0.0f, 100000.0f);
	// 敵名ではなく定義データで、撃破時に強化報酬を生成する敵を指定する。
	statsChanged |= ImGui::Checkbox("ボス強化アイテムを落とす", &stats.dropsBossUpgrade);
	statsChanged |= ImGui::Checkbox("ベースカラーを上書き", &stats.overridesBaseColor);
	if (stats.overridesBaseColor) {
		// 固有色を持つ敵だけ編集欄を表示し、通常敵の設定項目を増やしすぎない。
		statsChanged |= ImGui::ColorEdit4("Enemy Base Color", &stats.baseColor.x);
	}

	const std::vector<std::string> experienceModels = CollectAllLoadedModelNames();
	if (!experienceModels.empty()) {
		int32_t experienceModelIndex = 0;
		for (int32_t index = 0; index < static_cast<int32_t>(experienceModels.size()); ++index) {
			if (experienceModels[index] == stats.experienceModelFilePath) {
				experienceModelIndex = index;
				break;
			}
		}
		std::vector<std::string> experienceModelLabels;
		experienceModelLabels.reserve(experienceModels.size());
		for (const std::string& modelName : experienceModels) {
			Model* model = ModelManager::GetInstance()->FindModel(modelName);
			experienceModelLabels.push_back(model && model->GetIsAnimation() ? "［アニメーション］" + modelName : "［モデル］" + modelName);
		}
		std::vector<const char*> experienceModelLabelPointers = MakeLabelPointers(experienceModelLabels);
		if (ImGui::Combo("経験値アイテムのモデル", &experienceModelIndex, experienceModelLabelPointers.data(), static_cast<int32_t>(experienceModelLabelPointers.size()))) {
			stats.experienceModelFilePath = experienceModels[experienceModelIndex];
			statsChanged = true;
		}
	}
	if (statsChanged) {
		enemy->ApplyStats(stats);
	}

	float currentHealth = enemy->GetCurrentHealth();
	if (ImGui::DragFloat("現在HPを編集", &currentHealth, 0.1f, 0.0f, stats.health)) {
		enemy->SetCurrentHealth(currentHealth);
	}

	ImGui::Separator();
	ImGui::InputText("能力強化アイテム名", enemyTypeNameBuffer_.data(), enemyTypeNameBuffer_.size());
	if (ImGui::Button("敵の種類を保存")) {
		const std::string saveTypeName = enemyTypeNameBuffer_.data();
		if (!saveTypeName.empty()) {
			enemy->SetEnemyTypeName(saveTypeName);
		}
		SaveEnemyStats(enemy->GetEnemyTypeName(), enemy->GetStats());
	}

	ImGui::End();
#endif
}

} // namespace SVEngine


