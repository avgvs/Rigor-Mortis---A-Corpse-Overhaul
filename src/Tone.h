#pragma once
// The colours of a DDS picture: how bright it is on average, and the same picture made darker or lighter. No game code in here.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace Tone
{
	using Bytes = std::vector<std::uint8_t>;

	enum class Kind
	{
		kNone,
		kBC1,
		kBC2,
		kBC3,
		kBC7,
		kRGBA,
		kBGRA
	};

	struct Layout
	{
		Kind        kind = Kind::kNone;
		std::size_t width = 0;
		std::size_t height = 0;
		std::size_t levels = 0;
		std::size_t start = 0;

		std::size_t Size(std::size_t a_level) const
		{
			const auto w = (std::max)(std::size_t{ 1 }, width >> a_level), h = (std::max)(std::size_t{ 1 }, height >> a_level);
			return kind == Kind::kRGBA || kind == Kind::kBGRA ? w * h * 4 : ((w + 3) / 4) * ((h + 3) / 4) * (kind == Kind::kBC1 ? 8 : 16);
		}

		std::size_t Offset(std::size_t a_level) const
		{
			auto at = start;
			for (std::size_t i = 0; i < a_level; ++i) {
				at += Size(i);
			}
			return at;
		}
	};

	// Red, green, blue, alpha, 0 to 255
	using Mean = std::array<float, 4>;

	inline std::uint32_t U32(const Bytes& a_file, std::size_t a_at)
	{
		std::uint32_t value = 0;
		std::memcpy(&value, a_file.data() + a_at, 4);
		return value;
	}

	inline std::uint16_t U16(const std::uint8_t* a_at)
	{
		return static_cast<std::uint16_t>(a_at[0] | a_at[1] << 8);
	}

	inline Layout Read(const Bytes& a_file)
	{
		Layout out;
		if (a_file.size() < 148 || std::memcmp(a_file.data(), "DDS ", 4) != 0) {
			return out;
		}
		out.height = U32(a_file, 12);
		out.width = U32(a_file, 16);
		out.levels = (std::max)(1u, U32(a_file, 28));
		out.start = 128;
		const auto four = U32(a_file, 84);
		if (four == 0x31545844) {  // DXT1
			out.kind = Kind::kBC1;
		} else if (four == 0x33545844) {
			out.kind = Kind::kBC2;
		} else if (four == 0x35545844) {
			out.kind = Kind::kBC3;
		} else if (four == 0x30315844) {  // DX10: the kind comes after
			out.start = 148;
			const auto format = U32(a_file, 128);
			out.kind = format == 71 || format == 72 ? Kind::kBC1 : format == 74 || format == 75 ? Kind::kBC2 : format == 77 || format == 78 ? Kind::kBC3 :
			           format == 98 || format == 99 ? Kind::kBC7 : format == 28 || format == 29 ? Kind::kRGBA : format == 87 || format == 91 ? Kind::kBGRA : Kind::kNone;
		} else if (four == 0 && U32(a_file, 88) == 32) {
			out.kind = U32(a_file, 92) == 0xFF ? Kind::kRGBA : Kind::kBGRA;
		}
		if (!out.width || !out.height || out.width > 16384 || out.height > 16384 || out.levels > 15) {
			out.kind = Kind::kNone;
		}
		return out;
	}

	inline Mean Color(std::uint16_t a_color)
	{
		return { (a_color >> 11) * 255.0f / 31.0f, (a_color >> 5 & 63) * 255.0f / 63.0f, (a_color & 31) * 255.0f / 31.0f, 255.0f };
	}

	// The middle of the colours a BC7 block goes between. That is all an average over many blocks needs
	inline std::optional<Mean> Block7(const std::uint8_t* a_block)
	{
		struct Mode
		{
			int sets, split, turn, pick, color, alpha;
		};
		static constexpr Mode modes[]{ { 3, 4, 0, 0, 4, 0 }, { 2, 6, 0, 0, 6, 0 }, { 3, 6, 0, 0, 5, 0 }, { 2, 6, 0, 0, 7, 0 }, { 1, 0, 2, 1, 5, 6 }, { 1, 0, 2, 0, 7, 8 }, { 1, 0, 0, 0, 7, 7 }, { 2, 6, 0, 0, 5, 5 } };
		int number = 0;
		while (number < 8 && !(a_block[0] >> number & 1)) {
			++number;
		}
		if (number == 8) {
			return std::nullopt;
		}
		const auto& mode = modes[number];
		int         at = number + 1;
		const auto  bits = [&](int a_count) {
			int value = 0;
			for (int i = 0; i < a_count; ++i, ++at) {
				value |= (a_block[at / 8] >> (at % 8) & 1) << i;
			}
			return value;
		};
		bits(mode.split);
		const auto turn = bits(mode.turn);
		bits(mode.pick);
		Mean out{ 0.0f, 0.0f, 0.0f, 255.0f };
		for (int channel = 0; channel < (mode.alpha ? 4 : 3); ++channel) {
			const auto depth = channel == 3 ? mode.alpha : mode.color;
			float      sum = 0.0f;
			for (int i = 0; i < mode.sets * 2; ++i) {
				sum += (static_cast<float>(bits(depth)) + 0.5f) * 255.0f / static_cast<float>(1 << depth);
			}
			out[channel] = sum / static_cast<float>(mode.sets * 2);
		}
		if (turn) {
			std::swap(out[3], out[turn - 1]);
		}
		return out;
	}

	// Of a part of the picture, given as left, top, right, bottom, 0 to 1. From one of its smaller copies
	inline std::optional<Mean> Average(const Bytes& a_file, const std::array<float, 4>& a_part)
	{
		const auto in = Read(a_file);
		if (in.kind == Kind::kNone) {
			return std::nullopt;
		}
		std::size_t level = 0;
		while (level + 1 < in.levels && (in.width >> level) > 512) {
			++level;
		}
		const auto at = in.Offset(level);
		if (at + in.Size(level) > a_file.size()) {
			return std::nullopt;
		}
		const bool plain = in.kind == Kind::kRGBA || in.kind == Kind::kBGRA;
		const auto step = plain ? 1u : 4u, size = plain ? 4u : in.kind == Kind::kBC1 ? 8u : 16u;
		const auto across = ((std::max)(std::size_t{ 1 }, in.width >> level) + step - 1) / step, down = ((std::max)(std::size_t{ 1 }, in.height >> level) + step - 1) / step;
		std::array<double, 4> sum{};
		std::size_t           count = 0;
		for (auto y = static_cast<std::size_t>(a_part[1] * down); y < static_cast<std::size_t>(a_part[3] * down); ++y) {
			for (auto x = static_cast<std::size_t>(a_part[0] * across); x < static_cast<std::size_t>(a_part[2] * across); ++x) {
				const auto block = a_file.data() + at + (y * across + x) * size;
				Mean       mean{};
				if (plain) {
					const bool turned = in.kind == Kind::kBGRA;
					mean = { static_cast<float>(block[turned ? 2 : 0]), static_cast<float>(block[1]), static_cast<float>(block[turned ? 0 : 2]), static_cast<float>(block[3]) };
				} else if (in.kind == Kind::kBC7) {
					const auto found = Block7(block);
					if (!found) {
						continue;
					}
					mean = *found;
				} else {
					const auto color = block + size - 8;
					const auto one = Color(U16(color)), two = Color(U16(color + 2));
					for (int i = 0; i < 3; ++i) {
						mean[i] = (one[i] + two[i]) * 0.5f;
					}
					mean[3] = in.kind == Kind::kBC3 ? (block[0] + block[1]) * 0.5f : 255.0f;
				}
				for (int i = 0; i < 4; ++i) {
					sum[i] += mean[i];
				}
				++count;
			}
		}
		if (!count) {
			return std::nullopt;
		}
		Mean out{};
		for (int i = 0; i < 4; ++i) {
			out[i] = static_cast<float>(sum[i] / static_cast<double>(count));
		}
		return out;
	}

	// BC1 and BC3 only. The colours each block goes between are changed, so nothing is packed anew
	inline bool Scale(Bytes& a_file, const Mean& a_by)
	{
		const auto in = Read(a_file);
		if (in.kind != Kind::kBC1 && in.kind != Kind::kBC3) {
			return false;
		}
		const std::size_t size = in.kind == Kind::kBC1 ? 8 : 16;
		const auto        change = [&](std::uint16_t a_color) {
			const auto part = [&](int a_value, int a_most, float a_scale) { return std::clamp(static_cast<int>(std::lround(static_cast<float>(a_value) * a_scale)), 0, a_most); };
			return static_cast<std::uint16_t>(part(a_color >> 11, 31, a_by[0]) << 11 | part(a_color >> 5 & 63, 63, a_by[1]) << 5 | part(a_color & 31, 31, a_by[2]));
		};
		const auto turn = [](std::uint8_t* a_block) {
			const auto one = U16(a_block);
			const auto two = U16(a_block + 2);
			a_block[0] = static_cast<std::uint8_t>(two);
			a_block[1] = static_cast<std::uint8_t>(two >> 8);
			a_block[2] = static_cast<std::uint8_t>(one);
			a_block[3] = static_cast<std::uint8_t>(one >> 8);
		};
		for (auto at = in.start; at + size <= a_file.size(); at += size) {
			const auto color = a_file.data() + at + size - 8;
			const auto one = U16(color), two = U16(color + 2);
			const bool four = one > two || in.kind == Kind::kBC3;  // the order says how the points in between are read
			const auto newOne = change(one), newTwo = change(two);
			color[0] = static_cast<std::uint8_t>(newOne);
			color[1] = static_cast<std::uint8_t>(newOne >> 8);
			color[2] = static_cast<std::uint8_t>(newTwo);
			color[3] = static_cast<std::uint8_t>(newTwo >> 8);
			if (in.kind == Kind::kBC1) {
				if (four && newOne < newTwo) {
					turn(color);
					for (int i = 4; i < 8; ++i) {
						color[i] ^= 0x55;  // 0 and 1 change places, and so do 2 and 3
					}
				} else if (four && newOne == newTwo) {
					std::memset(color + 4, 0, 4);
				} else if (!four && newOne > newTwo) {
					turn(color);
					for (int i = 4; i < 8; ++i) {
						color[i] ^= static_cast<std::uint8_t>(~(color[i] >> 1) & 0x55);  // only 0 and 1 change places
					}
				}
			} else {
				const auto alpha = a_file.data() + at;
				const bool eight = alpha[0] > alpha[1];
				const auto scaled = [&](std::uint8_t a_value) { return static_cast<std::uint8_t>(std::clamp(std::lround(static_cast<float>(a_value) * a_by[3]), 0l, 255l)); };
				const auto high = scaled(alpha[0]), low = scaled(alpha[1]);
				alpha[0] = high;
				alpha[1] = low;
				if (eight && high == low) {
					std::memset(alpha + 2, 0, 6);
				}
			}
		}
		return true;
	}
}
