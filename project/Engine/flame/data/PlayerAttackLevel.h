#pragma once

#include <cstdint>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace SVEngine {

/// <summary>プレイヤー攻撃レベルの有効値と変換規則を一元管理します。</summary>
namespace playerAttackLevel {

inline constexpr int32_t kMinNormalLevel = 1;
inline constexpr std::string_view kDefault = "1";
inline constexpr std::string_view kSuper = "super";
inline constexpr auto kValues = std::to_array<std::string_view>({kDefault, "2", "3", "4", "5", kSuper});
inline constexpr int32_t kMaxNormalLevel = static_cast<int32_t>(kValues.size()) - 1;

inline bool IsValid(const std::string_view& value) {
	for (const std::string_view candidate : kValues) {
		if (candidate == value) return true;
	}
	return false;
}

inline bool IsSuper(const std::string_view& value) {
	return value == kSuper;
}

inline std::string Normalize(const std::string_view& value) {
	return IsValid(value) ? std::string(value) : std::string(kDefault);
}

inline int32_t ToPowerRank(const std::string_view& value) {
	// superは通常Lv5の次として扱い、不正値は既定のLv1へ戻す。
	if (IsSuper(value)) return kMaxNormalLevel + 1;
	if (value.size() == 1) {
		const int32_t rank = value.front() - '0';
		if (rank >= kMinNormalLevel && rank <= kMaxNormalLevel) return rank;
	}
	return kMinNormalLevel;
}

inline std::vector<std::string> GetValues() {
	std::vector<std::string> values;
	values.reserve(kValues.size());
	for (const std::string_view value : kValues) values.emplace_back(value);
	return values;
}

} // namespace playerAttackLevel

} // namespace SVEngine
