#pragma once
// Sinks the wounds of the rot texture into a mesh: each triangle is split along the edge of the wound, and what lies inside
// goes down along the normal, with a wall around it. No game types here, so that it can be tested on its own.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <unordered_map>
#include <vector>

namespace Wounds
{
	struct Layout
	{
		std::uint32_t stride = 0;
		std::uint32_t uv = 0;
		std::uint32_t normal = 0;   // 0 = it has none
		std::uint32_t tangent = 0;
		std::uint32_t color = 0;
		std::uint32_t skin = 0;     // 4 half weights, 4 bone numbers
	};

	struct Shape  // what is cut, and what comes out
	{
		std::vector<std::uint8_t>               vertices;
		std::vector<std::vector<std::uint16_t>> parts;  // three numbers per triangle
	};

	struct Vec
	{
		float x = 0, y = 0, z = 0;
		Vec   operator+(const Vec& o) const { return { x + o.x, y + o.y, z + o.z }; }
		Vec   operator-(const Vec& o) const { return { x - o.x, y - o.y, z - o.z }; }
		Vec   operator*(float f) const { return { x * f, y * f, z * f }; }
		float dot(const Vec& o) const { return x * o.x + y * o.y + z * o.z; }
		Vec   cross(const Vec& o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
	};

	inline float FromHalf(std::uint16_t h)
	{
		const int   e = h >> 10 & 31;
		const float m = static_cast<float>(h & 1023);
		const float v = e == 0 ? std::ldexp(m, -24) : std::ldexp(1024.0f + m, e - 25);
		return h & 0x8000 ? -v : v;
	}

	inline std::uint16_t ToHalf(float v)
	{
		const std::uint16_t sign = v < 0 ? 0x8000 : 0;
		v = std::fabs(v);
		if (v < 6e-8f) {
			return sign;
		}
		int   e = 0;
		float m = std::frexp(v, &e);  // 0.5 to 1
		e += 14;
		if (e <= 0) {
			return static_cast<std::uint16_t>(sign | std::lround(std::ldexp(v, 24)));
		}
		if (e >= 31) {
			return static_cast<std::uint16_t>(sign | 0x7BFF);
		}
		return static_cast<std::uint16_t>(sign | ((e << 10) + std::lround((m * 2 - 1) * 1024)));
	}

	// How much a part of the body widens, seen from the bone in its middle
	struct Swelling
	{
		float                grow = 0.0f;
		std::array<float, 9> turn{};        // from the mesh to the bone, row by row
		Vec                  move;
		float                scale = 1.0f;
	};

	// Skin and clothes alike, since it only depends on where a point is and which bones it has. Returns how far the farthest point moved
	// a_share: how much of it a place gets, 0 to 1
	inline float Swell(Shape& a_shape, const Layout& a_layout, const std::vector<Swelling>& a_bones, float a_amount, const std::function<float(const Vec&)>& a_share)
	{
		float farthest = 0.0f;
		for (std::size_t i = 0; i + a_layout.stride <= a_shape.vertices.size(); i += a_layout.stride) {
			const auto p = a_shape.vertices.data() + i;
			Vec        v;
			std::memcpy(&v, p, 12);
			Vec push;
			for (int k = 0; k < 4; ++k) {
				std::uint16_t h;
				std::memcpy(&h, p + a_layout.skin + 2 * k, 2);
				const float weight = FromHalf(h);
				const auto  number = p[a_layout.skin + 8 + k];
				if (weight <= 0.0f || number >= a_bones.size()) {
					continue;
				}
				const auto& bone = a_bones[number];
				if (bone.grow <= 0.0f) {
					continue;
				}
				const auto& m = bone.turn;
				const float x = (m[0] * v.x + m[1] * v.y + m[2] * v.z) * bone.scale + bone.move.x;
				const float y = (m[3] * v.x + m[4] * v.y + m[5] * v.z) * bone.scale + bone.move.y;
				const float f = weight * bone.grow / bone.scale;
				push = push + Vec{ m[0] * x + m[3] * y, m[1] * x + m[4] * y, m[2] * x + m[5] * y } * f;
			}
			push = push * (a_amount * a_share(v));
			farthest = (std::max)(farthest, std::sqrt(push.dot(push)));
			v = v + push;
			std::memcpy(p, &v, 12);
		}
		return farthest;
	}

	// What comes out besides the skin: the flesh inside the wounds, in a layout of its own: place, uv, normal, tangent, color, skin
	constexpr std::uint32_t kFleshStride = 44;

	// Which of the wounds open, picked by how large they are in the end, so that they stay the same ones while they grow
	struct Choice
	{
		float last = 0.0f;  // the edge when they are fully grown
		int   skip = 0;     // the largest ones are left out
		int   count = 0;
		int   minor = 0;    // the count for hands and feet, which are meshes of their own
	};

	// A wound can't go on in the next mesh, and would end there in a straight line, as if cut with a knife. So it closes a bit before
	// the ankle, the wrist or the neck, nearer in one place and farther in another. a_last: skin less far gone than this never opens
	inline void Close(const std::vector<Vec>& a_spots, const std::unordered_map<std::uint64_t, int>& a_edges, std::vector<float>& a_value, const std::function<float(const Vec&)>& a_field, float a_last)
	{
		std::unordered_map<std::uint32_t, std::uint32_t> group;
		const auto                                       top = [&](std::uint32_t i) {
			group.try_emplace(i, i);
			while (group[i] != i) {
				i = group[i];
			}
			return i;
		};
		for (const auto& [key, uses] : a_edges) {
			if (uses == 1) {
				const auto a = top(static_cast<std::uint32_t>(key >> 32));
				const auto b = top(static_cast<std::uint32_t>(key));
				group[a] = b;
			}
		}
		std::unordered_map<std::uint32_t, float> around;
		for (const auto& [key, uses] : a_edges) {
			if (uses == 1) {
				const auto way = a_spots[key >> 32] - a_spots[key & 0xFFFFFFFF];
				around[top(static_cast<std::uint32_t>(key))] += std::sqrt(way.dot(way));
			}
		}
		std::vector<Vec> ends;  // not the small gaps some bodies have
		std::vector<std::uint32_t> all;
		for (const auto& entry : group) {
			all.push_back(entry.first);
		}
		for (const auto i : all) {
			if (around[top(i)] > 10.0f) {
				ends.push_back(a_spots[i]);
			}
		}
		constexpr float kFar = 7.0f;
		for (std::size_t i = 0; i < a_spots.size(); ++i) {
			if (a_value[i] <= a_last) {
				continue;
			}
			float nearest = kFar * kFar;
			for (const auto& end : ends) {
				const auto way = a_spots[i] - end;
				nearest = (std::min)(nearest, way.dot(way));
			}
			if (nearest < kFar * kFar) {
				const float ragged = 1.0f + 4.0f * a_field(a_spots[i] * 3.0f);
				a_value[i] = (std::min)(a_value[i], a_last + (std::sqrt(nearest) - ragged) * 0.06f);
			}
		}
	}

	// a_edge: skin further gone than this sinks, 0 to 1. a_size: how much of the body one width of the flesh's texture covers.
	// a_field: how far gone the skin is at a place of the mesh, 0 to 1. a_tint: colors the flesh.
	// The skin keeps what is outside the wounds, a_flesh gets the inside. Returns how many triangles were cut, 0 = nothing to do
	inline int Sink(Shape& a_shape, Shape& a_flesh, const Layout& a_layout, const std::function<float(const Vec&)>& a_field, float a_edge, float a_depth, float a_size, Vec a_tint, const Choice& a_choice)
	{
		using Tri = std::array<std::uint16_t, 3>;
		const std::uint32_t stride = a_layout.stride;
		const auto          raw = [&](std::size_t i) { return a_shape.vertices.data() + i * stride; };
		const auto          place = [&](std::size_t i) { Vec v; std::memcpy(&v, raw(i), 12); return v; };
		const auto          uvOf = [&](std::size_t i) { std::uint16_t h[2]; std::memcpy(h, raw(i) + a_layout.uv, 4); return std::array<float, 2>{ FromHalf(h[0]), FromHalf(h[1]) }; };
		const auto          bits = [](const Vec& v) { std::array<std::int32_t, 3> key; for (int k = 0; k < 3; ++k) { key[k] = static_cast<std::int32_t>(std::lround((&v.x)[k] * 500)); } return key; };
		const auto          pairKey = [](std::uint32_t a, std::uint32_t b) { return static_cast<std::uint64_t>((std::min)(a, b)) << 32 | (std::max)(a, b); };
		std::size_t         total = a_shape.vertices.size() / stride;
		bool                full = false;

		// A new point on the line between two old ones
		const auto blend = [&](std::uint32_t a, std::uint32_t b, float t) -> std::uint16_t {
			if (total >= 65000) {
				full = true;
				return static_cast<std::uint16_t>(a);
			}
			++total;
			a_shape.vertices.resize(total * stride);
			const auto pa = raw(a);
			const auto pb = raw(b);
			const auto out = raw(total - 1);
			std::memcpy(out, t < 0.5f ? pa : pb, stride);
			// Written so that a and b can trade places without changing the last digit, or seams would open
			const auto spot = t == 0.5f ? (place(a) + place(b)) * 0.5f : place(a) * (1 - t) + place(b) * t;
			std::memcpy(out, &spot, 12);
			float bi[2];
			std::memcpy(&bi[0], pa + 12, 4);
			std::memcpy(&bi[1], pb + 12, 4);
			bi[0] += (bi[1] - bi[0]) * t;
			std::memcpy(out + 12, &bi[0], 4);
			const auto          ua = uvOf(a);
			const auto          ub = uvOf(b);
			const std::uint16_t uv[2]{ ToHalf(ua[0] * (1 - t) + ub[0] * t), ToHalf(ua[1] * (1 - t) + ub[1] * t) };
			std::memcpy(out + a_layout.uv, uv, 4);
			for (const auto offset : { a_layout.normal, a_layout.tangent, a_layout.color }) {
				for (int k = 0; offset && k < 4; ++k) {
					out[offset + k] = static_cast<std::uint8_t>(std::lround(pa[offset + k] * (1 - t) + pb[offset + k] * t));
				}
			}
			std::vector<std::pair<std::uint8_t, float>> bones;
			for (int s = 0; s < 2; ++s) {
				const auto from = (s ? pb : pa) + a_layout.skin;
				for (int k = 0; k < 4; ++k) {
					std::uint16_t h;
					std::memcpy(&h, from + 2 * k, 2);
					const float weight = FromHalf(h) * (s ? t : 1 - t);
					if (weight <= 0.0f) {
						continue;
					}
					const auto same = std::ranges::find(bones, from[8 + k], &std::pair<std::uint8_t, float>::first);
					if (same != bones.end()) {
						same->second += weight;
					} else {
						bones.emplace_back(from[8 + k], weight);
					}
				}
			}
			std::ranges::sort(bones, [](const auto& x, const auto& y) { return x.second != y.second ? x.second > y.second : x.first < y.first; });
			bones.resize((std::min)(bones.size(), static_cast<std::size_t>(4)));
			float sum = 0.0f;
			for (const auto& bone : bones) {
				sum += bone.second;
			}
			for (std::size_t k = 0; k < 4; ++k) {
				const std::uint16_t h = k < bones.size() && sum > 0 ? ToHalf(bones[k].second / sum) : 0;
				std::memcpy(out + a_layout.skin + 2 * k, &h, 2);
				out[a_layout.skin + 8 + k] = k < bones.size() ? bones[k].first : 0;
			}
			return static_cast<std::uint16_t>(total - 1);
		};

		// Points that share a place are one, or the skin would tear along the seams of the texture
		std::vector<std::uint32_t> weld;
		std::vector<Vec>           spots;
		std::vector<float>         value;
		int        round = 0;
		const auto measure = [&] {
			weld.resize(total);
			spots.clear();
			std::map<std::array<std::int32_t, 3>, std::uint32_t> known;
			for (std::size_t i = 0; i < total; ++i) {
				const auto v = place(i);
				const auto [it, isNew] = known.try_emplace(bits(v), static_cast<std::uint32_t>(spots.size()));
				if (isNew) {
					spots.push_back(v);
				}
				weld[i] = it->second;
			}
			const auto had = round ? value : std::vector<float>();
			value.resize(spots.size());
			for (std::size_t i = 0; i < spots.size(); ++i) {
				value[i] = i < had.size() ? had[i] : a_field(spots[i]);  // new places come after the old ones
			}
			++round;
		};

		// Finer triangles where the wounds are, for bodies with few of them
		for (int turn = 0; turn < 3; ++turn) {
			measure();
			std::unordered_map<std::uint64_t, std::uint16_t> middles;
			const auto split = [&](std::uint16_t a, std::uint16_t b) {
				const auto way = spots[weld[a]] - spots[weld[b]];
				return way.dot(way) > 1.5f * 1.5f && (std::max)(value[weld[a]], value[weld[b]]) > a_edge - 0.2f;
			};
			const auto middle = [&](std::uint16_t a, std::uint16_t b) {
				const auto [it, isNew] = middles.try_emplace(pairKey(a, b), static_cast<std::uint16_t>(0));
				if (isNew) {
					it->second = blend((std::min)(a, b), (std::max)(a, b), 0.5f);
				}
				return it->second;
			};
			bool any = false;
			if (total > 30000) {
				break;
			}
			for (auto& part : a_shape.parts) {
				std::vector<std::uint16_t> result;
				result.reserve(part.size() * 2);
				const auto add = [&](std::uint16_t a, std::uint16_t b, std::uint16_t c) { result.insert(result.end(), { a, b, c }); };
				for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
					Tri        v{ part[i], part[i + 1], part[i + 2] };
					bool       s[3]{ split(v[0], v[1]), split(v[1], v[2]), split(v[2], v[0]) };
					const int  count = s[0] + s[1] + s[2];
					any = any || count;
					if (count == 0) {
						add(v[0], v[1], v[2]);
					} else if (count == 3) {
						const auto m0 = middle(v[0], v[1]);
						const auto m1 = middle(v[1], v[2]);
						const auto m2 = middle(v[2], v[0]);
						add(v[0], m0, m2);
						add(m0, v[1], m1);
						add(m2, m1, v[2]);
						add(m0, m1, m2);
					} else {
						while (count == 1 ? !s[0] : s[2]) {  // one: the first edge. Two: the first and the second
							std::ranges::rotate(v, v.begin() + 1);
							std::rotate(s, s + 1, s + 3);
						}
						const auto m0 = middle(v[0], v[1]);
						if (count == 1) {
							add(v[0], m0, v[2]);
							add(m0, v[1], v[2]);
						} else {
							const auto m1 = middle(v[1], v[2]);
							add(m0, v[1], m1);
							add(v[0], m0, m1);
							add(v[0], m1, v[2]);
						}
					}
				}
				part = std::move(result);
			}
			if (!any) {
				break;
			}
		}
		measure();

		std::vector<Vec>                       normal(spots.size());
		std::unordered_map<std::uint64_t, int> edges;
		double                                 space = 0.0;
		double                                 paper = 0.0;
		for (const auto& part : a_shape.parts) {
			for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
				const std::uint32_t w[3]{ weld[part[i]], weld[part[i + 1]], weld[part[i + 2]] };
				const auto          n = (spots[w[1]] - spots[w[0]]).cross(spots[w[2]] - spots[w[0]]);
				const auto          a = uvOf(part[i]);
				const auto          b = uvOf(part[i + 1]);
				const auto          c = uvOf(part[i + 2]);
				space += std::sqrt(n.dot(n));
				paper += std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]));
				for (int k = 0; k < 3; ++k) {
					normal[w[k]] = normal[w[k]] + n;
					++edges[pairKey(w[k], w[(k + 1) % 3])];
				}
			}
		}
		// Where the mesh ends, at the neck and the wrists, it has to go on fitting the next one
		for (const auto& [key, uses] : edges) {
			if (uses != 2) {
				value[key >> 32] = value[key & 0xFFFFFFFF] = 0.0f;
			}
		}
		Close(spots, edges, value, a_field, (std::min)(a_choice.last, a_edge));
		{
			std::vector<std::uint32_t> group(spots.size());
			for (std::uint32_t i = 0; i < group.size(); ++i) {
				group[i] = i;
			}
			const auto top = [&](std::uint32_t i) {
				while (group[i] != i) {
					i = group[i] = group[group[i]];
				}
				return i;
			};
			const float last = (std::min)(a_choice.last, a_edge);
			for (const auto& [key, uses] : edges) {
				const auto a = static_cast<std::uint32_t>(key >> 32);
				const auto b = static_cast<std::uint32_t>(key);
				if (value[a] > last && value[b] > last) {
					group[top(a)] = top(b);
				}
			}
			std::unordered_map<std::uint32_t, float> sizes;
			for (std::uint32_t i = 0; i < group.size(); ++i) {
				if (value[i] > last) {
					sizes[top(i)] += std::sqrt(normal[i].dot(normal[i]));  // still as long as the skin around it is large
				}
			}
			std::vector<std::pair<float, std::uint32_t>> order;
			for (const auto& [number, size] : sizes) {
				if (size > 6.0f * 2.0f * 3.0f) {  // specks don't count: three corners, each with twice the area
					order.emplace_back(size, number);
				}
			}
			std::ranges::sort(order, std::greater{});
			const auto count = static_cast<std::size_t>(space * 0.5 < 4000.0 ? a_choice.minor : a_choice.count);
			const auto skip = (std::min)(static_cast<std::size_t>(a_choice.skip), order.size() > count ? order.size() - count : 0);
			order.erase(order.begin(), order.begin() + skip);
			order.resize((std::min)(order.size(), count));
			for (std::uint32_t i = 0; i < group.size(); ++i) {
				if (value[i] > last && std::ranges::find(order, top(i), &std::pair<float, std::uint32_t>::second) == order.end()) {
					value[i] = last;
				}
			}
		}
		for (auto& n : normal) {
			const float length = std::sqrt(n.dot(n));
			n = length > 1e-9f ? n * (1.0f / length) : Vec{};
		}
		if (paper <= 0.0) {
			return 0;
		}
		const float grain = static_cast<float>(std::sqrt(space / paper)) / a_size;  // from the body's uv to the flesh's

		// No deeper than a third of what is behind it: a finger has less to lose than a belly
		std::vector<float> deepest(spots.size(), 0.0f);
		const std::size_t  step = (std::max)(static_cast<std::size_t>(1), spots.size() / 1500);
		for (std::size_t i = 0; i < spots.size(); ++i) {
			if (value[i] < a_edge - 0.25f) {
				continue;
			}
			float thick = 12.0f;
			for (std::size_t j = i % step; j < spots.size(); j += step) {
				if (normal[j].dot(normal[i]) < -0.25f) {
					const auto  way = spots[j] - spots[i];
					const float in = -way.dot(normal[i]);
					if (in > 0.05f && in < thick && way.dot(way) - in * in < 2.5f + in * in * 0.05f) {
						thick = in;
					}
				}
			}
			deepest[i] = (std::min)(a_depth, thick * 0.3f);
		}
		const auto smooth = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3 - 2 * x); };

		// The flesh: a point is either on the edge of the skin or down in the wound
		struct Point
		{
			std::uint16_t from = 0;  // whose bones it has
			Vec           spot;
			Vec           normal;
			Vec           along;
			Vec           across;
			float         u = 0, v = 0;
			float         in = 0;    // how deep, 0 to 1
		};
		// Lumps in the flesh, from the same pattern read much finer. One for each place, or the two sides of a seam would differ
		std::vector<float> lumps(spots.size(), 2.0f);
		for (std::size_t i = 0; i < weld.size(); ++i) {
			if (lumps[weld[i]] > 1.0f) {
				const auto  at = spots[weld[i]] * 5.0f;
				lumps[weld[i]] = value[weld[i]] > a_edge ? a_field(at) - 0.5f : 0.0f;
			}
		}
		weld.resize(65536, 0);  // points made from here on are on the edge, where there are no lumps
		std::vector<Point>                                    points;
		std::map<std::pair<std::uint16_t, int>, std::uint16_t> known;
		std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> cuts;
		const auto rim = [&](std::uint16_t a, std::uint16_t b) {  // where the edge crosses this line. a and b are on different sides
			const auto [it, isNew] = cuts.try_emplace(std::minmax(a, b), static_cast<std::uint16_t>(0));
			if (isNew) {
				const auto  low = (std::min)(a, b);
				const auto  high = (std::max)(a, b);
				// Counted from the same end on both sides of a seam
				const float ql = value[weld[low]];
				const float qh = value[weld[high]];
				it->second = blend(low, high, std::clamp((a_edge - ql) / (qh - ql), 0.03f, 0.97f));
			}
			return it->second;
		};
		const auto wall = 0.35f;  // of the way down at once, the rest is a slope
		// Which: 0 = on the edge, 1 = the foot of the wall below it, 2 = inside
		const auto point = [&](std::uint16_t i, int a_which, const Vec& a_down, float a_most, float a_value) {
			const auto [it, isNew] = known.try_emplace({ i, a_which }, static_cast<std::uint16_t>(points.size()));
			if (isNew) {
				if (points.size() >= 65000) {
					full = true;
					return static_cast<std::uint16_t>(0);
				}
				Point      p;
				const auto uv = uvOf(i);
				p.from = i;
				p.u = uv[0] * grain;
				p.v = uv[1] * grain;
				p.spot = place(i);
				if (a_which) {
					const float lump = lumps[weld[i]];
					const float slope = smooth(a_edge, a_edge + (1 - a_edge) * 0.55f, a_value);
					p.in = std::clamp(wall + (1 - wall) * slope + 0.35f * lump * slope, 0.0f, 1.0f);
					p.spot = p.spot - a_down * (a_most * p.in);
				}
				points.push_back(p);
			}
			return it->second;
		};
		const auto inside = [&](std::uint16_t i) { const auto w = weld[i]; return point(i, 2, normal[w], deepest[w], value[w]); };

		int split = 0;
		for (auto& part : a_shape.parts) {
			std::vector<std::uint16_t> skin;
			skin.reserve(part.size());
			auto& flesh = a_flesh.parts.emplace_back();
			for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
				const std::uint16_t v[3]{ part[i], part[i + 1], part[i + 2] };
				const float         q[3]{ value[weld[v[0]]], value[weld[v[1]]], value[weld[v[2]]] };
				const int           count = (q[0] > a_edge) + (q[1] > a_edge) + (q[2] > a_edge);
				if (count == 0) {
					skin.insert(skin.end(), { v[0], v[1], v[2] });
					continue;
				}
				++split;
				if (count == 3) {
					flesh.insert(flesh.end(), { inside(v[0]), inside(v[1]), inside(v[2]) });
					continue;
				}
				// Turn it so that the first point is the one that is alone on its side
				int first = 0;
				while ((q[first] > a_edge) != (count == 1)) {
					++first;
				}
				const auto a = v[first];
				const auto b = v[(first + 1) % 3];
				const auto c = v[(first + 2) % 3];
				const auto ab = rim(a, b);
				const auto ac = rim(a, c);
				const auto foot = [&](std::uint16_t i, std::uint16_t x) {
					const auto  wa = weld[a];
					const auto  wx = weld[x];
					const auto  whole = spots[wx] - spots[wa];
					const float t = std::clamp(std::sqrt((place(i) - spots[wa]).dot(place(i) - spots[wa]) / (std::max)(1e-9f, whole.dot(whole))), 0.0f, 1.0f);
					auto        n = normal[wa] * (1 - t) + normal[wx] * t;
					const float length = std::sqrt(n.dot(n));
					n = length > 1e-6f ? n * (1 / length) : n;
					return point(i, 1, n, deepest[wa] * (1 - t) + deepest[wx] * t, a_edge);
				};
				const auto topB = point(ab, 0, {}, 0, 0);
				const auto topC = point(ac, 0, {}, 0, 0);
				const auto lowB = foot(ab, b);
				const auto lowC = foot(ac, c);
				if (count == 1) {
					skin.insert(skin.end(), { ab, b, c, ab, c, ac });
					flesh.insert(flesh.end(), { inside(a), lowB, lowC, topB, topC, lowC, topB, lowC, lowB });
				} else {
					skin.insert(skin.end(), { a, ab, ac });
					const auto inB = inside(b);
					const auto inC = inside(c);
					flesh.insert(flesh.end(), { lowB, inB, inC, lowB, inC, lowC, topC, topB, lowB, topC, lowB, lowC });
				}
			}
			part = std::move(skin);
		}
		if (full || split == 0) {
			return 0;
		}

		// The texture runs on down the wall instead of being pulled into streaks: the edge moves outwards on it by the height of the wall
		{
			std::vector<std::array<float, 2>> out(points.size(), { 0.0f, 0.0f });
			for (const auto& part : a_flesh.parts) {
				for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
					for (int k = 0; k < 3; ++k) {
						for (int m = 1; m < 3; ++m) {
							const auto& a = points[part[i + k]];
							const auto& b = points[part[i + (k + m) % 3]];
							if (a.in > 0.0f && b.in > a.in) {
								out[part[i + k]][0] += a.u - b.u;
								out[part[i + k]][1] += a.v - b.v;
							}
						}
					}
				}
			}
			for (const auto& [key, low] : known) {
				const auto top = key.second == 1 ? known.find({ key.first, 0 }) : known.end();
				if (top == known.end()) {
					continue;
				}
				auto&       t = points[top->second];
				const auto& l = points[low];
				const auto  way = l.spot - t.spot;
				const float length = std::hypot(out[low][0], out[low][1]);
				const float shift = std::sqrt(way.dot(way)) / a_size;
				t.u += length > 1e-9f ? out[low][0] / length * shift : shift;
				t.v += length > 1e-9f ? out[low][1] / length * shift : 0.0f;
			}
		}

		// Light needs to know which way the flesh faces, and which way its texture runs
		{
			std::map<std::array<std::int32_t, 3>, Vec> facing;
			for (const auto& part : a_flesh.parts) {
				for (std::size_t i = 0; i + 2 < part.size(); i += 3) {
					auto&       a = points[part[i]];
					auto&       b = points[part[i + 1]];
					auto&       c = points[part[i + 2]];
					const auto  e = b.spot - a.spot;
					const auto  f = c.spot - a.spot;
					const auto  n = e.cross(f);
					const float d = (b.u - a.u) * (c.v - a.v) - (c.u - a.u) * (b.v - a.v);
					const auto  sign = d < 0 ? -1.0f : 1.0f;
					const auto  along = (e * (c.v - a.v) - f * (b.v - a.v)) * sign;
					const auto  across = (f * (b.u - a.u) - e * (c.u - a.u)) * sign;
					for (const auto p : { &a, &b, &c }) {
						auto& sum = facing[bits(p->spot)];
						sum = sum + n;
						p->along = p->along + along;
						p->across = p->across + across;
					}
				}
			}
			const auto unit = [](const Vec& v, const Vec& a_else) { const float l = std::sqrt(v.dot(v)); return l > 1e-9f ? v * (1 / l) : a_else; };
			for (auto& p : points) {
				p.normal = unit(facing[bits(p.spot)], { 0, 0, 1 });
				p.along = unit(p.along - p.normal * p.along.dot(p.normal), unit(p.normal.cross({ 0.3f, 0.5f, 0.8f }), { 1, 0, 0 }));
				const auto side = p.normal.cross(p.along);
				p.across = side.dot(p.across) < 0 ? side * -1.0f : side;
			}
		}

		a_flesh.vertices.assign(points.size() * kFleshStride, 0);
		for (std::size_t i = 0; i < points.size(); ++i) {
			const auto& p = points[i];
			const auto  out = a_flesh.vertices.data() + i * kFleshStride;
			const auto  byte = [](float f) { return static_cast<std::uint8_t>(std::lround(std::clamp(f * 0.5f + 0.5f, 0.0f, 1.0f) * 255)); };
			std::memcpy(out, &p.spot, 12);
			std::memcpy(out + 12, &p.across.x, 4);
			const std::uint16_t uv[2]{ ToHalf(p.u), ToHalf(p.v) };
			std::memcpy(out + 16, uv, 4);
			const std::uint8_t rest[12]{ byte(p.normal.x), byte(p.normal.y), byte(p.normal.z), byte(p.across.y), byte(p.along.x), byte(p.along.y), byte(p.along.z), byte(p.across.z),
				// Less light gets down there, and what does is red
				static_cast<std::uint8_t>(std::lround(255 * a_tint.x * (1 - 0.45f * p.in))), static_cast<std::uint8_t>(std::lround(255 * a_tint.y * (1 - 0.62f * p.in))), static_cast<std::uint8_t>(std::lround(255 * a_tint.z * (1 - 0.64f * p.in))), 255 };
			std::memcpy(out + 20, rest, 12);
			std::memcpy(out + 32, raw(p.from) + a_layout.skin, 12);
		}
		return split;
	}
}
