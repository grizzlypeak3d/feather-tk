// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

// The same scene through the OpenGL renderer and the GPU renderer, read
// back and compared. Both are IRender, so the scene is drawn by one
// function that does not know which it has.
//
// ftk-gpu-test [output directory]

#include <ftk/GPU/OffscreenBuffer.h>
#include <ftk/GPU/Present.h>
#include <ftk/GPU/Render.h>
#include <ftk/GPU/Shader.h>
#include <ftk/GPU/System.h>
#include <ftk/GPU/Texture.h>

#include <ftk/GL/GL.h>
#include <ftk/GL/Init.h>
#include <ftk/GL/OffscreenBuffer.h>
#include <ftk/GL/Render.h>
#include <ftk/GL/Window.h>

#include <ftk/Core/Context.h>
#include <ftk/Core/FontSystem.h>
#include <ftk/Core/ImageIO.h>
#include <ftk/Core/LogSystem.h>

#include <SDL3/SDL.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>

using namespace ftk;

namespace
{
    const Size2I size(800, 480);

    std::shared_ptr<Image> gradient(int w, int h, ImageType type, float phase)
    {
        auto out = Image::create(w, h, type);
        const int channels = getChannelCount(type);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const float v[4] =
                {
                    x / static_cast<float>(w - 1),
                    y / static_cast<float>(h - 1),
                    phase,
                    // A hole in the middle, to be seen through.
                    std::hypot(x - w / 2.F, y - h / 2.F) < w / 4.F ? .25F : 1.F
                };
                const float l[2] = { (v[0] + v[1]) / 2.F, v[3] };
                const float* c = channels < 3 ? l : v;
                const size_t i = static_cast<size_t>(y) * w + x;
                switch (type)
                {
                case ImageType::L_U8:
                case ImageType::LA_U8:
                case ImageType::RGB_U8:
                case ImageType::RGBA_U8:
                    for (int k = 0; k < channels; ++k)
                    {
                        out->getData()[i * channels + k] = static_cast<uint8_t>(c[k] * 255.F + .5F);
                    }
                    break;
                case ImageType::RGB_U16:
                case ImageType::RGBA_U16:
                    for (int k = 0; k < channels; ++k)
                    {
                        reinterpret_cast<uint16_t*>(out->getData())[i * channels + k] =
                            static_cast<uint16_t>(c[k] * 65535.F + .5F);
                    }
                    break;
                case ImageType::RGB_F32:
                case ImageType::RGBA_F32:
                    for (int k = 0; k < channels; ++k)
                    {
                        reinterpret_cast<float*>(out->getData())[i * channels + k] = c[k];
                    }
                    break;
                default: break;
                }
            }
        }
        return out;
    }

    std::shared_ptr<Image> yuv(int w, int h)
    {
        auto out = Image::create(w, h, ImageType::YUV_420P_U8);
        uint8_t* p = out->getData();
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                *p++ = static_cast<uint8_t>(16 + 219 * x / (w - 1));
            }
        }
        for (int plane = 0; plane < 2; ++plane)
        {
            for (int y = 0; y < h / 2; ++y)
            {
                for (int x = 0; x < w / 2; ++x)
                {
                    *p++ = static_cast<uint8_t>(plane ?
                        (64 + 128 * y / (h / 2 - 1)) :
                        (192 - 128 * x / (w / 2 - 1)));
                }
            }
        }
        return out;
    }

    // Chroma in stripes a sample wide, which shows where it is drawn: half a
    // pixel off is the difference between a stripe and the one next to it.
    std::shared_ptr<Image> chromaStripes(int w, int h, ImageType type, ChromaLocation location)
    {
        ImageInfo info(w, h, type);
        info.chromaLocation = location;
        auto out = Image::create(info);
        uint8_t* p = out->getData();
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                *p++ = static_cast<uint8_t>(96 + 64 * x / (w - 1));
            }
        }
        const Size2I subsampling = getChromaSubsampling(type);
        for (int plane = 0; plane < 2; ++plane)
        {
            for (int y = 0; y < h / subsampling.h; ++y)
            {
                for (int x = 0; x < w / subsampling.w; ++x)
                {
                    *p++ = plane ?
                        static_cast<uint8_t>(y % 2 ? 208 : 48) :
                        static_cast<uint8_t>(x % 2 ? 208 : 48);
                }
            }
        }
        return out;
    }

    // Enough of a half float for the values here: positive and in range.
    uint16_t toHalf(float value)
    {
        uint32_t bits = 0;
        std::memcpy(&bits, &value, 4);
        const int exponent = static_cast<int>((bits >> 23) & 0xFF) - 127 + 15;
        if (exponent <= 0)
        {
            return 0;
        }
        return static_cast<uint16_t>((exponent << 10) | ((bits >> 13) & 0x3FF));
    }

    // Half float RGB with a plane for each channel, which is how the
    // OpenEXR reader hands over most of what it reads: three single channel
    // textures, and nothing to widen to four channels.
    std::shared_ptr<Image> planes(int w, int h)
    {
        auto out = Image::create(w, h, ImageType::RGB_F16_P);
        uint16_t* p = reinterpret_cast<uint16_t*>(out->getData());
        for (int plane = 0; plane < 3; ++plane)
        {
            for (int y = 0; y < h; ++y)
            {
                for (int x = 0; x < w; ++x)
                {
                    const float v[3] =
                    {
                        x / static_cast<float>(w - 1),
                        y / static_cast<float>(h - 1),
                        .25F
                    };
                    *p++ = toHalf(v[plane]);
                }
            }
        }
        return out;
    }

    struct Scene
    {
        std::vector<std::shared_ptr<Glyph> > title;
        std::vector<std::shared_ptr<Glyph> > body;
        FontMetrics titleMetrics;
        FontMetrics bodyMetrics;
        std::vector<std::pair<std::string, std::shared_ptr<Image> > > images;
        std::shared_ptr<Image> poolA;
        std::shared_ptr<Image> poolB;
        std::shared_ptr<Image> video;
        std::shared_ptr<Image> planes;
        std::shared_ptr<Image> large;
        std::shared_ptr<Image> largeVideo;
        std::vector<std::shared_ptr<Image> > chroma;
    };

    Scene createScene(const std::shared_ptr<FontSystem>& fontSystem)
    {
        Scene out;
        const FontInfo titleFont(getDefaultFont(FontType::Bold), 28);
        const FontInfo bodyFont(getDefaultFont(FontType::Regular), 14);
        out.title = fontSystem->getGlyphs("One scene, two renderers", titleFont);
        out.titleMetrics = fontSystem->getMetrics(titleFont);
        out.body = fontSystem->getGlyphs(
            "The quick brown fox jumps over the lazy dog. 0123456789\n"
            "Rectangles, lines, meshes, text and images, drawn through IRender.",
            bodyFont);
        out.bodyMetrics = fontSystem->getMetrics(bodyFont);
        for (const ImageType type :
            {
                ImageType::L_U8,
                ImageType::LA_U8,
                ImageType::RGB_U8,
                ImageType::RGBA_U8,
                ImageType::RGB_U16,
                ImageType::RGBA_U16,
                ImageType::RGB_F32,
                ImageType::RGBA_F32
            })
        {
            std::stringstream ss;
            ss << type;
            out.images.push_back(std::make_pair(ss.str(), gradient(96, 64, type, .5F)));
        }
        out.poolA = gradient(96, 64, ImageType::RGB_U8, 0.F);
        out.poolB = gradient(96, 64, ImageType::RGB_U8, 1.F);
        out.video = yuv(96, 64);
        out.planes = planes(96, 64);
        out.large = gradient(640, 400, ImageType::RGBA_U8, .25F);
        out.largeVideo = yuv(640, 400);
        out.chroma.push_back(chromaStripes(16, 8, ImageType::YUV_422P_U8, ChromaLocation::Left));
        out.chroma.push_back(chromaStripes(16, 8, ImageType::YUV_420P_U8, ChromaLocation::TopLeft));
        out.chroma.push_back(chromaStripes(16, 8, ImageType::YUV_420P_U8, ChromaLocation::Center));
        return out;
    }

    void draw(const std::shared_ptr<IRender>& render, const Scene& scene)
    {
        render->drawRect(Box2F(0, 0, size.w, size.h), Color4F(.14F, .15F, .17F));

        // Text.
        render->drawText(scene.title, scene.titleMetrics, V2F(20, 14), Color4F(1.F, 1.F, 1.F));
        render->drawText(scene.body, scene.bodyMetrics, V2F(20, 56), Color4F(.8F, .82F, .85F));

        // Rectangles over one another, and through one another.
        render->drawRect(Box2F(20, 110, 120, 80), Color4F(.85F, .25F, .2F));
        render->drawRect(Box2F(70, 140, 120, 80), Color4F(.2F, .6F, .9F, .6F));
        render->drawRects(
            { Box2F(210, 110, 30, 30), Box2F(250, 110, 30, 30), Box2F(290, 110, 30, 30) },
            Color4F(.95F, .8F, .2F));

        // Lines.
        std::vector<std::pair<V2F, V2F> > lines;
        for (int i = 0; i < 8; ++i)
        {
            lines.push_back(std::make_pair(V2F(210, 160 + i * 8), V2F(320, 150 + i * 10)));
        }
        render->drawLines(lines, Color4F(.6F, .9F, .6F), LineOptions{ 2.F });

        // Meshes.
        {
            TriMesh2F mesh;
            mesh.v.push_back(V2F(350, 220));
            mesh.v.push_back(V2F(410, 110));
            mesh.v.push_back(V2F(470, 220));
            mesh.triangles.push_back({ 1, 3, 2 });
            render->drawMesh(mesh, Color4F(.7F, .4F, .9F));
        }
        {
            TriMesh2F mesh;
            mesh.v.push_back(V2F(500, 110));
            mesh.v.push_back(V2F(780, 110));
            mesh.v.push_back(V2F(780, 220));
            mesh.v.push_back(V2F(500, 220));
            mesh.c.push_back(V4F(1.F, 0.F, 0.F, 1.F));
            mesh.c.push_back(V4F(0.F, 1.F, 0.F, 1.F));
            mesh.c.push_back(V4F(0.F, 0.F, 1.F, 1.F));
            mesh.c.push_back(V4F(1.F, 1.F, 1.F, 1.F));
            mesh.triangles.push_back({ Vertex2(1, 0, 1), Vertex2(3, 0, 3), Vertex2(2, 0, 2) });
            mesh.triangles.push_back({ Vertex2(3, 0, 3), Vertex2(1, 0, 1), Vertex2(4, 0, 4) });
            // And one that winds the other way, which neither draws.
            mesh.triangles.push_back({ Vertex2(1, 0, 1), Vertex2(2, 0, 2), Vertex2(3, 0, 3) });
            render->drawColorMesh(mesh);
        }

        // Images of each type, over a checker so the alpha shows.
        int x = 20;
        for (const auto& i : scene.images)
        {
            render->drawRect(Box2F(x, 250, 48, 64), Color4F(.5F, .5F, .5F));
            render->drawRect(Box2F(x + 48, 250, 48, 64), Color4F(.3F, .3F, .3F));
            render->drawImage(i.second, Box2F(x, 250, 96, 64));
            x += 96;
        }

        // Two images through one pooled texture in the same frame: each
        // has to come out as itself.
        ImageOptions pooled;
        pooled.cache = false;
        render->drawImage(scene.poolA, Box2F(20, 340, 96, 64), Color4F(1.F, 1.F, 1.F), pooled);
        render->drawImage(scene.poolB, Box2F(126, 340, 96, 64), Color4F(1.F, 1.F, 1.F), pooled);

        // Video, enlarged, and a channel of it.
        render->drawImage(scene.video, Box2F(240, 340, 192, 128));
        ImageOptions red;
        red.channelDisplay = ChannelDisplay::Red;
        render->drawImage(scene.video, Box2F(442, 340, 96, 64), Color4F(1.F, 1.F, 1.F), red);

        render->drawImage(scene.planes, Box2F(442, 410, 96, 64));

        // Where the chroma is drawn, for each place it can sit: at the
        // picture's size, and enlarged with its pixels blended and showing.
        {
            ImageOptions pixels;
            pixels.imageFilters.magnify = ImageFilter::Nearest;
            int x = 20;
            for (const auto& i : scene.chroma)
            {
                render->drawImage(i, Box2F(x, 410, 16, 8));
                render->drawImage(i, Box2F(x, 424, 64, 32));
                render->drawImage(i, Box2F(x + 70, 424, 64, 32), Color4F(1.F, 1.F, 1.F), pixels);
                x += 140;
            }
        }

        // Reduced with the two pass resample, which is two more shaders
        // and a buffer in between.
        ImageOptions reduced;
        reduced.imageFilters.minify = ImageFilter::HighQuality;
        render->drawImage(scene.large, Box2F(560, 410, 100, 62), Color4F(1.F, 1.F, 1.F), reduced);
        render->drawImage(scene.largeVideo, Box2F(670, 410, 100, 62), Color4F(1.F, 1.F, 1.F), reduced);

        // Clipping.
        render->setClipRectEnabled(true);
        render->setClipRect(Box2I(560, 340, 150, 60));
        render->drawRect(Box2F(540, 320, 300, 200), Color4F(.2F, .3F, .2F));
        render->drawText(scene.title, scene.titleMetrics, V2F(545, 350), Color4F(1.F, .9F, .5F));
        render->setClipRectEnabled(false);
    }

    void write(
        const std::shared_ptr<Context>& context,
        const std::filesystem::path& path,
        const std::shared_ptr<Image>& image)
    {
        auto io = context->getSystem<ImageIO>();
        if (auto writer = io->write(path, image->getInfo()))
        {
            writer->write(image);
        }
    }
}

namespace
{
    // Two image files against one another: screenshots of an application
    // taken with each renderer.
    int compare(
        const std::shared_ptr<Context>& context,
        const std::filesystem::path& a,
        const std::filesystem::path& b,
        const std::filesystem::path& diff)
    {
        auto io = context->getSystem<ImageIO>();
        const auto imageA = io->read(a)->read();
        const auto imageB = io->read(b)->read();
        if (imageA->getInfo().size != imageB->getInfo().size ||
            imageA->getType() != imageB->getType())
        {
            std::cout << "Different sizes or types" << std::endl;
            return 1;
        }
        size_t differing = 0;
        size_t far = 0;
        int max = 0;
        const size_t count = imageA->getByteCount();
        auto diffImage = Image::create(imageA->getInfo());
        const int channels = getChannelCount(imageA->getType());
        for (size_t i = 0; i < count; ++i)
        {
            const int d = std::abs(
                static_cast<int>(imageA->getData()[i]) -
                static_cast<int>(imageB->getData()[i]));
            max = std::max(max, d);
            differing += d > 2;
            far += d > 32;
            diffImage->getData()[i] = 4 == channels && 3 == (i % 4) ?
                255 :
                static_cast<uint8_t>(std::min(255, d * 8));
        }
        if (!diff.empty())
        {
            if (auto writer = io->write(diff, diffImage->getInfo()))
            {
                writer->write(diffImage);
            }
        }
        std::cout << a.filename().string() << ": " << imageA->getInfo().size <<
            ", max " << max <<
            ", off by more than 2: " << 100.0 * differing / count << "%" <<
            ", by more than 32: " << far << std::endl;
        return 0 == far ? 0 : 1;
    }
}

namespace
{
    // What goes to a window, for each kind of swapchain, checked against
    // the same arithmetic done here.
    bool present(const std::shared_ptr<gpu::System>& system)
    {
        const Size2I size(16, 16);
        const float in[3] = { .5F, 1.F, 2.F };
        const float sdrWhiteLevel = 203.F / 80.F;

        auto source = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_F32);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(source);
        RenderOptions options;
        options.clearColor = Color4F(in[0], in[1], in[2], 1.F);
        render->begin(size, options);
        render->end();

        // One pixel read back, which is what the color picker reads.
        const Color4F pixel = source->getPixel(V2I(8, 8));
        const bool pixelOK =
            std::fabs(pixel.r - in[0]) < .001F &&
            std::fabs(pixel.g - in[1]) < .001F &&
            std::fabs(pixel.b - in[2]) < .001F;
        std::cout << "Pixel: " << pixel.r << " " << pixel.g << " " << pixel.b <<
            ", expected " << in[0] << " " << in[1] << " " << in[2] << std::endl;

        const auto toLinear = [](float v)
        {
            return v <= .04045F ? v / 12.92F : std::pow((v + .055F) / 1.055F, 2.4F);
        };
        const auto toPQ = [](float nits)
        {
            const float m1 = .1593017578125F;
            const float m2 = 78.84375F;
            const float c1 = .8359375F;
            const float c2 = 18.8515625F;
            const float c3 = 18.6875F;
            const float y = std::pow(std::min(std::max(nits / 10000.F, 0.F), 1.F), m1);
            return std::pow((c1 + c2 * y) / (1.F + c3 * y), m2);
        };
        const float l[3] = { toLinear(in[0]), toLinear(in[1]), toLinear(in[2]) };
        const float m[3][3] =
        {
            { .627404F, .329283F, .043313F },
            { .069097F, .919540F, .011362F },
            { .016391F, .088013F, .895595F }
        };

        bool out = pixelOK;
        auto presenter = gpu::Present::create(system);
        for (const auto composition :
            {
                gpu::Composition::SDR,
                gpu::Composition::HDRExtendedLinear,
                gpu::Composition::HDR10
            })
        {
            float expected[3] = { in[0], in[1], in[2] };
            for (int i = 0; i < 3; ++i)
            {
                if (gpu::Composition::HDRExtendedLinear == composition)
                {
                    expected[i] = l[i] * sdrWhiteLevel;
                }
                else if (gpu::Composition::HDR10 == composition)
                {
                    expected[i] = toPQ(
                        (m[i][0] * l[0] + m[i][1] * l[1] + m[i][2] * l[2]) * sdrWhiteLevel * 80.F);
                }
            }
            auto destination = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_F32);
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(system->getDevice());
            presenter->draw(
                cmd,
                source->getTexture(),
                destination->getTexture(),
                static_cast<int>(SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT),
                composition,
                sdrWhiteLevel,
                false);
            SDL_SubmitGPUCommandBuffer(cmd);
            const auto image = destination->read();
            const float* p = reinterpret_cast<const float*>(image->getData()) + (8 * 16 + 8) * 4;
            float max = 0.F;
            for (int i = 0; i < 3; ++i)
            {
                max = std::max(max, std::fabs(p[i] - expected[i]));
            }
            std::cout << "Present " << gpu::getLabel(composition) << ": " <<
                p[0] << " " << p[1] << " " << p[2] << ", expected " <<
                expected[0] << " " << expected[1] << " " << expected[2] << std::endl;
            out &= max < .001F;
        }

        // Dithering into an eight bit surface: a value halfway between two
        // steps comes out as one of them everywhere without it, and as both
        // of them, in proportion, with it.
        {
            const float half = 128.5F / 255.F;
            auto halfSource = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_F32);
            render->setTarget(halfSource);
            RenderOptions halfOptions;
            halfOptions.clearColor = Color4F(half, half, half, 1.F);
            render->begin(size, halfOptions);
            render->end();
            for (const bool dither : { false, true })
            {
                auto destination = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_U8);
                SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(system->getDevice());
                presenter->draw(
                    cmd,
                    halfSource->getTexture(),
                    destination->getTexture(),
                    static_cast<int>(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM),
                    gpu::Composition::SDR,
                    1.F,
                    dither);
                SDL_SubmitGPUCommandBuffer(cmd);
                const auto image = destination->read();
                size_t low = 0;
                size_t high = 0;
                size_t other = 0;
                for (int i = 0; i < size.w * size.h; ++i)
                {
                    const uint8_t v = image->getData()[i * 4];
                    if (128 == v) ++low;
                    else if (129 == v) ++high;
                    else ++other;
                }
                std::cout << "Dither " << (dither ? "on" : "off") << ": " <<
                    low << " low, " << high << " high, " << other << " other" << std::endl;
                const size_t count = size.w * size.h;
                const bool ok = dither ?
                    (0 == other && low >= count / 4 && high >= count / 4) :
                    (0 == other && (0 == low || 0 == high));
                out &= ok;
            }
        }
        return out;
    }
}

namespace
{
    // The same, into a real swapchain of each kind. Nothing can be read
    // back from one, so this is whether it can be done at all, with the
    // API's validation watching. The window is never shown where that can
    // be done: SDL's Vulkan driver has no swapchain texture for a hidden
    // window, so there it is shown, for a moment.
    //
    // Which kinds there are is the desktop's to say: a kind it does not
    // offer is reported and is not a failure, and one it offers has to be
    // presented to.
    bool swapchain(const std::shared_ptr<gpu::System>& system)
    {
        bool out = true;
        SDL_GPUDevice* device = system->getDevice();
        const bool vulkan = "vulkan" == system->getDriver();
        SDL_Window* window = SDL_CreateWindow(
            "ftk-gpu-test",
            320,
            240,
            SDL_WINDOW_HIGH_PIXEL_DENSITY |
                (vulkan ? SDL_WINDOW_VULKAN : SDL_WINDOW_HIDDEN));
        if (!window || !SDL_ClaimWindowForGPUDevice(device, window))
        {
            std::cout << "Swapchain: " << SDL_GetError() << std::endl;
            return false;
        }
        const bool shown = !(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN);
        if (shown)
        {
            if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
            {
                std::cout << "Display: " << mode->refresh_rate << " frames a second" << std::endl;
            }
        }
        const Size2I size(320, 240);
        auto source = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_F16);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(source);
        render->begin(size);
        render->drawRect(Box2F(0, 0, 160, 240), Color4F(2.F, 2.F, 2.F));
        render->end();
        auto presenter = gpu::Present::create(system);
        for (const auto composition :
            {
                gpu::Composition::SDR,
                gpu::Composition::HDRExtendedLinear,
                gpu::Composition::HDR10
            })
        {
            const auto got = gpu::setComposition(system, window, composition);
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
            SDL_GPUTexture* texture = nullptr;
            Uint32 w = 0;
            Uint32 h = 0;
            const bool acquired =
                SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &texture, &w, &h) &&
                texture;
            if (acquired)
            {
                presenter->draw(
                    cmd,
                    source->getTexture(),
                    texture,
                    static_cast<int>(SDL_GetGPUSwapchainTextureFormat(device, window)),
                    got);
            }
            SDL_SubmitGPUCommandBuffer(cmd);
            SDL_WaitForGPUIdle(device);

            // Whether presenting waits for the display: more frames, timed.
            // Only a window that is shown is kept to the display's pace.
            double rate = 0.0;
            if (acquired && shown)
            {
                const int frames = 60;
                const auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < frames; ++i)
                {
                    cmd = SDL_AcquireGPUCommandBuffer(device);
                    texture = nullptr;
                    if (SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &texture, &w, &h) && texture)
                    {
                        presenter->draw(
                            cmd,
                            source->getTexture(),
                            texture,
                            static_cast<int>(SDL_GetGPUSwapchainTextureFormat(device, window)),
                            got);
                    }
                    SDL_SubmitGPUCommandBuffer(cmd);
                }
                const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - t0;
                rate = frames / seconds.count();
            }

            std::cout << "Swapchain " << gpu::getLabel(composition) << ": " <<
                (got == composition ? "supported" : "not supported") << ", " <<
                (acquired ? "presented" : "no texture to present to") <<
                " (" << w << "x" << h << ")";
            if (rate > 0.0)
            {
                std::cout << ", " << rate << " frames a second";
            }
            std::cout << std::endl;
            out &= got != composition || acquired;
        }
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyWindow(window);
        return out;
    }
}

namespace
{
    // A buffer with no size is refused as the OpenGL one is, rather than
    // left to the device: with FTK_GPU_DEBUG that is an assertion.
    bool invalid(const std::shared_ptr<gpu::System>& system)
    {
        bool out = false;
        try
        {
            gpu::OffscreenBuffer::create(system, Size2I(0, 0));
        }
        catch (const std::exception&)
        {
            out = true;
        }
        std::cout << "Buffer without a size: " << (out ? "refused" : "not refused") << std::endl;
        return out;
    }

    // What is larger than a texture can be is refused, or not drawn, where
    // Metal would end the program. What is drawn after it still is.
    bool large(const std::shared_ptr<gpu::System>& system)
    {
        const Size2I size(gpu::getMaxTextureSize() + 1, 4);
        int refused = 0;
        try
        {
            gpu::OffscreenBuffer::create(system, size);
        }
        catch (const std::exception&)
        {
            ++refused;
        }
        try
        {
            gpu::Texture::create(system, ImageInfo(size, ImageType::L_U8));
        }
        catch (const std::exception&)
        {
            ++refused;
        }

        auto image = Image::create(size, ImageType::L_U8);
        std::memset(image->getData(), 255, image->getByteCount());
        auto buffer = gpu::OffscreenBuffer::create(system, Size2I(16, 16), gpu::BufferType::RGBA_U8);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(buffer);
        render->begin(buffer->getSize());
        render->drawImage(image, Box2F(0, 0, 16, 16));
        render->drawRect(Box2F(8, 0, 8, 16), Color4F(1.F, 0.F, 0.F));
        render->end();
        const Color4F left = buffer->getPixel(V2I(4, 8));
        const Color4F right = buffer->getPixel(V2I(12, 8));
        // A box of pixels comes back as their average: half of them red,
        // and the part of a box that is off the buffer left out.
        const Color4F all = buffer->getPixelAverage(Box2I(0, 0, 16, 16));
        const Color4F edge = buffer->getPixelAverage(Box2I(12, -4, 16, 8));
        // Several at once, each in its own row and column: a second
        // rectangle makes the top rows different from the bottom ones.
        render->setTarget(buffer);
        render->begin(buffer->getSize());
        render->drawImage(image, Box2F(0, 0, 16, 16));
        render->drawRect(Box2F(8, 0, 8, 16), Color4F(1.F, 0.F, 0.F));
        render->drawRect(Box2F(0, 0, 16, 4), Color4F(0.F, 1.F, 0.F));
        render->end();
        const std::vector<V2I> positions =
        {
            V2I(2, 1), V2I(12, 1), V2I(2, 12), V2I(12, 12), V2I(40, 40)
        };
        const std::vector<Color4F> colors = buffer->getPixels(positions);
        const bool several =
            5 == colors.size() &&
            colors[0].g > .99F && colors[0].r < .01F &&
            colors[1].g > .99F && colors[1].r < .01F &&
            colors[2].g < .01F && colors[2].r < .01F &&
            colors[3].g < .01F && colors[3].r > .99F &&
            0.F == colors[4].a;
        const bool average =
            std::abs(all.r - .5F) < .01F &&
            edge.r > .99F &&
            several;
        const bool out = 2 == refused && left.r < .01F && right.r > .99F && average;
        std::cout << "Larger than a texture: " << (out ? "refused" : "not refused") << std::endl;
        return out;
    }

    // The 32-bit integer types are drawn as zero to one, as the 8 and
    // 16-bit ones are: there is no texture format for them, so they are
    // kept as float. A picture of a quarter and of three quarters, in each
    // channel count.
    bool uint32(const std::shared_ptr<gpu::System>& system)
    {
        bool out = true;
        auto buffer = gpu::OffscreenBuffer::create(system, Size2I(16, 16), gpu::BufferType::RGBA_F32);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        for (const ImageType type :
            {
                ImageType::L_U32,
                ImageType::LA_U32,
                ImageType::RGB_U32,
                ImageType::RGBA_U32
            })
        {
            const int channels = getChannelCount(type);
            auto image = Image::create(2, 1, type);
            uint32_t* p = reinterpret_cast<uint32_t*>(image->getData());
            for (int c = 0; c < channels; ++c)
            {
                // The last channel of two and of four is the alpha.
                const bool alpha = (2 == channels || 4 == channels) && c == channels - 1;
                p[c] = alpha ? 0xFFFFFFFF : 0x40000000;
                p[channels + c] = alpha ? 0xFFFFFFFF : 0xC0000000;
            }
            ImageOptions imageOptions;
            imageOptions.imageFilters.minify = ImageFilter::Nearest;
            imageOptions.imageFilters.magnify = ImageFilter::Nearest;
            render->setTarget(buffer);
            render->begin(buffer->getSize());
            render->drawImage(image, Box2F(0, 0, 16, 16), Color4F(1.F, 1.F, 1.F), imageOptions);
            render->end();
            const Color4F left = buffer->getPixel(V2I(4, 8));
            const Color4F right = buffer->getPixel(V2I(12, 8));
            const bool drawn =
                std::abs(left.r - .25F) < .01F &&
                std::abs(right.r - .75F) < .01F &&
                std::abs(left.b - .25F) < .01F &&
                std::abs(right.b - .75F) < .01F &&
                left.a > .99F;
            if (!drawn)
            {
                std::cout << "32-bit integer " << type << ": " <<
                    left.r << " " << left.g << " " << left.b << " " << left.a << ", " <<
                    right.r << " " << right.g << " " << right.b << " " << right.a << std::endl;
            }
            out &= drawn;
        }
        std::cout << "32-bit integer images: " << (out ? "drawn" : "not drawn") << std::endl;
        return out;
    }

    // More images in one pass than the texture cache holds: each has to
    // come out as itself. A draw is kept until the pass is written, and
    // the cache lets go of a texture as soon as another needs the room, so
    // the pass has to hold what its draws refer to.
    bool eviction(const std::shared_ptr<gpu::System>& system)
    {
        const int count = 16;
        const int cell = 8;
        auto buffer = gpu::OffscreenBuffer::create(system, Size2I(count * cell, cell), gpu::BufferType::RGBA_U8);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(buffer);
        RenderOptions options;
        // Room for one of them.
        options.textureCacheByteCount = cell * cell * 4;
        options.texturePoolByteCount = cell * cell * 4;
        render->begin(buffer->getSize(), options);
        for (int i = 0; i < count; ++i)
        {
            auto image = Image::create(cell, cell, ImageType::RGBA_U8);
            const uint8_t value = static_cast<uint8_t>(i * 16);
            uint8_t* data = image->getData();
            for (size_t j = 0; j < image->getByteCount(); j += 4)
            {
                data[j] = value;
                data[j + 1] = 255 - value;
                data[j + 2] = 128;
                data[j + 3] = 255;
            }
            ImageOptions imageOptions;
            // Half through the cache and half through the pool.
            imageOptions.cache = 0 == i % 2;
            render->drawImage(image, Box2F(i * cell, 0, cell, cell), Color4F(1.F, 1.F, 1.F), imageOptions);
        }
        render->end();
        bool out = true;
        for (int i = 0; i < count; ++i)
        {
            const Color4F color = buffer->getPixel(V2I(i * cell + cell / 2, cell / 2));
            const int r = static_cast<int>(color.r * 255.F + .5F);
            const int g = static_cast<int>(color.g * 255.F + .5F);
            if (std::abs(r - i * 16) > 1 || std::abs(g - (255 - i * 16)) > 1)
            {
                std::cout << "Image " << i << " came out as " << r << " " << g << std::endl;
                out = false;
            }
        }
        std::cout << "Images past the cache: " << (out ? "each as itself" : "wrong") << std::endl;
        return out;
    }

    // The texture pool counts an entry by all it takes on the GPU -- a
    // video frame's is two textures and two transfer buffers -- and keeps
    // what a frame draws with even when that is over its limit, letting go
    // of the sizes that frame did not draw. The transfer buffers are
    // counted with the textures.
    bool pool(const std::shared_ptr<gpu::System>& system)
    {
        const int size = 64;
        const size_t byteCount = size * size * 4;
        auto buffer = gpu::OffscreenBuffer::create(system, Size2I(size, size), gpu::BufferType::RGBA_U8);
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(buffer);
        RenderOptions options;
        options.texturePoolByteCount = 1;
        ImageOptions imageOptions;
        imageOptions.cache = false;
        std::vector<size_t> poolCounts;
        std::vector<size_t> poolByteCounts;
        std::vector<size_t> textureByteCounts;
        const auto frame = [&](int w, uint8_t value)
        {
            auto image = Image::create(w, size, ImageType::RGBA_U8);
            uint8_t* data = image->getData();
            for (size_t i = 0; i < image->getByteCount(); i += 4)
            {
                data[i] = data[i + 1] = data[i + 2] = value;
                data[i + 3] = 255;
            }
            render->begin(buffer->getSize(), options);
            render->drawImage(image, Box2F(0, 0, size, size), Color4F(1.F, 1.F, 1.F), imageOptions);
            render->end();
            poolCounts.push_back(gpu::Render::getTexturePoolCount());
            poolByteCounts.push_back(gpu::Render::getTexturePoolByteCount());
            textureByteCounts.push_back(gpu::Texture::getTotalByteCount());
        };
        const size_t poolCount = gpu::Render::getTexturePoolCount();
        const size_t poolByteCount = gpu::Render::getTexturePoolByteCount();
        frame(size, 64);
        frame(size, 128);
        frame(size, 192);
        const Color4F color = buffer->getPixel(V2I(size / 2, size / 2));
        frame(size / 2, 255);
        const bool out =
            // The entry stays, counted by its two textures and two
            // transfer buffers, though the limit is less than one.
            poolCount + 1 == poolCounts[0] &&
            poolCount + 1 == poolCounts[2] &&
            poolByteCount + byteCount * 4 == poolByteCounts[2] &&
            // The first copy makes one transfer buffer, the second the
            // other, and after that there are no more.
            textureByteCounts[1] == textureByteCounts[0] + byteCount &&
            textureByteCounts[2] == textureByteCounts[1] &&
            std::abs(static_cast<int>(color.r * 255.F + .5F) - 192) <= 1 &&
            // Another size takes the place of the one not drawn.
            poolCount + 1 == poolCounts[3] &&
            poolByteCount + byteCount * 2 == poolByteCounts[3];
        std::cout << "Texture pool: " << (out ? "counted and kept" : "wrong") << std::endl;
        if (!out)
        {
            for (size_t i = 0; i < poolCounts.size(); ++i)
            {
                std::cout << "    frame " << i << ": " << poolCounts[i] << " entries, " <<
                    poolByteCounts[i] << " bytes; textures " << textureByteCounts[i] << " bytes" << std::endl;
            }
        }
        return out;
    }

    // A buffer read back as each type of image a file is written from, in
    // each layout: what OpenGL's glReadPixels gives the writers. The buffer
    // is one color with a row of another along the top, an odd width so
    // that aligned rows are padded.
    bool readback(const std::shared_ptr<gpu::System>& system)
    {
        const Size2I size(5, 3);
        const float color[4] = { .25F, .5F, .75F, 1.F };
        const float top[4] = { 1.F, 0.F, .5F, 1.F };
        auto buffer = gpu::OffscreenBuffer::create(system, size, gpu::BufferType::RGBA_F32);
        // What a renderer holds for its vertices is counted while it has
        // them and not after it has gone, which the diagnostics read.
        const size_t vertexByteCount = gpu::Render::getVertexByteCount();
        auto render = gpu::Render::create(system, nullptr, nullptr);
        render->setTarget(buffer);
        RenderOptions options;
        options.clearColor = Color4F(color[0], color[1], color[2], color[3]);
        render->begin(size, options);
        render->drawRect(Box2F(0, 0, size.w, 1), Color4F(top[0], top[1], top[2], top[3]));
        render->end();
        const bool counted = gpu::Render::getVertexByteCount() > vertexByteCount;
        render.reset();
        const bool uncounted = gpu::Render::getVertexByteCount() == vertexByteCount;
        if (!counted || !uncounted)
        {
            std::cout << "Vertices: " << gpu::Render::getVertexByteCount() <<
                " bytes counted after a renderer has gone, " << vertexByteCount << " before" << std::endl;
        }

        const auto fromHalf = [](uint16_t value)
        {
            const int exponent = (value >> 10) & 0x1F;
            const int mantissa = value & 0x3FF;
            float out = 0.F;
            if (exponent > 0)
            {
                out = std::ldexp(1.F + mantissa / 1024.F, exponent - 15);
            }
            return (value & 0x8000) ? -out : out;
        };

        bool out = counted && uncounted;
        int count = 0;
        for (const ImageType type :
            {
                ImageType::L_U8, ImageType::L_U16, ImageType::L_F16, ImageType::L_F32,
                ImageType::RGB_U8, ImageType::RGB_U10, ImageType::RGB_U16,
                ImageType::RGB_F16, ImageType::RGB_F32,
                ImageType::RGBA_U8, ImageType::RGBA_U16, ImageType::RGBA_F16, ImageType::RGBA_F32
            })
        {
            for (const bool mirrorY : { true, false })
            {
                for (const int alignment : { 1, 4 })
                {
                    for (const Endian endian : { getEndian(), opposite(getEndian()) })
                    {
                        ImageInfo info(size, type);
                        info.layout.mirror.y = mirrorY;
                        info.layout.alignment = alignment;
                        info.layout.endian = endian;
                        const auto image = buffer->read(info);
                        ++count;
                        const size_t stride = image->getByteCount() / size.h;
                        const int channels = getChannelCount(type);
                        const size_t componentSize = getBitDepth(type) / 8;
                        float max = 0.F;
                        for (int y = 0; y < size.h; ++y)
                        {
                            // Which row of the picture this row of the
                            // image is, counted from the top.
                            const int row = mirrorY ? y : (size.h - 1 - y);
                            const float* expected = 0 == row ? top : color;
                            for (int x = 0; x < size.w; ++x)
                            {
                                const uint8_t* data = image->getData() + y * stride;
                                float values[4] = { 0.F, 0.F, 0.F, 1.F };
                                if (ImageType::RGB_U10 == type)
                                {
                                    uint32_t word = 0;
                                    std::memcpy(&word, data + x * 4, 4);
                                    if (endian != getEndian())
                                    {
                                        swapEndian(&word, 1, 4);
                                    }
                                    values[0] = ((word >> 22) & 0x3FF) / 1023.F;
                                    values[1] = ((word >> 12) & 0x3FF) / 1023.F;
                                    values[2] = ((word >> 2) & 0x3FF) / 1023.F;
                                }
                                else
                                {
                                    for (int c = 0; c < channels; ++c)
                                    {
                                        uint8_t bytes[4] = { 0, 0, 0, 0 };
                                        std::memcpy(
                                            bytes,
                                            data + (x * channels + c) * componentSize,
                                            componentSize);
                                        if (endian != getEndian() && componentSize > 1)
                                        {
                                            swapEndian(bytes, 1, componentSize);
                                        }
                                        switch (type)
                                        {
                                        case ImageType::L_U8:
                                        case ImageType::RGB_U8:
                                        case ImageType::RGBA_U8:
                                            values[c] = bytes[0] / 255.F;
                                            break;
                                        case ImageType::L_U16:
                                        case ImageType::RGB_U16:
                                        case ImageType::RGBA_U16:
                                        {
                                            uint16_t v = 0;
                                            std::memcpy(&v, bytes, 2);
                                            values[c] = v / 65535.F;
                                            break;
                                        }
                                        case ImageType::L_F16:
                                        case ImageType::RGB_F16:
                                        case ImageType::RGBA_F16:
                                        {
                                            uint16_t v = 0;
                                            std::memcpy(&v, bytes, 2);
                                            values[c] = fromHalf(v);
                                            break;
                                        }
                                        default:
                                            std::memcpy(&values[c], bytes, 4);
                                            break;
                                        }
                                    }
                                }
                                // One channel is the red one, and there is
                                // no alpha to look at in three.
                                const int compare = 1 == channels ? 1 : (ImageType::RGB_U10 == type ? 3 : channels);
                                for (int c = 0; c < compare; ++c)
                                {
                                    max = std::max(max, std::fabs(values[c] - expected[c]));
                                }
                            }
                        }
                        // A step of the type, for the ones that have steps.
                        const float tolerance =
                            8 == getBitDepth(type) ? (1.F / 255.F) :
                            (ImageType::RGB_U10 == type ? (1.F / 1023.F) : .0001F);
                        if (max > tolerance)
                        {
                            std::cout << "Readback " << type <<
                                (mirrorY ? ", top row first" : ", bottom row first") <<
                                ", alignment " << alignment <<
                                (endian != getEndian() ? ", bytes swapped" : "") <<
                                ": off by " << max << std::endl;
                            out = false;
                        }
                    }
                }
            }
        }
        // A read that does not wait gives what read() gives: taken at
        // once, taken once the GPU is done with it, and with a read before
        // it dropped. None begun gives nothing, and what it reads through
        // is counted while the buffer has it.
        {
            const auto now = buffer->read();
            const auto same = [&now](const std::shared_ptr<Image>& image)
            {
                return image &&
                    image->getInfo() == now->getInfo() &&
                    0 == std::memcmp(image->getData(), now->getData(), now->getByteCount());
            };
            const size_t byteCount = gpu::OffscreenBuffer::getTotalByteCount();
            bool later = !buffer->isReadReady() && !buffer->readEnd();
            buffer->readBegin();
            later &= gpu::OffscreenBuffer::getTotalByteCount() > byteCount;
            later &= same(buffer->readEnd());
            later &= !buffer->isReadReady() && !buffer->readEnd();
            buffer->readBegin();
            SDL_WaitForGPUIdle(system->getDevice());
            later &= buffer->isReadReady();
            later &= same(buffer->readEnd());
            buffer->readBegin();
            buffer->readBegin();
            later &= same(buffer->readEnd());
            if (!later)
            {
                std::cout << "Readback: a read that does not wait is not as read()" << std::endl;
            }
            out &= later;
        }

        // And what cannot be read back says so.
        const bool refused = !gpu::OffscreenBuffer::canRead(ImageType::YUV_420P_U8);
        out &= refused;
        std::cout << "Readback: " << count << " types and layouts, " << (out ? "as drawn" : "not as drawn") << std::endl;
        return out;
    }
}

namespace
{
    // The GLSL compiler, where there is one: that it compiles what is
    // right and says so of what is wrong. The renderer's own shaders are
    // compiled as they are made when FTK_GPU_VALIDATE is set.
    bool glsl()
    {
        if (!gpu::hasGLSLCompiler())
        {
            std::cout << "GLSL: no compiler in this build" << std::endl;
            return true;
        }
        const std::string good =
            "#version 450\n"
            "layout(location = 0) out vec4 outColor;\n"
            "void main() { outColor = vec4(1.0); }\n";
        const std::string bad =
            "#version 450\n"
            "layout(location = 0) out vec4 outColor;\n"
            "void main() { outColor = nothing; }\n";
        bool out = !gpu::compileGLSL(good, gpu::ShaderStage::Fragment).empty();
        bool threw = false;
        try
        {
            gpu::compileGLSL(bad, gpu::ShaderStage::Fragment);
        }
        catch (const std::exception&)
        {
            threw = true;
        }
        out &= threw;
        std::cout << "GLSL: compiler " << (out ? "works" : "does not work") <<
            (gpu::validateGLSL() ? ", and every shader made here is compiled with it" : "") <<
            std::endl;
        return out;
    }
}

int main(int argc, char** argv)
{
    int r = 1;
    try
    {
        if (argc > 3 && std::string(argv[1]) == "-compare")
        {
            return compare(Context::create(), argv[2], argv[3], argc > 4 ? argv[4] : "");
        }
        const std::filesystem::path dir = argc > 1 ? argv[1] : ".";
        auto context = Context::create();
        gl::init(context);
        gpu::init(context);
        auto logSystem = context->getLogSystem();
        auto fontSystem = context->getSystem<FontSystem>();
        const Scene scene = createScene(fontSystem);
        const int frames = 100;

        // OpenGL. The rows come back bottom first.
        ImageInfo info(size, ImageType::RGBA_U8);
        auto glImage = Image::create(info);
        double glMs = 0.0;
        {
            auto window = gl::Window::create(
                context,
                "ftk-gpu-test",
                Size2I(100, 100),
                static_cast<int>(gl::WindowOptions::MakeCurrent));
            auto buffer = gl::OffscreenBuffer::create(size, gl::TextureType::RGBA_U8);
            gl::OffscreenBufferBinding binding(buffer);
            auto render = gl::Render::create(logSystem, fontSystem);
            std::vector<uint8_t> tmp(glImage->getByteCount());
            for (int i = 0; i < frames + 1; ++i)
            {
                // The first frame compiles the shaders and fills the
                // glyph atlas; it is not what a frame costs.
                const auto t0 = std::chrono::steady_clock::now();
                render->begin(size);
                draw(render, scene);
                render->end();
                glFinish();
                if (i > 0)
                {
                    glMs += std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
                }
            }
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, size.w, size.h, GL_RGBA, GL_UNSIGNED_BYTE, tmp.data());
            const size_t row = static_cast<size_t>(size.w) * 4;
            for (int y = 0; y < size.h; ++y)
            {
                std::memcpy(
                    glImage->getData() + y * row,
                    tmp.data() + (size.h - 1 - y) * row,
                    row);
            }
        }

        // The GPU renderer.
        std::shared_ptr<Image> gpuImage;
        double gpuMs = 0.0;
        std::string driver;
        {
            auto system = context->getSystem<gpu::System>();
            driver = system->getDriver();
            auto buffer = gpu::OffscreenBuffer::create(system, size);
            auto render = gpu::Render::create(system, logSystem, fontSystem);
            render->setTarget(buffer);
            for (int i = 0; i < frames + 1; ++i)
            {
                const auto t0 = std::chrono::steady_clock::now();
                render->begin(size);
                draw(render, scene);
                render->end();
                // Until it is drawn, as glFinish() waits above.
                SDL_WaitForGPUIdle(system->getDevice());
                if (i > 0)
                {
                    gpuMs += std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
                }
            }
            gpuImage = buffer->read();
        }
        const bool presentOK =
            glsl() &&
            invalid(context->getSystem<gpu::System>()) &&
            large(context->getSystem<gpu::System>()) &&
            eviction(context->getSystem<gpu::System>()) &&
            pool(context->getSystem<gpu::System>()) &&
            readback(context->getSystem<gpu::System>()) &&
            uint32(context->getSystem<gpu::System>()) &&
            present(context->getSystem<gpu::System>()) &&
            swapchain(context->getSystem<gpu::System>());

        // How far apart they are.
        auto diffImage = Image::create(info);
        size_t differing = 0;
        size_t far = 0;
        int max = 0;
        double sum = 0.0;
        const size_t count = glImage->getByteCount();
        for (size_t i = 0; i < count; ++i)
        {
            const int d = std::abs(
                static_cast<int>(glImage->getData()[i]) -
                static_cast<int>(gpuImage->getData()[i]));
            max = std::max(max, d);
            sum += d;
            differing += d > 2;
            far += d > 32;
            diffImage->getData()[i] = 3 == (i % 4) ? 255 : static_cast<uint8_t>(std::min(255, d * 16));
        }
        // The writer takes the first row for the top one unless the image
        // says otherwise, and these were compared with it there.
        auto gpuTop = Image::create(info, gpuImage->getData());
        write(context, dir / "gl.png", glImage);
        write(context, dir / "gpu.png", gpuTop);
        write(context, dir / "diff.png", diffImage);

        std::cout << "GPU driver: " << driver << std::endl;
        std::cout << "Frame time: OpenGL " << glMs / frames << "ms, GPU " << gpuMs / frames << "ms" << std::endl;
        std::cout << "Difference: max " << max << ", mean " << sum / count <<
            ", channels off by more than 2: " << differing << " of " << count <<
            " (" << 100.0 * differing / count << "%), by more than 32: " << far << std::endl;
        // The edges of glyphs differ a little, and nothing else does: the
        // OpenGL renderer keeps texture coordinates in sixteen bits, which
        // is a sixteenth of a texel in an atlas this size. With the same
        // done here the two are the same to the bit.
        r = 0 == far && (100.0 * differing / count) < 3.0 && presentOK ? 0 : 1;
        std::cout << (0 == r ? "PASS" : "FAIL") << std::endl;
    }
    catch (const std::exception& e)
    {
        std::cout << "ERROR: " << e.what() << std::endl;
    }
    return r;
}
