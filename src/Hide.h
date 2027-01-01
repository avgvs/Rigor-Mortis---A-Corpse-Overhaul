#pragma once
// Which parts of a skeleton lie under clothes. What nobody can see is left out, so that it can't come through either. Clothes bring
// the skin that shows between them, and bones under that skin stay. No game types here, so that it can be tested on its own.
#include "Wounds.h"

namespace Hide
{
	using Wounds::Vec;

	struct Mesh
	{
		std::vector<Vec>                          points;
		std::vector<std::array<std::uint32_t, 3>> triangles;
	};

	inline void Add(Mesh& a_to, const Mesh& a_from)
	{
		const auto first = static_cast<std::uint32_t>(a_to.points.size());
		a_to.points.insert(a_to.points.end(), a_from.points.begin(), a_from.points.end());
		for (const auto& [a, b, c] : a_from.triangles) {
			a_to.triangles.push_back({ a + first, b + first, c + first });
		}
	}

	struct Near
	{
		float distance = 1e9f;
		bool  outside = false;  // on the side the surface faces
		bool  border = false;   // at an open end
		Vec   way;              // from it to the place, one long
	};

	// Triangles sorted into boxes, to find those near a place or along a line
	class Surface
	{
	public:
		Surface(const Mesh& a_mesh, const std::vector<bool>* a_leave, Vec a_low, Vec a_high) :
			low(a_low)
		{
			for (int i = 0; i < 3; ++i) {
				size[i] = (std::clamp)(static_cast<int>((Of(a_high, i) - Of(a_low, i)) / kCell) + 1, 1, 64);
			}
			cells.resize(static_cast<std::size_t>(size[0]) * size[1] * size[2]);
			// Points at the same place are one, as meshes are split along the seams of their pictures
			std::map<std::array<int, 3>, std::uint32_t> places;
			std::vector<std::uint32_t>                  same;
			same.reserve(a_mesh.points.size());
			for (const auto& p : a_mesh.points) {
				const std::array at{ static_cast<int>(std::lround(p.x * 20)), static_cast<int>(std::lround(p.y * 20)), static_cast<int>(std::lround(p.z * 20)) };
				same.push_back(places.try_emplace(at, static_cast<std::uint32_t>(places.size())).first->second);
			}
			std::unordered_map<std::uint64_t, int> edges;
			const auto                             edge = [&](std::uint32_t a_a, std::uint32_t a_b) {
                const std::uint64_t a = same[a_a], b = same[a_b];
                return (std::min)(a, b) << 32 | (std::max)(a, b);
			};
			for (const auto& t : a_mesh.triangles) {
				for (int i = 0; i < 3; ++i) {
					++edges[edge(t[i], t[(i + 1) % 3])];
				}
			}
			for (std::size_t n = 0; n < a_mesh.triangles.size(); ++n) {
				const auto& t = a_mesh.triangles[n];
				if (a_leave && (*a_leave)[n]) {
					continue;
				}
				Face       face{ a_mesh.points[t[0]], a_mesh.points[t[1]], a_mesh.points[t[2]] };
				const auto across = (face.b - face.a).cross(face.c - face.a);
				const auto length = std::sqrt(across.dot(across));
				if (!(length > 1e-6f)) {
					continue;
				}
				face.normal = across * (1.0f / length);
				for (int i = 0; i < 3; ++i) {
					face.border = face.border || edges[edge(t[i], t[(i + 1) % 3])] == 1;
				}
				int from[3], to[3];
				bool in = true;
				for (int i = 0; i < 3; ++i) {
					const float least = (std::min)({ Of(face.a, i), Of(face.b, i), Of(face.c, i) }), most = (std::max)({ Of(face.a, i), Of(face.b, i), Of(face.c, i) });
					from[i] = Cell(least, i);
					to[i] = Cell(most, i);
					in = in && to[i] >= 0 && from[i] < size[i];
					from[i] = (std::max)(from[i], 0);
					to[i] = (std::min)(to[i], size[i] - 1);
				}
				if (!in) {
					continue;
				}
				const auto index = static_cast<std::uint32_t>(faces.size());
				faces.push_back(face);
				for (int z = from[2]; z <= to[2]; ++z) {
					for (int y = from[1]; y <= to[1]; ++y) {
						for (int x = from[0]; x <= to[0]; ++x) {
							cells[At(x, y, z)].push_back(index);
						}
					}
				}
			}
		}

		[[nodiscard]] bool Empty() const { return faces.empty(); }

		[[nodiscard]] Near Nearest(const Vec& a_from, float a_most) const
		{
			Near  best;
			float facing = -1.0f;
			int   from[3], to[3];
			for (int i = 0; i < 3; ++i) {
				from[i] = (std::max)(Cell(Of(a_from, i) - a_most, i), 0);
				to[i] = (std::min)(Cell(Of(a_from, i) + a_most, i), size[i] - 1);
			}
			for (int z = from[2]; z <= to[2]; ++z) {
				for (int y = from[1]; y <= to[1]; ++y) {
					for (int x = from[0]; x <= to[0]; ++x) {
						for (const auto index : cells[At(x, y, z)]) {
							const auto& face = faces[index];
							const auto  off = a_from - Closest(face, a_from);
							const float distance = std::sqrt(off.dot(off));
							if (distance > a_most || distance > best.distance + 1e-4f) {
								continue;
							}
							// At an edge two faces are equally near. The one that looks at the place more directly knows which side it is on
							const float side = off.dot(face.normal), straight = std::fabs(side);
							if (distance < best.distance - 1e-4f || straight > facing) {
								best = { distance, side > 0.0f, face.border, distance > 1e-4f ? off * (1.0f / distance) : face.normal };
								facing = straight;
							}
						}
					}
				}
			}
			return best;
		}

		// How far along a line the first one is. 1e9: none
		[[nodiscard]] float Hit(const Vec& a_from, const Vec& a_way, float a_most) const
		{
			float best = 1e9f;
			int   at[3], step[3];
			float next[3], each[3];
			for (int i = 0; i < 3; ++i) {
				at[i] = Cell(Of(a_from, i), i);
				if (at[i] < 0 || at[i] >= size[i]) {
					return best;
				}
				const float way = Of(a_way, i);
				step[i] = way > 0 ? 1 : -1;
				each[i] = std::fabs(way) > 1e-6f ? kCell / std::fabs(way) : 1e9f;
				const float edge = Of(low, i) + (at[i] + (way > 0 ? 1 : 0)) * kCell;
				next[i] = std::fabs(way) > 1e-6f ? (edge - Of(a_from, i)) / way : 1e9f;
			}
			for (float gone = 0.0f; gone <= a_most;) {
				for (const auto index : cells[At(at[0], at[1], at[2])]) {
					best = (std::min)(best, Through(faces[index], a_from, a_way));
				}
				const int i = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
				if (best <= next[i]) {
					break;
				}
				gone = next[i];
				next[i] += each[i];
				at[i] += step[i];
				if (at[i] < 0 || at[i] >= size[i]) {
					break;
				}
			}
			return best <= a_most ? best : 1e9f;
		}

	private:
		struct Face
		{
			Vec  a, b, c;
			Vec  normal;
			bool border = false;
		};

		static constexpr float kCell = 4.0f;

		static float Of(const Vec& a_vec, int a_axis) { return a_axis == 0 ? a_vec.x : a_axis == 1 ? a_vec.y : a_vec.z; }
		int          Cell(float a_value, int a_axis) const { return static_cast<int>(std::floor((a_value - Of(low, a_axis)) / kCell)); }
		std::size_t  At(int x, int y, int z) const { return (static_cast<std::size_t>(z) * size[1] + y) * size[0] + x; }

		static Vec Closest(const Face& f, const Vec& p)
		{
			const auto  ab = f.b - f.a, ac = f.c - f.a, ap = p - f.a;
			const float d1 = ab.dot(ap), d2 = ac.dot(ap);
			if (d1 <= 0 && d2 <= 0) {
				return f.a;
			}
			const auto  bp = p - f.b;
			const float d3 = ab.dot(bp), d4 = ac.dot(bp);
			if (d3 >= 0 && d4 <= d3) {
				return f.b;
			}
			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0 && d1 >= 0 && d3 <= 0) {
				return f.a + ab * (d1 / (d1 - d3));
			}
			const auto  cp = p - f.c;
			const float d5 = ab.dot(cp), d6 = ac.dot(cp);
			if (d6 >= 0 && d5 <= d6) {
				return f.c;
			}
			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0 && d2 >= 0 && d6 <= 0) {
				return f.a + ac * (d2 / (d2 - d6));
			}
			const float va = d3 * d6 - d5 * d4;
			if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
				return f.b + (f.c - f.b) * ((d4 - d3) / (d4 - d3 + d5 - d6));
			}
			const float all = 1.0f / (va + vb + vc);
			return f.a + ab * (vb * all) + ac * (vc * all);
		}

		static float Through(const Face& f, const Vec& a_from, const Vec& a_way)
		{
			const auto  ab = f.b - f.a, ac = f.c - f.a, h = a_way.cross(ac);
			const float flat = ab.dot(h);
			if (std::fabs(flat) < 1e-9f) {
				return 1e9f;
			}
			const auto  s = a_from - f.a;
			const float u = s.dot(h) / flat;
			const auto  q = s.cross(ab);
			const float v = a_way.dot(q) / flat;
			const float t = ac.dot(q) / flat;
			return u < 0 || v < 0 || u + v > 1 || t <= 1e-4f ? 1e9f : t;
		}

		Vec                                     low;
		int                                     size[3]{};
		std::vector<Face>                       faces;
		std::vector<std::vector<std::uint32_t>> cells;
	};

	// Which way a mesh faces at each of its points
	inline std::vector<Vec> Normals(const Mesh& a_mesh)
	{
		std::map<std::array<int, 3>, Vec> places;  // the same on both sides of a seam
		const auto                        at = [&](std::uint32_t a_point) -> Vec& {
            const auto& p = a_mesh.points[a_point];
            return places[{ static_cast<int>(std::lround(p.x * 100)), static_cast<int>(std::lround(p.y * 100)), static_cast<int>(std::lround(p.z * 100)) }];
		};
		for (const auto& [a, b, c] : a_mesh.triangles) {
			const auto across = (a_mesh.points[b] - a_mesh.points[a]).cross(a_mesh.points[c] - a_mesh.points[a]);
			for (const auto i : { a, b, c }) {
				auto& normal = at(i);
				normal = normal + across;
			}
		}
		std::vector<Vec> result;
		result.reserve(a_mesh.points.size());
		for (std::uint32_t i = 0; i < a_mesh.points.size(); ++i) {
			const auto normal = at(i);
			const auto length = std::sqrt(normal.dot(normal));
			result.push_back(length > 1e-9f ? normal * (1.0f / length) : Vec{});
		}
		return result;
	}

	enum State : std::uint8_t
	{
		kSeen,
		kUnder,
		kThrough  // it would come out of the clothes
	};

	// The same body and clothes with its joints bent
	struct Pose
	{
		std::vector<Vec>                  points;
		std::vector<std::array<float, 9>> turns;  // how each of them has turned
		Mesh                              cloth;
	};

	// For each point of the skeleton. All of it standing upright in the same space. a_keep: points that always stay, as the neck does.
	// a_limb: 1 and 2 for forearms, shins, hands and feet, which come out of sleeves and trouser legs, 4 for the hips. 8 more for flesh,
	// which fills the clothes and is never left further in than it can be seen. 16 more for everything from the hips down, 32 more
	// for the long bones of arms and legs, 64 more for fingers. The long bones may be pushed in a little, to keep the knees and elbows: a_moves says by how much.
	// a_boots: something is worn on the feet, which hides them, as the game does with those of the living
	inline std::vector<std::uint8_t> Find(const Mesh& a_skeleton, const std::vector<std::uint8_t>& a_keep, const std::vector<std::uint8_t>& a_limb, const Mesh& a_cloth, const Mesh& a_skin, const std::vector<Pose>& a_poses = {}, std::vector<Vec>* a_moves = nullptr, bool a_boots = false)
	{
		constexpr float kReach = 6.0f;   // how far out of the clothes bones are looked for
		constexpr float kFar = 200.0f;   // as long as a body
		constexpr float kShows = 2.0f;   // under bare skin, and a bit past its edge
		constexpr float kSame = 0.3f;    // how much a bone that comes through faces away from the cloth
		constexpr float kHip = 5.0f;  // the same where the legs begin: the cloth folds most there
		constexpr float kBeyond = 60.0f;  // behind an open end one sees this much further than what can be looked at straight
		constexpr int   kEnd = 60;       // so many points of hands and feet make an open end, and not just a gap in the armor
		constexpr float kThick = 4.5f;   // how far it can come through
		constexpr int   kWays = 160;     // so many, as one can look far up a sleeve or a trouser leg
		constexpr int   kWide = 16;      // with more than these it is in plain sight, as under a skirt
		constexpr float kFold = 12.0f;
		constexpr float kDeep = 1.0f;    // so far inside the clothes the ribs don't come through
		constexpr float kPush = 5.0f;    // a joint that would come out goes in by this much at most
		constexpr int   kRounds = 8;
		constexpr float kNear = 0.6f;    // so close under the cloth of a bent joint it still shows
		constexpr float kRoom = 1.5f;    // an elbow goes in so far, as arms also twist, and sleeves are tight
		constexpr float kWhole = 0.75f;  // with so much of a hand or foot hidden, it is in a glove or boot
		constexpr int   kOpen = 2;       // with more free ways out than these it can be seen from outside
		const auto&               a_bones = a_skeleton.points;
		std::vector<std::uint8_t> result(a_bones.size(), kSeen);
		if (a_bones.empty() || a_cloth.triangles.empty()) {
			return result;
		}
		Vec low = a_bones[0], high = a_bones[0];
		for (const auto& p : a_bones) {
			low = { (std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z) };
			high = { (std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z) };
		}
		const Vec     room{ 20, 20, 20 };
		low = low - room;
		high = high + room;
		const auto    normals = Normals(a_skeleton);
		const Surface cloth(a_cloth, nullptr, low, high);
		// Skin with cloth right over it doesn't show: some armor brings the whole body along
		std::vector<bool> covered;
		covered.reserve(a_skin.triangles.size());
		for (const auto& t : a_skin.triangles) {
			const auto a = a_skin.points[t[0]], b = a_skin.points[t[1]], c = a_skin.points[t[2]];
			const auto across = (b - a).cross(c - a);
			const auto length = std::sqrt(across.dot(across));
			covered.push_back(!(length > 1e-6f) || cloth.Hit((a + b + c) * (1.0f / 3.0f), across * (1.0f / length), 3.0f) < 1e8f);
		}
		const Surface    skin(a_skin, &covered, low, high);
		std::vector<Surface> bent;
		for (const auto& pose : a_poses) {
			Vec from = pose.points[0], to = pose.points[0];
			for (const auto& p : pose.points) {
				from = { (std::min)(from.x, p.x), (std::min)(from.y, p.y), (std::min)(from.z, p.z) };
				to = { (std::max)(to.x, p.x), (std::max)(to.y, p.y), (std::max)(to.z, p.z) };
			}
			bent.emplace_back(pose.cloth, nullptr, from - room, to + room);
		}
		// Whether it comes out of the clothes when the knees and elbows bend
		const auto pokes = [&](std::size_t a_number) {
			for (std::size_t n = 0; n < bent.size(); ++n) {
				const auto over = bent[n].Nearest(a_poses[n].points[a_number], kReach);
				if (over.distance <= kReach && (over.outside || over.distance < kNear)) {
					return true;
				}
			}
			return false;
		};
		std::vector<Vec> ways;
		for (int i = 0; i < kWays; ++i) {
			// Evenly all around
			const float z = 1.0f - (2.0f * i + 1.0f) / kWays, flat = std::sqrt(1.0f - z * z), turn = 2.39996323f * i;
			ways.push_back({ flat * std::cos(turn), flat * std::sin(turn), z });
		}
		std::vector<std::uint8_t> shown(a_bones.size(), 0);  // the clothes bring skin right there
		std::vector<std::uint8_t> wrapped(a_bones.size(), 0);  // cloth all around it, but for a gap
		std::vector<std::uint8_t> loose(a_bones.size(), 0);  // 1 may be pushed in
		std::vector<std::size_t> behind;  // could stay if there is an opening to look into
		std::vector<std::size_t> ends;    // what shows of the hands and feet
		for (std::size_t i = 0; i < a_bones.size(); ++i) {
			if (a_keep[i]) {
				continue;
			}
			const auto& p = a_bones[i];
			const auto  over = cloth.Nearest(p, kReach);
			const bool close = over.distance <= kReach;
			const auto bare = skin.Nearest(p, kReach);
			if (bare.distance < kShows || (close && bare.distance < over.distance + 0.5f)) {
				shown[i] = 1;
				continue;
			}
			if (close && over.outside) {
				// What comes through has the cloth right behind it. A hand or foot past the end of a sleeve or trouser leg doesn't, even
				// if the end is closed
				const bool same = over.distance < kThick && over.way.dot(normals[i]) > kSame;
				if (over.border ? same && over.distance < 1.0f : same || !(a_limb[i] & 35) || cloth.Hit(p, normals[i] * -1.0f, kThick) < 1e8f) {
					result[i] = kThrough;
					if (!over.border && over.distance < kPush && a_limb[i] & 32) {
						behind.push_back(i);
					}
					continue;
				}
			}
			int open = 0;
			for (const auto& way : ways) {
				const float stop = cloth.Hit(p, way, kFar);
				open += stop > 1e8f || skin.Hit(p, way, kFar) < stop;
				if (open > kWide) {
					break;
				}
			}
			result[i] = open > kOpen ? kSeen : kUnder;
			wrapped[i] = open <= kWide;
			if (result[i] == kSeen && open <= kWide && close && !over.outside && (a_limb[i] & 3) != 2) {
				if (!(a_limb[i] & 32)) {
					result[i] = pokes(i) ? kThrough : kSeen;
				} else {
					loose[i] = 1;
				}
			}
			if (result[i] == kSeen && open > kWide && close && !over.outside && a_limb[i] & 32) {
				loose[i] = 2;  // in plain sight, so it never goes, even if it can't be pushed in far enough
			}
			if (result[i] == kUnder && !(a_limb[i] & 8) && !over.outside && (a_limb[i] & 32 || over.distance > (a_limb[i] & 4 ? kHip : kDeep))) {
				behind.push_back(i);
			}
		}
		for (std::size_t i = 0; i < a_bones.size(); ++i) {
			if ((a_limb[i] & 3) && !a_keep[i] && result[i] == kSeen) {
				ends.push_back(i);
			}
		}
		// A leg shouldn't end below the knee when one looks up the trousers
		for (const auto i : behind) {
			int around = 0;
			for (std::size_t n = 0; n < ends.size() && around < kEnd; ++n) {
				// A bare hand next to the knee is no way to look up the trousers
				const auto off = a_bones[ends[n]] - a_bones[i];
				around += (a_limb[ends[n]] & 16) == (a_limb[i] & 16) && off.dot(off) < kBeyond * kBeyond;
			}
			if (around < kEnd) {
				continue;
			}
			if (a_limb[i] & 32) {
				loose[i] = 1;
				result[i] = kSeen;
			} else if (!pokes(i)) {
				result[i] = kSeen;
			}
		}
		if (a_moves) {
			a_moves->assign(a_bones.size(), Vec{});
			// Points at the same place go together
			std::map<std::array<int, 3>, int> places;
			std::vector<int>                  node(a_bones.size());
			std::vector<std::size_t>          one;
			for (std::size_t i = 0; i < a_bones.size(); ++i) {
				const auto& p = a_bones[i];
				const auto [at, isNew] = places.try_emplace({ static_cast<int>(std::lround(p.x * 100)), static_cast<int>(std::lround(p.y * 100)), static_cast<int>(std::lround(p.z * 100)) }, static_cast<int>(one.size()));
				if (isNew) {
					one.push_back(i);
				}
				node[i] = at->second;
			}
			std::vector<std::vector<int>> next(one.size());
			for (const auto& t : a_skeleton.triangles) {
				for (int k = 0; k < 3; ++k) {
					next[node[t[k]]].push_back(node[t[(k + 1) % 3]]);
					next[node[t[k]]].push_back(node[t[(k + 2) % 3]]);
				}
			}
			std::vector<Vec> by(one.size());
			// How far it is out of the clothes as they lie in one pose, and the way back in
			const auto room2 = [&](std::size_t i, int a_pose) { return a_pose >= 0 && (a_limb[i] & 48) == 32 ? kRoom : kNear; };
			const auto back = [&](int a_node, int a_pose) -> Vec {
				const auto  i = one[a_node];
				const float deep = room2(i, a_pose);
				const auto& d = by[a_node];
				Vec         at = a_bones[i] + d;
				if (a_pose >= 0) {
					const auto& m = a_poses[a_pose].turns[i];
					at = a_poses[a_pose].points[i] + Vec{ m[0] * d.x + m[1] * d.y + m[2] * d.z, m[3] * d.x + m[4] * d.y + m[5] * d.z, m[6] * d.x + m[7] * d.y + m[8] * d.z };
				}
				const auto& around = a_pose < 0 ? cloth : bent[a_pose];
				const auto  over = around.Nearest(at, kReach);
				if (over.distance > kReach || (!over.outside && over.distance >= deep)) {
					return {};
				}
				if (a_pose >= 0 && around.Hit(at + over.way * (over.outside ? 0.05f : -over.distance - 0.05f), over.way * (over.outside ? 1.0f : -1.0f), kFold) < 1e8f) {
					return {};  // in the fold behind a bent knee, with more cloth in front of it
				}
				const auto in = over.way * (over.outside ? -(over.distance + deep) : deep - over.distance);
				if (a_pose < 0) {
					return in;
				}
				const auto& m = a_poses[a_pose].turns[i];
				return { m[0] * in.x + m[3] * in.y + m[6] * in.z, m[1] * in.x + m[4] * in.y + m[7] * in.z, m[2] * in.x + m[5] * in.y + m[8] * in.z };
			};
			for (int round = 0; round < kRounds; ++round) {
				for (std::size_t n = 0; n < one.size(); ++n) {
					for (int pose = -1; loose[one[n]] && pose < static_cast<int>(a_poses.size()); ++pose) {
						by[n] = by[n] + back(static_cast<int>(n), pose);
					}
				}
				if (round + 2 >= kRounds) {
					continue;
				}
				// What is around a joint goes along, so that it keeps its shape
				auto calm = by;
				for (std::size_t n = 0; n < one.size(); ++n) {
					if (!loose[one[n]] || next[n].empty()) {
						continue;
					}
					Vec sum;
					for (const auto other : next[n]) {
						sum = sum + by[other];
					}
					calm[n] = (by[n] + sum * (1.0f / next[n].size())) * 0.5f;
				}
				by = std::move(calm);
			}
			std::vector<std::uint8_t> fails(one.size(), 0);
			for (std::size_t n = 0; n < one.size(); ++n) {
				if (const float far2 = by[n].dot(by[n]); loose[one[n]] == 2 && far2 > kPush * kPush) {
					by[n] = by[n] * (kPush / std::sqrt(far2));
				}
				fails[n] = loose[one[n]] == 1 && by[n].dot(by[n]) > kPush * kPush;
				for (int pose = -1; loose[one[n]] == 1 && !fails[n] && pose < static_cast<int>(a_poses.size()); ++pose) {
					const auto more = back(static_cast<int>(n), pose);
					const float most = room2(one[n], pose) - kNear + kNear * 1.05f;
					fails[n] = more.dot(more) > most * most;
				}
			}
			for (std::size_t i = 0; i < a_bones.size(); ++i) {
				if (fails[node[i]] && result[i] == kSeen) {
					result[i] = kThrough;
				} else if (result[i] == kSeen) {
					(*a_moves)[i] = by[node[i]];
				}
			}
		}
		// Of a hand or foot in a glove or boot nothing is left, not even what comes through the sole
		// The fingers of a glove can be bent in another way than those of the body, so the palm tells. Gloves without fingers bring their skin
		for (int side = 0; side < 4; ++side) {
			const auto is = [&](std::size_t i) { return (a_limb[i] & 3) == 2 && !a_keep[i] && (a_bones[i].x > 0) == (side & 1) && ((a_limb[i] & 16) != 0) == (side > 1); };
			int        all = 0, hidden = 0, palm = 0, inside = 0, bare = 0;
			for (std::size_t i = 0; i < a_bones.size(); ++i) {
				if (is(i)) {
					++all;
					hidden += result[i] != kSeen;
					bare += shown[i];
					if (!(a_limb[i] & 64)) {
						++palm;
						inside += result[i] != kSeen || wrapped[i];
					}
				}
			}
			const bool gone = hidden >= all * kWhole || (a_boots && side > 1 && bare < all * 0.1f) || (palm < all && palm > 0 && inside >= palm * kWhole && bare < all * 0.1f);
			for (std::size_t i = 0; gone && i < a_bones.size(); ++i) {
				if (is(i) && result[i] == kSeen) {
					result[i] = kUnder;
				}
			}
		}
		return result;
	}

	// Takes out the triangles nobody sees. Returns how many are left
	inline std::size_t Cut(std::vector<std::uint16_t>& a_numbers, const std::vector<std::uint8_t>& a_states, const std::vector<Vec>& a_points, std::size_t a_first)
	{
		constexpr int kCrumb = 12;  // a piece of fewer triangles than this, cut loose from the rest, goes too
		std::vector<std::uint16_t> left;
		left.reserve(a_numbers.size());
		for (std::size_t i = 0; i + 2 < a_numbers.size(); i += 3) {
			int under = 0;
			for (int k = 0; k < 3; ++k) {
				const auto state = a_states[a_first + a_numbers[i + k]];
				under += state == kThrough ? 2 : state == kUnder ? 1 : 0;
			}
			if (under < 2) {
				left.insert(left.end(), a_numbers.begin() + i, a_numbers.begin() + i + 3);
			}
		}
		if (left.size() < a_numbers.size()) {
			// Which piece each point belongs to. Points at the same place are one
			std::map<std::array<int, 3>, int> places;
			std::vector<int>                  up;
			const auto                        place = [&](std::uint16_t a_number) {
                const auto& p = a_points[a_first + a_number];
                const auto [at, isNew] = places.try_emplace({ static_cast<int>(std::lround(p.x * 100)), static_cast<int>(std::lround(p.y * 100)), static_cast<int>(std::lround(p.z * 100)) }, static_cast<int>(up.size()));
                if (isNew) {
                    up.push_back(at->second);
                }
                int top = at->second;
                while (up[top] != top) {
                    top = up[top] = up[up[top]];
                }
                return top;
			};
			for (std::size_t i = 0; i < left.size(); i += 3) {
				up[place(left[i + 1])] = place(left[i]);
				up[place(left[i + 2])] = place(left[i]);
			}
			std::map<int, std::pair<int, bool>> pieces;  // how many triangles, and whether some of it was cut off
			for (std::size_t i = 0; i < left.size(); ++i) {
				auto& [count, loose] = pieces[place(left[i])];
				count += i % 3 == 0;
				loose = loose || a_states[a_first + left[i]] != kSeen;
			}
			std::vector<std::uint16_t> whole;
			for (std::size_t i = 0; i < left.size(); i += 3) {
				const auto& [count, loose] = pieces[place(left[i])];
				if (!loose || count >= kCrumb) {
					whole.insert(whole.end(), left.begin() + i, left.begin() + i + 3);
				}
			}
			left = std::move(whole);
		}
		if (left.empty() && !a_numbers.empty()) {
			left.assign(3, a_numbers[0]);  // nothing to see, but not an empty list either
		}
		a_numbers = std::move(left);
		return a_numbers.size() / 3;
	}
}
