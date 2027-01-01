// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/GL/Texture.h>

#include <ftk/GL/GL.h>
#include <ftk/GL/Init.h>
#include <ftk/GL/Util.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Error.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/String.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <future>
#include <sstream>
#include <vector>
#include <atomic>
#include <cstring>
#include <stdexcept>

namespace ftk
{
    namespace gl
    {
        FTK_ENUM_IMPL(
            TextureType,
            "None",

            "L U8",
            "L U16",
            "L U32",
            "L F16",
            "L F32",

            "LA U8",
            "LA U16",
            "LA U32",
            "LA F16",
            "LA F32",

            "RGB U8",
            "RGB U10",
            "RGB U16",
            "RGB U32",
            "RGB F16",
            "RGB F32",

            "RGBA U8",
            "RGBA U16",
            "RGBA U32",
            "RGBA F16",
            "RGBA F32");

        TextureType getTextureType(ImageType value)
        {
            TextureType out = TextureType::None;
            switch (value)
            {
            case ImageType::L_U8:     out = TextureType::L_U8;     break;
            case ImageType::L_U16:    out = TextureType::L_U16;    break;
            case ImageType::L_U32:    out = TextureType::L_U32;    break;
            case ImageType::L_F16:    out = TextureType::L_F16;    break;
            case ImageType::L_F32:    out = TextureType::L_F32;    break;

            case ImageType::LA_U8:    out = TextureType::LA_U8;    break;
            case ImageType::LA_U16:   out = TextureType::LA_U16;   break;
            case ImageType::LA_U32:   out = TextureType::LA_U32;   break;
            case ImageType::LA_F16:   out = TextureType::LA_F16;   break;
            case ImageType::LA_F32:   out = TextureType::LA_F32;   break;

            case ImageType::RGB_U8:   out = TextureType::RGB_U8;   break;
            case ImageType::RGB_U10:  out = TextureType::RGB_U10;  break;
            case ImageType::RGB_U16:  out = TextureType::RGB_U16;  break;
            case ImageType::RGB_U32:  out = TextureType::RGB_U32;  break;
            case ImageType::RGB_F16:  out = TextureType::RGB_F16;  break;
            case ImageType::RGB_F32:  out = TextureType::RGB_F32;  break;

            case ImageType::RGBA_U8:  out = TextureType::RGBA_U8;  break;
            case ImageType::RGBA_U16: out = TextureType::RGBA_U16; break;
            case ImageType::RGBA_U32: out = TextureType::RGBA_U32; break;
            case ImageType::RGBA_F16: out = TextureType::RGBA_F16; break;
            case ImageType::RGBA_F32: out = TextureType::RGBA_F32; break;

            default: break;
            }
            return out;
        }

        ImageType getImageType(TextureType value)
        {
            ImageType out = ImageType::None;
            switch (value)
            {
            case TextureType::L_U8:     out = ImageType::L_U8;     break;
            case TextureType::L_U16:    out = ImageType::L_U16;    break;
            case TextureType::L_U32:    out = ImageType::L_U32;    break;
            case TextureType::L_F16:    out = ImageType::L_F16;    break;
            case TextureType::L_F32:    out = ImageType::L_F32;    break;

            case TextureType::LA_U8:    out = ImageType::LA_U8;    break;
            case TextureType::LA_U16:   out = ImageType::LA_U16;   break;
            case TextureType::LA_U32:   out = ImageType::LA_U32;   break;
            case TextureType::LA_F16:   out = ImageType::LA_F16;   break;
            case TextureType::LA_F32:   out = ImageType::LA_F32;   break;

            case TextureType::RGB_U8:   out = ImageType::RGB_U8;   break;
            case TextureType::RGB_U10:  out = ImageType::RGB_U10;  break;
            case TextureType::RGB_U16:  out = ImageType::RGB_U16;  break;
            case TextureType::RGB_U32:  out = ImageType::RGB_U32;  break;
            case TextureType::RGB_F16:  out = ImageType::RGB_F16;  break;
            case TextureType::RGB_F32:  out = ImageType::RGB_F32;  break;

            case TextureType::RGBA_U8:  out = ImageType::RGBA_U8;  break;
            case TextureType::RGBA_U16: out = ImageType::RGBA_U16; break;
            case TextureType::RGBA_U32: out = ImageType::RGBA_U32; break;
            case TextureType::RGBA_F16: out = ImageType::RGBA_F16; break;
            case TextureType::RGBA_F32: out = ImageType::RGBA_F32; break;

            default: break;
            }
            return out;
        }

        unsigned int getTextureFormat(TextureType value)
        {
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gl =
            {
                GL_NONE,

                GL_RED,
                GL_RED,
                GL_RED,
                GL_RED,
                GL_RED,

                GL_RG,
                GL_RG,
                GL_RG,
                GL_RG,
                GL_RG,

                GL_RGB,
                GL_RGBA,
                GL_RGB,
                GL_RGB,
                GL_RGB,
                GL_RGB,

                GL_RGBA,
                GL_RGBA,
                GL_RGBA,
                GL_RGBA,
                GL_RGBA
            };
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gles =
            {
                GL_NONE,

                GL_RED,
                GL_NONE,
                GL_NONE,
                GL_RED,
                GL_RED,

                GL_RG,
                GL_NONE,
                GL_NONE,
                GL_RG,
                GL_RG,

                GL_RGB,
                GL_NONE,
                GL_NONE,
                GL_NONE,
                GL_RGB,
                GL_RGB,

                GL_RGBA,
                GL_NONE,
                GL_NONE,
                GL_RGBA,
                GL_RGBA
            };
            return (isGLES() ? gles : gl)[static_cast<size_t>(value)];
        }

        unsigned int getTextureInternalFormat(TextureType type)
        {
            // The 32-bit integer types are kept as 32-bit float. There is
            // no normalized 32-bit format, and the integer formats are
            // not what the shaders sample; given unsigned integers for a
            // float format OpenGL takes them as zero to one, as it does
            // 8 and 16-bit ones.
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gl =
            {
                GL_NONE,

                GL_R8,
                GL_R16,
                GL_R32F,
                GL_R16F,
                GL_R32F,

                GL_RG8,
                GL_RG16,
                GL_RG32F,
                GL_RG16F,
                GL_RG32F,

                GL_RGB8,
                GL_RGB10,
                GL_RGB16,
                GL_RGB32F,
                GL_RGB16F,
                GL_RGB32F,

                GL_RGBA8,
                GL_RGBA16,
                GL_RGBA32F,
                GL_RGBA16F,
                GL_RGBA32F
            };
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gles =
            {
                GL_NONE,

                // ES 3.0 has no 16 bit normalized formats, so the U16
                // types stay unsupported; the integer formats exist but
                // nothing here samples them, so they wait for a use.
                GL_R8,
                GL_NONE,
                GL_NONE,
                GL_R16F,
                GL_R32F,

                GL_RG8,
                GL_NONE,
                GL_NONE,
                GL_RG16F,
                GL_RG32F,

                GL_RGB8,
                GL_NONE,
                GL_NONE,
                GL_NONE,
                GL_RGB16F,
                GL_RGB32F,

                GL_RGBA8,
                GL_NONE,
                GL_NONE,
                GL_RGBA16F,
                GL_RGBA32F
            };
            return (isGLES() ? gles : gl)[static_cast<size_t>(type)];
        }

        unsigned int getTextureType(TextureType value)
        {
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gl =
            {
                GL_NONE,

                GL_UNSIGNED_BYTE,
                GL_UNSIGNED_SHORT,
                GL_UNSIGNED_INT,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_UNSIGNED_SHORT,
                GL_UNSIGNED_INT,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_UNSIGNED_INT_10_10_10_2,
                GL_UNSIGNED_SHORT,
                GL_UNSIGNED_INT,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_UNSIGNED_SHORT,
                GL_UNSIGNED_INT,
                GL_HALF_FLOAT,
                GL_FLOAT
            };
            static const std::array<GLenum, static_cast<size_t>(TextureType::Count)> gles =
            {
                GL_NONE,

                GL_UNSIGNED_BYTE,
                GL_NONE,
                GL_NONE,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_NONE,
                GL_NONE,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_NONE,
                GL_NONE,
                GL_NONE,
                GL_HALF_FLOAT,
                GL_FLOAT,

                GL_UNSIGNED_BYTE,
                GL_NONE,
                GL_NONE,
                GL_HALF_FLOAT,
                GL_FLOAT
            };
            return (isGLES() ? gles : gl)[static_cast<size_t>(value)];
        }

        TextureInfo::TextureInfo(const Size2I& size, TextureType type) :
            size(size),
            type(type)
        {}

        bool TextureInfo::isValid() const
        {
            return size.isValid() && type != TextureType::None;
        }

        float TextureInfo::getAspect() const
        {
            return size.h > 0 ? (size.w / static_cast<float>(size.h)) : 0;
        }

        size_t TextureInfo::getByteCount() const
        {
            size_t out = 0;
            switch (type)
            {
            case TextureType::L_U8:     out = size.w * size.h;         break;
            case TextureType::L_U16:    out = size.w * size.h * 2;     break;
            case TextureType::L_U32:    out = size.w * size.h * 4;     break;
            case TextureType::L_F16:    out = size.w * size.h * 2;     break;
            case TextureType::L_F32:    out = size.w * size.h * 4;     break;

            case TextureType::LA_U8:    out = size.w * size.h * 2;     break;
            case TextureType::LA_U16:   out = size.w * size.h * 2 * 2; break;
            case TextureType::LA_U32:   out = size.w * size.h * 2 * 4; break;
            case TextureType::LA_F16:   out = size.w * size.h * 2 * 2; break;
            case TextureType::LA_F32:   out = size.w * size.h * 2 * 4; break;

            case TextureType::RGB_U8:   out = size.w * size.h * 3;     break;
            case TextureType::RGB_U10:  out = size.w * size.h * 4;     break;
            case TextureType::RGB_U16:  out = size.w * size.h * 3 * 2; break;
            case TextureType::RGB_U32:  out = size.w * size.h * 3 * 4; break;
            case TextureType::RGB_F16:  out = size.w * size.h * 3 * 2; break;
            case TextureType::RGB_F32:  out = size.w * size.h * 3 * 4; break;

            case TextureType::RGBA_U8:  out = size.w * size.h * 4;     break;
            case TextureType::RGBA_U16: out = size.w * size.h * 4 * 2; break;
            case TextureType::RGBA_U32: out = size.w * size.h * 4 * 4; break;
            case TextureType::RGBA_F16: out = size.w * size.h * 4 * 2; break;
            case TextureType::RGBA_F32: out = size.w * size.h * 4 * 4; break;

            default: break;
            }
            return out;
        }
        

        std::string getLabel(const TextureInfo& info)
        {
            return ftk::Format("{0}x{1}:{2} {3}").
                arg(info.size.w).
                arg(info.size.h).
                arg(info.getAspect(), 2).
                arg(info.type);
        }

        namespace
        {
            // Creating or uploading to a texture is not a drawing operation,
            // so it should neither depend on which unit a draw happened to
            // leave selected nor change it. bind() is the opposite: callers
            // choose the unit and it binds there, which is how the planes of
            // a YUV picture reach their samplers.
            class UploadUnit
            {
            public:
                UploadUnit()
                {
                    glGetIntegerv(GL_ACTIVE_TEXTURE, &_previous);
                    glActiveTexture(GL_TEXTURE0);
                }

                ~UploadUnit()
                {
                    glActiveTexture(static_cast<GLenum>(_previous));
                }

            private:
                GLint _previous = GL_TEXTURE0;
            };
        }

        unsigned int getTextureFilter(ImageFilter value)
        {
            const std::array<GLenum, static_cast<size_t>(ImageFilter::Count)> data =
            {
                GL_NEAREST,
                GL_LINEAR,
                // Anything that treats this as a plain texture parameter --
                // an offscreen buffer's own filters, or magnifying, which the
                // two pass path does not serve -- gets the sensible thing.
                GL_LINEAR
            };
            return data[static_cast<size_t>(value)];
        }

        namespace
        {
            std::atomic<size_t> objectCount = 0;
            std::atomic<size_t> totalByteCount = 0;
        }

        struct Texture::Private
        {
            TextureInfo info;
            ImageInfo imageInfo;
            GLuint pbo = 0;
            GLuint id = 0;
            ImageFilters filters;
            //! Whether the texture is deleted with this object.
            bool owned = true;
            //! Whether three channel images are widened to four as they are
            //! copied in, and the buffer that holds them where there is no
            //! pixel buffer.
            bool widen = false;
            std::vector<uint8_t> wide;
        };

        namespace
        {
            //! The type a three channel image is uploaded as: four channels
            //! where isRGBWidened() says so. The GPU keeps three as four
            //! anyway, and some drivers given three widen them themselves,
            //! slowly, on every upload; widening in the copy made anyway
            //! costs nothing more there. Others take three cheaply.
            TextureType getUploadType(TextureType value)
            {
                TextureType out = value;
                if (!isRGBWidened())
                    return out;
                switch (value)
                {
                case TextureType::RGB_U8: out = TextureType::RGBA_U8; break;
                case TextureType::RGB_U16: out = TextureType::RGBA_U16; break;
                case TextureType::RGB_F16: out = TextureType::RGBA_F16; break;
                case TextureType::RGB_F32: out = TextureType::RGBA_F32; break;
                default: break;
                }
                return out;
            }
        }

        Texture::Texture(
            const ImageInfo& imageInfo,
            const TextureOptions& options) :
            _p(new Private)
        {
            FTK_P();

            p.info.size = imageInfo.size;
            p.info.type = getUploadType(getTextureType(imageInfo.type));
            p.widen = p.info.type != getTextureType(imageInfo.type);
            p.imageInfo = imageInfo;

            ++objectCount;
            totalByteCount += p.info.getByteCount();

            if (!p.info.isValid())
            {
                throw std::runtime_error("Invalid texture");
            }

            if (options.pbo)
            {
                glGenBuffers(1, &p.pbo);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, p.pbo);
                glBufferData(
                    GL_PIXEL_UNPACK_BUFFER,
                    p.info.getByteCount(),
                    NULL,
                    GL_STREAM_DRAW);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
            }

            const UploadUnit uploadUnit;
            glGenTextures(1, &p.id);
            glBindTexture(GL_TEXTURE_2D, p.id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, getTextureFilter(options.filters.minify));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, getTextureFilter(options.filters.magnify));
            p.filters = options.filters;
            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                getTextureInternalFormat(p.info.type),
                p.info.size.w,
                p.info.size.h,
                0,
                getTextureFormat(p.info.type),
                getTextureType(p.info.type),
                NULL);
        }

        Texture::Texture(
            const ImageInfo& imageInfo,
            unsigned int id,
            const TextureOptions& options) :
            _p(new Private)
        {
            FTK_P();

            p.info.size = imageInfo.size;
            p.info.type = getTextureType(imageInfo.type);
            p.imageInfo = imageInfo;
            p.id = id;
            p.owned = false;

            if (!p.info.isValid() || !id)
            {
                throw std::runtime_error("Invalid texture");
            }

            ++objectCount;
            totalByteCount += p.info.getByteCount();

            const UploadUnit uploadUnit;
            glBindTexture(GL_TEXTURE_2D, p.id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, getTextureFilter(options.filters.minify));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, getTextureFilter(options.filters.magnify));
            p.filters = options.filters;
        }

        Texture::~Texture()
        {
            FTK_P();
            if (p.pbo)
            {
                glDeleteBuffers(1, &p.pbo);
                p.pbo = 0;
            }
            if (p.id && p.owned)
            {
                glDeleteTextures(1, &p.id);
            }
            p.id = 0;

            --objectCount;
            totalByteCount -= p.info.getByteCount();
        }

        std::shared_ptr<Texture> Texture::create(
            const ImageInfo& info,
            const TextureOptions& options)
        {
            return std::shared_ptr<Texture>(new Texture(info, options));
        }

        std::shared_ptr<Texture> Texture::wrap(
            const ImageInfo& info,
            unsigned int id,
            const TextureOptions& options)
        {
            return std::shared_ptr<Texture>(new Texture(info, id, options));
        }

        const TextureInfo& Texture::getInfo() const
        {
            return _p->info;
        }

        const ImageInfo& Texture::getImageInfo() const
        {
            return _p->imageInfo;
        }

        const Size2I& Texture::getSize() const
        {
            return _p->info.size;
        }

        int Texture::getWidth() const
        {
            return _p->info.size.w;
        }

        int Texture::getHeight() const
        {
            return _p->info.size.h;
        }

        TextureType Texture::getType() const
        {
            return _p->info.type;
        }

        unsigned int Texture::getID() const
        {
            return _p->id;
        }

        bool Texture::copy(const std::shared_ptr<Image>& data)
        {
            return _copy(data->getData(), data->getInfo(), 0, 0);
        }

        bool Texture::copy(const std::shared_ptr<Image>& data, int x, int y)
        {
            return _copy(data->getData(), data->getInfo(), x, y);
        }

        bool Texture::copy(const uint8_t* data, const ImageInfo& info)
        {
            return _copy(data, info, 0, 0);
        }

        namespace
        {
            //! Copy a large image into the pixel buffer in bands of rows,
            //! each on a thread of its own. The copy is on the thread that
            //! draws, and for a 6.5K 16-bit frame it was 16 ms of each one:
            //! on four threads a movie of those frames played 24 fps without a
            //! dropped frame, and 34 of 48 asked rather than 28. Smaller
            //! images are copied as they were, as starting the threads
            //! would cost more than it saves. FTK_COPY_THREADS overrides the
            //! number, 1 for the old way.
            void copyRows(
                int h,
                size_t bytes,
                const std::function<void(int, int)>& copy)
            {
                size_t threads = bytes >= 32 * 1024 * 1024 ? 4 : 1;
                if (const char* env = std::getenv("FTK_COPY_THREADS"))
                {
                    threads = std::max(1, std::atoi(env));
                }
#if defined(__EMSCRIPTEN__)
                // The web build's threads are a fixed pool, used elsewhere.
                threads = 1;
#endif // __EMSCRIPTEN__
                threads = std::min(threads, static_cast<size_t>(std::max(h, 1)));
                if (threads <= 1)
                {
                    copy(0, h);
                    return;
                }
                const int band = (h + static_cast<int>(threads) - 1) / static_cast<int>(threads);
                std::vector<std::future<void> > futures;
                for (size_t i = 1; i < threads; ++i)
                {
                    const int row0 = static_cast<int>(i) * band;
                    const int row1 = std::min(h, row0 + band);
                    if (row0 < row1)
                    {
                        futures.push_back(std::async(std::launch::async, copy, row0, row1));
                    }
                }
                copy(0, std::min(h, band));
                for (auto& future : futures)
                {
                    future.get();
                }
            }
        }

        bool Texture::_copy(const uint8_t* data, const ImageInfo& info, int x, int y)
        {
            const UploadUnit uploadUnit;
            FTK_P();
            if (!data || !p.owned || !_isCompatible(info))
                return false;

            if (p.widen)
            {
                // Three channels made four on the way into the pixel buffer,
                // or into a buffer of our own where there is none: one pass
                // over the image, in the copy that was made anyway.
                const int w = info.size.w;
                const int h = info.size.h;
                const size_t srcRow = h > 0 ? info.getByteCount() / h : 0;
                size_t channelBytes = 1;
                switch (info.type)
                {
                case ImageType::RGB_U16:
                case ImageType::RGB_F16: channelBytes = 2; break;
                case ImageType::RGB_F32: channelBytes = 4; break;
                default: break;
                }
                const size_t wideRow = static_cast<size_t>(w) * 4 * channelBytes;
                const size_t wideBytes = wideRow * h;
                uint8_t* dst = nullptr;
                if (p.pbo)
                {
                    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, p.pbo);
                    // A new allocation before mapping, as below.
                    glBufferData(GL_PIXEL_UNPACK_BUFFER, wideBytes, NULL, GL_STREAM_DRAW);
                    dst = static_cast<uint8_t*>(glMapBufferRange(
                        GL_PIXEL_UNPACK_BUFFER,
                        0,
                        wideBytes,
                        GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT));
                }
                else
                {
                    p.wide.resize(wideBytes);
                    dst = p.wide.data();
                }
                if (dst)
                {
                    copyRows(h, wideBytes, [&](int row0, int row1)
                    {
                        for (int row = row0; row < row1; ++row)
                        {
                            widenRGB(info.type, data + row * srcRow, dst + row * wideRow, w);
                        }
                    });
                    if (p.pbo)
                    {
                        glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
                    }
                    glBindTexture(GL_TEXTURE_2D, p.id);
                    // The widened rows are packed.
                    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                    if (!isGLES())
                    {
                        glPixelStorei(GL_UNPACK_SWAP_BYTES, info.layout.endian != getEndian());
                    }
                    glTexSubImage2D(
                        GL_TEXTURE_2D,
                        0,
                        x,
                        y,
                        w,
                        h,
                        getTextureFormat(p.info.type),
                        getTextureType(p.info.type),
                        p.pbo ? NULL : dst);
                }
                if (p.pbo)
                {
                    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
                }
                return true;
            }

            if (p.pbo)
            {
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, p.pbo);
                // Ask for a new allocation before mapping. The buffer the
                // last upload was given is one the driver may still be
                // reading, and mapping that one waits for it to finish;
                // a fresh one has no reader to wait for, and the old one is
                // freed once the upload that used it is done.
                glBufferData(
                    GL_PIXEL_UNPACK_BUFFER,
                    p.info.getByteCount(),
                    NULL,
                    GL_STREAM_DRAW);
                if (void* buffer = glMapBufferRange(
                    GL_PIXEL_UNPACK_BUFFER,
                    0,
                    p.info.getByteCount(),
                    GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT))
                {
                    {
                        const size_t bytes = info.getByteCount();
                        const int h = info.size.h;
                        const size_t row = h > 0 ? bytes / h : 0;
                        copyRows(h, bytes, [&](int row0, int row1)
                        {
                            memcpy(
                                static_cast<uint8_t*>(buffer) + row0 * row,
                                data + row0 * row,
                                (row1 - row0) * row);
                        });
                    }
                    glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
                    glBindTexture(GL_TEXTURE_2D, p.id);
                    glPixelStorei(GL_UNPACK_ALIGNMENT, p.imageInfo.layout.alignment);
                    if (!isGLES())
                    {
                        glPixelStorei(GL_UNPACK_SWAP_BYTES, p.imageInfo.layout.endian != getEndian());
                    }
                    glTexSubImage2D(
                        GL_TEXTURE_2D,
                        0,
                        x,
                        y,
                        info.size.w,
                        info.size.h,
                        getTextureFormat(p.info.type),
                        getTextureType(p.info.type),
                        NULL);
                }
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
            }
            else
            {
                glBindTexture(GL_TEXTURE_2D, p.id);
                glPixelStorei(GL_UNPACK_ALIGNMENT, info.layout.alignment);
                if (!isGLES())
                {
                    glPixelStorei(GL_UNPACK_SWAP_BYTES, info.layout.endian != getEndian());
                }
                glTexSubImage2D(
                    GL_TEXTURE_2D,
                    0,
                    x,
                    y,
                    info.size.w,
                    info.size.h,
                    getTextureFormat(getTextureType(info.type)),
                    getTextureType(getTextureType(info.type)),
                    data);
            }
            return true;
        }

        void Texture::setFilters(const ImageFilters& value)
        {
            FTK_P();
            if (value == p.filters)
                return;
            p.filters = value;
            const UploadUnit uploadUnit;
            glBindTexture(GL_TEXTURE_2D, p.id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, getTextureFilter(value.minify));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, getTextureFilter(value.magnify));
        }

        void Texture::bind()
        {
            glBindTexture(GL_TEXTURE_2D, _p->id);
        }

        size_t Texture::getObjectCount()
        {
            return objectCount;
        }

        size_t Texture::getTotalByteCount()
        {
            return totalByteCount;
        }

        bool Texture::_isCompatible(const ImageInfo& other) const
        {
            FTK_P();
            return
                other.size.w <= p.info.size.w &&
                other.size.h <= p.info.size.h &&
                (p.pbo ? other.type == p.imageInfo.type : true) &&
                other.layout == p.imageInfo.layout;
        }
    }
}
