// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/Core/String.h>

#include <ftk/Core/Random.h>

#include <algorithm>
#include <cctype>

namespace ftk
{
    std::vector<std::string> split(
        const std::string& s,
        char delimiter,
        SplitOptions options)
    {
        std::vector<std::string> out;
        bool word = false;
        const size_t size = s.size();
        std::size_t wordStart = 0;
        std::size_t i = 0;
        for (; i < size; ++i)
        {
            if (s[i] != delimiter)
            {
                if (!word)
                {
                    word = true;
                    wordStart = i;
                }
            }
            else
            {
                if (word)
                {
                    word = false;
                    out.push_back(s.substr(wordStart, i - wordStart));
                }
                if (SplitOptions::KeepEmpty == options)
                {
                    if ((i > 0 && s[i - 1] == delimiter) || (i == 0))
                    {
                        out.push_back(std::string());
                    }
                    if (i == size - 1)
                    {
                        out.push_back(std::string());
                    }
                }
            }
        }
        if (word)
        {
            out.push_back(s.substr(wordStart, i - wordStart));
        }
        return out;
    }

    std::vector<std::string> split(
        const std::string& s,
        const std::vector<char>& delimiters,
        SplitOptions options)
    {
        std::vector<std::string> out;
        if (delimiters.empty())
        {
            if (!s.empty())
            {
                out.push_back(s);
            }
            return out;
        }

        // Build a 256-entry lookup table for O(1) per-character delimiter check.
        bool isDelim[256] = {};
        for (unsigned char c : delimiters)
        {
            isDelim[c] = true;
        }

        bool word = false;
        const size_t size = s.size();
        std::size_t wordStart = 0;
        std::size_t i = 0;
        for (; i < size; ++i)
        {
            if (!isDelim[static_cast<unsigned char>(s[i])])
            {
                if (!word)
                {
                    word = true;
                    wordStart = i;
                }
            }
            else
            {
                if (word)
                {
                    word = false;
                    out.push_back(s.substr(wordStart, i - wordStart));
                }
                if (SplitOptions::KeepEmpty == options)
                {
                    if ((i > 0 && isDelim[static_cast<unsigned char>(s[i - 1])]) || (i == 0))
                    {
                        out.push_back(std::string());
                    }
                    if (i == size - 1)
                    {
                        out.push_back(std::string());
                    }
                }
            }
        }
        if (word)
        {
            out.push_back(s.substr(wordStart, i - wordStart));
        }
        return out;
    }

    std::vector<std::string> splitLines(const std::string& value)
    {
        std::vector<std::string> out;
        size_t i = 0;
        size_t j = 0;
        const size_t size = value.size();
        while (i < size)
        {
            if ('\r' == value[i] &&
                size > 1 && i < size - 1 &&
                '\n' == value[i + 1])
            {
                if (j < i)
                {
                    out.push_back(value.substr(j, i - j));
                }
                else
                {
                    out.push_back(std::string());
                }
                i += 2;
                j = i;
            }
            else if ('\r' == value[i] || '\n' == value[i])
            {
                if (j < i)
                {
                    out.push_back(value.substr(j, i - j));
                }
                else
                {
                    out.push_back(std::string());
                }
                ++i;
                j = i;
            }
            else
            {
                ++i;
            }
        }
        if (j <= i)
        {
            out.push_back(value.substr(j, i - j + 1));
        }
        return out;
    }

    std::string join(const std::vector<std::string>& values, char delimiter)
    {
        std::string out;
        if (values.empty())
            return out;

        size_t total = values.size() - 1; // delimiters
        for (const auto& v : values)
        {
            total += v.size();
        }
        out.reserve(total);

        const std::size_t size = values.size();
        for (std::size_t i = 0; i < size; ++i)
        {
            out += values[i];
            if (i < size - 1)
            {
                out += delimiter;
            }
        }
        return out;
    }

    std::string join(const std::vector<std::string>& values, const std::string& delimiter)
    {
        std::string out;
        if (values.empty())
        {
            return out;
        }

        size_t total = delimiter.size() * (values.size() - 1); // delimiters
        for (const auto& v : values)
        {
            total += v.size();
        }
        out.reserve(total);

        const std::size_t size = values.size();
        for (std::size_t i = 0; i < size; ++i)
        {
            out += values[i];
            if (i < size - 1)
            {
                out += delimiter;
            }
        }
        return out;
    }

    std::string quotes(const std::vector<std::string>& values)
    {
        std::vector<std::string> tmp;
        for (const auto& value : values)
        {
            tmp.push_back("\"" + value + "\"");
        }
        return join(tmp, ", ");
    }

    std::string toUpper(const std::string& value)
    {
        std::string out;
        out.reserve(value.size());
        for (auto i : value)
        {
            out.push_back(std::toupper(static_cast<unsigned char>(i)));
        }
        return out;
    }

    std::string toLower(const std::string& value)
    {
        std::string out;
        out.reserve(value.size());
        for (auto i : value)
        {
            out.push_back(std::tolower(static_cast<unsigned char>(i)));
        }
        return out;
    }
    
    std::string toSentenceCase(const std::string& value)
    {
        auto s = split(value, ' ');
        if (!s.empty() && !s[0].empty())
        {
            s[0][0] = std::toupper(s[0][0]);
        }
        for (size_t i = 1; i < s.size(); ++i)
        {
            s[i] = toLower(s[i]);
        }
        return join(s, ' ');
    }

    void removeTrailingNewlines(std::string& value)
    {
        size_t size = value.size();
        while (size && ('\n' == value[size - 1] || '\r' == value[size - 1]))
        {
            value.pop_back();
            size = value.size();
        }
    }

    std::string elide(const std::string& value, size_t max, ElideMode mode)
    {
        if (value.size() <= max)
        {
            return value;
        }
        const std::string ellipsis = "...";
        std::string out;
        switch (mode)
        {
        case ElideMode::Left:
            out = ellipsis + value.substr(value.size() - max);
            break;
        case ElideMode::Middle:
        {
            // The odd character, if there is one, goes to the beginning.
            const size_t head = max - max / 2;
            out = value.substr(0, head) + ellipsis +
                value.substr(value.size() - max / 2);
            break;
        }
        case ElideMode::Right:
        default:
            out = value.substr(0, max) + ellipsis;
            break;
        }
        return out;
    }

    bool compare(
        const std::string& a,
        const std::string& b,
        CaseCompare compare)
    {
        switch (compare)
        {
        case CaseCompare::Sensitive:
            return a == b;
        case CaseCompare::Insensitive:
            if (a.size() != b.size())
                return false;
            for (size_t i = 0; i < a.size(); ++i)
            {
                if (std::tolower(static_cast<unsigned char>(a[i])) !=
                    std::tolower(static_cast<unsigned char>(b[i])))
                    return false;
            }
            return true;
        }
        return false;
    }

    bool contains(
        const std::string& input,
        const std::string& substr,
        CaseCompare compare)
    {
        switch (compare)
        {
        case CaseCompare::Sensitive:
            return input.find(substr) != std::string::npos;
        case CaseCompare::Insensitive:
        {
            if (substr.size() > input.size())
                return false;
            const auto it = std::search(
                input.begin(),
                input.end(),
                substr.begin(),
                substr.end(),
                [](unsigned char a, unsigned char b)
                {
                    return std::tolower(a) == std::tolower(b);
                });
            return it != input.end();
        }
        }
        return false;
    }

    bool matchWildcard(
        const std::string& input,
        const std::string& pattern,
        CaseCompare compare)
    {
        const auto eq = [compare](unsigned char a, unsigned char b)
            {
                return CaseCompare::Insensitive == compare ?
                    std::tolower(a) == std::tolower(b) :
                    a == b;
            };
        // Greedy backtracking: a "*" first matches nothing, and when the
        // remainder fails, the most recent "*" takes one more character and
        // the match resumes after it. Only the last "*" ever needs to be
        // revisited, so the state is a single pair of positions.
        size_t i = 0;
        size_t p = 0;
        size_t star = std::string::npos;
        size_t mark = 0;
        while (i < input.size())
        {
            if (p < pattern.size() &&
                ('?' == pattern[p] || eq(pattern[p], input[i])))
            {
                ++i;
                ++p;
            }
            else if (p < pattern.size() && '*' == pattern[p])
            {
                star = p++;
                mark = i;
            }
            else if (star != std::string::npos)
            {
                p = star + 1;
                i = ++mark;
            }
            else
            {
                return false;
            }
        }
        while (p < pattern.size() && '*' == pattern[p])
        {
            ++p;
        }
        return p == pattern.size();
    }

    namespace
    {
        const char32_t replacementChar = 0xFFFD;

        bool isSurrogate(char32_t value)
        {
            return value >= 0xD800 && value <= 0xDFFF;
        }

        //! Decode the UTF-8 sequence at the index and move past it. A
        //! malformed sequence is the replacement character, and decoding
        //! goes on from the first byte that is not part of it.
        char32_t decodeUTF8(const std::string& value, size_t& i)
        {
            const unsigned char lead = static_cast<unsigned char>(value[i]);
            ++i;
            if (lead < 0x80)
            {
                return lead;
            }
            size_t count = 0;
            char32_t out = 0;
            char32_t min = 0;
            if ((lead & 0xE0) == 0xC0)
            {
                count = 1;
                out = lead & 0x1F;
                min = 0x80;
            }
            else if ((lead & 0xF0) == 0xE0)
            {
                count = 2;
                out = lead & 0x0F;
                min = 0x800;
            }
            else if ((lead & 0xF8) == 0xF0)
            {
                count = 3;
                out = lead & 0x07;
                min = 0x10000;
            }
            else
            {
                return replacementChar;
            }
            for (size_t j = 0; j < count; ++j, ++i)
            {
                if (i >= value.size() ||
                    (static_cast<unsigned char>(value[i]) & 0xC0) != 0x80)
                {
                    return replacementChar;
                }
                out = (out << 6) | (static_cast<unsigned char>(value[i]) & 0x3F);
            }
            if (out < min || out > 0x10FFFF || isSurrogate(out))
            {
                return replacementChar;
            }
            return out;
        }

        void encodeUTF8(char32_t value, std::string& out)
        {
            if (value < 0x80)
            {
                out.push_back(static_cast<char>(value));
            }
            else if (value < 0x800)
            {
                out.push_back(static_cast<char>(0xC0 | (value >> 6)));
                out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
            }
            else if (value < 0x10000)
            {
                out.push_back(static_cast<char>(0xE0 | (value >> 12)));
                out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
            }
            else
            {
                out.push_back(static_cast<char>(0xF0 | (value >> 18)));
                out.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
            }
        }
    }

    std::wstring toWide(const std::string& value)
    {
        std::wstring out;
        out.reserve(value.size());
        size_t i = 0;
        while (i < value.size())
        {
            const char32_t c = decodeUTF8(value, i);
            if constexpr (sizeof(wchar_t) == 2)
            {
                // UTF-16, as on Windows: a surrogate pair past the BMP.
                if (c >= 0x10000)
                {
                    const char32_t v = c - 0x10000;
                    out.push_back(static_cast<wchar_t>(0xD800 + (v >> 10)));
                    out.push_back(static_cast<wchar_t>(0xDC00 + (v & 0x3FF)));
                    continue;
                }
            }
            out.push_back(static_cast<wchar_t>(c));
        }
        return out;
    }

    std::string fromWide(const std::wstring& value)
    {
        std::string out;
        out.reserve(value.size());
        for (size_t i = 0; i < value.size(); ++i)
        {
            char32_t c = static_cast<char32_t>(value[i]);
            if constexpr (sizeof(wchar_t) == 2)
            {
                c &= 0xFFFF;
                if (c >= 0xD800 && c <= 0xDBFF && i + 1 < value.size())
                {
                    const char32_t low = static_cast<char32_t>(value[i + 1]) & 0xFFFF;
                    if (low >= 0xDC00 && low <= 0xDFFF)
                    {
                        c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                        ++i;
                    }
                }
            }
            // A lone surrogate, as a Windows file name can hold, or a value
            // past Unicode.
            if (isSurrogate(c) || c > 0x10FFFF)
            {
                c = replacementChar;
            }
            encodeUTF8(c, out);
        }
        return out;
    }

    std::string boolLabel(bool value)
    {
        return value ? "True" : "False";
    }

    bool toBool(const std::string& value)
    {
        return compare(value, "True", CaseCompare::Insensitive);
    }

    std::vector<std::string> getLoremIpsum()
    {
        return
        {
            "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.",
            "Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.",
            "Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur.",
            "Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt mollit anim id est laborum."
        };
    }

    namespace
    {
        const size_t randSize = 20;
        const size_t sentencesInAParagraph = 5;
    }

    std::string getLoremIpsum(size_t lineCount)
    {
        std::string out;

        const std::vector<std::string> lines = getLoremIpsum();

        Random rand;
        std::vector<size_t> rands;
        std::vector<bool> paragraphs;
        for (size_t i = 0; i < randSize; ++i)
        {
            rands.push_back(rand.getI(1, lines.size() - 1));
            paragraphs.push_back(
                sentencesInAParagraph == rand.getI(sentencesInAParagraph));
        }

        size_t counter = 0;
        for (size_t i = 0; i < lineCount; ++i)
        {
            counter += rands[i % randSize];
            out.append(lines[counter % lines.size()]);
            if (i < lineCount - 1)
            {
                //! \todo Remove this newline when text wrapping is supported.
                out.push_back('\n');

                if (paragraphs[i % randSize])
                {
                    out.push_back('\n');
                }
            }
        }
        return out;
    }
}

namespace ftk
{
    namespace
    {
        inline bool utf8Continuation(char value)
        {
            return (static_cast<unsigned char>(value) & 0xC0) == 0x80;
        }
    }

    size_t utf8Next(const std::string& value, size_t byteIndex)
    {
        size_t out = byteIndex;
        if (out < value.size())
        {
            ++out;
            while (out < value.size() && utf8Continuation(value[out]))
            {
                ++out;
            }
        }
        return out;
    }

    size_t utf8Prev(const std::string& value, size_t byteIndex)
    {
        size_t out = std::min(byteIndex, value.size());
        if (out > 0)
        {
            --out;
            while (out > 0 && utf8Continuation(value[out]))
            {
                --out;
            }
        }
        return out;
    }

    size_t utf8Align(const std::string& value, size_t byteIndex)
    {
        size_t out = std::min(byteIndex, value.size());
        while (out > 0 && out < value.size() && utf8Continuation(value[out]))
        {
            --out;
        }
        return out;
    }

    namespace
    {
        enum class WordClass
        {
            Word,
            Space,
            Other
        };

        WordClass wordClass(char c)
        {
            const unsigned char u = static_cast<unsigned char>(c);
            // Every byte of a character past ASCII has its top bit set.
            if (u >= 0x80 || std::isalnum(u) || '_' == c)
            {
                return WordClass::Word;
            }
            return std::isspace(u) ? WordClass::Space : WordClass::Other;
        }
    }

    size_t wordPrev(const std::string& value, size_t byteIndex)
    {
        size_t out = std::min(byteIndex, value.size());
        while (out > 0 && wordClass(value[out - 1]) != WordClass::Word)
        {
            --out;
        }
        while (out > 0 && WordClass::Word == wordClass(value[out - 1]))
        {
            --out;
        }
        return out;
    }

    size_t wordNext(const std::string& value, size_t byteIndex)
    {
        size_t out = std::min(byteIndex, value.size());
        while (out < value.size() && wordClass(value[out]) != WordClass::Word)
        {
            ++out;
        }
        while (out < value.size() && WordClass::Word == wordClass(value[out]))
        {
            ++out;
        }
        return out;
    }

    std::pair<size_t, size_t> wordRange(const std::string& value, size_t byteIndex)
    {
        std::pair<size_t, size_t> out(0, 0);
        if (!value.empty())
        {
            const size_t i = std::min(byteIndex, value.size() - 1);
            const WordClass c = wordClass(value[i]);
            out.first = i;
            while (out.first > 0 && wordClass(value[out.first - 1]) == c)
            {
                --out.first;
            }
            out.second = i + 1;
            while (out.second < value.size() && wordClass(value[out.second]) == c)
            {
                ++out.second;
            }
        }
        return out;
    }

    size_t utf8Count(const std::string& value, size_t byteCount)
    {
        size_t out = 0;
        const size_t max = std::min(byteCount, value.size());
        for (size_t i = 0; i < max; i = utf8Next(value, i))
        {
            ++out;
        }
        return out;
    }
}
