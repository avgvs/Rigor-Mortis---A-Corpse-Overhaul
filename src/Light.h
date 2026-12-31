#pragma once

// How much light falls on a body. The layers we paint on it are not lit by the game (see the frost in main.cpp), so in a dark tomb they would
// stand out, as light as by day. This reads the lights near it, only to look, and says how dark a layer has to be.
namespace Light
{
	struct Seen
	{
		float ambient = 0.0f;
		float sun = 0.0f;
		float lamps = 0.0f;
		int   count = 0;  // lamps that reach it

		float Sum() const { return ambient + sun + lamps; }
	};

	inline float Brightness(float a_red, float a_green, float a_blue)
	{
		const float sum = a_red * 0.30f + a_green * 0.59f + a_blue * 0.11f;
		return std::isfinite(sum) ? std::clamp(sum, 0.0f, 4.0f) : 0.0f;
	}

	// Only from the game's own thread
	inline std::optional<Seen> At(const RE::NiPoint3& a_place)
	{
		const auto& state = RE::BSShaderManager::State::GetSingleton();
		const auto  scene = state.shadowSceneNode[0];
		if (!scene) {
			return std::nullopt;
		}
		const auto& data = scene->GetRuntimeData();
		Seen        seen;
		const auto& ambient = state.directionalAmbientTransform.translate;  // the same from every side
		seen.ambient = Brightness(ambient.x, ambient.y, ambient.z);
		const auto strength = [](const RE::NiLight& a_light) {
			const auto& light = a_light.GetLightRuntimeData();
			return Brightness(light.diffuse.red, light.diffuse.green, light.diffuse.blue) * std::clamp(light.fade, 0.0f, 10.0f);
		};
		// About half of a body faces any one light
		const auto sun = data.sunLight;
		if (sun && sun->light) {
			seen.sun = strength(*sun->light) * 0.5f;
		}
		const auto add = [&](const RE::BSTArray<RE::NiPointer<RE::BSLight>>& a_lights) {
			for (const auto& entry : a_lights) {
				if (!entry || entry.get() == sun || !entry->pointLight || entry->ambientLight || !entry->light) {
					continue;
				}
				const float reach = entry->light->GetLightRuntimeData().radius.x;
				const float part = reach > 1.0f ? entry->light->world.translate.GetDistance(a_place) / reach : 1.0f;
				if (part < 1.0f) {
					seen.lamps += strength(*entry->light) * (1.0f - part * part) * 0.5f;
					++seen.count;
				}
			}
		};
		add(data.activeLights);
		add(data.unk148);  // those that cast shadows
		return seen;
	}

	// 1 = as by day
	inline float ShadeOf(const Seen& a_seen, float a_most)
	{
		constexpr float kDay = 0.75f, kLeast = 0.10f;
		return std::lerp(1.0f, std::clamp(a_seen.Sum() / kDay, kLeast, 1.0f), std::clamp(a_most, 0.0f, 1.0f));
	}
}
