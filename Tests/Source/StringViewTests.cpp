// Tests/Source/StringViewTests.cpp
// StringView 동작 테스트.
//   - static_assert: 컴파일 타임 경로 (단순 반복문)
//   - TEST: 실행 중 경로 (strlen, memcmp, SSE2)
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>

#include "DreamSTL/StringView.h"
#include "TestFramework.h"

using DreamSTL::StringView;

// ---------------------------------------------------------------- 컴파일 타임

static_assert(std::is_trivially_copyable_v<StringView>);

static_assert(StringView().IsEmpty());
static_assert(StringView("hello").Size() == 5);
static_assert(StringView("hello", 2) == "he");
static_assert(StringView("hello")[4] == 'o');
static_assert(StringView("hello").Substring(1, 3) == "ell");
static_assert(StringView("hello").Left(2) == "he");
static_assert(StringView("hello").Right(2) == "lo");
static_assert(StringView(" \t hi \r\n").Trim() == "hi");
static_assert(StringView("abcabc").Find("bc") == 1);
static_assert(StringView("abcabc").Find("bc", 2) == 4);
static_assert(StringView("abcabc").Find("x") == StringView::InvalidIndex);
static_assert(StringView("abcabc").FindLast("bc") == 4);
static_assert(StringView("abcabc").Contains("ca"));
static_assert(StringView("abcabc").StartsWith("abc") && StringView("abcabc").EndsWith("bc"));
static_assert(StringView("abc").Compare("abd") < 0);
static_assert(StringView("abc") < StringView("abcd") && StringView("b") > "abc");
static_assert(StringView("\x80") > StringView("a"));   // 실행 중의 memcmp와 같은 순서 (unsigned)
static_assert(StringView("HeLLo").EqualsIgnoreCase("hEllO"));
static_assert(std::hash<StringView>{}("abc") == std::hash<StringView>{}(StringView("abcd", 3)));

// ---------------------------------------------------------------- 생성 / 접근

TEST(StringView, Construct)
{
	StringView empty;
	CHECK(empty.IsEmpty());
	CHECK(empty.Data() != nullptr);
	CHECK(empty.begin() == empty.end());
	CHECK(empty == "");

	StringView null(nullptr, 0);
	CHECK(null.Data() != nullptr);
	CHECK(null == empty);

	const char buffer[] = { 'a', '\0', 'b' };   // 중간의 '\0'도 그냥 한 글자
	StringView view(buffer, 3);
	CHECK(view.Size() == 3);
	CHECK(view[2] == 'b');
	CHECK(view != "a");

	int sum = 0;
	for (char ch : StringView("abc"))
		sum += ch;
	CHECK(sum == 'a' + 'b' + 'c');
}

// ---------------------------------------------------------------- 부분 문자열

TEST(StringView, Substring)
{
	StringView view("hello world");
	CHECK(view.Substring(6) == "world");
	CHECK(view.Substring(6).Data() == view.Data() + 6);   // 복사하지 않는다
	CHECK(view.Substring(6, 100) == "world");
	CHECK(view.Substring(11).IsEmpty());
	CHECK(view.Left(100) == view);
	CHECK(view.Right(100) == view);
	CHECK(view.Left(0).IsEmpty());
	CHECK(view.Right(0).IsEmpty());
}

TEST(StringView, Trim)
{
	CHECK(StringView("").Trim().IsEmpty());
	CHECK(StringView(" \t\n\v\f\r ").Trim().IsEmpty());
	CHECK(StringView("  a b  ").Trim() == "a b");
	CHECK(StringView(" 한글 ").Trim() == "한글");
}

// ---------------------------------------------------------------- 검색

TEST(StringView, FindEdgeCases)
{
	StringView view("abc");
	CHECK(view.Find("") == 0);
	CHECK(view.Find("", 3) == 3);
	CHECK(view.Find("", 4) == StringView::InvalidIndex);
	CHECK(view.Find("a", 100) == StringView::InvalidIndex);
	CHECK(view.Find("abcd") == StringView::InvalidIndex);
	CHECK(view.Find("abc") == 0);
	CHECK(view.Find("c", 2) == 2);
	CHECK(view.FindLast("") == 3);
	CHECK(view.FindLast("a") == 0);
	CHECK(view.FindLast("abcd") == StringView::InvalidIndex);
	CHECK(StringView().Find("") == 0);
	CHECK(StringView().Find("a") == StringView::InvalidIndex);
	CHECK(StringView("aaaa").FindLast("aa") == 2);
}

// 글자 종류를 2개로 줄여 헛된 후보를 많이 만들고, 모든 시작 위치와 길이를 std::string_view와 비교한다.
// 힙에 딱 맞게 할당하므로 SSE2가 끝을 넘어 읽으면 AddressSanitizer가 잡는다.
TEST(StringView, FindMatchesStd)
{
	unsigned int seed = 12345;
	auto next = [&seed] { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7FFF; };

	bool same = true;
	for (int round = 0; round < 3000; ++round)
	{
		const std::size_t length = next() % 100;
		const std::size_t targetLength = next() % 20;
		char* text = new char[length];
		char* target = new char[targetLength];
		for (std::size_t i = 0; i < length; ++i)
			text[i] = (next() % 4 == 0) ? 'b' : 'a';
		for (std::size_t i = 0; i < targetLength; ++i)
			target[i] = (next() % 4 == 0) ? 'b' : 'a';

		const StringView view(text, static_cast<unsigned int>(length));
		const StringView targetView(target, static_cast<unsigned int>(targetLength));
		const std::string_view stdView(text, length);
		const std::string_view stdTarget(target, targetLength);

		const unsigned int start = next() % 110;
		same = same && view.Find(targetView, start) == static_cast<unsigned int>(stdView.find(stdTarget, start));
		same = same && view.FindLast(targetView) == static_cast<unsigned int>(stdView.rfind(stdTarget));

		delete[] text;
		delete[] target;
	}
	CHECK(same);
}

TEST(StringView, StartsEndsContains)
{
	StringView view("Assets/Hero.fbx");
	CHECK(view.StartsWith("Assets/"));
	CHECK(view.EndsWith(".fbx"));
	CHECK(view.Contains("Hero"));
	CHECK(view.StartsWith("") && view.EndsWith("") && view.Contains(""));
	CHECK(!view.StartsWith("assets"));
	CHECK(!view.EndsWith("a much longer suffix than the view"));
}

// ---------------------------------------------------------------- 비교 / 해시

TEST(StringView, Compare)
{
	CHECK(StringView("abc").Compare("abc") == 0);
	CHECK(StringView("abc").Compare("abcd") < 0);
	CHECK(StringView("b").Compare("abcd") > 0);
	CHECK(StringView("").Compare("a") < 0);
	CHECK(StringView("\x80") > StringView("a"));
	CHECK("abc" == StringView("abc"));
	CHECK("abc" < StringView("abd"));

	CHECK(StringView("HELLO 123").EqualsIgnoreCase("hello 123"));
	CHECK(!StringView("hello").EqualsIgnoreCase("hell"));
	CHECK(!StringView("@").EqualsIgnoreCase("`"));   // 0x20만 다르지만 글자가 아니다
	CHECK(!StringView("[").EqualsIgnoreCase("{"));
}

TEST(StringView, Hash)
{
	std::hash<StringView> hash;
	const std::string copy = "hello";
	CHECK(hash("hello") == hash(StringView(copy.data(), 5)));   // 주소가 아니라 내용으로 계산
	CHECK(hash("hello") != hash("hellp"));
	CHECK(hash("") == hash(StringView()));
}
