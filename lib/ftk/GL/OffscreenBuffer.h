// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/GL/Export.h>
#include <ftk/GL/Texture.h>

#include <ftk/Core/Box.h>

#include <sstream>

namespace ftk
{
    namespace gl
    {
        //! \name Offscreen Buffers
        ///@{
        
        //! Get the default offscreen color buffer, for the API in use: 32
        //! bit floating point on OpenGL. Eight bit on OpenGL ES, where a
        //! floating point buffer can only be read back as floating point:
        //! whatever reads a buffer made with the default, an export in the
        //! output's own pixel type say, can count on reading it as bytes.
        //! A floating point buffer asked for by name is made where the
        //! driver can render to it; see getRenderableType().
        FTK_GL_API TextureType getOffscreenColorDefault();

        //! Get the texture type an offscreen buffer is made with, for the
        //! type asked for. OpenGL renders to all of them; OpenGL ES 3.0 to
        //! floating point only with the EXT_color_buffer_float extension,
        //! or for half float EXT_color_buffer_half_float, and to three
        //! channel 32 bit float never. A type it cannot render to gives the
        //! closest one it can, down to RGBA_U8; None stays None.
        FTK_GL_API TextureType getRenderableType(TextureType);

        //! Offscreen buffer depth size.
        enum class FTK_GL_API_TYPE OffscreenDepth
        {
            None,
            _16,
            _24,
            _32,

            Count,
            First = None
        };
        FTK_ENUM(FTK_GL_API, OffscreenDepth);

        //! Default offscreen depth buffer.
        const OffscreenDepth offscreenDepthDefault = OffscreenDepth::_24;

        //! Offscreen buffer stencil size.
        enum class FTK_GL_API_TYPE OffscreenStencil
        {
            None,
            _8,

            Count,
            First = None
        };
        FTK_ENUM(FTK_GL_API, OffscreenStencil);

        //! Offscreen buffer multisampling.
        enum class FTK_GL_API_TYPE OffscreenSampling
        {
            None,
            _2,
            _4,
            _8,
            _16,

            Count,
            First = None
        };
        FTK_ENUM(FTK_GL_API, OffscreenSampling);

        //! Offscreen buffer options.
        struct FTK_GL_API_TYPE OffscreenBufferOptions
        {
            ImageFilters colorFilters;
            OffscreenDepth depth = OffscreenDepth::None;
            OffscreenStencil stencil = OffscreenStencil::None;
            OffscreenSampling sampling = OffscreenSampling::None;

            bool operator == (const OffscreenBufferOptions&) const = default;
        };
        
        //! Offscreen buffer.
        class FTK_GL_API_TYPE OffscreenBuffer : public std::enable_shared_from_this<OffscreenBuffer>
        {
            FTK_NON_COPYABLE(OffscreenBuffer);

        protected:
            void _init(
                const TextureInfo&,
                const OffscreenBufferOptions&);

            OffscreenBuffer();

        public:
            FTK_GL_API ~OffscreenBuffer();

            //! Create a new offscreen buffer.
            FTK_GL_API static std::shared_ptr<OffscreenBuffer> create(
                const TextureInfo&,
                const OffscreenBufferOptions& = OffscreenBufferOptions());

            //! Create a new offscreen buffer.
            FTK_GL_API static std::shared_ptr<OffscreenBuffer> create(
                const Size2I&,
                TextureType = getOffscreenColorDefault(),
                const OffscreenBufferOptions& = OffscreenBufferOptions());

            //! Get the offscreen buffer information.
            FTK_GL_API const TextureInfo& getInfo() const;

            //! Get the offscreen buffer size.
            FTK_GL_API const Size2I& getSize() const;

            //! Get the offscreen buffer width.
            FTK_GL_API int getWidth() const;

            //! Get the offscreen buffer height.
            FTK_GL_API int getHeight() const;

            //! Get the offscreen color buffer type.
            FTK_GL_API TextureType getType() const;

            //! Get the offscreen buffer options.
            FTK_GL_API const OffscreenBufferOptions& getOptions() const;

            //! Get the offscreen buffer ID.
            FTK_GL_API unsigned int getID() const;

            //! Get the color texture ID.
            FTK_GL_API unsigned int getColorID() const;

            //! Bind the offscreen buffer.
            FTK_GL_API void bind();

            //! Read the buffer back as an image of a given type and layout,
            //! whatever it holds: what is written to a file. The types are
            //! the ones glReadPixels can give, and the layout is kept to:
            //! how rows are aligned and the byte order. The first row is
            //! the bottom one, as OpenGL has it, which the image says of
            //! itself. Nothing comes back for a type that cannot be read.
            //!
            //! The image is one of the last few read, when nothing else
            //! holds it any more, rather than a new one each time: a large
            //! image is fresh memory from the system, paged in as it is
            //! written, and that costs more than the read itself.
            FTK_GL_API std::shared_ptr<Image> read(const ImageInfo&);

            //! Read the buffer back into an image, as above. Returns
            //! whether the image was read.
            FTK_GL_API bool read(const std::shared_ptr<Image>&);

            //! Get whether the buffer can be read back as a type of image.
            FTK_GL_API static bool canRead(ImageType);

            //! Read one pixel back, counted from the top left, as it is:
            //! values past one and below zero are kept.
            FTK_GL_API Color4F getPixel(const V2I&);

            //! Read several pixels back in one go, as getPixel() reads one:
            //! the colors of the positions, in their order. A position
            //! outside the buffer gives zero.
            FTK_GL_API std::vector<Color4F> getPixels(const std::vector<V2I>&);

            //! Read a box of pixels back and get their average, as
            //! getPixel() gets one. The part of the box that is outside
            //! the buffer is left out, and a box wholly outside gives zero.
            FTK_GL_API Color4F getPixelAverage(const Box2I&);

            //! Get the number of objects currenty instantiated.
            FTK_GL_API static size_t getObjectCount();

            //! Get the total number of bytes currently used.
            FTK_GL_API static size_t getTotalByteCount();

        private:
            FTK_PRIVATE();
        };

        //! Check whether the offscreen buffer should be created or re-created.
        FTK_GL_API bool doCreate(
            const std::shared_ptr<OffscreenBuffer>&,
            const TextureInfo&,
            const OffscreenBufferOptions & = OffscreenBufferOptions());

        //! Check whether the offscreen buffer should be created or re-created.
        FTK_GL_API bool doCreate(
            const std::shared_ptr<OffscreenBuffer>&,
            const Size2I&,
            TextureType = getOffscreenColorDefault(),
            const OffscreenBufferOptions & = OffscreenBufferOptions());

        //! Offscreen buffer binding.
        class FTK_GL_API_TYPE OffscreenBufferBinding
        {
        public:
            FTK_GL_API explicit OffscreenBufferBinding(const std::shared_ptr<OffscreenBuffer>&);

            FTK_GL_API ~OffscreenBufferBinding();

        private:
            FTK_PRIVATE();
        };
        
        ///@}
    }
}
