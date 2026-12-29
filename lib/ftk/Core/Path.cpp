// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/Core/Path.h>

#include <ftk/Core/Error.h>
#include <ftk/Core/String.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <list>
#include <sstream>
#include <unordered_map>

namespace ftk
{
    std::filesystem::path toFileSystem(const std::string& value)
    {
#if defined(__cpp_char8_t)
        return std::filesystem::path(
            std::u8string(value.begin(), value.end()));
#else
        return std::filesystem::u8path(value);
#endif // __cpp_char8_t
    }

    std::string fromFileSystem(const std::filesystem::path& value)
    {
        // Under C++17 u8string() is a std::string and this is a copy;
        // under C++20 it is a std::u8string and the iterators convert
        // the characters.
        const auto u8 = value.u8string();
        return std::string(u8.begin(), u8.end());
    }

    std::string fromFileSystemGeneric(const std::filesystem::path& value)
    {
        const auto u8 = value.generic_u8string();
        return std::string(u8.begin(), u8.end());
    }

    std::vector<std::string> split(std::filesystem::path path)
    {
        std::list<std::string> out;
        const std::filesystem::path root = path.root_path();
        while (!path.empty() && path != root)
        {
            if (!path.filename().empty())
            {
                out.push_front(fromFileSystem(path.filename()));
            }
            path = path.parent_path();
        }
        if (!path.empty())
        {
            out.push_front(fromFileSystem(path));
        }
        return std::vector<std::string>(out.begin(), out.end());
    }

    std::string appendSeparator(const std::string& value)
    {
        // An empty directory means the current one. There is no separator to
        // find, so the search below would fall through and add one, turning
        // "" + "render.tif" into the absolute "/render.tif".
        if (value.empty())
        {
            return value;
        }
        std::string out = value;
        auto pos = out.find_first_of('/');
        if (pos != std::string::npos)
        {
            if (!out.empty() && out.back() != '/')
            {
                out.push_back('/');
            }
        }
        else
        {
            pos = out.find_first_of('\\');
            if (pos != std::string::npos)
            {
                if (!out.empty() && out.back() != '\\')
                {
                    out.push_back('\\');
                }
            }
            else
            {
                out.push_back('/');
            }
        }
        return out;
    }

    FTK_ENUM_IMPL(
        UserPath,
        "Home",
        "Desktop",
        "Documents",
        "Downloads",
        "Config");

    TmpDir::TmpDir() :
        _path(createTmpDir())
    {}

    TmpDir::~TmpDir()
    {
        remove();
    }

    const std::filesystem::path& TmpDir::getPath() const
    {
        return _path;
    }

    void TmpDir::remove()
    {
        if (!_path.empty())
        {
            std::filesystem::remove_all(_path);
            _path = std::filesystem::path();
        }
    }

    std::string toString(int64_t frame, int pad)
    {
        std::stringstream ss;
        if (pad > 0)
        {
            // The padding is the number of digits, and the sign goes in
            // front of it rather than being padded around: four digits of
            // minus one is "-0001", not "00-1".
            ss << std::internal << std::setfill('0');
            ss << std::setw(frame < 0 ? pad + 1 : pad);
        }
        ss << frame;
        return ss.str();
    }

    FrameSeq::FrameSeq(const RangeI64& range, int inc) :
        range(range),
        inc(inc)
    {}

    FrameSeq::FrameSeq(int64_t min, int64_t max, int inc) :
        range(min, max),
        inc(inc)
    {}

    FrameSeq::FrameSeq(int64_t frame) :
        range(frame, frame),
        inc(1)
    {}

    std::vector<FrameSeq> toFrameSeq(const std::vector<int64_t>& value)
    {
        std::vector<FrameSeq> out;
        std::vector<int64_t> tmp = value;
        std::sort(tmp.begin(), tmp.end());
        tmp.erase(std::unique(tmp.begin(), tmp.end()), tmp.end());
        for (size_t i = 0; i < tmp.size(); ++i)
        {
            size_t j = i + 2;
            for (;
                j < tmp.size() && tmp[j] - tmp[j - 1] == tmp[i + 1] - tmp[i];
                ++j)
            {}
            if (j > i + 2)
            {
                out.push_back(FrameSeq(tmp[i], tmp[j - 1], static_cast<int>(tmp[i + 1] - tmp[i])));
                i = j - 1;
            }
            else
            {
                j = i + 1;
                for (;
                    j < tmp.size() && tmp[j] - tmp[j - 1] == tmp[i + 1] - tmp[i];
                    ++j)
                {
                }
                if (j > i + 1)
                {
                    out.push_back(FrameSeq(tmp[i], tmp[j - 1], static_cast<int>(tmp[i + 1] - tmp[i])));
                    i = j - 1;
                }
                else
                {
                    out.push_back(FrameSeq(tmp[i], tmp[i]));
                }
            }
        }
        return out;
    }

    std::vector<int64_t> toFrames(const FrameSeq& value)
    {
        std::vector<int64_t> out;
        const int64_t inc = value.inc > 0 ? value.inc : 1;
        for (int64_t frame = value.range.min(); frame <= value.range.max(); frame += inc)
        {
            out.push_back(frame);
        }
        return out;
    }

    std::vector<int64_t> toFrames(const std::vector<FrameSeq>& value)
    {
        std::vector<int64_t> out;
        for (const auto& i : value)
        {
            const auto frames = toFrames(i);
            out.insert(out.end(), frames.begin(), frames.end());
        }
        return out;
    }

    namespace
    {
        int64_t seqInc(const FrameSeq& value)
        {
            return value.inc > 0 ? value.inc : 1;
        }

        bool seqContains(const FrameSeq& value, int64_t frame)
        {
            return
                frame >= value.range.min() &&
                frame <= value.range.max() &&
                0 == (frame - value.range.min()) % seqInc(value);
        }

        // Merge a sequence with the one that follows it when together they
        // form a single sequence with a constant increment. A sequence holding
        // one frame has no increment of its own, so it takes the increment of
        // whichever neighbor it is merged with.
        void mergeSeq(std::vector<FrameSeq>& seqs, size_t i)
        {
            if (i + 1 >= seqs.size())
            {
                return;
            }
            FrameSeq& a = seqs[i];
            const FrameSeq& b = seqs[i + 1];
            const int64_t inc = a.range.equal() ?
                b.range.min() - a.range.min() :
                seqInc(a);
            if (inc <= 0 ||
                b.range.min() != a.range.max() + inc ||
                (!b.range.equal() && seqInc(b) != inc))
            {
                return;
            }
            a.range = RangeI64(a.range.min(), b.range.max());
            a.inc = static_cast<int>(inc);
            seqs.erase(seqs.begin() + i + 1);
        }
    }

    void addFrame(std::vector<FrameSeq>& seqs, int64_t frame)
    {
        // Find the first sequence starting after the frame.
        const size_t i = std::upper_bound(
            seqs.begin(),
            seqs.end(),
            frame,
            [](int64_t frame, const FrameSeq& seq)
            {
                return frame < seq.range.min();
            }) - seqs.begin();

        // Try extending the preceding sequence.
        if (i > 0)
        {
            FrameSeq& prev = seqs[i - 1];
            if (seqContains(prev, frame))
            {
                return;
            }
            if (frame > prev.range.max())
            {
                const int64_t inc = prev.range.equal() ?
                    frame - prev.range.min() :
                    seqInc(prev);
                if (frame == prev.range.max() + inc)
                {
                    prev.range = RangeI64(prev.range.min(), frame);
                    prev.inc = static_cast<int>(inc);
                    mergeSeq(seqs, i - 1);
                    return;
                }
            }
            else
            {
                // The frame falls within the preceding sequence but off its
                // increment, so that sequence has to be split. Rebuild it
                // along with its neighbors, since splitting it can leave
                // pieces that belong with them.
                const size_t begin = i >= 2 ? i - 2 : 0;
                const size_t end = std::min(i + 1, seqs.size());
                std::vector<int64_t> frames;
                frames.push_back(frame);
                for (size_t j = begin; j < end; ++j)
                {
                    const std::vector<int64_t> tmp = toFrames(seqs[j]);
                    frames.insert(frames.end(), tmp.begin(), tmp.end());
                }
                const std::vector<FrameSeq> split = toFrameSeq(frames);
                seqs.erase(seqs.begin() + begin, seqs.begin() + end);
                seqs.insert(seqs.begin() + begin, split.begin(), split.end());
                return;
            }
        }

        // Try extending the following sequence backwards.
        if (i < seqs.size())
        {
            FrameSeq& next = seqs[i];
            const int64_t inc = next.range.equal() ?
                next.range.min() - frame :
                seqInc(next);
            if (inc > 0 && frame == next.range.min() - inc)
            {
                next.range = RangeI64(frame, next.range.max());
                next.inc = static_cast<int>(inc);
                if (i > 0)
                {
                    mergeSeq(seqs, i - 1);
                }
                return;
            }
        }

        seqs.insert(seqs.begin() + i, FrameSeq(frame));
    }

    size_t getFrameCount(const FrameSeq& value)
    {
        const int64_t inc = seqInc(value);
        return static_cast<size_t>(
            (value.range.max() - value.range.min()) / inc + 1);
    }

    size_t getFrameCount(const std::vector<FrameSeq>& value)
    {
        size_t out = 0;
        for (const auto& i : value)
        {
            out += getFrameCount(i);
        }
        return out;
    }

    std::optional<RangeI64> getRange(const std::vector<FrameSeq>& value)
    {
        std::optional<RangeI64> out;
        for (const auto& i : value)
        {
            out = out.has_value() ? expand(out.value(), i.range) : i.range;
        }
        return out;
    }

    int64_t getStep(const std::vector<FrameSeq>& value)
    {
        int64_t out = 0;
        const auto smallest = [&out](int64_t step)
            {
                if (step > 0 && (0 == out || step < out))
                {
                    out = step;
                }
            };
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (!value[i].range.equal())
            {
                smallest(value[i].inc);
            }
            if (i > 0)
            {
                smallest(value[i].range.min() - value[i - 1].range.max());
            }
        }
        return out > 0 ? out : 1;
    }

    size_t getMissingCount(const std::vector<FrameSeq>& value)
    {
        size_t out = 0;
        if (const auto range = getRange(value))
        {
            const int64_t step = getStep(value);
            const int64_t expected = (range->max() - range->min()) / step + 1;
            const int64_t count = static_cast<int64_t>(getFrameCount(value));
            out = expected > count ? static_cast<size_t>(expected - count) : 0;
        }
        return out;
    }

    std::vector<FrameSeq> getMissing(const std::vector<FrameSeq>& value)
    {
        std::vector<FrameSeq> out;
        if (const auto range = getRange(value))
        {
            const int64_t step = getStep(value);
            const std::vector<int64_t> have = toFrames(value);
            size_t i = 0;
            for (int64_t frame = range->min(); frame <= range->max(); frame += step)
            {
                while (i < have.size() && have[i] < frame)
                {
                    ++i;
                }
                if (i >= have.size() || have[i] != frame)
                {
                    addFrame(out, frame);
                }
            }
        }
        return out;
    }

    std::string getLabel(const FrameSeq& value, int pad)
    {
        std::stringstream ss;
        if (value.range.equal())
        {
            ss << toString(value.range.min(), pad);
        }
        else
        {
            ss << toString(value.range.min(), pad) << "-" <<
                toString(value.range.max(), pad);
            if (value.inc > 1)
            {
                ss << ":" << value.inc;
            }
        }
        return ss.str();
    }

    std::string getLabel(const std::vector<FrameSeq>& value, int pad)
    {
        std::vector<std::string> tmp;
        for (const auto& i : value)
        {
            tmp.push_back(getLabel(i, pad));
        }
        return join(tmp, ',');
    }

    Path::Path(
        const std::string& value,
        const PathOptions& options) :
        _path(value),
        _options(options)
    {
        _parse(options);
    }

    Path::Path(
        const std::string& dir,
        const std::string& fileName,
        const PathOptions& options) :
        _path(appendSeparator(dir) + fileName),
        _options(options)
    {
        _parse(options);
    }

    void Path::setOptions(const PathOptions& value)
    {
        _options = value;
        _parse(_options);
    }

    void Path::setProtocol(const std::string& value)
    {
        _path = value + getDir() + getBase() + getNum() + getExt() + getRequest();
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setDir(const std::string& value)
    {
        _path = getProtocol() + value + getBase() + getNum() + getExt() + getRequest();
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setBase(const std::string& value)
    {
        _path = getProtocol() + getDir() + value + getNum() + getExt() + getRequest();
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setNum(const std::string& value)
    {
        _path = getProtocol() + getDir() + getBase() + value + getExt() + getRequest();
        // The padding is the new number's, as written.
        _pad = 0;
        // Re-parse without preserving the old frame range: for a numeric value
        // _parse derives the matching range, and for a "####" placeholder (or an
        // empty value) _parse leaves _frames untouched, keeping an existing range.
        _parse(_options);
    }

    void Path::setPad(int value)
    {
        _pad = value;
        std::string num = getNum();
        if (!num.empty())
        {
            num = toString(std::atoll(num.c_str()), _pad);
        }
        _path = getProtocol() + getDir() + getBase() + num + getExt() + getRequest();
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setExt(const std::string& value)
    {
        _path = getProtocol() + getDir() + getBase() + getNum() + value + getRequest();
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setRequest(const std::string& value)
    {
        _path = getProtocol() + getDir() + getBase() + getNum() + getExt() + value;
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setFileName(const std::string& value)
    {
        _path = getProtocol() + getDir() + value + getRequest();
        _pad = 0;
        const std::vector<FrameSeq> tmp = _seq;
        _parse(_options);
        _setSeq(tmp);
    }

    void Path::setFrames(const RangeI64& value)
    {
        _seq = { FrameSeq(value) };
        _frames = value;
    }

    void Path::setSeq(const std::vector<FrameSeq>& value)
    {
        _setSeq(value);
    }

    bool Path::addSeq(const Path& other)
    {
        bool out = seq(other);
        if (out)
        {
            std::vector<FrameSeq> seq = _seq;
            for (const auto& i : other._seq)
            {
                for (int64_t frame : toFrames(i))
                {
                    addFrame(seq, frame);
                }
            }
            const int pad = std::max(_pad, other._pad);
            if (seq != _seq || pad != _pad || hasSeqWildcard())
            {
                _pad = pad;
                if (!seq.empty())
                {
                    // setNum() re-derives the sequence from the (single-frame)
                    // number string, so restore the merged sequence afterwards.
                    setNum(toString(seq.front().range.min(), _pad));
                }
                _setSeq(seq);
            }
        }
        return out;
    }

    void Path::normalizeSeq()
    {
        if (_seq.size() > 1)
        {
            _setSeq(toFrameSeq(toFrames(_seq)));
        }
    }

    bool Path::isAbs() const
    {
        bool out = false;
        if (hasDir())
        {
            const std::string dir = getDir();
            if (getPathSeparators().find_first_of(dir[0]) != std::string::npos)
            {
                out = true;
            }
            else if (dir.size() > 1 &&
                ((dir[0] >= 'A' && dir[0] <= 'Z') ||
                 (dir[0] >= 'a' && dir[0] <= 'z')) &&
                ':' == dir[1])
            {
                out = true;
            }
        }
        return out;
    }

    bool Path::testExt(const std::vector<std::string>& exts) const
    {
        return !exts.empty() ?
            std::find(exts.begin(), exts.end(), toLower(getExt())) != exts.end() :
            true;
    }

    std::string Path::getNumbers()
    {
        return "0123456789#";
    }

    std::string Path::getPathSeparators()
    {
        return "/\\";
    }

    void Path::_parse(const PathOptions& options)
    {
        // The parts are found anew: one the path no longer has would
        // otherwise be kept from before (an empty directory still had the
        // old one, an empty extension still counted). The padding stays,
        // for setPad(); the setters that replace the number reset it.
        _protocol = _invalid;
        _dir = _invalid;
        _base = _invalid;
        _num = _invalid;
        _ext = _invalid;
        _request = _invalid;

        // Find the request.
        size_t size = _path.size();
        size_t requestPos = std::string::npos;
        if (size > 0)
        {
            for (int i = 0; i < static_cast<int>(size); ++i)
            {
                if ('?' == _path[i])
                {
                    requestPos = i;
                    break;
                }
            }
        }
        if (requestPos != std::string::npos)
        {
            const size_t sizeTmp = size - requestPos;
            _request = std::pair<size_t, size_t>(requestPos, sizeTmp);
            size -= sizeTmp;
        }

        // Find the protocol.
        size_t protocolEnd = std::string::npos;
        size_t protocolSize = 0;
        if (size > 2)
        {
            for (int i = 0; i < static_cast<int>(size) - 3; ++i)
            {
                if (':' == _path[i] &&
                    '/' == _path[i + 1] &&
                    '/' == _path[i + 2])
                {
                    protocolEnd = i + 2;
                    protocolSize = protocolEnd + 1;
                    break;
                }
            }
        }
        if (protocolEnd != std::string::npos)
        {
            _protocol = std::pair<size_t, size_t>(0, protocolSize);
        }

        // Find the directory.
        const std::string pathSeparators = getPathSeparators();
        size_t dirEnd = std::string::npos;
        size_t dirSize = 0;
        if (size > 0)
        {
            for (int i = static_cast<int>(size) - 1; i >= static_cast<int>(protocolSize); --i)
            {
                if (pathSeparators.find(_path[i]) != std::string::npos)
                {
                    dirEnd = i;
                    dirSize = dirEnd + 1 - protocolSize;
                    break;
                }
            }
        }
        if (std::string::npos == dirEnd &&
            size > 1 &&
            ((_path[0] >= 'A' && _path[0] <= 'Z') ||
             (_path[0] >= 'a' && _path[0] <= 'z')) &&
            ':' == _path[1])
        {
            dirEnd = 1;
            dirSize = 2;
            _dir = std::pair<size_t, size_t>(0, dirSize);
        }
        else if (dirEnd != std::string::npos)
        {
            _dir = std::pair<size_t, size_t>(protocolSize, dirSize);
        }
        const size_t protocolDirSize = protocolSize + dirSize;

        // Find the extension.
        size_t extPos = std::string::npos;
        if (size > 0)
        {
            for (int i = static_cast<int>(size) - 1; i >= static_cast<int>(protocolDirSize); --i)
            {
                if ('.' == _path[i])
                {
                    extPos = i;
                    break;
                }
            }
        }
        if (extPos != std::string::npos &&
            extPos > protocolDirSize &&
            extPos < size - 1)
        {
            const size_t sizeTmp = size - extPos;
            _ext = std::pair<size_t, size_t>(extPos, sizeTmp);
            size -= sizeTmp;
        }

        // Find the number.
        const std::string numbers = getNumbers();
        size_t numPos = std::string::npos;
        if (size > 0)
        {
            for (int i = static_cast<int>(size) - 1; i >= static_cast<int>(protocolDirSize); --i)
            {
                if (numbers.find(_path[i]) != std::string::npos)
                {
                    numPos = i;
                }
                else
                {
                    break;
                }
            }
            if (numPos != std::string::npos &&
                size - numPos > options.seqMaxDigits)
            {
                numPos = std::string::npos;
            }
            // A minus in front of the digits is a sign, unless the digits
            // are padded with zeros: nobody writes "-0000001" to mean minus
            // one, while "shot-0000001.exr" is an everyday name and the
            // minus belongs to the base of it.
            if (options.seqNegative &&
                numPos != std::string::npos &&
                numPos > protocolDirSize &&
                '-' == _path[numPos - 1] &&
                '0' != _path[numPos])
            {
                --numPos;
            }
        }
        if (numPos != std::string::npos)
        {
            const size_t sizeTmp = size - numPos;
            _num = std::pair<size_t, size_t>(numPos, sizeTmp);
            if ('0' == _path[numPos])
            {
                _pad = static_cast<int>(sizeTmp);
            }
            else if ('#' == _path[numPos])
            {
                _pad = static_cast<int>(sizeTmp);
            }
            if (_path[numPos] != '#')
            {
                const int64_t frame = std::atoll(getNum().c_str());
                _seq = { FrameSeq(frame) };
                _frames = RangeI64(frame, frame);
            }
            size -= sizeTmp;
        }

        // Find the base name.
        if (size - protocolDirSize > 0)
        {
            _base = std::pair<size_t, size_t>(
                protocolDirSize,
                size - protocolDirSize);
        }
    }

    void Path::_setSeq(const std::vector<FrameSeq>& value)
    {
        _seq = value;
        _frames = getRange(_seq);
    }

    FTK_ENUM_IMPL(
        DirListSort,
        "Name",
        "Extension",
        "Size",
        "Time");

    std::vector<DirEntry> dirList(
        const std::filesystem::path& dir,
        const DirListOptions& options)
    {
        std::vector<DirEntry> out;
        PathOptions pathOptions;
        pathOptions.seqNegative = options.seqNegative;
        pathOptions.seqMaxDigits = options.seqMaxDigits;

        // The sequences are gathered and then made, once each: which entry
        // a file's sequence is, by its name without the number, and the
        // frames and the widest padding found for it. Adding each file to
        // its sequence as it was read merged it into the ranges so far,
        // which the order a directory is read in keeps in pieces, and looked
        // through every entry for the one to add it to: a directory of a
        // hundred and eighty thousand frames took seven seconds to list, six
        // of them here.
        struct Seq
        {
            size_t entry = 0;
            std::vector<int64_t> frames;
            int pad = 0;
        };
        std::vector<Seq> seqs;
        std::unordered_map<std::string, size_t> seqIndex;
        const auto seqKey = [](const Path& path)
        {
            return path.getBase() + '\n' + path.getExt();
        };
        const auto seqFrames = [](Seq& seq, const Path& path)
        {
            for (const auto& i : path.getSeq())
            {
                const auto frames = toFrames(i);
                seq.frames.insert(seq.frames.end(), frames.begin(), frames.end());
            }
            seq.pad = std::max(seq.pad, path.getPad());
        };

        try
        {
            // What the entries already know is used: the type comes with
            // the directory read, and one refresh gives the size and the
            // date together. Asking by path instead was three questions to
            // the file system for every file, which on a network share
            // from a tablet was seconds for a sequence of a few hundred
            // frames, and the browser listing and the sequence gathering
            // both go through here.
            std::error_code ec;
            for (const auto& i : std::filesystem::directory_iterator(dir))
            {
                const Path path(fromFileSystem(i.path()), pathOptions);
                const std::string fileName = fromFileSystem(i.path().filename());

                // Apply filters.
                bool keep = true;
                if (keep && !options.hidden && isDotFile(fileName))
                {
                    keep = false;
                }
                const bool isDir = i.is_directory(ec);
                if (keep && !isDir && !options.filterExt.empty())
                {
                    keep = std::find(
                        options.filterExt.begin(),
                        options.filterExt.end(),
                        toLower(path.getExt())) !=
                        options.filterExt.end();
                }
                if (keep && !options.filter.empty() &&
                    !(isDir && options.depth > 1))
                {
                    keep =
                        options.filter.find_first_of("*?") !=
                            std::string::npos ?
                        matchWildcard(
                            fileName,
                            options.filter,
                            CaseCompare::Insensitive) :
                        contains(
                            fileName,
                            options.filter,
                            CaseCompare::Insensitive);
                }
                if (keep && options.filterFiles && !isDir)
                {
                    keep = false;
                }

                if (keep)
                {
                    std::filesystem::directory_entry entry = i;
                    entry.refresh(ec);
                    const uintmax_t size = isDir ? 0 : entry.file_size(ec);
                    const auto time = entry.last_write_time(ec);

                    // Check for sequences: a numbered file joins the entry
                    // of the first file with its name, as Path::seq() has
                    // it.
                    bool seq = false;
                    const bool seqFile =
                        !isDir && options.seq && path.testExt(options.seqExts);
                    if (seqFile && path.hasNum())
                    {
                        if (const auto j = seqIndex.find(seqKey(path));
                            j != seqIndex.end())
                        {
                            seq = true;
                            Seq& s = seqs[j->second];
                            seqFrames(s, path);
                            DirEntry& entry = out[s.entry];
                            entry.size += size;
                            entry.time = std::max(entry.time, time);
                        }
                    }

                    if (!seq)
                    {
                        // Add the entry.
                        if (seqFile && (path.hasNum() || "#" == path.getNum()))
                        {
                            const std::string key = seqKey(path);
                            if (seqIndex.find(key) == seqIndex.end())
                            {
                                seqIndex[key] = seqs.size();
                                Seq s;
                                s.entry = out.size();
                                seqFrames(s, path);
                                seqs.push_back(std::move(s));
                            }
                        }
                        out.push_back({ path, isDir, size, time });
                    }
                }
            }
        }
        catch (const std::exception&)
        {}

        // The directory is not listed in any particular order, so the
        // sequences are only grouped once every frame has been found. The
        // entry names the first frame, at the widest padding.
        for (auto& i : seqs)
        {
            if (i.frames.size() < 2)
                continue;
            std::sort(i.frames.begin(), i.frames.end());
            i.frames.erase(
                std::unique(i.frames.begin(), i.frames.end()),
                i.frames.end());
            const std::vector<FrameSeq> frameSeq = toFrameSeq(i.frames);
            Path& path = out[i.entry].path;
            path.setNum(toString(frameSeq.front().range.min(), i.pad));
            path.setSeq(frameSeq);
        }

        // Sort the entries.
        std::function<int(const DirEntry& a, const DirEntry& b)> sort;
        switch (options.sort)
        {
        case DirListSort::Name:
            sort = [](const DirEntry& a, const DirEntry& b)
                {
                    return a.path.getFileName() < b.path.getFileName();
                };
            break;
        case DirListSort::Extension:
            sort = [](const DirEntry& a, const DirEntry& b)
                {
                    return a.path.getExt() < b.path.getExt();
                };
            break;
        case DirListSort::Size:
            sort = [](const DirEntry& a, const DirEntry& b)
                {
                    return a.size < b.size;
                };
            break;
        case DirListSort::Time:
            sort = [](const DirEntry& a, const DirEntry& b)
                {
                    return a.time < b.time;
                };
            break;
        default: break;
        }
        if (sort)
        {
            if (options.sortReverse)
            {
                std::sort(out.rbegin(), out.rend(), sort);
            }
            else
            {
                std::sort(out.begin(), out.end(), sort);
            }
        }

        // Sort the directories.
        std::stable_sort(
            out.begin(),
            out.end(),
            [](const DirEntry& a, const DirEntry& b)
            {
                return a.isDir > b.isDir;
            });

        // List the deeper levels, each directory's entries following its
        // own. This happens after the sorting so the traversal order is
        // the sorted order, the same every time.
        if (options.depth > 1)
        {
            DirListOptions childOptions = options;
            childOptions.depth = options.depth - 1;
            std::vector<DirEntry> merged;
            for (const auto& entry : out)
            {
                merged.push_back(entry);
                std::error_code ec;
                if (entry.isDir &&
                    !std::filesystem::is_symlink(
                        toFileSystem(entry.path.get()), ec) &&
                    !ec)
                {
                    const auto children = dirList(
                        entry.path.get(),
                        childOptions);
                    merged.insert(
                        merged.end(),
                        children.begin(),
                        children.end());
                }
            }
            out = std::move(merged);
        }

        return out;
    }

    std::vector<DirEntry> dirList(
        const std::string& dir,
        const DirListOptions& options)
    {
        return dirList(toFileSystem(dir), options);
    }

    std::vector<FrameSeq> findSeq(
        const Path& path,
        const PathOptions& pathOptions)
    {
        std::vector<int64_t> frames;
        if (path.hasNum() || path.hasSeqWildcard())
        {
            const auto abs = std::filesystem::absolute(
                toFileSystem(path.get()));
            const auto parent = abs.parent_path();
            // A directory that cannot be listed (permissions, a sandbox
            // that granted the one file) has no sequence to find.
            std::error_code ec;
            if (std::filesystem::exists(parent, ec))
            {
                for (std::filesystem::directory_iterator i(parent, ec), end;
                    !ec && i != end;
                    i.increment(ec))
                {
                    // The type the directory read gave, not a question
                    // per file (see dirList).
                    if (i->is_directory(ec))
                    {
                        continue;
                    }
                    const Path entry(fromFileSystem(i->path()), pathOptions);
                    if (path.seq(entry) && entry.getFrames().has_value())
                    {
                        frames.push_back(entry.getFrames().value().min());
                    }
                }
            }
        }
        return toFrameSeq(frames);
    }

    Path expandSeq(
        const Path& path,
        const PathOptions& pathOptions)
    {
        Path out = path;
        if ((out.hasNum() && !out.isSeq()) || out.hasSeqWildcard())
        {
            // Find matching sequence files.
            const auto abs = std::filesystem::absolute(toFileSystem(out.get()));
            const auto parent = abs.parent_path();
            // A directory that cannot be listed leaves the one file.
            std::error_code ec;
            if (std::filesystem::exists(parent, ec))
            {
                // The frames are gathered and the sequence made once, as
                // dirList() does: adding each file as it was read was most
                // of the time a long sequence took to open.
                bool init = true;
                std::vector<int64_t> frames;
                int pad = 0;
                for (std::filesystem::directory_iterator i(parent, ec), end;
                    !ec && i != end;
                    i.increment(ec))
                {
                    const Path entry(fromFileSystem(i->path()), pathOptions);
                    const bool isDir = i->is_directory(ec);
                    if (init && !isDir)
                    {
                        if (out.seq(entry))
                        {
                            init = false;
                            out = entry;
                        }
                    }
                    if (!init && out.seq(entry))
                    {
                        for (const auto& j : entry.getSeq())
                        {
                            const auto tmp = toFrames(j);
                            frames.insert(frames.end(), tmp.begin(), tmp.end());
                        }
                        pad = std::max(pad, entry.getPad());
                    }
                }
                std::sort(frames.begin(), frames.end());
                frames.erase(
                    std::unique(frames.begin(), frames.end()),
                    frames.end());
                if (frames.size() > 1)
                {
                    // The path names the first frame, at the widest padding.
                    const std::vector<FrameSeq> seq = toFrameSeq(frames);
                    out.setNum(toString(seq.front().range.min(), pad));
                    out.setSeq(seq);
                }
            }
        }
        return out;
    }

    void to_json(nlohmann::json& json, const Path& value)
    {
        // Only when the name does not already say it: a file with no number
        // in it, and a frame parsed out of a name, both come back from the
        // name alone.
        if (Path(value.get()).getSeq() == value.getSeq())
        {
            json = value.get();
        }
        else
        {
            json["Path"] = value.get();
            nlohmann::json seq = nlohmann::json::array();
            for (const auto& i : value.getSeq())
            {
                seq.push_back({ i.range.min(), i.range.max(), i.inc });
            }
            json["Seq"] = seq;
        }
    }

    void from_json(const nlohmann::json& json, Path& value)
    {
        if (json.is_string())
        {
            value = Path(json.get<std::string>());
            return;
        }
        value = Path(json.at("Path").get<std::string>());
        if (json.contains("Seq"))
        {
            std::vector<FrameSeq> seq;
            for (const auto& i : json.at("Seq"))
            {
                if (i.is_array() && i.size() >= 3)
                {
                    seq.push_back(FrameSeq(
                        i[0].get<int64_t>(),
                        i[1].get<int64_t>(),
                        i[2].get<int>()));
                }
            }
            value.setSeq(seq);
        }
    }

    void to_json(nlohmann::json& json, const PathOptions& value)
    {
        json["SeqNegative"] = value.seqNegative;
        json["SeqMaxDigits"] = value.seqMaxDigits;
    }

    void to_json(nlohmann::json& json, const DirListOptions& value)
    {
        json["Sort"] = to_string(value.sort);
        json["SortReverse"] = value.sortReverse;
        json["Filter"] = value.filter;
        json["FilterFiles"] = value.filterFiles;
        json["FilterExt"] = value.filterExt;
        json["Seq"] = value.seq;
        json["SeqExts"] = value.seqExts;
        json["SeqNegative"] = value.seqNegative;
        json["SeqMaxDigits"] = value.seqMaxDigits;
        json["Hidden"] = value.hidden;
        json["Depth"] = value.depth;
    }

    void from_json(const nlohmann::json& json, PathOptions& value)
    {
        json.at("SeqNegative").get_to(value.seqNegative);
        json.at("SeqMaxDigits").get_to(value.seqMaxDigits);
    }

    void from_json(const nlohmann::json& json, DirListOptions& value)
    {
        from_string(json.at("Sort").get<std::string>(), value.sort);
        json.at("SortReverse").get_to(value.sortReverse);
        json.at("Filter").get_to(value.filter);
        json.at("FilterFiles").get_to(value.filterFiles);
        json.at("FilterExt").get_to(value.filterExt);
        json.at("Seq").get_to(value.seq);
        json.at("SeqExts").get_to(value.seqExts);
        json.at("SeqNegative").get_to(value.seqNegative);
        json.at("SeqMaxDigits").get_to(value.seqMaxDigits);
        json.at("Hidden").get_to(value.hidden);
        // Not required: the key postdates documents already written.
        if (json.contains("Depth"))
        {
            json.at("Depth").get_to(value.depth);
        }
    }
}
