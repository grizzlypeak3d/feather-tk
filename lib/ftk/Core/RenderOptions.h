// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/Core/Export.h>
#include <ftk/Core/Color.h>
#include <ftk/Core/Image.h>
#include <ftk/Core/Memory.h>

#include <iostream>
#include <string>
#include <vector>

namespace ftk
{
    //! \name Rendering
    ///@{

    //! Render options.
    struct FTK_CORE_API_TYPE RenderOptions
    {
        //! Clear the canvas before rendering.
        bool clear = true;

        //! Clear color.
        Color4F clearColor = Color4F(0.F, 0.F, 0.F, 0.F);

        //! Texture pool byte count (enough for two 4K RGBA 16-bit frames).
        //! The GPU renderer counts an entry with its transfer buffers and
        //! holds the pool to this at the end of each frame, by the entries
        //! that frame did not draw with.
        size_t texturePoolByteCount = 4096 * 4096 * 4 * 2 * 2;

        //! Texture cache byte count.
        size_t textureCacheByteCount = megabyte * 100;

        //! Glyph texture atlas size. Zero is the renderer's own choice:
        //! smaller where the graphics API is the more constrained one.
        int glyphAtlasSize = 0;

        //! Enable logging.
        bool log = true;

        bool operator == (const RenderOptions&) const = default;
    };

    //! Line drawing options.
    struct FTK_CORE_API_TYPE LineOptions
    {
        //! The line width, in pixels.
        float width = 1.F;

        bool operator == (const LineOptions&) const = default;
    };

    //! Channel display.
    enum class FTK_CORE_API_TYPE ChannelDisplay
    {
        Color,
        Red,
        Green,
        Blue,
        Alpha,

        Count,
        First = Color
    };
    FTK_ENUM(FTK_CORE_API, ChannelDisplay);

    //! Input video levels.
    enum class FTK_CORE_API_TYPE InputVideoLevels
    {
        FromFile,
        FullRange,
        LegalRange,

        Count,
        First = FromFile
    };
    FTK_ENUM(FTK_CORE_API, InputVideoLevels);

    //! Alpha channel blending.
    //!
    //! References:
    //! - https://microsoft.github.io/Win2D/html/PremultipliedAlpha.htm
    enum class FTK_CORE_API_TYPE AlphaBlend
    {
        None,
        Straight,
        Premultiplied,

        Count,
        First = None
    };
    FTK_ENUM(FTK_CORE_API, AlphaBlend);

    //! Image filtering.
    enum class FTK_CORE_API_TYPE ImageFilter
    {
        Nearest,
        Linear,
        //! A separable two pass resample with a wide kernel, rather than the
        //! four texels Linear reads. What it is for is minification: scaling
        //! an image down far enough that Linear misses most of it, which is
        //! what a thumbnail does and what the view does when it is zoomed out.
        HighQuality,

        Count,
        First = Nearest
    };
    FTK_ENUM(FTK_CORE_API, ImageFilter);

    //! Image filters.
    struct FTK_CORE_API_TYPE ImageFilters
    {
        //! The filter for drawing an image smaller than it is.
        ImageFilter minify  = ImageFilter::Linear;
        //! The filter for drawing an image larger than it is.
        ImageFilter magnify = ImageFilter::Linear;

        bool operator == (const ImageFilters&) const = default;
    };

    //! Get what a renderer's shader samples the chroma planes of an image
    //! with. The first two values are the offset from where the luma is
    //! sampled, getChromaOffset(). The last two are the size of the luma
    //! plane when the picture is drawn with its pixels showing (anything
    //! but Linear to magnify), and zero otherwise: the chroma is then taken
    //! for the luma sample each pixel shows rather than for the point in
    //! it, so a pixel is one color across. The chroma planes are sampled
    //! linearly either way, which is what puts the color half way between
    //! two chroma samples on the luma sample half way between them. All
    //! zero for types that are not subsampled.
    FTK_CORE_API V4F getChromaSiting(const ImageInfo&, const ImageFilters&);

    //! Image options.
    struct FTK_CORE_API_TYPE ImageOptions
    {
        //! Which channels are shown: the color, or one channel alone.
        ChannelDisplay   channelDisplay = ChannelDisplay::Color;
        //! The video levels the image is taken to have. FromFile uses the
        //! image's own, ImageInfo::videoLevels.
        InputVideoLevels videoLevels    = InputVideoLevels::FromFile;
        //! How the image is blended with what is under it. None draws it opaque.
        AlphaBlend       alphaBlend     = AlphaBlend::Straight;
        //! The filters for drawing the image smaller or larger than it is.
        ImageFilters     imageFilters;
        //! Whether the image's textures are kept in the texture cache, so that
        //! drawing the same image again does not copy it again. Off, they come
        //! from a pool shared by images of the same size and type, and the image
        //! is copied each time it is drawn unless reuse is on.
        bool             cache          = true;

        //! Whether the same image drawn again, with the cache off, is
        //! copied to its textures again. Off, the default, it is: pixels
        //! changed in place are drawn as they are. On, it is not: for a
        //! video's frame, which is not changed in place and is drawn at
        //! the display's rate against the movie's -- a 4K 16-bit frame is
        //! fifty megabytes, and copying it sixty times a second took most
        //! of a core.
        bool             reuse          = false;

        bool operator == (const ImageOptions&) const = default;
    };
        
    FTK_CORE_API void to_json(nlohmann::json&, const ImageFilters&);
    FTK_CORE_API void to_json(nlohmann::json&, const ImageOptions&);

    FTK_CORE_API void from_json(const nlohmann::json&, ImageFilters&);
    FTK_CORE_API void from_json(const nlohmann::json&, ImageOptions&);

    ///@}
}

#include <ftk/Core/RenderOptionsInline.h>

