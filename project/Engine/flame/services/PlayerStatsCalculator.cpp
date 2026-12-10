#include "services/PlayerStatsCalculator.h"

#include "repositories/PlayerStatusRepository.h"

namespace SVEngine {

PlayerStats ApplyPlayerStatusItems(
	const PlayerStats& baseStats,
	const PlayerStatusItemDefinitions& definitions) {
	struct StatusTarget {
		PlayerStatusItemType type;
		float PlayerStats::* field;
	};
	static constexpr StatusTarget kStatusTargets[] = {
		{PlayerStatusItemType::kAttack, &PlayerStats::attack},
		{PlayerStatusItemType::kHealth, &PlayerStats::health},
		{PlayerStatusItemType::kAttackSpeed, &PlayerStats::attackSpeed},
		{PlayerStatusItemType::kSpeed, &PlayerStats::speed},
		{PlayerStatusItemType::kDefense, &PlayerStats::defense},
		{PlayerStatusItemType::kAttackSize, &PlayerStats::attackSize},
		{PlayerStatusItemType::kExperience, &PlayerStats::experienceCorrection},
	};

	PlayerStats effectiveStats = baseStats;
	for (const PlayerStatusSlot& slot : baseStats.statusSlots) {
		if (!slot.enabled || slot.statusName.empty()) {
			continue;
		}
		const auto definition = definitions.find(slot.statusName);
		if (definition == definitions.end()) {
			// 未知の名前は能力を変えず、破損データから既定アイテムを誤適用しない。
			continue;
		}
		const PlayerStatusItemStats& itemStats = definition->second;
		const float amount = itemStats.levelAmounts[PlayerStatusSlotLevelToIndex(slot.level)];
		for (const auto& target : kStatusTargets) {
			if (target.type == itemStats.type) {
				effectiveStats.*(target.field) += amount;
				break;
			}
		}
	}
	return effectiveStats;
}

} // namespace SVEngine
