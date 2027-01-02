// Rigor Mortis - A Corpse Overhaul (first called Stages of Death). 1.8.4: bodies stiffen with time, freeze on snow and thaw somewhere warm.
// A ragdoll's joints have a friction limit: the torque below which they do not turn. Raising it makes a body stiff in the
// pose it lies in, and a hard enough pull still bends it. In rigor mortis, a joint bent far enough gets its own friction
// back and stays loose. The game makes the joints anew each time a body loads, so only the state of each body is saved.

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <set>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Windows.h>

#include "Crows.h"
#include "Light.h"
#include "Paint.h"
#include "Story.h"
#include "Tone.h"
#include "Maggots.h"
#include "Wounds.h"
#include "Hide.h"

SKSEPluginInfo(
	.Version = REL::Version{ 1, 8, 2, 0 },
	.Name = "RigorMortis",
	.Author = "A.V.G.V.S",
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary);

using namespace std::literals;

namespace
{
	struct Settings
	{
		// Game hours. Which speed: 1 = quick, 2 = realistic, 3 = the times in the file
		float speed = 1.0f;
		float last = 0.0f;  // the stage where bodies stop: 0 = none, 1 = swollen, 2 = rotten, 3 = dried out
		float rigorStart = 2.0f;
		float rigorFull = 6.0f;
		float rigorEnd = 12.0f;
		float rot = 12.0f;    // these two only with Immersive Death Cycle
		float bones = 36.0f;
		// People
		bool  people = true;
		bool  raisedRot = true;  // the raised dead look as rotten as they were
		float bloatStart = 12.0f;
		float bloatFull = 30.0f;
		float rotStart = 36.0f;
		float rotFull = 72.0f;
		float draugr = 120.0f;
		float skeleton = 216.0f;
		float swell = 1.0f;
		float rotTiles = 2.0f;
		float pale = 0.35f;
		bool  skeletonHair = true;
		bool  fluids = true;
		float fluidStart = 24.0f;
		bool  wounds = true;
		float woundDepth = 2.2f;
		float woundChance = 0.55f;
		float maggots = 1.0f;
		float flies = 1.0f;
		float flyVolume = 1.0f;
		float crows = 1.0f;
		float crowVolume = 1.0f;
		float testHoles = -1.0f;  // only for tests: 0 to 3, the same for everyone
		float lightFrost = 2.0f;
		float frozen = 6.0f;
		// How fast frost comes and goes, in hours of frost per game hour
		float onSnow = 1.0f;
		float snowyLand = 0.75f;
		float snowfallOnly = 0.5f;
		float snowfallExtra = 0.5f;
		float thawOutside = 1.0f;
		float thawIndoors = 2.0f;
		float thawDungeon = 0.5f;
		float thawFire = 6.0f;
		float fireDistance = 300.0f;
		// Stiffness
		float rigorTorque = 100.0f;
		float frozenTorque = 20000.0f;
		float breakAngle = 25.0f;
		float snapTorque = 1500.0f;
		float snapAngle = 8.0f;
		bool  snap = true;
		// Look
		float firstAmount = 0.6f;  // light frost
		float lightAmount = 0.6f;  // frozen solid
		float solidAmount = 0.0f;  // 0 = a frozen body keeps the light frost, and what it wears can still be seen
		float edge = 0.2f;
		float brightness = 0.65f;
		float dimInDark = 1.0f;
		float tiles = 3.0f;
		float fade = 3.0f;

		// Bodies the game may not clear away. Experimental
		bool  keep = false;
		bool  tuck = true;  // bones that lie under clothes are left out, as they would come through
		bool  old = true;  // those placed dead by the game's makers begin at a stage that fits their story
		float keepMost = 300.0f;
		float keepAround = 100.0f;  // of those, in the loaded area. These cost time, the others don't

		// Keys for testing, off unless they are in the settings file
		std::uint32_t key = 0;
		std::uint32_t nextKey = 0;
		std::uint32_t patternKey = 0;
		std::uint32_t allKey = 0;
		bool          details = false;  // write everything to the log
	} settings;

	void LoadSettings()
	{
		constexpr auto path = "Data\\SKSE\\Plugins\\RigorMortis.ini";
		const auto     number = [](const char* a_section, const char* a_name, float& a_value) {
			char buffer[64]{};
			GetPrivateProfileStringA(a_section, a_name, "", buffer, sizeof(buffer), path);
			char*       end = nullptr;
			const float value = std::strtof(buffer, &end);
			if (end != buffer && std::isfinite(value) && value >= 0.0f) {
				a_value = value;
			}
		};
		const auto flag = [&](const char* a_section, const char* a_name, bool& a_value) {
			float value = a_value ? 1.0f : 0.0f;
			number(a_section, a_name, value);
			a_value = value != 0.0f;
		};
		number("Speed", "iSpeed", settings.speed);
		number("Speed", "iLastStage", settings.last);
		const Settings quick;
		const auto     times = [&](std::initializer_list<float> a_values) {
			auto value = a_values.begin();
			for (const auto time : { &settings.rigorStart, &settings.rigorFull, &settings.rigorEnd, &settings.rot, &settings.bones, &settings.bloatStart, &settings.bloatFull,
					 &settings.fluidStart, &settings.rotStart, &settings.rotFull, &settings.draugr, &settings.skeleton }) {
				*time = *value++;
			}
		};
		if (settings.speed == 2.0f) {
			// A body outside in mild weather
			times({ 3, 12, 36, 120, 720, 48, 120, 144, 240, 600, 1080, 2880 });
		} else {
			times({ quick.rigorStart, quick.rigorFull, quick.rigorEnd, quick.rot, quick.bones, quick.bloatStart, quick.bloatFull, quick.fluidStart, quick.rotStart, quick.rotFull, quick.draugr, quick.skeleton });
		}
		if (settings.speed == 3.0f) {
			number("Times", "fRigorStarts", settings.rigorStart);
			number("Times", "fRigorFull", settings.rigorFull);
			number("Times", "fRigorEnds", settings.rigorEnd);
			number("Times", "fAnimalsRot", settings.rot);
			number("Times", "fAnimalsBones", settings.bones);
			number("Times", "fBloatStarts", settings.bloatStart);
			number("Times", "fBloatFull", settings.bloatFull);
			number("Times", "fFluidsStart", settings.fluidStart);
			number("Times", "fRotStarts", settings.rotStart);
			number("Times", "fRotFull", settings.rotFull);
			number("Times", "fDraugr", settings.draugr);
			number("Times", "fSkeleton", settings.skeleton);
		}
		flag("Support", "bFullLog", settings.details);
		flag("Bodies", "iKeepBodies", settings.keep);
		flag("Bodies", "bOldBodies", settings.old);
		number("Bodies", "iMostKept", settings.keepMost);
		settings.keepMost = std::clamp(settings.keepMost, 1.0f, 1000.0f);
		number("Bodies", "iMostAround", settings.keepAround);
		settings.keepAround = std::clamp(settings.keepAround, 1.0f, 200.0f);
		flag("People", "bPeopleRot", settings.people);
		flag("People", "bRaisedStayRotten", settings.raisedRot);
		number("People", "fRotTiles", settings.rotTiles);
		number("People", "fPaleness", settings.pale);
		flag("People", "bSkeletonHair", settings.skeletonHair);
		flag("People", "bHideUnderClothes", settings.tuck);
		flag("People", "bFluids", settings.fluids);
		flag("People", "bWounds", settings.wounds);
		number("People", "fWoundDepth", settings.woundDepth);
		number("People", "fWoundChance", settings.woundChance);
		number("People", "fMaggots", settings.maggots);
		number("People", "fFlies", settings.flies);
		number("People", "fFlyVolume", settings.flyVolume);
		number("Crows", "fCrows", settings.crows);
		number("Crows", "fCrowVolume", settings.crowVolume);
		number("Test", "iHoles", settings.testHoles);
		number("People", "fSwelling", settings.swell);
		number("Times", "fLightFrost", settings.lightFrost);
		number("Times", "fFrozenSolid", settings.frozen);
		number("Cold", "fOnSnow", settings.onSnow);
		number("Cold", "fSnowyLand", settings.snowyLand);
		number("Cold", "fSnowfallOnly", settings.snowfallOnly);
		number("Cold", "fSnowfallExtra", settings.snowfallExtra);
		number("Thaw", "fOutside", settings.thawOutside);
		number("Thaw", "fWarmInterior", settings.thawIndoors);
		number("Thaw", "fDungeon", settings.thawDungeon);
		number("Thaw", "fFire", settings.thawFire);
		number("Thaw", "fFireDistance", settings.fireDistance);
		number("Stiffness", "fRigorTorque", settings.rigorTorque);
		number("Stiffness", "fFrozenTorque", settings.frozenTorque);
		number("Stiffness", "fBreakAngle", settings.breakAngle);
		number("Stiffness", "fSnapTorque", settings.snapTorque);
		number("Stiffness", "fSnapAngle", settings.snapAngle);
		flag("Stiffness", "bSnapFrozenLimbs", settings.snap);
		number("Look", "fFirstFrost", settings.firstAmount);
		number("Look", "fLightFrost", settings.lightAmount);
		number("Look", "fSolidFrost", settings.solidAmount);
		number("Look", "fFrostEdge", settings.edge);
		number("Look", "fFrostBrightness", settings.brightness);
		number("Look", "fDimInDark", settings.dimInDark);
		number("Look", "fFrostTiles", settings.tiles);
		number("Look", "fFrostFadeIn", settings.fade);
		// Each stage has to come after the one before
		settings.rigorFull = (std::max)(settings.rigorFull, settings.rigorStart + 0.1f);
		settings.rigorEnd = (std::max)(settings.rigorEnd, settings.rigorFull + 0.1f);
		settings.bones = (std::max)(settings.bones, settings.rot + 0.1f);
		settings.bloatStart = (std::max)(settings.bloatStart, 0.1f);
		settings.bloatFull = (std::max)(settings.bloatFull, settings.bloatStart + 0.1f);
		settings.rotStart = (std::max)(settings.rotStart, settings.bloatFull + 0.1f);
		settings.rotFull = (std::max)(settings.rotFull, settings.rotStart + 0.1f);
		settings.draugr = (std::max)(settings.draugr, settings.rotStart + 0.1f);
		settings.skeleton = (std::max)(settings.skeleton, settings.draugr + 0.1f);
		settings.lightFrost = (std::max)(settings.lightFrost, 0.1f);
		settings.frozen = (std::max)(settings.frozen, settings.lightFrost + 0.1f);
	}

	void SetUpLog()
	{
		auto dir = SKSE::log::log_directory();
		if (!dir) {
			return;
		}
		auto file = *dir / "RigorMortis.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(file.string(), true);
		auto log = std::make_shared<spdlog::logger>("log", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S] %v");
	}

	enum class Stage
	{
		kLimp,
		kStiff,  // rigor mortis, light frost or both
		kFrozen
	};

	struct Joint
	{
		const void*   data = nullptr;  // which joint object these belong to; it changes when the body is loaded anew
		float         ownTorque = 0.0f;
		RE::hkMatrix3 pose{};  // of one bone relative to the other, when it stiffened
		bool          loose = false;    // rigor: broken, moves freely
		float         weak = 1.0f;      // lower once it has stiffened again after being broken
		float         brokeAt = 0.0f;   // hours of the body's clock
		bool          snapped = false;  // frozen: the limb has been asked to come off
		bool          posed = false;    // the pose above is set
	};

	struct Body
	{
		// Saved
		float                                  clock = 0.0f;    // hours of decay. Frost slows it and stops it
		float                                  frost = 0.0f;    // hours of frost
		float                                  updated = 0.0f;  // when the two above were worked out, in days of the game's calendar
		RE::FormID                             race = 0;        // the game reuses the numbers of bodies that are gone
		std::unordered_map<std::string, Joint> joints;
		float                                  leaked = 0.0f;  // the stain it left on the ground, 0 to 1
		RE::NiPoint3                           spot;           // where that is
		RE::FormID                             space = 0;      // and in which interior or world
		std::optional<Story::Stage>            given;          // what the list said when it began, if it was placed dead. Empty = not known
		float                                  givenAt = 0.0f; // the hour it began at

		// Worked out again after loading
		Stage stage = Stage::kLimp;
		float stiffness = 0.0f;  // 0 to 1
		float settle = 1.0f;     // seconds until a body that just loaded has come to lie as it was
		bool  loaded = false;
		bool  person = false;  // one that rots by our own means
		bool  beast = false;   // a beast we have no body for: only its own skin dries
		int   shape = -1;      // the body it wears: own, draugr, skeleton. -1 = not looked at yet
		bool  walks = false;   // raised from the dead. It keeps its look, and goes on rotting from there when it falls again
		bool  letGo = false;   // was kept, and no longer is. Saved with the list of those
		bool  raised = false;  // its joints have more friction than their own
		std::string_view why;  // what its place was last called, for the log
	};

	std::mutex                           lock;  // for all below, and the frost
	std::unordered_map<RE::FormID, Body> bodies;
	std::mutex                           deathLock;
	std::unordered_map<RE::FormID, float> deaths;  // since the last look, and when, in days

	float Now()  // in days
	{
		const auto calendar = RE::Calendar::GetSingleton();
		return calendar ? calendar->GetCurrentGameTime() : 0.0f;
	}

	// Not the game's own IsDead: Knockout Extensions makes that say yes for people who are only knocked out, and they rotted
	bool IsDead(const RE::Actor& a_actor)
	{
		switch (a_actor.AsActorState()->GetLifeState()) {
		case RE::ACTOR_LIFE_STATE::kDying:
		case RE::ACTOR_LIFE_STATE::kDead:
		case RE::ACTOR_LIFE_STATE::kRecycle:
			return true;
		default:
			return false;
		}
	}

	const char* TypeName(const RE::hkpConstraintData* a_data)
	{
		static const auto ragdoll = REL::Relocation<std::uintptr_t>(RE::VTABLE_hkpRagdollConstraintData[0]).address();
		static const auto hinge = REL::Relocation<std::uintptr_t>(RE::VTABLE_hkpLimitedHingeConstraintData[0]).address();
		static const auto malleable = REL::Relocation<std::uintptr_t>(RE::VTABLE_hkpMalleableConstraintData[0]).address();
		const auto        table = *reinterpret_cast<const std::uintptr_t*>(a_data);
		return table == ragdoll ? "ragdoll" : table == hinge ? "hinge" : table == malleable ? "malleable" : nullptr;
	}

	// The friction part of a joint, or nothing if it is of a kind that has none
	RE::hkpAngFrictionConstraintAtom* Friction(RE::hkpConstraintData* a_data)
	{
		for (int depth = 0; a_data && depth < 2; ++depth) {
			const auto                        type = TypeName(a_data);
			RE::hkpAngFrictionConstraintAtom* atom = nullptr;
			if (!type) {
				return nullptr;
			}
			if (*type == 'r') {
				atom = &static_cast<RE::hkpRagdollConstraintData*>(a_data)->atoms.angFriction;
			} else if (*type == 'h') {
				atom = &static_cast<RE::hkpLimitedHingeConstraintData*>(a_data)->atoms.angFriction;
			} else {  // a softened joint: the real one is its first member
				a_data = *reinterpret_cast<RE::hkpConstraintData**>(reinterpret_cast<std::uintptr_t>(a_data) + sizeof(RE::hkpConstraintData));
				continue;
			}
			return atom->type == RE::hkpConstraintAtom::AtomType::kAngFriction ? atom : nullptr;
		}
		return nullptr;
	}

	void ForEachJoint(RE::NiAVObject* a_object, const std::function<void(const std::string&, RE::hkpConstraintInstance*)>& a_function)
	{
		if (!a_object) {
			return;
		}
		const auto collision = a_object->collisionObject ? a_object->collisionObject->AsBhkNiCollisionObject() : nullptr;
		const auto wrapper = collision && collision->body ? collision->body->AsBhkRigidBody() : nullptr;
		if (const auto rigid = wrapper ? static_cast<RE::hkpRigidBody*>(wrapper->referencedObject.get()) : nullptr; rigid && rigid->world) {
			// CommonLib keeps the members of this array private; this is the same layout, open
			const auto& list = reinterpret_cast<const RE::hkpEntity::SmallArraySerializeOverrideType&>(rigid->constraintsMaster);
			for (std::uint16_t i = 0; i < list.size; ++i) {
				const auto joint = static_cast<const RE::hkConstraintInternal*>(list.data)[i].constraint;
				if (joint && joint->data && joint->entities[0] && joint->entities[1]) {
					a_function(fmt::format("{} {}", a_object->name.c_str() ? a_object->name.c_str() : "", i), joint);
				}
			}
		}
		if (const auto node = a_object->AsNode()) {
			for (const auto& child : node->GetChildren()) {
				ForEachJoint(child.get(), a_function);
			}
		}
	}

	RE::hkMatrix3 Pose(const RE::hkpConstraintInstance* a_joint)
	{
		const auto&  a = a_joint->entities[0]->motion.motionState.transform.rotation;
		const auto&  b = a_joint->entities[1]->motion.motionState.transform.rotation;
		const __m128 left[3]{ a.col0.quad, a.col1.quad, a.col2.quad };
		const __m128 right[3]{ b.col0.quad, b.col1.quad, b.col2.quad };
		RE::hkMatrix3 result{};
		__m128*       out[3]{ &result.col0.quad, &result.col1.quad, &result.col2.quad };
		for (int column = 0; column < 3; ++column) {
			alignas(16) float value[4]{};
			for (int row = 0; row < 3; ++row) {
				value[row] = _mm_cvtss_f32(_mm_dp_ps(left[row], right[column], 0x71));
			}
			*out[column] = _mm_load_ps(value);
		}
		return result;
	}

	float Degrees(const RE::hkMatrix3& a_from, const RE::hkMatrix3& a_to)
	{
		const float trace = _mm_cvtss_f32(_mm_dp_ps(a_from.col0.quad, a_to.col0.quad, 0x71)) +
		                    _mm_cvtss_f32(_mm_dp_ps(a_from.col1.quad, a_to.col1.quad, 0x71)) +
		                    _mm_cvtss_f32(_mm_dp_ps(a_from.col2.quad, a_to.col2.quad, 0x71));
		return std::acos(std::clamp((trace - 1.0f) * 0.5f, -1.0f, 1.0f)) * 57.29578f;
	}

	// How strong a joint is next to the others. The muscles that stiffen a hip are far bigger than those of an elbow.
	float Strength(std::string_view a_name)
	{
		static constexpr std::pair<std::string_view, float> kJoints[]{
			{ "Spine", 1.5f }, { "Pelvis", 1.5f }, { "Thigh", 1.3f }, { "Calf", 0.9f }, { "Foot", 0.4f }, { "Toe", 0.3f },
			{ "Clavicle", 0.7f }, { "UpperArm", 0.6f }, { "Forearm", 0.4f }, { "Hand", 0.2f }, { "Neck", 0.4f }, { "Head", 0.4f }, { "Tail", 0.3f }
		};
		for (const auto& [part, strength] : kJoints) {
			if (a_name.find(part) != std::string_view::npos) {
				return strength;
			}
		}
		return 1.0f;
	}

	// ---------- Dismembering Framework or Flesh and Steel, only if one of them is installed ----------
	enum class Cutter
	{
		kNone,
		kFramework,
		kFleshAndSteel
	};

	// With both, the framework cuts
	Cutter GetCutter()
	{
		static const Cutter installed = GetModuleHandleA("DismemberingFramework.dll") ? Cutter::kFramework :
		                                GetModuleHandleA("Dismemberment.dll")         ? Cutter::kFleshAndSteel :
		                                                                                Cutter::kNone;
		return installed;
	}

	bool CanCut()
	{
		return GetCutter() != Cutter::kNone && settings.snap;
	}

	// Flesh and Steel counts limbs: 1 right arm, 2 left arm, 3 right leg, 4 left leg, 5 the neck. 0 = none of them
	int LimbOf(std::string_view a_bone)
	{
		static constexpr std::pair<std::string_view, int> kLimbs[]{ { "NPC R Forearm", 1 }, { "NPC L Forearm", 2 }, { "NPC R Calf", 3 }, { "NPC L Calf", 4 }, { "NPC Neck", 5 },
			{ "Canine_RFrontLeg2", 1 }, { "Canine_LFrontLeg2", 2 }, { "Canine_RBackLeg2", 3 }, { "Canine_LBackLeg2", 4 }, { "Canine_Neck2", 5 } };
		const auto limb = std::ranges::find_if(kLimbs, [&](const auto& a_known) { return a_bone.starts_with(a_known.first); });
		return limb != std::end(kLimbs) ? limb->second : 0;
	}

	// The bones its asset packs have a stump and a severed limb for
	bool IsCuttable(std::string_view a_bone)
	{
		if (GetCutter() == Cutter::kFleshAndSteel) {
			return LimbOf(a_bone) != 0;
		}
		static constexpr std::string_view kBones[]{ "NPC L Calf", "NPC R Calf", "NPC L Forearm", "NPC R Forearm", "NPC Neck", "Canine_LBackLeg2",
			"Canine_RBackLeg2", "Canine_LFrontLeg2", "Canine_RFrontLeg2", "Canine_Neck2", "Canine_Tail1" };
		return std::ranges::any_of(kBones, [&](std::string_view a_known) { return a_bone.starts_with(a_known); });
	}

	// ---------- Other mods' layers ----------
	// Mudbound lays a mesh of dirt over the skin and keeps making a new one. It isn't skin, and it is left alone
	bool IsDirt(RE::BSGeometry* a_geometry)
	{
		return a_geometry->name == "MudboundShell";
	}

	// ---------- Loose pieces ----------
	// What Flesh and Steel cuts off is no item, only a model that hangs beside the one of the body and is named after it
	class Pieces
	{
	public:
		struct Piece
		{
			RE::NiPointer<RE::NiAVObject> model;
			bool                          fresh = true;  // not painted yet
		};

		// A few times a second, with the models of the bodies around
		void Look(const std::vector<std::pair<RE::NiAVObject*, RE::TESObjectCELL*>>& a_bodies)
		{
			std::unordered_set<RE::NiNode*> places;
			for (const auto& [model, cell] : a_bodies) {
				if (model && model->parent) {
					places.insert(model->parent);
				}
				const auto loaded = cell ? cell->GetRuntimeData().loadedData : nullptr;
				if (loaded && loaded->cell3D) {
					places.insert(loaded->cell3D.get());
				}
			}
			for (const auto& [id, list] : all) {
				for (const auto& piece : list) {
					if (piece.model->parent) {
						places.insert(piece.model->parent);  // the body may have been carried away from it
					}
				}
			}
			std::unordered_map<RE::FormID, std::vector<Piece>> found;
			for (const auto place : places) {
				for (const auto& child : place->GetChildren()) {
					const auto id = child ? OwnerOf(child->name.c_str()) : 0;
					if (!id) {
						continue;
					}
					const auto known = all.find(id);
					const bool old = known != all.end() && std::ranges::any_of(known->second, [&](const Piece& a_piece) { return a_piece.model == child && !a_piece.fresh; });
					found[id].push_back({ child, !old });
				}
			}
			for (const auto& [id, list] : found) {
				if (const auto known = all.find(id); known == all.end() || known->second.size() != list.size()) {
					SKSE::log::info("[{:08X}] {} loose pieces", id, list.size());
				}
			}
			all = std::move(found);
		}

		std::vector<Piece>* Of(RE::FormID a_body)
		{
			const auto it = all.find(a_body);
			return it != all.end() ? &it->second : nullptr;
		}

		void Forget()
		{
			all.clear();
		}

	private:
		static RE::FormID OwnerOf(const char* a_name)
		{
			constexpr std::string_view start = "G2CutPiece";
			const std::string_view     name(a_name ? a_name : "");
			RE::FormID                 id = 0;
			if (name.size() < start.size() + 8 || !name.starts_with(start)) {
				return 0;
			}
			const auto digits = name.data() + start.size();
			const auto end = std::from_chars(digits, digits + 8, id, 16);
			return end.ec == std::errc() && end.ptr == digits + 8 ? id : 0;
		}

		std::unordered_map<RE::FormID, std::vector<Piece>> all;
	} pieces;

	// ---------- Frost ----------
	// Every shape of a model has room for one layer painted over it, which spells use. The frost goes in there by hand and not
	// as one of the game's own effects: those start over when the model changes, such as when a limb comes off, and are
	// worked out again every frame. This one only changes while it grows.
	// How dark a layer has to be where its body lies. It follows the light softly, as when you come by with a torch
	struct Dimmer
	{
		float now = -1.0f;
		float want = 1.0f;
		float since = 1.0f;
		float told = -1.0f;

		// True = it has changed enough to be seen
		bool Follow(RE::FormID a_body, RE::TESObjectREFR* a_ref, float a_delta)
		{
			since += a_delta;
			if (since > 0.2f || now < 0.0f) {
				since = 0.0f;
				const auto model = a_ref ? a_ref->Get3D() : nullptr;
				if (const auto seen = model ? Light::At(model->worldBound.center) : std::nullopt) {
					want = Light::ShadeOf(*seen, settings.dimInDark);
					if (std::abs(want - told) > 0.08f) {
						told = want;
						SKSE::log::info("[{:08X}] light: ambient {:.2f}, sun {:.2f}, {} lamps {:.2f}, shade {:.2f}", a_body, seen->ambient, seen->sun, seen->count, seen->lamps, want);
					}
				}
			}
			const float before = now;
			now = now < 0.0f ? want : now + std::clamp(want - now, -a_delta * 1.5f, a_delta * 1.5f);
			return before < 0.0f || std::abs(now - set) > 0.01f || (now == want && set != now);
		}

		float set = -1.0f;  // what the layer has
	};

	class Frost
	{
	public:
		void Load()
		{
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_FrostFirst.dds", true, begin, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_FrostLight.dds", true, light, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_FrostSolid.dds", true, solid, false);
			SKSE::log::info("Frost textures: {}", begin && light && solid ? "ready" : "missing");
		}

		void Clear(RE::FormID a_actor)
		{
			const auto it = coats.find(a_actor);
			if (it == coats.end()) {
				return;
			}
			const auto wipe = [&](RE::BSShaderProperty* a_shader) {
				if (a_shader->effectData == it->second.paint) {
					a_shader->SetEffectShaderData(nullptr);
				}
			};
			for (const auto& handle : it->second.refs) {
				ForEachPart(handle.get().get(), wipe);
			}
			if (const auto loose = pieces.Of(a_actor)) {
				for (const auto& piece : *loose) {
					ForEachPart(piece.model.get(), wipe);
				}
			}
			coats.erase(it);
		}

		// In hours of frost. At once: when time has jumped, or the body just came into view
		void Set(RE::Actor* a_actor, float a_frost, bool a_atOnce)
		{
			const auto  id = a_actor->GetFormID();
			const bool  frozen = a_frost >= settings.frozen;
			const float first = settings.lightFrost * 0.5f;  // the first crystals show before it counts as frosted
			const bool  thick = frozen && settings.solidAmount > 0.0f;
			const float amount = thick ? settings.solidAmount : frozen ? settings.lightAmount : settings.firstAmount * std::clamp((a_frost - first) / settings.lightFrost, 0.0f, 1.0f);
			const auto& texture = thick ? solid : frozen ? light : begin;
			const auto  known = coats.find(id);
			if (!texture || (known == coats.end() && amount <= 0.0f)) {
				return;
			}
			auto& coat = known != coats.end() ? known->second : coats[id];
			if (!coat.paint) {
				coat.paint = RE::BSTSmartPointer<RE::BSEffectShaderData>(new RE::BSEffectShaderData());
			}
			const auto handle = a_actor->CreateRefHandle();
			if (std::ranges::find(coat.refs, handle) == coat.refs.end()) {
				coat.refs.push_back(handle);
			}
			auto&      paint = *coat.paint;
			const bool swap = paint.baseTexture != texture;
			if (!swap && !a_atOnce && std::abs(amount - coat.amount) < 0.02f && amount > 0.0f) {
				return;
			}
			if (amount <= 0.0f && coat.now <= 0.0f) {
				Clear(id);
				return;
			}
			if (!swap && !a_atOnce && amount == coat.amount) {
				return;  // on its way there
			}
			const float shade = std::clamp(settings.brightness, 0.0f, 1.0f);
			paint.baseTexture = texture;
			paint.fillColor = { shade, shade, shade, paint.fillColor.alpha };
			paint.rimColor = { shade, shade, shade, paint.fillColor.alpha };
			coat.full = thick ? settings.solidAmount : frozen ? settings.lightAmount : settings.firstAmount;
			coat.rim = frozen ? 1.0f : 0.4f;
			paint.edgeExponent = 2.0f;
			paint.uScale = paint.vScale = settings.tiles;
			paint.lighting = false;  // never true: the shader then takes how much it is lit from numbers the game does not set for a layer, and it flashes white
			coat.amount = amount;
			coat.age = a_atOnce ? settings.fade : 0.0f;
			coat.from = coat.now;
			Grow(coat, 0.0f);
			coat.changed = coat.changed || swap;
		}

		// And how thick it is
		std::pair<RE::BSTSmartPointer<RE::BSEffectShaderData>, float> PaintOf(RE::FormID a_actor) const
		{
			const auto it = coats.find(a_actor);
			return it != coats.end() ? std::pair{ it->second.paint, it->second.now } : std::pair{ RE::BSTSmartPointer<RE::BSEffectShaderData>(), 0.0f };
		}

		// A severed limb shares the coat of its body
		void Add(RE::FormID a_actor, RE::TESObjectREFR* a_limb)
		{
			if (const auto it = coats.find(a_actor); it != coats.end()) {
				const auto handle = a_limb->CreateRefHandle();
				if (std::ranges::find(it->second.refs, handle) == it->second.refs.end()) {
					it->second.refs.push_back(handle);
					it->second.changed = true;
				}
			}
		}

		void Update(float a_delta)
		{
			sinceSnow += a_delta;
			if (sinceSnow >= 0.25f) {
				sinceSnow = 0.0f;
				TakeOver();
			}
			for (auto& [id, coat] : coats) {
				Grow(coat, a_delta);
				if (const auto body = coat.refs.empty() ? nullptr : coat.refs.front().get(); coat.dimmer.Follow(id, body.get(), a_delta)) {
					coat.paint->baseFillScale = coat.dimmer.set = coat.dimmer.now;
					coat.changed = true;
				}
				int painted = 0;
				int  taken = 0;
				bool limb = false;
				bool fresh = false;
				const auto paint = [&](RE::BSShaderProperty* a_shader) {
					const bool other = a_shader->effectData && a_shader->effectData != coat.paint;
					if (!a_shader->effectData || ((coat.changed || fresh) && !other) || (other && limb && IsThick(coat))) {
						taken += other;
						a_shader->SetEffectShaderData(coat.paint);
						++painted;
					}
				};
				// What broke off a frozen body is as frozen as the rest: there the frost wins over the blood other mods put on it
				for (const auto& handle : coat.refs) {
					const auto ref = handle.get();
					limb = ref && !ref->As<RE::Actor>();
					ForEachPart(ref.get(), paint);
				}
				if (const auto loose = pieces.Of(id)) {
					limb = true;
					for (auto& piece : *loose) {
						fresh = piece.fresh;
						ForEachPart(piece.model.get(), paint);
						piece.fresh = false;
					}
				}
				if (painted && (painted != coat.logged || (taken && !coat.taken))) {
					SKSE::log::info("[{:08X}] frost on {} parts, {} of them on a limb and taken from another effect", id, painted, taken);
					coat.logged = painted;
				}
				coat.taken += taken;
				coat.changed = false;
			}
		}

		void Forget()
		{
			coats.clear();
		}

	private:
		struct Coat
		{
			RE::BSTSmartPointer<RE::BSEffectShaderData> paint;
			std::vector<RE::ObjectRefHandle>            refs;  // the body and its severed limbs
			Dimmer                                      dimmer;
			float                                       amount = 0.0f;
			float                                       rim = 1.0f;
			float                                       full = 1.0f;  // of the stage it is in
			float                                       from = 0.0f;
			float                                       now = 0.0f;
			float                                       age = 0.0f;
			bool                                        changed = false;
			int                                         logged = 0;  // parts, the last time it went to the log
			int                                         taken = 0;   // from other effects, on limbs
		};

		// Rain Ash And Snow Shaders lays snow on everyone while it snows. A shape has room for one layer only, so once the frost is
		// thick enough to be seen, that snow makes way for it. Every other effect, such as a spell, stays on a body, but not on a limb
		// that broke off it
		void TakeOver()
		{
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!lists || std::ranges::none_of(coats, [](const auto& a_entry) { return IsThick(a_entry.second); })) {
				return;
			}
			lists->ForEachShaderEffect([&](RE::ShaderReferenceEffect* a_effect) {
				const auto file = a_effect && !a_effect->finished && a_effect->effectData ? a_effect->effectData->GetFile(0) : nullptr;
				if (!file) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const bool weather = _stricmp(file->fileName, "RASS - Visual Effects.esl") == 0;
				const auto target = a_effect->target.get();
				if (!target || (!weather && target->As<RE::Actor>())) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (auto& [id, coat] : coats) {
					if (IsThick(coat) && std::ranges::find(coat.refs, a_effect->target) != coat.refs.end()) {
						a_effect->finished = true;  // the game takes it off, and then there is room
						SKSE::log::info("[{:08X}] effect {:08X} of {} on [{:08X}] made way for the frost", id, a_effect->effectData->GetFormID(), file->fileName, target->GetFormID());
						break;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		static bool IsThick(const Coat& a_coat)
		{
			return a_coat.now >= 0.3f * a_coat.full && a_coat.now > 0.0f;
		}

		static void Grow(Coat& a_coat, float a_delta)
		{
			a_coat.age += a_delta;
			const float part = settings.fade > 0.0f ? std::clamp(a_coat.age / settings.fade, 0.0f, 1.0f) : 1.0f;
			a_coat.now = std::lerp(a_coat.from, a_coat.amount, part);
			// The two base alphas alone don't make it thinner, so they stay as they are for the full look, and the colors fade
			const float full = (std::max)(0.01f, a_coat.full);
			const float share = std::clamp(a_coat.now / full, 0.0f, 1.0f);
			a_coat.paint->baseFillAlpha = full;
			a_coat.paint->baseRimAlpha = a_coat.rim * settings.edge * (std::min)(1.0f, full / (settings.solidAmount > 0.0f ? settings.solidAmount : 0.75f));
			if (std::abs(a_coat.paint->fillColor.alpha - share) > 0.004f || (share >= 1.0f && a_coat.paint->fillColor.alpha != 1.0f)) {
				a_coat.paint->fillColor.alpha = a_coat.paint->rimColor.alpha = share;
				a_coat.changed = true;
			}
		}

		static void ForEachPart(RE::TESObjectREFR* a_ref, const std::function<void(RE::BSShaderProperty*)>& a_function)
		{
			ForEachPart(a_ref ? a_ref->Get3D() : nullptr, a_function);
		}

		static void ForEachPart(RE::NiAVObject* a_model, const std::function<void(RE::BSShaderProperty*)>& a_function)
		{
			if (!a_model) {
				return;
			}
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto property = a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get();
				const auto shader = netimmerse_cast<RE::BSShaderProperty*>(property);
				if (shader && shader->AcceptsEffectData() && !IsDirt(a_geometry)) {
					a_function(shader);
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		RE::NiPointer<RE::NiTexture>         begin;
		RE::NiPointer<RE::NiTexture>         light;
		RE::NiPointer<RE::NiTexture>         solid;
		std::unordered_map<RE::FormID, Coat> coats;
		float                                sinceSnow = 0.0f;
	} frost;

	// ---------- The ground ----------
	// What it lies on: a ray straight down, and the landscape if that finds nothing it can name
	bool Below(RE::bhkWorld* a_world, float a_x, float a_y, float a_top, float a_bottom, float& a_height, RE::MATERIAL_ID* a_material = nullptr)
	{
		const float scale = RE::bhkWorld::GetWorldScale();
		for (int tries = 0; tries < 8 && a_top > a_bottom; ++tries) {
			RE::bhkPickData pick;
			pick.rayInput.from = RE::NiPoint3(a_x, a_y, a_top) * scale;
			pick.rayInput.to = RE::NiPoint3(a_x, a_y, a_bottom) * scale;
			pick.rayInput.filterInfo = static_cast<std::uint32_t>(RE::COL_LAYER::kCharController);
			a_world->PickObject(pick);
			if (!pick.rayOutput.HasHit()) {
				return false;
			}
			const auto thing = pick.rayOutput.rootCollidable;
			const auto layer = static_cast<RE::COL_LAYER>(thing->broadPhaseHandle.collisionFilterInfo & 0x7F);
			if (layer == RE::COL_LAYER::kBiped || layer == RE::COL_LAYER::kDeadBip || layer == RE::COL_LAYER::kBipedNoCC || layer == RE::COL_LAYER::kClutter) {
				a_top -= (a_top - a_bottom) * pick.rayOutput.hitFraction + 5.0f;  // the body itself, or something small under it: look below
				continue;
			}
			a_height = a_top - (a_top - a_bottom) * pick.rayOutput.hitFraction;
			if (a_material) {
				const auto shape = thing->shape;
				*a_material = shape && shape->userData ? shape->userData->GetMaterialID(pick.rayOutput.shapeKey) : RE::MATERIAL_ID::kNone;
			}
			return true;
		}
		return false;
	}

	RE::MATERIAL_ID Floor(RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_center)
	{
		if (const auto world = a_cell->GetbhkWorld()) {
			float height = 0.0f;
			auto  material = RE::MATERIAL_ID::kNone;
			if (Below(world, a_center.x, a_center.y, a_center.z + 20.0f, a_center.z - 200.0f, height, &material) && material != RE::MATERIAL_ID::kNone) {
				return material;
			}
		}
		const auto tes = RE::TES::GetSingleton();
		return a_cell->IsExteriorCell() && tes ? tes->GetLandMaterialType(a_center) : RE::MATERIAL_ID::kNone;
	}

	RE::FormID SpaceOf(RE::Actor* a_actor)
	{
		const auto cell = a_actor->GetParentCell();
		const auto world = a_actor->GetWorldspace();
		return !cell ? 0 : cell->IsInteriorCell() ? cell->GetFormID() : world ? world->GetFormID() : 0;
	}

	// ---------- Fluids: a stain on the ground ----------
	// A flat mesh with 13 x 13 points, each laid on the ground by itself. It belongs to the mod alone: the game doesn't save it,
	// so nothing of it stays behind. Its place and size are saved with the body
	class Stains
	{
	public:
		static constexpr int kSide = 13;
		static constexpr int kLooks = 7;  // wet, then drier and fainter. The last one before nothing is left

		// How dry it is at this hour: it stops spreading when the body is fully rotten, is dry when the body is, and only a shadow
		// when it is a skeleton. -1 = nothing left
		static int LookAt(float a_clock)
		{
			const auto part = [&](float a_from, float a_to) { return (a_clock - a_from) / (std::max)(0.1f, a_to - a_from); };
			if (a_clock <= settings.rotFull) {
				return 0;
			}
			if (a_clock < settings.draugr) {
				return part(settings.rotFull, settings.draugr) < 0.4f ? 0 : 1;
			}
			if (a_clock < settings.skeleton) {
				return 2 + (std::min)(2, static_cast<int>(part(settings.draugr, settings.skeleton) * 3.0f));
			}
			const float gone = part(settings.skeleton, settings.skeleton + (settings.skeleton - settings.draugr) * 0.5f);
			return gone < 0.5f ? 5 : gone < 1.0f ? 6 : -1;
		}

		// Called every second: does something only when the stain is missing or has grown
		void Show(RE::Actor* a_actor, const RE::NiPoint3& a_spot, float a_leaked, int a_look)
		{
			auto&      stain = all[a_actor->GetFormID()];
			const bool there = stain.model && stain.model->parent;
			if (stain.waiting || (std::abs(stain.leaked - a_leaked) < 0.01f && stain.look == a_look && (there || stain.failed))) {
				return;
			}
			// Many bodies can come into view at once: a few stains at a time
			const auto now = std::chrono::steady_clock::now();
			if (now - since > 100ms) {
				since = now;
				started = 0;
			}
			if (started >= 4) {
				return;
			}
			++started;
			stain.waiting = true;
			SKSE::GetTaskInterface()->AddTask([this, handle = a_actor->CreateRefHandle(), id = a_actor->GetFormID(), a_spot, a_leaked, a_look] {
				const std::scoped_lock guard{ lock };
				const auto             it = all.find(id);
				if (it == all.end()) {
					return;  // taken away in the meantime
				}
				it->second.waiting = false;
				it->second.leaked = a_leaked;
				if (it->second.look != a_look) {
					Detach(it->second.model);  // each look is a mesh of its own
					it->second.model.reset();
					it->second.look = a_look;
				}
				const auto ref = handle.get();
				it->second.failed = !ref || !ref->Is3DLoaded() || !Draw(ref.get(), it->second, a_spot, a_leaked);
			});
		}

		void Clear(RE::FormID a_id)
		{
			if (const auto it = all.find(a_id); it != all.end()) {
				Detach(it->second.model);
				all.erase(it);
			}
		}

		void Forget()
		{
			for (auto& [id, stain] : all) {
				Detach(stain.model);
			}
			all.clear();
		}

	private:
		struct Stain
		{
			RE::NiPointer<RE::NiAVObject> model;
			float                         leaked = 0.0f;
			int                           look = 0;
			bool                          waiting = false;
			bool                          failed = false;
		};

		static void Detach(const RE::NiPointer<RE::NiAVObject>& a_model)
		{
			if (a_model) {
				SKSE::GetTaskInterface()->AddTask([a_model] {
					if (a_model->parent) {
						a_model->parent->DetachChild(a_model.get());
					}
				});
			}
		}

		bool Draw(RE::TESObjectREFR* a_ref, Stain& a_stain, const RE::NiPoint3& a_spot, float a_leaked)
		{
			const auto id = a_ref->GetFormID();
			const auto cell = a_ref->GetParentCell();
			const auto world = cell ? cell->GetbhkWorld() : nullptr;
			const auto loaded = cell ? cell->GetRuntimeData().loadedData : nullptr;
			// Beside the body in the scene. On the cell's top node it was never seen
			const auto model = loaded ? a_ref->Get3D() : nullptr;
			const auto scene = model ? model->parent : nullptr;
			if (!world || !scene) {
				SKSE::log::info("[{:08X}] stain: the place isn't ready", id);
				return false;
			}
			auto& original = originals[a_stain.look];
			if (!original) {
				const auto path = fmt::format("Effects\\LVX_Fluid{}.nif", a_stain.look);
				const auto error = RE::BSModelDB::Demand(path.c_str(), original, RE::BSModelDB::DBTraits::ArgsType{});
				SKSE::log::info("Stain mesh {}: {} (code {})", a_stain.look, original ? "ready" : "missing", static_cast<int>(error));
				if (!original) {
					return false;
				}
			}
			const bool isNew = !a_stain.model;
			if (isNew) {
				a_stain.model.reset(original->Clone());
			}
			const auto root = a_stain.model ? a_stain.model->AsNode() : nullptr;
			if (!root) {
				SKSE::log::info("[{:08X}] stain: no copy of the mesh", id);
				return false;
			}
			float ground = 0.0f;
			if (!Below(world, a_spot.x, a_spot.y, a_spot.z + 20.0f, a_spot.z - 200.0f, ground)) {
				SKSE::log::info("[{:08X}] stain: no ground below", id);
				return false;
			}
			// From the middle outwards. A point that finds no ground near the height of the one before it stays with that one, so
			// the stain ends at the edge of a table or a cliff, and at the foot of a wall
			const float  step = std::lerp(35.0f, 105.0f, std::sqrt(a_leaked)) / (kSide / 2);
			const float  turn = static_cast<float>(id % 628) * 0.01f;  // so that no two look the same
			const float  c = std::cos(turn);
			const float  s = std::sin(turn);
			RE::NiPoint3 points[kSide][kSide];
			int          found = 0;
			float        lowest = 1e9f;
			float        highest = -1e9f;
			for (int ring = 0; ring <= kSide / 2; ++ring) {
				for (int j = -ring; j <= ring; ++j) {
					for (int i = -ring; i <= ring; ++i) {
						if ((std::max)(std::abs(i), std::abs(j)) != ring) {
							continue;
						}
						auto& point = points[j + kSide / 2][i + kSide / 2];
						if (ring == 0) {
							point = { a_spot.x, a_spot.y, ground };
							++found;
						} else {
							const auto   sign = [](int a_value) { return (a_value > 0) - (a_value < 0); };
							const auto&  before = points[j - (std::abs(j) == ring ? sign(j) : 0) + kSide / 2][i - (std::abs(i) == ring ? sign(i) : 0) + kSide / 2];
							const float  x = a_spot.x + (c * i - s * j) * step;
							const float  y = a_spot.y + (s * i + c * j) * step;
							const float  reach = step * 1.2f + 3.0f;
							float        height = 0.0f;
							if (Below(world, x, y, before.z + reach, before.z - reach, height)) {
								point = { x, y, height };
								++found;
							} else {
								point = before;
							}
						}
						lowest = (std::min)(lowest, point.z);
						highest = (std::max)(highest, point.z);
					}
				}
			}
			const RE::NiPoint3 origin{ a_spot.x, a_spot.y, ground };
			for (int j = 0; j < kSide; ++j) {
				for (int i = 0; i < kSide; ++i) {
					if (const auto bone = root->GetObjectByName(fmt::format("LVX_P{:02}{:02}", i, j))) {
						bone->local.translate = points[j][i] - origin;
						// Other mods can raise the ground you see a little above the one you walk on. Lower at the edge, or it would float
						const float out = static_cast<float>((std::max)(std::abs(i - kSide / 2), std::abs(j - kSide / 2))) / (kSide / 2);
						bone->local.translate.z += std::lerp(4.0f, 2.0f, out);
					} else {
						SKSE::log::info("[{:08X}] stain: the mesh lacks a point", id);
						return false;
					}
				}
			}
			// The place on the ground, as seen from the node it hangs on
			RE::NiTransform place;
			place.translate = origin;
			root->local = scene->world.Invert() * place;
			// A new model may start out invisible, to fade in later
			root->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kIgnoreFade);
			if (const auto fade = root->AsFadeNode()) {
				fade->GetRuntimeData().currentFade = 1.0f;
			}
			if (!root->parent) {
				scene->AttachChild(root, false);
			}
			RE::NiUpdateData update{};
			update.flags = RE::NiUpdateData::Flag::kDirty;
			root->Update(update);
			if (isNew) {
				const auto& bound = root->worldBound;
				SKSE::log::info("[{:08X}] stain: look {}, laid at {:.0f} {:.0f} {:.0f}, {} of {} points on the ground, from {:.0f} to {:.0f} high, seen as {:.0f} {:.0f} {:.0f} radius {:.0f}", id, a_stain.look,
					origin.x, origin.y, origin.z, found, kSide * kSide, lowest - ground, highest - ground, bound.center.x, bound.center.y, bound.center.z, bound.radius);
			}
			return true;
		}

		std::array<RE::NiPointer<RE::NiNode>, kLooks> originals;
		std::unordered_map<RE::FormID, Stain>         all;
		std::chrono::steady_clock::time_point         since;
		int                                           started = 0;
	} stains;

	// ---------- Wounds ----------
	// Real holes: a copy of the skin's mesh with the wounds cut out takes the place of the shared one, for this body only, and the
	// flesh inside is a mesh of its own beside it, with a wet material.
	// The work is done on another thread, and bodies with the same mesh share the result.
	class Flesh
	{
	public:
		static constexpr int kSteps = 6;  // one more is the same wounds, dried

		// Not everyone rots in the same places: the pattern is shifted by body, for the paint and for the holes alike
		// By body: for the paint of parts that we can't draw ourselves
		static constexpr std::array<std::array<float, 2>, 8> kShifts{ { { 0.0f, 0.0f }, { 0.5f, 0.5f }, { 0.25f, 0.75f }, { 0.75f, 0.25f }, { 0.5f, 0.0f }, { 0.0f, 0.5f }, { 0.75f, 0.75f }, { 0.25f, 0.25f } } };

		static int PatternOf(RE::FormID a_body)
		{
			const auto moved = testPatterns.find(a_body);
			return static_cast<int>((a_body + (moved != testPatterns.end() ? moved->second : 0u)) % kShifts.size());
		}

		static inline std::unordered_map<RE::FormID, std::uint32_t> testPatterns;  // only for tests: how many patterns on

		// How many holes a body gets: 0 = none, 1 = a few small ones, 2 = some, 3 = many
		static int HolesOf(RE::FormID a_body)
		{
			if (settings.wounds && settings.testHoles >= 0.0f) {
				return std::clamp(static_cast<int>(settings.testHoles), 0, 3);
			}
			const float roll = static_cast<float>(a_body * 2654435761u >> 16) / 65536.0f;
			const float chance = settings.wounds ? (std::min)(1.0f, settings.woundChance) : 0.0f;
			return roll >= chance ? 0 : roll < chance * 0.09f ? 3 : roll < chance * 0.36f ? 2 : 1;
		}

		// The step, the pattern and the number of holes in one number. 0 = whole
		static int Code(int a_step, RE::FormID a_body, bool a_maggots)
		{
			const int holes = HolesOf(a_body);
			return a_step && holes ? (a_maggots && a_step >= kHatched && a_step <= kSteps ? kSwarm : 0) | holes << 7 | PatternOf(a_body) << 4 | a_step : 0;
		}

		static constexpr int kHatched = 3;  // the first step with maggots. Once the wounds are dry they are gone
		static constexpr int kSwarm = 512;

		// a_chance: of the place it lies in. Always the same bodies
		static bool IsFound(RE::FormID a_body, float a_chance)
		{
			return static_cast<float>((a_body ^ 0x5A17u) * 2654435761u >> 16) / 65536.0f < a_chance;
		}

		// A place in the wounds of a body, for a fly to sit on: a bone, and where that is seen from it
		static bool SpotIn(RE::NiAVObject* a_body, std::minstd_rand& a_random, RE::NiPointer<RE::NiAVObject>& a_bone, RE::NiPoint3& a_spot, RE::NiPoint3& a_out)
		{
			std::vector<std::pair<const Ours*, RE::NiSkinInstance*>> found;
			RE::BSVisit::TraverseScenegraphGeometries(a_body, [&](RE::BSGeometry* a_geometry) {
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				const auto ours = skin && skin->skinPartition ? AsOurs(skin->skinPartition.get()) : nullptr;
				if (ours && ours->flesh && ours->poses.empty() && ours->vertexCount && skin->bones && skin->skinData && skin->skinData->boneData) {
					found.emplace_back(ours, skin);
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			if (found.empty()) {
				return false;
			}
			const auto& [ours, skin] = found[a_random() % found.size()];
			const auto   point = ours->vertices.data() + static_cast<std::size_t>(a_random() % ours->vertexCount) * Wounds::kFleshStride;
			RE::NiPoint3 at;
			std::memcpy(&at, point, 12);
			const RE::NiPoint3 out{ point[20] / 127.5f - 1.0f, point[21] / 127.5f - 1.0f, point[22] / 127.5f - 1.0f };
			// The bone that holds most of it
			int   most = 0;
			float weight = -1.0f;
			for (int k = 0; k < 4; ++k) {
				std::uint16_t half;
				std::memcpy(&half, point + 32 + 2 * k, 2);
				if (const float own = Wounds::FromHalf(half); own > weight) {
					weight = own;
					most = point[40 + k];
				}
			}
			if (static_cast<std::uint32_t>(most) >= skin->skinData->bones || !skin->bones[most]) {
				return false;
			}
			const auto& to = skin->skinData->boneData[most].skinToBone;
			a_bone.reset(skin->bones[most]);
			a_spot = to * at;
			a_out = to.rotate * out;
			return true;
		}

		// Swollen, without holes: the steps after those of the wounds
		static constexpr int kSwell = 8;
		static constexpr int kSwellSteps = 4;
		static constexpr int kHardArms = 1;  // hard gauntlets
		static constexpr int kHardLegs = 2;  // hard boots

		static bool IsSwell(int a_step)
		{
			return a_step < 128 && (a_step & 15) >= kSwell && (a_step & 15) < kSwell + kSwellSteps;  // above 15: what is held in by hard armor
		}

		// The mesh as the game loaded it
		static RE::NiSkinPartition* WholeOf(RE::BSGeometry* a_geometry)
		{
			const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
			const auto now = skin ? skin->skinPartition.get() : nullptr;
			const auto ours = now ? AsOurs(now) : nullptr;
			return ours ? ours->whole : now;
		}

		// Where a mesh lies on the body
		static Paint::Frame FrameOf(RE::NiSkinInstance* a_skin)
		{
			const auto data = a_skin ? a_skin->skinData.get() : nullptr;
			const auto count = data && data->boneData && a_skin->bones ? data->bones : 0u;
			for (const auto& known : Paint::kBones) {
				for (std::uint32_t i = 0; i < count; ++i) {
					const auto             bone = a_skin->bones[i];
					const std::string_view name(bone && bone->name.c_str() ? bone->name.c_str() : "");
					if (!name.starts_with("NPC ") || !name.contains(known.name)) {
						continue;
					}
					const auto&          to = data->boneData[i].skinToBone;
					std::array<float, 9> turn;
					for (int k = 0; k < 9; ++k) {
						turn[k] = to.rotate.entry[k / 3][k % 3];
					}
					return Paint::FrameOf(known, turn, to.scale, { to.translate.x, to.translate.y, to.translate.z });
				}
			}
			return {};
		}

		static float SizeOf()
		{
			return 2.0f / std::clamp(settings.rotTiles, 0.5f, 8.0f);
		}

		// Ahead: only make the meshes, as the skin that goes with them is still being painted. Then false while some are not done
		bool Set(RE::NiAVObject* a_model, int a_step, bool (*a_isSkin)(RE::BSGeometry*), bool a_ahead = false)
		{
			if (!a_model) {
				return false;
			}
			bool all = true;
			std::vector<RE::BSGeometry*> skins;  // first all of them, as flesh is added and removed below
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				const auto now = skin ? skin->skinPartition.get() : nullptr;
				const auto ours = now ? AsOurs(now) : nullptr;
				if (now && !ours && reinterpret_cast<const Ours*>(now)->table == Table()) {
					KeepFor(now, a_geometry);
					return RE::BSVisit::BSVisitControl::kContinue;  // a copy by another mod, already changed
				}
				if (ours && ours->flesh) {
					Tell(a_geometry);
					if (!ours->poses.empty()) {
						const auto camera = RE::PlayerCamera::GetSingleton();
						a_geometry->SetAppCulled(camera && camera->cameraRoot && camera->cameraRoot->world.translate.GetDistance(a_geometry->worldBound.center) > 1800.0f);  // about 25 meters
					}
				}
				if (now && !IsDirt(a_geometry) && !(ours && ours->flesh) && (ours ? ours->step : 0) != (IsSwell(a_step) || a_isSkin(a_geometry) ? a_step : 0)) {
					skins.push_back(a_geometry);
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			for (const auto geometry : skins) {
				const auto                               skin = geometry->GetGeometryRuntimeData().skinInstance.get();
				const RE::NiPointer<RE::NiSkinPartition> now(skin ? skin->skinPartition.get() : nullptr);
				const auto                               ours = now ? AsOurs(now.get()) : nullptr;
				const RE::NiPointer<RE::NiSkinPartition> whole(ours ? ours->whole : now.get());
				if (!whole) {
					continue;
				}
				if (a_ahead) {
					if (a_step && !geometry->AsDynamicTriShape() && (IsSwell(a_step) || (a_isSkin(geometry) && !IsPrivate(geometry)))) {
						if (!Get(whole, a_step, geometry->name.c_str(), skin)) {
							const auto it = cuts.find({ whole.get(), a_step });
							all = all && (it == cuts.end() || it->second.failed);
						}
					}
					continue;
				}
				if (a_step == 0 || (!IsSwell(a_step) && !a_isSkin(geometry))) {
					skin->skinPartition = whole;
					Fill(geometry, nullptr);
					Fill(geometry, nullptr, true);
				} else if (IsSwell(a_step)) {
					if (geometry->AsDynamicTriShape()) {
						continue;
					}
					if (const auto cut = Get(whole, a_step, geometry->name.c_str(), skin)) {  // the clothes too, or the belly would come through
						skin->skinPartition = cut->skin;
						Fill(geometry, nullptr);
						Fill(geometry, nullptr, true);
					}
				} else if (!geometry->AsDynamicTriShape()) {
					if (ours && IsSwell(ours->step)) {
						skin->skinPartition = whole;  // not all of it gets holes, and what doesn't has to go down too
					}
					if (IsPrivate(geometry)) {
						continue;
					}  // the face is dynamic: the game rewrites its points itself
					if (const auto cut = Get(whole, a_step, geometry->name.c_str(), skin); cut && Fill(geometry, cut->flesh)) {
						skin->skinPartition = cut->skin;
						Fill(geometry, cut->maggots, true);
					}
				}
			}
			return all;
		}

		// They crawl: all of those that are the same take their next pose at once
		static void Crawl(float a_delta)
		{
			static float clock = 0.0f;
			constexpr float kPace = 10.0f;  // poses a second
			const int before = static_cast<int>(clock * kPace);
			clock = std::fmod(clock + std::clamp(a_delta, 0.0f, 0.2f), Maggots::kPoses * 100 / kPace);
			const int now = static_cast<int>(clock * kPace);
			if (now == before) {
				return;
			}
			const std::scoped_lock guard{ graveLock };
			for (const auto ours : made) {
				if (!ours->poses.empty()) {
					for (auto& shape : const_cast<Ours*>(ours)->shapes) {
						shape.vertexBuffer = ours->poses[now % ours->poses.size()];
					}
				}
			}
		}

		enum class Layer
		{
			kNone,
			kCloth,
			kSkin,
			kBones
		};

		// The meshes of our skeleton, but for its skull
		static bool IsLimbBone(std::string_view a_name)
		{
			static constexpr std::array<std::string_view, 10> names{ "rightleg", "leftleg", "rightarm", "leftarm", "torso", "rightclavicle", "leftclavicle", "pelvis", "rightshoulder", "leftshoulder" };
			return std::ranges::find(names, a_name) != names.end();
		}

		// Leaves out what clothes cover of a skeleton or a dried body. Worked out once for each outfit, in the background. Returns false until that is done
		bool Tuck(RE::NiAVObject* a_model, RE::FormID a_id, const std::function<Layer(RE::BSGeometry*)>& a_layer)
		{
			struct Found
			{
				RE::BSGeometry*                     geometry;
				RE::NiSkinInstance*                 skin;
				RE::NiPointer<RE::NiSkinPartition>  whole;
				Layer                               layer;
				std::uint64_t                       shown;  // one bit for each part of it
			};
			std::vector<Found> found;
			bool               dressed = false;
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto layer = a_layer(a_geometry);
				// Nobody fills it any more, so one can look into it. Clothes only have an outside, and would be seen through from within
				if (const auto shader = layer == Layer::kCloth ? netimmerse_cast<RE::BSShaderProperty*>(a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get()) : nullptr) {
					shader->flags.set(RE::BSShaderProperty::EShaderPropertyFlag::kTwoSided);
				}
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				const auto whole = WholeOf(a_geometry);
				if (layer == Layer::kNone || !whole || !skin->bones || !skin->skinData || !skin->skinData->boneData || a_geometry->AsDynamicTriShape()) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				std::uint64_t shown = ~0ull;
				if (const auto parts = netimmerse_cast<RE::BSDismemberSkinInstance*>(skin); parts && layer != Layer::kBones) {
					const auto& data = parts->GetRuntimeData();
					for (int i = 0; data.partitions && i < (std::min)(data.numPartitions, 64); ++i) {
						if (!data.partitions[i].editorVisible) {
							shown &= ~(1ull << i);
						}
					}
				}
				dressed = dressed || layer == Layer::kCloth;
				found.push_back({ a_geometry, skin, RE::NiPointer<RE::NiSkinPartition>(whole), layer, shown });
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			std::vector<std::uint64_t> key;
			for (const auto& one : found) {
				key.push_back(reinterpret_cast<std::uint64_t>(one.whole.get()));
				key.push_back(static_cast<std::uint64_t>(one.layer));
				key.push_back(one.shown);
			}
			const auto bare = [&] {
				for (const auto& one : found) {
					if (one.layer == Layer::kBones && one.skin->skinPartition != one.whole) {
						one.skin->skinPartition = one.whole;
					}
				}
			};
			if (!dressed) {
				bare();
				return true;
			}
			if (std::ranges::none_of(found, [](const Found& a_one) { return a_one.layer == Layer::kBones; })) {
				if (std::ranges::find(lacking, a_id) == lacking.end()) {
					lacking.push_back(a_id);
					SKSE::log::warn("[{:08X}] under clothes: the body isn't found. What there is:", a_id);
					RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
						const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
						const auto parts = netimmerse_cast<RE::BSDismemberSkinInstance*>(skin);
						const auto count = parts ? parts->GetRuntimeData().numPartitions : -1;
						SKSE::log::warn("  {} ({}), layer {}, skin {} {}, parts {}, slot {}, points {}", a_geometry->name.c_str() ? a_geometry->name.c_str() : "", a_geometry->GetRTTI() ? a_geometry->GetRTTI()->name : "", static_cast<int>(a_layer(a_geometry)), skin && skin->GetRTTI() ? skin->GetRTTI()->name : "none",
							skin && skin->skinPartition, count, count > 0 && parts->GetRuntimeData().partitions ? parts->GetRuntimeData().partitions[0].slot : 0, WholeOf(a_geometry) ? WholeOf(a_geometry)->vertexCount : 0);
						return RE::BSVisit::BSVisitControl::kContinue;
					});
				}
				return true;
			}
			std::erase(lacking, a_id);
			auto& look = looks[key];
			look.used = std::chrono::steady_clock::now();
			if (!look.done && !look.job.valid()) {
				bare();
				if (std::ranges::count_if(looks, [](const auto& a_pair) { return a_pair.second.job.valid(); }) >= 2) {
					return false;  // it gets its turn
				}
				Order order;
				// Where the skeleton has each bone. Everything is put on it as it stands there
				std::map<RE::NiAVObject*, Place> stand;
				std::map<const RE::NiTransform*, Place> tiny;  // those the game keeps in its own list
				// How the knees and elbows bend in each pose, as a dead body does when it is pulled around
				struct Joint
				{
					std::string_view                                                     name;
					std::array<float, std::tuple_size_v<decltype(Worn::Bone::bent)>> by;
				};
				static constexpr Joint joints[]{ { "thigh", { 0.0f, -70.0f, -20.0f } }, { "calf", { 130.0f, 70.0f, 100.0f } }, { "forearm", { 140.0f, 60.0f, 95.0f } } };
				const auto lower = [](RE::NiAVObject* a_node) {
					std::string name(a_node->name.c_str() ? a_node->name.c_str() : "");
					std::ranges::transform(name, name.begin(), [](unsigned char a_char) { return static_cast<char>(std::tolower(a_char)); });
					return name;
				};
				const auto bend = [&](RE::NiAVObject* a_node, std::size_t a_pose) {
					Place all;
					int   steps = 0;
					for (auto node = a_node; node && steps < 32; node = node->parent, ++steps) {
						const auto it = stand.find(node);
						if (it == stand.end()) {
							continue;
						}
						const auto name = lower(node);
						const auto joint = std::ranges::find_if(joints, [&](const Joint& a_joint) { return name.starts_with("npc ") && name.contains(a_joint.name) && !name.contains("twist"); });
						if (joint == std::end(joints)) {
							continue;
						}
						const float turn = joint->by[a_pose] * 0.01745329f;
						Place       by;
						by.m = { 1, 0, 0, 0, std::cos(turn), -std::sin(turn), 0, std::sin(turn), std::cos(turn) };
						all = it->second * (by * it->second.Back()) * all;
					}
					return all;
				};
				// The game keeps fingers and the bones that twist in a list of their own, and leaves their places here empty. They go with the
				// hand, or with the part of the arm they lie along. Returns which bone of the same mesh that is
				const auto along = [&](RE::NiSkinInstance* a_skin, std::uint32_t a_bone) {
					const auto data = a_skin->skinData.get();
					if (a_skin->bones[a_bone]) {
						return a_bone;
					}
					const auto spot = [&](std::uint32_t i) { return Place(data->boneData[i].skinToBone).Back().t; };
					const auto at = spot(a_bone);
					auto       best = a_bone;
					float      least = 26.0f;  // as far as the tip of a finger is from the wrist, and some more
					for (std::uint32_t i = 0; i < data->bones; ++i) {
						const auto name = a_skin->bones[i] ? lower(a_skin->bones[i]) : std::string();
						static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> parts{ { { "upperarm", "forearm" }, { "forearm", "hand" }, { "hand", "" }, { "thigh", "calf" }, { "calf", "foot" }, { "foot", "" } } };
						const auto part = std::ranges::find_if(parts, [&](const auto& a_part) { return name.starts_with("npc ") && name.contains(a_part.first) && !name.contains("twist"); });
						if (part == parts.end() || name.size() < 6) {
							continue;
						}
						const auto from = spot(i);
						auto       off = at - from;
						for (std::uint32_t k = 0; !part->second.empty() && k < data->bones; ++k) {
							const auto next = a_skin->bones[k] ? lower(a_skin->bones[k]) : std::string();
							if (next.size() > 6 && next.substr(0, 6) == name.substr(0, 6) && next.contains(part->second) && !next.contains("twist")) {
								const auto  way = spot(k) - from;
								const float all = way.dot(way), t = all > 1e-6f ? (std::clamp)(off.dot(way) / all, 0.0f, 1.0f) : 0.0f;
								// Past its end the next one has it
								off = t < 0.97f ? off - way * t : Wounds::Vec{ 1e6f, 0.0f, 0.0f };
								break;
							}
						}
						if (const float distance = std::sqrt(off.dot(off)); distance < least) {
							least = distance;
							best = i;
						}
					}
					return best;
				};
				for (const auto& one : found) {
					for (std::uint32_t i = 0; one.layer == Layer::kBones && i < one.skin->skinData->bones; ++i) {
						if (one.skin->bones[i] && !stand.contains(one.skin->bones[i])) {
							stand.emplace(one.skin->bones[i], Place(one.skin->skinData->boneData[i].skinToBone).Back());
						} else if (const auto at = !one.skin->bones[i] && one.skin->boneWorldTransforms ? one.skin->boneWorldTransforms[i] : nullptr) {
							tiny.emplace(at, Place(one.skin->skinData->boneData[i].skinToBone).Back());
						}
					}
				}
				for (const auto& one : found) {
					look.wholes.push_back(one.whole);
					auto&       piece = order.emplace_back();
					const char* why = "";
					piece.layer = one.layer;
					if (const auto parts = one.layer == Layer::kCloth ? netimmerse_cast<RE::BSDismemberSkinInstance*>(one.skin) : nullptr) {
						const auto& data = parts->GetRuntimeData();
						for (int i = 0; data.partitions && i < data.numPartitions; ++i) {
							piece.boots = piece.boots || data.partitions[i].slot == 37;
						}
					}
					// A dried body, unlike a skeleton, fills its clothes
					const bool solid = one.layer == Layer::kBones && !IsLimbBone(lower(one.geometry));
					if (!Read(*one.whole, piece.shape, piece.layout, why)) {
						SKSE::log::info("[{:08X}] under clothes: {} isn't looked at, {}", a_id, one.geometry->name.c_str() ? one.geometry->name.c_str() : "", why);
						piece.shape = {};
						continue;
					}
					for (std::size_t i = 0; one.layer != Layer::kBones && i < piece.shape.parts.size() && i < 64; ++i) {
						if (!(one.shown >> i & 1)) {
							piece.shape.parts[i].clear();
						}
					}
					for (std::uint32_t i = 0; i < one.skin->skinData->bones; ++i) {
						auto&      bone = piece.bones.emplace_back();
						const auto with = along(one.skin, i);
						const auto node = one.skin->bones[with];
						// Skirts and the like hang on bones of their own. They go with the nearest one the skeleton has
						auto up = node;
						for (int steps = 0; up && !stand.contains(up) && steps < 32; ++steps) {
							up = up->parent;
						}
						if (!up) {
							continue;
						}
						auto to = Place(one.skin->skinData->boneData[with].skinToBone);
						if (up != node) {
							to = Place(up->world).Back() * (Place(node->world) * to);
						}
						bone.place = stand.at(up) * to;
						const auto own = with != i && one.skin->boneWorldTransforms ? tiny.find(one.skin->boneWorldTransforms[i]) : tiny.end();
						if (own != tiny.end()) {
							bone.place = own->second * Place(one.skin->skinData->boneData[i].skinToBone);
						}
						if (with != i && one.layer == Layer::kCloth) {
							++(own != tiny.end() ? look.same : look.guessed);
						}
						bone.known = true;
						for (std::size_t n = 0; n < bone.bent.size(); ++n) {
							bone.bent[n] = bend(up, n);
						}
						const auto name = lower(node);
						bone.keep = name.contains("neck") || name.contains("head");
						bone.limb = name.contains("finger") || name.contains("hand") || name.contains("foot") || name.contains("toe") ? 2 : name.contains("forearm") || name.contains("calf") ? 1 : name.contains("pelvis") || name.contains("[com") ? 4 : 0;
						if (with != i && (bone.limb & 3) == 2 || name.contains("finger")) {
							bone.limb |= 64;
						}
						if (solid) {
							bone.limb |= 8;
						} else if (name.contains("thigh") || name.contains("calf") || name.contains("upperarm") || name.contains("forearm")) {
							bone.limb |= 32;
						}
						if (bone.limb & 4 || name.contains("thigh") || name.contains("calf") || name.contains("foot") || name.contains("toe")) {
							bone.limb |= 16;
						}
					}
				}
				look.body = a_id;
				// The look keeps all the meshes alive until this is done
				look.job = std::async(std::launch::async, [order = std::move(order), wholes = look.wholes]() mutable { return Under(order, wholes); });
				return false;
			}
			if (!look.done) {
				if (look.job.wait_for(0s) != std::future_status::ready) {
					bare();
					return false;
				}
				FinishLook(look);
			}
			for (std::size_t i = 0; i < found.size() && i < look.cuts.size(); ++i) {
				if (found[i].layer == Layer::kBones) {
					const auto& wanted = look.cuts[i] ? look.cuts[i] : found[i].whole;
					if (found[i].skin->skinPartition != wanted) {
						found[i].skin->skinPartition = wanted;
					}
				}
			}
			return true;
		}

		// Frees what is no longer worn
		void Update()
		{
			const auto time = std::chrono::steady_clock::now();
			for (auto& [key, look] : looks) {
				if (look.job.valid() && look.job.wait_for(0s) == std::future_status::ready) {
					FinishLook(look);
				}
			}
			// Also those nobody waits for any more, or they would hold up the rest
			for (auto& [key, cut] : cuts) {
				if (cut.job.valid() && cut.job.wait_for(0s) == std::future_status::ready) {
					Finish(cut, key.second);
				}
			}
			if (time - swept < 5s) {
				return;
			}
			swept = time;
			std::erase_if(looks, [&](const auto& a_pair) {
				const auto& look = a_pair.second;
				return !look.job.valid() && time - look.used > 60s && std::ranges::all_of(look.cuts, [](const auto& a_cut) { return !a_cut || a_cut->GetRefCount() == 1; });
			});
			std::erase_if(cuts, [&](auto& a_pair) {
				auto& cut = a_pair.second;
				return !cut.job.valid() && time - cut.used > 60s && (!cut.skin || (cut.skin->GetRefCount() == 1 && (!cut.flesh || cut.flesh->GetRefCount() == 1) && (!cut.maggots || cut.maggots->GetRefCount() == 1)));
			});
			std::vector<Ours*> free;
			{
				const std::scoped_lock guard{ graveLock };
				std::erase_if(grave, [&](const auto& a_pair) {
					if (time - a_pair.second < 5s) {
						return false;
					}
					free.push_back(a_pair.first);
					return true;
				});
			}
			for (const auto ours : free) {
				Free(ours);
			}
		}

	private:
		// Laid out as the game's own NiSkinPartition, with our data behind it. Its table of functions is a copy of the game's,
		// except for the one that deletes, since the memory is ours
		struct Ours
		{
			std::uintptr_t                          table;
			volatile std::uint32_t                  refs;
			std::uint32_t                           pad0C;
			std::uint32_t                           numPartitions;
			std::uint32_t                           pad14;
			RE::NiSkinPartition::Partition*         partitions;
			std::uint32_t                           vertexCount;
			std::uint32_t                           unk24;
			// ours
			RE::NiSkinPartition*                    whole;
			int                                     step;
			bool                                    flesh;
			std::vector<std::uint64_t>              list;  // the count, then the partitions
			std::vector<RE::BSGraphics::TriShape>   shapes;
			std::vector<std::uint8_t>               vertices;
			std::vector<std::vector<std::uint16_t>> numbers;
			std::vector<std::vector<float>>         weights;
			std::vector<std::vector<std::uint8_t>>  palettes;
			std::vector<RE::ID3D11Buffer*>          poses;  // of maggots: the same points, a moment later. The first is the one of the shapes
		};
		static_assert(offsetof(Ours, partitions) == 0x18 && offsetof(Ours, whole) == 0x28);

		// A place seen from another: turn, size and move in one
		struct Place
		{
			std::array<float, 9> m{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
			Wounds::Vec          t;

			Place() = default;
			explicit Place(const RE::NiTransform& a_from) :
				t{ a_from.translate.x, a_from.translate.y, a_from.translate.z }
			{
				for (int i = 0; i < 9; ++i) {
					m[i] = a_from.rotate.entry[i / 3][i % 3] * a_from.scale;
				}
			}
			Wounds::Vec operator*(const Wounds::Vec& v) const
			{
				return { m[0] * v.x + m[1] * v.y + m[2] * v.z + t.x, m[3] * v.x + m[4] * v.y + m[5] * v.z + t.y, m[6] * v.x + m[7] * v.y + m[8] * v.z + t.z };
			}
			Place operator*(const Place& o) const
			{
				Place r;
				for (int i = 0; i < 3; ++i) {
					for (int k = 0; k < 3; ++k) {
						r.m[i * 3 + k] = m[i * 3] * o.m[k] + m[i * 3 + 1] * o.m[3 + k] + m[i * 3 + 2] * o.m[6 + k];
					}
				}
				r.t = *this * o.t;
				return r;
			}
			// Also right for the bones FitLimbs has stretched
			Place Back() const
			{
				const auto& [a, b, c, d, e, f, g, h, i] = m;
				const float all = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
				const float by = std::abs(all) > 1e-12f ? 1.0f / all : 0.0f;
				Place       r;
				r.m = { (e * i - f * h) * by, (c * h - b * i) * by, (b * f - c * e) * by, (f * g - d * i) * by, (a * i - c * g) * by, (c * d - a * f) * by, (d * h - e * g) * by, (b * g - a * h) * by, (a * e - b * d) * by };
				r.t = r * (t * -1.0f);
				return r;
			}
		};

		struct Worn
		{
			struct Bone
			{
				Place place;
				std::array<Place, 3> bent;  // what the poses add to it
				bool  known = false;
				bool  keep = false;
				std::uint8_t limb = 0;  // see Hide::Find
			};
			Layer             layer = Layer::kNone;
			Wounds::Shape     shape;
			Wounds::Layout    layout;
			std::vector<Bone> bones;
			bool              boots = false;
		};
		using Order = std::vector<Worn>;

		struct Under_
		{
			std::vector<RE::NiSkinPartition*> cuts;  // for each mesh of the order. None: it stays whole
			std::size_t                       was = 0;
			std::size_t                       left = 0;
			std::size_t                       cloth = 0;
			std::size_t                       skin = 0;
			bool                              moved = false;
			double                            time = 0.0;
		};

		struct Look
		{
			std::vector<RE::NiPointer<RE::NiSkinPartition>> wholes;
			std::vector<RE::NiPointer<RE::NiSkinPartition>> cuts;
			std::future<Under_>                             job;
			std::chrono::steady_clock::time_point           used;
			RE::FormID                                      body = 0;
			bool                                            done = false;
			int                                             same = 0, guessed = 0;  // bones of the clothes the game keeps in its own list
		};

		static Under_ Under(Order& a_order, const std::vector<RE::NiPointer<RE::NiSkinPartition>>& a_wholes)
		{
			const auto                begin = std::chrono::steady_clock::now();
			Under_                    result;
			Hide::Mesh                cloth, skin, bones;
			std::vector<Hide::Pose>   poses(a_order.empty() ? 0 : std::tuple_size_v<decltype(Worn::Bone::bent)>);
			std::vector<Place>        stands;  // how each point of the body got there
			std::vector<std::uint8_t> keep, limb;
			std::vector<std::size_t>  first(a_order.size(), 0);
			result.cuts.resize(a_order.size(), nullptr);
			for (std::size_t n = 0; n < a_order.size(); ++n) {
				const auto&               worn = a_order[n];
				const auto                stride = worn.layout.stride;
				const std::size_t         count = stride ? worn.shape.vertices.size() / stride : 0;
				Hide::Mesh                mesh;
				std::vector<std::uint8_t> lost(count, 0);
				std::vector<Hide::Mesh>   bent(poses.size());
				first[n] = bones.points.size();
				for (std::size_t i = 0; i < count; ++i) {
					const auto  p = worn.shape.vertices.data() + i * stride;
					Wounds::Vec v, sum;
					std::memcpy(&v, p, 12);
					float all = 0.0f, most = 0.0f;
					bool  stays = false;
					std::uint8_t part = 0;
					Place        stand;
					stand.m = {};
					std::array<Wounds::Vec, std::tuple_size_v<decltype(Worn::Bone::bent)>> sums;
					const Worn::Bone* main = nullptr;
					for (int k = 0; k < 4; ++k) {
						std::uint16_t half;
						std::memcpy(&half, p + worn.layout.skin + 2 * k, 2);
						const float weight = Wounds::FromHalf(half);
						const auto  number = p[worn.layout.skin + 8 + k];
						if (!(weight > 0.0f) || number >= worn.bones.size() || !worn.bones[number].known) {
							continue;
						}
						const auto& bone = worn.bones[number];
						const auto  at = bone.place * v;
						sum = sum + at * weight;
						for (std::size_t n = 0; n < sums.size(); ++n) {
							sums[n] = sums[n] + bone.bent[n] * at * weight;
						}
						for (int n = 0; n < 9; ++n) {
							stand.m[n] += bone.place.m[n] * weight;
						}
						all += weight;
						if (weight > most) {
							most = weight;
							main = &bone;
							stays = bone.keep;
							part = bone.limb;
						}
					}
					lost[i] = !(all > 0.01f);
					mesh.points.push_back(lost[i] ? Wounds::Vec{} : sum * (1.0f / all));
					for (std::size_t n = 0; n < poses.size(); ++n) {
						bent[n].points.push_back(lost[i] ? Wounds::Vec{} : sums[n] * (1.0f / all));
						if (worn.layer == Layer::kBones) {
							poses[n].turns.push_back(main ? main->bent[n].m : Place{}.m);
						}
					}
					if (worn.layer == Layer::kBones) {
						keep.push_back(stays || lost[i]);
						limb.push_back(part);
						for (auto& one : stand.m) {
							one = lost[i] ? 0.0f : one / all;
						}
						stands.push_back(stand);
					}
				}
				for (const auto& part : worn.shape.parts) {
					for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
						if (!lost[part[i]] && !lost[part[i + 1]] && !lost[part[i + 2]]) {
							mesh.triangles.push_back({ part[i], part[i + 1], part[i + 2] });
						}
					}
				}
				for (std::size_t n = 0; n < poses.size(); ++n) {
					if (worn.layer == Layer::kBones) {
						poses[n].points.insert(poses[n].points.end(), bent[n].points.begin(), bent[n].points.end());
					} else if (worn.layer == Layer::kCloth) {
						bent[n].triangles = mesh.triangles;
						Hide::Add(poses[n].cloth, bent[n]);
					}
				}
				Hide::Add(worn.layer == Layer::kBones ? bones : worn.layer == Layer::kSkin ? skin : cloth, mesh);
			}
			result.cloth = cloth.triangles.size();
			result.skin = skin.triangles.size();
			if (bones.points.empty()) {
				poses.clear();
			}
			std::vector<Wounds::Vec> moves;
			const auto               states = Hide::Find(bones, keep, limb, cloth, skin, poses, &moves, std::ranges::any_of(a_order, [](const Worn& a_worn) { return a_worn.boots; }));
			for (std::size_t n = 0; n < a_order.size(); ++n) {
				auto& worn = a_order[n];
				if (worn.layer != Layer::kBones || worn.shape.vertices.empty()) {
					continue;
				}
				std::size_t was = 0, left = 0;
				for (auto& part : worn.shape.parts) {
					was += part.size() / 3;
					left += Hide::Cut(part, states, bones.points, first[n]);
				}
				result.was += was;
				result.left += left;
				bool moved = false;
				for (std::size_t i = 0; i * worn.layout.stride < worn.shape.vertices.size() && first[n] + i < moves.size(); ++i) {
					const auto& by = moves[first[n] + i];
					if (by.dot(by) > 1e-6f) {
						moved = true;
						auto back = stands[first[n] + i].Back();
						back.t = {};
						const auto  to = back * by;
						Wounds::Vec v;
						std::memcpy(&v, worn.shape.vertices.data() + i * worn.layout.stride, 12);
						v = v + to;
						std::memcpy(worn.shape.vertices.data() + i * worn.layout.stride, &v, 12);
					}
				}
				result.moved = result.moved || moved;
				if (left < was || moved) {
					result.cuts[n] = Make(a_wholes[n].get(), 0, std::move(worn.shape), nullptr);
				}
			}
			result.time = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
			return result;
		}

		static void FinishLook(Look& a_look)
		{
			const auto made = a_look.job.get();
			for (const auto cut : made.cuts) {
				a_look.cuts.emplace_back(cut);
			}
			a_look.done = true;
			SKSE::log::info("[{:08X}] under clothes: {} of {} triangles of the body are left{}. {} of cloth, {} of skin, {} small bones matched, {} guessed, {:.0f} ms", a_look.body, made.left, made.was, made.moved ? ", joints pushed in" : "", made.cloth, made.skin, a_look.same, a_look.guessed, made.time);
		}

		struct Set3
		{
			RE::NiSkinPartition* skin = nullptr;
			RE::NiSkinPartition* flesh = nullptr;
			RE::NiSkinPartition* maggots = nullptr;
		};

		struct Cut
		{
			RE::NiPointer<RE::NiSkinPartition>    whole;
			RE::NiPointer<RE::NiSkinPartition>    skin;
			RE::NiPointer<RE::NiSkinPartition>    flesh;
			RE::NiPointer<RE::NiSkinPartition>    maggots;
			std::future<Set3>                     job;
			std::string                           name;
			std::chrono::steady_clock::time_point used;
			bool                                  failed = false;
		};

		static std::uintptr_t Table()
		{
			static const auto table = [] {
				static std::array<std::uintptr_t, 0x27> copy{};
				const REL::Relocation<std::uintptr_t>   original{ RE::VTABLE_NiSkinPartition[0] };
				std::memcpy(copy.data(), reinterpret_cast<const std::uintptr_t*>(original.address()) - 1, sizeof(copy));
				copy[1] = reinterpret_cast<std::uintptr_t>(&Destroy);
				copy[2] = reinterpret_cast<std::uintptr_t>(&Delete);
				return reinterpret_cast<std::uintptr_t>(&copy[1]);
			}();
			return table;
		}

		// Another mod may copy one of ours as if it were the game's. Such a copy has our table, but nothing of what we keep behind it
		static bool IsMade(const Ours* a_ours)
		{
			const std::scoped_lock guard{ graveLock };
			return made.contains(a_ours);
		}

		// A copy still uses the points and triangles of the one it was made from, without counting as a user of it. So that one
		// is never let go of again
		static void KeepFor(const RE::NiSkinPartition* a_copy, const RE::BSGeometry* a_geometry)
		{
			const auto             partitions = reinterpret_cast<const Ours*>(a_copy)->partitions;
			const std::scoped_lock guard{ graveLock };
			const auto             known = std::ranges::find_if(made, [&](const Ours* a_ours) { return a_ours->partitions == partitions; });
			const auto             dead = std::ranges::find_if(grave, [&](const auto& a_pair) { return a_pair.first->partitions == partitions; });
			const auto             from = known != made.end() ? const_cast<Ours*>(*known) : dead != grave.end() ? dead->first : nullptr;
			if (!from || !kept.insert(from).second) {
				return;
			}
			if (dead != grave.end()) {
				grave.erase(dead);
			} else {
				reinterpret_cast<RE::NiSkinPartition*>(from)->IncRefCount();
			}
			SKSE::log::warn("Another mod copied our mesh of {}. The original is kept for it", a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
		}

		static Ours* AsOurs(RE::NiSkinPartition* a_partition)
		{
			const auto ours = reinterpret_cast<Ours*>(a_partition);
			return ours->table == Table() && IsMade(ours) ? ours : nullptr;
		}

		static void* Destroy(Ours* a_ours, std::uint32_t)
		{
			Delete(a_ours);
			return a_ours;
		}

		// Not at once: the frame being drawn may still use it
		static void Delete(Ours* a_ours)
		{
			const std::scoped_lock guard{ graveLock };
			if (made.erase(a_ours)) {  // a copy is left alone: what it points to isn't its own
				grave.emplace_back(a_ours, std::chrono::steady_clock::now());
			}
		}

		static void Free(Ours* a_ours)
		{
			if (!a_ours->poses.empty()) {
				for (auto& shape : a_ours->shapes) {
					shape.vertexBuffer = a_ours->poses[0];
				}
				for (std::size_t i = 1; i < a_ours->poses.size(); ++i) {
					reinterpret_cast<REX::W32::ID3D11Buffer*>(a_ours->poses[i])->Release();
				}
			}
			for (const auto& shape : a_ours->shapes) {
				for (const auto buffer : { shape.vertexBuffer, shape.indexBuffer }) {
					if (buffer) {
						reinterpret_cast<REX::W32::ID3D11Buffer*>(buffer)->Release();
					}
				}
			}
			{
				const std::scoped_lock guard{ graveLock };
				made.erase(a_ours);
			}
			a_ours->whole->DecRefCount();
			delete a_ours;
		}

		static bool Read(const RE::NiSkinPartition& a_from, Wounds::Shape& a_shape, Wounds::Layout& a_layout, const char*& a_why)
		{
			using V = RE::BSGraphics::Vertex;
			if (!a_from.numPartitions || !a_from.vertexCount || !a_from.partitions.data()) {
				a_why = "it is empty";
				return false;
			}
			const auto& first = a_from.partitions[0];
			auto        desc = first.vertexDesc;
			if (!first.buffData || !first.buffData->rawVertexData || !first.buffData->vertexBuffer) {
				a_why = "its points are not kept";
				return false;
			}
			const auto offset = [&](V::Flags a_flag, V::Attribute a_attribute) { return desc.HasFlag(a_flag) ? desc.GetAttributeOffset(a_attribute) : 0u; };
			a_layout = { desc.GetSize(), offset(V::VF_UV, V::VA_TEXCOORD0), offset(V::VF_NORMAL, V::VA_NORMAL), offset(V::VF_TANGENT, V::VA_BINORMAL), offset(V::VF_COLORS, V::VA_COLOR), offset(V::VF_SKINNED, V::VA_SKINNING) };
			const auto bytes = static_cast<std::size_t>(a_from.vertexCount) * a_layout.stride;
			REX::W32::D3D11_BUFFER_DESC buffer{};
			reinterpret_cast<REX::W32::ID3D11Buffer*>(first.buffData->vertexBuffer)->GetDesc(&buffer);
			if (!a_layout.uv || !a_layout.skin || a_layout.skin + 12 > a_layout.stride || buffer.byteWidth != bytes || a_from.vertexCount > 65535) {
				a_why = "its points are of a kind we don't know";
				return false;
			}
			a_shape.vertices.assign(first.buffData->rawVertexData, first.buffData->rawVertexData + bytes);
			for (std::uint32_t i = 0; i < a_from.numPartitions; ++i) {
				const auto& part = a_from.partitions[i];
				const auto  from = part.buffData ? part.buffData->rawIndexData : nullptr;
				if (!from && part.triangles) {
					a_why = "its triangles are not kept";
					return false;
				}
				auto& numbers = a_shape.parts.emplace_back();
				if (from) {
					numbers.assign(from, from + part.triangles * 3u);
				}
				if (std::ranges::any_of(numbers, [&](auto a_number) { return a_number >= a_from.vertexCount; })) {
					a_why = "its triangles don't fit its points";
					return false;
				}
			}
			return true;
		}

		static RE::ID3D11Buffer* Buffer(const void* a_data, std::size_t a_bytes, std::uint32_t a_bind)
		{
			const auto                             device = RE::BSGraphics::Renderer::GetDevice();
			REX::W32::D3D11_BUFFER_DESC            desc{};
			const REX::W32::D3D11_SUBRESOURCE_DATA data{ a_data, 0, 0 };
			REX::W32::ID3D11Buffer*                buffer = nullptr;
			desc.byteWidth = static_cast<std::uint32_t>(a_bytes);
			desc.bindFlags = a_bind;
			if (!device || !a_bytes || device->CreateBuffer(&desc, &data, &buffer) < 0) {
				return nullptr;
			}
			return reinterpret_cast<RE::ID3D11Buffer*>(buffer);
		}

		// Flesh: the desc is that of LVX_Wound.nif
		static RE::NiSkinPartition* Make(RE::NiSkinPartition* a_whole, int a_step, Wounds::Shape&& a_shape, const RE::BSGraphics::VertexDesc* a_flesh, const std::vector<std::vector<std::uint8_t>>& a_poses = {})
		{
			const auto  count = a_whole->numPartitions;
			auto        desc = a_flesh ? *a_flesh : a_whole->partitions[0].vertexDesc;
			const auto  stride = desc.GetSize();
			const auto  skin = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_SKINNING);
			const auto  ours = new Ours{};
			ours->table = Table();
			ours->numPartitions = count;
			ours->pad14 = a_whole->pad14;
			ours->unk24 = a_whole->unk24;
			ours->whole = a_whole;
			ours->whole->IncRefCount();
			ours->step = a_step;
			ours->flesh = a_flesh != nullptr;
			ours->vertices = std::move(a_shape.vertices);
			ours->vertexCount = static_cast<std::uint32_t>(ours->vertices.size() / stride);
			ours->list.resize(1 + count * sizeof(RE::NiSkinPartition::Partition) / sizeof(std::uint64_t));
			ours->list[0] = count;
			ours->partitions = reinterpret_cast<RE::NiSkinPartition::Partition*>(ours->list.data() + 1);
			ours->shapes.resize(count);
			const auto points = Buffer(ours->vertices.data(), ours->vertices.size(), 1);  // vertex buffer
			bool       good = points != nullptr;
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto& from = a_whole->partitions[i];
				auto&       to = ours->partitions[i];
				auto&       shape = ours->shapes[i];
				std::memcpy(static_cast<void*>(&to), &from, sizeof(to));
				to.buffData = &shape;
				to.vertexDesc = a_flesh ? *a_flesh : from.vertexDesc;
				shape = {};
				shape.vertexDesc = a_flesh ? *a_flesh : from.buffData ? from.buffData->vertexDesc : from.vertexDesc;
				shape.refCount = 1;
				shape.vertexBuffer = points;
				if (points && i > 0) {
					reinterpret_cast<REX::W32::ID3D11Buffer*>(points)->AddRef();
				}
				shape.rawVertexData = ours->vertices.data();
				auto& numbers = ours->numbers.emplace_back(std::move(a_shape.parts[i]));
				shape.rawIndexData = numbers.data();
				if (!numbers.empty()) {
					shape.indexBuffer = Buffer(numbers.data(), numbers.size() * 2, 2);  // index buffer
					good = good && shape.indexBuffer;
				}
				to.triangles = static_cast<std::uint16_t>(numbers.size() / 3);
				good = good && numbers.size() / 3 <= 65535;

				// The older lists of the same things, for whoever still reads them
				std::vector<std::uint16_t> used(numbers);
				std::ranges::sort(used);
				used.erase(std::unique(used.begin(), used.end()), used.end());
				to.vertices = static_cast<std::uint16_t>(used.size());
				if (from.triList) {
					const auto size = from.triangles * 3u;
					const bool global = from.buffData && from.buffData->rawIndexData && std::memcmp(from.triList, from.buffData->rawIndexData, size * 2) == 0;
					auto&      list = ours->numbers.emplace_back(ours->numbers.back());
					if (!global) {
						for (auto& number : list) {
							number = static_cast<std::uint16_t>(std::ranges::lower_bound(used, number) - used.begin());
						}
					}
					to.triList = list.data();
				}
				const auto per = from.bonesPerVertex;
				if (from.weights) {
					auto& weights = ours->weights.emplace_back(used.size() * per, 0.0f);
					for (std::size_t j = 0; j < used.size(); ++j) {
						for (int k = 0; k < (std::min)(static_cast<int>(per), 4); ++k) {
							std::uint16_t half;
							std::memcpy(&half, ours->vertices.data() + used[j] * stride + skin + 2 * k, 2);
							weights[j * per + k] = Wounds::FromHalf(half);
						}
					}
					to.weights = weights.data();
				}
				if (from.bonePalette) {
					auto& palette = ours->palettes.emplace_back(used.size() * per, static_cast<std::uint8_t>(0));
					for (std::size_t j = 0; j < used.size(); ++j) {
						for (int k = 0; k < (std::min)(static_cast<int>(per), 4); ++k) {
							const auto bone = ours->vertices[used[j] * stride + skin + 8 + k];
							const auto end = from.bones + (from.bones ? from.numBones : 0);
							const auto it = std::find(from.bones, end, bone);
							palette[j * per + k] = it != end ? static_cast<std::uint8_t>(it - from.bones) : static_cast<std::uint8_t>(0);
						}
					}
					to.bonePalette = palette.data();
				}
				if (from.vertexMap) {
					to.vertexMap = ours->numbers.emplace_back(std::move(used)).data();
				}
			}
			for (std::size_t i = 0; good && i < a_poses.size(); ++i) {
				const auto pose = i ? Buffer(a_poses[i].data(), a_poses[i].size(), 1) : points;
				if (!pose) {
					break;  // then it moves less
				}
				ours->poses.push_back(pose);
			}
			if (!good) {
				Free(ours);
				return nullptr;
			}
			{
				const std::scoped_lock guard{ graveLock };
				made.insert(ours);
			}
			return reinterpret_cast<RE::NiSkinPartition*>(ours);
		}

		static bool IsPrivate(RE::BSGeometry* a_geometry)
		{
			const std::string_view name(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
			return name.contains("Vagina") || name.contains("Anus") || name.contains("Genital") || name.contains("Schlong");
		}

		// The flesh hangs on the same bones as the skin it lies in. Null takes it away
		bool Fill(RE::BSGeometry* a_skin, const RE::NiPointer<RE::NiSkinPartition>& a_flesh, bool a_maggots = false)
		{
			const auto        parent = a_skin->parent;
			const std::string name = fmt::format("{} {}", a_maggots ? "LVX_Maggots" : "LVX_Wound", a_skin->name.c_str() ? a_skin->name.c_str() : "");
			if (!parent) {
				return !a_flesh;
			}
			for (const auto& child : parent->GetChildren()) {
				if (child && name == (child->name.c_str() ? child->name.c_str() : "")) {
					const auto geometry = child->AsGeometry();
					const auto skin = geometry ? geometry->GetGeometryRuntimeData().skinInstance.get() : nullptr;
					if (a_flesh && skin) {
						skin->skinPartition = a_flesh;
						return true;
					}
					if (!a_flesh) {
						const RE::NiPointer<RE::NiAVObject> keep(child);
						parent->DetachChild(keep.get());
						return true;
					}
				}
			}
			if (!a_flesh) {
				return true;
			}
			const auto from = a_skin->GetGeometryRuntimeData().skinInstance.get();
			const auto skin = CopyOf(from);
			RE::NiPointer<RE::NiAVObject> copy(skin && (a_maggots ? swarm : original) ? (a_maggots ? swarm : original)->Clone() : nullptr);
			RE::BSGeometry*               shape = nullptr;
			if (copy) {
				RE::BSVisit::TraverseScenegraphGeometries(copy.get(), [&](RE::BSGeometry* a_geometry) {
					shape = a_geometry;
					return RE::BSVisit::BSVisitControl::kStop;
				});
			}
			if (!shape) {
				return false;
			}
			const RE::NiPointer<RE::NiAVObject> keep(shape);
			if (shape->parent) {
				shape->parent->DetachChild(shape);
			}
			skin->skinPartition = a_flesh;
			shape->GetGeometryRuntimeData().skinInstance = skin;
			shape->name = name;
			shape->local = a_skin->local;
			shape->world = a_skin->world;
			shape->previousWorld = a_skin->previousWorld;
			shape->worldBound = a_skin->worldBound;
			shape->GetModelData().modelBound = a_skin->GetModelData().modelBound;
			shape->GetFlags() = a_skin->GetFlags();
			// Each shader looks up how faded its model is. Ours came with that of the file it is from, which is gone and was never shown
			const auto shader = ShaderOf(shape);
			const auto body = ShaderOf(a_skin);
			if (!shader || !body) {
				return false;
			}
			auto fade = body->fadeNode;
			for (auto node = parent; !fade && node; node = node->parent) {
				fade = node->AsFadeNode();
			}
			shader->fadeNode = fade;
			shader->alpha = body->alpha;
			SKSE::log::info("Wounds: {} in {}, fade {}, flags {:X}", a_maggots ? "maggots" : "flesh", a_skin->name.c_str() ? a_skin->name.c_str() : "", fade ? fade->GetRuntimeData().currentFade : -1.0f, static_cast<std::uint32_t>(shape->GetFlags().underlying()));
			parent->AttachChild(shape, true);
			return true;
		}

		static RE::BSShaderProperty* ShaderOf(RE::BSGeometry* a_geometry)
		{
			return netimmerse_cast<RE::BSShaderProperty*>(a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get());
		}

		// For testing: is the flesh drawn? Its bones are worked out only for what is
		static void Tell(RE::BSGeometry* a_flesh)
		{
			static std::unordered_map<std::string, int> told;
			const auto                                  shader = ShaderOf(a_flesh);
			const auto                                  skin = a_flesh->GetGeometryRuntimeData().skinInstance.get();
			if (auto& count = told[a_flesh->name.c_str()]; shader && ++count == 4) {
				SKSE::log::info("Wounds: {}: frame {}, pass {}, fade {}, alpha {}, {} triangles, hidden {}, bound {:.0f} {:.0f} {:.0f} r {:.0f}", a_flesh->name.c_str(), skin->frameID, shader->lastRenderPassState,
					shader->fadeNode ? shader->fadeNode->GetRuntimeData().currentFade : -1.0f, shader->alpha, skin->skinPartition->partitions[0].triangles, a_flesh->GetAppCulled(),
					a_flesh->worldBound.center.x, a_flesh->worldBound.center.y, a_flesh->worldBound.center.z, a_flesh->worldBound.radius);
			}
		}

		static RE::NiPointer<RE::NiSkinInstance> CopyOf(RE::NiSkinInstance* a_from)
		{
			const auto count = a_from->skinData ? a_from->skinData->bones : 0u;
			if (!count || !a_from->bones || !a_from->boneWorldTransforms) {
				return nullptr;
			}
			const auto memory = RE::malloc(sizeof(RE::NiSkinInstance));
			std::memset(memory, 0, sizeof(RE::NiSkinInstance));
			using func_t = RE::NiSkinInstance*(void*);
			const REL::Relocation<func_t>           construct{ RE::Offset::NiSkinInstance::Ctor };
			const RE::NiPointer<RE::NiSkinInstance> copy(construct(memory));
			const auto                              same = [](const void* a_data, std::size_t a_bytes) {
				const auto data = a_data && a_bytes ? RE::malloc(a_bytes) : nullptr;
				if (data) {
					std::memcpy(data, a_data, a_bytes);
				}
				return data;
			};
			copy->skinData = a_from->skinData;
			copy->rootParent = a_from->rootParent;
			copy->bones = static_cast<RE::NiAVObject**>(same(a_from->bones, count * sizeof(void*)));
			copy->boneWorldTransforms = static_cast<const RE::NiTransform**>(same(a_from->boneWorldTransforms, count * sizeof(void*)));
			copy->numMatrices = a_from->numMatrices;
			copy->numRegisters = a_from->numRegisters;
			copy->allocatedSize = a_from->allocatedSize;
			copy->boneMatrices = same(a_from->boneMatrices, a_from->allocatedSize);
			copy->prevBoneMatrices = same(a_from->prevBoneMatrices, a_from->allocatedSize);
			static bool told = false;
			if (!std::exchange(told, true)) {
				SKSE::log::info("Wounds: skin copied, {} bones, {} matrices of {} registers, {} bytes, extra {}", count, a_from->numMatrices, a_from->numRegisters, a_from->allocatedSize, a_from->skinToWorldWorldToSkinMatrix != nullptr);
			}
			return copy;
		}

		// The mesh that lends its material
		bool Ready()
		{
			if (!original && !missing) {
				const auto error = RE::BSModelDB::Demand("Effects\\LVX_Wound.nif", original, RE::BSModelDB::DBTraits::ArgsType{});
				if (original) {
					RE::BSVisit::TraverseScenegraphGeometries(original.get(), [&](RE::BSGeometry* a_geometry) {
						const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
						if (skin && skin->skinPartition && skin->skinPartition->numPartitions) {
							desc = skin->skinPartition->partitions[0].vertexDesc;
						}
						return RE::BSVisit::BSVisitControl::kStop;
					});
				}
				missing = !original || desc.GetSize() != Wounds::kFleshStride;
				if (settings.maggots > 0.0f) {
					const auto result = RE::BSModelDB::Demand("Effects\\LVX_Maggots.nif", swarm, RE::BSModelDB::DBTraits::ArgsType{});
					SKSE::log::info("Maggot mesh: {} (code {})", swarm ? "ready" : "missing", static_cast<int>(result));
				}
				SKSE::log::info("Flesh mesh: {} (code {}), {} bytes a point", missing ? "missing" : "ready", static_cast<int>(error), desc.GetSize());
			}
			return !missing;
		}

		// Which parts swell, and around which bone. Bodies from mods have bones of their own, which go with the nearest of the game's
		static std::vector<Wounds::Swelling> Bones(RE::NiSkinInstance* a_skin, int a_hard)
		{
			struct Part
			{
				std::string_view name;  // of the bone, or a piece of it
				std::string_view around;
				float            grow;
			};
			static constexpr Part parts[]{
				{ "[Spn0]", "[Spn0]", 0.30f }, { "[Spn1]", "[Spn1]", 0.24f }, { "[Spn2]", "[Spn2]", 0.10f }, { "[Pelv]", "[Pelv]", 0.16f },
				{ "Thigh", "Thigh", 0.12f }, { "Calf", "Calf", 0.07f }, { "UpperArm", "UpperArm", 0.12f }, { "Upperarm", "UpperArm", 0.12f }, { "Forearm", "Forearm", 0.08f },
				{ "Belly", "[Spn0]", 0.30f }, { "Breast", "[Spn2]", 0.10f }, { "Butt", "[Pelv]", 0.16f }, { "Genital", "[Pelv]", 0.16f }, { "Pussy", "[Pelv]", 0.16f }, { "Anal", "[Pelv]", 0.16f }
			};
			const auto data = a_skin->skinData.get();
			const auto count = data && data->boneData && a_skin->bones ? data->bones : 0u;
			const auto name = [&](std::uint32_t i) { const auto bone = a_skin->bones[i]; return std::string_view(bone && bone->name.c_str() ? bone->name.c_str() : ""); };
			const auto side = [](std::string_view a_name) { return a_name.contains(" L ") || a_name.starts_with("L ") ? 'L' : a_name.contains(" R ") || a_name.starts_with("R ") ? 'R' : ' '; };
			std::vector<Wounds::Swelling> result(count);
			bool                          any = false;
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto own = name(i);
				auto&      bone = result[i];
				const auto part = std::ranges::find_if(parts, [&](const Part& a_part) { return own.contains(a_part.name); });
				if (part == std::end(parts) || ((a_hard & kHardArms) && part->around == "Forearm") || ((a_hard & kHardLegs) && part->around == "Calf")) {
					continue;
				}
				const bool limb = !part->around.starts_with('[');
				// The game's own bones each go by themselves, or a hand would pick another one than the arm it is on: it has fewer to pick from
				const bool known = own.starts_with("NPC ") && own.contains('[');
				for (std::uint32_t j = known ? i : 0; j < (known ? i + 1 : count); ++j) {
					const auto other = name(j);
					if (known) {
						// itself
					} else if (!other.starts_with("NPC ") || !other.contains(part->around) || (limb && (side(other) != side(own) || !other.contains('[')))) {
						continue;
					}
					const auto& to = data->boneData[j].skinToBone;
					bone.grow = part->grow;
					bone.scale = to.scale;
					bone.move = { to.translate.x, to.translate.y, to.translate.z };
					for (int k = 0; k < 9; ++k) {
						bone.turn[k] = to.rotate.entry[k / 3][k % 3];
					}
					any = to.scale > 0.0f;
					break;
				}
			}
			if (!any) {
				result.clear();
			}
			return result;
		}

		const Cut* Get(const RE::NiPointer<RE::NiSkinPartition>& a_whole, int a_step, const char* a_name, RE::NiSkinInstance* a_skin)
		{
			if (!a_whole || (!IsSwell(a_step) && !Ready())) {
				return nullptr;
			}
			auto& cut = cuts[{ a_whole.get(), a_step }];
			cut.used = std::chrono::steady_clock::now();
			if (cut.skin || cut.failed) {
				return cut.skin ? &cut : nullptr;
			}
			if (!cut.job.valid()) {
				if (std::ranges::count_if(cuts, [](const auto& a_pair) { return a_pair.second.job.valid(); }) >= 4) {
					return nullptr;  // it gets its turn
				}
				cut.whole = a_whole;
				cut.name = a_name ? a_name : "";
				Wounds::Shape  shape;
				Wounds::Layout layout;
				const char*    why = "";
				if (!Read(*a_whole, shape, layout, why)) {
					cut.failed = true;
					SKSE::log::info("Wounds: {} stays whole, {}", cut.name, why);
					return nullptr;
				}
				if (IsSwell(a_step)) {
					auto bones = Bones(a_skin, a_step >> 4);
					if (bones.empty()) {
						cut.failed = true;  // hair, hats, boots
						return nullptr;
					}
					cut.job = std::async(std::launch::async, [shape = std::move(shape), bones = std::move(bones), frame = FrameOf(a_skin), layout, whole = a_whole.get(), a_step, amount = settings.swell * static_cast<float>((a_step & 15) - kSwell + 1) / kSwellSteps]() mutable -> Set3 {
						return Set3{ Wounds::Swell(shape, layout, bones, amount, [&](const Wounds::Vec& a_place) { return Paint::SwellAt(frame(a_place)); }) > 0.02f ? Make(whole, a_step, std::move(shape), nullptr) : nullptr, nullptr };
					});
					return nullptr;
				}
				const int   step = a_step & 15;
				const int   holes = a_step >> 7 & 3;
				// How much of the skin opens up in the end
				const float most = holes == 1 ? 0.965f : holes == 2 ? 0.94f : 0.88f;
				const int   pattern = a_step >> 4 & 7;
				// One or two small ones, up to four, or up to nine
				const Wounds::Choice choice = holes == 1 ? Wounds::Choice{ most, 2, 1 + (pattern & 1), 0 } : holes == 2 ? Wounds::Choice{ most, 1, 4, 1 } : Wounds::Choice{ most, 0, 9, 2 };
				const bool  dry = step > kSteps;
				const float grown = static_cast<float>((std::min)(step, kSteps) - 1) / (kSteps - 1);
				const auto  field = [frame = FrameOf(a_skin), size = 1.0f / SizeOf(), shift = Paint::Shift(pattern)](const Wounds::Vec& a_place) { return Paint::Depth(frame(a_place) * size + shift); };
				// Red at first, then dark
				const auto  tint = dry ? Wounds::Vec{ 0.46f, 0.43f, 0.34f } : Wounds::Vec{ std::lerp(0.95f, 0.60f, grown), std::lerp(0.90f, 0.50f, grown), std::lerp(0.90f, 0.46f, grown) };
				// The cut keeps the whole mesh alive until this is done
				cut.job = std::async(std::launch::async, [shape = std::move(shape), layout, whole = a_whole.get(), a_step, field, tint, choice, desc = desc, edge = std::lerp(0.985f, most, grown), depth = settings.woundDepth * std::lerp(0.4f, 1.0f, grown)]() mutable -> Set3 {
					const bool    minor = (a_step & kSwarm) && Maggots::Area(shape, layout.stride) < 4000.0f;  // hands and feet
					Wounds::Shape inner;
					if (Wounds::Sink(shape, inner, layout, field, edge, depth, 45.0f, tint, choice) == 0) {
						return {};
					}
					Maggots::Swarm crowd;
					if (a_step & kSwarm) {
						// They grow in number while the flesh gives way
						static constexpr std::array<float, kSteps + 1> much{ 0.0f, 0.0f, 0.0f, 0.25f, 0.5f, 0.8f, 0.6f };
						const float share = minor ? 0.5f : 1.0f;
						crowd = Maggots::Make(inner, much[(std::min)(a_step & 15, kSteps)] * share, static_cast<int>(260 * share), static_cast<std::uint32_t>(a_step >> 4));
					}
					Set3 made{ Make(whole, a_step, std::move(shape), nullptr), Make(whole, a_step, std::move(inner), &desc) };
					if (made.skin && made.flesh) {
						if (crowd.count) {
							made.maggots = Make(whole, a_step, std::move(crowd.shape), &desc, crowd.poses);
						}
						return made;
					}
					for (const auto half : { made.skin, made.flesh }) {
						if (half) {
							Free(reinterpret_cast<Ours*>(half));
						}
					}
					return {};
				});
				return nullptr;
			}
			if (cut.job.wait_for(0s) != std::future_status::ready) {
				return nullptr;
			}
			Finish(cut, a_step);
			return cut.skin ? &cut : nullptr;
		}

		static void Finish(Cut& cut, int a_step)
		{
			const auto made = cut.job.get();
			cut.skin.reset(made.skin);
			cut.flesh.reset(made.flesh);
			cut.maggots.reset(made.maggots);
			cut.failed = !cut.skin;
			if (cut.maggots) {
				SKSE::log::info("Maggots: {} in {}, {} poses", cut.maggots->vertexCount / Maggots::kPoints, cut.name, reinterpret_cast<const Ours*>(cut.maggots.get())->poses.size());
			}
			SKSE::log::info("Wounds: {} {} step {}, pattern {}, {} points of {}, {} of flesh", cut.name, IsSwell(a_step) ? "swollen" : "holes", a_step & 15, a_step >> 4 & 7, cut.skin ? cut.skin->vertexCount : 0, cut.whole->vertexCount, cut.flesh ? cut.flesh->vertexCount : 0);
		}

		RE::NiPointer<RE::NiNode>                                                              original;
		RE::NiPointer<RE::NiNode>                                                              swarm;  // the same with the look of maggots
		RE::BSGraphics::VertexDesc                                                             desc{};
		bool                                                                                   missing = false;
		std::map<std::pair<RE::NiSkinPartition*, int>, Cut>                                    cuts;
		std::vector<RE::FormID> lacking;  // whose body wasn't found, to say it once
		std::map<std::vector<std::uint64_t>, Look>                                             looks;  // by all that is worn
		std::chrono::steady_clock::time_point                                                  swept;
		static inline std::mutex                                                               graveLock;
		static inline auto& made = *new std::set<const Ours*>;  // all of ours that are in use
		static inline auto& kept = *new std::set<const Ours*>;  // those that another mod copied
		static inline auto& grave = *new std::vector<std::pair<Ours*, std::chrono::steady_clock::time_point>>;
	};
	auto& carver = *new Flesh;  // never deleted, as the game is gone before we are

	// ---------- Flies ----------
	// One mesh for each body, with a point for each fly that is moved every frame. They circle above the body, dart about, and sit
	// down in its wounds. It belongs to the mod alone, as the stains do, and is never saved
	class Flies
	{
	public:
		static constexpr int kMost = 20;

		// Called every second. A number of 0 sends them away
		void Show(RE::Actor* a_actor, int a_count)
		{
			const auto id = a_actor->GetFormID();
			auto       it = all.find(id);
			if (it == all.end()) {
				if (a_count <= 0 || Far(a_actor->GetPosition()) > kSeen) {
					return;
				}
				it = all.try_emplace(id).first;
			}
			auto& swarm = it->second;
			if (swarm.leaving > 0.0f) {
				return;  // they can come back once they are gone
			}
			if (a_count <= 0) {
				Leave(id);
				return;
			}
			if (swarm.count != a_count) {
				SKSE::log::info("[{:08X}] {}: {} flies", id, a_actor->GetName(), a_count);
			}
			swarm.count = (std::min)(a_count, kMost);
			swarm.body = a_actor->CreateRefHandle();
			if (swarm.waiting || missing || (swarm.model && swarm.model->parent)) {
				return;
			}
			swarm.waiting = true;
			SKSE::GetTaskInterface()->AddTask([this, id] {
				const std::scoped_lock guard{ lock };
				if (const auto known = all.find(id); known != all.end()) {
					known->second.waiting = false;
					Start(known->second);
				}
			});
		}

		// They scatter, and are gone after a moment
		void Leave(RE::FormID a_id)
		{
			const auto it = all.find(a_id);
			if (it == all.end() || it->second.leaving > 0.0f) {
				return;
			}
			auto& swarm = it->second;
			if (!swarm.model || !swarm.model->parent || swarm.model->GetAppCulled()) {
				Clear(a_id);
				return;
			}
			SKSE::log::info("[{:08X}] the flies leave", a_id);
			swarm.leaving = kLeave;
			Hush(swarm, 1500);
			for (auto& fly : swarm.flies) {
				const float angle = Roll(0.0f, 6.28f);
				fly.goal = Unit({ std::cos(angle), std::sin(angle), Roll(0.35f, 1.4f) }, { 0.0f, 0.0f, 1.0f }) * Roll(150.0f, 260.0f);  // how fast, and where to
				fly.wait = Roll(0.0f, 0.5f);  // not all at once
				fly.bone = nullptr;
				if (fly.sits) {
					fly.sits = false;
					fly.way = fly.up * 60.0f;
				}
			}
		}

		void Clear(RE::FormID a_id)
		{
			if (const auto it = all.find(a_id); it != all.end()) {
				Hush(it->second, 200);
				Detach(it->second.model);
				all.erase(it);
			}
		}

		void Forget()
		{
			for (auto& [id, swarm] : all) {
				Hush(swarm, 50);
				Detach(swarm.model);
			}
			all.clear();
		}

		void Update(float a_delta)
		{
			const float delta = std::clamp(a_delta, 0.0f, 0.1f);
			if (delta <= 0.0f) {
				return;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			std::vector<RE::FormID> gone;
			for (auto& [id, swarm] : all) {
				const auto ref = swarm.body.get();
				const auto body = ref ? ref->Get3D() : nullptr;
				const auto root = swarm.model ? swarm.model->AsNode() : nullptr;
				if (swarm.leaving > 0.0f) {
					swarm.leaving -= delta;
					if (swarm.leaving <= 0.0f || !root || !root->parent) {
						gone.push_back(id);
						continue;
					}
					const float size = std::clamp(swarm.leaving / 0.8f, 0.001f, 1.0f);  // smaller at the end, or they would vanish in the air
					for (int i = 0; i < swarm.count; ++i) {
						auto& fly = swarm.flies[i];
						fly.flap = !fly.flap;
						fly.wait -= delta;
						if (fly.wait <= 0.0f) {
							fly.way += (fly.goal + RE::NiPoint3{ Roll(-90.0f, 90.0f), Roll(-90.0f, 90.0f), Roll(-60.0f, 60.0f) } - fly.way) * (1.0f - std::exp(-5.0f * delta));
						}
						fly.at += fly.way * delta;
						if (swarm.bones[i]) {
							Place(*swarm.bones[i], fly, swarm.origin);
							swarm.bones[i]->local.scale = fly.size * size;
						}
					}
					RE::NiUpdateData update{};
					update.flags = RE::NiUpdateData::Flag::kDirty;
					root->Update(update);
					continue;
				}
				if (!body || !root || !root->parent) {
					continue;
				}
				const auto center = body->worldBound.center;
				const bool hidden = Far(center) > kSeen;
				root->SetAppCulled(hidden);
				if (hidden) {
					Hush(swarm, 200);
					continue;
				}
				Buzz(swarm, center, delta);
				// They are off as soon as someone comes close, and come back one by one, also when that one stays. Only after
				// stepping back does it scare them again
				const auto  from = player ? center - player->GetPosition() : RE::NiPoint3{ 1e6f, 0.0f, 0.0f };
				const float apart = std::hypot(from.x, from.y);
				const bool  close = apart < (swarm.close ? 230.0f : 150.0f) && std::fabs(from.z) < (swarm.close ? 200.0f : 130.0f);
				const bool  scared = close && !swarm.close;
				swarm.close = close;
				const float side = apart > 5.0f ? std::atan2(from.y, from.x) : Roll(0.0f, 6.28f);
				if (scared) {
					SKSE::log::info("[{:08X}] the flies scatter, {:.0f} units away", id, apart);
				}
				for (int i = 0; i < kMost; ++i) {
					if (swarm.bones[i]) {
						if (i < swarm.count) {
							Move(swarm.flies[i], body, center, delta, scared, side);
							Place(*swarm.bones[i], swarm.flies[i], swarm.origin);
						} else {
							swarm.bones[i]->local.scale = 0.001f;
						}
					}
				}
				RE::NiUpdateData update{};
				update.flags = RE::NiUpdateData::Flag::kDirty;
				root->Update(update);
			}
			for (const auto id : gone) {
				Clear(id);
			}
		}

	private:
		static constexpr float kSeen = 1500.0f;  // about 20 meters
		static constexpr float kHeard = 400.0f;  // its output model is silent from there on
		static constexpr float kLeave = 2.6f;    // seconds

		struct Fly
		{
			RE::NiPoint3                at;
			RE::NiPoint3                way{ 0.0f, 1.0f, 0.0f };  // units a second
			RE::NiPoint3                goal;
			RE::NiPoint3                up{ 0.0f, 0.0f, 1.0f };
			RE::NiPointer<RE::NiAVObject> bone;  // what it sits on or flies to
			RE::NiPoint3                spot;   // where, as the bone sees it
			RE::NiPoint3                out;    // and which way is up there
			float                       wait = 0.0f;
			float                       shy = 0.0f;  // seconds until it dares to come back
			float                       turn = 0.0f;
			float                       size = 1.0f;
			bool                        sits = false;
			bool                        flap = false;
		};

		struct Swarm
		{
			RE::NiPointer<RE::NiAVObject>   model;
			std::array<RE::NiAVObject*, kMost> bones{};  // of the model
			std::array<Fly, kMost>          flies;
			RE::NiPoint3                    origin;
			RE::ObjectRefHandle             body;
			int                             count = 0;
			bool                            waiting = false;
			bool                            close = false;
			float                           leaving = 0.0f;  // seconds until they are gone
			RE::BSSoundHandle               sound;
			bool                            buzzes = false;
			RE::NiPoint3                    source;          // where the buzz comes from
			float                           placed = 0.0f;  // seconds since it was put there
			float                           heard = -1.0f;  // seconds it has been buzzing, until that went to the log
		};

		static void Hush(Swarm& a_swarm, std::uint16_t a_time)
		{
			if (a_swarm.buzzes) {
				a_swarm.buzzes = false;
				a_swarm.sound.FadeOutAndRelease(a_time);
				a_swarm.sound = {};
			}
		}

		// The library's own SetPosition hands the place over as one thing, but the game takes three numbers: the sound would play anywhere
		static void PutAt(RE::BSSoundHandle& a_sound, const RE::NiPoint3& a_place)
		{
			using func_t = bool (*)(RE::BSSoundHandle*, float, float, float);
			static REL::Relocation<func_t> func{ RELOCATION_ID(66370, 67631) };
			func(&a_sound, a_place.x, a_place.y, a_place.z);
		}

		// Only near you, and only a few bodies at once
		void Buzz(Swarm& a_swarm, const RE::NiPoint3& a_center, float a_delta)
		{
			const float away = Far(a_center);
			// Nothing in the game keeps a sound from going through a floor
			const auto  player = RE::PlayerCharacter::GetSingleton();
			const float above = player ? player->GetPositionZ() - a_center.z : 0.0f;
			const float more = a_swarm.buzzes ? 30.0f : 0.0f;
			const bool  level = above > -130.0f - more && above < 130.0f + more;
			if (a_swarm.buzzes) {
				if (away > kHeard * 1.2f || !level) {
					Hush(a_swarm, 500);
				} else {
					const auto source = a_center + RE::NiPoint3{ 0.0f, 0.0f, 20.0f };
					a_swarm.placed += a_delta;
					if (a_swarm.placed > 0.25f && source.GetDistance(a_swarm.source) > 15.0f) {
						a_swarm.placed = 0.0f;
						a_swarm.source = source;
						PutAt(a_swarm.sound, source);
					}
					if (a_swarm.heard >= 0.0f && (a_swarm.heard += a_delta) > 2.0f) {
						a_swarm.heard = -1.0f;
						SKSE::log::info("Buzz: after 2 seconds playing {}, {} ms long, {:.0f} units away", a_swarm.sound.IsPlaying(), a_swarm.sound.GetDuration(), away);
					}
				}
				return;
			}
			if (away > kHeard || !level || settings.flyVolume <= 0.0f || std::ranges::count_if(all, [](const auto& a_entry) { return a_entry.second.buzzes; }) >= 3) {
				return;
			}
			const auto now = std::chrono::steady_clock::now();
			if (now - tried < 1s) {
				return;
			}
			tried = now;
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto audio = RE::BSAudioManager::GetSingleton();
			const auto form = data ? data->LookupForm<RE::BGSSoundDescriptorForm>(0x817, "Rigor Mortis.esp") : nullptr;
			const bool good = form && audio && audio->BuildSoundDataFromDescriptor(a_swarm.sound, form) && a_swarm.sound.IsValid();
			if (good) {
				a_swarm.source = a_center + RE::NiPoint3{ 0.0f, 0.0f, 20.0f };
				a_swarm.placed = 0.0f;
				PutAt(a_swarm.sound, a_swarm.source);
				a_swarm.sound.SetVolume(std::clamp(settings.flyVolume * (a_swarm.count < 10 ? 0.4f : 0.7f), 0.0f, 1.0f));
				a_swarm.buzzes = a_swarm.sound.Play();
				a_swarm.heard = 0.0f;
			}
			if (!told) {
				told = true;
				SKSE::log::info("Buzz: form {}, sound {}, plays {}", form != nullptr, good, a_swarm.buzzes);
			}
		}

		static float Far(const RE::NiPoint3& a_place)
		{
			const auto camera = RE::PlayerCamera::GetSingleton();
			return camera && camera->cameraRoot ? camera->cameraRoot->world.translate.GetDistance(a_place) : 0.0f;
		}

		float Roll(float a_low, float a_high)
		{
			return a_low + (a_high - a_low) * static_cast<float>(random() % 65521u) / 65520.0f;
		}

		static void Detach(const RE::NiPointer<RE::NiAVObject>& a_model)
		{
			if (a_model) {
				SKSE::GetTaskInterface()->AddTask([a_model] {
					if (a_model->parent) {
						a_model->parent->DetachChild(a_model.get());
					}
				});
			}
		}

		static RE::NiPoint3 Unit(const RE::NiPoint3& a_way, const RE::NiPoint3& a_else)
		{
			const float length = a_way.Length();
			return length > 1e-4f ? a_way / length : a_else;
		}

		void Start(Swarm& a_swarm)
		{
			const auto ref = a_swarm.body.get();
			const auto body = ref && ref->Is3DLoaded() ? ref->Get3D() : nullptr;
			const auto scene = body ? body->parent : nullptr;
			if (!scene) {
				return;
			}
			if (!original) {
				const auto error = RE::BSModelDB::Demand("Effects\\LVX_Flies.nif", original, RE::BSModelDB::DBTraits::ArgsType{});
				SKSE::log::info("Fly mesh: {} (code {})", original ? "ready" : "missing", static_cast<int>(error));
				if (!original) {
					missing = true;
					return;
				}
			}
			a_swarm.model.reset(original->Clone());
			const auto root = a_swarm.model ? a_swarm.model->AsNode() : nullptr;
			if (!root) {
				return;
			}
			a_swarm.origin = body->worldBound.center;
			for (int i = 0; i < kMost; ++i) {
				a_swarm.bones[i] = root->GetObjectByName(fmt::format("LVX_Fly{}", i));
				auto& fly = a_swarm.flies[i];
				fly = {};
				fly.at = a_swarm.origin + RE::NiPoint3{ Roll(-40.0f, 40.0f), Roll(-40.0f, 40.0f), Roll(20.0f, 70.0f) };
				fly.goal = fly.at;
				fly.size = Roll(0.85f, 1.15f);
				if (a_swarm.bones[i]) {
					Place(*a_swarm.bones[i], fly, a_swarm.origin);
				}
			}
			RE::NiTransform place;
			place.translate = a_swarm.origin;
			root->local = scene->world.Invert() * place;
			root->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kIgnoreFade);
			if (const auto fade = root->AsFadeNode()) {
				fade->GetRuntimeData().currentFade = 1.0f;
			}
			scene->AttachChild(root, false);
			RE::NiUpdateData update{};
			update.flags = RE::NiUpdateData::Flag::kDirty;
			root->Update(update);
		}

		// a_side: which way is away from the one who came close
		void Move(Fly& a_fly, RE::NiAVObject* a_body, const RE::NiPoint3& a_center, float a_delta, bool a_scared, float a_side)
		{
			a_fly.shy = a_scared ? Roll(1.0f, 4.0f) : (std::max)(0.0f, a_fly.shy - a_delta);
			const auto flee = [&] {
				const float angle = a_side + Roll(-1.9f, 1.9f);
				const float reach = Roll(60.0f, 120.0f);  // not out of sight
				a_fly.goal = a_center + RE::NiPoint3{ std::cos(angle) * reach, std::sin(angle) * reach, Roll(35.0f, 95.0f) };
				a_fly.wait = Roll(0.4f, 1.0f);
			};
			if (a_scared) {
				if (a_fly.sits) {
					a_fly.way = a_fly.up * 120.0f;
				}
				a_fly.sits = false;
				a_fly.bone = nullptr;
				flee();
			}
			a_fly.wait -= a_delta;
			a_fly.flap = !a_fly.flap;
			if (a_fly.sits) {
				const auto now = a_fly.bone->world * a_fly.spot;
				const bool pulled = now.GetDistance(a_fly.at) > 60.0f * a_delta + 0.5f;  // the body is being moved
				a_fly.at = now;
				a_fly.up = Unit(a_fly.bone->world.rotate * a_fly.out, a_fly.up);
				if (random() % 1000 < 1000 * a_delta) {
					a_fly.turn += Roll(-0.9f, 0.9f);  // it looks around
				}
				if (a_fly.wait > 0.0f && !pulled) {
					return;
				}
				a_fly.sits = false;
				a_fly.bone = nullptr;
				a_fly.way = a_fly.up * 90.0f;
				a_fly.goal = a_fly.at + a_fly.up * 25.0f + RE::NiPoint3{ Roll(-25.0f, 25.0f), Roll(-25.0f, 25.0f), 15.0f };
				a_fly.wait = 0.35f;
			}
			if (a_fly.bone) {
				a_fly.goal = a_fly.bone->world * a_fly.spot;
				if (a_fly.at.GetDistance(a_fly.goal) < 2.5f) {
					a_fly.sits = true;
					a_fly.at = a_fly.goal;
					a_fly.turn = Roll(0.0f, 6.28f);
					a_fly.wait = Roll(1.5f, 9.0f);
					return;
				}
				if (a_fly.wait <= 0.0f) {
					a_fly.bone = nullptr;
				}
			}
			if (!a_fly.bone && a_fly.wait <= 0.0f) {
				if (a_fly.shy > 0.0f) {
					flee();
				} else if (random() % 7 == 0 && Flesh::SpotIn(a_body, random, a_fly.bone, a_fly.spot, a_fly.out)) {
					a_fly.wait = 3.0f;  // to get there
				} else {
					const float angle = Roll(0.0f, 6.28f);
					const float reach = Roll(8.0f, 50.0f);
					a_fly.goal = a_center + RE::NiPoint3{ std::cos(angle) * reach, std::sin(angle) * reach, Roll(10.0f, 55.0f) };
					a_fly.wait = Roll(0.15f, 0.7f);
				}
			}
			const auto  way = a_fly.goal - a_fly.at;
			const float length = way.Length();
			const float speed = a_fly.bone ? std::clamp(length * 5.0f, 18.0f, 110.0f) : std::clamp(length * 5.0f, 25.0f, a_fly.shy > 0.0f ? 300.0f : 130.0f);
			const float turn = 1.0f - std::exp((a_fly.bone && length < 20.0f ? -16.0f : -7.0f) * a_delta);
			a_fly.way += (Unit(way, { 0.0f, 0.0f, 1.0f }) * speed - a_fly.way) * turn;
			a_fly.at += a_fly.way * a_delta;
		}

		static void Place(RE::NiAVObject& a_bone, const Fly& a_fly, const RE::NiPoint3& a_origin)
		{
			RE::NiPoint3 ahead;
			RE::NiPoint3 up = a_fly.up;
			if (a_fly.sits) {
				const auto side = Unit(up.Cross({ 0.31f, 0.52f, 0.79f }), { 1.0f, 0.0f, 0.0f });
				ahead = side * std::cos(a_fly.turn) + up.Cross(side) * std::sin(a_fly.turn);
			} else {
				ahead = Unit({ a_fly.way.x, a_fly.way.y, a_fly.way.z * 0.4f }, { 0.0f, 1.0f, 0.0f });
				up = { a_fly.flap ? 0.5f * ahead.y : -0.5f * ahead.y, a_fly.flap ? -0.5f * ahead.x : 0.5f * ahead.x, 1.0f };  // it shakes, as the wings beat
			}
			const auto right = Unit(ahead.Cross(up), { 1.0f, 0.0f, 0.0f });
			const auto top = right.Cross(ahead);
			auto&      turn = a_bone.local.rotate;
			for (int i = 0; i < 3; ++i) {
				turn.entry[i][0] = (&right.x)[i];
				turn.entry[i][1] = (&ahead.x)[i];
				turn.entry[i][2] = (&top.x)[i];
			}
			a_bone.local.translate = a_fly.at - a_origin;
			a_bone.local.scale = a_fly.size;
		}

		RE::NiPointer<RE::NiNode>             original;
		std::unordered_map<RE::FormID, Swarm> all;
		std::minstd_rand                      random{ 5 };
		std::chrono::steady_clock::time_point tried;
		bool                                  told = false;
		bool                                  missing = false;
	} flies;

	// ---------- Crows ----------
	// They circle above the dead. Bodies that lie close together share one flock. How they fly is in Crows.h. Never saved
	class Murder
	{
	public:
		static constexpr int kMost = 8;
		bool                 fresh = false;  // for the test key: they fly in, as they would for one that just died

		// Called every second for each body that they want. a_there: they were here before you came
		// a_food: some of them come down to it
		void Want(RE::Actor* a_actor, bool a_there, bool a_food, bool a_person)
		{
			const auto model = a_actor->Get3D(false);
			if (!model || missing) {
				return;
			}
			const auto id = a_actor->GetFormID();
			const auto center = model->worldBound.center;
			auto       it = std::ranges::find_if(all, [&](const auto& a_flock) { return !a_flock->leaves && a_flock->bodies.contains(id); });
			if (it == all.end()) {
				it = std::ranges::find_if(all, [&](const auto& a_flock) { return !a_flock->leaves && a_flock->middle.GetDistance(center) < 2500.0f; });
			}
			if (it == all.end()) {
				if (all.size() >= 4) {
					return;
				}
				auto flock = std::make_unique<Flock>(id ^ static_cast<RE::FormID>(std::chrono::steady_clock::now().time_since_epoch().count() >> 10));  // another flock each time
				flock->middle = center;
				flock->there = a_there;
				all.push_back(std::move(flock));
				it = std::prev(all.end());
			}
			auto& flock = **it;
			flock.bodies[id] = { a_actor->CreateRefHandle(), time };
			if (a_food) {
				flock.food[id] = time;
			}
			if (flock.known.insert(id).second) {
				static constexpr int some[]{ 1, 2, 2, 3, 3, 3, 4, 4, 5, 6 };
				const float          roll = flock.mind.Roll(0.0f, 0.999f);
				const float          size = model->worldBound.radius;
				flock.most = (std::max)(flock.most, size > 150.0f ? 4 + static_cast<int>(roll * 5.0f) : size < 70.0f && !a_person ? 1 + static_cast<int>(roll * 3.0f) : some[static_cast<int>(roll * 10.0f)]);
			}
			const int count = (std::min)(kMost, flock.most + static_cast<int>(flock.bodies.size()) - 1);
			flock.there = a_there && !flock.model && !fresh;  // those that join later fly in
			if (count > flock.count) {
				SKSE::log::info("[{:08X}] {}: {} crows, {}, {} bodies", id, a_actor->GetName(), count, flock.there ? "already there" : "on their way", flock.bodies.size());
				for (; flock.count < count; ++flock.count) {
					flock.mind.Start(flock.birds[flock.count], flock.there);
				}
			}
			if (!flock.model && !flock.waiting) {
				Ask(flock);
			}
		}

		void Update(float a_delta)
		{
			const float delta = std::clamp(a_delta, 0.0f, 0.1f);
			if (delta <= 0.0f) {
				return;
			}
			time += delta;
			for (auto it = all.begin(); it != all.end();) {
				if (Fly(**it, delta)) {
					++it;
				} else {
					Detach((*it)->model);
					Detach((*it)->ground);
					it = all.erase(it);
				}
			}
		}

		void Forget()
		{
			for (const auto& flock : all) {
				Detach(flock->model);
				Detach(flock->ground);
			}
			all.clear();
		}

	private:
		struct Flock
		{
			explicit Flock(RE::FormID a_seed) : mind(a_seed), serial(++last) {}

			Crows::Flock                                                    mind;
			std::uint32_t                                                   serial;
			std::array<Crows::Bird, kMost>                                  birds;
			std::array<float, kMost>                                        floors{ -1e6f, -1e6f, -1e6f, -1e6f, -1e6f, -1e6f, -1e6f, -1e6f };  // the lowest they may fly
			std::array<std::array<RE::NiAVObject*, 5>, kMost>               bones{};   // body, right arm and hand, left arm and hand
			std::unordered_map<RE::FormID, std::pair<RE::ActorHandle, float>> bodies;  // and when each was last wanted
			RE::NiPointer<RE::NiAVObject>                                   model;
			RE::FormID                                                      host = 0;  // the body whose place in the world the model hangs in
			RE::NiPoint3                                                    middle;
			RE::NiPoint3                                                    origin;  // where the model is
			int                                                             count = 0;
			int                                                             most = 0;
			std::unordered_set<RE::FormID>                                  known;  // bodies that have added to that
			float                                                           share = mind.Roll(0.35f, 0.75f);  // of them that eat at the same time
			float                                                           look = 0.0f;
			float                                                           quiet = 4.0f;  // seconds until the next one calls
			int                                                             caller = -1;
			int                                                             looker = 0;
			RE::BSSoundHandle                                               sound;
			bool                                                            there = false;
			bool                                                            waiting = false;
			bool                                                            leaves = false;

			// Those on the ground
			struct Guest
			{
				enum State
				{
					kFlies,
					kComes,
					kStands
				};
				State         state = kFlies;
				Crows::Walker walker;
				RE::FormID    eats = 0;
				RE::NiPoint3  meal;  // where the body was when it came
				float         alarm = -1.0f;  // seconds until it flies up too
			};
			std::array<Guest, kMost>                                        guests;
			std::unordered_map<RE::FormID, float>                           food;  // bodies it can eat from, and when that was last so
			std::array<std::array<RE::NiAVObject*, 4>, kMost>               stands{};  // the other model: feet, body, neck, head
			RE::NiPointer<RE::NiAVObject>                                   ground;
			int                                                             calls = -1;  // this one calls next
			RE::FormID                                                      told = 0;    // only for the log
			float                                                           rest = 7.0f;  // seconds until the next one tries

			static inline std::uint32_t last = 0;
		};

		static RE::Actor* Loaded(const std::pair<RE::ActorHandle, float>& a_body)
		{
			const auto actor = a_body.first.get();
			return actor && actor->Is3DLoaded() ? actor.get() : nullptr;
		}

		static void Detach(const RE::NiPointer<RE::NiAVObject>& a_model)
		{
			if (a_model) {
				SKSE::GetTaskInterface()->AddTask([a_model] {
					if (a_model->parent) {
						a_model->parent->DetachChild(a_model.get());
					}
				});
			}
		}

		// False once there is nothing left of it
		bool Fly(Flock& a_flock, float a_delta)
		{
			const auto host = a_flock.bodies.find(a_flock.host);
			const auto held = host != a_flock.bodies.end() ? Loaded(host->second) : nullptr;
			if (a_flock.model && !held) {
				// That part of the world is gone. They go on above another body, if there is one
				Detach(a_flock.model);
				Detach(a_flock.ground);
				a_flock.model = a_flock.ground = nullptr;
				a_flock.bones = {};
				a_flock.stands = {};
				a_flock.guests = {};
			}
			std::erase_if(a_flock.bodies, [&](const auto& a_entry) { return a_entry.first != a_flock.host && time - a_entry.second.second > 4.0f; });
			if (!a_flock.leaves && std::ranges::all_of(a_flock.bodies, [&](const auto& a_entry) { return time - a_entry.second.second > 4.0f; })) {
				a_flock.leaves = true;
				SKSE::log::info("[{:08X}] the crows leave", a_flock.host);
				a_flock.quiet = (std::min)(a_flock.quiet, 0.6f);
				for (int i = 0; i < a_flock.count; ++i) {
					a_flock.birds[i].wait = a_flock.birds[i].seen > 0.0f ? a_flock.mind.Roll(0.0f, 4.0f) : a_flock.birds[i].wait;  // not all at once
				}
			}
			const auto root = a_flock.model ? a_flock.model->AsNode() : nullptr;
			if (!root) {
				if (a_flock.leaves) {
					return false;
				}
				if (!a_flock.waiting && std::ranges::any_of(a_flock.bodies, [](const auto& a_entry) { return Loaded(a_entry.second) != nullptr; })) {
					Ask(a_flock);
				}
				return true;
			}
			if (const auto body = held && std::ranges::all_of(a_flock.guests, [](const auto& a_guest) { return a_guest.state == Flock::Guest::kFlies; }) ? held->Get3D(false) : nullptr) {  // those on the ground would slide
				a_flock.middle += (body->worldBound.center - a_flock.middle) * (1.0f - std::exp(-0.3f * a_delta));
			}
			const bool looks = (a_flock.look += a_delta) >= 0.25f / static_cast<float>((std::max)(1, a_flock.count));
			if (looks) {
				a_flock.look = 0.0f;
				a_flock.looker = (a_flock.looker + 1) % (std::max)(1, a_flock.count);  // one after the other, as it takes some time
			}
			Visit(a_flock, a_delta);
			bool any = false;
			for (int i = 0; i < kMost; ++i) {
				auto& guest = a_flock.guests[i];
				if (guest.state == Flock::Guest::kStands) {
					any = true;
					continue;
				}
				if (i >= a_flock.count) {
					if (a_flock.bones[i][0]) {
						a_flock.bones[i][0]->local.scale = 0.001f;
					}
					continue;
				}
				auto& bird = a_flock.birds[i];
				if (looks && i == a_flock.looker) {
					Look(a_flock, i);
				}
				bool here = true;
				if (guest.state == Flock::Guest::kComes) {
					if (const int done = a_flock.mind.Settle(bird, a_delta, a_flock.floors[i])) {
						guest.state = done > 0 ? Flock::Guest::kStands : Flock::Guest::kFlies;
						if (done > 0) {
							a_flock.mind.Land(guest.walker, bird.spot, bird.face, bird.food);
							SKSE::log::info("[{:08X}] crow {} is on the ground, after {:.1f} s", guest.eats, i, bird.down);
						} else {
							a_flock.rest = 10.0f;
							SKSE::log::info("[{:08X}] crow {} didn't get down", guest.eats, i);
						}
					}
				} else {
					here = a_flock.mind.Move(bird, a_delta, a_flock.leaves, a_flock.floors[i]);
				}
				any = any || here;
				Pose(a_flock, i, here);
			}
			RE::NiUpdateData update{};
			update.flags = RE::NiUpdateData::Flag::kDirty;
			root->Update(update);
			if (a_flock.ground) {
				// Its model has many feathers, so it is only there while one of them needs it
				const bool stands = std::ranges::any_of(a_flock.guests, [](const auto& a_guest) { return a_guest.state == Flock::Guest::kStands; });
				if (a_flock.ground->GetAppCulled() == stands) {
					a_flock.ground->SetAppCulled(!stands);
				}
				if (stands) {
					a_flock.ground->Update(update);
				}
			}
			Call(a_flock, a_delta, looks);
			return any;
		}

		static bool PutAt(Flock& a_flock)
		{
			using func_t = bool (*)(RE::BSSoundHandle*, float, float, float);  // see Flies
			static REL::Relocation<func_t> func{ RELOCATION_ID(66370, 67631) };
			const auto&                    at = a_flock.birds[a_flock.caller].at;
			return func(&a_flock.sound, a_flock.middle.x + at.x, a_flock.middle.y + at.y, a_flock.middle.z + at.z);
		}

		// Now and then one of them caws, and sometimes another one answers
		void Call(Flock& a_flock, float a_delta, bool a_moves)
		{
			if (a_flock.caller >= 0 && a_moves) {
				if (a_flock.sound.IsPlaying()) {
					PutAt(a_flock);  // it flies on
				} else {
					a_flock.caller = -1;
				}
			}
			a_flock.quiet -= a_delta;
			if (a_flock.quiet > 0.0f || a_flock.count <= 0 || settings.crowVolume <= 0.0f) {
				return;
			}
			a_flock.quiet = a_flock.mind.Roll(0.0f, 1.0f) < 0.3f ? a_flock.mind.Roll(1.2f, 2.8f) : a_flock.mind.Roll(6.0f, 19.0f);
			const int   any = (std::min)(a_flock.count - 1, static_cast<int>(a_flock.mind.Roll(0.0f, static_cast<float>(a_flock.count))));
			const int   who = a_flock.calls >= 0 ? a_flock.calls : any;
			a_flock.calls = -1;
			const auto& bird = a_flock.birds[who];
			const auto  camera = RE::PlayerCamera::GetSingleton();
			const auto  place = a_flock.middle + RE::NiPoint3{ bird.at.x, bird.at.y, bird.at.z };
			if (bird.seen < 0.5f || !camera || !camera->cameraRoot || camera->cameraRoot->world.translate.GetDistance(place) > 6000.0f) {
				return;
			}
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto audio = RE::BSAudioManager::GetSingleton();
			const auto form = data ? data->LookupForm<RE::BGSSoundDescriptorForm>(0x818, "Rigor Mortis.esp") : nullptr;
			a_flock.sound = {};
			const bool good = form && audio && audio->BuildSoundDataFromDescriptor(a_flock.sound, form) && a_flock.sound.IsValid();
			bool       plays = false;
			if (good) {
				a_flock.caller = who;
				PutAt(a_flock);
				a_flock.sound.SetVolume(std::clamp(settings.crowVolume * 0.7f, 0.0f, 1.0f));
				plays = a_flock.sound.Play();
			}
			if (!told) {
				told = true;
				SKSE::log::info("Caw: form {}, sound {}, plays {}", form != nullptr, good, plays);
			}
		}

		static Crows::Vec Rel(const Flock& a_flock, const RE::NiPoint3& a_place)
		{
			return { a_place.x - a_flock.middle.x, a_place.y - a_flock.middle.y, a_place.z - a_flock.middle.z };
		}

		static RE::NiPoint3 Real(const Flock& a_flock, const Crows::Vec& a_place)
		{
			return { a_place.x + a_flock.middle.x, a_place.y + a_flock.middle.y, a_place.z + a_flock.middle.z };
		}

		static RE::bhkWorld* World(const RE::Actor* a_actor)
		{
			const auto cell = a_actor ? a_actor->GetParentCell() : nullptr;
			return cell ? cell->GetbhkWorld() : nullptr;
		}

		static bool Free(RE::bhkWorld* a_world, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			const float     scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick;
			pick.rayInput.from = a_from * scale;
			pick.rayInput.to = a_to * scale;
			pick.rayInput.filterInfo = static_cast<std::uint32_t>(RE::COL_LAYER::kCharController);
			a_world->PickObject(pick);
			return !pick.rayOutput.HasHit();
		}

		// How close you may come before they fly up
		static float Fear()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			return player && player->IsSneaking() ? 150.0f : player && player->IsInCombat() ? 600.0f : 300.0f;
		}

		static float Away(const RE::NiPoint3& a_place)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			return player ? player->GetPosition().GetDistance(a_place) : 1e6f;
		}

		static std::vector<RE::NiPoint3> Parts(RE::NiAVObject* a_model)
		{
			static constexpr const char* names[]{ "NPC Head [Head]", "NPC Spine2 [Spn2]", "NPC Spine1 [Spn1]", "NPC Pelvis [Pelv]", "NPC L Thigh [LThg]", "NPC R Thigh [RThg]", "NPC L Calf [LClf]", "NPC R Calf [RClf]", "NPC L Forearm [LLar]", "NPC R Forearm [RLar]" };
			std::vector<RE::NiPoint3> parts;
			for (const auto name : names) {
				if (const auto bone = a_model->GetObjectByName(name)) {
					parts.push_back(bone->world.translate);
				}
			}
			return parts;
		}

		// Points all over the skin, for bodies of any shape
		static std::vector<RE::NiPoint3> Points(RE::NiAVObject* a_model)
		{
			using V = RE::BSGraphics::Vertex;
			std::vector<RE::NiPoint3> points;
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				const auto data = skin ? skin->skinData.get() : nullptr;
				const auto from = skin ? skin->skinPartition.get() : nullptr;
				if (!data || !data->boneData || !skin->bones || !from || !from->numPartitions || !from->vertexCount || !from->partitions.data() || a_geometry->GetFlags().any(RE::NiAVObject::Flag::kHidden) || a_geometry->AsDynamicTriShape()) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const auto buffer = from->partitions[0].buffData;
				auto       desc = from->partitions[0].vertexDesc;
				const auto stride = desc.GetSize();
				const auto at = desc.HasFlag(V::VF_SKINNED) ? desc.GetAttributeOffset(V::VA_SKINNING) : 0u;
				if (!buffer || !buffer->rawVertexData || !buffer->vertexBuffer || at < 12 || at + 12 > stride) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				REX::W32::D3D11_BUFFER_DESC size{};
				reinterpret_cast<REX::W32::ID3D11Buffer*>(buffer->vertexBuffer)->GetDesc(&size);
				if (size.byteWidth != static_cast<std::size_t>(from->vertexCount) * stride) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const std::uint32_t step = (std::max)(1u, from->vertexCount / 700u);
				for (std::uint32_t i = 0; i < from->vertexCount; i += step) {
					const auto   point = buffer->rawVertexData + static_cast<std::size_t>(i) * stride;
					RE::NiPoint3 place;
					std::memcpy(&place, point, 12);
					int   most = 0;
					float weight = -1.0f;
					for (int k = 0; k < 4; ++k) {
						std::uint16_t half;
						std::memcpy(&half, point + at + 2 * k, 2);
						if (const float own = Wounds::FromHalf(half); own > weight) {
							weight = own;
							most = point[at + 8 + k];
						}
					}
					if (static_cast<std::uint32_t>(most) < data->bones && skin->bones[most]) {
						points.push_back(skin->bones[most]->world * (data->boneData[most].skinToBone * place));
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			return points;
		}

		// Another one stands there, or is about to
		static bool Taken(const Flock& a_flock, int a_index, const RE::NiPoint3& a_spot, float a_room)
		{
			for (int i = 0; i < a_flock.count; ++i) {
				const auto& guest = a_flock.guests[i];
				if (i == a_index || guest.state == Flock::Guest::kFlies) {
					continue;
				}
				const auto close = [&](const Crows::Vec& a_other) { return (a_other - Rel(a_flock, a_spot)).Flat() < a_room; };
				if (guest.state == Flock::Guest::kComes ? close(a_flock.birds[i].spot) : close(guest.walker.at) || close(guest.walker.goal)) {
					return true;
				}
			}
			return false;
		}

		// Deeper than its feet
		static bool IsWet(const RE::NiPoint3& a_ground)
		{
			const auto tes = RE::TES::GetSingleton();
			const auto cell = tes ? tes->GetCell(a_ground) : nullptr;
			if (!cell) {
				return false;
			}
			const auto  under = [&](float a_height) { return std::isfinite(a_height) && std::fabs(a_height) < 1e6f && a_height > a_ground.z + 2.5f; };
			float       height = -1e9f;
			return under(tes->GetWaterHeight(a_ground, cell)) || (cell->GetWaterHeight(a_ground, height) && under(height));
		}

		static bool Open(RE::bhkWorld* a_world, const RE::NiPoint3& a_spot, float a_top, float a_bottom, float& a_ground)
		{
			float roof = 0.0f;
			return Below(a_world, a_spot.x, a_spot.y, a_top, a_bottom, a_ground) && Below(a_world, a_spot.x, a_spot.y, a_top + 1450.0f, a_bottom, roof) && std::fabs(roof - a_ground) <= 12.0f;
		}

		// A place to stand next to the body, looking at a part of it
		static bool Place(Flock& a_flock, int a_index, RE::Actor* a_body, RE::NiPoint3& a_spot, RE::NiPoint3& a_part)
		{
			const auto model = a_body->Get3D(false);
			const auto world = World(a_body);
			if (!model || !world) {
				return false;
			}
			const auto parts = Parts(model);
			if (parts.size() < 6) {
				return PlaceBy(a_flock, a_index, Points(model), world, a_spot, a_part);
			}
			for (int tries = 0; tries < 12; ++tries) {
				const auto  part = parts[static_cast<std::size_t>(a_flock.mind.Roll(0.0f, (std::min)(6.0f, static_cast<float>(parts.size())) - 0.01f))];
				const float angle = a_flock.mind.Roll(0.0f, 6.2832f);
				const float reach = a_flock.mind.Roll(25.0f, 29.0f);
				const RE::NiPoint3 spot{ part.x + std::cos(angle) * reach, part.y + std::sin(angle) * reach, part.z };
				if (Taken(a_flock, a_index, spot, 34.0f) || std::ranges::any_of(parts, [&](const RE::NiPoint3& a_other) { return std::hypot(a_other.x - spot.x, a_other.y - spot.y) < 17.0f; })) {
					continue;  // it would stand in the body
				}
				float ground = 0.0f;
				if (!Open(world, spot, part.z + 50.0f, part.z - 70.0f, ground) || std::fabs(ground - part.z) > 40.0f || IsWet({ spot.x, spot.y, ground })) {
					continue;
				}
				a_spot = { spot.x, spot.y, ground };
				a_part = { part.x, part.y, part.z + 4.0f };
				return true;
			}
			return false;
		}

		// The same for animals: from a point on the skin outward, until it is clear of the body
		static bool PlaceBy(Flock& a_flock, int a_index, const std::vector<RE::NiPoint3>& a_points, RE::bhkWorld* a_world, RE::NiPoint3& a_spot, RE::NiPoint3& a_part)
		{
			if (a_points.size() < 30) {
				return false;
			}
			const float lowest = std::ranges::min_element(a_points, {}, &RE::NiPoint3::z)->z;  // most points of a large animal are high up
			RE::NiPoint3 center;
			for (const auto& point : a_points) {
				center += point;
			}
			center = center / static_cast<float>(a_points.size());
			int inside = 0, taken = 0, blocked = 0, wet = 0, far_ = 0;
			for (int tries = 0; tries < 24; ++tries) {
				const auto  from = a_points[static_cast<std::size_t>(a_flock.mind.Roll(0.0f, static_cast<float>(a_points.size()) - 0.51f)) % a_points.size()];
				const float angle = std::atan2(from.y - center.y, from.x - center.x) + a_flock.mind.Roll(-0.7f, 0.7f);
				RE::NiPoint3 spot = from;
				bool         clear = false;
				for (float reach = 16.0f; reach < 200.0f && !clear; reach += 3.0f) {
					spot = { from.x + std::cos(angle) * reach, from.y + std::sin(angle) * reach, from.z };
					clear = std::ranges::none_of(a_points, [&](const RE::NiPoint3& a_other) { return (a_other.x - spot.x) * (a_other.x - spot.x) + (a_other.y - spot.y) * (a_other.y - spot.y) < 256.0f; });
				}
				float ground = 0.0f;
				if (!clear) {
					++inside;
					continue;
				}
				if (Taken(a_flock, a_index, spot, 34.0f)) {
					++taken;
					continue;
				}
				if (!Open(a_world, spot, from.z + 50.0f, (std::min)(from.z - 120.0f, lowest - 60.0f), ground)) {
					++blocked;
					continue;
				}
				if (IsWet({ spot.x, spot.y, ground })) {
					++wet;
					continue;
				}
				// What it can reach from there
				const RE::NiPoint3* best = nullptr;
				float               least = 23.0f;
				for (const auto& point : a_points) {
					const float away = std::hypot(point.x - spot.x, point.y - spot.y);
					if (away < least && point.z > ground - 6.0f && point.z < ground + 24.0f) {
						least = away;
						best = &point;
					}
				}
				if (!best) {
					++far_;
					continue;
				}
				a_spot = { spot.x, spot.y, ground };
				a_part = { best->x, best->y, (std::max)(best->z, ground + 2.0f) };
				return true;
			}
			SKSE::log::info("No place: {} inside, {} taken, {} blocked, {} wet, {} out of reach", inside, taken, blocked, wet, far_);
			return false;
		}

		// It hops in a straight line, and not over the body
		static bool Around(RE::NiAVObject* a_model, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto parts = Parts(a_model);
			if (parts.size() < 6) {
				parts = Points(a_model);
			}
			for (int i = 1; i < 10; ++i) {
				const auto at = a_from + (a_to - a_from) * (static_cast<float>(i) / 10.0f);
				if (std::ranges::any_of(parts, [&](const RE::NiPoint3& a_part) { return std::hypot(a_part.x - at.x, a_part.y - at.y) < 13.0f; })) {
					return false;
				}
			}
			return true;
		}

		// Some of them come down to eat, and fly up again when you come close
		void Visit(Flock& a_flock, float a_delta)
		{
			using Guest = Flock::Guest;
			std::erase_if(a_flock.food, [&](const auto& a_entry) { return time - a_entry.second > 3.0f; });
			if (!a_flock.ground) {
				return;
			}
			int  below = 0;
			bool coming = false;
			for (int i = 0; i < a_flock.count; ++i) {
				auto& guest = a_flock.guests[i];
				auto& bird = a_flock.birds[i];
				if (guest.state == Guest::kFlies) {
					continue;
				}
				const auto eaten = a_flock.food.contains(guest.eats) ? a_flock.bodies.find(guest.eats) : a_flock.bodies.end();
				const auto body = eaten != a_flock.bodies.end() ? Loaded(eaten->second) : nullptr;
				const auto model = body ? body->Get3D(false) : nullptr;
				const bool gone = a_flock.leaves || !model || model->worldBound.center.GetDistance(guest.meal) > 45.0f;
				if (guest.state == Guest::kComes) {
					if (gone || Away(Real(a_flock, bird.spot)) < Fear() * 1.2f) {
						if (bird.past) {
							bird.flee = { bird.face.x, bird.face.y, 0.8f };
							bird.flees = 1.0f;
						}
						guest.state = Guest::kFlies;
						a_flock.rest = a_flock.mind.Roll(15.0f, 30.0f);
					} else {
						++below;
						coming = true;
					}
					continue;
				}
				auto&      walker = guest.walker;
				const auto here = Real(a_flock, walker.at);
				const bool scared = Away(here) < Fear();
				if (gone && guest.alarm < 0.0f) {
					guest.alarm = a_flock.mind.Roll(0.1f, 1.5f);
				}
				if (scared || (guest.alarm >= 0.0f && (guest.alarm -= a_delta) <= 0.0f)) {
					const auto player = RE::PlayerCharacter::GetSingleton();
					const auto from = player ? here - player->GetPosition() : RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
					SKSE::log::info("[{:08X}] crow {} flies up after {:.0f} s: {}", guest.eats, i, walker.since, scared ? "someone is close" : gone ? "the food is gone" : "another one did");
					// Not all the same way, and not through a rock or a wall
					const float side = i % 2 ? 1.0f : -1.0f;
					const float ahead = std::atan2(from.y, from.x);
					float       turn = ahead + side * a_flock.mind.Roll(0.15f, 0.7f);
					if (const auto space = World(body)) {
						for (const float aside : { 0.0f, 0.5f, -0.9f, 1.0f, -1.4f, 1.6f, -2.0f, 2.2f }) {
							const float        way = turn + side * aside;
							const RE::NiPoint3 start = here + RE::NiPoint3{ 0.0f, 0.0f, 16.0f };
							const RE::NiPoint3 out{ std::cos(way), std::sin(way), 0.0f };
							const RE::NiPoint3 wing{ -out.y * 35.0f, out.x * 35.0f, 0.0f };
							const RE::NiPoint3 end = start + out * 170.0f + RE::NiPoint3{ 0.0f, 0.0f, 230.0f };
							if (Free(space, start, end) && Free(space, start, end + wing) && Free(space, start, end - wing)) {
								turn = way;
								break;
							}
						}
					}
					a_flock.mind.Rise(bird, walker, { std::cos(turn), std::sin(turn), 0.0f });
					a_flock.floors[i] = -1e6f;
					Hide(a_flock, i);
					guest.state = Guest::kFlies;
					guest.alarm = -1.0f;
					a_flock.rest = a_flock.mind.Roll(20.0f, 40.0f);
					if (scared) {
						// It warns the others
						a_flock.quiet = (std::min)(a_flock.quiet, 0.15f);
						a_flock.calls = i;
						for (int k = 0; k < a_flock.count; ++k) {
							auto& other = a_flock.guests[k];
							if (other.state == Guest::kStands && other.alarm < 0.0f && (other.walker.at - walker.at).Flat() < 900.0f) {
								other.alarm = a_flock.mind.Roll(0.08f, 0.6f);
							}
						}
					}
					continue;
				}
				++below;
				const auto world = World(body);
				a_flock.mind.Walk(walker, a_delta, [&](float a_x, float a_y, float& a_z) {
					float height = 0.0f;
					if (!world || Taken(a_flock, i, Real(a_flock, { a_x, a_y, 0.0f }), 24.0f) ||
						!Below(world, a_flock.middle.x + a_x, a_flock.middle.y + a_y, a_flock.middle.z + walker.at.z + 40.0f, a_flock.middle.z + walker.at.z - 40.0f, height)) {
						return false;
					}
					a_z = height - a_flock.middle.z;
					return !IsWet({ a_flock.middle.x + a_x, a_flock.middle.y + a_y, height });
				});
				if (walker.bored) {
					walker.bored = false;
					RE::NiPoint3 spot;
					RE::NiPoint3 part;
					if (body && model && Place(a_flock, i, body, spot, part) && spot.GetDistance(here) < 110.0f && Around(model, here, spot)) {
						walker.goal = Rel(a_flock, spot);
						walker.food = Rel(a_flock, part);
					}
				}
				Stand(a_flock, i);
			}
			// One after the other, and some of them stay in the air
			if ((a_flock.rest -= a_delta) > 0.0f || a_flock.leaves || a_flock.food.empty() || coming || below >= std::clamp(static_cast<int>(std::lround(static_cast<float>(a_flock.count) * a_flock.share)), 1, 4)) {
				return;
			}
			a_flock.rest = 3.0f;
			const auto next = std::next(a_flock.food.begin(), static_cast<int>(a_flock.mind.Roll(0.0f, static_cast<float>(a_flock.food.size()) - 0.01f)))->first;
			const auto known = a_flock.bodies.find(next);
			const auto actor = known != a_flock.bodies.end() ? Loaded(known->second) : nullptr;
			const auto world = World(actor);
			const int  who = (std::min)(a_flock.count - 1, static_cast<int>(a_flock.mind.Roll(0.0f, static_cast<float>(a_flock.count))));
			auto&      bird = a_flock.birds[who];
			if (!world || a_flock.guests[who].state != Guest::kFlies || bird.wait > 0.0f || bird.seen < 0.9f || bird.at.Flat() > 1500.0f) {
				a_flock.rest = 0.5f;
				return;
			}
			RE::NiPoint3 spot;
			RE::NiPoint3 part;
			if (const bool found = Place(a_flock, who, actor, spot, part); !found || Away(spot) < Fear() * 1.4f || Away(spot) > 4000.0f) {
				if (!found && a_flock.told != next) {
					a_flock.told = next;
					SKSE::log::info("[{:08X}] {}: no place for a crow yet, {} parts, {} points", next, actor->GetName(), Parts(actor->Get3D(false)).size(), Points(actor->Get3D(false)).size());
				}
				return;
			}
			// From its own side if the way is free there, or else from another
			const auto  to = Rel(a_flock, spot);
			const float side = std::atan2(bird.at.y - to.y, bird.at.x - to.x);
			for (int i = 0; i < 8; ++i) {
				const float        angle = side + (i % 2 ? -0.785f : 0.785f) * static_cast<float>((i + 1) / 2);
				const RE::NiPoint3 entry{ spot.x + std::cos(angle) * 420.0f, spot.y + std::sin(angle) * 420.0f, spot.z + 250.0f };
				if (Free(world, entry, spot + RE::NiPoint3{ 0.0f, 0.0f, 14.0f })) {
					bird.entry = Rel(a_flock, entry);
					bird.spot = to;
					bird.food = Rel(a_flock, part);
					bird.past = false;
					bird.down = 0.0f;
					auto& guest = a_flock.guests[who];
					guest.eats = next;
					guest.meal = actor->Get3D(false)->worldBound.center;
					guest.alarm = -1.0f;
					guest.state = Guest::kComes;
					a_flock.rest = a_flock.mind.Roll(4.0f, 14.0f);
					SKSE::log::info("[{:08X}] {}: crow {} comes down, {} are there, you are {:.0f} away", next, actor->GetName(), who, below, Away(spot));
					return;
				}
			}
		}

		static void Hide(Flock& a_flock, int a_index)
		{
			if (a_flock.stands[a_index][0]) {
				a_flock.stands[a_index][0]->local.scale = 0.001f;
			}
			for (const int k : { 1, 3 }) {
				if (a_flock.bones[a_index][k]) {
					a_flock.bones[a_index][k]->local.scale = 1.0f;
				}
			}
		}

		// Shows the one on the ground. Right after it came down the wings of the other model fold away
		static void Stand(Flock& a_flock, int a_index)
		{
			const auto& bones = a_flock.stands[a_index];
			auto&       bird = a_flock.birds[a_index];
			const auto& walker = a_flock.guests[a_index].walker;
			if (std::ranges::any_of(bones, [](const auto a_bone) { return !a_bone; })) {
				return;
			}
			const auto set = [](RE::NiAVObject* a_bone, float a_turn, float a_down) {
				const float c = std::cos(a_turn), s = std::sin(a_turn), d = std::cos(a_down), e = std::sin(a_down);
				auto&       to = a_bone->local.rotate.entry;
				to[0][0] = c, to[0][1] = -s * d, to[0][2] = -s * e;
				to[1][0] = s, to[1][1] = c * d, to[1][2] = c * e;
				to[2][0] = 0.0f, to[2][1] = -e, to[2][2] = d;
			};
			const auto feet = walker.at + Crows::Vec{ 0.0f, 0.0f, walker.lift };
			bones[0]->local.translate = Real(a_flock, feet) - a_flock.origin;
			bones[0]->local.scale = bird.size;
			set(bones[0], walker.heading - 1.5708f, 0.0f);
			set(bones[1], 0.0f, walker.body);
			set(bones[2], walker.turn * 0.5f, walker.neck);
			set(bones[3], walker.turn * 0.5f, walker.head);

			bird.at = walker.at + Crows::Vec{ 0.0f, 0.0f, 12.0f };  // its voice comes from there
			const float fold = 1.0f - walker.since / 0.22f;
			const auto& wings = a_flock.bones[a_index];
			if (std::ranges::all_of(wings, [](const auto a_bone) { return a_bone != nullptr; })) {
				if (fold > 0.0f) {
					wings[1]->local.scale = wings[3]->local.scale = (std::max)(0.01f, fold);
				} else {
					wings[0]->local.scale = 0.001f;
					wings[1]->local.scale = wings[3]->local.scale = 1.0f;
				}
			}
		}

		// They stay above hills, roofs and cliffs
		static void Look(Flock& a_flock, int a_index)
		{
			const auto tes = RE::TES::GetSingleton();
			const auto host = a_flock.bodies.find(a_flock.host);
			const auto actor = host != a_flock.bodies.end() ? Loaded(host->second) : nullptr;
			const auto cell = actor ? actor->GetParentCell() : nullptr;
			const auto world = cell ? cell->GetbhkWorld() : nullptr;
			const auto middle = a_flock.middle;
			a_flock.floors[a_index] = Crows::Flock::Look(a_flock.birds[a_index], a_flock.floors[a_index], [&](float a_x, float a_y, float& a_top) {
				float      land = 0.0f;
				const bool known = tes && tes->GetLandHeight({ middle.x + a_x, middle.y + a_y, middle.z }, land);
				float      top = 0.0f;
				const bool hit = world && Below(world, middle.x + a_x, middle.y + a_y, middle.z + 3500.0f, known ? land - 10.0f : middle.z - 300.0f, top);
				if (!known && !hit) {
					return false;
				}
				a_top = (hit && known ? (std::max)(land + 150.0f, top) : hit ? top : land + 150.0f) - middle.z;
				return true;
			});
		}

		static void Pose(Flock& a_flock, int a_index, bool a_here)
		{
			const auto& bones = a_flock.bones[a_index];
			const auto& bird = a_flock.birds[a_index];
			if (std::ranges::any_of(bones, [](const auto a_bone) { return !a_bone; })) {
				return;
			}
			Crows::Vec axes[3];
			Crows::Flock::Axes(bird, axes[0], axes[1], axes[2]);
			for (int k = 0; k < 3; ++k) {
				bones[0]->local.rotate.entry[0][k] = axes[k].x;
				bones[0]->local.rotate.entry[1][k] = axes[k].y;
				bones[0]->local.rotate.entry[2][k] = axes[k].z;
			}
			const auto at = bird.at + axes[2] * bird.lift;
			bones[0]->local.translate = a_flock.middle - a_flock.origin + RE::NiPoint3{ at.x, at.y, at.z };
			bones[0]->local.scale = a_here ? (std::max)(0.001f, bird.size * bird.seen) : 0.001f;
			for (int k = 1; k < 5; ++k) {
				const float angle = (k % 2 ? bird.arm : bird.hand) * (k < 3 ? 1.0f : -1.0f);
				auto&       turn = bones[k]->local.rotate.entry;
				turn[0][0] = turn[2][2] = std::cos(angle);
				turn[2][0] = std::sin(angle);
				turn[0][2] = -turn[2][0];
			}
		}

		void Ask(Flock& a_flock)
		{
			a_flock.waiting = true;
			SKSE::GetTaskInterface()->AddTask([this, serial = a_flock.serial] {
				const std::scoped_lock guard{ lock };
				if (const auto it = std::ranges::find_if(all, [&](const auto& a_entry) { return a_entry->serial == serial; }); it != all.end()) {
					(*it)->waiting = false;
					Start(**it);
				}
			});
		}

		void Start(Flock& a_flock)
		{
			const auto host = std::ranges::find_if(a_flock.bodies, [](const auto& a_entry) { return Loaded(a_entry.second) != nullptr; });
			const auto actor = host != a_flock.bodies.end() ? Loaded(host->second) : nullptr;
			const auto body = actor ? actor->Get3D(false) : nullptr;
			const auto scene = body ? body->parent : nullptr;
			if (!scene || missing) {
				return;
			}
			if (!original) {
				const auto error = RE::BSModelDB::Demand("Effects\\LVX_Crows.nif", original, RE::BSModelDB::DBTraits::ArgsType{});
				SKSE::log::info("Crow mesh: {} (code {})", original ? "ready" : "missing", static_cast<int>(error));
				if (!original) {
					missing = true;
					return;
				}
			}
			a_flock.model.reset(original->Clone());
			const auto root = a_flock.model ? a_flock.model->AsNode() : nullptr;
			if (!root) {
				a_flock.model = nullptr;
				return;
			}
			a_flock.host = host->first;
			a_flock.origin = a_flock.middle;
			if (!standing && !told2) {
				told2 = true;
				const auto error = RE::BSModelDB::Demand("Effects\\LVX_CrowsDown.nif", standing, RE::BSModelDB::DBTraits::ArgsType{});
				SKSE::log::info("Mesh of crows on the ground: {} (code {})", standing ? "ready" : "missing", static_cast<int>(error));
			}
			a_flock.ground.reset(standing ? standing->Clone() : nullptr);
			const auto below = a_flock.ground ? a_flock.ground->AsNode() : nullptr;
			a_flock.stands = {};
			for (int i = 0; below && i < kMost; ++i) {
				static constexpr const char* joints[]{ "", "B", "N", "H" };
				for (int k = 0; k < 4; ++k) {
					a_flock.stands[i][k] = below->GetObjectByName(fmt::format("LVX_Down{}{}", i, joints[k]));
				}
				Hide(a_flock, i);
			}
			static constexpr const char* parts[]{ "", "R", "RR", "L", "LL" };
			for (int i = 0; i < kMost; ++i) {
				for (int k = 0; k < 5; ++k) {
					a_flock.bones[i][k] = root->GetObjectByName(fmt::format("LVX_Crow{}{}", i, parts[k]));
				}
				if (a_flock.bones[i][0]) {
					a_flock.bones[i][0]->local.scale = 0.001f;
				}
				if (i < a_flock.count) {
					Look(a_flock, i);
					Pose(a_flock, i, true);
				}
			}
			RE::NiTransform place;
			place.translate = a_flock.origin;
			for (const auto one : { root, below }) {
				if (!one) {
					continue;
				}
				one->local = scene->world.Invert() * place;
				one->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kIgnoreFade);
				RE::BSVisit::TraverseScenegraphGeometries(one, [](RE::BSGeometry* a_geometry) {
					a_geometry->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw);  // they fly far from where the model is
					return RE::BSVisit::BSVisitControl::kContinue;
				});
				if (const auto fade = one->AsFadeNode()) {
					fade->GetRuntimeData().currentFade = 1.0f;
				}
				scene->AttachChild(one, false);
				RE::NiUpdateData update{};
				update.flags = RE::NiUpdateData::Flag::kDirty;
				one->Update(update);
			}
		}

		RE::NiPointer<RE::NiNode>           original;
		RE::NiPointer<RE::NiNode>           standing;  // the same crows, on the ground
		bool                                told2 = false;
		std::vector<std::unique_ptr<Flock>> all;
		bool                                told = false;
		float                               time = 0.0f;
		bool                                missing = false;
	} crows;

	// ---------- The paint of a dead body ----------
	// Drawn for each mesh in the background, so that it runs on over the edges of the texture, from the body to the hands, feet and head
	class Painter
	{
	public:
		enum class State
		{
			kReady,
			kWait,
			kNever
		};

		// A loaded texture of ours: what we make is a copy of it with another picture
		void Load(const RE::NiPointer<RE::NiTexture>& a_like)
		{
			using Source = RE::NiSourceTexture;
			const auto from = a_like && *reinterpret_cast<std::uintptr_t*>(a_like.get()) == REL::Relocation<std::uintptr_t>{ RE::VTABLE_NiSourceTexture[0] }.address() ? static_cast<Source*>(a_like.get()) : nullptr;
			const auto data = from ? reinterpret_cast<Data*>(from->rendererTexture) : nullptr;
			if (data && data->texture && data->resourceView) {
				REX::W32::D3D11_TEXTURE2D_DESC desc{};
				reinterpret_cast<REX::W32::ID3D11Texture2D*>(data->texture)->GetDesc(&desc);
				// The game leaves the size in there empty. What counts is that the view is one of this very texture
				REX::W32::ID3D11Resource* seen = nullptr;
				reinterpret_cast<REX::W32::ID3D11ShaderResourceView*>(data->resourceView)->GetResource(&seen);
				if (seen && reinterpret_cast<void*>(seen) == reinterpret_cast<void*>(data->texture) && desc.width) {
					like = a_like;
				}
				if (seen) {
					seen->Release();
				}
				std::array<std::uint64_t, 5> raw{};
				std::memcpy(raw.data(), static_cast<const void*>(data), sizeof(raw));
				SKSE::log::info("Painter: {}, {}x{}, levels {}, format {}, same {}, rest {:X} {:X} {:X}", like ? "ready" : "off", desc.width, desc.height, desc.mipLevels, static_cast<int>(desc.format), reinterpret_cast<void*>(seen) == reinterpret_cast<void*>(data->texture), raw[1], raw[3], raw[4]);
			} else {
				SKSE::log::info("Painter: off");
			}
		}

		// Puts another picture into a texture the game has loaded, before anything is drawn with it. The game may have loaded it smaller
		static bool Repaint(const RE::NiPointer<RE::NiTexture>& a_texture, const Tone::Bytes& a_file)
		{
			const auto in = Tone::Read(a_file);
			const auto device = RE::BSGraphics::Renderer::GetDevice();
			const auto source = a_texture && *reinterpret_cast<std::uintptr_t*>(a_texture.get()) == REL::Relocation<std::uintptr_t>{ RE::VTABLE_NiSourceTexture[0] }.address() ? static_cast<RE::NiSourceTexture*>(a_texture.get()) : nullptr;
			const auto data = source ? reinterpret_cast<Data*>(source->rendererTexture) : nullptr;
			if (!device || !data || !data->texture || !data->resourceView || (in.kind != Tone::Kind::kBC1 && in.kind != Tone::Kind::kBC3)) {
				SKSE::log::info("Repaint: not possible. Texture {}, ours to read {}, loaded {}", a_texture ? "found" : "missing", source ? "yes" : "no", data ? (data->texture ? (data->resourceView ? "yes" : "no view") : "no picture") : "no");
				return false;
			}
			const auto old = reinterpret_cast<REX::W32::ID3D11Texture2D*>(data->texture);
			const auto oldView = reinterpret_cast<REX::W32::ID3D11ShaderResourceView*>(data->resourceView);
			REX::W32::ID3D11Resource* seen = nullptr;
			oldView->GetResource(&seen);
			const bool same = reinterpret_cast<void*>(seen) == reinterpret_cast<void*>(old);
			if (seen) {
				seen->Release();
			}
			REX::W32::D3D11_TEXTURE2D_DESC desc{};
			old->GetDesc(&desc);
			if (!same || desc.width != in.width || desc.height != in.height || desc.mipLevels != in.levels) {
				SKSE::log::info("Repaint: loaded as {}x{}, levels {}, format {}, same {}. The file is {}x{}, levels {}", desc.width, desc.height, desc.mipLevels, static_cast<int>(desc.format), same, in.width, in.height, in.levels);
			}
			if (in.Offset(in.levels) > a_file.size()) {
				return false;
			}
			desc = {};
			desc.width = static_cast<std::uint32_t>(in.width);
			desc.height = static_cast<std::uint32_t>(in.height);
			desc.mipLevels = static_cast<std::uint32_t>(in.levels);
			desc.arraySize = 1;
			desc.format = in.kind == Tone::Kind::kBC1 ? REX::W32::DXGI_FORMAT_BC1_UNORM : REX::W32::DXGI_FORMAT_BC3_UNORM;
			desc.sampleDesc.count = 1;
			desc.usage = REX::W32::D3D11_USAGE_IMMUTABLE;
			desc.bindFlags = REX::W32::D3D11_BIND_SHADER_RESOURCE;
			desc.cpuAccessFlags = {};
			desc.miscFlags = {};
			std::vector<REX::W32::D3D11_SUBRESOURCE_DATA> levels;
			for (std::size_t i = 0; i < in.levels; ++i) {
				const auto across = ((std::max)(std::size_t{ 1 }, in.width >> i) + 3) / 4;
				levels.push_back({ a_file.data() + in.Offset(i), static_cast<std::uint32_t>(across * (in.kind == Tone::Kind::kBC1 ? 8 : 16)), 0 });
			}
			REX::W32::ID3D11Texture2D*          texture = nullptr;
			REX::W32::ID3D11ShaderResourceView* view = nullptr;
			if (device->CreateTexture2D(&desc, levels.data(), &texture) < 0 || !texture) {
				return false;
			}
			if (device->CreateShaderResourceView(texture, nullptr, &view) < 0 || !view) {
				texture->Release();
				return false;
			}
			data->texture = reinterpret_cast<decltype(data->texture)>(texture);
			data->resourceView = reinterpret_cast<decltype(data->resourceView)>(view);
			oldView->Release();
			old->Release();
			return true;
		}

		State Get(RE::BSGeometry* a_geometry, Paint::Kind a_kind, int a_pattern, RE::NiPointer<RE::NiTexture>& a_texture)
		{
			const auto whole = Flesh::WholeOf(a_geometry);
			if (!like || !whole) {
				return State::kNever;
			}
			const auto key = std::tuple{ whole, static_cast<int>(a_kind), a_pattern };
			auto       it = pieces.find(key);
			if (it == pieces.end()) {
				if (started || std::ranges::count_if(pieces, [](const auto& a_pair) { return a_pair.second.job.valid(); }) >= 3) {
					return State::kWait;
				}
				started = true;
				it = pieces.try_emplace(key).first;
				auto& piece = it->second;
				piece.whole.reset(whole);
				piece.name = a_geometry->name.c_str() ? a_geometry->name.c_str() : "";
				Paint::Mesh mesh;
				if (const auto why = Read(a_geometry, *whole, mesh)) {
					piece.failed = true;
					SKSE::log::info("Paint: {} gets the plain texture, {}", piece.name, why);
				} else {
					piece.job = std::async(std::launch::async, [mesh = std::move(mesh), a_kind, a_pattern, size = Flesh::SizeOf(), from = like.get()] {
						const auto thread = GetCurrentThread();
						const auto before = GetThreadPriority(thread);
						SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
						const auto made = Make(Paint::Draw(mesh, a_kind, size, a_pattern, false, [] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); }), from);
						SetThreadPriority(thread, before);
						return made;
					});
				}
			}
			auto& piece = it->second;
			piece.used = std::chrono::steady_clock::now();
			a_texture = piece.texture;
			return piece.texture ? State::kReady : piece.failed ? State::kNever : State::kWait;
		}

		void Update()
		{
			started = false;
			const auto time = std::chrono::steady_clock::now();
			for (auto& [key, piece] : pieces) {
				if (piece.job.valid() && piece.job.wait_for(0s) == std::future_status::ready) {
					piece.texture.reset(piece.job.get());
					piece.failed = !piece.texture;
					++drawn;
					SKSE::log::info("Paint: {} kind {}, pattern {}: {}. {} drawn, {} kept", piece.name, std::get<1>(key), std::get<2>(key), piece.failed ? "FAILED" : "drawn", drawn, pieces.size());
				}
			}
			if (time - swept < 5s) {
				return;
			}
			swept = time;
			std::erase_if(pieces, [&](const auto& a_pair) {
				const auto& piece = a_pair.second;
				return !piece.job.valid() && time - piece.used > 60s && (!piece.texture || piece.texture->GetRefCount() == 1);
			});
			std::vector<Ours*> free;
			{
				const std::scoped_lock guard{ graveLock };
				std::erase_if(grave, [&](const auto& a_pair) {
					if (time - a_pair.second < 5s) {
						return false;
					}
					free.push_back(a_pair.first);
					return true;
				});
			}
			for (const auto ours : free) {
				Free(ours);
			}
		}

	private:
		using Data = RE::NiTexture::RendererData;

		// Laid out as the game's NiSourceTexture. As with the meshes, only what deletes it is our own
		struct Ours
		{
			alignas(8) std::array<std::byte, sizeof(RE::NiSourceTexture)> game;
			alignas(8) std::array<std::byte, sizeof(Data)> data;
		};

		struct Piece
		{
			RE::NiPointer<RE::NiSkinPartition>    whole;
			RE::NiPointer<RE::NiTexture>          texture;
			std::future<RE::NiTexture*>           job;
			std::string                           name;
			std::chrono::steady_clock::time_point used;
			bool                                  failed = false;
		};

		static std::uintptr_t Table()
		{
			static const auto table = [] {
				static std::array<std::uintptr_t, 0x2C> copy{};  // what it is, then 0x2B functions
				const REL::Relocation<std::uintptr_t>   original{ RE::VTABLE_NiSourceTexture[0] };
				std::memcpy(copy.data(), reinterpret_cast<const std::uintptr_t*>(original.address()) - 1, sizeof(copy));
				copy[1] = reinterpret_cast<std::uintptr_t>(&Destroy);
				copy[2] = reinterpret_cast<std::uintptr_t>(&Delete);
				return reinterpret_cast<std::uintptr_t>(&copy[1]);
			}();
			return table;
		}

		static void* Destroy(Ours* a_ours, std::uint32_t)
		{
			Delete(a_ours);
			return a_ours;
		}

		// Not at once: the frame being drawn may still use it
		static void Delete(Ours* a_ours)
		{
			const std::scoped_lock guard{ graveLock };
			grave.emplace_back(a_ours, std::chrono::steady_clock::now());
		}

		static void Free(Ours* a_ours)
		{
			const auto data = reinterpret_cast<Data*>(a_ours->data.data());
			reinterpret_cast<REX::W32::ID3D11ShaderResourceView*>(data->resourceView)->Release();
			reinterpret_cast<REX::W32::ID3D11Texture2D*>(data->texture)->Release();
			reinterpret_cast<RE::NiSourceTexture*>(a_ours)->name = RE::BSFixedString();
			delete a_ours;
		}

		static RE::NiTexture* Make(const Paint::Picture& a_picture, RE::NiTexture* a_like)
		{
			const auto device = RE::BSGraphics::Renderer::GetDevice();
			if (!device || a_picture.levels.empty()) {
				return nullptr;
			}
			REX::W32::D3D11_TEXTURE2D_DESC desc{};
			desc.width = desc.height = static_cast<std::uint32_t>(a_picture.side);
			desc.mipLevels = static_cast<std::uint32_t>(a_picture.levels.size());
			desc.arraySize = 1;
			desc.format = REX::W32::DXGI_FORMAT_BC3_UNORM;
			desc.sampleDesc.count = 1;
			desc.usage = REX::W32::D3D11_USAGE_IMMUTABLE;
			desc.bindFlags = REX::W32::D3D11_BIND_SHADER_RESOURCE;
			std::vector<REX::W32::D3D11_SUBRESOURCE_DATA> levels;
			for (std::size_t i = 0; i < a_picture.levels.size(); ++i) {
				levels.push_back({ a_picture.levels[i].data(), static_cast<std::uint32_t>((std::max)(1, (a_picture.side >> i) / 4) * 16), 0 });
			}
			REX::W32::ID3D11Texture2D*          texture = nullptr;
			REX::W32::ID3D11ShaderResourceView* view = nullptr;
			if (device->CreateTexture2D(&desc, levels.data(), &texture) < 0 || !texture) {
				return nullptr;
			}
			if (device->CreateShaderResourceView(texture, nullptr, &view) < 0 || !view) {
				texture->Release();
				return nullptr;
			}
			const auto from = static_cast<RE::NiSourceTexture*>(a_like);
			const auto ours = new Ours{};
			const auto data = reinterpret_cast<Data*>(ours->data.data());
			std::memcpy(static_cast<void*>(data), from->rendererTexture, sizeof(Data));
			data->texture = reinterpret_cast<decltype(data->texture)>(texture);
			data->unk08 = 0;
			data->resourceView = reinterpret_cast<decltype(data->resourceView)>(view);
			if (data->width) {  // left empty where the game does so too
				data->width = data->height = static_cast<std::uint16_t>(a_picture.side);
				data->unk1C = static_cast<std::uint8_t>(desc.mipLevels);
				data->unk1D = static_cast<std::uint8_t>(desc.format);
			}
			const auto made = reinterpret_cast<RE::NiSourceTexture*>(ours);
			std::memcpy(ours->game.data(), static_cast<const void*>(from), ours->game.size());
			*reinterpret_cast<std::uintptr_t*>(ours->game.data()) = Table();
			*reinterpret_cast<std::uint32_t*>(ours->game.data() + 8) = 0;  // nobody holds it yet
			std::memset(static_cast<void*>(&made->name), 0, sizeof(made->name));
			made->name = from->name;
			made->prev = made->next = nullptr;  // not in the game's list
			made->unk40 = nullptr;
			made->rendererTexture = reinterpret_cast<decltype(made->rendererTexture)>(data);
			return made;
		}

		// Null when it went well
		static const char* Read(RE::BSGeometry* a_geometry, const RE::NiSkinPartition& a_from, Paint::Mesh& a_mesh)
		{
			using V = RE::BSGraphics::Vertex;
			if (!a_from.numPartitions || !a_from.vertexCount || !a_from.partitions.data()) {
				return "it is empty";
			}
			const auto& first = a_from.partitions[0];
			auto        desc = first.vertexDesc;
			if (!first.buffData || !first.buffData->rawVertexData || !first.buffData->vertexBuffer) {
				return "its points are not kept";
			}
			const auto                  stride = desc.GetSize();
			REX::W32::D3D11_BUFFER_DESC buffer{};
			reinterpret_cast<REX::W32::ID3D11Buffer*>(first.buffData->vertexBuffer)->GetDesc(&buffer);
			const auto uv = desc.HasFlag(V::VF_UV) ? desc.GetAttributeOffset(V::VA_TEXCOORD0) : stride;
			if (uv + 4 > stride || buffer.byteWidth != static_cast<std::size_t>(a_from.vertexCount) * stride) {
				return "its points are of a kind we don't know";
			}
			const auto dynamic = a_geometry->AsDynamicTriShape();
			if (!dynamic && uv < 12) {
				return "its points have no place";
			}
			const auto frame = Flesh::FrameOf(a_geometry->GetGeometryRuntimeData().skinInstance.get());
			const auto fill = [&](const std::uint8_t* a_places, std::size_t a_stride) {
				a_mesh.places.resize(a_from.vertexCount);
				a_mesh.uvs.resize(a_from.vertexCount);
				for (std::uint32_t i = 0; i < a_from.vertexCount; ++i) {
					Wounds::Vec   place;
					std::uint16_t half[2];
					std::memcpy(&place, a_places + i * a_stride, 12);
					std::memcpy(half, first.buffData->rawVertexData + static_cast<std::size_t>(i) * stride + uv, 4);
					a_mesh.places[i] = frame(place);
					a_mesh.uvs[i] = { Wounds::FromHalf(half[0]), Wounds::FromHalf(half[1]) };
				}
			};
			if (dynamic) {
				auto&                      data = dynamic->GetDynamicTrishapeRuntimeData();
				const RE::BSSpinLockGuard guard(data.lock);
				if (!data.dynamicData || data.dataSize < a_from.vertexCount * 16) {
					return "its face is not there";
				}
				fill(static_cast<const std::uint8_t*>(data.dynamicData), 16);
			} else {
				fill(first.buffData->rawVertexData, stride);
			}
			for (std::uint32_t i = 0; i < a_from.numPartitions; ++i) {
				const auto& part = a_from.partitions[i];
				const auto  from = part.buffData ? part.buffData->rawIndexData : nullptr;
				if (!from && part.triangles) {
					return "its triangles are not kept";
				}
				if (from) {
					a_mesh.triangles.insert(a_mesh.triangles.end(), from, from + part.triangles * 3u);
				}
			}
			if (std::ranges::any_of(a_mesh.triangles, [&](auto a_number) { return a_number >= a_from.vertexCount; })) {
				return "its triangles don't fit its points";
			}
			if (std::ranges::any_of(a_mesh.places, [](const auto& p) { return !std::isfinite(p.x + p.y + p.z) || std::abs(p.x) + std::abs(p.y) + std::abs(p.z) > 5000.0f; }) ||
				std::ranges::any_of(a_mesh.uvs, [](const auto& p) { return !std::isfinite(p[0] + p[1]); })) {
				return "its points make no sense";
			}
			return nullptr;
		}

		RE::NiPointer<RE::NiTexture>                                 like;
		std::map<std::tuple<RE::NiSkinPartition*, int, int>, Piece> pieces;
		std::chrono::steady_clock::time_point                        swept;
		int                                                          drawn = 0;
		bool                                                         started = false;  // one a frame
		static inline std::mutex                                     graveLock;
		static inline auto& grave = *new std::vector<std::pair<Ours*, std::chrono::steady_clock::time_point>>;
	};
	auto& painter = *new Painter;

	// ---------- People: rotten flesh, then a dried out body, then bones ----------
	// The flesh is painted like the frost, but on skin only. Later the body wears a draugr's or a skeleton's body under its
	// clothes: an item that can't be seen or taken. Nobody is revived or removed, so whatever the body carries stays with it.
	class People
	{
	public:
		enum Shape : int
		{
			kOwn,
			kDraugr,
			kSkeleton
		};

		enum Kind : std::uint32_t
		{
			kMan,
			kKhajiit,
			kArgonian,
			kOrc,
			kElf,
			kKinds,
			kOther = kKinds
		};

		void Load()
		{
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_Pale.dds", true, pale, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_Rot.dds", true, rotten, false);
			// The game takes only the shape from those two. The colors are in a strip that goes with each
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_PaleColors.dds", true, paleColors, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_RotColors.dds", true, rottenColors, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_Bloat.dds", true, bloated, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_BloatColors.dds", true, bloatedColors, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_Dry.dds", true, leather, false);
			RE::BSShaderManager::GetTexture("textures\\effects\\LVX_DryColors.dds", true, leatherColors, false);
			painter.Load(rotten);
			const auto data = RE::TESDataHandler::GetSingleton();
			for (std::uint32_t i = 0; i < kKinds; ++i) {
				static constexpr RE::FormID ids[kKinds][2]{ { 0x800, 0x801 }, { 0x804, 0x806 }, { 0x805, 0x807 }, { 0x80E, 0x80F }, { 0x812, 0x813 } };  // dried, bones
				worn[i][0] = data->LookupForm<RE::TESObjectARMO>(ids[i][0], "Rigor Mortis.esp");
				worn[i][1] = data->LookupForm<RE::TESObjectARMO>(ids[i][1], "Rigor Mortis.esp");
			}
			dried = worn[kMan][0];
			bones = worn[kMan][1];
			if (Has(kKhajiit) || Has(kArgonian)) {
				MatchHeads();
			}
			khajiit = RE::TESForm::LookupByID<RE::TESRace>(0x13745);
			argonian = RE::TESForm::LookupByID<RE::TESRace>(0x13740);
			for (const auto race : data->GetFormArray<RE::TESRace>()) {
				const auto  id = race ? race->GetFormEditorID() : nullptr;
				std::string name(id ? id : "");
				std::ranges::transform(name, name.begin(), [](unsigned char a_char) { return static_cast<char>(std::tolower(a_char)); });
				if (race && (race->GetFormID() == 0x13747 || name.starts_with("orc") || name.contains("orcrace") || name.contains("orsimer"))) {  // not every sorcerer
					orcs.push_back(race);
				} else if (race && std::ranges::any_of(std::array{ "elfrace", "highelf", "woodelf", "darkelf", "snowelf", "altmer", "bosmer", "dunmer" }, [&](const char* a_part) { return name.contains(a_part); })) {
					elves.push_back(race);
				}
			}
			npc = RE::TESForm::LookupByID<RE::BGSKeyword>(0x13794);
			beast = RE::TESForm::LookupByID<RE::BGSKeyword>(0xD61D1);
			SKSE::log::info("People: textures {}, bodies {}, for Khajiit {}, for Argonians {}, for orcs {} ({} races), for elves {} ({} races)", pale && rotten && paleColors && rottenColors && leather && leatherColors && bloated && bloatedColors ? "ready" : "missing", dried && bones ? "ready" : "missing. Is Rigor Mortis.esp on?", Has(kKhajiit) ? "ready" : "missing", Has(kArgonian) ? "ready" : "missing", Has(kOrc) ? "ready" : "missing", orcs.size(), Has(kElf) ? "ready" : "missing", elves.size());
		}

		bool Is(RE::Actor* a_actor) const
		{
			const auto race = a_actor->GetRace();
			return settings.people && race && npc && !a_actor->IsChild() && a_actor->HasKeyword(npc) && race->data.flags.any(RE::RACE_DATA::Flag::kFaceGenHead);
		}

		// Reads a DDS picture of the game's, loose or from an archive. Its first bytes say how long it is
		static Tone::Bytes File(const char* a_path)
		{
			constexpr std::uint32_t      head = 148;
			Tone::Bytes                  out(head);
			RE::BSResourceNiBinaryStream stream(a_path);
			if (!stream.good() || !stream.read(reinterpret_cast<char*>(out.data()), head)) {
				return {};
			}
			const auto in = Tone::Read(out);
			const auto size = in.kind == Tone::Kind::kNone ? std::size_t{ 0 } : in.Offset(in.levels);
			if (size <= head || size > (std::size_t{ 512 } << 20)) {
				return {};
			}
			out.resize(size);
			return stream.read(reinterpret_cast<char*>(out.data() + head), static_cast<std::uint32_t>(size - head)) ? out : Tone::Bytes{};
		}

		// The dried heads and tails of beasts have a picture of their own, made to go with the game's draugr. When another mod gives
		// draugr other colours, which the bodies then have too, the heads get the same change
		void MatchHeads()
		{
			constexpr std::array part{ 0.15f, 0.4f, 0.4f, 0.65f };  // the chest
			constexpr Tone::Mean game{ 102.2f, 96.7f, 90.2f, 55.9f };  // of the game's own: colours, and shine from the second picture
			const auto           color = Tone::Average(File("textures\\actors\\draugr\\Draugr.dds"), part);
			const auto           shine = Tone::Average(File("textures\\actors\\draugr\\Draugr_n.dds"), part);
			Tone::Mean           by{ 1.0f, 1.0f, 1.0f, 1.0f };
			for (int i = 0; i < 4; ++i) {
				if (const auto& from = i < 3 ? color : shine) {
					by[i] = std::clamp((*from)[i] / game[i], 0.2f, 2.0f);
				}
			}
			const auto change = [](const char* a_path, RE::NiPointer<RE::NiTexture>& a_texture, const Tone::Mean& a_by) {
				if (std::ranges::all_of(a_by, [](float a_value) { return std::abs(a_value - 1.0f) < 0.04f; })) {
					return "as it is";
				}
				RE::BSShaderManager::GetTexture(a_path, true, a_texture, false);
				auto file = File(a_path);
				return Tone::Scale(file, a_by) && Painter::Repaint(a_texture, file) ? "changed" : "NOT changed";
			};
			const auto first = change("textures\\actors\\draugr\\LVX_DraugrBeast.dds", heads[0], { by[0], by[1], by[2], 1.0f });
			const auto second = change("textures\\actors\\draugr\\LVX_DraugrBeast_n.dds", heads[1], { 1.0f, 1.0f, 1.0f, by[3] });
			SKSE::log::info("Dried heads of beasts: next to the game's, draugr here are {:.2f} {:.2f} {:.2f}, shine {:.2f}{}. Colours {}, shine {}", by[0], by[1], by[2], by[3], color ? "" : " (picture not understood)", first, second);
		}

		// A draugr is a dried out Nord. Khajiit and Argonians have dried bodies and skeletons of their own, with a head and a tail, and orcs
		// and elves have some with a head like theirs
		Kind KindOf(RE::Actor* a_actor) const
		{
			const auto race = a_actor->GetRace();
			if (!race || !beast || (!race->HasKeyword(beast) && !a_actor->HasKeyword(beast))) {
				const auto in = [&](Kind a_kind, const auto& a_races) { return Has(a_kind) && std::ranges::find(a_races, race) != a_races.end(); };
				return in(kOrc, orcs) ? kOrc : in(kElf, elves) ? kElf : kMan;
			}
			const auto known = [&](const RE::TESRace* a_race) { return !a_race ? kOther : a_race == khajiit ? kKhajiit : a_race == argonian ? kArgonian : kOther; };
			auto       kind = known(race);
			if (kind == kOther) {
				kind = known(race->armorParentRace);  // vampires, and most races from mods
			}
			if (kind == kOther) {
				const char* id = race->GetFormEditorID();
				std::string name(id ? id : "");
				std::ranges::transform(name, name.begin(), [](unsigned char a_char) { return static_cast<char>(std::tolower(a_char)); });
				kind = name.contains("khajiit") ? kKhajiit : name.contains("argonian") ? kArgonian : kOther;
			}
			return kind != kOther && Has(kind) ? kind : kOther;
		}

		bool Has(Kind a_kind) const
		{
			return a_kind < kKinds && worn[a_kind][0] && worn[a_kind][1];
		}

		// A beast we have no body for keeps its own head, body and tail, and only its skin dries
		bool IsBeast(RE::Actor* a_actor) const
		{
			return KindOf(a_actor) == kOther;
		}

		bool IsOurs(const RE::TESBoundObject* a_object) const
		{
			return std::ranges::any_of(worn, [&](const auto& a_pair) { return a_object && (a_object == a_pair[0] || a_object == a_pair[1]); });
		}

		Shape ShapeAt(float a_clock, bool a_beast) const
		{
			return !dried || !bones ? kOwn : a_clock >= settings.skeleton ? kSkeleton : a_clock >= settings.draugr && !a_beast ? kDraugr : kOwn;
		}

		// Metal, glass, shell and the like. All heavy armor is, and some light armor by its material
		static bool IsHard(const RE::TESObjectARMO* a_armor)
		{
			if (a_armor->IsHeavyArmor()) {
				return true;
			}
			static constexpr std::string_view hard[]{ "Iron", "Steel", "Elven", "Glass", "Dwarven", "Orcish", "Ebony", "Daedric", "Dragonplate", "Dragonscale", "Scaled", "Chitin", "Bonemold", "Nordic",
				"Stalhrim", "Silver", "Mithril", "Falmer" };
			for (std::uint32_t i = 0; i < a_armor->numKeywords; ++i) {
				const auto             keyword = a_armor->keywords ? a_armor->keywords[i] : nullptr;
				const std::string_view name(keyword && keyword->formEditorID.c_str() ? keyword->formEditorID.c_str() : "");
				if (name.contains("Material") && std::ranges::any_of(hard, [&](const auto a_word) { return name.contains(a_word); })) {
					return true;
				}
			}
			return false;
		}

		static constexpr int kHardBody = 4;

		// Where the body wears hard armor
		static int HardArmor(RE::Actor* a_actor)
		{
			using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
			int hard = 0;
			if (a_actor) {
				for (const auto& [object, entry] : a_actor->GetInventory([](RE::TESBoundObject& a_object) { return a_object.Is(RE::FormType::Armor); })) {
					const auto armor = entry.second && entry.second->IsWorn() ? object->As<RE::TESObjectARMO>() : nullptr;
					if (armor && IsHard(armor)) {
						hard |= (armor->HasPartOf(Slot::kBody) ? kHardBody : 0) | (armor->HasPartOf(Slot::kHands) || armor->HasPartOf(Slot::kForearms) ? Flesh::kHardArms : 0) |
						        (armor->HasPartOf(Slot::kFeet) || armor->HasPartOf(Slot::kCalves) ? Flesh::kHardLegs : 0);
					}
				}
			}
			return hard;
		}

		// Also for a severed limb, which then names the body it came from
		// Keep: a part we have no other look for, like a cut off tail. It dries and stays that way
		void Set(RE::TESObjectREFR* a_ref, float a_clock, bool a_atOnce, bool a_beast, RE::FormID a_body = 0, bool a_keep = false)
		{
			const auto id = a_ref->GetFormID();
			const bool rots = a_clock >= settings.rotStart;
			const bool bloats = !rots && a_clock >= settings.bloatStart;
			// The body itself is hidden under our dried one or the skeleton, but what Flesh and Steel cut off it still lies there. It dries
			const bool rest = !a_body && !a_keep && ShapeAt(a_clock, a_beast) != kOwn && pieces.Of(id);
			const bool dry = (a_beast || a_keep || rest) && a_clock >= settings.draugr;
			const auto& texture = dry ? leather : rots ? rotten : bloats ? bloated : pale;
			float       amount = rots ? std::lerp(0.85f, 1.0f, std::clamp((a_clock - settings.rotStart) / (settings.rotFull - settings.rotStart), 0.0f, 1.0f)) :
			                     bloats ? std::lerp(0.35f, 1.0f, std::clamp((a_clock - settings.bloatStart) / (settings.bloatFull - settings.bloatStart), 0.0f, 1.0f)) :
			                              settings.pale * a_clock / settings.bloatStart;
			if (rest != (skins.contains(id) && skins[id].rest)) {
				Clear(id);
			}
			if ((!a_keep && !rest && ShapeAt(a_clock, a_beast) != kOwn) || !texture || amount < 0.01f) {
				Clear(id);
				return;
			}
			auto& skin = skins[id];
			skin.rest = rest;
			if (!skin.paint) {
				skin.paint = RE::BSTSmartPointer<RE::BSEffectShaderData>(new RE::BSEffectShaderData());
			}
			skin.ref = a_ref->CreateRefHandle();
			skin.body = a_body ? a_body : id;
			skin.dry = dry;
			skin.kind = dry ? Paint::kDry : rots ? Paint::kRot : bloats ? Paint::kBloat : Paint::kPale;
			auto& paint = *skin.paint;  // each mesh has its own, made after this one
			paint.baseTexture = texture;
			paint.paletteTexture = dry ? leatherColors : rots ? rottenColors : bloats ? bloatedColors : paleColors;
			paint.grayscaleToColor = true;
			paint.fillColor = { 1.0f, 1.0f, 1.0f, skin.now };
			paint.rimColor = { 0.0f, 0.0f, 0.0f, 0.0f };
			paint.baseRimAlpha = 0.0f;
			paint.edgeExponent = 30.0f;  // or the rim darkens all that is seen at an angle
			paint.uScale = paint.vScale = rots ? settings.rotTiles : 1.0f;
			const auto& shift = Flesh::kShifts[Flesh::PatternOf(skin.body)];
			paint.uOffset = rots ? shift[0] : 0.0f;
			paint.vOffset = rots ? shift[1] : 0.0f;
			paint.lighting = false;  // or it flashes, see the frost
			skin.amount = amount;
			if (a_atOnce) {
				skin.now = amount;
			}
			const float grown = std::clamp((a_clock - settings.rotStart) / (std::max)(0.1f, settings.rotFull - settings.rotStart), 0.0f, 1.0f);
			int         step = 0;
			if (rots) {
				step = Flesh::Code(dry ? Flesh::kSteps + 1 : 1 + static_cast<int>(grown * (Flesh::kSteps - 1) + 0.01f), skin.body, infested.contains(skin.body));
			} else if (bloats && settings.swell > 0.0f) {
				// It swells up, and goes down again before the flesh gives way
				const float up = (a_clock - settings.bloatStart) / (settings.bloatFull - settings.bloatStart);
				const float down = (settings.rotStart - a_clock) / (std::max)(0.1f, (settings.rotStart - settings.bloatFull) * 0.5f);
				const int   level = static_cast<int>(std::clamp((std::min)(up, down), 0.0f, 1.0f) * Flesh::kSwellSteps + 0.01f);
				// Hard armor keeps its shape, and holds in the body under it
				const int   hard = level ? HardArmor(RE::TESForm::LookupByID<RE::Actor>(skin.body)) : 0;
				step = level && !(hard & kHardBody) ? (hard << 4) + Flesh::kSwell + level - 1 : 0;
			}
			skin.step = step;
			if (!rest) {
				carver.Set(a_ref->Get3D(), step, &IsSkin, skin.shown != skin.kind || skin.worn != step);
			}
		}

		// Flies laid their eggs in it, or the cold killed what came of them
		void Infest(RE::FormID a_body, bool a_has)
		{
			if (a_has ? infested.insert(a_body).second : infested.erase(a_body) > 0) {
				SKSE::log::info("[{:08X}] {}", a_body, a_has ? "flies can reach it: maggots once it rots, if it has open wounds" : "no maggots here");
			}
		}

		void Clear(RE::FormID a_actor)
		{
			const auto it = skins.find(a_actor);
			if (it == skins.end()) {
				return;
			}
			if (const auto ref = it->second.ref.get()) {
				carver.Set(ref->Get3D(), 0, &IsSkin);
			}
			ForEachSkin(it->second, [&](RE::BSGeometry*, RE::BSShaderProperty* a_shader) {
				if (std::ranges::any_of(it->second.parts, [&](const Part& a_part) { return a_part.paint == a_shader->effectData; })) {
					a_shader->SetEffectShaderData(nullptr);
				}
			});
			skins.erase(it);
		}

		// After the frost, which fills every part that has nothing on it. On skin, the thicker of the two shows
		void Update(float a_delta)
		{
			carver.Update();
			carver.Crawl(a_delta);
			painter.Update();
			for (auto& [id, skin] : skins) {
				Step(id, skin, a_delta);
			}
		}

		// Right after the game has put new models in place, and before they are drawn: skin from under armor was clean for a frame
		// Paused: nothing else runs, but armor still comes off in the menu. So what is new also gets finished here
		void Cover(bool a_paused = false)
		{
			if (a_paused) {
				carver.Update();
				painter.Update();
			}
			for (auto& [id, skin] : skins) {
				const auto ref = skin.ref.get();
				if (ref && (ModelOf(*ref) != skin.model || (a_paused && skin.waits))) {
					Step(id, skin, a_paused ? 1.0f / 60.0f : 0.0f);
				}
			}
		}

		[[nodiscard]] bool Any() const { return !skins.empty(); }

		static void EndGlow(const RE::ObjectRefHandle& a_target)
		{
			if (const auto lists = RE::ProcessLists::GetSingleton()) {
				lists->ForEachShaderEffect([&](RE::ShaderReferenceEffect* a_effect) {
					if (a_effect && !a_effect->finished && a_effect->target == a_target) {
						a_effect->finished = true;
						SKSE::log::info("  ended effect {:08X}", a_effect->effectData ? a_effect->effectData->GetFormID() : 0);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
		}

		// The raw flesh and the bone the framework puts on a stump and on the end of a limb
		static bool IsGore(RE::BSGeometry* a_geometry)
		{
			const std::string_view name(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
			static const RE::BSFixedString section("G2CutSection");  // of Flesh and Steel
			if (name.contains(":Gore") || name.contains(":Bone") || name.contains("G2CutSection") || a_geometry->GetExtraData(section)) {
				return true;
			}
			const auto property = a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get();
			const auto shader = netimmerse_cast<RE::BSLightingShaderProperty*>(property);
			const auto material = shader ? static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
			const auto path = material && material->textureSet ? material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse) : nullptr;
			if (!path) {
				return false;
			}
			static constexpr std::string_view gore = "dismemberingframework\\blood";
			const std::string_view            text(path);
			return std::ranges::search(text, gore, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; }).begin() != text.end();
		}

		static bool IsSkin(RE::BSGeometry* a_geometry)
		{
			const auto property = a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get();
			const auto shader = netimmerse_cast<RE::BSLightingShaderProperty*>(property);
			const auto feature = shader && shader->material ? shader->material->GetFeature() : RE::BSShaderMaterial::Feature::kNone;
			return feature == RE::BSShaderMaterial::Feature::kFaceGen || feature == RE::BSShaderMaterial::Feature::kFaceGenRGBTint;
		}

		// Our skeleton is made for the limbs of the game's own people. Skeleton mods give each race its own, and longer ones left
		// gaps at the knees. This stretches each of its limb bones to the next joint of the body that wears it. Main thread only
		static void FitLimbs(RE::Actor* a_actor)
		{
			// The game keeps one spelling of each name, from whichever file came first: "LeftArm" may well be "leftarm" here
			const auto starts = [](std::string_view a_name, std::string_view a_with) {
				return a_name.size() >= a_with.size() && std::ranges::equal(a_name.substr(0, a_with.size()), a_with, [](unsigned char a_left, unsigned char a_right) { return std::tolower(a_left) == std::tolower(a_right); });
			};
			const auto same = [&](std::string_view a_name, std::string_view a_other) { return a_name.size() == a_other.size() && starts(a_name, a_other); };
			struct Limb
			{
				std::string_view bone;
				const char*      next[2];  // left, right
				float            length;   // what the skeleton is made for
			};
			static constexpr Limb limbs[]{
				{ "Thigh [", { "NPC L Calf [LClf]", "NPC R Calf [RClf]" }, 35.60f },
				{ "Calf [", { "NPC L Foot [Lft ]", "NPC R Foot [Rft ]" }, 27.95f },
				{ "UpperArm [", { "NPC L Forearm [LLar]", "NPC R Forearm [RLar]" }, 22.83f },
				{ "Forearm [", { "NPC L Hand [LHnd]", "NPC R Hand [RHnd]" }, 16.05f }
			};
			// Ours hold a reference to both, so the game never deletes a copy: we do, once nobody else has it
			struct Copy
			{
				RE::NiPointer<RE::NiSkinData> from;
				RE::NiPointer<RE::NiSkinData> to;
			};
			static std::vector<Copy> copies;

			const auto model = a_actor->Get3D(false);
			if (!model) {
				return;
			}
			RE::BSVisit::TraverseScenegraphGeometries(model, [&](RE::BSGeometry* a_geometry) {
				const std::string_view shape(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
				if (!same(shape, "LeftLeg") && !same(shape, "RightLeg") && !same(shape, "LeftArm") && !same(shape, "RightArm")) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				const auto from = skin ? skin->skinData.get() : nullptr;
				if (!from || !from->boneData || !from->bones || !skin->bones || std::ranges::any_of(copies, [&](const Copy& a_copy) { return a_copy.to.get() == from; })) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				std::vector<std::pair<std::uint32_t, RE::NiPoint3>> fits;  // the bone, and where its far end goes for each unit of length
				for (std::uint32_t i = 0; i < from->bones; ++i) {
					const auto             bone = skin->bones[i];
					const std::string_view name(bone && bone->name.c_str() ? bone->name.c_str() : "");
					if (!starts(name, "NPC L ") && !starts(name, "NPC R ")) {
						continue;
					}
					const auto limb = std::ranges::find_if(limbs, [&](const Limb& a_limb) { return starts(name.substr(6), a_limb.bone); });
					if (limb == std::end(limbs)) {
						continue;
					}
					// The next joint as this bone sees it. There may be other nodes between the two
					RE::NiAVObject* node = bone->GetObjectByName(limb->next[name[4] == 'R' || name[4] == 'r' ? 1 : 0]);
					RE::NiPoint3    at;
					int             steps = 0;
					for (; node && node != bone && steps < 16; node = node->parent, ++steps) {
						at = node->local.rotate * at * node->local.scale + node->local.translate;
					}
					if (node != bone || !steps) {
						continue;  // cut off
					}
					const RE::NiPoint3 to = at / limb->length;
					// This also turns down what isn't a number
					if (!(to.z > 0.5f && to.z < 2.0f && std::abs(to.x) < 0.5f && std::abs(to.y) < 0.5f)) {
						continue;
					}
					if (std::abs(to.x) > 0.01f || std::abs(to.y) > 0.01f || std::abs(to.z - 1.0f) > 0.01f) {
						fits.emplace_back(i, to);
					}
				}
				if (fits.empty()) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				std::erase_if(copies, [](Copy& a_copy) {
					if (a_copy.to->GetRefCount() > 1) {
						return false;
					}
					const auto old = a_copy.to.get();
					old->skinPartition.reset();
					RE::free(old->boneData);
					old->IncRefCount();
					a_copy.to.reset();  // one is left, so the game's own delete isn't called
					RE::free(old);
					return true;
				});
				const auto size = sizeof(RE::NiSkinData::BoneData) * from->bones;
				const auto to = static_cast<RE::NiSkinData*>(RE::malloc(sizeof(RE::NiSkinData)));
				const auto bones = static_cast<RE::NiSkinData::BoneData*>(RE::malloc(size));
				if (!to || !bones) {
					RE::free(to);
					RE::free(bones);
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				std::memset(static_cast<void*>(to), 0, sizeof(RE::NiSkinData));
				std::memcpy(static_cast<void*>(to), static_cast<const void*>(from), sizeof(void*));  // what kind of object it is
				std::memcpy(static_cast<void*>(bones), from->boneData, size);
				to->skinPartition = from->skinPartition;
				to->rootParentToSkin = from->rootParentToSkin;
				to->boneData = bones;
				to->bones = from->bones;
				for (std::uint32_t i = 0; i < from->bones; ++i) {
					bones[i].boneVertData = nullptr;  // the original's, and only used while loading
					bones[i].verts = 0;
				}
				std::string told;
				for (const auto& [i, by] : fits) {
					auto& turn = bones[i].skinToBone.rotate.entry;
					auto& move = bones[i].skinToBone.translate;
					for (int k = 0; k < 3; ++k) {
						const float along = turn[2][k];
						turn[0][k] += by.x * along;
						turn[1][k] += by.y * along;
						turn[2][k] = by.z * along;
					}
					move = { move.x + by.x * move.z, move.y + by.y * move.z, by.z * move.z };
					bones[i].bound.radius *= (std::max)(1.0f, by.z) + std::abs(by.x) + std::abs(by.y);
					told += fmt::format(" {:.2f}", by.z);
				}
				copies.push_back({ RE::NiPointer(from), RE::NiPointer(to) });
				skin->skinData = copies.back().to;
				SKSE::log::info("[{:08X}] {}: {} fitted to the joints,{}. {} copies, the oldest held by {}", a_actor->GetFormID(), a_actor->GetName(), shape, told, copies.size(), copies.front().to->GetRefCount());
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		// What a mesh is to the bones under it
		static Flesh::Layer LayerOf(RE::BSGeometry* a_geometry, const std::vector<RE::NiAVObject*>& a_ours)
		{
			using Layer = Flesh::Layer;
			using Feature = RE::BSShaderMaterial::Feature;
			const auto& data = a_geometry->GetGeometryRuntimeData();
			const auto  skin = data.skinInstance.get();
			if (!skin) {
				return Layer::kNone;
			}
			// Ours are in slot 60, those of beasts in 61, which clothes don't use
			bool ours = false;
			int  steps = 0;
			for (RE::NiAVObject* up = a_geometry; up && !ours && steps < 16; up = up->parent, ++steps) {
				ours = std::ranges::find(a_ours, up) != a_ours.end();
			}
			if (const auto parts = netimmerse_cast<RE::BSDismemberSkinInstance*>(skin); ours || parts && parts->GetRuntimeData().partitions && parts->GetRuntimeData().numPartitions > 0 && parts->GetRuntimeData().partitions[0].slot >= 60 && parts->GetRuntimeData().partitions[0].slot <= 61) {
				std::string name(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
				std::ranges::transform(name, name.begin(), [](unsigned char a_char) { return static_cast<char>(std::tolower(a_char)); });
				// The game or another mod can give the dried body another name, such as " (FE039802)[1]/ (FE039800) [100%]". So all that is no
				// head, tail or the like counts
				static constexpr std::array<std::string_view, 9> others{ "skull", "jaw", "head", "teeth", "eye", "tail", "mouth", "wound", "maggots" };
				return std::ranges::any_of(others, [&](std::string_view a_other) { return name.contains(a_other); }) ? Layer::kNone : Layer::kBones;
			}
			const auto shader = netimmerse_cast<RE::BSLightingShaderProperty*>(data.properties[RE::BSGeometry::States::kEffect].get());
			if (!shader || !shader->material || IsDirt(a_geometry) || IsGore(a_geometry)) {
				return Layer::kNone;
			}
			const auto feature = shader->material->GetFeature();
			if (feature == Feature::kFaceGen || feature == Feature::kFaceGenRGBTint) {
				return Layer::kSkin;  // hidden, but it tells where the clothes are open
			}
			return feature == Feature::kHairTint || feature == Feature::kEye || a_geometry->GetAppCulled() ? Layer::kNone : Layer::kCloth;
		}

		// The bones under what it wears are left out, and come back when that is taken off
		void Tuck(RE::Actor* a_actor)
		{
			const auto model = settings.tuck ? a_actor->Get3D(false) : nullptr;
			if (!model) {
				return;
			}
			auto&      last = tucked[a_actor->GetFormID()];
			const auto now = ModelOf(*a_actor);
			// Now and then also without a change, as other mods can change clothes in place
			if (last.first == now && ++last.second < 20) {
				return;
			}
			std::vector<RE::NiAVObject*> ours;
			if (const auto& biped = a_actor->GetBiped2()) {
				for (const auto& object : biped->objects) {
					if (object.partClone && object.item && std::ranges::any_of(worn, [&](const auto& a_pair) { return std::ranges::any_of(a_pair, [&](const auto a_body) { return a_body && a_body == object.item; }); })) {
						ours.push_back(object.partClone.get());
					}
				}
			}
			last = { carver.Tuck(model, a_actor->GetFormID(), [&](RE::BSGeometry* a_geometry) { return LayerOf(a_geometry, ours); }) ? now : 0, 0 };
		}

		// Clothes bring the skin that shows between them, and the head is the person's own. Both have to be hidden, or shown
		// again if the body lives. Hair and beard stay, on the skeleton only if the settings say so
		static void HideFlesh(RE::Actor* a_actor, bool a_hide, bool a_hair)
		{
			using Feature = RE::BSShaderMaterial::Feature;
			const auto each = [&](RE::NiAVObject* a_model, bool a_head) {
				RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
					const auto property = a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get();
					const auto shader = netimmerse_cast<RE::BSLightingShaderProperty*>(property);
					const auto feature = shader && shader->material ? shader->material->GetFeature() : Feature::kNone;
					bool       flesh = feature == Feature::kFaceGen || feature == Feature::kFaceGenRGBTint;
					if (!a_head && !flesh) {
						flesh = IsGore(a_geometry) || (feature == Feature::kHairTint && (!a_hide || !a_hair));  // some hair hangs outside the head: wigs, and hair that moves
					}
					if (a_head && !flesh) {
						const std::string_view name(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
						flesh = feature != Feature::kHairTint || !a_hide || !a_hair || name.contains("Brow") || name.contains("brow");
					}
					if (flesh && a_geometry->GetAppCulled() != a_hide) {
						a_geometry->SetAppCulled(a_hide);
					}
					return RE::BSVisit::BSVisitControl::kContinue;
				});
			};
			if (const auto model = a_actor->Get3D(false)) {
				each(model, false);
			}
			if (const auto face = a_actor->GetFaceNodeSkinned()) {
				each(face, true);
			}
		}

		// The new body comes a few frames after it is put on. For how many more frames we look out for it
		static inline std::atomic<int> dressed = 0;

		// Changing clothes rebuilds the model, so not in the middle of our own update
		void Dress(RE::Actor* a_actor, Shape a_shape) const
		{
			SKSE::GetTaskInterface()->AddTask([this, handle = a_actor->CreateRefHandle(), a_shape] {
				const auto ref = handle.get();
				const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
				const auto manager = RE::ActorEquipManager::GetSingleton();
				if (!actor || !manager || !dried || !bones) {
					return;
				}
				const auto counts = actor->GetInventoryCounts([&](RE::TESBoundObject& a_object) { return IsOurs(&a_object); });
				const auto kind = KindOf(actor);
				const auto wanted = a_shape == kOwn ? nullptr : worn[kind == kOther ? kMan : kind][a_shape == kSkeleton ? 1 : 0];
				std::vector<RE::TESObjectARMO*> all;  // what goes comes first: only one of them can be worn
				for (const auto& pair : worn) {
					for (const auto body : pair) {
						if (body && body != wanted) {
							all.push_back(body);
						}
					}
				}
				if (wanted) {
					all.push_back(wanted);
				}
				for (const auto body : all) {
					const auto it = counts.find(body);
					const auto count = it != counts.end() ? it->second : 0;
					if (body != wanted) {
						if (count > 0) {
							manager->UnequipObject(actor, body, nullptr, 1, nullptr, false, true, false, true);
							actor->RemoveItem(body, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
							if (!wanted) {
								HideFlesh(actor, false, true);
							}
						}
						continue;
					}
					const auto race = actor->GetRace();
					for (const auto part : body->armorAddons) {
						if (part && race && !part->IsValidRace(race)) {
							part->additionalRaces.push_back(race);  // a race from a mod
						}
					}
					if (count <= 0) {
						actor->AddObjectToContainer(body, nullptr, 1, nullptr);
					}
					if (!actor->GetWornArmor(body->GetFormID())) {
						manager->EquipObject(actor, body, nullptr, 1, nullptr, false, true, false, true);
						dressed = 120;
						SKSE::log::info("[{:08X}] {} now has the body of a {}{}: {}", actor->GetFormID(), actor->GetName(), kind == kKhajiit ? "Khajiit " : kind == kArgonian ? "Argonian " : kind == kOrc ? "orc " : kind == kElf ? "elf " : "", a_shape == kDraugr ? "draugr" : "skeleton",
							actor->GetWornArmor(body->GetFormID()) ? "worn" : "NOT worn");
					}
				}
			});
		}

		// How far the fluids have spread, 0 to 1
		static float StainAt(float a_clock)
		{
			if (!settings.fluids || a_clock < settings.fluidStart) {
				return 0.0f;
			}
			return std::clamp((a_clock - settings.fluidStart) / (std::max)(0.1f, settings.rotFull - settings.fluidStart), 0.01f, 1.0f);
		}

		void Forget()
		{
			tucked.clear();
			skins.clear();
		}

	private:
		struct Part
		{
			RE::NiSkinPartition*                        mesh = nullptr;
			RE::BSTSmartPointer<RE::BSEffectShaderData> paint;
			int                                         kind = -1;  // what it shows, in its own picture
			int                                         plain = -1;  // what it shows until its first picture is done
			bool                                        changed = false;
			bool                                        seen = false;
		};

		struct Skin
		{
			RE::BSTSmartPointer<RE::BSEffectShaderData> paint;
			std::vector<Part>                           parts;
			Dimmer                                      dimmer;
			Paint::Kind                                 kind = Paint::kPale;
			int                                         shown = -1;      // the kind that all parts have pictures for
			float                                       waited = 0.0f;   // seconds, for the pictures of the next kind
			int                                         step = 0;        // the wounds that go with it
			int                                         worn = -1;       // those it has
			bool                                        waits = false;   // until the paint and the wounds are all there
			std::size_t                                 model = 0;       // what it wears, to see when that changes
			RE::ObjectRefHandle                         ref;
			RE::FormID                                  body = 0;  // whose frost it shares
			bool                                        dry = false;
			bool                                        rest = false;  // only its loose pieces
			bool                                        raised = false;  // by a spell, whose glow has to leave the skin to us
			int                                         taken = 0;       // frames in which that glow was on the skin
			float                                       amount = 0.0f;
			float                                       now = 0.0f;
		};

		void Step(RE::FormID id, Skin& skin, float a_delta)
		{
			// Every frame, or the glow shows for a moment
			const auto ref = skin.ref.get();
			const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
			const bool raised = actor && settings.raisedRot && (actor->AsActorState()->GetLifeState() == RE::ACTOR_LIFE_STATE::kReanimate || actor->IsCommandedActor());
			if (raised != skin.raised) {
				skin.raised = raised;
				skin.taken = 0;
				SKSE::log::info("[{:08X}] skin of {}, life state {}, dead {}", id, raised ? "a raised body" : "a body that is no longer raised", actor ? static_cast<int>(actor->AsActorState()->GetLifeState()) : -1, actor && IsDead(*actor));
			}
			// The wounds and the paint of all parts change in the same frame, or wounds open in skin that is still clean
			if (const auto model = ref ? ModelOf(*ref) : 0; model != skin.model) {
				skin.model = model;
				skin.worn = -1;  // other armor, or none: what is new needs paint and wounds too
			}
			skin.waits = false;
			if (skin.shown != skin.kind || skin.worn != skin.step) {
				const bool painted = Painted(skin);
				const bool carved = skin.rest || (ref && carver.Set(ref->Get3D(), skin.step, &IsSkin, true));
				skin.waited += a_delta;
				skin.waits = !(painted && carved) && skin.waited < 10.0f;  // never stuck
				if (!skin.waits) {
					SKSE::log::info("[{:08X}] skin and wounds change together: kind {} to {}, step {} to {}, after {:.2f} seconds", id, skin.shown, static_cast<int>(skin.kind), skin.worn, skin.step, skin.waited);
					if (skin.shown >= 0 && skin.shown != skin.kind) {
						skin.now = skin.amount;  // thin paint of the next kind would let the clean skin through
					}
					skin.shown = skin.kind;
					skin.worn = skin.step;
					skin.waited = 0.0f;
					if (!skin.rest && ref) {
						carver.Set(ref->Get3D(), skin.step, &IsSkin);
					}
				}
			}
			const float step = a_delta * 0.3f;
			skin.now += std::clamp(skin.amount - skin.now, -step, step);
			if (std::abs(skin.paint->fillColor.alpha - skin.now) > 0.004f || (skin.now == skin.amount && skin.paint->fillColor.alpha != skin.now)) {
				skin.paint->fillColor.alpha = skin.now;
				for (auto& part : skin.parts) {
					if (!Waits(skin, part)) {
						part.paint->fillColor.alpha = skin.now;
						part.changed = true;
					}
				}
			}
			if (skin.dimmer.Follow(skin.body, ref.get(), a_delta)) {
				skin.paint->baseFillScale = skin.dimmer.set = skin.dimmer.now;
				for (auto& part : skin.parts) {
					part.paint->baseFillScale = skin.dimmer.now;
					part.changed = true;
				}
			}
			for (auto& part : skin.parts) {
				part.seen = false;
			}
			const auto ice = frost.PaintOf(skin.body);
			const bool frosted = ice.first && ice.second >= skin.now;
			int        taken = 0;
			ForEachSkin(skin, [&](RE::BSGeometry* a_geometry, RE::BSShaderProperty* a_shader) {
				const auto& has = a_shader->effectData;
				const auto  part = PartOf(skin, a_geometry);
				const auto& wanted = frosted ? ice.first : part ? part->paint : has;
				if (part && (!has || has == part->paint || has == ice.first) && (has != wanted || (part->changed && has == part->paint))) {
					a_shader->SetEffectShaderData(wanted);
				} else if (part && skin.raised && has != wanted) {
					a_shader->SetEffectShaderData(wanted);  // the glow stays on what it wears
					++taken;
				}
			});
			if (taken) {
				++skin.taken;
				if (skin.taken == 1 || skin.taken == 60) {
					SKSE::log::info("[{:08X}] took {} parts of skin back from a spell, {} times", id, taken, skin.taken);
				}
				if (skin.taken == 60) {
					EndGlow(skin.ref);  // it keeps coming back, so it has to go altogether
				}
			}
			for (auto& part : skin.parts) {
				part.changed = false;
			}
			std::erase_if(skin.parts, [](const Part& a_part) { return !a_part.seen; });
		}

		// It keeps its old look until all parts are ready for the next
		static bool Waits(const Skin& a_skin, const Part& a_part)
		{
			return a_part.kind >= 0 && a_part.kind != a_skin.kind && a_skin.shown != a_skin.kind;
		}

		// Changes when the game puts on or takes off a model
		static std::size_t ModelOf(const RE::TESObjectREFR& a_ref)
		{
			std::size_t sum = reinterpret_cast<std::size_t>(a_ref.Get3D());
			if (const auto& biped = a_ref.GetBiped2()) {
				for (const auto& object : biped->objects) {
					sum = sum * 1000003 + reinterpret_cast<std::size_t>(object.partClone.get());
				}
			}
			return sum;
		}

		// Whether all parts have their pictures. It also orders those that are missing
		static bool Painted(const Skin& a_skin)
		{
			const auto ref = a_skin.ref.get();
			if (!ref || !ref->Get3D()) {
				return false;
			}
			bool all = true;
			ForEachSkin(a_skin, [&](RE::BSGeometry* a_geometry, RE::BSShaderProperty*) {
				RE::NiPointer<RE::NiTexture> texture;
				if (IsSkin(a_geometry) && painter.Get(a_geometry, a_skin.kind, Flesh::PatternOf(a_skin.body), texture) == Painter::State::kWait) {
					all = false;
				}
			});
			return all;
		}

		static void Fill(const Skin& a_skin, Part& a_part, const RE::NiPointer<RE::NiTexture>& a_own)
		{
			const auto& from = *a_skin.paint;
			auto&       to = *a_part.paint;
			const bool  own = a_own != nullptr;
			to.baseTexture = own ? a_own : from.baseTexture;
			to.paletteTexture = from.paletteTexture;
			to.grayscaleToColor = from.grayscaleToColor;
			to.fillColor = from.fillColor;
			to.baseFillScale = from.baseFillScale;
			to.rimColor = from.rimColor;
			to.baseRimAlpha = from.baseRimAlpha;
			to.edgeExponent = from.edgeExponent;
			to.uScale = own ? 1.0f : from.uScale;
			to.vScale = own ? 1.0f : from.vScale;
			to.uOffset = own ? 0.0f : from.uOffset;
			to.vOffset = own ? 0.0f : from.vOffset;
			to.lighting = from.lighting;
			a_part.changed = true;
		}

		// Until its first picture is drawn, a part wears the plain texture of its stage. It used to be bare skin for that long, as when
		// the armor came off a rotten body
		static Part* PartOf(Skin& a_skin, RE::BSGeometry* a_geometry)
		{
			const auto mesh = Flesh::WholeOf(a_geometry);
			auto       it = std::ranges::find(a_skin.parts, mesh, &Part::mesh);
			if (it == a_skin.parts.end()) {
				a_skin.parts.push_back({ mesh, RE::BSTSmartPointer<RE::BSEffectShaderData>(new RE::BSEffectShaderData()) });
				it = a_skin.parts.end() - 1;
			}
			it->seen = true;
			if (it->kind != a_skin.kind && !Waits(a_skin, *it)) {
				RE::NiPointer<RE::NiTexture> texture;
				const auto                   state = IsSkin(a_geometry) ? painter.Get(a_geometry, a_skin.kind, Flesh::PatternOf(a_skin.body), texture) : Painter::State::kNever;
				if (state != Painter::State::kWait && !(a_skin.waits && it->kind < 0)) {
					Fill(a_skin, *it, texture);
					it->kind = a_skin.kind;
				} else if (it->kind < 0 && it->plain != a_skin.kind) {
					Fill(a_skin, *it, nullptr);
					it->plain = a_skin.kind;
				}
			}
			return &*it;
		}

		static void ForEachSkin(const Skin& a_skin, const std::function<void(RE::BSGeometry*, RE::BSShaderProperty*)>& a_function)
		{
			const auto ref = a_skin.ref.get();
			if (const auto model = ref ? ref->Get3D() : nullptr; model && !a_skin.rest) {
				ForEachSkin(a_skin, model, a_function);
			}
			const auto loose = ref && ref->GetFormID() == a_skin.body ? pieces.Of(a_skin.body) : nullptr;
			if (loose) {
				for (const auto& piece : *loose) {
					ForEachSkin(a_skin, piece.model.get(), a_function);
				}
			}
		}

		static void ForEachSkin(const Skin& a_skin, RE::NiAVObject* a_model, const std::function<void(RE::BSGeometry*, RE::BSShaderProperty*)>& a_function)
		{
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto property = a_geometry->GetGeometryRuntimeData().properties[RE::BSGeometry::States::kEffect].get();
				const auto shader = netimmerse_cast<RE::BSLightingShaderProperty*>(property);
				if (shader && shader->material && shader->AcceptsEffectData() && !IsDirt(a_geometry)) {
					const auto feature = shader->material->GetFeature();
					// On dried skin the raw flesh of a stump has dried too
					if (feature == RE::BSShaderMaterial::Feature::kFaceGen || feature == RE::BSShaderMaterial::Feature::kFaceGenRGBTint || (a_skin.dry && IsGore(a_geometry))) {
						a_function(a_geometry, shader);
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		RE::NiPointer<RE::NiTexture>         pale;
		RE::NiPointer<RE::NiTexture>         rotten;
		RE::NiPointer<RE::NiTexture>         paleColors;
		RE::NiPointer<RE::NiTexture>         rottenColors;
		RE::NiPointer<RE::NiTexture>         leather;
		RE::NiPointer<RE::NiTexture>         bloated;
		RE::NiPointer<RE::NiTexture>         bloatedColors;
		RE::NiPointer<RE::NiTexture>         leatherColors;
		RE::TESObjectARMO*                   dried = nullptr;
		RE::TESObjectARMO*                   bones = nullptr;
		RE::TESObjectARMO*                   worn[kKinds][2]{};  // by kind: dried, bones
		std::unordered_map<RE::FormID, std::pair<std::size_t, int>> tucked;  // what each skeleton wore when its bones were last looked at
		RE::NiPointer<RE::NiTexture>         heads[2];           // kept, or the game would load them anew without our change
		RE::TESRace*                         khajiit = nullptr;
		RE::TESRace*                         argonian = nullptr;
		std::vector<RE::TESRace*>            orcs;
		std::vector<RE::TESRace*>            elves;
		RE::BGSKeyword*                      npc = nullptr;
		RE::BGSKeyword*                      beast = nullptr;
		std::unordered_map<RE::FormID, Skin> skins;
		std::unordered_set<RE::FormID>       infested;  // bodies with maggots
	} people;

	// ---------- Severed limbs ----------
	// The Dismembering Framework drops a limb as an item of its own, whose script keeps whose it was. The limb then follows that body:
	// the same frost, the same rot, and later a dried out or bare limb. For that our dried body or skeleton goes into the limb,
	// with everything but the limb shrunk into the joint.
	class Limbs
	{
	public:
		static bool Is(RE::TESObjectREFR* a_ref)
		{
			const auto base = a_ref->GetBaseObject();
			const auto item = base ? base->As<RE::TESObjectMISC>() : nullptr;
			return item && Keyword() && item->HasKeyword(Keyword());
		}

		void Look(const std::vector<RE::NiPointer<RE::TESObjectREFR>>& a_found)
		{
			std::erase_if(all, [](const auto& a_entry) {
				const auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_entry.first);
				if (ref && !ref->IsDeleted()) {
					return false;
				}
				people.Clear(a_entry.first);
				return true;
			});
			for (const auto& ref : a_found) {
				auto& limb = all[ref->GetFormID()];
				if (limb.answered || limb.tries >= 10 || !ref->Is3DLoaded()) {
					continue;
				}
				++limb.tries;
				if (const auto owner = OwnerOf(ref.get())) {
					limb.owner = owner;
					limb.answered = true;
				}
				if (limb.answered || limb.tries == 10) {
					SKSE::log::info("[{:08X}] severed limb of [{:08X}]{}", ref->GetFormID(), limb.owner, limb.answered ? "" : limb.owner ? ", as saved" : ": its script doesn't tell whose");
				}
			}
		}

		// Every second
		void Tick()
		{
			for (auto& [id, limb] : all) {
				const auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
				const auto model = ref && ref->Is3DLoaded() ? ref->Get3D() : nullptr;
				const auto body = bodies.find(limb.owner);
				if (!model || body == bodies.end()) {
					limb.clock = -1.0f;
					limb.model = nullptr;
					continue;
				}
				frost.Add(limb.owner, ref);
				if (!body->second.person) {
					continue;
				}
				const float clock = body->second.clock;
				const bool  beast = body->second.beast;
				const bool  other = PartOf(model).empty();  // a tail, for one: there are no bones for it
				const auto  shape = other ? People::kOwn : people.ShapeAt(clock, beast);
				people.Set(ref, clock, limb.clock < 0.0f || std::abs(clock - limb.clock) > 0.25f, beast, limb.owner, other);
				limb.clock = clock;
				if ((shape != limb.shape || model != limb.model) && !limb.waiting) {
					if (shape == People::kOwn && limb.shape == People::kOwn) {
						limb.model = model;
						continue;
					}
					limb.waiting = true;
					SKSE::GetTaskInterface()->AddTask([this, id, shape] {
						const std::scoped_lock guard{ lock };
						if (const auto it = all.find(id); it != all.end()) {
							it->second.waiting = false;
							Change(id, it->second, shape);
						}
					});
				}
			}
		}

		void Save(SKSE::SerializationInterface* a_save) const
		{
			a_save->WriteRecordData(static_cast<std::uint32_t>(std::ranges::count_if(all, Known)));
			for (const auto& entry : all) {
				if (Known(entry)) {
					a_save->WriteRecordData(entry.first);
					a_save->WriteRecordData(entry.second.owner);
				}
			}
		}

		void Read(SKSE::SerializationInterface* a_save)
		{
			std::uint32_t count = 0;
			a_save->ReadRecordData(count);
			for (std::uint32_t i = 0; i < count; ++i) {
				RE::FormID id = 0;
				RE::FormID owner = 0;
				if (!a_save->ReadRecordData(id) || !a_save->ReadRecordData(owner)) {
					return;
				}
				if (a_save->ResolveFormID(id, id) && a_save->ResolveFormID(owner, owner)) {
					all[id].owner = owner;
				}
			}
		}

		void Forget()
		{
			all.clear();
		}

	private:
		struct Limb
		{
			RE::FormID                    owner = 0;
			int                           tries = 0;
			bool                          answered = false;
			bool                          waiting = false;
			float                         clock = -1.0f;
			int                           shape = People::kOwn;
			const RE::NiAVObject*         model = nullptr;  // the one that has been changed. Only compared, never used
			RE::NiPointer<RE::NiAVObject> piece;
		};

		static bool Known(const std::pair<const RE::FormID, Limb>& a_entry)
		{
			return a_entry.second.owner && bodies.contains(a_entry.second.owner);
		}

		static RE::BGSKeyword* Keyword()
		{
			static const auto keyword = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(0x802, "Dismembering Framework.esm");
			return keyword;
		}

		// The framework itself forgets it after a moment, but the limb's script remembers, also in the save
		static RE::FormID OwnerOf(RE::TESObjectREFR* a_limb)
		{
			const auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			const auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
			if (!policy) {
				return 0;
			}
			const auto handle = policy->GetHandleForObject(RE::FormType::Reference, a_limb);
			for (const auto script : { "DFDefaultLimbRefScript", "DFExternalLimbRefScript", "DFLimbRefBaseScript" }) {
				RE::BSTSmartPointer<RE::BSScript::Object> object;
				if (!vm->FindBoundObject(handle, script, object) || !object) {
					continue;
				}
				const auto value = std::as_const(*object).GetVariable("ReferenceActor");
				const auto actor = value && value->IsObject() ? value->Unpack<RE::Actor*>() : nullptr;
				if (actor) {
					return actor->GetFormID();
				}
			}
			return 0;
		}

		// "LForearm", "RForearm", "LCalf", "RCalf", from the names of its shapes. Empty for a tail
		static std::string_view PartOf(RE::NiAVObject* a_model)
		{
			std::string_view part;
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const std::string_view name(a_geometry->name.c_str() ? a_geometry->name.c_str() : "");
				for (const std::string_view each : { "LForearm", "RForearm", "LCalf", "RCalf" }) {
					if (name.contains(each)) {
						part = each;
						return RE::BSVisit::BSVisitControl::kStop;
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			return part;
		}

		void Change(RE::FormID a_id, Limb& a_limb, int a_shape)
		{
			const auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id);
			const auto model = ref && ref->Is3DLoaded() ? ref->Get3D() : nullptr;
			if (!model) {
				return;
			}
			a_limb.model = model;
			a_limb.shape = a_shape;
			if (a_limb.piece && a_limb.piece->parent) {
				a_limb.piece->parent->DetachChild(a_limb.piece.get());
			}
			a_limb.piece = nullptr;
			const auto part = PartOf(model);
			const bool done = a_shape == People::kOwn || Fill(a_id, a_limb, model, part);
			int        hidden = 0;
			RE::BSVisit::TraverseScenegraphGeometries(model, [&](RE::BSGeometry* a_geometry) {
				if ((!a_limb.piece || a_geometry->parent != a_limb.piece->AsNode()) && (People::IsSkin(a_geometry) || People::IsGore(a_geometry))) {
					a_geometry->SetAppCulled(done && a_shape != People::kOwn);
					++hidden;
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			SKSE::log::info("[{:08X}] limb {}: now {}{}, {} parts of flesh", a_id, part, a_shape == People::kDraugr ? "dried out" : a_shape == People::kSkeleton ? "bones" : "flesh", done ? "" : " FAILED", hidden);
		}

		bool Fill(RE::FormID a_id, Limb& a_limb, RE::NiAVObject* a_model, std::string_view a_part)
		{
			// Every part of a limb hangs on one bone of its own, and was made in the pose our bodies rest in
			RE::NiNode*     bone = nullptr;
			RE::NiTransform place;
			RE::BSVisit::TraverseScenegraphGeometries(a_model, [&](RE::BSGeometry* a_geometry) {
				const auto skin = a_geometry->GetGeometryRuntimeData().skinInstance.get();
				if (!People::IsSkin(a_geometry) || !skin || !skin->skinData || !skin->skinData->bones || !skin->skinData->boneData || !skin->bones || !skin->bones[0]) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				bone = skin->bones[0]->AsNode();
				place = skin->skinData->boneData[0].skinToBone;
				return bone ? RE::BSVisit::BSVisitControl::kStop : RE::BSVisit::BSVisitControl::kContinue;
			});
			if (!bone) {
				SKSE::log::info("[{:08X}] limb: no bone to hang the new one on", a_id);
				return false;
			}
			const auto owner = RE::TESForm::LookupByID<RE::Actor>(a_limb.owner);
			const auto base = owner ? owner->GetActorBase() : nullptr;
			const bool woman = base && base->GetSex() == RE::SEX::kFemale;
			const int  which = a_limb.shape == People::kSkeleton ? 2 : woman ? 1 : 0;
			auto&      source = sources[which];
			if (!source) {
				static constexpr const char* files[]{ "Actors\\Character\\LVX_DraugrM.nif", "Actors\\Character\\LVX_DraugrF.nif", "Actors\\Character\\LVX_Skeleton.nif" };
				const auto                   error = RE::BSModelDB::Demand(files[which], source, RE::BSModelDB::DBTraits::ArgsType{});
				SKSE::log::info("Limb model {}: {} (code {})", files[which], source ? "ready" : "missing", static_cast<int>(error));
				if (!source) {
					return false;
				}
			}
			RE::NiPointer<RE::NiAVObject> copy(source->Clone());
			const auto                    root = copy ? copy->AsNode() : nullptr;
			if (!root) {
				return false;
			}
			const bool        arm = a_part.contains("Forearm");
			const std::string side = fmt::format("NPC {} ", a_part.front());
			const auto        joint = root->GetObjectByName(side + (arm ? "Forearm" : "Calf") + (a_part.front() == 'L' ? (arm ? " [LLar]" : " [LClf]") : (arm ? " [RLar]" : " [RClf]")));
			if (!joint) {
				SKSE::log::info("[{:08X}] limb: our body lacks the joint of {}", a_id, a_part);
				return false;
			}
			const auto at = joint->local.translate;
			for (const auto& child : root->GetChildren()) {
				const auto node = child ? child->AsNode() : nullptr;
				if (!node) {
					continue;
				}
				const std::string_view name(node->name.c_str() ? node->name.c_str() : "");
				const auto             rest = name.starts_with(side) ? name.substr(side.size()) : std::string_view();
				const bool             ours = arm ? rest.starts_with("Forearm") || rest.starts_with("Hand") || rest.starts_with("Finger") :
				                                    rest.starts_with("Calf") || rest.starts_with("Foot") || rest.starts_with("Toe");
				if (!ours) {
					node->local.translate = at;
					node->local.scale = 0.0001f;
				}
			}
			root->local = place;
			if (const auto fade = root->AsFadeNode()) {
				fade->GetRuntimeData().currentFade = 1.0f;
			}
			bone->AttachChild(root, false);
			a_limb.piece = copy;
			RE::NiUpdateData update{};
			update.flags = RE::NiUpdateData::Flag::kDirty;
			a_model->Update(update);
			return true;
		}

		RE::NiPointer<RE::NiNode>            sources[3];
		std::unordered_map<RE::FormID, Limb> all;
	} limbs;

	// Frozen blood doesn't flow. The framework's scripts read two globals before they spray; both are 0 while a frozen limb
	// comes off, and get their values back after. Globals go into the save, so they also get them back while the game saves.
	class Bloodless
	{
	public:
		void Start(RE::Actor* a_actor)
		{
			if (!spray || !amount) {
				const auto data = RE::TESDataHandler::GetSingleton();
				spray = data ? data->LookupForm<RE::TESGlobal>(0x827, "Dismembering Framework.esm") : nullptr;   // DF_Features_BloodSpray_Status_GV
				amount = data ? data->LookupForm<RE::TESGlobal>(0x828, "Dismembering Framework.esm") : nullptr;  // DF_Features_BloodSpray_BloodFactor_GV
			}
			if (!spray || !amount) {
				SKSE::log::info("  the framework's blood settings were not found");
				return;
			}
			if (left <= 0.0f) {
				ownSpray = spray->value;
				ownAmount = amount->value;
				removed = 0;
			}
			left = 3.0f;  // its scripts can take a moment to start
			actors.insert(a_actor->GetFormID());
			places.push_back(a_actor->GetPosition());
			if (places.size() > 8) {
				places.erase(places.begin());
			}
			// A head is taken off by the game itself, which then plays the blood effect set on the race
			if (const auto race = a_actor->GetRace(); race && race->dismemberBlood) {
				races.emplace(race, race->dismemberBlood);
			}
			if (arts.empty()) {
				for (const auto art : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSArtObject>()) {
					if (art && IsBlood(art->model.c_str()) && Lower(art->model.c_str()).find("dismemberingframework") != std::string::npos) {
						arts.emplace(art, art->model);
					}
				}
				SKSE::log::info("  {} blood effects of the framework found", arts.size());
			}
			if (watch <= 0.0f) {
				seen.clear();
				Watch(false);  // what is already there is not news
			}
			watch = 10.0f;
			Hold();
		}

		void Hold()
		{
			if (left > 0.0f) {
				spray->value = 0.0f;
				amount->value = 0.0f;
				for (const auto& [race, blood] : races) {
					race->dismemberBlood = nullptr;
				}
				static const RE::BSFixedString nothing{ "Effects\\FXEmptyObject.nif" };
				for (const auto& [art, model] : arts) {
					art->model = nothing;
				}
			}
		}

		void GiveBack()
		{
			if (left > 0.0f) {
				spray->value = ownSpray;
				amount->value = ownAmount;
				for (const auto& [race, blood] : races) {
					race->dismemberBlood = blood;
				}
				for (const auto& [art, model] : arts) {
					art->model = model;
				}
			}
		}

		void End()
		{
			GiveBack();
			left = 0.0f;
			actors.clear();
			races.clear();
		}

		void Forget()  // another save is about to load
		{
			End();
			watch = 0.0f;
			seen.clear();
			places.clear();
			frosted.clear();
		}

		void Update(float a_delta)
		{
			if (watch > 0.0f) {
				watch -= a_delta;
				Watch(true);
			}
			if (left <= 0.0f) {
				return;
			}
			Hold();
			RemoveAttached();
			left -= a_delta;
			if (left <= 0.0f) {
				left = 0.001f;  // so that End still knows it has something to give back
				End();
				SKSE::log::info("  blood back on, {} attached blood effects removed", removed);
			}
		}

	private:
		// For the log: anything new around the body in the 10 seconds after a cut that could be blood
		void Watch(bool a_log)
		{
			const auto close = [&](const RE::NiPoint3& a_point) {
				return std::ranges::any_of(places, [&](const RE::NiPoint3& a_body) { return a_body.GetDistance(a_point) < 600.0f; });
			};
			if (const auto lists = RE::ProcessLists::GetSingleton()) {
				const RE::BSSpinLockGuard guard{ lists->globalEffectsLock };
				for (const auto& effect : lists->globalTempEffects) {
					if (!effect || !seen.insert(effect.get()).second || !a_log) {
						continue;
					}
					const auto particle = effect->As<RE::BSTempEffectParticle>();
					const auto object = effect->Get3D();
					if (object && !close(object->world.translate)) {
						continue;
					}
					SKSE::log::info("  world effect, type {}: {}", static_cast<int>(effect->GetType()), particle && particle->modelName ? particle->modelName : "-");
				}
			}
			if (const auto manager = RE::Projectile::Manager::GetSingleton()) {
				const RE::BSSpinLockGuard guard{ manager->projectileLock };
				for (const auto list : { &manager->unlimited, &manager->limited, &manager->pending }) {
					for (const auto& handle : *list) {
						const auto shot = handle.get();
						if (shot && seen.insert(shot.get()).second && a_log && shot->GetBaseObject()) {
							SKSE::log::info("  projectile {:08X} from [{:08X}]", shot->GetBaseObject()->GetFormID(),
								shot->GetProjectileRuntimeData().shooter.get() ? shot->GetProjectileRuntimeData().shooter.get()->GetFormID() : 0);
						}
					}
				}
			}
		}

		// The dripping models attached to the stump and to the limb
		void RemoveAttached()
		{
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!lists) {
				return;
			}
			std::vector<RE::NiPointer<RE::TESObjectREFR>> fallen;  // frosted after the loop, which holds the list
			lists->ForEachModelEffect([&](RE::ModelReferenceEffect* a_effect) {
				const auto model = a_effect->artObject && !a_effect->finished ? a_effect->artObject->GetModel() : nullptr;
				const auto target = model ? a_effect->target.get() : nullptr;
				if (target && (actors.contains(target->GetFormID()) || Nearest(target.get()))) {
					const bool blood = IsBlood(model);
					if (seen.insert(a_effect).second) {
						SKSE::log::info("  effect on [{:08X}]: {}{}", target->GetFormID(), model, blood ? ", removed" : "");
					}
					if (blood) {
						a_effect->finished = true;
						++removed;
					}
					if (!actors.contains(target->GetFormID()) && target->Is3DLoaded() && frosted.insert(target->GetFormID()).second) {
						fallen.push_back(target);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			for (const auto& limb : fallen) {
				if (const auto owner = Nearest(limb.get())) {
					frost.Add(owner, limb.get());
				}
				SKSE::log::info("  frost on the limb [{:08X}]", limb->GetFormID());
			}
		}

		static bool IsBlood(std::string_view a_model)
		{
			return Lower(a_model).find("blood") != std::string::npos;
		}

		static std::string Lower(std::string_view a_text)
		{
			std::string text(a_text);
			std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return text;
		}

		// A severed limb is a misc item, dropped where it came off. Returns the body it belongs to
		RE::FormID Nearest(const RE::TESObjectREFR* a_ref) const
		{
			const auto base = a_ref->GetBaseObject();
			if (!base || !base->Is(RE::FormType::Misc)) {
				return 0;
			}
			RE::FormID nearest = 0;
			float      distance = 512.0f;
			for (const auto id : actors) {
				const auto  actor = RE::TESForm::LookupByID<RE::Actor>(id);
				const float gap = actor ? actor->GetPosition().GetDistance(a_ref->GetPosition()) : distance;
				if (gap < distance) {
					distance = gap;
					nearest = id;
				}
			}
			return nearest;
		}

		RE::TESGlobal*                 spray = nullptr;
		RE::TESGlobal*                 amount = nullptr;
		float                          ownSpray = 1.0f;
		float                          ownAmount = 1.0f;
		float                          left = 0.0f;  // seconds
		int                            removed = 0;
		std::unordered_set<RE::FormID> actors;
		std::unordered_map<RE::TESRace*, RE::BGSArtObject*> races;  // and their own blood effect
		std::unordered_map<RE::BGSArtObject*, RE::BSFixedString>    arts;   // the framework's blood effects and their own models
		std::unordered_set<const void*>                             seen;   // effects already written to the log
		std::vector<RE::NiPoint3>                                   places;   // where bodies were cut
		float                                                       watch = 0.0f;  // seconds
		std::unordered_set<RE::FormID>                              frosted;       // severed limbs that have theirs
	} bloodless;

	// Flesh and Steel takes one order for a body at a time and turns the next one down, so they wait here for their turn
	class Orders
	{
	public:
		void Add(RE::FormID a_body, int a_limb)
		{
			const std::scoped_lock guard{ lock };
			if (std::ranges::none_of(all, [&](const Order& a_order) { return a_order.body == a_body && a_order.limb == a_limb; })) {
				all.push_back({ a_body, a_limb });
			}
		}

		// The limb is off, whoever cut it
		void Done(RE::FormID a_body, int a_limb)
		{
			const std::scoped_lock guard{ lock };
			std::erase_if(all, [&](const Order& a_order) { return a_order.body == a_body && a_order.limb == a_limb; });
		}

		void Answer(RE::FormID a_body, int a_limb, bool a_taken)
		{
			const std::scoped_lock guard{ lock };
			SKSE::log::info("[{:08X}] Flesh and Steel {} limb {}", a_body, a_taken ? "took the order for" : "refused to cut", a_limb);
			if (a_taken) {
				std::erase_if(all, [&](const Order& a_order) { return a_order.body == a_body && a_order.limb == a_limb; });
			}
		}

		void Forget()
		{
			const std::scoped_lock guard{ lock };
			all.clear();
		}

		void Update(float a_delta);

	private:
		struct Order
		{
			RE::FormID body = 0;
			int        limb = 0;
			int        tries = 0;
			float      wait = 0.0f;  // seconds
		};

		std::mutex         lock;
		std::vector<Order> all;
	} orders;

	class CutAnswer : public RE::BSScript::IStackCallbackFunctor
	{
	public:
		CutAnswer(RE::FormID a_body, int a_limb) :
			body(a_body), limb(a_limb)
		{}

		void operator()(RE::BSScript::Variable a_result) override { orders.Answer(body, limb, a_result.IsBool() && a_result.GetBool()); }
		void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

	private:
		RE::FormID body;
		int        limb;
	};

	void Orders::Update(float a_delta)
	{
		std::vector<std::pair<RE::FormID, int>> now;
		{
			const std::scoped_lock         guard{ lock };
			std::unordered_set<RE::FormID> busy;
			for (auto& order : all) {
				order.wait -= a_delta;
				if (order.wait > 0.0f && order.tries > 0) {
					busy.insert(order.body);
				}
			}
			std::erase_if(all, [](const Order& a_order) {
				const bool over = a_order.tries >= 4 && a_order.wait <= 0.0f;
				if (over) {
					SKSE::log::info("[{:08X}] limb {} stays on", a_order.body, a_order.limb);
				}
				return over;
			});
			for (auto& order : all) {
				if (order.wait <= 0.0f && busy.insert(order.body).second) {
					++order.tries;
					order.wait = 0.7f;
					now.emplace_back(order.body, order.limb);
				}
			}
		}
		const auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		for (const auto& [body, limb] : now) {
			auto actor = RE::TESForm::LookupByID<RE::Actor>(body);
			if (!vm || !actor || !actor->Is3DLoaded()) {
				Done(body, limb);
				continue;
			}
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new CutAnswer(body, limb));
			// The elbow and the knee are halfway down
			const bool sent = limb == 5 ? vm->DispatchStaticCall("FleshAndSteel", "Decapitate", RE::MakeFunctionArguments(std::move(actor)), callback) :
			                              vm->DispatchStaticCall("FleshAndSteel", "SeverLimb", RE::MakeFunctionArguments(std::move(actor), int(limb), 0.5f), callback);
			SKSE::log::info("[{:08X}] asked Flesh and Steel to cut limb {}: {}", body, limb, sent ? "sent" : "refused");
		}
	}

	// Every cut Flesh and Steel makes
	class CutWatcher : public RE::BSTEventSink<SKSE::ModCallbackEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
		{
			if (a_event && a_event->eventName == "FAS_Dismembered") {
				const auto body = a_event->sender ? a_event->sender->GetFormID() : 0;
				SKSE::log::info("[{:08X}] cut by Flesh and Steel: {}", body, a_event->strArg.c_str() ? a_event->strArg.c_str() : "");
				orders.Done(body, static_cast<int>(a_event->numArg + 0.5f));
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void Cut(RE::Actor* a_actor, const std::string& a_bone)
	{
		if (GetCutter() == Cutter::kFleshAndSteel) {
			orders.Add(a_actor->GetFormID(), LimbOf(a_bone));
			return;
		}
		bloodless.Start(a_actor);
		SKSE::log::info("  blood off for 3 seconds");
		const auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!vm) {
			return;
		}
		// Dismember(Actor, bone, aggressor, weapon, no limb impulse, no sound, no player effect)
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
		const auto arguments = RE::MakeFunctionArguments(std::move(a_actor), RE::BSFixedString(a_bone.c_str()), static_cast<RE::Actor*>(nullptr),
			static_cast<RE::TESObjectWEAP*>(nullptr), true, false, true);
		const bool sent = vm->DispatchStaticCall("DismemberingFramework", "Dismember", arguments, callback);
		SKSE::log::info("  asked Dismembering Framework to cut {}: {}", a_bone, sent ? "sent" : "refused");
	}

	// Sets every joint of a body to its stage. Returns how many joints hold.
	int Apply(RE::Actor* a_actor, Body& a_body, bool a_log)
	{
		const auto cell = a_actor->GetParentCell();
		const auto world = cell ? cell->GetbhkWorld() : nullptr;
		const auto model = a_actor->Get3D(false);
		if (!world || !model) {
			return 0;
		}
		int                      stiff = 0;
		std::vector<std::string> cuts;
		{
			const RE::BSWriteLockGuard guard{ world->worldLock };
			// A rabbit is not as stiff as a mammoth: torque grows with mass times length. 77 is a person, by the same count.
			float mass = 0.0f;
			ForEachJoint(model, [&](const std::string&, RE::hkpConstraintInstance* a_joint) {
				if (const auto friction = Friction(a_joint->data); friction && friction->enabled) {
					mass += a_joint->entities[0]->motion.GetMass();
				}
			});
			const float size = std::clamp(std::pow(mass / 77.0f, 1.33f), 0.02f, 20.0f);
			if (a_log) {
				SKSE::log::info("  size {:.2f}, limbs cut by: {}", size, !CanCut() ? "nothing" : GetCutter() == Cutter::kFramework ? "Dismembering Framework" : "Flesh and Steel");
			}
			ForEachJoint(model, [&](const std::string& a_name, RE::hkpConstraintInstance* a_joint) {
				const auto friction = Friction(a_joint->data);
				const auto pose = Pose(a_joint);
				if (a_log) {
					const auto type = TypeName(a_joint->data);
					SKSE::log::info("  {}: {}, shared by {}, friction {} {}, mass {:.1f}", a_name, type ? type : "other",
						a_joint->data->GetReferenceCount(), friction && friction->enabled ? "on" : "off", friction ? friction->maxFrictionTorque : 0.0f,
						a_joint->entities[0]->motion.GetMass());
				}
				if (!friction || !friction->enabled) {  // never switched on here: the solver has no room set aside for it
					return;
				}
				auto& joint = a_body.joints[a_name];
				if (joint.data != a_joint->data) {
					joint.data = a_joint->data;
					joint.ownTorque = friction->maxFrictionTorque;
					joint.posed = false;
				}
				if (!joint.posed) {
					joint.pose = pose;
					joint.posed = true;
				}
				// Broken before rigor was complete: it comes back, but weaker
				if (joint.loose && joint.brokeAt < settings.rigorFull && a_body.clock < settings.rigorEnd && a_body.clock > joint.brokeAt + 1.0f) {
					joint.loose = false;
					joint.weak = 0.5f;
					joint.pose = pose;
				}
				const auto  bone = a_name.substr(0, a_name.rfind(' '));
				const float strength = Strength(bone) * size;
				const float bent = Degrees(joint.pose, pose);
				const bool  brittle = a_body.stage == Stage::kFrozen && !joint.snapped && CanCut() && IsCuttable(bone);
				if (a_body.stage == Stage::kStiff && !joint.loose && bent > settings.breakAngle) {
					joint.loose = true;
					joint.brokeAt = a_body.clock;
					SKSE::log::info("[{:08X}] {} broke loose at {:.0f} degrees", a_actor->GetFormID(), a_name, bent);
				} else if (brittle && bent > settings.snapAngle) {
					joint.snapped = true;  // asked once. If nothing comes off, the joint holds as before
					SKSE::log::info("[{:08X}] {} snapped at {:.0f} degrees", a_actor->GetFormID(), a_name, bent);
					cuts.push_back(bone);
				}
				const bool  hold = a_body.stage == Stage::kFrozen || (a_body.stage == Stage::kStiff && !joint.loose);
				const float torque = a_body.stage == Stage::kStiff ? settings.rigorTorque * strength * a_body.stiffness * joint.weak :
				                     brittle                       ? settings.snapTorque * strength :
				                                                     settings.frozenTorque * (std::max)(1.0f, size);
				friction->maxFrictionTorque = hold ? (std::max)(torque, joint.ownTorque) : joint.ownTorque;
				stiff += hold;
			});
		}
		for (const auto& bone : cuts) {
			Cut(a_actor, bone);
		}
		return stiff;
	}

	RE::Actor* Target()
	{
		const auto pick = RE::CrosshairPickData::GetSingleton();
		if (!pick) {
			return nullptr;
		}
		for (const auto& handle : { pick->targetActor, pick->target, pick->grabPickRef }) {
			const auto ref = handle.get();
			const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
			if (actor && IsDead(*actor)) {
				return actor;
			}
		}
		return nullptr;
	}

	// ---------- Immersive Death Cycle, only if it is installed ----------
	// Its abilities ask the game how long a creature has been dead: over 4 hours it rots, over 12 only bones are left. Those
	// questions, and no others, get a mark that has them answered with our own clock, which frost slows and stops.
	class DeathCycle
	{
	public:
		void Connect()
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			int        spells = 0;
			for (const RE::FormID id : { 0x851, 0x852, 0x853, 0x854, 0x881, 0x882, 0x883, 0x884, 0x8A9, 0x8AA, 0x8E1, 0x8E3 }) {
				const auto spell = data->LookupForm<RE::SpellItem>(id, kPlugin);
				if (!spell) {
					continue;
				}
				++spells;
				for (const auto effect : spell->effects) {
					Mark(effect ? effect->conditions.head : nullptr);
				}
			}
			if (!spells) {
				SKSE::log::info("Immersive Death Cycle: not installed");
				return;
			}
			const auto command = RE::SCRIPT_FUNCTION::LocateScriptCommand("GetTimeDead");
			if (!command || !command->conditionFunction || (rots.empty() && bones.empty())) {
				SKSE::log::warn("Immersive Death Cycle: found, but not connected. It keeps its own times");
				return;
			}
			original = command->conditionFunction;
			const auto place = reinterpret_cast<std::uintptr_t>(std::addressof(command->conditionFunction));
			REL::safe_write(place, reinterpret_cast<std::uintptr_t>(&Answer));
			for (const auto& list : { rots, bones }) {
				for (const auto item : list) {
					item->data.functionData.params[0] = &mark;
				}
			}
			connected = true;
			Tune();
			SKSE::log::info("Immersive Death Cycle: connected, {} abilities, {} questions about rot and {} about bones", spells, rots.size(), bones.size());
		}

		void Tune()
		{
			if (!connected) {
				return;
			}
			for (const auto item : rots) {
				item->data.comparisonValue.f = settings.rot;
			}
			for (const auto item : bones) {
				item->data.comparisonValue.f = settings.bones;
			}
		}

		void Tell(RE::FormID a_actor, float a_clock)
		{
			const std::scoped_lock guard{ clockLock };
			clocks[a_actor] = a_clock;
		}

		void Forget(RE::FormID a_actor)
		{
			const std::scoped_lock guard{ clockLock };
			clocks.erase(a_actor);
		}

		void Forget()
		{
			const std::scoped_lock guard{ clockLock };
			clocks.clear();
		}

	private:
		static constexpr auto kPlugin = "Immersive Death Cycle.esp"sv;

		void Mark(RE::TESConditionItem* a_first)
		{
			// Which of its two switches the effect also asks for tells rot from bones
			const auto rotSwitch = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESGlobal>(0x887, kPlugin);
			const auto boneSwitch = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESGlobal>(0x88F, kPlugin);
			std::vector<RE::TESConditionItem*>* list = nullptr;
			for (auto item = a_first; item; item = item->next) {
				const void* about = item->data.functionData.params[0];
				if (about && item->data.functionData.function == RE::FUNCTION_DATA::FunctionID::kGetGlobalValue) {
					list = about == rotSwitch ? &rots : about == boneSwitch ? &bones : list;
				}
			}
			for (auto item = a_first; item && list; item = item->next) {
				if (item->data.functionData.function == RE::FUNCTION_DATA::FunctionID::kGetTimeDead && !item->data.flags.global) {
					list->push_back(item);
				}
			}
		}

		// Can be asked from other threads, so it has a small list of its own
		static bool Answer(RE::TESObjectREFR* a_ref, void* a_param1, void* a_param2, double& a_result)
		{
			if (a_param1 != &mark) {
				return original(a_ref, a_param1, a_param2, a_result);
			}
			a_result = 0.0;  // alive, or dead for less than a few seconds
			if (a_ref) {
				const std::scoped_lock guard{ clockLock };
				if (const auto it = clocks.find(a_ref->GetFormID()); it != clocks.end()) {
					a_result = it->second;
				}
			}
			if (!asked.exchange(true)) {
				SKSE::log::info("Immersive Death Cycle asked for the first time, and was told {:.1f} hours", a_result);
			}
			return true;
		}

		static inline int                                                 mark = 0;
		static inline std::atomic_bool                                    asked = false;
		static inline RE::SCRIPT_FUNCTION::Condition_t*                   original = nullptr;
		static inline std::mutex                                          clockLock;
		static inline std::unordered_map<RE::FormID, float>               clocks;
		std::vector<RE::TESConditionItem*>                                rots;
		std::vector<RE::TESConditionItem*>                                bones;
		bool                                                              connected = false;
	} deathCycle;

	// ---------- What the place does to a body ----------
	struct Place
	{
		float       rate = 0.0f;  // hours of frost per game hour. Below 0 it thaws
		float       lasting = 0.0f;  // the same without the snow that falls right now, which nobody knows for the time before
		const char* why = "";
		std::uint32_t floor = 0;     // material it lies on, for the log
		float         fire = 1e6f;  // distance of the nearest one
		float         flies = 0.0f;  // the chance that they find a body here, 0 to 1
		bool          wet = false;   // it lies in water, with a part of it above
		float         deep = -1e9f;  // how far its middle is under water. Below 0 it is above
	};

	class Surroundings
	{
	public:
		void Load()
		{
			// House, store, inn, temple, castle, guild, habitation, one with an inn, player's house
			for (const RE::FormID id : { 0x1CB85, 0x1CB86, 0x1CB87, 0x1CD56, 0x1CD57, 0x1CD5A, 0x39793, 0xA6E84, 0xFC1A3 }) {
				if (const auto keyword = RE::TESForm::LookupByID<RE::BGSKeyword>(id)) {
					homes.push_back(keyword);
				}
			}
			dungeon = RE::TESForm::LookupByID<RE::BGSKeyword>(0x130DB);
			const auto fill = [](std::vector<RE::BGSKeyword*>& a_list, std::initializer_list<RE::FormID> a_ids) {
				for (const auto id : a_ids) {
					if (const auto keyword = RE::TESForm::LookupByID<RE::BGSKeyword>(id)) {
						a_list.push_back(keyword);
					}
				}
			};
			// Dwelling, habitation, town, settlement, city, farm, mill, house, store, inn, barracks, temple, castle, cemetery, jail, guild,
			// Orc stronghold, steward's and player's house
			fill(lived, { 0x130DC, 0x39793, 0x13166, 0x13167, 0x13168, 0x18EF0, 0x18EF2, 0x1CB85, 0x1CB86, 0x1CB87, 0x1CD55, 0x1CD56, 0x1CD57, 0x1CD58, 0x1CD59, 0x1CD5A, 0x130E9, 0x504F9, 0xFC1A3 });
			fill(camps, { 0x130DF, 0x130EC, 0x130EB, 0x130EE, 0x130E7, 0x130E8 });                                       // bandits, warlocks, vampires, Forsworn, fort, soldiers
			fill(lairs, { 0x130DE, 0x130E4, 0x130E5, 0x130E6, 0x130EA, 0x130ED, 0x130E0, 0x18EF1 });                     // animals, Falmer, giants, hagravens, spriggans, werewolves, dragon, mine
			fill(tombs, { 0x130E2, 0x130E1, 0x130E3 });                                                                  // draugr, dragon priest, Dwemer
			for (const RE::FormID id : { 0x13796, 0xD205E, 0x13797, 0x1397A, 0x10EAD7, 0x35D59 }) {  // undead, ghosts, daedra, Dwemer machines, familiars, dragons
				if (const auto keyword = RE::TESForm::LookupByID<RE::BGSKeyword>(id)) {
					skipped.push_back(keyword);
				}
			}
			const auto data = RE::TESDataHandler::GetSingleton();
			for (const auto type : { RE::FormType::Static, RE::FormType::MovableStatic, RE::FormType::Activator }) {
				for (const auto form : data->GetFormArray(type)) {
					if (form && form->GetFormType() == type && Burns(Model(form))) {
						burning.insert(form->GetFormID());
						if (Model(form).contains("campfire")) {
							camping.insert(form->GetFormID());
						}
					}
				}
			}
			SKSE::log::info("{} kinds of fire", burning.size());
			LoadStory();
			SKSE::log::info("Keywords: {} of 9 homes, {} of 6 skipped kinds", homes.size(), skipped.size());
		}

		// Bodies of the story that stay as they are, such as Kodlak at his own funeral
		bool Spared(RE::Actor* a_actor) const
		{
			const auto base = a_actor->GetActorBase();
			return spared.contains(a_actor->GetFormID()) || (base && spared.contains(base->GetFormID()));
		}

		// Placed dead by the game's makers, but killed just before you find them
		bool JustKilled(RE::Actor* a_actor) const
		{
			const auto base = a_actor->GetActorBase();
			return base && justKilled.contains(base->GetFormID());
		}

		// What a nameless body placed dead lies in. It tells the same for the same body every time
		Story::Kind KindOf(const RE::TESObjectCELL* a_cell) const
		{
			const auto location = a_cell->GetLocation();
			const auto has = [&](const auto& a_list) {
				return location && std::ranges::any_of(a_list, [&](const auto a_keyword) { return location->HasKeyword(a_keyword); });
			};
			const bool wild = location && dungeon && location->HasKeyword(dungeon);
			if (!wild && has(lived)) {
				return Story::Kind::kLived;
			}
			if (!a_cell->IsInteriorCell() || has(camps)) {
				return Story::Kind::kCamp;
			}
			return has(lairs) ? Story::Kind::kLair : has(tombs) ? Story::Kind::kOld : Story::Kind::kCamp;
		}

		bool ByCampfire(const RE::NiPoint3& a_spot) const
		{
			return std::ranges::any_of(campfires, [&](const auto& a_fire) { return a_fire.GetDistance(a_spot) < 600.0f; });
		}

		// Is it one the game's makers placed, and not another mod? Those may need their people to be recognised
		static bool OfTheGame(RE::Actor* a_actor)
		{
			const auto base = a_actor->GetActorBase();
			const auto file = base ? base->GetFile(0) : nullptr;
			return file && std::ranges::any_of(std::array{ "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }, [&](const char* a_name) { return _stricmp(file->fileName, a_name) == 0; });
		}

		bool Skips(RE::Actor* a_actor) const
		{
			return Spared(a_actor) || a_actor->IsPlayerRef() || a_actor->IsSummoned() || a_actor->IsChild() ||  // children are left alone altogether
			       a_actor->GetActorRuntimeData().criticalStage != RE::ACTOR_CRITICAL_STAGE::kNone ||  // turned to ash or goo
			       std::ranges::any_of(skipped, [&](const auto a_keyword) { return a_actor->HasKeyword(a_keyword); });
		}

		// Finds the bodies and fires around the player.
		// Not with TES::ForEachReference: on 1.6 it reads a part of TES that has moved, and crashes the game.
		void Look(std::vector<RE::NiPointer<RE::Actor>>& a_actors, std::vector<RE::NiPointer<RE::TESObjectREFR>>& a_limbs)
		{
			fires.clear();
			campfires.clear();
			pools.clear();
			const auto tes = RE::TES::GetSingleton();
			if (!tes) {
				return;
			}
			const auto visit = [&](const RE::TESObjectCELL* a_cell) {
				a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					if (const auto actor = a_ref->As<RE::Actor>()) {
						a_actors.emplace_back(actor);
					} else if (Limbs::Is(a_ref)) {
						a_limbs.emplace_back(a_ref);
					} else if (IsFire(a_ref)) {
						fires.push_back(a_ref->GetPosition());
						if (camping.contains(a_ref->GetBaseObject()->GetFormID())) {
							campfires.push_back(a_ref->GetPosition());
						}
					} else if (const auto base = a_ref->GetBaseObject(); base && base->Is(RE::FormType::Activator) && static_cast<RE::TESObjectACTI*>(base)->waterForm && !a_ref->IsDisabled()) {
						const auto& bounds = base->boundData;
						if (bounds.boundMax.z - bounds.boundMin.z < 8 && std::fabs(a_ref->GetAngleX()) < 0.1f && std::fabs(a_ref->GetAngleY()) < 0.1f) {  // flat, and no stream down a slope
							pools.push_back({ a_ref->GetPosition(), std::cos(a_ref->GetAngleZ()), std::sin(a_ref->GetAngleZ()), (std::max)(0.01f, a_ref->GetScale()),
								static_cast<float>(bounds.boundMin.x), static_cast<float>(bounds.boundMax.x), static_cast<float>(bounds.boundMin.y), static_cast<float>(bounds.boundMax.y) });
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			};
			if (tes->interiorCell) {
				visit(tes->interiorCell);
				return;
			}
			const auto length = tes->gridCells ? tes->gridCells->length : 0;
			for (std::uint32_t x = 0; x < length; ++x) {
				for (std::uint32_t y = 0; y < length; ++y) {
					if (const auto cell = tes->gridCells->GetCell(x, y); cell && cell->IsAttached()) {
						visit(cell);
					}
				}
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto world = player ? player->GetWorldspace() : nullptr;
			if (const auto cell = world ? world->GetSkyCell() : nullptr) {  // where persistent ones are kept
				visit(cell);
			}
		}

		// Nothing solid up to there: deep water, and not a pool on a floor above. Three lines, as someone may be swimming in one
		static bool IsOpen(RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_spot, float a_top)
		{
			const auto world = a_cell->GetbhkWorld();
			return world && std::ranges::any_of(std::array{ 0.0f, 70.0f, -70.0f }, [&](float a_side) {
				float height = 0.0f;
				return !Below(world, a_spot.x + a_side, a_spot.y, a_top - 5.0f, a_spot.z + 40.0f, height);
			});
		}

		// How high the water stands there. Far below everything if there is none.
		// Inside, only the surfaces that were placed count: the height kept with the cell is often far above dry ground
		float Water(RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_spot) const
		{
			float highest = -1e9f;
			for (const auto& pool : pools) {
				const float x = a_spot.x - pool.middle.x;
				const float y = a_spot.y - pool.middle.y;
				const float side = (x * pool.cosine - y * pool.sine) / pool.scale;
				const float ahead = (x * pool.sine + y * pool.cosine) / pool.scale;
				if (side >= pool.left && side <= pool.right && ahead >= pool.back && ahead <= pool.front && pool.middle.z > highest && (pool.middle.z < a_spot.z + 150.0f || IsOpen(a_cell, a_spot, pool.middle.z))) {
					highest = pool.middle.z;
				}
			}
			const auto tes = RE::TES::GetSingleton();
			if (tes && !a_cell->IsInteriorCell()) {
				if (const float height = tes->GetWaterHeight(a_spot, a_cell); std::isfinite(height) && std::fabs(height) < 1e6f) {
					highest = (std::max)(highest, height);
				}
			}
			return highest;
		}

		Place At(RE::Actor* a_actor) const
		{
			const auto cell = a_actor->GetParentCell();
			const auto model = a_actor->Get3D(false);
			if (!cell || !model) {
				return {};
			}
			const auto center = model->worldBound.center;  // a dragged body can be far from where it is on paper
			Place      place;
			place.floor = static_cast<std::uint32_t>(Floor(cell, center));
			place.flies = cell->IsInteriorCell() ? 0.3f : 0.85f;  // they find fewer of the bodies inside
			if (IsSnow(static_cast<RE::MATERIAL_ID>(place.floor))) {
				place.flies = 0.0f;
			}
			place.deep = Water(cell, center) - center.z;
			if (place.deep > 5.0f) {
				place.flies = 0.0f;
			} else if (place.deep > -12.0f) {
				place.wet = true;
			}
			// From the body's edge, not its middle
			for (const auto& fire : fires) {
				place.fire = (std::min)(place.fire, (std::max)(0.0f, fire.GetDistance(center) - model->worldBound.radius));
			}
			if (place.fire < settings.fireDistance) {
				place.rate = place.lasting = -settings.thawFire;
				place.why = "next to a fire";
				return place;
			}
			const bool onSnow = IsSnow(static_cast<RE::MATERIAL_ID>(place.floor));
			if (cell->IsInteriorCell()) {
				const auto location = cell->GetLocation();
				const auto has = [&](const RE::BGSKeyword* a_keyword) { return location && a_keyword && location->HasKeyword(a_keyword); };
				if (onSnow) {
					place.rate = settings.onSnow;
					place.why = "on ice or snow inside";
				} else if (!has(dungeon) && std::ranges::any_of(homes, has)) {
					place.rate = -settings.thawIndoors;
					place.why = "in a warm interior";
				} else {
					place.rate = -settings.thawDungeon;
					place.why = "in a cool interior";
				}
				place.lasting = place.rate;
				return place;
			}
			const auto sky = RE::Sky::GetSingleton();
			const bool snowing = sky && sky->IsSnowing();
			// Snow on the ground around it: a porch or a bridge in snowy country is cold too
			const auto tes = RE::TES::GetSingleton();
			int        white = 0;
			for (int x = -1; x <= 1; ++x) {
				for (int y = -1; y <= 1; ++y) {
					white += IsSnow(tes->GetLandMaterialType({ center.x + x * 1000.0f, center.y + y * 1000.0f, center.z }));
				}
			}
			const float extra = snowing ? settings.snowfallExtra : 0.0f;
			if (onSnow) {
				place.rate = settings.onSnow + extra;
				place.lasting = settings.onSnow;
				place.why = snowing ? "on snow, snowing" : "on snow";
			} else if (white >= 5) {
				place.rate = settings.snowyLand + extra;
				place.lasting = settings.snowyLand;
				place.flies = 0.0f;
				place.why = snowing ? "in snowy land, snowing" : "in snowy land";
			} else if (snowing) {
				place.rate = settings.snowfallOnly;
				place.lasting = -settings.thawOutside;
				place.why = "snowing";
			} else {
				place.rate = place.lasting = -settings.thawOutside;
				place.why = "outside, no snow";
			}
			return place;
		}

		// For the test: what is there, whether it counts as a fire or not
		void Report(RE::Actor* a_actor) const
		{
			const auto cell = a_actor->GetParentCell();
			const auto model = a_actor->Get3D(false);
			if (!cell || !model) {
				return;
			}
			const auto center = model->worldBound.center;
			SKSE::log::info("  middle {:.0f} {:.0f} {:.0f}, radius {:.0f}, on paper {:.0f} {:.0f} {:.0f}, {} fires around the player", center.x, center.y, center.z,
				model->worldBound.radius, a_actor->GetPositionX(), a_actor->GetPositionY(), a_actor->GetPositionZ(), fires.size());
			const auto list = [&](const RE::TESObjectCELL* a_cell) {
				a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					const auto base = a_ref->GetBaseObject();
					const auto distance = a_ref->GetPosition().GetDistance(center);
					if (base && distance < 700.0f && (base->Is(RE::FormType::Static) || base->Is(RE::FormType::MovableStatic) || base->Is(RE::FormType::Activator))) {
						SKSE::log::info("    {:.0f} away: [{:08X}] {}{}{}", distance, base->GetFormID(), Model(base), a_ref->IsDisabled() ? ", disabled" : "", IsFire(a_ref) ? ", FIRE" : "");
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			};
			list(cell);
			const auto player = RE::PlayerCharacter::GetSingleton()->GetParentCell();
			if (player && player != cell) {
				list(player);
			}
		}

	private:
		void LoadStory()
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto add = [&](std::unordered_set<RE::FormID>& a_set, RE::FormID a_id, std::string_view a_file) {
				if (const auto form = data->LookupForm(a_id, a_file)) {
					a_set.insert(form->GetFormID());
				}
			};
			// Susanna (2), Eltrys, Tova, Vantus Loreius and Curwe, Veezara, Gabriella, Festus Krex, the soldier among them,
			// the soldiers and prisoners in Helgen (3), and Gunjar and a Stormcloak soldier in its keep. Not the mage in the cage there:
			// he was locked in for weeks
			for (const RE::FormID id : { 0x0D2C9D, 0x0D5810, 0x101000, 0x0D2B16, 0x07F429, 0x07F42A, 0x02E447, 0x02FB1A, 0x0E0D6F, 0x0B08A1, 0x0F94B5, 0x0F94B2, 0x0F94B1, 0x09B0AD, 0x0B79BC }) {
				add(justKilled, id, "Skyrim.esm");
			}
			add(justKilled, 0x00F4B0, "Dawnguard.esm");   // Vigilant Tolan
			add(justKilled, 0x0292A3, "Dragonborn.esm");  // the guards of Raven Rock
			// From the settings: Plugin.esp|ID, separated by commas
			std::string text(4096, '\0');
			text.resize(GetPrivateProfileStringA("Bodies", "sNeverChange", "Skyrim.esm|0AD3A5, Skyrim.esm|0DCCC0", text.data(), static_cast<DWORD>(text.size()), "Data\\SKSE\\Plugins\\RigorMortis.ini"));
			for (std::size_t from = 0; from < text.size();) {
				const auto  to = (std::min)(text.find(',', from), text.size());
				std::string entry = text.substr(from, to - from);
				from = to + 1;
				const auto first = entry.find_first_not_of(" \t");
				if (first == std::string::npos) {
					continue;
				}
				entry = entry.substr(first, entry.find_last_not_of(" \t") - first + 1);
				const auto  bar = entry.find('|');
				char*       end = nullptr;
				const auto  id = bar == std::string::npos ? 0ul : std::strtoul(entry.c_str() + bar + 1, &end, 16);
				const auto  before = spared.size();
				if (id) {
					add(spared, id & 0xFFFFFF, entry.substr(0, bar));
				}
				if (spared.size() == before) {
					SKSE::log::warn("sNeverChange: \"{}\" was not found", entry);
				}
			}
			SKSE::log::info("Story: {} bodies never change, {} of 17 count as just killed", spared.size(), justKilled.size());
		}

		static bool IsSnow(RE::MATERIAL_ID a_material)
		{
			return a_material == RE::MATERIAL_ID::kSnow || a_material == RE::MATERIAL_ID::kSnowStairs || a_material == RE::MATERIAL_ID::kIce ||
			       a_material == RE::MATERIAL_ID::kIceForm;
		}

		// Activators keep their model elsewhere than the two kinds of statics
		static std::string Model(const RE::TESForm* a_form)
		{
			const auto  path = a_form->Is(RE::FormType::Activator) ? static_cast<const RE::TESObjectACTI*>(a_form)->GetModel() :
			                                                         static_cast<const RE::TESObjectSTAT*>(a_form)->GetModel();
			std::string name(path ? path : "");
			std::ranges::transform(name, name.begin(), [](unsigned char a_letter) { return static_cast<char>(std::tolower(a_letter)); });
			return name;
		}

		static bool Burns(const std::string& a_model)
		{
			return a_model.contains("fxfire") || (a_model.contains("fire") && a_model.contains("burning"));
		}

		bool IsFire(const RE::TESObjectREFR* a_ref) const
		{
			const auto base = a_ref->GetBaseObject();
			return base && burning.contains(base->GetFormID()) && !a_ref->IsDisabled();
		}

		std::vector<RE::BGSKeyword*>         homes;
		std::vector<RE::BGSKeyword*>         skipped;
		RE::BGSKeyword*                      dungeon = nullptr;
		struct Pool
		{
			RE::NiPoint3 middle;
			float        cosine, sine, scale, left, right, back, front;
		};
		std::vector<Pool>                    pools;  // surfaces of water
		std::vector<RE::NiPoint3>            fires;
		std::vector<RE::NiPoint3>            campfires;  // the ones of those that someone has to keep going, unlike the braziers in a tomb
		std::unordered_set<RE::FormID>       camping;
		std::unordered_set<RE::FormID>       burning;  // things that are a lit fire
		std::unordered_set<RE::FormID>       spared;
		std::unordered_set<RE::FormID>       justKilled;
		std::vector<RE::BGSKeyword*>         lived, camps, lairs, tombs;
	} surroundings;

	// ---------- The clock ----------
	float RigorOf(float a_clock)
	{
		if (a_clock < settings.rigorStart || a_clock >= settings.rigorEnd) {
			return 0.0f;
		}
		const float coming = 0.2f + 0.8f * (a_clock - settings.rigorStart) / (settings.rigorFull - settings.rigorStart);
		const float going = (settings.rigorEnd - a_clock) / ((settings.rigorEnd - settings.rigorFull) * 0.35f);
		return std::clamp((std::min)(coming, going), 0.0f, 1.0f);
	}

	// The hour at which a body stops changing, if it is to stop at a stage
	float LastHour(bool a_person)
	{
		constexpr float kBefore = 0.05f;
		if (settings.last < 1.0f || settings.last > 3.0f) {
			return (std::numeric_limits<float>::max)();
		}
		if (!a_person) {
			return (settings.last < 2.0f ? settings.rot : settings.bones) - kBefore;
		}
		return settings.last < 2.0f ? (std::min)((std::max)(settings.bloatFull, settings.rigorEnd), settings.rotStart - kBefore) :
		       settings.last < 3.0f ? (std::min)(settings.rotFull, settings.draugr - kBefore) :
		                              settings.skeleton - kBefore;
	}

	// Step by step, because the frost slows the clock while it grows
	void Pass(Body& a_body, float a_hours, float a_rate)
	{
		const float most = settings.frozen + 1.0f;
		const float step = (std::max)(0.25f, a_hours / 500.0f);
		const float last = (std::max)(a_body.clock, LastHour(a_body.person));  // one that is further already stays as it is
		while (a_hours > 0.0f) {
			const float part = (std::min)(step, a_hours);
			a_hours -= part;
			a_body.clock = (std::min)(last, a_body.clock + part * std::clamp(1.0f - a_body.frost / settings.frozen, 0.0f, 1.0f));
			a_body.frost = std::clamp(a_body.frost + part * a_rate, 0.0f, most);
		}
	}

	const char* StageName(const Body& a_body)
	{
		return a_body.frost >= settings.frozen      ? "frozen solid" :
		       a_body.frost >= settings.lightFrost  ? "light frost" :
		       RigorOf(a_body.clock) > 0.0f         ? "rigor mortis" :
		       a_body.person && a_body.clock >= settings.skeleton ? "skeleton" :
		       a_body.person && a_body.clock >= settings.draugr ? "dried out" :
		       a_body.person && a_body.clock >= settings.rotStart ? "rotting" :
		       a_body.person && a_body.clock >= settings.bloatStart ? "bloated" :
		       a_body.clock >= settings.rigorEnd    ? "loose again" :
		                                              "fresh";
	}

	// Bodies the game's makers placed dead. Some only appear with an event, and for those the day it happened is noted
	class OldBodies
	{
	public:
		void Load()
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto find = [&](std::uint8_t a_file, RE::FormID a_id) {
				const auto form = data->LookupForm(a_id, Story::kFiles[a_file]);
				return form ? form->GetFormID() : data->LookupFormID(a_id, Story::kFiles[a_file]);  // most of them are not loaded yet
			};
			for (const auto& entry : Story::kListed) {
				if (const auto id = find(entry.file, entry.id)) {
					listed[id] = entry.stage;
				}
			}
			for (const auto& entry : Story::kBefore) {
				if (const auto id = find(entry.file, entry.id)) {
					before[id] = entry.stage;
				}
			}
			for (const auto& entry : Story::kTied) {
				if (const auto id = find(entry.file, entry.id)) {
					tied[id] = { entry.which, entry.whenOff };
				}
			}
			for (std::size_t i = 0; i < switches.size(); ++i) {
				switches[i].id = find(Story::kSwitches[i].file, Story::kSwitches[i].id);
			}
			SKSE::log::info("Old bodies: {} of {} on the list, {} of {} tied to {} events", listed.size(), std::size(Story::kListed), tied.size(), std::size(Story::kTied), switches.size());
		}

		// Has the game flipped one of them? Works from anywhere, they are always loaded
		void Look()
		{
			for (auto& one : switches) {
				const auto ref = one.id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(one.id) : nullptr;
				if (!ref) {
					continue;
				}
				const std::int8_t on = ref->IsDisabled() ? 0 : 1;
				if (one.on != on) {
					one.day = one.on < 0 ? -1.0f : Now();  // the first time it may have been so for long
					if (one.on >= 0) {
						SKSE::log::info("Event [{:08X}] is now {}, on day {:.2f}", one.id, on ? "on" : "off", one.day);
					}
					one.on = on;
				}
			}
		}

		// The day it appeared, or -1 if that is not known
		float DayOf(RE::FormID a_body) const
		{
			const auto it = tied.find(a_body);
			if (it == tied.end()) {
				return -1.0f;
			}
			const auto& one = switches[it->second.which];
			return one.on == (it->second.whenOff ? 0 : 1) ? one.day : -1.0f;
		}

		bool IsTied(RE::FormID a_body) const
		{
			return tied.contains(a_body);
		}

		// The same in 1.8.2
		Story::Stage Before(RE::FormID a_body) const
		{
			const auto it = before.find(a_body);
			return it == before.end() ? Listed(a_body) : it->second;
		}

		Story::Stage Listed(RE::FormID a_body) const
		{
			const auto it = listed.find(a_body);
			return it == listed.end() ? Story::Stage::kNone : it->second;
		}

		void Forget()
		{
			for (auto& one : switches) {
				one.on = -1;
				one.day = -1.0f;
			}
		}

		void Save(SKSE::SerializationInterface* a_save) const
		{
			a_save->WriteRecordData(static_cast<std::uint32_t>(switches.size()));
			for (const auto& one : switches) {
				a_save->WriteRecordData(one.id);
				a_save->WriteRecordData(one.on);
				a_save->WriteRecordData(one.day);
			}
		}

		void Read(SKSE::SerializationInterface* a_save)
		{
			std::uint32_t count = 0;
			a_save->ReadRecordData(count);
			for (std::uint32_t i = 0; i < count; ++i) {
				RE::FormID  id = 0;
				std::int8_t on = -1;
				float       day = -1.0f;
				if (!a_save->ReadRecordData(id) || !a_save->ReadRecordData(on) || !a_save->ReadRecordData(day)) {
					return;
				}
				if (!id || !a_save->ResolveFormID(id, id)) {
					continue;
				}
				if (const auto it = std::ranges::find(switches, id, &State::id); it != switches.end()) {
					it->on = on;
					it->day = day;
				}
			}
		}

	private:
		struct State
		{
			RE::FormID  id = 0;
			std::int8_t on = -1;  // -1 = not looked at yet
			float       day = -1.0f;
		};
		struct Tie
		{
			std::uint8_t which = 0;
			bool         whenOff = false;
		};
		std::unordered_map<RE::FormID, Story::Stage>        before;
		std::unordered_map<RE::FormID, Story::Stage>        listed;
		std::unordered_map<RE::FormID, Tie>                 tied;
		std::array<State, std::size(Story::kSwitches)>      switches;
	} oldBodies;

	class UndeadFX
	{
	public:
		// Its spell on the raised dead has a part for the body and one for the glowing eyes, each with conditions that the game keeps
		// checking. The part for the body gets one more: not on those who had started to rot, who look like it by our means already
		void Load()
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			constexpr const char* file = "UndeadFX.esp";
			if (!data->LookupModByName(file)) {
				return;
			}
			ours = data->LookupForm<RE::TESFaction>(0x816, "Rigor Mortis.esp");
			constexpr std::array bodies{ 0x50CBFu, 0x1161Cu, 0x50CBEu, 0x331Fu };  // dried, bones; each new and old
			for (std::size_t i = 0; i < bodies.size(); ++i) {
				worn[i] = data->LookupForm<RE::TESObjectARMO>(bodies[i], file);
			}
			constexpr std::array parts{ 0x51224u, 0x51225u, 0x17C7Eu };
			spells = { data->LookupForm<RE::SpellItem>(0x51226, file), data->LookupForm<RE::SpellItem>(0x1831, file), data->LookupForm<RE::SpellItem>(0xCFEA, file) };  // new, old, and the eyes of the old one
			for (const auto spell : spells) {
				if (!spell || !ours) {
					continue;
				}
				for (const auto effect : spell->effects) {
					if (!effect || !effect->baseEffect || std::ranges::none_of(parts, [&](const RE::FormID a_id) { return effect->baseEffect == data->LookupForm(a_id, file); })) {
						continue;
					}
					const auto item = new RE::TESConditionItem();
					item->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetInFaction;
					item->data.functionData.params[0] = ours;
					item->data.functionData.params[1] = nullptr;
					item->data.comparisonValue.f = 0.0f;
					item->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
					item->data.object = RE::CONDITIONITEMOBJECT::kSelf;
					item->next = effect->conditions.head;
					effect->conditions.head = item;
					++held;
				}
			}
			SKSE::log::info("UndeadFX: found, {} parts of its spells leave the rotting to us", held);
		}

		void Keep(RE::Actor* a_actor, bool a_keep) const
		{
			if (!held || a_actor->IsInFaction(ours) == a_keep) {
				return;
			}
			if (a_keep) {
				a_actor->AddToFaction(ours, 0);
			} else {
				a_actor->RemoveFromFaction(ours);
			}
			SKSE::log::info("[{:08X}] {}: {}", a_actor->GetFormID(), a_actor->GetName(), a_keep ? "UndeadFX leaves the body to us" : "UndeadFX may have the body");
		}

		// Which of its bodies someone wears
		People::Shape Worn(RE::Actor* a_actor) const
		{
			for (std::size_t i = 0; held && i < worn.size(); ++i) {
				if (worn[i] && a_actor->GetWornArmor(worn[i]->GetFormID())) {
					return i < 2 ? People::kDraugr : People::kSkeleton;
				}
			}
			return People::kOwn;
		}

		// Its spell stays on the dead, so the eyes of someone raised a second time would stay dark. Given anew they glow
		void Renew(RE::Actor* a_actor) const
		{
			if (!held) {
				return;
			}
			SKSE::GetTaskInterface()->AddTask([this, handle = a_actor->CreateRefHandle()] {
				const auto ref = handle.get();
				const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
				if (actor && Lift(actor)) {
					SKSE::log::info("[{:08X}] {}: raised again, UndeadFX lights the eyes anew", actor->GetFormID(), actor->GetName());
				}
			});
		}

		void TakeOff(RE::Actor* a_actor) const
		{
			SKSE::GetTaskInterface()->AddTask([this, handle = a_actor->CreateRefHandle()] {
				const auto ref = handle.get();
				const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
				const auto manager = RE::ActorEquipManager::GetSingleton();
				if (!actor || !manager) {
					return;
				}
				Lift(actor);
				const auto counts = actor->GetInventoryCounts([&](RE::TESBoundObject& a_object) { return std::ranges::find(worn, &a_object) != worn.end(); });
				for (const auto& [body, count] : counts) {
					if (count > 0) {
						manager->UnequipObject(actor, body, nullptr, 1, nullptr, false, true, false, true);
						actor->RemoveItem(body, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					}
				}
				SKSE::log::info("[{:08X}] {}: took off the body of UndeadFX", actor->GetFormID(), actor->GetName());
			});
		}

	private:
		// UndeadFX gives its spell back by itself, and then only the eyes of it work
		bool Lift(RE::Actor* a_actor) const
		{
			bool any = false;
			for (const auto spell : spells) {
				if (spell && a_actor->HasSpell(spell)) {
					a_actor->RemoveSpell(spell);
					any = true;
				}
			}
			return any;
		}

		RE::TESFaction*                    ours = nullptr;
		std::array<RE::TESObjectARMO*, 4>  worn{};
		std::array<RE::SpellItem*, 3>      spells{};
		int                                held = 0;
	} undeadFX;

	// Crows look for people and larger animals, from some time after death until little is left. Only outside, by day and in dry weather
	bool CrowsCome(RE::Actor* a_actor, const Body& a_body)
	{
		if (settings.crows <= 0.0f || a_body.clock < settings.bloatStart * 0.25f || a_body.clock >= settings.draugr * (a_body.person ? 1.0f : 0.5f) || a_body.frost >= settings.lightFrost) {
			return false;
		}
		const auto cell = a_actor->GetParentCell();
		const auto sky = RE::Sky::GetSingleton();
		const auto calendar = RE::Calendar::GetSingleton();
		if (!cell || cell->IsInteriorCell() || !sky || sky->mode.get() != RE::Sky::Mode::kFull || sky->IsRaining() || sky->IsSnowing()) {
			return false;
		}
		const float hour = calendar ? calendar->GetHour() : 12.0f;
		if (hour < 6.0f || hour >= 19.0f || !Flesh::IsFound(a_actor->GetFormID() ^ 0x3C91u, 0.6f * settings.crows)) {
			return false;
		}
		if (a_body.person) {
			return true;
		}
		const auto race = a_actor->GetRace();
		const auto model = a_actor->Get3D(false);
		return race && model && model->worldBound.radius > 45.0f && (race->HasKeywordString("ActorTypeAnimal") || race->HasKeywordString("ActorTypeGiant") || race->HasKeywordString("ActorTypeTroll"));
	}

	void Tick(RE::Actor* a_actor, Body& a_body)
	{
		const auto  place = surroundings.At(a_actor);
		const float now = Now();
		const float hours = (std::max)(0.0f, (now - a_body.updated) * 24.0f);
		a_body.person = people.Is(a_actor);
		a_body.beast = a_body.person && people.IsBeast(a_actor);
		const auto  before = StageName(a_body);
		const bool  first = !a_body.loaded;
		a_body.updated = now;
		a_body.loaded = true;
		// Snow that falls now counts for the last few hours only, not for all the time you were away
		constexpr float kWeather = 3.0f;
		if (hours > kWeather) {
			Pass(a_body, hours - kWeather, place.lasting);
		}
		Pass(a_body, (std::min)(hours, kWeather), place.rate);
		if (a_body.person && !a_body.beast) {
			// Raised while fresh, UndeadFX made it a dried body or a skeleton. Now that it fell it stays one, by our means
			if (const auto shape = undeadFX.Worn(a_actor); shape != People::kOwn) {
				a_body.clock = (std::max)(a_body.clock, shape == People::kSkeleton ? settings.skeleton : settings.draugr);
				undeadFX.Keep(a_actor, true);
				undeadFX.TakeOff(a_actor);
				a_body.shape = -1;
			}
			undeadFX.Keep(a_actor, a_body.clock >= settings.bloatStart);
		}
		deathCycle.Tell(a_actor->GetFormID(), a_body.clock);

		const float frosty = std::clamp((a_body.frost - settings.lightFrost) / (settings.frozen - settings.lightFrost), 0.0f, 1.0f);
		const auto  old = a_body.stage;
		a_body.stiffness = (std::max)(RigorOf(a_body.clock), frosty);
		a_body.stage = a_body.frost >= settings.frozen ? Stage::kFrozen : a_body.stiffness > 0.0f ? Stage::kStiff : Stage::kLimp;
		if (a_body.stage != old) {
			for (auto& [name, joint] : a_body.joints) {
				joint.posed = false;  // the pose it has now is the one it keeps
				if (a_body.stage == Stage::kLimp && !first) {
					joint.loose = false;
					joint.weak = 1.0f;
				}
			}
		}
		frost.Set(a_actor, a_body.frost, first || hours > 0.25f);
		if (a_body.person) {
			people.Infest(a_actor->GetFormID(), a_body.frost < settings.lightFrost && Flesh::IsFound(a_actor->GetFormID(), place.flies * settings.maggots));
			{
				// They come before the maggots do, and leave when it is dry. None in the cold, at night or in the rain
				const auto  calendar = RE::Calendar::GetSingleton();
				const auto  sky = RE::Sky::GetSingleton();
				const auto  cell = a_actor->GetParentCell();
				const float hour = calendar ? calendar->GetHour() : 12.0f;
				const bool  out = (cell && cell->IsInteriorCell()) || (hour >= 6.0f && hour < 20.0f && !(sky && sky->IsRaining()));
				const bool  here = out && a_body.frost < settings.lightFrost && a_body.clock >= settings.bloatStart && a_body.clock < settings.draugr && Flesh::IsFound(a_actor->GetFormID(), place.flies * settings.flies);
				flies.Show(a_actor, !here ? 0 : place.wet ? 4 : a_body.clock < settings.rotStart ? 7 : 14 + static_cast<int>(a_actor->GetFormID() % 7));
			}
			people.Set(a_actor, a_body.clock, first || hours > 0.25f, a_body.beast);
			if (const auto shape = people.ShapeAt(a_body.clock, a_body.beast); first || shape != a_body.shape) {
				a_body.shape = shape;
				people.Dress(a_actor, shape);
			}
		}
		if (CrowsCome(a_actor, a_body)) {
			crows.Want(a_actor, first || hours > 0.25f, a_body.clock >= settings.bloatStart, a_body.person);
		}
		if (const auto after = StageName(a_body); first || after != before || a_body.why != place.why) {
			a_body.why = place.why;
			SKSE::log::info("[{:08X}] {}: {}, clock {:.1f}, frost {:.1f}, {} (rate {:.2f}, floor {}), {:.2f} hours passed", a_actor->GetFormID(), a_actor->GetName(),
				after, a_body.clock, a_body.frost, place.why, place.rate, place.floor, hours);
		}
	}

	// ---------- Keeping bodies ----------
	// The game clears dead people away in two ways: when you come back after more than a day, and when there are many around.
	// Both times it first asks whether the body was placed dead by the game's makers, and leaves those alone. For the bodies on
	// this list it is told yes. Nothing about the body itself changes, so there is nothing left of it without the mod.
	// When a whole area starts over, after 10 or 30 days, they still go, and whoever lives there comes back.
	class Keeper
	{
	public:
		void Install()
		{
			if (REL::Module::get().version() != SKSE::RUNTIME_SSE_1_5_97) {
				SKSE::log::info("Keeping bodies: not on this version of the game yet");
				return;
			}
			const auto question = REL::ID(19150).address();
			const std::array<std::uintptr_t, 2> places{ REL::ID(18843).address() + 0x11D, REL::ID(40302).address() + 0x13C };  // coming back, crowds
			for (const auto place : places) {
				std::int32_t far_ = 0;
				std::memcpy(&far_, reinterpret_cast<const void*>(place + 1), 4);
				if (*reinterpret_cast<const std::uint8_t*>(place) != 0xE8 || place + 5 + far_ != question) {
					SKSE::log::warn("Keeping bodies: off, the game's code is not as expected. Another plugin may have changed it");
					return;
				}
			}
			SKSE::AllocTrampoline(64);
			for (const auto place : places) {
				original = SKSE::GetTrampoline().write_call<5>(place, &Answer);
			}
			installed = true;
			SKSE::log::info("Keeping bodies: ready, {}", settings.keep ? "on" : "off");
		}

		bool Has(RE::FormID a_id) const
		{
			const std::scoped_lock guard{ listLock };
			return std::ranges::find(list, a_id) != list.end();
		}

		// With the bodies locked
		void Look()
		{
			const std::scoped_lock guard{ listLock };
			if (!settings.keep || !installed) {
				list.clear();
				return;
			}
			std::erase_if(list, [](RE::FormID a_id) {
				const auto it = bodies.find(a_id);
				if (it == bodies.end()) {
					return true;
				}
				if (it->second.loaded && PlacedDead(a_id)) {
					SKSE::log::info("[{:08X}] needs no keeping: placed dead, the game leaves it alone", a_id);
					return true;
				}
				if (!Done(it->second)) {
					return false;
				}
				it->second.letGo = true;
				SKSE::log::info("[{:08X}] let go: it has been a skeleton for long enough", a_id);
				return true;
			});
			std::vector<std::pair<float, RE::FormID>> fresh;
			for (const auto& [id, body] : bodies) {
				if (body.loaded && body.person && !body.walks && !body.letGo && !Done(body) && std::ranges::find(list, id) == list.end() && !PlacedDead(id)) {
					fresh.emplace_back(body.clock, id);
				}
			}
			std::ranges::sort(fresh, std::greater{});  // longest dead first
			for (const auto& [clock, id] : fresh) {
				list.push_back(id);
				SKSE::log::info("[{:08X}] kept, {} in all", id, list.size());
			}
			// Too many: first those that are most likely gone already, then skeletons, then whoever is on the list for longest
			const auto drop = [&](bool a_around, const char* a_why) {
				auto best = list.end();
				int  most = -1;
				for (auto it = list.begin(); it != list.end(); ++it) {
					const auto known = bodies.find(*it);
					if (known == bodies.end() || (a_around && !known->second.loaded)) {
						continue;
					}
					const auto& body = known->second;
					const int   rank = !body.loaded && Now() - body.updated > kGone ? 2 : body.clock >= settings.skeleton ? 1 : 0;
					if (rank > most) {
						most = rank;
						best = it;
					}
				}
				if (best == list.end()) {
					return false;
				}
				bodies.find(*best)->second.letGo = true;
				SKSE::log::info("[{:08X}] let go: {}{}", *best, a_why, most == 2 ? ", and nobody has been there for a month" : most == 1 ? ", and a skeleton" : "");
				list.erase(best);
				return true;
			};
			while (list.size() > static_cast<std::size_t>(settings.keepMost) && drop(false, "too many")) {}
			const auto around = [&] {
				return std::ranges::count_if(list, [](RE::FormID a_id) { const auto it = bodies.find(a_id); return it != bodies.end() && it->second.loaded; });
			};
			for (auto count = around(); count > static_cast<std::ptrdiff_t>(settings.keepAround) && drop(true, "too many around you"); --count) {}
		}

		void Save(SKSE::SerializationInterface* a_save) const
		{
			const std::scoped_lock guard{ listLock };
			a_save->WriteRecordData(static_cast<std::uint32_t>(list.size()));
			for (const auto id : list) {
				a_save->WriteRecordData(id);
			}
			const auto gone = [](const auto& a_entry) { return a_entry.second.letGo; };
			a_save->WriteRecordData(static_cast<std::uint32_t>(std::ranges::count_if(bodies, gone)));
			for (const auto& entry : bodies) {
				if (gone(entry)) {
					a_save->WriteRecordData(entry.first);
				}
			}
		}

		// After the bodies
		void Read(SKSE::SerializationInterface* a_save)
		{
			const std::scoped_lock guard{ listLock };
			for (const bool kept : { true, false }) {
				std::uint32_t count = 0;
				a_save->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID id = 0;
					if (!a_save->ReadRecordData(id)) {
						return;
					}
					if (!a_save->ResolveFormID(id, id)) {
						continue;
					}
					if (kept) {
						list.push_back(id);
					} else if (const auto it = bodies.find(id); it != bodies.end()) {
						it->second.letGo = true;
					}
				}
			}
		}

		// Not before a save is loaded: the game may look at its bodies before we get to read our list
		void Forget()
		{
			const std::scoped_lock guard{ listLock };
			list.clear();
		}

	private:
		// The longest the game takes to start an area over, in days
		static constexpr float kGone = 30.0f;

		static bool PlacedDead(RE::FormID a_id)
		{
			const auto actor = RE::TESForm::LookupByID<RE::Actor>(a_id);
			return actor && actor->formFlags & RE::Actor::RecordFlags::kStartsDead;
		}

		// A skeleton for a tenth of the time it took to become one. Also counted while nobody is there
		static bool Done(const Body& a_body)
		{
			const float away = a_body.loaded || a_body.frost > 0.0f || LastHour(true) < settings.skeleton ? 0.0f : (std::max)(0.0f, Now() - a_body.updated) * 24.0f;
			return a_body.clock + away >= settings.skeleton * 1.1f;
		}

		static bool Answer(RE::TESObjectREFR* a_ref);

		static inline REL::Relocation<bool(RE::TESObjectREFR*)> original;
		mutable std::mutex                                      listLock;  // the game may ask from another thread
		std::vector<RE::FormID>                                 list;      // the oldest first
		bool                                                    installed = false;
	} keeper;

	bool Keeper::Answer(RE::TESObjectREFR* a_ref)
	{
		return original(a_ref) || (a_ref && keeper.Has(a_ref->GetFormID()));
	}

	// For testing: a body that was in view is no longer there. Did the game take it, or did you leave?
	void TellGone(RE::FormID a_id, const Body& a_body)
	{
		const auto actor = RE::TESForm::LookupByID<RE::Actor>(a_id);
		if (actor && !actor->IsDeleted() && !actor->IsDisabled()) {
			return;
		}
		int dead = 0;
		int all = 0;
		if (const auto lists = RE::ProcessLists::GetSingleton()) {
			for (const auto& handle : lists->highActorHandles) {
				if (const auto other = handle.get()) {
					++all;
					dead += IsDead(*other);
				}
			}
		}
		SKSE::log::info("[{:08X}] TAKEN AWAY by the game or another mod ({}), clock {:.1f}, {}. {} dead of {} characters around", a_id, !actor ? "gone" : actor->IsDeleted() ? "deleted" : "disabled",
			a_body.clock, keeper.Has(a_id) ? "although kept" : "not kept", dead, all);
	}

	void Release(RE::Actor* a_actor, Body& a_body)
	{
		frost.Clear(a_actor->GetFormID());
		people.Clear(a_actor->GetFormID());
		undeadFX.Keep(a_actor, false);
		if (a_body.shape > People::kOwn) {
			people.Dress(a_actor, People::kOwn);
		}
		deathCycle.Forget(a_actor->GetFormID());
		if (a_body.raised && a_actor->Is3DLoaded()) {
			a_body.stage = Stage::kLimp;
			Apply(a_actor, a_body, false);
		}
	}

	// Raised from the dead by a spell, and not simply alive again
	bool IsRaised(const RE::Actor* a_actor)
	{
		return a_actor->AsActorState()->GetLifeState() == RE::ACTOR_LIFE_STATE::kReanimate || a_actor->IsCommandedActor();
	}

	// It walks: nothing holds its joints, it has no frost, and its clock stands still
	void Rise(RE::Actor* a_actor, Body& a_body)
	{
		const auto id = a_actor->GetFormID();
		a_body.walks = true;
		a_body.frost = 0.0f;
		a_body.stiffness = 0.0f;
		a_body.leaked = 0.0f;
		frost.Clear(id);
		stains.Clear(id);
		flies.Leave(id);
		a_body.stage = Stage::kLimp;
		if (a_body.raised && a_actor->Is3DLoaded()) {
			Apply(a_actor, a_body, false);
		}
		a_body.raised = false;
		a_body.joints.clear();
		a_body.shape = -1;
		if (a_body.loaded) {  // not right after loading a save, when it was walking already
			undeadFX.Renew(a_actor);
		}
		SKSE::log::info("[{:08X}] {}: raised, stays as it is at {:.1f} hours", id, a_actor->GetName(), a_body.clock);
	}

	// Once a second while it walks
	void Walk(RE::Actor* a_actor, Body& a_body)
	{
		bool first = !a_body.loaded || a_body.shape < 0;
		a_body.loaded = true;
		a_body.updated = Now();
		a_body.person = people.Is(a_actor);
		a_body.beast = a_body.person && people.IsBeast(a_actor);
		if (!a_body.person) {
			return;
		}
		if (!a_body.beast) {
			undeadFX.Keep(a_actor, true);
			if (undeadFX.Worn(a_actor) != People::kOwn) {
				undeadFX.TakeOff(a_actor);
				first = true;  // ours goes on right after
			}
		}
		people.Set(a_actor, a_body.clock, first, a_body.beast);
		if (first) {
			a_body.shape = people.ShapeAt(a_body.clock, a_body.beast);
			people.Dress(a_actor, static_cast<People::Shape>(a_body.shape));
		}
	}

	// Where nameless bodies lie by a burning campfire. Whoever lit it, the others with them have not been dead for long either
	std::vector<RE::NiPoint3> camped;

	void FindCamped(const std::vector<RE::NiPointer<RE::Actor>>& a_actors)
	{
		camped.clear();
		for (const auto& actor : a_actors) {
			const auto id = actor->GetFormID();
			if (actor->formFlags & RE::Actor::RecordFlags::kStartsDead && !actor->IsDisabled() && oldBodies.Listed(id) == Story::Stage::kNone && !oldBodies.IsTied(id) && people.Is(actor.get()) &&
				surroundings.ByCampfire(actor->GetPosition())) {
				camped.push_back(actor->GetPosition());
			}
		}
	}

	// Someone placed dead by the game's makers begins at the stage that fits their story, or the place they lie in
	void Begin(RE::Actor* a_actor, Body& a_body, bool a_before = false)
	{
		const auto id = a_actor->GetFormID();
		a_body.given = a_before ? oldBodies.Before(id) : oldBodies.Listed(id);
		if (const float day = oldBodies.DayOf(id); day >= 0.0f) {
			a_body.updated = (std::min)(day, Now());
			SKSE::log::info("[{:08X}] old body: came with an event, {:.1f} hours ago", id, (Now() - a_body.updated) * 24.0f);
			return;
		}
		auto        stage = *a_body.given;
		const char* why = "on the list";
		const auto  cell = a_actor->GetParentCell();
		const auto  seed = id & 0xFFFFFF;
		const float roll = Story::Roll(seed);
		float       hour = Story::Roll(seed ^ 0x5A5A5A);
		if (stage == Story::Stage::kNone) {
			if (!cell || !surroundings.OfTheGame(a_actor)) {
				a_body.updated = (std::min)(a_body.updated, Now() - 1.0f);  // of another mod: dead for a day
				return;
			}
			// Those in the same dungeon, or close together outside, died around the same time
			const auto    spot = a_actor->GetPosition();
			const bool    inside = cell->IsInteriorCell();
			std::uint32_t group = 0;
			if (inside) {
				const auto location = cell->GetLocation();
				group = (location ? location->GetFormID() : cell->GetFormID()) & 0xFFFFFF;
			} else {
				const auto x = static_cast<std::int32_t>(std::floor(spot.x / 8192.0f));
				const auto y = static_cast<std::int32_t>(std::floor(spot.y / 8192.0f));
				group = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u;
			}
			const float share = std::clamp(Story::Roll(group) + (roll - 0.5f) * 0.15f, 0.0f, 0.999f);
			hour = std::clamp(Story::Roll(group ^ 0x5A5A5A) + (hour - 0.5f) * 0.3f, 0.0f, 1.0f);
			const bool recent = std::ranges::any_of(camped, [&](const auto& a_other) { return inside || a_other.GetDistance(spot) < 4096.0f; });
			const auto kind = recent ? Story::Kind::kLived : surroundings.KindOf(cell);  // either way, stiff or swollen
			stage = Story::ByPlace(kind, share);
			why = recent ? "by a burning campfire, or with someone who is" : Story::kKinds[static_cast<int>(kind)];
		}
		a_body.updated = Now();
		// What lies in the cold froze before it could rot. Not what has dried out long ago
		const bool cold = surroundings.At(a_actor).lasting > 0.0f && stage >= Story::Stage::kStiff && stage <= Story::Stage::kRotting;
		if (cold || stage == Story::Stage::kFrozen) {
			a_body.clock = settings.rigorStart;
			a_body.frost = settings.frozen + 1.0f;
		} else {
			const Story::Times times{ settings.rigorFull, settings.rigorEnd, settings.bloatStart, settings.bloatFull, settings.rotStart, settings.rotFull, settings.draugr, settings.skeleton };
			a_body.clock = (std::min)(Story::HourOf(stage, times, hour), LastHour(true));
		}
		a_body.givenAt = a_body.clock;
		SKSE::log::info("[{:08X}] old body{}: {}{}, {}, clock {:.1f}", id, a_before ? " in 1.8.2" : "", Story::kNames[static_cast<int>(stage)], cold ? ", but frozen by the cold" : "", why, a_body.clock);
	}

	// Known from a version before 1.8.1, which may not have given them their stage. Each is looked at once more, when it is next seen
	std::unordered_set<RE::FormID> pending;

	// Only ever forward: what has rotted further in the meantime stays so
	void Catch(RE::Actor* a_actor, Body& a_body)
	{
		const auto id = a_actor->GetFormID();
		pending.erase(id);
		const auto listed = oldBodies.Listed(id);
		if (!(a_actor->formFlags & RE::Actor::RecordFlags::kStartsDead) || !people.Is(a_actor) || a_body.frost >= settings.lightFrost || surroundings.JustKilled(a_actor) ||
			listed == Story::Stage::kFresh || listed == Story::Stage::kFrozen || oldBodies.DayOf(id) >= 0.0f || !surroundings.OfTheGame(a_actor)) {
			return;
		}
		Body start;
		Begin(a_actor, start);
		a_body.given = start.given;
		a_body.givenAt = start.givenAt;
		const float now = Now();
		const float reached = a_body.clock + (std::max)(0.0f, now - a_body.updated) * 24.0f;  // what it would be at in a moment
		if (start.frost > 0.0f || start.clock <= reached) {
			SKSE::log::info("[{:08X}] known from before: stays at {:.1f} hours", id, reached);
			return;
		}
		SKSE::log::info("[{:08X}] known from before: goes on from {:.1f} to {:.1f} hours", id, reached, start.clock);
		a_body.clock = start.clock;
		a_body.frost = 0.0f;
		a_body.updated = now;
		a_body.loaded = false;  // everything at once
	}

	// The list says something else of these now than when they began. Found out after loading a save, and done when they are next seen
	std::unordered_set<RE::FormID> changed;

	void FindChanged()
	{
		for (const auto& [id, body] : bodies) {
			if (id >> 24 != 0xFF && !pending.contains(id) && body.given.value_or(oldBodies.Before(id)) != oldBodies.Listed(id)) {
				changed.insert(id);
			}
		}
	}

	// It gets its new start, and the time it has changed for since you first saw it counts on from there. This can also make it fresher
	void Change(RE::Actor* a_actor, Body& a_body)
	{
		const auto id = a_actor->GetFormID();
		changed.erase(id);
		if (!(a_actor->formFlags & RE::Actor::RecordFlags::kStartsDead) || !people.Is(a_actor) || surroundings.JustKilled(a_actor)) {
			return;
		}
		Body start;
		Begin(a_actor, start);
		if (!a_body.given) {
			Body old;
			Begin(a_actor, old, true);
			a_body.givenAt = old.givenAt;
		}
		const float since = start.frost > 0.0f ? 0.0f : (std::max)(0.0f, a_body.clock - a_body.givenAt);
		const float clock = (std::min)(start.clock + since, (std::max)(start.clock, LastHour(true)));
		SKSE::log::info("[{:08X}] the list has changed: goes from {:.1f} to {:.1f} hours, {:.1f} of them since it began", id, a_body.clock, clock, since);
		a_body.clock = clock;
		a_body.frost = start.frost;
		a_body.given = start.given;
		a_body.givenAt = start.givenAt;
		a_body.leaked = (std::min)(a_body.leaked, People::StainAt(clock));
		a_body.loaded = false;  // everything at once
	}

	// Bodies the mod doesn't know yet, and known ones that live again
	void Look()
	{
		std::vector<RE::NiPointer<RE::Actor>> actors;
		std::vector<RE::NiPointer<RE::TESObjectREFR>> found;
		oldBodies.Look();
		surroundings.Look(actors, found);
		limbs.Look(found);
		FindCamped(actors);
		std::unordered_map<RE::FormID, float> died;
		{
			const std::scoped_lock guard{ deathLock };
			died.swap(deaths);
		}
		for (const auto& actor : actors) {
			const auto id = actor->GetFormID();
			const auto known = bodies.find(id);
			const auto race = actor->GetRace() ? actor->GetRace()->GetFormID() : 0;
			if (!IsDead(*actor) || surroundings.Spared(actor.get())) {
				if (known != bodies.end()) {
					auto& body = known->second;
					if (settings.raisedRot && !IsDead(*actor) && !surroundings.Spared(actor.get()) && (body.walks || (people.Is(actor.get()) && body.clock >= settings.bloatStart && IsRaised(actor.get())))) {
						if (!body.walks) {
							Rise(actor.get(), body);
						}
						continue;
					}
					SKSE::log::info("[{:08X}] {}: alive again at {:.1f} hours, life state {}, commanded {}", id, actor->GetName(), body.clock, static_cast<int>(actor->AsActorState()->GetLifeState()), actor->IsCommandedActor());
					Release(actor.get(), known->second);
					stains.Clear(id);
					flies.Clear(id);
					bodies.erase(known);
				} else if (settings.raisedRot && !IsDead(*actor) && !surroundings.Spared(actor.get()) && IsRaised(actor.get()) && people.Is(actor.get()) && !people.IsBeast(actor.get())) {
					// Raised while fresh, and UndeadFX has made it a dried body or a skeleton. It gets ours of the same kind instead
					if (const auto shape = undeadFX.Worn(actor.get()); shape != People::kOwn) {
						Body body;
						body.race = race;
						body.updated = Now();
						body.clock = shape == People::kSkeleton ? settings.skeleton : settings.draugr;
						auto& added = bodies[id] = std::move(body);
						Rise(actor.get(), added);
						Walk(actor.get(), added);
					}
				}
				continue;
			}
			const auto death = died.find(id);
			const bool fresh = death != died.end();
			if (!actor->Is3DLoaded() || surroundings.Skips(actor.get())) {
				continue;
			}
			if (known != bodies.end() && known->second.race == race) {
				if (settings.old && !known->second.walks && pending.contains(id)) {
					Catch(actor.get(), known->second);
				} else if (settings.old && !known->second.walks && changed.contains(id)) {
					Change(actor.get(), known->second);
				}
				// The same one may have come back to life while you were away, and died again before we saw it alive
				const auto  high = actor->GetActorRuntimeData().currentProcess;
				const float hour = high && high->high ? high->deathTime : -1.0f;
				const bool  again = fresh && !known->second.walks && !known->second.loaded && known->second.clock > 1.0f && !(actor->formFlags & RE::Actor::RecordFlags::kStartsDead) &&
				                   death->second > known->second.updated && hour >= death->second * 24.0f - 2.0f;
				if (!again) {
					continue;
				}
				SKSE::log::info("[{:08X}] {}: died again, starts over", id, actor->GetName());
				Release(actor.get(), known->second);
				stains.Clear(id);
				flies.Clear(id);
			}
			Body body;
			body.race = race;
			body.updated = fresh ? (std::min)(death->second, Now()) : Now();
			// The game keeps the hour of death, rounded down. It knows better about a body that lay there before the mod saw it
			const auto  process = actor->GetActorRuntimeData().currentProcess;
			const float hour = process && process->high ? process->deathTime : -1.0f;
			if (hour > 0.0f && hour < body.updated * 24.0f - 1.0f) {
				body.updated = hour / 24.0f;
			}
			// Placed dead by the game's makers: it has been lying there for a day already
			const bool placed = actor->formFlags & RE::Actor::RecordFlags::kStartsDead;
			if (placed && surroundings.JustKilled(actor.get())) {
				body.updated = Now();  // only from when you first see it
			} else if (placed && settings.old && people.Is(actor.get())) {
				Begin(actor.get(), body);
			} else if (placed) {
				body.updated = (std::min)(body.updated, Now() - 1.0f);
			}
			SKSE::log::info("[{:08X}] {}: new body, {}, the game's own death time {} (now {} hours)", id, actor->GetName(),
				placed ? "placed dead" : fresh ? "just died" : "found dead", hour, Now() * 24.0f);
			bodies[id] = std::move(body);
		}
	}

	void Reset()
	{
		const std::scoped_lock guard{ lock, deathLock };
		bodies.clear();
		pending.clear();
		changed.clear();
		deaths.clear();
		deathCycle.Forget();
		oldBodies.Forget();
		frost.Forget();
		people.Forget();
		stains.Forget();
		flies.Forget();
		crows.Forget();
		limbs.Forget();
		pieces.Forget();
	}

	// The key only tells what the mod knows about a body. To move time on, wait
	void ShowState()
	{
		const std::scoped_lock guard{ lock };
		LoadSettings();
		deathCycle.Tune();
		const auto actor = Target();
		if (!actor) {
			RE::DebugNotification("Rigor Mortis: look at a dead body first");
			return;
		}
		const auto it = bodies.find(actor->GetFormID());
		if (it == bodies.end()) {
			RE::DebugNotification(surroundings.Skips(actor) ? "Rigor Mortis: this kind of body doesn't change" : "Rigor Mortis: not noticed yet, try again in a few seconds");
			return;
		}
		const auto& body = it->second;
		const auto  place = surroundings.At(actor);
		const auto  text = fmt::format("{}: {}{}. Clock {:.1f} h, frost {:.1f} h, {}. Nearest fire: {}", actor->GetName(), StageName(body), keeper.Has(actor->GetFormID()) ? ", kept" : "", body.clock, body.frost, place.why,
			place.fire < 1e5f ? fmt::format("{:.0f}", place.fire) : "none");
		RE::DebugNotification(text.c_str());
		SKSE::log::info("[{:08X}] key: {} (floor {}, stiffness {:.2f}, water {})", actor->GetFormID(), text, place.floor, body.stiffness, place.deep > -1e5f ? fmt::format("{:.0f} over its middle", place.deep) : "none");
		surroundings.Report(actor);
	}

	// It spreads while the body lies there and has no frost on it. What has leaked stays where it is when the body is moved
	void Leak(RE::Actor* a_actor, Body& a_body)
	{
		const float wanted = People::StainAt(a_body.clock);
		const auto  space = SpaceOf(a_actor);
		if (wanted > a_body.leaked && a_body.frost < settings.lightFrost) {
			const auto model = a_actor->Get3D();
			const auto hips = model ? model->GetObjectByName("NPC Pelvis [Pelv]") : nullptr;
			if (hips && a_body.leaked <= 0.0f) {
				a_body.spot = hips->world.translate;
				a_body.space = space;
				a_body.leaked = wanted;
			} else if (hips && a_body.space == space && hips->world.translate.GetDistance(a_body.spot) < 50.0f) {
				a_body.leaked = wanted;
			}
		}
		const int look = Stains::LookAt(a_body.clock);
		if (settings.fluids && look >= 0 && a_body.leaked > 0.0f && a_body.space == space && a_actor->GetPosition().GetDistance(a_body.spot) < 4000.0f) {
			stains.Show(a_actor, a_body.spot, a_body.leaked, look);
		} else {
			stains.Clear(a_actor->GetFormID());
		}
	}

	// The hour its next stage starts, and 0 after the last one
	float NextHour(const Body& a_body)
	{
		float next = 0.0f;
		for (const float step : { settings.rigorFull, settings.bloatStart, (settings.bloatStart + settings.bloatFull) * 0.5f, settings.bloatFull, settings.rotStart, (settings.rotStart + settings.rotFull) * 0.5f, settings.rotFull, settings.draugr, settings.skeleton }) {
			if (step > a_body.clock + 0.01f && step <= LastHour(a_body.person) && (next == 0.0f || step < next)) {
				next = step;
			}
		}
		return next;
	}

	// The closest person nearby who was raised from the dead and is on their feet
	RE::NiPointer<RE::Actor> Thrall()
	{
		const auto               player = RE::PlayerCharacter::GetSingleton();
		const auto               lists = RE::ProcessLists::GetSingleton();
		RE::NiPointer<RE::Actor> best;
		float                    least = 3000.0f;
		if (!player || !lists) {
			return best;
		}
		for (const auto& handle : lists->highActorHandles) {
			const auto actor = handle.get();
			if (!actor || actor.get() == player || !actor->Is3DLoaded() || IsDead(*actor) || !IsRaised(actor.get()) || !people.Is(actor.get()) || surroundings.Spared(actor.get())) {
				continue;
			}
			if (const float away = actor->GetPosition().GetDistance(player->GetPosition()); away < least) {
				least = away;
				best = actor;
			}
		}
		return best;
	}

	// For testing, and for pictures: the same key for one who walks. Nothing is shown on the screen, so that it can be recorded
	void NextStageOf(RE::Actor* a_thrall)
	{
		const auto id = a_thrall->GetFormID();
		auto       it = bodies.find(id);
		if (it == bodies.end()) {
			Body body;
			body.race = a_thrall->GetRace() ? a_thrall->GetRace()->GetFormID() : 0;
			it = bodies.emplace(id, std::move(body)).first;
		}
		auto& body = it->second;
		if (!body.walks) {
			Rise(a_thrall, body);
		}
		body.person = people.Is(a_thrall);
		body.clock = NextHour(body);
		body.loaded = false;  // everything at once
		people.Infest(id, Flesh::IsFound(id, surroundings.At(a_thrall).flies * settings.maggots));
		Walk(a_thrall, body);
		SKSE::log::info("[{:08X}] next stage key: {}, who walks: {}, {:.0f} hours", id, a_thrall->GetName(), StageName(body), body.clock);
	}

	// For testing: puts the body in the crosshair at the start of its next stage, and after the last one back at the first
	void NextStage()
	{
		const std::scoped_lock guard{ lock };
		const auto             actor = Target();
		if (!actor) {
			if (const auto thrall = Thrall()) {
				NextStageOf(thrall.get());
				return;
			}
		}
		const auto             it = actor ? bodies.find(actor->GetFormID()) : bodies.end();
		if (it == bodies.end()) {
			RE::DebugNotification(actor ? "Rigor Mortis: not noticed yet, try again in a few seconds" : "Rigor Mortis: look at a dead body first");
			return;
		}
		auto& body = it->second;
		// In the cold it freezes instead: light frost, frozen solid, then clean again. A frozen body somewhere warm thaws. Not at
		// once, so that it can be watched
		const float rate = surroundings.At(actor).rate;
		if (rate > 0.0f || body.frost >= settings.lightFrost * 0.5f) {
			const float light = (std::min)(settings.lightFrost * 1.5f, (settings.lightFrost + settings.frozen) * 0.5f);  // where it is at its thickest
			const float solid = settings.frozen + 1.0f;
			if (rate > 0.0f) {
				body.frost = body.frost >= settings.frozen ? 0.0f : body.frost >= settings.lightFrost ? solid : light;
			} else {
				body.frost = body.frost >= settings.frozen ? light : 0.0f;
			}
			Tick(actor, body);
			const auto text = fmt::format("{}: {}", actor->GetName(), body.frost < settings.lightFrost ? "no frost" : StageName(body));
			RE::DebugNotification(text.c_str());
			SKSE::log::info("[{:08X}] next stage key: {}, {:.1f} hours of frost", actor->GetFormID(), text, body.frost);
			return;
		}
		const float next = NextHour(body);
		if (next == 0.0f) {
			body.leaked = 0.0f;
			for (auto& [name, joint] : body.joints) {
				joint.loose = false;
				joint.weak = 1.0f;
				joint.brokeAt = 0.0f;
				joint.posed = false;
			}
		}
		body.clock = next;
		body.updated = Now();
		body.loaded = false;  // so that everything is set at once, as for a body that comes into view
		crows.fresh = true;
		Tick(actor, body);
		crows.fresh = false;
		const auto text = fmt::format("{}: {}, {:.0f} hours{}", actor->GetName(), StageName(body), body.clock,
			!body.person ? "" : std::array{ ", no holes", ", few holes", ", some holes", ", many holes" }[Flesh::HolesOf(actor->GetFormID())]);
		RE::DebugNotification(text.c_str());
		SKSE::log::info("[{:08X}] next stage key: {}", actor->GetFormID(), text);
	}

	// For testing how much many bodies cost: everyone around goes to the same stage, the next one of whoever is the furthest
	void NextStageAll()
	{
		const std::scoped_lock guard{ lock };
		const Body*            first = nullptr;
		for (const auto& [id, body] : bodies) {
			if (body.loaded && body.person && !body.walks && (!first || body.clock > first->clock)) {
				first = &body;
			}
		}
		if (!first) {
			RE::DebugNotification("Rigor Mortis: no bodies around");
			return;
		}
		const float next = NextHour(*first);
		int         count = 0;
		const char* name = "";
		for (auto& [id, body] : bodies) {
			const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!body.loaded || !body.person || body.walks || !actor || !actor->Is3DLoaded()) {
				continue;
			}
			body.leaked = next == 0.0f ? 0.0f : body.leaked;
			body.clock = next;
			body.frost = 0.0f;
			body.updated = Now();
			body.loaded = false;
			Tick(actor, body);
			name = StageName(body);
			++count;
		}
		const auto text = fmt::format("{} bodies: {}, {:.0f} hours", count, name, next);
		RE::DebugNotification(text.c_str());
		SKSE::log::info("all next stage key: {}", text);
	}

	// For testing, and for pictures: the wounds of the body in the crosshair, or of the closest thrall, open in other places
	void NextPattern()
	{
		const std::scoped_lock   guard{ lock };
		RE::NiPointer<RE::Actor> actor(Target());
		if (!actor) {
			actor = Thrall();
		}
		const auto it = actor ? bodies.find(actor->GetFormID()) : bodies.end();
		if (it == bodies.end()) {
			RE::DebugNotification("Rigor Mortis: look at a dead body first");
			return;
		}
		auto&      body = it->second;
		const auto id = actor->GetFormID();
		++Flesh::testPatterns[id];
		people.Clear(id);  // the paint has to follow the wounds
		body.loaded = false;
		if (body.walks) {
			Walk(actor.get(), body);
		} else {
			Tick(actor.get(), body);
		}
		const auto text = fmt::format("{}: wounds {} of {}", actor->GetName(), Flesh::PatternOf(id) + 1, Flesh::kShifts.size());
		RE::DebugNotification(text.c_str());
		SKSE::log::info("[{:08X}] next pattern key: {}", id, text);
	}

	// What the mod costs, for the full log only: all of its work on the game's main thread, and how many frames there are
	struct Cost
	{
		using Clock = std::chrono::steady_clock;

		struct Timer
		{
			~Timer() { cost += std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
			Clock::time_point start = Clock::now();
		};

		// Once a frame
		static void Count()
		{
			if (!settings.details) {
				return;
			}
			const auto  now = Clock::now();
			const double gap = std::chrono::duration<double, std::milli>(now - last).count();
			last = now;
			if (gap > 500.0) {  // a menu or a loading screen: start over
				begin = now;
				total = worst = worstGap = cost = 0.0;
				frames = 0;
				return;
			}
			total += cost;
			worst = (std::max)(worst, cost);
			worstGap = (std::max)(worstGap, gap);
			cost = 0.0;
			++frames;
			const double seconds = std::chrono::duration<double>(now - begin).count();
			if (seconds < 10.0) {
				return;
			}
			std::array<int, 6> kinds{};  // fresh or stiff, swollen, rotting, dried out, skeleton, frozen
			int                all = 0;
			for (const auto& [id, body] : bodies) {
				if (body.loaded) {
					++all;
					++kinds[body.frost >= settings.lightFrost ? 5 : !body.person || body.clock < settings.bloatStart ? 0 : body.clock < settings.rotStart ? 1 : body.clock < settings.draugr ? 2 : body.clock < settings.skeleton ? 3 : 4];
				}
			}
			SKSE::log::info("COST: {} bodies ({} fresh, {} swollen, {} rotting, {} dried, {} skeletons, {} frosty) | {:.1f} FPS, frame {:.2f} ms, slowest {:.1f} | this mod {:.3f} ms per frame, slowest {:.2f}",
				all, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], frames / seconds, seconds * 1000.0 / frames, worstGap, total / frames, worst);
			begin = now;
			total = worst = worstGap = 0.0;
			frames = 0;
		}

		static inline Clock::time_point begin = Clock::now();
		static inline Clock::time_point last = Clock::now();
		static inline double            cost = 0.0;  // in this frame so far
		static inline double            total = 0.0;
		static inline double            worst = 0.0;
		static inline double            worstGap = 0.0;
		static inline int               frames = 0;
	};

	// Right after the game has put new models in place, and before they are drawn for the first time. In the player's update it
	// would be one frame late, and a skeleton had gaps at its knees in that one
	void FitNew()
	{
		const std::scoped_lock guard{ lock };
		const Cost::Timer      timer;
		for (auto& [id, body] : bodies) {
			if (!body.loaded || body.shape <= People::kOwn) {
				continue;
			}
			const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!actor || !actor->Is3DLoaded() || actor->GetActorRuntimeData().criticalStage != RE::ACTOR_CRITICAL_STAGE::kNone) {
				continue;
			}
			People::HideFlesh(actor, true, body.shape == People::kDraugr || settings.skeletonHair);
			if (body.shape == People::kSkeleton) {
				People::FitLimbs(actor);
			}
			people.Tuck(actor);
		}
	}

	void CoverNew()
	{
		const std::scoped_lock guard{ lock };
		const Cost::Timer      timer;
		people.Cover();
	}

	// Every frame of the menu in which bodies are looted. The game is paused then, and the player's update doesn't run
	struct LootMenu
	{
		static void thunk(RE::ContainerMenu* a_this, float a_interval, std::uint32_t a_time)
		{
			func(a_this, a_interval, a_time);
			if (const auto ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
				SKSE::GetTaskInterface()->AddTask([] {
					const auto menus = RE::UI::GetSingleton();
					if (!menus || !menus->GameIsPaused() || !menus->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
						return;
					}
					FitNew();
					const std::scoped_lock guard{ lock };
					frost.Update(0.0f);
					people.Cover(true);
				});
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct PlayerUpdate
	{
		static void thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
			const std::scoped_lock guard{ lock };
			Cost::Count();
			const Cost::Timer timer;
			bloodless.Update(a_delta);
			orders.Update(a_delta);
			static float painting = 0.0f;  // slowest in the last minute
			const auto   paints = std::chrono::steady_clock::now();
			static const bool cutter = GetModuleHandleA("Dismemberment.dll") != nullptr;
			static float      sinceLook = 0.0f;
			if (cutter && (sinceLook += a_delta) >= 0.25f) {
				sinceLook = 0.0f;
				std::vector<std::pair<RE::NiAVObject*, RE::TESObjectCELL*>> around;
				for (const auto& [id, body] : bodies) {
					const auto actor = body.loaded ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
					if (actor && actor->Is3DLoaded()) {
						around.emplace_back(actor->Get3D(false), actor->GetParentCell());
					}
				}
				pieces.Look(around);
			}
			frost.Update(a_delta);
			people.Update(a_delta);
			flies.Update(a_delta);
			crows.Update(a_delta);
			painting = (std::max)(painting, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - paints).count());
			if (people.Any()) {
				SKSE::GetTaskInterface()->AddTask(CoverNew);
			}
			if (People::dressed > 0) {  // every frame, or the new body is seen before it is fitted
				--People::dressed;
				SKSE::GetTaskInterface()->AddTask(FitNew);
			}
			static float look = 0.0f;
			static float tick = 0.0f;
			static float hold = 0.0f;
			hold += a_delta;
			if (hold < 0.1f || !a_this->Is3DLoaded()) {
				return;
			}
			const float passed = hold;
			hold = 0.0f;
			const auto started = std::chrono::steady_clock::now();
			bool looks = (look += passed) >= 3.0f;
			{
				const std::scoped_lock someone{ deathLock };
				looks = looks || !deaths.empty();  // at once, before time can be skipped
			}
			// Before they are shown at their old stage
			const auto waits = [](RE::FormID a_id) {
				const auto it = bodies.find(a_id);
				const auto actor = it != bodies.end() && !it->second.loaded && !it->second.walks ? RE::TESForm::LookupByID<RE::Actor>(a_id) : nullptr;
				return actor && actor->Is3DLoaded();
			};
			looks = looks || (settings.old && (std::ranges::any_of(pending, waits) || std::ranges::any_of(changed, waits)));
			if (looks) {
				look = 0.0f;
				Look();
				keeper.Look();
			}
			const bool ticks = (tick += passed) >= 1.0f;
			if (ticks) {
				tick = 0.0f;
			}
			for (auto& [id, body] : bodies) {
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!actor || !actor->Is3DLoaded()) {
					if (body.loaded) {
						TellGone(id, body);
					}
					body.loaded = false;
					body.raised = false;
					body.settle = 1.0f;
					stains.Clear(id);
					flies.Clear(id);
					continue;
				}
				if (!IsDead(*actor)) {
					if (body.walks) {
						if (ticks) {
							Walk(actor, body);
						}
						if (body.shape > People::kOwn) {
							People::HideFlesh(actor, true, body.shape == People::kDraugr || settings.skeletonHair);
						}
						if (body.shape == People::kSkeleton) {
							People::FitLimbs(actor);
						}
						if (body.shape > People::kOwn) {
							people.Tuck(actor);
						}
					}
					continue;  // the next look lets go of it, or sees that it was raised
				}
				if (body.walks) {
					body.walks = false;  // it fell again, and goes on from where it was
					body.settle = 1.0f;
					body.updated = Now();
					SKSE::log::info("[{:08X}] {}: fell again, goes on at {:.1f} hours", id, actor->GetName(), body.clock);
				}
				if (actor->GetActorRuntimeData().criticalStage != RE::ACTOR_CRITICAL_STAGE::kNone) {
					people.Clear(id);
					flies.Clear(id);
					frost.Clear(id);  // only bones or ash are left, and the body itself is hidden
					continue;
				}
				if (ticks || !body.loaded) {
					Tick(actor, body);
				}
				if (body.shape > People::kOwn) {
					People::HideFlesh(actor, true, body.shape == People::kDraugr || settings.skeletonHair);
				}
				if (body.shape == People::kSkeleton) {
					People::FitLimbs(actor);
				}
				if (body.shape > People::kOwn) {
					people.Tuck(actor);
				}
				if (body.settle > 0.0f) {
					body.settle -= passed;
				} else if (body.stage != Stage::kLimp || body.raised) {
					Apply(actor, body, false);
					body.raised = body.stage != Stage::kLimp;
				}
				if (ticks && body.person && body.settle <= 0.0f) {
					Leak(actor, body);
				}
			}
			if (ticks) {
				limbs.Tick();
			}
			// How much time it takes, for the test
			static float slowest = 0.0f;
			static float shown = 0.0f;
			slowest = (std::max)(slowest, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - started).count());
			if ((shown += passed) >= 60.0f) {
				SKSE::log::info("Slowest in the last minute: check {:.2f} ms, painting {:.2f} ms. {} bodies known, {} loaded", slowest, painting, bodies.size(),
					std::ranges::count_if(bodies, [](const auto& a_entry) { return a_entry.second.loaded; }));
				slowest = painting = shown = 0.0f;
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	class DeathWatcher : public RE::BSTEventSink<RE::TESDeathEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
		{
			if (a_event && a_event->actorDying) {
				const std::scoped_lock guard{ deathLock };
				deaths.try_emplace(a_event->actorDying->GetFormID(), Now());
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	class KeyHandler : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			const auto ui = RE::UI::GetSingleton();
			if (!a_events || !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME)) {
				return RE::BSEventNotifyControl::kContinue;
			}
			for (auto event = *a_events; event; event = event->next) {
				const auto button = event->AsButtonEvent();
				if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && settings.key && button->GetIDCode() == settings.key && button->IsDown()) {
					SKSE::GetTaskInterface()->AddTask(ShowState);
				}
				if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && settings.nextKey && button->GetIDCode() == settings.nextKey && button->IsDown()) {
					SKSE::GetTaskInterface()->AddTask(NextStage);
				}
				if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && settings.patternKey && button->GetIDCode() == settings.patternKey && button->IsDown()) {
					SKSE::GetTaskInterface()->AddTask(NextPattern);
				}
				if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && settings.allKey && button->GetIDCode() == settings.allKey && button->IsDown()) {
					SKSE::GetTaskInterface()->AddTask(NextStageAll);
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// ---------- Saving ----------
	constexpr std::uint32_t kPluginID = 'SODT';
	constexpr std::uint32_t kRecord = 'BODY';
	constexpr std::uint32_t kLimbs = 'LIMB';
	constexpr std::uint32_t kLimbsVersion = 1;
	constexpr std::uint32_t kKeep = 'KEEP';
	constexpr std::uint32_t kKeepVersion = 1;
	constexpr std::uint32_t kEvents = 'EVNT';
	constexpr std::uint32_t kEventsVersion = 1;
	constexpr std::uint32_t kPending = 'PEND';
	constexpr std::uint32_t kPendingVersion = 1;
	constexpr std::uint32_t kGiven = 'GIVN';
	constexpr std::uint32_t kGivenVersion = 1;
	constexpr std::uint32_t kVersion = 2;  // 2: the stain
	// Days. The game has long cleared away a body it made up itself by then. Others can lie there for good, and would start over
	constexpr float kForget = 30.0f;
	constexpr float kForgetPlaced = 200.0f;

	void OnSave(SKSE::SerializationInterface* a_save)
	{
		const std::scoped_lock guard{ lock };
		std::erase_if(bodies, [](const auto& a_entry) { return !a_entry.second.loaded && Now() - a_entry.second.updated > (a_entry.first >> 24 == 0xFF ? kForget : kForgetPlaced) && !keeper.Has(a_entry.first); });
		if (!a_save->OpenRecord(kRecord, kVersion)) {
			return;
		}
		a_save->WriteRecordData(static_cast<std::uint32_t>(bodies.size()));
		for (const auto& [id, body] : bodies) {
			a_save->WriteRecordData(id);
			a_save->WriteRecordData(body.race);
			a_save->WriteRecordData(body.clock);
			a_save->WriteRecordData(body.frost);
			a_save->WriteRecordData(body.updated);
			a_save->WriteRecordData(body.leaked);
			a_save->WriteRecordData(body.spot);
			a_save->WriteRecordData(body.space);
			const auto touched = [](const auto& a_entry) { return a_entry.second.loose || a_entry.second.snapped || a_entry.second.weak < 1.0f; };
			a_save->WriteRecordData(static_cast<std::uint32_t>(std::ranges::count_if(body.joints, touched)));
			for (const auto& entry : body.joints) {
				if (touched(entry)) {
					const auto& [name, joint] = entry;
					a_save->WriteRecordData(static_cast<std::uint32_t>(name.size()));
					a_save->WriteRecordData(name.data(), static_cast<std::uint32_t>(name.size()));
					a_save->WriteRecordData(static_cast<std::uint8_t>((joint.loose ? 1 : 0) | (joint.snapped ? 2 : 0)));
					a_save->WriteRecordData(joint.weak);
					a_save->WriteRecordData(joint.brokeAt);
				}
			}
		}
		if (a_save->OpenRecord(kLimbs, kLimbsVersion)) {
			limbs.Save(a_save);
		}
		if (a_save->OpenRecord(kKeep, kKeepVersion)) {
			keeper.Save(a_save);
		}
		if (a_save->OpenRecord(kEvents, kEventsVersion)) {
			oldBodies.Save(a_save);
		}
		if (a_save->OpenRecord(kPending, kPendingVersion)) {
			std::erase_if(pending, [](RE::FormID a_id) { return !bodies.contains(a_id); });
			a_save->WriteRecordData(static_cast<std::uint32_t>(pending.size()));
			for (const auto id : pending) {
				a_save->WriteRecordData(id);
			}
		}
		if (a_save->OpenRecord(kGiven, kGivenVersion)) {
			a_save->WriteRecordData(static_cast<std::uint32_t>(std::ranges::count_if(bodies, [](const auto& a_entry) { return a_entry.second.given.has_value(); })));
			for (const auto& [id, body] : bodies) {
				if (body.given) {
					a_save->WriteRecordData(id);
					a_save->WriteRecordData(static_cast<std::uint8_t>(*body.given));
					a_save->WriteRecordData(body.givenAt);
				}
			}
		}
		SKSE::log::info("Game saved: {} bodies", bodies.size());
	}

	bool ReadBody(SKSE::SerializationInterface* a_save, std::uint32_t a_version)
	{
		RE::FormID    id = 0;
		Body          body;
		std::uint32_t count = 0;
		if (!a_save->ReadRecordData(id) || !a_save->ReadRecordData(body.race) || !a_save->ReadRecordData(body.clock) || !a_save->ReadRecordData(body.frost) ||
			!a_save->ReadRecordData(body.updated)) {
			return false;
		}
		if (a_version >= 2 && (!a_save->ReadRecordData(body.leaked) || !a_save->ReadRecordData(body.spot) || !a_save->ReadRecordData(body.space))) {
			return false;
		}
		if (body.space && !a_save->ResolveFormID(body.space, body.space)) {
			body.leaked = 0.0f;
		}
		if (!a_save->ReadRecordData(count)) {
			return false;
		}
		for (std::uint32_t i = 0; i < count; ++i) {
			std::uint32_t length = 0;
			std::uint8_t  state = 0;
			Joint         joint;
			if (!a_save->ReadRecordData(length) || length > 256) {
				return false;
			}
			std::string name(length, '\0');
			if ((length && a_save->ReadRecordData(name.data(), length) != length) || !a_save->ReadRecordData(state) || !a_save->ReadRecordData(joint.weak) ||
				!a_save->ReadRecordData(joint.brokeAt)) {
				return false;
			}
			joint.loose = state & 1;
			joint.snapped = state & 2;
			body.joints[name] = joint;
		}
		// The load order may have changed since
		RE::FormID actor = 0;
		RE::FormID race = 0;
		if (a_save->ResolveFormID(id, actor) && a_save->ResolveFormID(body.race, race)) {
			body.race = race;
			deathCycle.Tell(actor, body.clock);  // before it is asked, or what has rotted would count as fresh for a moment
			bodies[actor] = std::move(body);
		}
		return true;
	}

	void OnLoad(SKSE::SerializationInterface* a_save)
	{
		Reset();
		keeper.Forget();
		const std::scoped_lock guard{ lock };
		bool                   caught = false;
		std::uint32_t          type = 0;
		std::uint32_t          version = 0;
		std::uint32_t          length = 0;
		while (a_save->GetNextRecordInfo(type, version, length)) {
			if (type == kLimbs && version == kLimbsVersion) {
				limbs.Read(a_save);
				continue;
			}
			if (type == kKeep && version == kKeepVersion) {
				keeper.Read(a_save);
				continue;
			}
			if (type == kEvents && version == kEventsVersion) {
				oldBodies.Read(a_save);
				continue;
			}
			if (type == kPending && version == kPendingVersion) {
				caught = true;
				std::uint32_t count = 0;
				a_save->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID id = 0;
					if (!a_save->ReadRecordData(id)) {
						break;
					}
					if (a_save->ResolveFormID(id, id)) {
						pending.insert(id);
					}
				}
				continue;
			}
			if (type == kGiven && version == kGivenVersion) {  // after the bodies themselves
				std::uint32_t count = 0;
				a_save->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID   id = 0;
					std::uint8_t stage = 0;
					float        hour = 0.0f;
					if (!a_save->ReadRecordData(id) || !a_save->ReadRecordData(stage) || !a_save->ReadRecordData(hour)) {
						break;
					}
					const auto it = a_save->ResolveFormID(id, id) ? bodies.find(id) : bodies.end();
					if (it != bodies.end() && stage <= static_cast<std::uint8_t>(Story::Stage::kNone)) {
						it->second.given = static_cast<Story::Stage>(stage);
						it->second.givenAt = hour;
					}
				}
				continue;
			}
			if (type != kRecord || version > kVersion) {
				continue;
			}
			std::uint32_t count = 0;
			a_save->ReadRecordData(count);
			for (std::uint32_t i = 0; i < count && ReadBody(a_save, version); ++i) {}
		}
		if (!caught) {  // saved by an older version
			for (const auto& entry : bodies) {
				if (entry.first >> 24 != 0xFF) {
					pending.insert(entry.first);
				}
			}
		}
		FindChanged();
		SKSE::log::info("Save loaded: {} bodies known, {} of them to look at again, {} with a new start", bodies.size(), pending.size(), changed.size());
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		Reset();
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		switch (a_message->type) {
		case SKSE::MessagingInterface::kInputLoaded:
			{
				static KeyHandler keys;
				if (settings.key || settings.nextKey || settings.patternKey || settings.allKey) {
					RE::BSInputDeviceManager::GetSingleton()->AddEventSink(&keys);
				}
			}
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			{
				REL::Relocation<std::uintptr_t> table{ RE::VTABLE_PlayerCharacter[0] };
				PlayerUpdate::func = table.write_vfunc(0xAD, PlayerUpdate::thunk);
				REL::Relocation<std::uintptr_t> loot{ RE::VTABLE_ContainerMenu[0] };
				LootMenu::func = loot.write_vfunc(0x5, LootMenu::thunk);
				frost.Load();
				people.Load();
				undeadFX.Load();
				surroundings.Load();
				oldBodies.Load();
				deathCycle.Connect();
				keeper.Install();
				static DeathWatcher watcher;
				RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESDeathEvent>(&watcher);
				SKSE::log::info("Limbs: Dismembering Framework {}, Flesh and Steel {}", GetModuleHandleA("DismemberingFramework.dll") ? "found" : "no", GetModuleHandleA("Dismemberment.dll") ? "found" : "no");
				if (const auto calls = GetModuleHandleA("Dismemberment.dll") ? SKSE::GetModCallbackEventSource() : nullptr) {
					static CutWatcher cuts;
					calls->AddEventSink(&cuts);
				}
				SKSE::log::info("Ready");
				if (!settings.details) {
					spdlog::default_logger()->set_level(spdlog::level::warn);  // from here on only what goes wrong
				}
			}
			break;
		case SKSE::MessagingInterface::kSaveGame:
			bloodless.GiveBack();  // held again on the next frame
			break;
		case SKSE::MessagingInterface::kNewGame:
			keeper.Forget();
			[[fallthrough]];
		case SKSE::MessagingInterface::kPreLoadGame:
			bloodless.Forget();
			orders.Forget();
			Reset();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SetUpLog();
	SKSE::Init(a_skse);
	settings.key = GetPrivateProfileIntA("Test", "iKey", 0, "Data\\SKSE\\Plugins\\RigorMortis.ini");
	settings.nextKey = GetPrivateProfileIntA("Test", "iNextStageKey", 0, "Data\\SKSE\\Plugins\\RigorMortis.ini");
	settings.allKey = GetPrivateProfileIntA("Test", "iAllNextStageKey", 0, "Data\\SKSE\\Plugins\\RigorMortis.ini");
	settings.patternKey = GetPrivateProfileIntA("Test", "iNextPatternKey", 0, "Data\\SKSE\\Plugins\\RigorMortis.ini");
	LoadSettings();
	const auto saves = SKSE::GetSerializationInterface();
	saves->SetUniqueID(kPluginID);
	saves->SetSaveCallback(OnSave);
	saves->SetLoadCallback(OnLoad);
	saves->SetRevertCallback(OnRevert);
	return SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
}
