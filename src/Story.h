#pragma once
// How far gone the bodies are that the game's makers placed dead, when you first see them. No game types here.
#include <algorithm>
#include <cstdint>

namespace Story
{
	enum class Stage : std::uint8_t
	{
		kFresh,
		kStiff,
		kSwollen,
		kRotting,
		kDried,
		kSkeleton,
		kFrozen,
		kNone
	};

	constexpr const char* kNames[]{ "fresh", "stiff", "swollen", "rotting", "dried out", "skeleton", "frozen", "none" };
	constexpr const char* kFiles[]{ "Skyrim.esm", "Dawnguard.esm", "Dragonborn.esm" };

	struct Listed
	{
		std::uint8_t  file;
		std::uint32_t id;
		Stage         stage;
	};

	struct Switch
	{
		std::uint8_t  file;
		std::uint32_t id;
	};

	struct Tied
	{
		std::uint8_t  file;
		std::uint32_t id;
		std::uint8_t  which;
		bool          whenOff;
	};

#include "StoryList.inc"

	// What kind of place a nameless body lies in
	enum class Kind : std::uint8_t
	{
		kLived,  // people live there, and would bury it soon
		kCamp,   // bandits, soldiers, mages, vampires. And out in the open
		kLair,   // animals and monsters
		kOld     // tombs and ruins
	};

	constexpr const char* kKinds[]{ "where people live", "a camp or outside", "a lair", "a tomb or ruin" };

	// Always the same for the same body, 0 to 1
	constexpr float Roll(std::uint32_t a_seed)
	{
		std::uint32_t x = a_seed + 0x9E3779B9u;
		x = (x ^ (x >> 16)) * 0x85EBCA6Bu;
		x = (x ^ (x >> 13)) * 0xC2B2AE35u;
		x ^= x >> 16;
		return static_cast<float>(x >> 8) / 16777216.0f;
	}

	constexpr Stage ByPlace(Kind a_kind, float a_roll)
	{
		// Stiff, swollen, rotting, dried out. What is left are skeletons
		constexpr float shares[][4]{ { 0.60f, 0.40f, 0.0f, 0.0f }, { 0.25f, 0.40f, 0.30f, 0.05f }, { 0.15f, 0.30f, 0.45f, 0.08f }, { 0.05f, 0.15f, 0.35f, 0.30f } };
		float           sum = 0.0f;
		for (int i = 0; i < 4; ++i) {
			sum += shares[static_cast<int>(a_kind)][i];
			if (a_roll < sum - 1e-5f) {
				return static_cast<Stage>(static_cast<int>(Stage::kStiff) + i);
			}
		}
		return a_kind == Kind::kLived ? Stage::kSwollen : a_kind == Kind::kCamp ? Stage::kDried : Stage::kSkeleton;
	}

	struct Times
	{
		float rigorFull, rigorEnd, bloatStart, bloatFull, rotStart, rotFull, dried, skeleton;
	};

	// The hour within a stage, so that it fits at every speed
	constexpr float HourOf(Stage a_stage, const Times& a_times, float a_roll)
	{
		const auto between = [&](float a_from, float a_to) { return a_from + (a_to - a_from) * a_roll; };
		switch (a_stage) {
		case Stage::kStiff:
			return between(a_times.rigorFull, (a_times.rigorFull + a_times.rigorEnd) * 0.5f);
		case Stage::kSwollen:
			return between((a_times.bloatStart + a_times.bloatFull) * 0.5f, a_times.bloatFull + (a_times.rotStart - a_times.bloatFull) * 0.5f);
		case Stage::kRotting:
			return between((a_times.rotStart + a_times.rotFull) * 0.5f, a_times.rotFull + (a_times.dried - a_times.rotFull) * 0.5f);
		case Stage::kDried:
			return between(a_times.dried, a_times.dried + (a_times.skeleton - a_times.dried) * 0.5f);
		case Stage::kSkeleton:
			return a_times.skeleton + 1.0f;
		default:
			return 0.0f;
		}
	}
}
