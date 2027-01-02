// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/GL/OffscreenBuffer.h>

#include <ftk/GL/Util.h>

#include <ftk/GL/GL.h>
#include <ftk/GL/Init.h>
#include <ftk/GL/Texture.h>

#include <ftk/Core/Error.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/String.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <vector>
#include <sstream>
#include <cmath>

namespace ftk
{
    namespace gl
    {
        FTK_ENUM_IMPL(
            OffscreenDepth,
            "None",
            "16",
            "24",
            "32");

        FTK_ENUM_IMPL(
            OffscreenStencil,
            "None",
            "8");

        FTK_ENUM_IMPL(
            OffscreenSampling,
            "None",
            "2",
            "4",
            "8",
            "16");

        namespace
        {
            enum class Error
            {
                ColorTexture,
                RenderBuffer,
                Invalid,
                Create,
                Init
            };

            std::string getErrorLabel(Error error)
            {
                std::string out;
                switch (error)
                {
                case Error::ColorTexture:
                    out = "Cannot create color texture";
                    break;
                case Error::RenderBuffer:
                    out = "Cannot create render buffer";
                    break;
                case Error::Invalid:
                    out = "Invalid buffer configuration";
                    break;
                case Error::Create:
                    out = "Cannot create frame buffer";
                    break;
                case Error::Init:
                    out = "Cannot initialize frame buffer";
                    break;
                }
                return out;
            }

            GLenum getBufferInternalFormat(OffscreenDepth depth, OffscreenStencil stencil)
            {
                GLenum out = GL_NONE;
                switch (depth)
                {
                case OffscreenDepth::None:
                    switch (stencil)
                    {
                    case OffscreenStencil::_8:
                        out = GL_STENCIL_INDEX8;
                        break;
                    default: break;
                    }
                    break;
                case OffscreenDepth::_16:
                    out = GL_DEPTH_COMPONENT16;
                    break;
                case OffscreenDepth::_24:
                    switch (stencil)
                    {
                    case OffscreenStencil::None:
                        out = GL_DEPTH_COMPONENT24;
                        break;
                    case OffscreenStencil::_8:
                        out = GL_DEPTH24_STENCIL8;
                        break;
                    default: break;
                    }
                    break;
                case OffscreenDepth::_32:
                    switch (stencil)
                    {
                    case OffscreenStencil::None:
                        out = GL_DEPTH_COMPONENT32F;
                        break;
                    case OffscreenStencil::_8:
                        out = GL_DEPTH32F_STENCIL8;
                        break;
                    default: break;
                    }
                    break;
                default: break;
                }
                return out;
            }
        }

        TextureType getOffscreenColorDefault()
        {
            return isGLES() ? TextureType::RGBA_U8 : TextureType::RGBA_F32;
        }

        TextureType getRenderableType(TextureType type)
        {
            if (!isGLES())
            {
                return type;
            }
            const bool f32 = hasExtension("GL_EXT_color_buffer_float");
            const bool f16 = f32 || hasExtension("GL_EXT_color_buffer_half_float");
            const auto renderable = [f16, f32](TextureType value)
            {
                bool out = false;
                switch (value)
                {
                case TextureType::L_U8:
                case TextureType::LA_U8:
                case TextureType::RGB_U8:
                case TextureType::RGBA_U8:
                    out = true;
                    break;
                case TextureType::L_F16:
                case TextureType::LA_F16:
                case TextureType::RGBA_F16:
                    out = f16;
                    break;
                case TextureType::RGB_F16:
                    out = hasExtension("GL_EXT_color_buffer_half_float");
                    break;
                case TextureType::L_F32:
                case TextureType::LA_F32:
                case TextureType::RGBA_F32:
                    out = f32;
                    break;
                default: break;
                }
                return out;
            };
            TextureType out = type;
            // No color at all, e.g. a buffer of depth alone, is not one to
            // give a color to.
            if (out != TextureType::None && !renderable(out))
            {
                // As much of the precision as there is to keep.
                const bool f32Type =
                    TextureType::L_F32 == type ||
                    TextureType::LA_F32 == type ||
                    TextureType::RGB_F32 == type ||
                    TextureType::RGBA_F32 == type;
                if (f32Type && renderable(TextureType::RGBA_F32))
                {
                    out = TextureType::RGBA_F32;
                }
                else if (renderable(TextureType::RGBA_F16))
                {
                    out = TextureType::RGBA_F16;
                }
                else
                {
                    out = TextureType::RGBA_U8;
                }
            }
            return out;
        }

        struct OffscreenBuffer::Private
        {
            TextureInfo info;
            OffscreenBufferOptions options;
            GLuint id = 0;
            GLuint colorID = 0;
            GLuint depthStencilID = 0;

            // For reading back as another type on a software renderer; see
            // read().
            std::shared_ptr<OffscreenBuffer> readBuffer;

            // The images of the last reads, given out again when free.
            std::vector<std::shared_ptr<Image> > readImages;
        };

        namespace
        {
            // Enough for the usual loop, which holds the last image while
            // the next is read.
            const size_t readImagesMax = 2;

            // The types a buffer can be read back through on a software
            // renderer: four channels, in the formats OpenGL renders to.
            bool isReadBufferType(TextureType value)
            {
                bool out = false;
                switch (value)
                {
                case TextureType::RGBA_U8:
                case TextureType::RGBA_U16:
                case TextureType::RGBA_F16:
                case TextureType::RGBA_F32:
                    out = true;
                    break;
                default: break;
                }
                return out;
            }
        }

        namespace
        {
            std::atomic<size_t> objectCount = 0;
            std::atomic<size_t> totalByteCount = 0;
        }

        void OffscreenBuffer::_init(
            const TextureInfo& info,
            const OffscreenBufferOptions& options)
        {
            FTK_P();

            ++objectCount;
            totalByteCount += info.getByteCount();

            p.info = info;
            p.info.type = getRenderableType(info.type);
            p.options = options;

            if (!p.info.isValid())
            {
                throw std::runtime_error("Invalid offscreen buffer");
            }
            if (std::max(p.info.size.w, p.info.size.h) > getMaxTextureSize())
            {
                throw std::runtime_error(Format(
                    "Cannot create an offscreen buffer: {0}x{1} is larger than the GPU's maximum of {2}").
                    arg(p.info.size.w).arg(p.info.size.h).arg(getMaxTextureSize()));
            }

            GLenum target = GL_TEXTURE_2D;

            // OpenGL ES 3.0 has no multisample textures: the buffer is not
            // multisampled there.
            size_t samples = 0;
            switch (isGLES() ? OffscreenSampling::None : p.options.sampling)
            {
            case OffscreenSampling::_2:
                samples = 2;
                target = GL_TEXTURE_2D_MULTISAMPLE;
                break;
            case OffscreenSampling::_4:
                samples = 4;
                target = GL_TEXTURE_2D_MULTISAMPLE;
                break;
            case OffscreenSampling::_8:
                samples = 8;
                target = GL_TEXTURE_2D_MULTISAMPLE;
                break;
            case OffscreenSampling::_16:
                samples = 16;
                target = GL_TEXTURE_2D_MULTISAMPLE;
                break;
            default: break;
            }

            // Create the color texture.
            if (p.info.type != TextureType::None)
            {
                glGenTextures(1, &p.colorID);
                if (!p.colorID)
                {
                    throw std::runtime_error(getErrorLabel(Error::ColorTexture));
                }
                glBindTexture(target, p.colorID);
                switch (isGLES() ? OffscreenSampling::None : p.options.sampling)
                {
                case OffscreenSampling::_2:
                case OffscreenSampling::_4:
                case OffscreenSampling::_8:
                case OffscreenSampling::_16:
                    glTexImage2DMultisample(
                        target,
                        static_cast<GLsizei>(samples),
                        getTextureInternalFormat(p.info.type),
                        p.info.size.w,
                        p.info.size.h,
                        false);
                    break;
                default:
                    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, getTextureFilter(p.options.colorFilters.minify));
                    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, getTextureFilter(p.options.colorFilters.magnify));
                    glTexImage2D(
                        target,
                        0,
                        getTextureInternalFormat(p.info.type),
                        p.info.size.w,
                        p.info.size.h,
                        0,
                        getTextureFormat(p.info.type),
                        getTextureType(p.info.type),
                        0);
                    break;
                }
            }

            // Create the depth/stencil buffer.
            if (p.options.depth != OffscreenDepth::None ||
                p.options.stencil != OffscreenStencil::None)
            {
                glGenRenderbuffers(1, &p.depthStencilID);
                if (!p.depthStencilID)
                {
                    throw std::runtime_error(getErrorLabel(Error::RenderBuffer));
                }
                glBindRenderbuffer(GL_RENDERBUFFER, p.depthStencilID);
                if (!isGLES())
                {
                    glRenderbufferStorageMultisample(
                        GL_RENDERBUFFER,
                        static_cast<GLsizei>(samples),
                        getBufferInternalFormat(p.options.depth, p.options.stencil),
                        p.info.size.w,
                        p.info.size.h);
                }
                else
                {
                    glRenderbufferStorage(
                        GL_RENDERBUFFER,
                        getBufferInternalFormat(p.options.depth, p.options.stencil),
                        p.info.size.w,
                        p.info.size.h);
                }
                glBindRenderbuffer(GL_RENDERBUFFER, 0);
            }

            if (!p.colorID && !p.depthStencilID)
            {
                throw std::runtime_error(getErrorLabel(Error::Invalid));
            }

            // Create the FBO.
            glGenFramebuffers(1, &p.id);
            if (!p.id)
            {
                throw std::runtime_error(getErrorLabel(Error::Create));
            }
            const OffscreenBufferBinding binding(shared_from_this());
            if (p.colorID)
            {
                glFramebufferTexture2D(
                    GL_FRAMEBUFFER,
                    GL_COLOR_ATTACHMENT0,
                    target,
                    p.colorID,
                    0);
            }
            if (p.depthStencilID)
            {
                // Stencil alone is a stencil attachment: attached as depth
                // and stencil, the depth half has nothing to attach.
                const bool depth = p.options.depth != OffscreenDepth::None;
                const bool stencil = p.options.stencil != OffscreenStencil::None;
                const GLenum attachment =
                    depth && stencil ? GL_DEPTH_STENCIL_ATTACHMENT :
                    (stencil ? GL_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT);
                glFramebufferRenderbuffer(
                    GL_FRAMEBUFFER,
                    attachment,
                    GL_RENDERBUFFER,
                    p.depthStencilID);
            }
            GLenum error = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (error != GL_FRAMEBUFFER_COMPLETE)
            {
                throw std::runtime_error(getErrorLabel(Error::Init));
            }
        }

        OffscreenBuffer::OffscreenBuffer() :
            _p(new Private)
        {}

        OffscreenBuffer::~OffscreenBuffer()
        {
            FTK_P();
            if (p.id)
            {
                glDeleteFramebuffers(1, &p.id);
                p.id = 0;
            }
            if (p.colorID)
            {
                glDeleteTextures(1, &p.colorID);
                p.colorID = 0;
            }
            if (p.depthStencilID)
            {
                glDeleteRenderbuffers(1, &p.depthStencilID);
                p.depthStencilID = 0;
            }

            --objectCount;
            totalByteCount -= p.info.getByteCount();
        }

        std::shared_ptr<OffscreenBuffer> OffscreenBuffer::create(
            const TextureInfo& info,
            const OffscreenBufferOptions& options)
        {
            auto out = std::shared_ptr<OffscreenBuffer>(new OffscreenBuffer);
            out->_init(info, options);
            return out;
        }

        std::shared_ptr<OffscreenBuffer> OffscreenBuffer::create(
            const Size2I& size,
            TextureType type,
            const OffscreenBufferOptions& options)
        {
            auto out = std::shared_ptr<OffscreenBuffer>(new OffscreenBuffer);
            out->_init(TextureInfo(size, type), options);
            return out;
        }

        const TextureInfo& OffscreenBuffer::getInfo() const
        {
            return _p->info;
        }

        const Size2I& OffscreenBuffer::getSize() const
        {
            return _p->info.size;
        }

        int OffscreenBuffer::getWidth() const
        {
            return _p->info.size.w;
        }

        int OffscreenBuffer::getHeight() const
        {
            return _p->info.size.h;
        }

        TextureType OffscreenBuffer::getType() const
        {
            return _p->info.type;
        }

        const OffscreenBufferOptions& OffscreenBuffer::getOptions() const
        {
            return _p->options;
        }

        GLuint OffscreenBuffer::getID() const
        {
            return _p->id;
        }

        GLuint OffscreenBuffer::getColorID() const
        {
            return _p->colorID;
        }

        void OffscreenBuffer::bind()
        {
            glBindFramebuffer(GL_FRAMEBUFFER, _p->id);
        }

        namespace
        {
            bool isFloat(ImageType type)
            {
                switch (type)
                {
                case ImageType::L_F16:
                case ImageType::L_F32:
                case ImageType::LA_F16:
                case ImageType::LA_F32:
                case ImageType::RGB_F16:
                case ImageType::RGB_F32:
                case ImageType::RGBA_F16:
                case ImageType::RGBA_F32:
                    return true;
                default: break;
                }
                return false;
            }

            //! Convert floating point RGBA rows to a fixed point type,
            //! clamped and scaled, the way a desktop driver does when a
            //! float buffer is read as eight or sixteen bits.
            template<typename T>
            void convertRows(
                const float* src,
                const std::shared_ptr<Image>& out,
                const int channels,
                const size_t rowBytes)
            {
                const ImageInfo& info = out->getInfo();
                const float scale = static_cast<float>(std::numeric_limits<T>::max());
                for (int y = 0; y < info.size.h; ++y)
                {
                    T* d = reinterpret_cast<T*>(out->getData() + y * rowBytes);
                    for (int x = 0; x < info.size.w; ++x, src += 4, d += channels)
                    {
                        // One channel is luminance, two are luminance and
                        // alpha; three and four take the channels in order.
                        for (int c = 0; c < channels; ++c)
                        {
                            const int sc = (2 == channels && 1 == c) ? 3 : c;
                            d[c] = static_cast<T>(std::clamp(src[sc], 0.F, 1.F) * scale + .5F);
                        }
                    }
                }
            }
        }

        std::shared_ptr<Image> OffscreenBuffer::read(const ImageInfo& info)
        {
            FTK_P();
            std::shared_ptr<Image> out;
            if (GL_NONE == getReadPixelsFormat(info.type) ||
                GL_NONE == getReadPixelsType(info.type) ||
                !info.isValid())
            {
                return out;
            }
            // An image from the last reads that nothing else holds.
            for (const auto& image : p.readImages)
            {
                if (1 == image.use_count() && image->getInfo() == info)
                {
                    out = image;
                    break;
                }
            }
            if (!out)
            {
                // Free images of some other description are let go of first:
                // they would not be given out again.
                auto i = p.readImages.begin();
                while (i != p.readImages.end())
                {
                    i = (1 == i->use_count()) ? p.readImages.erase(i) : i + 1;
                }
                out = Image::create(info);
                p.readImages.push_back(out);
                while (p.readImages.size() > readImagesMax)
                {
                    p.readImages.erase(p.readImages.begin());
                }
            }
            if (!read(out))
            {
                out.reset();
            }
            return out;
        }

        bool OffscreenBuffer::read(const std::shared_ptr<Image>& out)
        {
            FTK_P();
            if (!out)
            {
                return false;
            }
            const ImageInfo& info = out->getInfo();
            const unsigned int format = getReadPixelsFormat(info.type);
            const unsigned int type = getReadPixelsType(info.type);
            if (GL_NONE == format || GL_NONE == type || !info.isValid())
            {
                return false;
            }

            // A software renderer converts between the buffer's type and
            // the image's one pixel at a time on the CPU, on one thread,
            // which for a large frame takes longer than drawing it. The
            // buffer is instead blitted into one of the image's type, where
            // the conversion is the rasterizer's and runs on every thread,
            // and read from there as it is. A GPU driver does the same
            // inside glReadPixels already, and is left to it; OpenGL ES does
            // not blit floating point to fixed, and is handled below.
            if (!isGLES() &&
                p.colorID &&
                OffscreenSampling::None == p.options.sampling &&
                isSoftwareRenderer())
            {
                const TextureType readType = getTextureType(info.type);
                if (readType != p.info.type && isReadBufferType(readType))
                {
                    if (doCreate(p.readBuffer, info.size, readType))
                    {
                        p.readBuffer = OffscreenBuffer::create(info.size, readType);
                    }
                    const int w = std::min(info.size.w, p.info.size.w);
                    const int h = std::min(info.size.h, p.info.size.h);
                    GLint read = 0;
                    GLint draw = 0;
                    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
                    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
                    {
                        // The scissor applies to a blit, and would clip it.
                        const SetAndRestore scissor(GL_SCISSOR_TEST, false);
                        glBindFramebuffer(GL_READ_FRAMEBUFFER, p.id);
                        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, p.readBuffer->getID());
                        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                    }
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
                    return p.readBuffer->read(out);
                }
            }

            OffscreenBufferBinding binding(shared_from_this());
            glPixelStorei(GL_PACK_ALIGNMENT, info.layout.alignment);
            if (isGLES() &&
                isFloat(getImageType(p.info.type)) &&
                !isFloat(info.type) &&
                (8 == getBitDepth(info.type) || 16 == getBitDepth(info.type)))
            {
                // OpenGL ES reads a floating point buffer only as floats
                // (a desktop driver converts), so read what is there and
                // convert here.
                std::vector<float> rgba(
                    static_cast<size_t>(info.size.w) * info.size.h * 4);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, info.size.w, info.size.h, GL_RGBA, GL_FLOAT, rgba.data());
                const int channels = getChannelCount(info.type);
                const size_t rowBytes = out->getByteCount() / info.size.h;
                if (8 == getBitDepth(info.type))
                {
                    convertRows<uint8_t>(rgba.data(), out, channels, rowBytes);
                }
                else
                {
                    convertRows<uint16_t>(rgba.data(), out, channels, rowBytes);
                }
                return true;
            }
            if (isGLES() &&
                !isFloat(getImageType(p.info.type)) &&
                ImageType::RGBA_F32 == info.type)
            {
                // And the other way: a fixed point buffer is read as
                // bytes, and made floats here.
                std::vector<uint8_t> rgba(
                    static_cast<size_t>(info.size.w) * info.size.h * 4);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, info.size.w, info.size.h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                const size_t rowBytes = out->getByteCount() / info.size.h;
                for (int y = 0; y < info.size.h; ++y)
                {
                    const uint8_t* in = rgba.data() + static_cast<size_t>(y) * info.size.w * 4;
                    float* row = reinterpret_cast<float*>(out->getData() + y * rowBytes);
                    for (int x = 0; x < info.size.w * 4; ++x)
                    {
                        row[x] = in[x] / 255.F;
                    }
                }
                return true;
            }
            if (!isGLES())
            {
                glPixelStorei(GL_PACK_SWAP_BYTES, info.layout.endian != getEndian());
            }
            glReadPixels(
                0,
                0,
                info.size.w,
                info.size.h,
                format,
                type,
                out->getData());
            return true;
        }

        bool OffscreenBuffer::canRead(ImageType type)
        {
            return GL_NONE != getReadPixelsFormat(type) && GL_NONE != getReadPixelsType(type);
        }

        Color4F OffscreenBuffer::getPixel(const V2I& pos)
        {
            return getPixelAverage(Box2I(pos, pos));
        }

        namespace
        {
            //! The box that holds the positions that are in a buffer of
            //! the given size; not valid when none are.
            Box2I positionsBox(const std::vector<V2I>& positions, const Size2I& size)
            {
                Box2I out(0, 0, 0, 0);
                bool first = true;
                for (const auto& pos : positions)
                {
                    if (pos.x < 0 || pos.y < 0 || pos.x >= size.w || pos.y >= size.h)
                    {
                        continue;
                    }
                    if (first)
                    {
                        out = Box2I(pos, pos);
                        first = false;
                    }
                    else
                    {
                        out = Box2I(
                            V2I(std::min(out.min.x, pos.x), std::min(out.min.y, pos.y)),
                            V2I(std::max(out.max.x, pos.x), std::max(out.max.y, pos.y)));
                    }
                }
                return out;
            }
        }

        std::vector<Color4F> OffscreenBuffer::getPixels(const std::vector<V2I>& positions)
        {
            FTK_P();
            std::vector<Color4F> out(positions.size());
            const Box2I box = positionsBox(positions, p.info.size);
            if (box.w() < 1 || box.h() < 1)
            {
                return out;
            }
            const size_t w = box.w();
            const size_t h = box.h();
            std::vector<float> samples(w * h * 4, 0.F);
            OffscreenBufferBinding binding(shared_from_this());
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            if (!isGLES())
            {
                // What the buffer holds, not clamped to one on the way out.
                glClampColor(GL_CLAMP_READ_COLOR, GL_FALSE);
            }
            // OpenGL counts rows from the bottom, so the first row that
            // comes back is the last of the box.
            if (isGLES() && !isFloat(getImageType(p.info.type)))
            {
                // OpenGL ES reads a fixed point buffer only as bytes (a
                // desktop driver converts): asked for floats it gives an
                // error and nothing, and every pixel came back as zero.
                std::vector<uint8_t> bytes(w * h * 4, 0);
                glReadPixels(
                    box.min.x,
                    p.info.size.h - 1 - box.max.y,
                    box.w(),
                    box.h(),
                    GL_RGBA,
                    GL_UNSIGNED_BYTE,
                    bytes.data());
                for (size_t i = 0; i < samples.size(); ++i)
                {
                    samples[i] = bytes[i] / 255.F;
                }
            }
            else
            {
                glReadPixels(
                    box.min.x,
                    p.info.size.h - 1 - box.max.y,
                    box.w(),
                    box.h(),
                    GL_RGBA,
                    GL_FLOAT,
                    samples.data());
            }
            auto finite = [](float v) { return std::isnan(v) || std::isinf(v) ? 0.F : v; };
            for (size_t i = 0; i < positions.size(); ++i)
            {
                const V2I& pos = positions[i];
                if (!contains(box, pos))
                {
                    continue;
                }
                const float* sample =
                    samples.data() +
                    ((box.max.y - pos.y) * w + (pos.x - box.min.x)) * 4;
                out[i] = Color4F(
                    finite(sample[0]),
                    finite(sample[1]),
                    finite(sample[2]),
                    finite(sample[3]));
            }
            return out;
        }

        Color4F OffscreenBuffer::getPixelAverage(const Box2I& value)
        {
            FTK_P();
            Color4F out;
            const Box2I box = intersect(
                value,
                Box2I(0, 0, p.info.size.w, p.info.size.h));
            if (box.w() < 1 || box.h() < 1)
            {
                return out;
            }
            std::vector<V2I> positions;
            positions.reserve(static_cast<size_t>(box.w()) * box.h());
            for (int y = box.min.y; y <= box.max.y; ++y)
            {
                for (int x = box.min.x; x <= box.max.x; ++x)
                {
                    positions.push_back(V2I(x, y));
                }
            }
            double sum[4] = { 0.0, 0.0, 0.0, 0.0 };
            for (const auto& color : getPixels(positions))
            {
                sum[0] += color.r;
                sum[1] += color.g;
                sum[2] += color.b;
                sum[3] += color.a;
            }
            const double count = static_cast<double>(positions.size());
            out.r = static_cast<float>(sum[0] / count);
            out.g = static_cast<float>(sum[1] / count);
            out.b = static_cast<float>(sum[2] / count);
            out.a = static_cast<float>(sum[3] / count);
            return out;
        }

        size_t OffscreenBuffer::getObjectCount()
        {
            return objectCount;
        }

        size_t OffscreenBuffer::getTotalByteCount()
        {
            return totalByteCount;
        }

        bool doCreate(
            const std::shared_ptr<OffscreenBuffer>& offscreenBuffer,
            const TextureInfo& info,
            const OffscreenBufferOptions& options)
        {
            // Against what the buffer would be made with, which is not always
            // what was asked for; see getRenderableType().
            TextureInfo renderable = info;
            renderable.type = getRenderableType(info.type);
            bool out = false;
            out |= info.size.isValid() && !offscreenBuffer;
            out |= info.size.isValid() && offscreenBuffer && offscreenBuffer->getInfo() != renderable;
            out |= info.size.isValid() && offscreenBuffer && offscreenBuffer->getOptions() != options;
            return out;
        }

        bool doCreate(
            const std::shared_ptr<OffscreenBuffer>& offscreenBuffer,
            const Size2I& size,
            TextureType type,
            const OffscreenBufferOptions& options)
        {
            return doCreate(offscreenBuffer, TextureInfo(size, type), options);
        }

        struct OffscreenBufferBinding::Private
        {
            std::shared_ptr<OffscreenBuffer> buffer;
            GLint previous = 0;
        };

        OffscreenBufferBinding::OffscreenBufferBinding(const std::shared_ptr<OffscreenBuffer>& buffer) :
            _p(new Private)
        {
            FTK_P();
            p.buffer = buffer;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &p.previous);
            p.buffer->bind();
        }

        OffscreenBufferBinding::~OffscreenBufferBinding()
        {
            glBindFramebuffer(GL_FRAMEBUFFER, _p->previous);
        }
    }
}
