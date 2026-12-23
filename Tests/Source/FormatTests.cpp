// Format 단위 테스트. 이 파일은 UTF-8이므로 /utf-8 옵션으로 컴파일해야 한다

#include <cstdint>
#include <format>
#include <limits>
#include <string>

#include "DreamSTL/Format.h"
#include "TestFramework.h"

using namespace DreamSTL;

namespace
{
	struct Point
	{
		float x;
		float y;
	};

	struct Tag {};
	struct Unknown {};
	enum class Color { Red };
}

// 형식까지 원소에 넘기는 타입
template<>
struct DreamSTL::Formatter<Point>
{
	static constexpr bool Accepts(const FormatSpec& _spec) { return Formatter<float>::Accepts(_spec); }

	static void Write(String& _out, const Point& _value, const FormatSpec& _spec)
	{
		_out.Append('(');
		Formatter<float>::Write(_out, _value.x, _spec);
		_out.Append(", ");
		Formatter<float>::Write(_out, _value.y, _spec);
		_out.Append(')');
	}
};

// Write만 있는 타입
template<>
struct DreamSTL::Formatter<Tag>
{
	static void Write(String& _out, const Tag&, const FormatSpec&) { FormatTo(_out, "<{}>", "tag"); }
};

namespace
{
	using Detail::CheckFormat;
	using Detail::FormatError;

	// 맞는 형식
	static_assert(CheckFormat<>("") == FormatError::None);
	static_assert(CheckFormat<>("{{}}") == FormatError::None);
	static_assert(CheckFormat<int, String>("{} {}") == FormatError::None);
	static_assert(CheckFormat<int, String>("{1} {0} {1}") == FormatError::None);
	static_assert(CheckFormat<int>("{:*^+#010x}") == FormatError::None);
	static_assert(CheckFormat<double>("{:8.2f}") == FormatError::None);
	static_assert(CheckFormat<Point>("{:.2f}") == FormatError::None);
	static_assert(CheckFormat<Tag>("{:>10}") == FormatError::None);

	// 틀린 형식은 이유까지 구분한다
	static_assert(CheckFormat<int>("{") == FormatError::UnmatchedBrace);
	static_assert(CheckFormat<int>("{0") == FormatError::UnmatchedBrace);
	static_assert(CheckFormat<int>("{} }") == FormatError::UnmatchedBrace);
	static_assert(CheckFormat<int>("{:") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:5") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{a}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:dd}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:99999}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:99999999999999999999}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<double>("{:.f}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:{<5}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int>("{:가<5}") == FormatError::InvalidSpec);
	static_assert(CheckFormat<int, int>("{} {1}") == FormatError::MixedIndexing);
	static_assert(CheckFormat<int>("{} {}") == FormatError::MissingArgument);
	static_assert(CheckFormat<int>("{1}") == FormatError::MissingArgument);
	static_assert(CheckFormat<int, int>("{}") == FormatError::UnusedArgument);
	static_assert(CheckFormat<int, int>("{1}") == FormatError::UnusedArgument);
	static_assert(CheckFormat<int>("{:f}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<int>("{:.2}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<double>("{:x}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<String>("{:x}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<String>("{:05}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<bool>("{:d}") == FormatError::SpecNotAllowedForType);
	static_assert(CheckFormat<Tag>("{:.2f}") == FormatError::SpecNotAllowedForType);

	static_assert(Formattable<int> && Formattable<unsigned char> && Formattable<float> && Formattable<String> && Formattable<const char*>);
	static_assert(Formattable<Point> && Formattable<char[4]> && Formattable<void*> && Formattable<std::nullptr_t>);
	static_assert(!Formattable<Unknown> && !Formattable<Color> && !Formattable<int*> && !Formattable<wchar_t>);

	// 같은 형식과 값을 std::format에 넣은 결과와 비교
	template<typename T>
	bool MatchesStandard(const char* _format, T _value)
	{
		String result = "앞";
		VFormatTo(result, _format, MakeFormatArguments(_value));
		const std::string expected = "앞" + std::vformat(_format, std::make_format_args(_value));
		const bool isSame = result == StringView(expected.c_str());
		if (!isSame)
			std::printf("    %s: %s != %s\n", _format, result.CStr(), expected.c_str());
		return isSame;
	}
}

TEST(Format, Basic)
{
	CHECK(Format("") == "");
	CHECK(Format("no fields") == "no fields");
	CHECK(Format("{} / {}", 3, 10) == "3 / 10");
	CHECK(Format("{1}{0}{1}", "a", "b") == "bab");
	CHECK(Format("{{{}}} }}{{", 1) == "{1} }{");
	CHECK(Format("{}{}{}", 1, 2, 3) == "123");
	CHECK(Format("한글 {} 끝", "가운데") == "한글 가운데 끝");
}

TEST(Format, Types)
{
	const String text = "string";
	const StringView view = StringView("view!").Left(4);
	char buffer[16] = "buf";
	char* pointer = buffer;
	CHECK(Format("{} {} {} {} {}", text, view, buffer, pointer, "literal") == "string view buf buf literal");
	CHECK(Format("{} {} {}", true, false, 'c') == "true false c");
	CHECK(Format("{} {}", static_cast<unsigned char>(200), static_cast<signed char>(-5)) == "200 -5");
	CHECK(Format("{} {}", 0.1f, 0.1) == "0.1 0.1");
	CHECK(Format("{}", nullptr) == "0x0");
	CHECK(Format("{}", reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1234))) == "0x1234");
	CHECK(Format("{}", std::numeric_limits<long long>::min()) == "-9223372036854775808");
	CHECK(Format("{}", std::numeric_limits<unsigned long long>::max()) == "18446744073709551615");
}

TEST(Format, IntegersMatchStandard)
{
	const char* const formats[] = { "{}", "{:d}", "{:x}", "{:X}", "{:#x}", "{:#X}", "{:b}", "{:#b}", "{:#B}", "{:o}", "{:#o}", "{:+}", "{: }", "{:-}",
		"{:8}", "{:<8}", "{:>8}", "{:^8}", "{:*^9}", "{:08}", "{:+08}", "{:#010x}", "{:<08}", "{:*>+#12x}", "{:070b}", "{:1}" };
	for (const char* format : formats)
	{
		for (const int value : { 0, 1, -1, 42, -42, 255, 1234567, std::numeric_limits<int>::min(), std::numeric_limits<int>::max() })
			CHECK(MatchesStandard(format, value));
		CHECK(MatchesStandard(format, std::numeric_limits<long long>::min()));
		CHECK(MatchesStandard(format, std::numeric_limits<unsigned long long>::max()));
		CHECK(MatchesStandard(format, static_cast<short>(-300)));
	}
}

TEST(Format, FloatsMatchStandard)
{
	using Limits = std::numeric_limits<double>;
	const char* const formats[] = { "{}", "{:.2f}", "{:f}", "{:.0f}", "{:e}", "{:.3e}", "{:g}", "{:.3g}", "{:.3}", "{:+}", "{: .1f}", "{:10.2f}", "{:<10.2f}",
		"{:^10.2f}", "{:010.2f}", "{:+010.2f}", "{:_>12}", "{:.150f}" };
	for (const char* format : formats)
	{
		for (const double value : { 0.0, -0.0, 1.0, -1.5, 0.1, 3.14159265358979, 1e20, 1e-7, 123456.789, Limits::max(), Limits::denorm_min(),
			Limits::infinity(), -Limits::infinity(), Limits::quiet_NaN() })
		{
			CHECK(MatchesStandard(format, value));
			CHECK(MatchesStandard(format, static_cast<float>(value)));
		}
	}
}

TEST(Format, StringsMatchStandard)
{
	for (const char* format : { "{}", "{:s}", "{:8}", "{:>8}", "{:^8}", "{:*^9}", "{:.2}", "{:6.2}", "{:.0}", "{:.100}" })
	{
		for (const char* value : { "", "a", "hello", "longer than fifteen characters" })
			CHECK(MatchesStandard(format, value));
	}
	for (const char* format : { "{}", "{:5}", "{:>5}", "{:*^6}" })
	{
		CHECK(MatchesStandard(format, true));
		CHECK(MatchesStandard(format, 'x'));
	}
}

TEST(Format, KoreanCountsAsOneCharacter)
{
	CHECK(Format("[{:4}]", "가나") == "[가나  ]");
	CHECK(Format("[{:*>4}]", "가나") == "[**가나]");
	CHECK(Format("[{:.1}]", "가나") == "[가]");
}

TEST(Format, CustomType)
{
	CHECK(Format("{}", Point{ 1.0f, 2.5f }) == "(1, 2.5)");
	CHECK(Format("{:.2f}", Point{ 1.0f, 2.5f }) == "(1.00, 2.50)");
	CHECK(Format("[{:^7}]", Tag{}) == "[ <tag> ]");
	CHECK(Format("[{:>14.1f}]", Point{ 1.0f, 2.5f }) == "[    (1.0, 2.5)]");
}

TEST(Format, FormatToAppends)
{
	String text = "hp ";
	FormatTo(text, "{}/{}", 30, 100);
	FormatTo(text, " ({:.1f}%)", 30.0f);
	CHECK(text == "hp 30/100 (30.0%)");

	// 여러 번 재할당되어도 앞부분이 남는다
	String expected = text;
	for (int i = 0; i < 100; ++i)
	{
		FormatTo(text, "[{:>20}]", i);
		expected.Append("[                  ");
		if (i < 10)
			expected.Append(' ');
		expected.Append(ToString(i));
		expected.Append(']');
	}
	CHECK(text == expected);
}
