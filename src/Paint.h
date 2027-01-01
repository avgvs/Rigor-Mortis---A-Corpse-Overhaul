#pragma once
// Paints the skin of a dead body. The color of a spot comes from where it is on the body and not from where it is on the texture,
// so nothing shows where two pieces of the texture meet. No game types here, so that it can be tested on its own.
#include "Wounds.h"

#include <atomic>
#include <string_view>
#include <thread>
#include <utility>

namespace Paint
{
	using Wounds::Vec;

	// From a mesh's own space to that of the game's bodies, which hang below their origin
	struct Frame
	{
		std::array<float, 9> turn{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
		Vec                  move;

		Vec operator()(const Vec& v) const
		{
			return { turn[0] * v.x + turn[1] * v.y + turn[2] * v.z + move.x, turn[3] * v.x + turn[4] * v.y + turn[5] * v.z + move.y, turn[6] * v.x + turn[7] * v.y + turn[8] * v.z + move.z };
		}
	};

	// Where the bones of the game's bodies lie. Bodies from mods sit elsewhere in their files, but on the same bones
	struct Bone
	{
		std::string_view     name;
		std::array<float, 9> turn;  // from the bone to the body
		Vec                  move;
	};

	inline constexpr Bone kBones[]{
		{ "[Spn2]", { 1.0000f, 0.0000f, 0.0000f, 0.0000f, 0.9910f, 0.1336f, 0.0000f, -0.1336f, 0.9910f }, { 0.0003f, -4.3843f, -29.0947f } },
		{ "[Spn0]", { 1.0000f, 0.0000f, 0.0000f, 0.0000f, 0.9990f, 0.0436f, 0.0000f, -0.0436f, 0.9990f }, { 0.0003f, -3.6923f, -47.6407f } },
		{ "[Pelv]", { 1.0000f, 0.0000f, 0.0000f, 0.0000f, 1.0000f, 0.0000f, 0.0000f, 0.0000f, 1.0000f }, { 0.0003f, 1.5475f, -51.4323f } },
		{ "[LHnd]", { -0.1747f, -0.9354f, -0.3073f, -0.8946f, 0.0205f, 0.4463f, -0.4112f, 0.3529f, -0.8405f }, { -28.9355f, 3.3334f, -47.5557f } },
		{ "[RHnd]", { -0.1747f, 0.9354f, 0.3073f, 0.8945f, 0.0204f, 0.4466f, 0.4115f, 0.3529f, -0.8403f }, { 28.9361f, 3.3380f, -47.5534f } },
		{ "[LClf]", { -0.9948f, -0.0387f, -0.0937f, -0.0227f, 0.9858f, -0.1661f, 0.0988f, -0.1631f, -0.9816f }, { -10.1225f, 0.2359f, -86.8300f } },
		{ "[RClf]", { -0.9949f, 0.0387f, 0.0937f, 0.0227f, 0.9859f, -0.1661f, -0.0988f, -0.1631f, -0.9817f }, { 10.1219f, 0.2363f, -86.8301f } },
		{ "[Head]", { 0.9999f, 0.0106f, -0.0012f, -0.0106f, 0.9999f, 0.0010f, 0.0012f, -0.0009f, 1.0000f }, { 0.0000f, 0.0000f, 0.0000f } },
		{ "[LLar]", { -0.9073f, 0.1058f, -0.4069f, -0.0874f, 0.8992f, 0.4287f, 0.4113f, 0.4246f, -0.8066f }, { -22.4061f, -3.5466f, -34.6125f } },
		{ "[RLar]", { -0.9073f, -0.1058f, 0.4069f, 0.0875f, 0.8990f, 0.4290f, -0.4112f, 0.4249f, -0.8065f }, { 22.4067f, -3.5465f, -34.6125f } }
	};

	// a_turn, a_scale, a_move: from the mesh to that bone
	inline Frame FrameOf(const Bone& a_bone, const std::array<float, 9>& a_turn, float a_scale, const Vec& a_move)
	{
		Frame frame;
		for (int i = 0; i < 3; ++i) {
			for (int j = 0; j < 3; ++j) {
				frame.turn[i * 3 + j] = (a_bone.turn[i * 3] * a_turn[j] + a_bone.turn[i * 3 + 1] * a_turn[3 + j] + a_bone.turn[i * 3 + 2] * a_turn[6 + j]) * a_scale;
			}
		}
		frame.move = Frame{ a_bone.turn, a_bone.move }(a_move);
		return frame;
	}

	inline float Smooth(float a, float b, float x)
	{
		x = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
		return x * x * (3 - 2 * x);
	}

	// The head doesn't swell, and the edge of the neck hangs on the spine as the chest does. So by place: none of it where the two
	// meet, and all of it from the shoulders down
	inline float SwellAt(const Vec& a_place)
	{
		const Vec v = a_place - Vec{ 0.0f, 0.7f, -8.3f };
		return Smooth(7.5f, 17.0f, std::sqrt(v.dot(v)));
	}

	inline float Corner(int x, int y, int z, std::uint32_t a_seed)
	{
		std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u + static_cast<std::uint32_t>(z) * 2147483647u + a_seed * 1274126177u;
		h = (h ^ h >> 13) * 1274126177u;
		h = (h ^ h >> 15) * 2246822519u;
		return static_cast<float>((h ^ h >> 16) & 0xFFFFFF) / 16777215.0f;
	}

	inline float Noise(const Vec& p, std::uint32_t a_seed)
	{
		const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
		const int   x = static_cast<int>(fx), y = static_cast<int>(fy), z = static_cast<int>(fz);
		const auto  ease = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
		const float u = ease(p.x - fx), v = ease(p.y - fy), w = ease(p.z - fz);
		const auto  line = [&](int j, int k) { const float a = Corner(x, y + j, z + k, a_seed); return a + (Corner(x + 1, y + j, z + k, a_seed) - a) * u; };
		const auto  face = [&](int k) { const float a = line(0, k); return a + (line(1, k) - a) * v; };
		const float a = face(0);
		return a + (face(1) - a) * w;
	}

	// Clouds, 0 to 1, with most of it around the middle. a_cell: how far apart the largest lumps are
	inline float Clouds(const Vec& p, float a_cell, int a_octaves, std::uint32_t a_seed)
	{
		float sum = 0, size = 0.5f, all = 0, cell = 1 / a_cell;
		for (int i = 0; i < a_octaves; ++i) {
			sum += size * Noise(p * cell + Vec{ i * 17.3f, i * 31.7f, i * 11.9f }, a_seed + i);
			all += size;
			size *= 0.55f;
			cell *= 2.03f;
		}
		return std::clamp(0.5f + (sum / all - 0.5f) * 1.35f, 0.0f, 1.0f);
	}

	inline float Raw(const Vec& p)
	{
		const Vec q = p + Vec{ Clouds(p, 10, 3, 901) - 0.5f, Clouds(p, 10, 3, 911) - 0.5f, Clouds(p, 10, 3, 921) - 0.5f } * 7.0f;
		return Clouds(q, 13, 5, 101) * 0.62f + Clouds(q, 17, 2, 131) * 0.38f;
	}

	// How far gone a spot is, as the share of all skin that is less far gone. The paint and the holes both come from this
	inline float Depth(const Vec& p)
	{
		static const auto table = [] {
			std::vector<float> all;
			std::uint32_t      n = 1;
			const auto         next = [&] { n = n * 1664525u + 1013904223u; return static_cast<float>(n >> 8) / 16777216.0f * 4000.0f - 2000.0f; };
			for (int i = 0; i < 24000; ++i) {
				const float x = next(), y = next();
				all.push_back(Raw({ x, y, next() }));
			}
			std::ranges::sort(all);
			std::array<float, 257> marks{};
			for (std::size_t i = 0; i < marks.size(); ++i) {
				marks[i] = all[(std::min)(all.size() - 1, i * all.size() / 256)];
			}
			return marks;
		}();
		const float v = Raw(p);
		const auto  it = std::ranges::upper_bound(table, v);
		if (it == table.begin()) {
			return 0.0f;
		}
		if (it == table.end()) {
			return 1.0f;
		}
		const float low = *(it - 1);
		return (static_cast<float>(it - table.begin() - 1) + (v - low) / (std::max)(1e-6f, *it - low)) / 256.0f;
	}

	enum Kind
	{
		kPale,
		kBloat,
		kRot,
		kDry
	};

	// The place in the pattern: bodies differ by where they lie in it
	inline Vec Shift(int a_pattern)
	{
		return Vec{ 137.0f, 61.3f, -219.7f } * static_cast<float>(a_pattern);
	}

	struct Spot
	{
		float grey = 0;   // a place on the strip of colors that goes with each kind
		float alpha = 0;
	};

	inline Spot At(Kind a_kind, const Vec& a_place, float a_size, int a_pattern)
	{
		const Vec   p = a_place * (1 / a_size) + Shift(a_pattern);
		const auto  mix = [](float a, float b, float t) { return a + (b - a) * t; };
		const float f = Clouds(p, 1.1f, 2, 301);
		const float b = Clouds(p, 22, 4, 311);
		const float m = Clouds(p, 8, 4, 321);
		const auto  ridge = [&](const Vec& q, float a_cell, int a_octaves, std::uint32_t a_seed) { return std::fabs(Clouds(q, a_cell, a_octaves, a_seed) - 0.5f); };
		Spot        s;
		if (a_kind == kPale) {
			s.grey = 0.92f - 0.75f * Smooth(0.55f, 0.75f, b) + 0.12f * (f - 0.5f);
			s.alpha = 0.75f + 0.25f * (m - 0.5f);
		} else if (a_kind == kBloat) {
			// The belly first, seen from the front. The rest here and there
			const float x = a_place.x / 13.0f, y = (a_place.y - 11.0f) / 9.0f, z = (a_place.z + 47.0f) / 13.0f;
			const float belly = std::exp(-(x * x + y * y + z * z) * 0.8f);
			const float green = std::clamp(1.15f * belly * (0.7f + 0.6f * m) + 0.6f * Smooth(0.52f, 0.76f, b), 0.0f, 1.0f);
			const Vec   q = p + Vec{ Clouds(p, 5, 3, 331) - 0.5f, Clouds(p, 5, 3, 341) - 0.5f, Clouds(p, 5, 3, 351) - 0.5f } * 4.0f;
			const float on = Smooth(0.46f, 0.62f, Clouds(p, 10, 2, 361));
			const float vein = (std::max)((1 - Smooth(0.0f, 0.022f, ridge(q, 13, 3, 371))) * on, 0.7f * (1 - Smooth(0.0f, 0.026f, ridge(q, 7, 3, 381))) * Smooth(0.5f, 0.66f, Clouds(p, 9, 2, 391)));
			s.grey = mix(mix(0.90f + 0.22f * (m - 0.5f) + 0.08f * (f - 0.5f), 0.50f + 0.20f * (m - 0.5f), 0.85f * green), 0.24f, 0.42f * vein);
			s.alpha = 0.55f + 0.30f * green + 0.12f * vein;
		} else {
			const float w = Clouds(p, 1.7f, 3, 401);
			const float e = Depth(p) + 0.10f * (Clouds(p, 3, 3, 411) - 0.5f);
			if (a_kind == kRot) {
				s.grey = mix(0.83f + 0.30f * (b - 0.5f) + 0.10f * (f - 0.5f), 0.60f + 0.12f * (f - 0.5f), 0.75f * Smooth(0.47f, 0.68f, m));
				s.alpha = 0.64f + 0.16f * Smooth(0.45f, 0.65f, m);
				const float near_ = Smooth(0.62f, 0.90f, e);
				const float open = Smooth(0.90f, 0.95f, e);
				s.grey = mix(mix(mix(s.grey, 0.50f + 0.10f * (w - 0.5f), near_), 0.30f + 0.34f * (w - 0.5f) + 0.16f * (f - 0.5f), open), 0.12f + 0.24f * (w - 0.5f), Smooth(0.95f, 0.985f, e));
				s.alpha = mix(mix(s.alpha, 0.93f, near_), 1.0f, open);
			} else {
				const Vec   q = p + Vec{ w - 0.5f, m - 0.5f, f - 0.5f } * 3.0f;
				const float fold = 1 - Smooth(0.0f, 0.13f, (std::min)(ridge(q, 5, 3, 421) * 1.6f, ridge(q, 2.6f, 2, 431) * 2.2f));
				s.grey = mix(0.66f + 0.30f * (b - 0.5f) + 0.10f * (f - 0.5f), 0.30f, 0.5f * fold);
				s.alpha = 0.74f + 0.10f * (b - 0.5f) + 0.18f * fold;
				const float rim = Smooth(0.78f, 0.90f, e);
				s.grey = mix(mix(s.grey, 0.30f, 0.8f * rim), 0.10f + 0.08f * (f - 0.5f), Smooth(0.90f, 0.95f, e));
				s.alpha = mix(s.alpha, 0.96f, rim);
			}
		}
		s.grey = std::clamp(s.grey, 0.0f, 1.0f);
		s.alpha = std::clamp(s.alpha, 0.0f, 1.0f);
		return s;
	}

	struct Mesh
	{
		std::vector<Vec>                  places;  // in the space of the game's bodies
		std::vector<std::array<float, 2>> uvs;
		std::vector<std::uint16_t>        triangles;
	};

	struct Picture
	{
		int                                    side = 0;
		std::vector<std::vector<std::uint8_t>> levels;  // BC3, each half the size of the one before
		std::vector<Spot>                      raw;     // only kept for tests
	};

	// Rows of a picture, several threads at once. Each of the others first calls a_begin
	template <class F>
	void Rows(int a_count, void (*a_begin)(), const F& a_row)
	{
		std::atomic<int> next = 0;
		const auto       work = [&] {
			for (int row; (row = next++) < a_count;) {
				a_row(row);
			}
		};
		std::vector<std::jthread> others;
		for (int i = a_count < 64 ? 1 : std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 6); i > 1; --i) {
			try {
				others.emplace_back([&] {
					if (a_begin) {
						a_begin();
					}
					work();
				});
			} catch (...) {
				break;  // then those there are do it all
			}
		}
		work();
	}

	// Four by four spots in 16 bytes: grey in the colors, and alpha
	inline void Pack(const Spot* a_from, int a_side, std::vector<std::uint8_t>& a_out, void (*a_begin)() = nullptr)
	{
		const int blocks = (std::max)(1, a_side / 4);
		a_out.resize(static_cast<std::size_t>(blocks) * blocks * 16);
		Rows(blocks, a_begin, [&](int by) {
			for (int bx = 0; bx < blocks; ++bx) {
				int grey[16], alpha[16], g0 = 0, g1 = 255, a0 = 0, a1 = 255;
				for (int i = 0; i < 16; ++i) {
					const auto& s = a_from[(std::min)(a_side - 1, by * 4 + i / 4) * a_side + (std::min)(a_side - 1, bx * 4 + i % 4)];
					grey[i] = static_cast<int>(s.grey * 255 + 0.5f);
					alpha[i] = static_cast<int>(s.alpha * 255 + 0.5f);
					g0 = (std::max)(g0, grey[i]);
					g1 = (std::min)(g1, grey[i]);
					a0 = (std::max)(a0, alpha[i]);
					a1 = (std::min)(a1, alpha[i]);
				}
				const auto    out = a_out.data() + (static_cast<std::size_t>(by) * blocks + bx) * 16;
				std::uint64_t bits = 0;
				for (int i = 0; i < 16 && a0 > a1; ++i) {
					const int step = ((a0 - alpha[i]) * 14 + (a0 - a1)) / (2 * (a0 - a1));  // 0 = the highest, 7 = the lowest
					bits |= static_cast<std::uint64_t>(step == 0 ? 0 : step == 7 ? 1 : step + 1) << (3 * i);
				}
				out[0] = static_cast<std::uint8_t>(a0);
				out[1] = static_cast<std::uint8_t>(a1);
				std::memcpy(out + 2, &bits, 6);
				const auto pack = [](int g) { const int five = (g * 31 + 127) / 255; return static_cast<std::uint16_t>(five << 11 | (g * 63 + 127) / 255 << 5 | five); };
				const std::uint16_t c0 = pack(g0), c1 = pack(g1);
				const int     h0 = (c0 >> 11) * 255 / 31, h1 = (c1 >> 11) * 255 / 31;  // the game reads the red
				std::uint32_t picks = 0;
				for (int i = 0; i < 16 && h0 > h1; ++i) {
					const int step = std::clamp(((h0 - grey[i]) * 6 + (h0 - h1)) / (2 * (h0 - h1)), 0, 3);
					picks |= static_cast<std::uint32_t>(step == 0 ? 0 : step == 3 ? 1 : step + 1) << (2 * i);
				}
				std::memcpy(out + 8, &c0, 2);
				std::memcpy(out + 10, &c1, 2);
				std::memcpy(out + 12, &picks, 4);
			}
		});
	}

	// By several threads: taking the armor off a rotten body shows skin that is not painted yet
	inline Picture Draw(const Mesh& a_mesh, Kind a_kind, float a_size, int a_pattern, bool a_keep = false, void (*a_begin)() = nullptr)
	{
		float area = 0;
		for (std::size_t i = 0; i + 2 < a_mesh.triangles.size(); i += 3) {
			const auto& a = a_mesh.places[a_mesh.triangles[i]];
			const auto  n = (a_mesh.places[a_mesh.triangles[i + 1]] - a).cross(a_mesh.places[a_mesh.triangles[i + 2]] - a);
			area += std::sqrt(n.dot(n)) * 0.5f;
		}
		Picture picture;
		// Early on there is little to see, and after a battle there can be many such bodies
		const int side = picture.side = (area > 4000.0f ? 1024 : 512) / (a_kind == kPale ? 2 : 1);
		std::vector<Spot>         spots(static_cast<std::size_t>(side) * side);
		std::vector<std::uint8_t> done(spots.size(), std::uint8_t{ 0 });
		std::vector<Vec>          where(spots.size());
		float                     grey = 0, alpha = 0;
		std::size_t               count = 0;
		for (std::size_t i = 0; i + 2 < a_mesh.triangles.size(); i += 3) {
			const std::uint16_t v[3]{ a_mesh.triangles[i], a_mesh.triangles[i + 1], a_mesh.triangles[i + 2] };
			float               x[3], y[3];
			// The texture repeats: into its first tile, the triangle in one piece
			const float u0 = std::floor((a_mesh.uvs[v[0]][0] + a_mesh.uvs[v[1]][0] + a_mesh.uvs[v[2]][0]) / 3);
			const float v0 = std::floor((a_mesh.uvs[v[0]][1] + a_mesh.uvs[v[1]][1] + a_mesh.uvs[v[2]][1]) / 3);
			for (int k = 0; k < 3; ++k) {
				x[k] = (a_mesh.uvs[v[k]][0] - u0) * side - 0.5f;
				y[k] = (a_mesh.uvs[v[k]][1] - v0) * side - 0.5f;
			}
			const float whole = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
			const auto [lx, hx] = std::minmax({ x[0], x[1], x[2] });
			const auto [ly, hy] = std::minmax({ y[0], y[1], y[2] });
			if (std::fabs(whole) < 1e-6f || hx - lx > side || hy - ly > side) {
				continue;
			}
			for (int py = (std::max)(0, static_cast<int>(std::ceil(ly))); py <= (std::min)(side - 1, static_cast<int>(std::floor(hy))); ++py) {
				for (int px = (std::max)(0, static_cast<int>(std::ceil(lx))); px <= (std::min)(side - 1, static_cast<int>(std::floor(hx))); ++px) {
					const float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / whole;
					const float b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / whole;
					const float c = 1 - a - b;
					const auto  at = static_cast<std::size_t>(py) * side + px;
					if (a < -1e-4f || b < -1e-4f || c < -1e-4f || done[at]) {
						continue;
					}
					where[at] = a_mesh.places[v[0]] * a + a_mesh.places[v[1]] * b + a_mesh.places[v[2]] * c;
					done[at] = 1;
					++count;
				}
			}
		}
		if (!count) {
			return {};
		}
		Rows(side, a_begin, [&](int a_row) {
			for (auto at = static_cast<std::size_t>(a_row) * side; at < static_cast<std::size_t>(a_row + 1) * side; ++at) {
				if (done[at]) {
					spots[at] = At(a_kind, where[at], a_size, a_pattern);
				}
			}
		});
		for (std::size_t i = 0; i < spots.size(); ++i) {
			if (done[i]) {
				grey += spots[i].grey;
				alpha += spots[i].alpha;
			}
		}
		// Past the edges of each piece the color goes on, or the smaller versions of the picture would bring in what lies between
		static constexpr std::pair<int, int> around[]{ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 } };
		std::vector<std::size_t> edge, near_;  // those of the last ring, and those next to it
		std::vector<std::uint8_t> asked(spots.size(), std::uint8_t{ 0 });
		const auto ask = [&](std::size_t a_at) {
			const int px = static_cast<int>(a_at % side), py = static_cast<int>(a_at / side);
			for (const auto& [dx, dy] : around) {
				const int  qx = px + dx, qy = py + dy;
				const auto to = static_cast<std::size_t>(qy) * side + qx;
				if (qx >= 0 && qy >= 0 && qx < side && qy < side && !done[to] && !std::exchange(asked[to], std::uint8_t{ 1 })) {
					near_.push_back(to);
				}
			}
		};
		for (std::size_t i = 0; i < done.size(); ++i) {
			if (done[i]) {
				ask(i);
			}
		}
		for (std::uint8_t ring = 2; ring < 14; ++ring) {
			edge.clear();
			{
				for (const auto at : near_) {
					const int px = static_cast<int>(at % side), py = static_cast<int>(at / side);
					Spot sum;
					int  n = 0;
					for (const auto& [dx, dy] : around) {
						const int qx = px + dx, qy = py + dy;
						if (qx < 0 || qy < 0 || qx >= side || qy >= side) {
							continue;
						}
						const auto from = static_cast<std::size_t>(qy) * side + qx;
						if (done[from] && done[from] < ring) {
							sum.grey += spots[from].grey;
							sum.alpha += spots[from].alpha;
							++n;
						}
					}
					if (n) {
						spots[at] = { sum.grey / n, sum.alpha / n };
						edge.push_back(at);
					}
				}
			}
			for (const auto at : edge) {
				done[at] = ring;
			}
			near_.clear();
			for (const auto at : edge) {
				ask(at);
			}
		}
		for (std::size_t i = 0; i < spots.size(); ++i) {
			if (!done[i]) {
				spots[i] = { grey / count, alpha / count };
			}
		}
		if (a_keep) {
			picture.raw = spots;
		}
		for (int n = side;; n /= 2) {
			Pack(spots.data(), n, picture.levels.emplace_back(), a_begin);
			if (n == 1) {
				break;
			}
			const int         h = n / 2;
			std::vector<Spot> half(static_cast<std::size_t>(h) * h);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < h; ++x) {
					const auto a = spots[(2 * y) * n + 2 * x], b = spots[(2 * y) * n + 2 * x + 1], c = spots[(2 * y + 1) * n + 2 * x], d = spots[(2 * y + 1) * n + 2 * x + 1];
					half[y * h + x] = { (a.grey + b.grey + c.grey + d.grey) / 4, (a.alpha + b.alpha + c.alpha + d.alpha) / 4 };
				}
			}
			spots = std::move(half);
		}
		return picture;
	}
}
