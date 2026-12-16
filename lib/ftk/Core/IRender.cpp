// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/Core/IRender.h>

#include <ftk/Core/Format.h>
#include <ftk/Core/LogSystem.h>

#include <algorithm>

namespace ftk
{
    void IRender::_init(
        const std::shared_ptr<LogSystem>& logSystem,
        const std::shared_ptr<FontSystem>& fontSystem)
    {
        _logSystem = logSystem;
        _fontSystem = fontSystem;
    }

    IRender::~IRender()
    {}

    void IRender::drawRect(
        const Box2I& rect,
        const Color4F& color)
    {
        drawRect(Box2F(rect.min.x, rect.min.y, rect.w(), rect.h()), color);
    }

    void IRender::drawRects(
        const std::vector<Box2I>& rects,
        const Color4F& color)
    {
        std::vector<Box2F> rectsF;
        for (const auto& rect : rects)
        {
            rectsF.push_back(Box2F(rect.min.x, rect.min.y, rect.w(), rect.h()));
        }
        drawRects(rectsF, color);
    }
    
    void IRender::drawLine(
        const V2I& v0,
        const V2I& v1,
        const Color4F& color,
        const LineOptions& options)
    {
        drawLine(V2F(v0.x, v0.y), V2F(v1.x, v1.y), color, options);
    }

    void IRender::drawLines(
        const std::vector<std::pair<V2I, V2I> >& lines,
        const Color4F& color,
        const LineOptions& options)
    {
        std::vector<std::pair<V2F, V2F> > linesF;
        for (const auto& line : lines)
        {
            linesF.push_back(std::make_pair(
                V2F(line.first.x, line.first.y),
                V2F(line.second.x, line.second.y)));
        }
        drawLines(linesF, color, options);
    }

    void IRender::drawText(
        const std::vector<std::shared_ptr<Glyph> >& glyphs,
        const FontMetrics& fontMetics,
        const V2I& position,
        const Color4F& color)
    {
        drawText(glyphs, fontMetics, V2F(position.x, position.y), color);
    }

    void IRender::drawImage(
        const std::shared_ptr<Image>& image,
        const Box2I& rect,
        const Color4F& color,
        const ImageOptions& options)
    {
        drawImage(
            image,
            Box2F(rect.min.x, rect.min.y, rect.w(), rect.h()),
            color,
            options);
    }

    bool IRender::_checkSize(const Size2I& size, int max)
    {
        if (std::max(size.w, size.h) <= max)
        {
            return true;
        }
        if (std::find(_sizesLogged.begin(), _sizesLogged.end(), size) == _sizesLogged.end())
        {
            _sizesLogged.push_back(size);
            if (auto logSystem = _logSystem.lock())
            {
                logSystem->print(
                    "ftk::IRender",
                    Format("Cannot draw {0}x{1}: the GPU's maximum is {2}").
                        arg(size.w).arg(size.h).arg(max),
                    LogType::Error);
            }
        }
        return false;
    }

    IRenderFactory::~IRenderFactory()
    {}

    void IRender::drawTextureScaled(
        unsigned int id,
        const Size2I&,
        const Box2I& rect,
        bool mirrorV)
    {
        // A renderer that has no two pass resample still has to draw
        // something, and what it draws is what it drew before.
        drawTexture(id, rect, mirrorV);
    }
}
