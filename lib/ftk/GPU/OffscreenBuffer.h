// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/GPU/Export.h>

#include <ftk/Core/Box.h>
#include <ftk/Core/Color.h>
#include <ftk/Core/Image.h>

struct SDL_GPUSampler;
struct SDL_GPUTexture;

namespace ftk
{
    namespace gpu
    {
        class System;

        //! What a buffer's pixels are.
        enum class FTK_GPU_API_TYPE BufferType
        {
            RGBA_U8,
            RGBA_F16,
            RGBA_F32,

            Count,
            First = RGBA_U8
        };

        //! Offscreen buffer: what a renderer draws into.
        class FTK_GPU_API_TYPE OffscreenBuffer : public std::enable_shared_from_this<OffscreenBuffer>
        {
            FTK_NON_COPYABLE(OffscreenBuffer);

        protected:
            void _init(
                const std::shared_ptr<System>&,
                const Size2I&,
                BufferType);

            OffscreenBuffer();

        public:
            FTK_GPU_API ~OffscreenBuffer();

            //! Create a new offscreen buffer.
            FTK_GPU_API static std::shared_ptr<OffscreenBuffer> create(
                const std::shared_ptr<System>&,
                const Size2I&,
                BufferType = BufferType::RGBA_U8);

            //! Get the size.
            FTK_GPU_API const Size2I& getSize() const;

            //! Get the type.
            FTK_GPU_API BufferType getType() const;

            //! Get the texture.
            FTK_GPU_API SDL_GPUTexture* getTexture() const;

            //! Get the number IRender::drawTexture() knows the texture by.
            FTK_GPU_API unsigned int getID() const;

            //! Read the buffer back. The first row is the top one, which
            //! the image says of itself.
            FTK_GPU_API std::shared_ptr<Image> read() const;

            //! Begin reading the buffer back as it is now, without waiting
            //! for the GPU: what is drawn every frame reads this way. A
            //! read begun earlier and not taken is dropped.
            FTK_GPU_API void readBegin() const;

            //! Get whether the read that was begun can be taken without
            //! waiting.
            FTK_GPU_API bool isReadReady() const;

            //! Take the read that was begun, as read() gives it, waiting
            //! for it if it is not ready. Null if none was begun.
            FTK_GPU_API std::shared_ptr<Image> readEnd() const;

            //! Read the buffer back as eight bits a channel, whatever it
            //! holds: what a screenshot is.
            FTK_GPU_API std::shared_ptr<Image> readU8() const;

            //! Get whether the buffer can be read back as a type of image.
            FTK_GPU_API static bool canRead(ImageType);

            //! Read the buffer back as an image of a given type and layout,
            //! whatever it holds: what is written to a file. The types are
            //! the ones OpenGL reads pixels as, and the layout is kept to:
            //! which row is first, how rows are aligned, and the byte
            //! order. One channel is the red one.
            FTK_GPU_API std::shared_ptr<Image> read(const ImageInfo&) const;

            //! Get the number of buffers that exist.
            FTK_GPU_API static size_t getObjectCount();

            //! Get the bytes the buffers that exist take, with what they keep
            //! for reading back.
            FTK_GPU_API static size_t getTotalByteCount();

            //! Read one pixel back, counted from the top left, as it is:
            //! values past one and below zero are kept.
            FTK_GPU_API Color4F getPixel(const V2I&) const;

            //! Read several pixels back in one go, as getPixel() reads one:
            //! the colors of the positions, in their order. A position
            //! outside the buffer gives zero.
            FTK_GPU_API std::vector<Color4F> getPixels(const std::vector<V2I>&) const;

            //! Read a box of pixels back and get their average, as
            //! getPixel() gets one. The part of the box that is outside
            //! the buffer is left out, and a box wholly outside gives zero.
            FTK_GPU_API Color4F getPixelAverage(const Box2I&) const;

        private:
            FTK_PRIVATE();
        };
    }
}
