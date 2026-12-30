// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/CoreTest/StringTest.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/String.h>

namespace ftk
{
    namespace core_test
    {
        StringTest::StringTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::core_test::StringTest")
        {}

        StringTest::~StringTest()
        {}

        std::shared_ptr<StringTest> StringTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<StringTest>(new StringTest(context));
        }
        
        void StringTest::run()
        {
            _split();
            _format();
            _compare();
            _convert();
            _filler();
            _words();
        }

        void StringTest::_words()
        {
            // Words are letters, digits and underscores; a move goes over
            // what is between them and then over one.
            {
                //                    0    5    10   15
                const std::string s = "shot_010 final.exr";
                FTK_CHECK(8 == wordNext(s, 0));
                FTK_CHECK(8 == wordNext(s, 3));
                FTK_CHECK(14 == wordNext(s, 8));
                FTK_CHECK(18 == wordNext(s, 14));
                FTK_CHECK(18 == wordNext(s, 18));
                FTK_CHECK(18 == wordNext(s, 100));
                FTK_CHECK(15 == wordPrev(s, 18));
                FTK_CHECK(9 == wordPrev(s, 15));
                FTK_CHECK(9 == wordPrev(s, 12));
                FTK_CHECK(0 == wordPrev(s, 9));
                FTK_CHECK(0 == wordPrev(s, 0));

                // The run a position is in: a word, the space between two,
                // or the punctuation between two.
                FTK_CHECK(std::make_pair(size_t(0), size_t(8)) == wordRange(s, 0));
                FTK_CHECK(std::make_pair(size_t(0), size_t(8)) == wordRange(s, 7));
                FTK_CHECK(std::make_pair(size_t(8), size_t(9)) == wordRange(s, 8));
                FTK_CHECK(std::make_pair(size_t(9), size_t(14)) == wordRange(s, 11));
                FTK_CHECK(std::make_pair(size_t(14), size_t(15)) == wordRange(s, 14));
                FTK_CHECK(std::make_pair(size_t(15), size_t(18)) == wordRange(s, 16));
                // At the end, the last run.
                FTK_CHECK(std::make_pair(size_t(15), size_t(18)) == wordRange(s, 18));
            }
            {
                // Several spaces or marks are one run.
                const std::string s = "a   b -- c";
                FTK_CHECK(std::make_pair(size_t(1), size_t(4)) == wordRange(s, 2));
                FTK_CHECK(std::make_pair(size_t(6), size_t(8)) == wordRange(s, 6));
                FTK_CHECK(5 == wordNext(s, 1));
                FTK_CHECK(4 == wordPrev(s, 9));
            }
            {
                // Characters past ASCII are letters, and a move never lands
                // inside one: "caf", a two byte e-acute, a space, a three
                // byte kanji twice.
                const std::string s = "caf\xC3\xA9 \xE6\x84\x9F\xE6\x84\x9F";
                FTK_CHECK(5 == wordNext(s, 0));
                FTK_CHECK(12 == wordNext(s, 5));
                FTK_CHECK(6 == wordPrev(s, 12));
                FTK_CHECK(0 == wordPrev(s, 5));
                FTK_CHECK(std::make_pair(size_t(0), size_t(5)) == wordRange(s, 4));
                FTK_CHECK(std::make_pair(size_t(6), size_t(12)) == wordRange(s, 8));
            }
            {
                const std::string s;
                FTK_CHECK(0 == wordNext(s, 0));
                FTK_CHECK(0 == wordPrev(s, 0));
                FTK_CHECK(std::make_pair(size_t(0), size_t(0)) == wordRange(s, 0));
            }
        }
        
        void StringTest::_split()
        {
            {
                std::string a = "a,b,c";
                auto b = split(a, ',');
                std::string c = join(b, ',');
                FTK_CHECK(a == c);

                a = "a,,c";
                b = split(a, ',', SplitOptions::DiscardEmpty);
                c = join(b, ',');
                FTK_CHECK("a,c" == c);

                a = "a,,c";
                b = split(a, ',', SplitOptions::KeepEmpty);
                c = join(b, ',');
                FTK_CHECK(a == c);

                a = ",a,,c";
                b = split(a, ',', SplitOptions::KeepEmpty);
                c = join(b, ',');
                FTK_CHECK(a == c);

                a = "a,,c,";
                b = split(a, ',', SplitOptions::KeepEmpty);
                c = join(b, ',');
                FTK_CHECK(a == c);

                a = ",,a,,,c,,";
                b = split(a, ',', SplitOptions::KeepEmpty);
                c = join(b, ',');
                FTK_CHECK(a == c);
            }
            {
                std::string a = "a,b.c";
                auto b = split(a, { ',', '.' });
                FTK_CHECK(std::vector<std::string>({ "a", "b", "c" }) == b);

                a = "a,.c";
                b = split(a, { ',', '.' }, SplitOptions::DiscardEmpty);
                FTK_CHECK(std::vector<std::string>({ "a", "c" }) == b);

                a = "a,.c";
                b = split(a, { ',', '.' }, SplitOptions::KeepEmpty);
                FTK_CHECK(std::vector<std::string>({ "a", "", "c" }) == b);

                a = ".a,.c,";
                b = split(a, { ',', '.' }, SplitOptions::KeepEmpty);
                FTK_CHECK(std::vector<std::string>({ "", "a", "", "c", "" }) == b);

                a = "..a,.,c,,";
                b = split(a, { ',', '.' }, SplitOptions::KeepEmpty);
                FTK_CHECK(std::vector<std::string>({ "", "", "a", "", "", "c", "", "" }) == b);
            }
            {
                FTK_CHECK(join({ "a", "b", "c" }, ',') == "a,b,c");
                FTK_CHECK(join({ "a", "b", "c" }, ",.") == "a,.b,.c");
            }
            {
                auto lines = splitLines("");
                FTK_CHECK(lines == std::vector<std::string>({ "" }));
                lines = splitLines("abc");
                FTK_CHECK(lines == std::vector<std::string>({ "abc" }));

                lines = splitLines("abc\n");
                FTK_CHECK(lines == std::vector<std::string>({ "abc", "" }));
                lines = splitLines("\nabc");
                FTK_CHECK(lines == std::vector<std::string>({ "", "abc" }));
                lines = splitLines("\na\nb\nc\n");
                FTK_CHECK(lines == std::vector<std::string>({ "", "a", "b", "c", "" }));

                lines = splitLines("abc\r");
                FTK_CHECK(lines == std::vector<std::string>({ "abc", "" }));
                lines = splitLines("\rabc");
                FTK_CHECK(lines == std::vector<std::string>({ "", "abc" }));
                lines = splitLines("\ra\rb\rc\r");
                FTK_CHECK(lines == std::vector<std::string>({ "", "a", "b", "c", "" }));

                lines = splitLines("abc\r\n");
                FTK_CHECK(lines == std::vector<std::string>({ "abc", "" }));
                lines = splitLines("\r\nabc");
                FTK_CHECK(lines == std::vector<std::string>({ "", "abc" }));
                lines = splitLines("\r\na\r\nb\r\nc\r\n");
                FTK_CHECK(lines == std::vector<std::string>({ "", "a", "b", "c", "" }));
            }
        }
        
        void StringTest::_format()
        {
            {
                FTK_CHECK(toUpper("abc") == "ABC");
                FTK_CHECK(toLower("ABC") == "abc");
            }
            {
                std::string s = "abc";
                removeTrailingNewlines(s);
                FTK_CHECK("abc" == s);
                s = "abc\n";
                removeTrailingNewlines(s);
                FTK_CHECK("abc" == s);
                s = "abc\n\r";
                removeTrailingNewlines(s);
                FTK_CHECK("abc" == s);
            }
            {
                const std::string s("abcdef");
                FTK_CHECK("abcdef" == elide(s, 6));
                FTK_CHECK("abc..." == elide(s, 3));
                FTK_CHECK("..." == elide(s, 0));
            }
        }
        
        void StringTest::_compare()
        {
            {
                FTK_CHECK(!compare("abc", "ABC", CaseCompare::Sensitive));
                FTK_CHECK(compare("abc", "ABC", CaseCompare::Insensitive));
            }
            {
                FTK_CHECK(!contains("abc", "AB", CaseCompare::Sensitive));
                FTK_CHECK(contains("abc", "AB", CaseCompare::Insensitive));
            }
            {
                FTK_CHECK(matchWildcard("render.mov", "*.mov"));
                FTK_CHECK(!matchWildcard("render.mov.bak", "*.mov"));
                FTK_CHECK(matchWildcard("render.mov", "render.???"));
                FTK_CHECK(!matchWildcard("render.exr", "render.????"));
                FTK_CHECK(matchWildcard("last-version.mov", "*last-version*"));
                FTK_CHECK(matchWildcard("a.b.c.mov", "a*c*mov"));
                FTK_CHECK(!matchWildcard("abc", "abcd"));
                FTK_CHECK(matchWildcard("abc", "abc*"));
                FTK_CHECK(matchWildcard("", "*"));
                FTK_CHECK(!matchWildcard("", "?"));
                FTK_CHECK(matchWildcard("", ""));
                FTK_CHECK(!matchWildcard("abc", ""));
                FTK_CHECK(!matchWildcard("Render.MOV", "*.mov"));
                FTK_CHECK(matchWildcard(
                    "Render.MOV", "*.mov", CaseCompare::Insensitive));
            }
        }
        
        void StringTest::_convert()
        {
            {
                const std::string s("abc");
                const std::wstring w = toWide(s);
                FTK_CHECK(s == fromWide(w));
            }
            {
                // Two, three and four byte sequences: e acute, the euro sign
                // and an emoji, which is a surrogate pair in UTF-16.
                const std::string s("a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80z");
                const std::wstring w = toWide(s);
                FTK_CHECK(w.size() == (sizeof(wchar_t) == 2 ? 6 : 5));
                FTK_CHECK(0xE9 == static_cast<char32_t>(w[1]));
                FTK_CHECK(0x20AC == static_cast<char32_t>(w[2]));
                FTK_CHECK(s == fromWide(w));
            }
            {
                // Malformed UTF-8: a stray continuation byte, a byte that
                // never starts a sequence, an overlong encoding, a surrogate
                // and a sequence cut short.
                const std::wstring replacement(1, static_cast<wchar_t>(0xFFFD));
                FTK_CHECK(replacement == toWide("\x80"));
                FTK_CHECK(replacement == toWide("\xFF"));
                FTK_CHECK(replacement == toWide("\xC0\xAF"));
                FTK_CHECK(replacement == toWide("\xED\xA0\x80"));
                FTK_CHECK(replacement == toWide("\xE2\x82"));
                FTK_CHECK(L"a" + replacement + L"b" == toWide("a\xE2\x82" "b"));
            }
            {
                // A lone surrogate, as a Windows file name can hold.
                const std::wstring w(1, static_cast<wchar_t>(0xD800));
                FTK_CHECK("\xEF\xBF\xBD" == fromWide(w));
            }
        }

        void StringTest::_filler()
        {
            {
                _print(getLoremIpsum(100));
            }
        }
    }
}

