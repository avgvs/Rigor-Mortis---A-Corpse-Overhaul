#pragma once
// Maggots on the raw flesh of the wounds: small bodies of their own that hang on the bones of the flesh under them.
// Made in several poses that follow each other in a circle, so that they crawl when the poses are swapped. No game types here.
#include "Wounds.h"
#include <random>

namespace Maggots
{
	constexpr int   kPoses = 14;
	constexpr int   kRings = 7;
	constexpr int   kSides = 6;
	constexpr int   kPoints = kRings * (kSides + 1);  // one more than it has sides, as the texture meets itself there
	constexpr float kLength = 1.15f;                  // a person is about 128 tall
	constexpr float kThick = 0.15f;

	struct Swarm
	{
		Wounds::Shape                          shape;  // in the first pose
		std::vector<std::vector<std::uint8_t>> poses;  // the points only, the triangles stay
		int                                    count = 0;
	};

	// How large a mesh is
	inline float Area(const Wounds::Shape& a_shape, std::uint32_t a_stride)
	{
		const auto place = [&](std::uint16_t i) { Wounds::Vec v; std::memcpy(&v, a_shape.vertices.data() + static_cast<std::size_t>(i) * a_stride, 12); return v; };
		float      area = 0.0f;
		for (const auto& part : a_shape.parts) {
			for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
				const auto a = place(part[i]);
				const auto n = (place(part[i + 1]) - a).cross(place(part[i + 2]) - a);
				area += std::sqrt(n.dot(n)) * 0.5f;
			}
		}
		return area;
	}

	// a_flesh: what Sink gives. a_much: how many there are, 1 = the flesh is about half covered
	inline Swarm Make(const Wounds::Shape& a_flesh, float a_much, int a_most, std::uint32_t a_seed)
	{
		using Wounds::Vec;
		constexpr float   pi = 3.14159265f;
		constexpr auto    stride = Wounds::kFleshStride;
		std::minstd_rand  random(a_seed * 7919u + 17u);
		const auto        roll = [&](float a_low, float a_high) { return a_low + (a_high - a_low) * static_cast<float>(random() % 65521u) / 65520.0f; };
		const auto        unit = [](const Vec& v, const Vec& a_else) { const float l = std::sqrt(v.dot(v)); return l > 1e-6f ? v * (1 / l) : a_else; };
		const auto        place = [&](std::uint16_t i) { Vec v; std::memcpy(&v, a_flesh.vertices.data() + i * stride, 12); return v; };
		struct Tri
		{
			std::size_t   part;
			std::uint16_t v[3];
			float         until;  // of the area, counted up
		};
		std::vector<Tri> tris;
		float            area = 0.0f;
		for (std::size_t p = 0; p < a_flesh.parts.size(); ++p) {
			const auto& part = a_flesh.parts[p];
			for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
				const auto a = place(part[i]);
				const auto n = (place(part[i + 1]) - a).cross(place(part[i + 2]) - a);
				area += std::sqrt(n.dot(n)) * 0.5f;
				tris.push_back({ p, { part[i], part[i + 1], part[i + 2] }, area });
			}
		}
		Swarm out;
		out.shape.parts.resize(a_flesh.parts.size());
		const int count = (std::min)(a_most, static_cast<int>(area * a_much * 0.5f / (kLength * kThick * 2)));
		if (tris.empty() || count < 3) {
			return out;
		}
		struct Spot
		{
			const Tri* tri = nullptr;
			Vec        at;
			Vec        up;
		};
		const auto pick = [&] {
			const float  want = roll(0.0f, area);
			const auto   it = std::ranges::lower_bound(tris, want, {}, &Tri::until);
			Spot         spot;
			spot.tri = it == tris.end() ? &tris.back() : &*it;
			float u = roll(0, 1);
			float v = roll(0, 1);
			if (u + v > 1) {
				u = 1 - u;
				v = 1 - v;
			}
			const auto a = place(spot.tri->v[0]);
			const auto b = place(spot.tri->v[1]) - a;
			const auto c = place(spot.tri->v[2]) - a;
			spot.at = a + b * u + c * v;
			spot.up = unit(b.cross(c), { 0, 0, 1 });
			return spot;
		};
		// They crowd together
		std::vector<Vec> crowds(static_cast<std::size_t>(count) / 32 + 1);
		for (auto& crowd : crowds) {
			crowd = pick().at;
		}
		struct Maggot
		{
			Spot  spot;
			Vec   ahead, side;
			float length, thick, height, tilt, bend, phase, tone;
			int   turns;
		};
		std::vector<Maggot> all;
		for (int i = 0; i < count; ++i) {
			const auto& crowd = crowds[random() % crowds.size()];
			Spot        best;
			float       nearest = 1e9f;
			for (int k = 0, tries = i % 6 ? 26 : 1; k < tries; ++k) {
				const auto  spot = pick();
				const auto  way = spot.at - crowd;
				if (const float d = way.dot(way); d < nearest) {
					nearest = d;
					best = spot;
				}
			}
			Maggot m;
			m.spot = best;
			const float turn = roll(0, 2 * pi);
			const auto  x = unit(best.up.cross({ 0.31f, 0.52f, 0.79f }), { 1, 0, 0 });
			const auto  y = best.up.cross(x);
			m.ahead = x * std::cos(turn) + y * std::sin(turn);
			m.side = best.up.cross(m.ahead);
			const float size = roll(0.65f, 1.1f);
			m.length = kLength * size;
			m.thick = kThick * std::sqrt(size) * roll(0.9f, 1.1f);
			m.height = m.thick * (nearest < 4.0f && i % 3 == 0 ? 2.1f : 0.75f);  // some lie on the others
			m.tilt = i % 5 == 0 ? roll(0.5f, 1.1f) : roll(-0.1f, 0.12f);      // some have their tail out of the flesh
			m.bend = roll(-0.9f, 0.9f);
			m.phase = roll(0, 2 * pi);
			m.turns = 1 + static_cast<int>(random() % 2);
			m.tone = roll(0.82f, 1.0f);
			all.push_back(m);
		}
		out.count = count;
		out.poses.resize(kPoses);
		for (int pose = 0; pose < kPoses; ++pose) {
			auto& points = out.poses[pose];
			points.assign(all.size() * kPoints * stride, 0);
			auto to = points.data();
			for (const auto& m : all) {
				const float time = 2 * pi * static_cast<float>(pose * m.turns) / kPoses + m.phase;
				const float pull = std::sin(time);  // long and thin, then short and thick
				const float length = m.length * (1 + 0.13f * pull);
				const float thick = m.thick * (1 - 0.09f * pull);
				const float bend = m.bend + 0.55f * std::sin(time + 1.3f);
				const auto  up = m.spot.up;
				// The spine, from the thick end to the thin one, which is the head
				std::array<Vec, kRings> spine;
				Vec                     at = m.spot.at + up * m.height - m.ahead * (length * 0.5f) + m.ahead * (0.10f * m.length * std::sin(time - 0.8f));
				for (int r = 0; r < kRings; ++r) {
					spine[r] = at;
					const float f = static_cast<float>(r) / (kRings - 1);
					const float a = bend * (f - 0.5f) * 1.6f;
					const float b = m.tilt + (m.tilt > 0.3f ? 0.25f * std::sin(time + 2.4f) : 0.0f);
					const auto  flat = m.ahead * std::cos(a) + m.side * std::sin(a);
					at = at + (flat * std::cos(b) + up * std::sin(b)) * (length / (kRings - 1));
				}
				spine[0] = spine[1] - unit(spine[1] - spine[0], m.ahead) * (thick * 0.45f);  // the tail is blunt
				static constexpr float width[kRings]{ 0.0f, 0.88f, 1.0f, 0.96f, 0.80f, 0.52f, 0.0f };
				for (int r = 0; r < kRings; ++r) {
					const auto  along = unit(spine[(std::min)(r + 1, kRings - 1)] - spine[(std::max)(r - 1, 0)], m.ahead);
					const auto  side = unit(up.cross(along), m.side);
					const auto  top = along.cross(side);
					const float wave = 1 + 0.10f * std::sin(time * 1.0f - 2.2f * static_cast<float>(r));  // runs along it as it crawls
					for (int s = 0; s <= kSides; ++s, to += stride) {
						const float angle = 2 * pi * static_cast<float>(s % kSides) / kSides;
						const auto  way = side * std::cos(angle) + top * std::sin(angle);
						const auto  spot = spine[r] + way * (thick * width[r] * wave);
						const float cap = r == 0 ? -1.0f : r == kRings - 1 ? 1.0f : r == 1 ? -0.45f : r >= 4 ? 0.3f : 0.0f;
						const auto  normal = unit(way * (1 - std::fabs(cap)) + along * cap, way);
						const auto  across = unit(along - normal * along.dot(normal), side);
						const auto  around = normal.cross(across);
						const auto  byte = [](float f) { return static_cast<std::uint8_t>(std::lround(std::clamp(f * 0.5f + 0.5f, 0.0f, 1.0f) * 255)); };
						std::memcpy(to, &spot, 12);
						std::memcpy(to + 12, &across.x, 4);
						const std::uint16_t uv[2]{ Wounds::ToHalf(static_cast<float>(s) / kSides), Wounds::ToHalf(static_cast<float>(r) / (kRings - 1)) };
						std::memcpy(to + 16, uv, 4);
						// Darker underneath, where the others and the flesh keep the light away
						const float light = m.tone * (0.72f + 0.28f * std::clamp(way.dot(up) + 0.5f, 0.0f, 1.0f));
						const auto  shade = [&](float f) { return static_cast<std::uint8_t>(std::lround(255 * light * f)); };
						const std::uint8_t rest[12]{ byte(normal.x), byte(normal.y), byte(normal.z), byte(across.y), byte(around.x), byte(around.y), byte(around.z), byte(across.z), shade(0.88f), shade(0.82f), shade(0.70f), 255 };
						std::memcpy(to + 20, rest, 12);
						std::memcpy(to + 32, a_flesh.vertices.data() + m.spot.tri->v[0] * stride + 32, 12);  // the whole of it goes with one point
					}
				}
			}
		}
		for (std::size_t i = 0; i < all.size(); ++i) {
			auto& part = out.shape.parts[all[i].spot.tri->part];
			for (int r = 0; r + 1 < kRings; ++r) {
				for (int s = 0; s < kSides; ++s) {
					const auto a = static_cast<std::uint16_t>(i * kPoints + r * (kSides + 1) + s);
					const auto b = static_cast<std::uint16_t>(a + 1);
					const auto c = static_cast<std::uint16_t>(a + kSides + 1);
					const auto d = static_cast<std::uint16_t>(c + 1);
					if (r > 0) {
						part.insert(part.end(), { a, b, c });
					}
					if (r + 2 < kRings) {
						part.insert(part.end(), { b, d, c });
					}
				}
			}
		}
		out.shape.vertices = out.poses[0];
		return out;
	}
}
