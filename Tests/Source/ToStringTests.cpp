// ToString 단위 테스트. 이 파일은 UTF-8이므로 /utf-8 옵션으로 컴파일해야 한다

#include <charconv>
#include <cstring>
#include <limits>

#include "DreamSTL/ToString.h"
#include "TestFramework.h"

using namespace DreamSTL;

namespace
{
	template<typename T>
	concept CanPrint = requires(T _value) { ToString(_value); };

	static_assert(CanPrint<int> && CanPrint<unsigned char> && CanPrint<unsigned long long> && CanPrint<float>);
	static_assert(!CanPrint<bool> && !CanPrint<char> && !CanPrint<wchar_t> && !CanPrint<const char*>);

	template<typename T>
	bool ReadsBack(T _value)
	{
		const String text = ToString(_value);
		T parsed{};
		const auto result = std::from_chars(text.CStr(), text.CStr() + text.Size(), parsed);
		return result.ec == std::errc() && result.ptr == text.CStr() + text.Size() && std::memcmp(&parsed, &_value, sizeof(T)) == 0;
	}
}

TEST(ToString, Integers)
{
	CHECK(ToString(0) == "0");
	CHECK(ToString(-42) == "-42");
	CHECK(ToString(static_cast<unsigned char>(200)) == "200");
	CHECK(ToString(static_cast<signed char>(-5)) == "-5");
	CHECK(ToString(std::numeric_limits<int>::min()) == "-2147483648");
	CHECK(ToString(std::numeric_limits<long long>::min()) == "-9223372036854775808");
	CHECK(ToString(std::numeric_limits<unsigned long long>::max()) == "18446744073709551615");
}

TEST(ToString, Floats)
{
	CHECK(ToString(0.1f) == "0.1");
	CHECK(ToString(1.0f) == "1");
	CHECK(ToString(-2.5) == "-2.5");
	CHECK(ToString(1e20) == "1e+20");
	CHECK(ToString(std::numeric_limits<double>::infinity()) == "inf");

	CHECK(ReadsBack(std::numeric_limits<double>::max()));
	CHECK(ReadsBack(-std::numeric_limits<double>::denorm_min()));
	CHECK(ReadsBack(std::numeric_limits<float>::max()));
	CHECK(ReadsBack(-0.0f));

	bool same = true;
	unsigned int bits = 1;
	for (int i = 0; i < 20000; ++i)
	{
		bits = bits * 1664525u + 1013904223u;
		float value;
		std::memcpy(&value, &bits, sizeof(value));
		if (value - value == 0.0f)   // 무한대와 NaN은 뺀다
			same = same && ReadsBack(value);
	}
	CHECK(same);
}

TEST(ToString, Concatenate)
{
	CHECK("Material_" + ToString(12) + "_" + ToString(3u) == "Material_12_3");
}
