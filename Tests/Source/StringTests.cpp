// Tests/Source/StringTests.cpp
// String 동작 테스트. 자기 자신의 일부를 넘기는 경우와 할당자 처리를 특히 자세히 본다.
#include <cstring>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>

#include "DreamSTL/String.h"
#include "TestFramework.h"

using DreamSTL::BasicString;
using DreamSTL::String;
using DreamSTL::StringView;

namespace
{
	// 상태(id)가 있는 할당자. 메모리 앞에 id와 크기를 적어 두고, 다른 할당자나 다른 크기로 해제하면 errors를 올린다
	struct TaggedAllocator
	{
		using SizeType = unsigned int;

		static inline int allocations = 0;
		static inline int liveBlocks = 0;
		static inline int errors = 0;

		struct Header
		{
			std::size_t bytes;
			std::size_t id;
		};

		int id = 0;

		static void Reset() { allocations = liveBlocks = errors = 0; }

		[[nodiscard]] void* Allocate(std::size_t _bytes, std::size_t)
		{
			++allocations;
			++liveBlocks;
			Header* header = static_cast<Header*>(::operator new(sizeof(Header) + _bytes));
			header->bytes = _bytes;
			header->id = static_cast<std::size_t>(id);
			return header + 1;
		}

		void Deallocate(void* _ptr, std::size_t _bytes, std::size_t) noexcept
		{
			Header* header = static_cast<Header*>(_ptr) - 1;
			if (header->bytes != _bytes || header->id != static_cast<std::size_t>(id))
				++errors;
			--liveBlocks;
			::operator delete(header);
		}
	};

	using TaggedString = BasicString<TaggedAllocator>;

	// 내용, 길이, '\0' 종료를 한꺼번에 확인
	template<typename A>
	bool Is(const BasicString<A>& _string, const std::string& _expected)
	{
		return _string.Size() == _expected.size()
			&& std::memcmp(_string.CStr(), _expected.data(), _expected.size()) == 0
			&& _string.CStr()[_string.Size()] == '\0'
			&& _string.Size() <= _string.Capacity();
	}
}

static_assert(std::is_nothrow_move_constructible_v<String> && std::is_nothrow_move_assignable_v<String>);
static_assert(!std::is_assignable_v<String&, std::nullptr_t>);

// ---------------------------------------------------------------- 생성 / 대입

TEST(String, DefaultIsEmpty)
{
	String s;
	CHECK(Is(s, ""));
	CHECK(s.Capacity() == 0);
	CHECK(s.CStr() != nullptr);
	CHECK(s.begin() == s.end());
	CHECK(s == "");
	CHECK(StringView(s).Data() != nullptr);
}

TEST(String, Constructors)
{
	CHECK(Is(String("hello"), "hello"));
	CHECK(Is(String(""), ""));
	CHECK(Is(String("hello", 2), "he"));
	CHECK(Is(String(3, 'x'), "xxx"));
	CHECK(Is(String(0, 'x'), ""));
	CHECK(Is(String(StringView("hello").Substring(1, 3)), "ell"));
	CHECK(Is(String("a\0b", 3), std::string("a\0b", 3)));
}

TEST(String, CopyAndMove)
{
	String a("hello");
	String b(a);
	b[0] = 'j';
	CHECK(Is(a, "hello"));
	CHECK(Is(b, "jello"));

	const char* buffer = a.CStr();
	String c(std::move(a));
	CHECK(c.CStr() == buffer);
	CHECK(Is(a, ""));
	a.Append("again");   // 이동된 뒤에도 다시 쓸 수 있다
	CHECK(Is(a, "again"));

	b = c;
	CHECK(Is(b, "hello"));
	b = std::move(c);
	CHECK(b.CStr() == buffer);
	CHECK(Is(c, ""));

	b = String();
	CHECK(Is(b, ""));
}

TEST(String, Assign)
{
	String s;
	s = "hello";
	CHECK(Is(s, "hello"));
	const char* buffer = s.CStr();
	s = StringView("abc");
	CHECK(Is(s, "abc"));
	CHECK(s.CStr() == buffer);   // 용량이 충분하면 다시 할당하지 않는다
	s = "";
	CHECK(Is(s, ""));
	s = "a string that does not fit";
	CHECK(Is(s, "a string that does not fit"));
}

TEST(String, AssignSelf)
{
	String s("hello world");
	String& self = s;
	s = self;
	CHECK(Is(s, "hello world"));
	s = std::move(self);
	CHECK(Is(s, "hello world"));
	s = StringView(s);
	CHECK(Is(s, "hello world"));
	s = s.Substring(3, 6);   // 겹치는 구간을 앞으로 당긴다
	CHECK(Is(s, "lo wor"));
	s = s.CStr() + 3;
	CHECK(Is(s, "wor"));
}

// ---------------------------------------------------------------- 용량

TEST(String, Capacity)
{
	String s;
	s.Reserve(100);
	CHECK(s.Capacity() == 100);
	CHECK(Is(s, ""));

	const char* buffer = s.CStr();
	for (int i = 0; i < 100; ++i)
		s.Append('a');
	CHECK(s.CStr() == buffer);
	CHECK(Is(s, std::string(100, 'a')));

	s.Reserve(10);
	CHECK(s.Capacity() == 100);

	s.Resize(3);
	CHECK(Is(s, "aaa"));
	s.Resize(5, 'b');
	CHECK(Is(s, "aaabb"));
	s.Resize(6);
	CHECK(Is(s, std::string("aaabb\0", 6)));
	s.Resize(300, 'c');
	CHECK(s.Size() == 300 && s[299] == 'c' && s.CStr()[300] == '\0');

	s.Resize(2);
	s.Shrink();
	CHECK(s.Capacity() == 2);
	CHECK(Is(s, "aa"));

	s.Clear();
	CHECK(s.Capacity() == 2);
	CHECK(Is(s, ""));
	s.Shrink();
	CHECK(s.Capacity() == 0);
	CHECK(Is(s, ""));
	s.Resize(0);
	CHECK(Is(s, ""));
}

// ---------------------------------------------------------------- Append / Insert

TEST(String, Append)
{
	String s;
	s.Append("ab").Append('c').Append("");
	s += "de";
	s += 'f';
	s += String("gh");
	CHECK(Is(s, "abcdefgh"));

	std::string expected;
	String grown;
	for (int i = 0; i < 1000; ++i)
	{
		grown.Append(static_cast<char>('a' + i % 26));
		expected += static_cast<char>('a' + i % 26);
	}
	CHECK(Is(grown, expected));
}

TEST(String, AppendSelf)
{
	// 재할당하면서 붙이는 경우와 남은 공간에 붙이는 경우를 모두 지난다
	String s("abc");
	s.Append(s);
	CHECK(Is(s, "abcabc"));
	s.Reserve(100);
	s.Append(s);
	CHECK(Is(s, "abcabcabcabc"));
	s.Append(s.Substring(1, 2));
	CHECK(Is(s, "abcabcabcabcbc"));

	String t("abc");
	t.Reserve(100);
	t.Append(StringView(t.CStr(), t.Size() + 1));   // 끝의 '\0'까지 포함한 뷰
	CHECK(Is(t, std::string("abcabc\0", 7)));
}

TEST(String, Insert)
{
	String s;
	s.Insert(0, "");
	s.Insert(0, "ad");
	s.Insert(1, "bc");
	s.Insert(4, "ef");
	s.Insert(0, "__");
	CHECK(Is(s, "__abcdef"));
	s.Insert(3, " a long text that needs a new buffer ");
	CHECK(Is(s, "__a a long text that needs a new buffer bcdef"));
}

// 삽입 위치와 자기 일부의 모든 조합을 std::string과 비교한다
TEST(String, InsertSelf)
{
	const std::string source = "abcdefg";
	const unsigned int length = 7;
	bool same = true;

	for (unsigned int reserve : { 7u, 100u })   // 재할당 경로, 제자리 경로
	{
		for (unsigned int index = 0; index <= length; ++index)
		{
			for (unsigned int start = 0; start <= length; ++start)
			{
				for (unsigned int count = 0; count <= length - start; ++count)
				{
					String s("abcdefg");
					s.Reserve(reserve);
					s.Insert(index, s.Substring(start, count));

					std::string expected = source;
					expected.insert(index, source.substr(start, count));
					same = same && Is(s, expected);
				}
			}
		}
	}
	CHECK(same);
}

// ---------------------------------------------------------------- RemoveAt / Replace

TEST(String, RemoveAt)
{
	String s("abcdef");
	s.RemoveAt(0);
	CHECK(Is(s, "bcdef"));
	s.RemoveAt(1, 2);
	CHECK(Is(s, "bef"));
	s.RemoveAt(1, 0);
	CHECK(Is(s, "bef"));
	s.RemoveAt(1, String::InvalidIndex);   // 끝까지
	CHECK(Is(s, "b"));
	s.RemoveAt(0);
	CHECK(Is(s, ""));
}

TEST(String, Replace)
{
	String s("a\\b\\c");
	const char* buffer = s.CStr();
	s.Replace("\\", "/");
	CHECK(Is(s, "a/b/c"));
	s.Replace("/", "");
	CHECK(Is(s, "abc"));
	CHECK(s.CStr() == buffer);   // 길어지지 않으면 할당하지 않는다

	s.Replace("x", "yyy");
	CHECK(Is(s, "abc"));
	s.Replace("abc", "abcabc");   // 새로 넣은 내용은 다시 찾지 않는다
	CHECK(Is(s, "abcabc"));
	s.Replace("abc", "a long replacement ");
	CHECK(Is(s, "a long replacement a long replacement "));

	String repeated("aaaaa");
	repeated.Replace("aa", "b");
	CHECK(Is(repeated, "bba"));

	String reserved("a-a");
	reserved.Reserve(100);
	reserved.Replace("a", "bb");
	CHECK(Is(reserved, "bb-bb"));
	CHECK(reserved.Capacity() == 100);

	String empty;
	empty.Replace("a", "b");
	CHECK(Is(empty, ""));
}

TEST(String, ReplaceSelf)
{
	String s("abcab");
	s.Replace(s.Substring(0, 2), s);   // ab -> abcab
	CHECK(Is(s, "abcabcabcab"));

	String shorter("abcabc");
	shorter.Replace(shorter.Substring(0, 3), shorter.Substring(1, 1));   // abc -> b
	CHECK(Is(shorter, "bb"));

	String whole("abc");
	whole.Replace(whole, whole);
	CHECK(Is(whole, "abc"));
}

TEST(String, ChangeCase)
{
	String s("Hello, 한글 [@Z`{]");
	s.ToUpper();
	CHECK(Is(s, "HELLO, 한글 [@Z`{]"));
	s.ToLower();
	CHECK(Is(s, "hello, 한글 [@z`{]"));
}

// ---------------------------------------------------------------- 검색 / 비교 / 결합

TEST(String, ReadOnly)
{
	const String s("hello world");
	CHECK(s.Find("o") == 4);
	CHECK(s.Find("o", 5) == 7);
	CHECK(s.Find(String("xyz")) == String::InvalidIndex);
	CHECK(s.Contains("lo w"));
	CHECK(s.StartsWith("hello") && s.EndsWith("world"));
	CHECK(s.Substring(6) == "world");
	CHECK(s[4] == 'o');

	unsigned int count = 0;
	for (char ch : s)
		count += (ch == 'l');
	CHECK(count == 3);
}

TEST(String, Compare)
{
	const String a("abc");
	const String b("abd");
	const TaggedString other("abc");

	CHECK(a == a && a != b);
	CHECK(a == "abc" && "abc" == a);
	CHECK(a == StringView("abc") && StringView("abc") == a);
	CHECK(a == other && other == a);
	CHECK(a < b && b > a && a <= a);
	CHECK(a < "abd" && "abd" > a);
	CHECK(a < StringView("abd") && StringView("abd") > a);
	CHECK(other < b);
}

TEST(String, Concatenate)
{
	const String a("ab");
	const String b("cd");
	CHECK(Is(a + b, "abcd"));
	CHECK(Is(a + "x", "abx"));
	CHECK(Is("x" + a, "xab"));
	CHECK(Is(StringView("x") + a + "-" + b, "xab-cd"));
	CHECK(Is(String() + String(), ""));
}

TEST(String, Hash)
{
	const String s("hello");
	const std::size_t expected = std::hash<StringView>{}("hello");
	CHECK(std::hash<String>{}(s) == expected);
	CHECK(std::hash<TaggedString>{}(TaggedString("hello")) == expected);
	CHECK(std::hash<String>{}(String()) == std::hash<StringView>{}(StringView()));
}

// ---------------------------------------------------------------- 할당자

TEST(String, StatefulAllocator)
{
	TaggedAllocator::Reset();
	{
		TaggedString a(TaggedAllocator{ 1 });
		TaggedString b(TaggedAllocator{ 2 });
		a = "first string";
		b = "second";
		CHECK(a.GetAllocator().id == 1);   // 문자열만 대입하면 할당자는 그대로

		TaggedString copy(a);
		CHECK(copy.GetAllocator().id == 1);
		CHECK((a + b).GetAllocator().id == 1);
		CHECK((StringView("x") + b).GetAllocator().id == 2);

		b = a;                              // 할당자도 복사된다
		CHECK(b.GetAllocator().id == 1);
		CHECK(Is(b, "first string"));

		TaggedString c(TaggedAllocator{ 3 });
		c = "third";
		b = std::move(c);                   // 할당자도 이동된다
		CHECK(b.GetAllocator().id == 3);
		CHECK(Is(b, "third"));

		b.Append(" and some more text to grow the buffer");
		b.Insert(0, b);
		b.Replace("third", "3");
		b.Shrink();
		TaggedString moved(std::move(b));
		CHECK(moved.GetAllocator().id == 3);
	}
	CHECK(TaggedAllocator::errors == 0);
	CHECK(TaggedAllocator::liveBlocks == 0);
}

TEST(String, AllocationCount)
{
	TaggedAllocator::Reset();
	{
		TaggedString empty;
		TaggedString alsoEmpty("");
		TaggedString copied(empty);
		CHECK(TaggedAllocator::allocations == 0);   // 비어 있으면 할당하지 않는다

		TaggedString a("hello");
		CHECK(TaggedAllocator::allocations == 1);
		TaggedString joined = a + " world";
		CHECK(TaggedAllocator::allocations == 2);   // 결합은 한 번에 할당
		joined.Replace("o", "00");
		CHECK(TaggedAllocator::allocations == 3);
		CHECK(Is(joined, "hell00 w00rld"));
	}
	CHECK(TaggedAllocator::errors == 0);
	CHECK(TaggedAllocator::liveBlocks == 0);
}
