#pragma once
// How crows fly, in wide circles above a place, and what they do on the ground. No game types here.
#include <algorithm>
#include <cmath>
#include <random>

namespace Crows
{
	struct Vec
	{
		float x = 0.0f, y = 0.0f, z = 0.0f;

		Vec   operator+(const Vec& a_o) const { return { x + a_o.x, y + a_o.y, z + a_o.z }; }
		Vec   operator-(const Vec& a_o) const { return { x - a_o.x, y - a_o.y, z - a_o.z }; }
		Vec   operator*(float a_by) const { return { x * a_by, y * a_by, z * a_by }; }
		float Length() const { return std::sqrt(x * x + y * y + z * z); }
		float Flat() const { return std::sqrt(x * x + y * y); }
		Vec   Cross(const Vec& a_o) const { return { y * a_o.z - z * a_o.y, z * a_o.x - x * a_o.z, x * a_o.y - y * a_o.x }; }
	};

	inline Vec Unit(const Vec& a_way, const Vec& a_else)
	{
		const float length = a_way.Length();
		return length > 1e-4f ? a_way * (1.0f / length) : a_else;
	}

	// A person is about 128 tall, so a meter is about 70
	constexpr float kSpeed = 430.0f;
	constexpr float kGravity = 686.0f;
	constexpr float kFrom = 5200.0f;  // where they come from and go to

	struct Bird
	{
		Vec   at;   // from the middle of the circle
		Vec   way;  // units a second
		float radius = 600.0f;
		float height = 800.0f;
		float round = 1.0f;  // which way: 1 = left, -1 = right
		float speed = kSpeed;
		float next = 0.0f;  // seconds until it picks another circle
		float beat = 0.0f;  // where the wings are in their beat
		float beats = 0.0f;  // how hard they beat, 0 = gliding
		float change = 0.0f;  // seconds until it starts or stops beating
		bool  flaps = false;
		bool  fresh = true;
		float bank = 0.0f;  // how far it leans, in radians
		float wait = 0.0f;  // seconds before it comes or goes
		float size = 1.0f;
		float seen = 1.0f;  // it grows and shrinks far away, or it would pop up in the sky

		// Coming down: first to a place from where the way is free, then to the spot
		Vec   entry, spot, food;
		bool  past = false;  // the first of the two
		float down = 0.0f;  // seconds it has been trying
		float flare = 0.0f;  // it raises its body to brake
		Vec   flee;
		float flees = 0.0f;  // seconds it only wants to get away
		Vec   face{ 0.0f, 1.0f, 0.0f };

		// For the model
		float arm = 0.0f, hand = 0.0f, lift = 0.0f;
	};

	// One that stands on the ground. Angles are in radians, and downward is more
	struct Walker
	{
		Vec   at;  // its feet
		float heading = 0.0f;  // which way it looks: along x = 0, turning left
		Vec   goal;  // where it wants to stand
		Vec   food;  // what it pecks at
		float body = 0.0f, neck = 0.0f, head = 0.0f, turn = 0.0f;
		float wantBody = 0.0f, wantNeck = 0.0f, wantHead = 0.0f, wantTurn = 0.0f;
		float glance = 0.0f;  // seconds until it looks elsewhere
		float wait = 1.0f;
		float hop = -1.0f;  // 0 to 1 while it is in the air
		Vec   from, to;
		float turnFrom = 0.0f, turnTo = 0.0f;
		float lift = 0.0f;
		int   pecks = 0;
		float peck = 0.0f, pace = 0.6f, tug = 0.0f;
		bool  bored = false;  // it would like another place
		float since = 0.0f;  // seconds since it came down
	};

	class Flock
	{
	public:
		explicit Flock(std::uint32_t a_seed) : random(a_seed % 2147483000u + 1) { round = Roll(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f; }

		// a_there: it was circling before you came
		void Start(Bird& a_bird, bool a_there)
		{
			a_bird = {};
			a_bird.round = Roll(0.0f, 1.0f) < 0.85f ? round : -round;
			a_bird.speed = kSpeed * Roll(0.88f, 1.12f);
			a_bird.size = Roll(0.9f, 1.1f);
			a_bird.beat = Roll(0.0f, 6.28f);
			Choose(a_bird);
			const float angle = Roll(0.0f, 6.2832f);
			const Vec   out{ std::cos(angle), std::sin(angle), 0.0f };
			const float away = a_there ? a_bird.radius : kFrom;
			a_bird.at = out * away + Vec{ 0.0f, 0.0f, a_bird.height * (a_there ? 1.0f : 1.4f) };
			a_bird.way = (a_there ? Vec{ -out.y, out.x, 0.0f } * a_bird.round : out * -1.0f) * a_bird.speed;
			a_bird.wait = a_there ? 0.0f : Roll(0.0f, 9.0f);
			a_bird.seen = a_there ? 1.0f : 0.0f;
		}

		// a_floor: how high it has to stay, from the middle of the circle. Returns false once it is gone
		bool Move(Bird& a_bird, float a_delta, bool a_leaves, float a_floor)
		{
			if (a_bird.wait > 0.0f) {
				a_bird.wait -= a_delta;
				if (!a_leaves) {
					return true;
				}
				if (a_bird.seen <= 0.0f) {
					return false;  // it never came
				}
			}
			const float away = a_bird.at.Flat();
			const Vec   out = away > 1.0f ? Vec{ a_bird.at.x / away, a_bird.at.y / away, 0.0f } : Vec{ 1.0f, 0.0f, 0.0f };
			const Vec   around = Vec{ -out.y, out.x, 0.0f } * a_bird.round;
			const bool  goes = a_leaves && a_bird.wait <= 0.0f;
			a_bird.flare *= std::exp(-3.0f * a_delta);
			Vec         wish;
			float       height = a_bird.height;
			if (goes) {
				height = a_bird.height + (std::min)(away * 0.25f, 900.0f);
				wish = out + around * (std::max)(0.0f, 0.5f - away / 6000.0f);
			} else {
				a_bird.next -= a_delta;
				if (a_bird.next <= 0.0f) {
					Choose(a_bird);
				}
				wish = around + out * std::clamp((a_bird.radius - away) / 260.0f, -4.0f, 0.8f);
			}
			height = (std::max)(height, a_floor);
			if (a_bird.flees > 0.0f) {
				a_bird.flees -= a_delta;
				wish = a_bird.flee;
			}
			wish = Unit(wish, out);
			wish.z = std::clamp((height - a_bird.at.z) / (a_bird.at.z < a_floor ? 120.0f : 350.0f), -0.35f, a_bird.at.z < a_floor ? 1.2f : 0.5f);
			if (a_bird.fresh && a_floor > -1e5f) {
				a_bird.fresh = false;
				a_bird.at.z = (std::max)(a_bird.at.z, a_floor);  // it doesn't begin inside a mountain
			}
			const auto before = a_bird.way;
			const float speed = a_bird.speed * (goes || away > a_bird.radius * 2.5f ? 1.35f : 1.0f);
			a_bird.way = a_bird.way + (wish * speed - a_bird.way) * (1.0f - std::exp((a_bird.at.z < a_floor ? -2.2f : -1.3f) * a_delta));
			a_bird.at = a_bird.at + a_bird.way * a_delta;

			Lean(a_bird, before, a_delta);
			Beat(a_bird, a_delta, goes || away > a_bird.radius * 2.5f || a_bird.way.z > 70.0f);

			const float shown = goes ? std::clamp((kFrom - away) / 1200.0f, 0.0f, 1.0f) : 1.0f;
			a_bird.seen = goes ? (std::min)(a_bird.seen, shown) : (std::min)(1.0f, a_bird.seen + a_delta / 2.5f);
			return !goes || shown > 0.0f;
		}

		// On its way down. 1 = it stands on the spot, -1 = it gave up, and circles again
		int Settle(Bird& a_bird, float a_delta, float a_floor)
		{
			a_bird.down += a_delta;
			const Vec   way = (a_bird.past ? a_bird.spot : a_bird.entry) - a_bird.at;
			const float left = way.Length();
			if (a_bird.past && left < 8.0f) {
				return 1;
			}
			if (a_bird.down > 25.0f) {
				return -1;
			}
			if (!a_bird.past && left < 130.0f) {
				a_bird.past = true;
			}
			Vec wish = Unit(way, { 0.0f, 0.0f, -1.0f });
			if (!a_bird.past && a_bird.at.z < a_floor && way.Flat() > 300.0f) {
				wish.z = 0.9f;
			}
			const float speed = a_bird.past ? std::clamp(left * 1.1f + 35.0f, 55.0f, 300.0f) : std::clamp(left * 0.8f, 270.0f, a_bird.speed);
			const auto  before = a_bird.way;
			a_bird.way = a_bird.way + (wish * speed - a_bird.way) * (1.0f - std::exp((a_bird.past ? -5.0f : -2.2f) * a_delta));
			a_bird.at = a_bird.at + a_bird.way * a_delta;
			const float flare = a_bird.past ? std::clamp(1.0f - left / 260.0f, 0.0f, 1.0f) : 0.0f;
			a_bird.flare += (flare - a_bird.flare) * (1.0f - std::exp(-6.0f * a_delta));
			Lean(a_bird, before, a_delta);
			a_bird.bank *= 1.0f - a_bird.flare;
			Beat(a_bird, a_delta, a_bird.past && left < 230.0f);
			return 0;
		}

		// Off the ground, away from what scared it
		void Rise(Bird& a_bird, const Walker& a_walker, const Vec& a_away)
		{
			a_bird.at = a_walker.at + Vec{ 0.0f, 0.0f, 12.0f };
			a_bird.flee = Unit({ a_away.x, a_away.y, 0.0f }, { 1.0f, 0.0f, 0.0f });
			a_bird.flees = Roll(1.0f, 1.8f);
			a_bird.way = a_bird.flee * 130.0f + Vec{ 0.0f, 0.0f, 190.0f };
			a_bird.face = a_bird.flee;
			a_bird.flare = 0.7f;
			a_bird.beats = 1.0f;
			a_bird.beat = 1.5f;  // the wings are up
			a_bird.bank = 0.0f;
			a_bird.seen = 1.0f;
			a_bird.wait = 0.0f;
			Choose(a_bird);
		}

		void Land(Walker& a_walker, const Vec& a_at, const Vec& a_face, const Vec& a_food)
		{
			a_walker = {};
			a_walker.at = a_walker.goal = a_at;
			a_walker.food = a_food;
			a_walker.heading = std::atan2(a_face.y, a_face.x);
			a_walker.body = -0.25f;
			a_walker.wait = Roll(1.2f, 3.0f);  // first it makes sure that nobody is there
		}

		// a_ground(x, y, z) gives the height of the ground, and false where nobody can stand
		template <class F>
		void Walk(Walker& a_walker, float a_delta, F&& a_ground)
		{
			a_walker.since += a_delta;
			const auto ease = [&](float& a_now, float a_want, float a_speed) { a_now += (a_want - a_now) * (1.0f - std::exp(-a_speed * a_delta)); };
			if (a_walker.hop >= 0.0f) {
				a_walker.hop += a_delta / 0.27f;
				const float t = std::clamp(a_walker.hop, 0.0f, 1.0f);
				a_walker.at = a_walker.from + (a_walker.to - a_walker.from) * t;
				a_walker.heading = a_walker.turnFrom + (a_walker.turnTo - a_walker.turnFrom) * t;
				a_walker.lift = 4.0f * t * (1.0f - t) * 4.5f;
				a_walker.wantBody = 0.12f - 0.3f * t;
				if (t >= 1.0f) {
					a_walker.hop = -1.0f;
					a_walker.lift = 0.0f;
					a_walker.wait = Roll(0.0f, 1.0f) < 0.7f ? Roll(0.02f, 0.12f) : Roll(0.4f, 1.3f);
				}
			} else if (a_walker.pecks > 0) {
				// Down at once, a tug, and halfway up again
				a_walker.peck += a_delta / a_walker.pace;
				const float low = Reach((std::max)(-1.0f, a_walker.food.z - a_walker.at.z));
				const float t = a_walker.peck;
				const float deep = t < 0.22f ? low : t < 0.55f ? low - 0.10f * a_walker.tug * std::sin((t - 0.22f) * 28.0f) : low * 0.45f;
				a_walker.wantBody = kPeck[0] * deep;
				a_walker.wantNeck = kPeck[1] * deep;
				a_walker.wantHead = kPeck[2] * deep;
				a_walker.wantTurn = t >= 0.22f && t < 0.55f ? 0.25f * a_walker.tug * std::sin((t - 0.22f) * 40.0f) : 0.0f;
				if (t >= 1.0f) {
					a_walker.peck = 0.0f;
					a_walker.pace = Roll(0.45f, 0.95f);
					a_walker.tug = Roll(0.0f, 1.0f) < 0.4f ? Roll(0.5f, 1.0f) : 0.0f;
					if (--a_walker.pecks == 0) {
						a_walker.wait = Roll(1.0f, 4.5f);
						a_walker.glance = 0.0f;
						a_walker.bored = Roll(0.0f, 1.0f) < 0.3f;
					}
				}
			} else {
				// It looks around, in sudden small moves
				a_walker.glance -= a_delta;
				if (a_walker.glance <= 0.0f) {
					a_walker.glance = Roll(0.25f, 1.5f);
					a_walker.wantTurn = Roll(-1.0f, 1.0f);
					const float up = Roll(0.0f, 1.0f);
					a_walker.wantBody = -0.22f * up;
					a_walker.wantNeck = -0.28f * up;
					a_walker.wantHead = 0.4f * up + Roll(-0.12f, 0.2f);
				}
				a_walker.wait -= a_delta;
				if (a_walker.wait <= 0.0f) {
					Next(a_walker, a_ground);
				}
			}
			const float quick = a_walker.pecks > 0 ? 24.0f : 14.0f;
			ease(a_walker.body, a_walker.wantBody, quick * 0.7f);
			ease(a_walker.neck, a_walker.wantNeck, quick);
			ease(a_walker.head, a_walker.wantHead, quick);
			ease(a_walker.turn, a_walker.wantTurn, quick);
		}

		// Where the tip of the beak is with the head this far down, 0 to 1: ahead of the feet, and how high. As in tools/crowground.js
		static Vec Beak(float a_deep)
		{
			float y = 22.3f, z = 21.9f;
			static constexpr float at[3][2]{ { -1.0f, 10.0f }, { 6.0f, 16.5f }, { 11.0f, 21.2f } };
			for (int i = 2; i >= 0; --i) {
				const float a = kPeck[i] * a_deep, c = std::cos(a), s = std::sin(a), v = y - at[i][0], w = z - at[i][1];
				y = at[i][0] + v * c + w * s;
				z = at[i][1] - v * s + w * c;
			}
			return { 0.0f, y, z };
		}

		static constexpr float kPeck[3]{ 0.42f, 0.62f, 0.45f };

	private:
		static float Reach(float a_height)
		{
			float low = 0.0f, high = 1.0f;
			for (int i = 0; i < 12; ++i) {
				const float half = (low + high) * 0.5f;
				(Beak(half).z > a_height ? low : high) = half;
			}
			return high;
		}

		template <class F>
		void Next(Walker& a_walker, F&& a_ground)
		{
			const Vec   way = a_walker.goal - a_walker.at;
			const float left = way.Flat();
			const Vec   food = a_walker.food - a_walker.at;
			const bool  there = left < 5.0f;
			const Vec&  look = there ? food : way;
			float       turn = std::remainder(std::atan2(look.y, look.x) - a_walker.heading, 6.2831853f);
			if (there && food.Flat() > 34.0f) {
				a_walker.bored = true;  // it can't reach it from here
				a_walker.wait = Roll(0.5f, 1.5f);
				return;
			}
			if (there && std::fabs(turn) < 0.2f) {
				a_walker.pecks = 2 + static_cast<int>(Roll(0.0f, 4.99f));
				a_walker.peck = 0.0f;
				a_walker.pace = Roll(0.45f, 0.9f);
				return;
			}
			turn = std::clamp(turn, -1.1f, 1.1f);
			a_walker.from = a_walker.to = a_walker.at;
			a_walker.turnFrom = a_walker.heading;
			a_walker.turnTo = a_walker.heading + turn;
			if (!there && std::fabs(turn) < 1.0f) {
				const float step = (std::min)(left, Roll(11.0f, 17.0f));
				const float x = a_walker.at.x + way.x / left * step, y = a_walker.at.y + way.y / left * step;
				float       z = 0.0f;
				if (a_ground(x, y, z) && std::fabs(z - a_walker.at.z) < 16.0f) {
					a_walker.to = { x, y, z };
				} else {
					a_walker.goal = a_walker.at;  // it can't go on, and stays
					a_walker.bored = true;
				}
			}
			a_walker.hop = 0.0f;
			a_walker.wantTurn = a_walker.wantNeck = a_walker.wantHead = 0.0f;
		}

		// It leans as far as the turn needs
		static void Lean(Bird& a_bird, const Vec& before, float a_delta)
		{
			const float flat = (std::max)(1.0f, a_bird.way.Flat());
			const float side = a_delta > 1e-5f ? (before.x * a_bird.way.y - before.y * a_bird.way.x) / flat / a_delta : 0.0f;
			const float lean = std::clamp(std::atan(side / kGravity), -0.9f, 0.9f);
			a_bird.bank += (lean - a_bird.bank) * (1.0f - std::exp(-3.0f * a_delta));

			if (flat > 30.0f) {
				a_bird.face = { a_bird.way.x / flat, a_bird.way.y / flat, 0.0f };
			}
		}

		// Wings: a few beats, then a glide. Always beating when it climbs or has far to go
		void Beat(Bird& a_bird, float a_delta, bool works)
		{
			a_bird.change -= a_delta;
			if (a_bird.change <= 0.0f) {
				a_bird.flaps = !a_bird.flaps;
				a_bird.change = a_bird.flaps ? Roll(0.9f, 2.6f) : Roll(2.5f, 7.0f);
			}
			a_bird.beats += ((a_bird.flaps || works ? 1.0f : 0.0f) - a_bird.beats) * (1.0f - std::exp(-4.0f * a_delta));
			a_bird.beat = std::fmod(a_bird.beat + a_delta * 6.2832f * (works ? 3.6f : 3.1f), 6.2832f);
			const float wave = std::sin(a_bird.beat);
			// The hand follows the arm, and folds on the way up
			const float after = std::sin(a_bird.beat - 1.1f);
			const float glide = 0.13f + 0.03f * std::sin(a_bird.at.x * 0.004f);
			a_bird.arm = glide + (0.62f * wave + 0.02f) * a_bird.beats;
			a_bird.hand = 0.06f * (1.0f - a_bird.beats) + (0.42f * after - 0.12f) * a_bird.beats;
			a_bird.lift = -1.8f * wave * a_bird.beats;  // the body goes the other way
		}

	public:

		// How high it has to fly to stay above what is on its way. a_top(x, y, found) gives the height of the ground or a roof there,
		// and false where nothing is known. Called four times a second
		template <class F>
		static float Look(const Bird& a_bird, float a_old, F&& a_top)
		{
			float       floor = -1e6f;
			const float flat = (std::max)(1.0f, a_bird.way.Flat());
			const float turn = kGravity * std::tan(a_bird.bank) / flat;  // radians a second
			Vec         at = a_bird.at;
			float       angle = std::atan2(a_bird.way.y, a_bird.way.x);
			for (int i = 0; i < 13; ++i) {
				const Vec ahead{ std::cos(angle), std::sin(angle), 0.0f };
				const float wide = 80.0f + 16.0f * i;  // it may turn before it gets there
				for (int side = -1; side <= 1; ++side) {
					float top = 0.0f;
					if (a_top(at.x - ahead.y * side * wide, at.y + ahead.x * side * wide, top)) {
						floor = (std::max)(floor, top + 170.0f);
					}
				}
				at = at + ahead * (flat * 0.3f);
				angle += turn * 0.3f;
			}
			return (std::max)(floor, a_old - 40.0f);  // down again slowly
		}

		// Its axes: right, ahead and up, with the lean
		static void Axes(const Bird& a_bird, Vec& a_right, Vec& a_ahead, Vec& a_up)
		{
			const float slope = std::clamp(a_bird.way.z * 0.8f / (std::max)(30.0f, a_bird.way.Flat()), -1.2f, 1.2f);
			a_ahead = Unit({ a_bird.face.x, a_bird.face.y, slope * (1.0f - a_bird.flare) + 0.55f * a_bird.flare }, { 0.0f, 1.0f, 0.0f });
			const auto level = Unit(a_ahead.Cross({ 0.0f, 0.0f, 1.0f }), { 1.0f, 0.0f, 0.0f });
			const auto top = level.Cross(a_ahead);
			// a turn to the left puts the left wing down
			a_right = level * std::cos(a_bird.bank) + top * std::sin(a_bird.bank);
			a_up = a_right.Cross(a_ahead);
		}

		float Roll(float a_low, float a_high) { return a_low + (a_high - a_low) * static_cast<float>(random() % 65521u) / 65520.0f; }

	private:
		void Choose(Bird& a_bird)
		{
			a_bird.radius = Roll(380.0f, 950.0f);
			a_bird.height = Roll(650.0f, 1250.0f);
			a_bird.next = Roll(7.0f, 18.0f);
		}

		std::minstd_rand random;
		float            round = 1.0f;
	};
}
