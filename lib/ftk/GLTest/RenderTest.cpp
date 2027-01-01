// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/GLTest/RenderTest.h>

#include <ftk/GL/Init.h>
#include <ftk/GL/OffscreenBuffer.h>
#include <ftk/GL/Render.h>
#include <ftk/GL/Texture.h>
#include <ftk/GL/Window.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Context.h>
#include <ftk/Core/FontSystem.h>
#include <ftk/Core/Format.h>

#include <array>
#include <cmath>
#include <cstring>

using namespace ftk::gl;

namespace ftk
{
    namespace gl_test
    {
        RenderTest::RenderTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::gl_test::RenderTest")
        {}

        RenderTest::~RenderTest()
        {}

        std::shared_ptr<RenderTest> RenderTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<RenderTest>(new RenderTest(context));
        }
        
        namespace
        {
            std::shared_ptr<Window> createWindow(
                const std::shared_ptr<Context>& context)
            {
                return Window::create(
                    context,
                    "RenderTest",
                    Size2I(100, 100),
                    static_cast<int>(WindowOptions::MakeCurrent));
            }
        }
        
        void RenderTest::run()
        {
            auto logSystem = _context->getLogSystem();
            auto fontSystem = _context->getSystem<FontSystem>();
            {
                auto window = createWindow(_context);
                Size2I size(1920, 1080);
                auto buffer = OffscreenBuffer::create(size);
                OffscreenBufferBinding bufferBinding(buffer);

                auto render = Render::create(logSystem, fontSystem);
                render->begin(size);
                FTK_CHECK(render->getRenderSize() == size);

                size = Size2I(1280, 960);
                render->setRenderSize(size);
                FTK_CHECK(render->getRenderSize() == size);
                
                Box2I viewport(0, 0, 100, 100);
                render->setViewport(viewport);
                FTK_CHECK(render->getViewport() == viewport);
                
                render->setClipRectEnabled(true);
                FTK_CHECK(render->getClipRectEnabled());
                Box2I clipRect(0, 0, 50, 50);
                render->setClipRect(clipRect);
                FTK_CHECK(clipRect == render->getClipRect());
                render->setClipRectEnabled(false);
                
                M44F transform = perspective(60.F, 1.F, .1F, 10000.F);
                render->setTransform(transform);
                FTK_CHECK(transform == render->getTransform());

                render->end();
            }
            {
                auto window = createWindow(_context);
                Size2I size(1920, 1080);
                auto buffer = OffscreenBuffer::create(size);
                OffscreenBufferBinding bufferBinding(buffer);

                auto render = Render::create(logSystem, fontSystem);
                render->begin(size);
                
                Box2F box(0, 0, size.w, size.h);
                render->drawRect(box, Color4F(1.F, 0.F, 0.F, 1.F));

                const auto& min = box.min;
                const auto& max = box.max;
                render->drawLine(min, max, Color4F(0.F, 1.F, 0.F, 1.F));

                {
                    TriMesh2F mesh;
                    mesh.v.push_back(V2F(min.x, min.y));
                    mesh.v.push_back(V2F(max.x, min.y));
                    mesh.v.push_back(V2F(max.x, max.y));
                    mesh.v.push_back(V2F(min.x, max.y));
                    Triangle2 triangle;
                    triangle.v[0].v = 1;
                    triangle.v[1].v = 3;
                    triangle.v[2].v = 2;
                    mesh.triangles.push_back(triangle);
                    triangle.v[0].v = 3;
                    triangle.v[1].v = 1;
                    triangle.v[2].v = 4;
                    mesh.triangles.push_back(triangle);
                    render->drawMesh(mesh);
                }
                
                {
                    TriMesh2F mesh;
                    mesh.v.push_back(V2F(min.x, min.y));
                    mesh.v.push_back(V2F(max.x, min.y));
                    mesh.v.push_back(V2F(max.x, max.y));
                    mesh.v.push_back(V2F(min.x, max.y));
                    mesh.c.push_back(V4F(0.F, 0.F, 0.F, 1.F));
                    mesh.c.push_back(V4F(0.F, 0.F, 0.F, 1.F));
                    mesh.c.push_back(V4F(1.F, 1.F, 1.F, 1.F));
                    mesh.c.push_back(V4F(1.F, 1.F, 1.F, 1.F));
                    Triangle2 triangle;
                    triangle.v[0].v = 1;
                    triangle.v[1].v = 3;
                    triangle.v[2].v = 2;
                    triangle.v[0].c = 1;
                    triangle.v[1].c = 3;
                    triangle.v[2].c = 2;
                    mesh.triangles.push_back(triangle);
                    triangle.v[0].v = 3;
                    triangle.v[1].v = 1;
                    triangle.v[2].v = 4;
                    triangle.v[0].c = 3;
                    triangle.v[1].c = 1;
                    triangle.v[2].c = 4;
                    mesh.triangles.push_back(triangle);
                    render->drawColorMesh(mesh);
                }
                
                std::string text = "Hello world";
                auto fontSystem = _context->getSystem<FontSystem>();
                FontInfo fontInfo;
                auto fontMetrics = fontSystem->getMetrics(fontInfo);
                auto glyphs = fontSystem->getGlyphs(text, fontInfo);
                render->drawText(glyphs, fontMetrics, V2F(100.F, 100.F));
                
                std::vector<ImageOptions> imageOptionsList;
                for (auto i : getInputVideoLevelsEnums())
                {
                    ImageOptions imageOptions;
                    imageOptions.videoLevels = i;
                    imageOptionsList.push_back(imageOptions);
                }
                for (auto i : getAlphaBlendEnums())
                {
                    ImageOptions imageOptions;
                    imageOptions.alphaBlend = i;
                    imageOptionsList.push_back(imageOptions);
                }
                {
                    ImageOptions imageOptions;
                    imageOptions.cache = false;
                    imageOptionsList.push_back(imageOptions);
                }
                {
                    ImageOptions imageOptions;
                    imageOptions.imageFilters.minify = ImageFilter::Nearest;
                    imageOptions.imageFilters.magnify = ImageFilter::Nearest;
                    imageOptionsList.push_back(imageOptions);
                }
                for (const auto& imageSize : { Size2I(64, 64), Size2I(2048, 2048) })
                {
                    for (auto imageType : getImageTypeEnums())
                    {
                        auto image = Image::create(imageSize, imageType);
                        for (const auto& imageOptions : imageOptionsList)
                        {
                            try
                            {
                                render->drawImage(
                                    image,
                                    Box2F(200.F, 200.F, 256.F, 256.F),
                                    Color4F(1.F, 1.F, 1.F, 1.F),
                                    imageOptions);
                            }
                            catch (const std::exception&)
                            {}
                        }
                    }
                }

                render->end();
            }
            {
                // An image whose pixels are a texture draws where it is:
                // a two row texture, green under red, lands in the buffer
                // as it is, and flipped when the image says it is top down.
                auto window = createWindow(_context);
                const Size2I size(16, 16);
                auto buffer = OffscreenBuffer::create(size);
                OffscreenBufferBinding bufferBinding(buffer);
                auto render = Render::create(logSystem, fontSystem);

                const ImageInfo info(2, 2, ImageType::RGBA_U8);
                auto pixels = Image::create(info);
                const uint8_t rows[2][4] = { { 0, 255, 0, 255 }, { 255, 0, 0, 255 } };
                for (int y = 0; y < 2; ++y)
                {
                    for (int x = 0; x < 2; ++x)
                    {
                        memcpy(pixels->getData() + (y * 2 + x) * 4, rows[y], 4);
                    }
                }
                auto texture = Texture::create(info);
                texture->copy(pixels);

                size_t released = 0;
                const auto draw = [&](bool mirrorY)
                {
                    ImageInfo imageInfo = info;
                    imageInfo.layout.mirror.y = mirrorY;
                    auto image = Image::create(
                        imageInfo,
                        texture->getID(),
                        [&released](uintptr_t) { ++released; });
                    render->begin(size);
                    render->clearViewport(Color4F(0.F, 0.F, 0.F, 1.F));
                    ImageOptions imageOptions;
                    imageOptions.imageFilters.minify = ImageFilter::Nearest;
                    imageOptions.imageFilters.magnify = ImageFilter::Nearest;
                    render->drawImage(
                        image,
                        Box2F(0.F, 0.F, 16.F, 16.F),
                        Color4F(1.F, 1.F, 1.F, 1.F),
                        imageOptions);
                    render->end();
                    auto out = buffer->read(ImageInfo(size, ImageType::RGBA_U8));
                    const uint8_t* d = out->getData();
                    const auto at = [d](int x, int y)
                    {
                        const uint8_t* q = d + (y * 16 + x) * 4;
                        return std::array<uint8_t, 3>{ q[0], q[1], q[2] };
                    };
                    return std::make_pair(at(8, 2), at(8, 13));
                };
                const auto plain = draw(false);
                const auto flipped = draw(true);
                FTK_CHECK(plain.first != plain.second);
                FTK_CHECK(plain.first == flipped.second);
                FTK_CHECK(plain.second == flipped.first);
                const std::array<uint8_t, 3> green{ 0, 255, 0 };
                const std::array<uint8_t, 3> red{ 255, 0, 0 };
                FTK_CHECK(plain.first == green || plain.first == red);
                // The draws' texture cache entries hold the images; the
                // renderer going releases them, and the texture is still
                // the owner's.
                render.reset();
                FTK_CHECK(2 == released);
                FTK_CHECK(texture->copy(pixels));
            }
            {
                // Textures used again, from the pool or the cache, take the
                // filters they are drawn with: a black and a white texel
                // magnified, with a hard edge between them and then a ramp.
                auto window = createWindow(_context);
                const Size2I size(16, 16);
                auto buffer = OffscreenBuffer::create(size);
                OffscreenBufferBinding bufferBinding(buffer);
                auto render = Render::create(logSystem, fontSystem);

                auto image = Image::create(2, 1, ImageType::L_U8);
                image->getData()[0] = 0;
                image->getData()[1] = 255;
                const auto draw = [&](ImageFilter filter, bool cache)
                {
                    render->begin(size);
                    render->clearViewport(Color4F(0.F, 0.F, 0.F, 1.F));
                    ImageOptions imageOptions;
                    imageOptions.imageFilters.minify = filter;
                    imageOptions.imageFilters.magnify = filter;
                    imageOptions.cache = cache;
                    render->drawImage(
                        image,
                        Box2F(0.F, 0.F, 16.F, 16.F),
                        Color4F(1.F, 1.F, 1.F, 1.F),
                        imageOptions);
                    render->end();
                    auto out = buffer->read(ImageInfo(size, ImageType::RGBA_U8));
                    return out->getData()[(8 * 16 + 7) * 4];
                };
                for (bool cache : { false, true })
                {
                    FTK_CHECK(0 == draw(ImageFilter::Nearest, cache));
                    const uint8_t linear = draw(ImageFilter::Linear, cache);
                    FTK_CHECK(linear > 0 && linear < 255);
                    FTK_CHECK(0 == draw(ImageFilter::Nearest, cache));
                }

                // The cache copies an image in once: pixels changed in place
                // are drawn when the cache is cleared.
                const size_t count = Render::getTextureCacheCount();
                image->getData()[0] = 255;
                FTK_CHECK(0 == draw(ImageFilter::Nearest, true));
                FTK_CHECK(count == Render::getTextureCacheCount());
                render->clearTextureCache();
                FTK_CHECK(count - 1 == Render::getTextureCacheCount());
                FTK_CHECK(255 == draw(ImageFilter::Nearest, true));
                FTK_CHECK(255 == draw(ImageFilter::Nearest, false));
            }
            if (!gl::isGLES())
            {
                // The 32-bit integer types are drawn as zero to one, as the
                // 8 and 16-bit ones are: a quarter and three quarters, in
                // each channel count. They were black: the textures were
                // integer ones, which nothing samples.
                auto window = createWindow(_context);
                const Size2I size(16, 16);
                auto buffer = OffscreenBuffer::create(size);
                OffscreenBufferBinding bufferBinding(buffer);
                auto render = Render::create(logSystem, fontSystem);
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
                    render->begin(size);
                    render->clearViewport(Color4F(0.F, 0.F, 0.F, 1.F));
                    ImageOptions imageOptions;
                    imageOptions.imageFilters.minify = ImageFilter::Nearest;
                    imageOptions.imageFilters.magnify = ImageFilter::Nearest;
                    render->drawImage(
                        image,
                        Box2F(0.F, 0.F, 16.F, 16.F),
                        Color4F(1.F, 1.F, 1.F, 1.F),
                        imageOptions);
                    render->end();
                    auto out = buffer->read(ImageInfo(size, ImageType::RGBA_U8));
                    const uint8_t* d = out->getData();
                    const int left = d[(8 * 16 + 4) * 4];
                    const int right = d[(8 * 16 + 12) * 4];
                    _print(Format("{0}: {1} {2}").arg(type).arg(left).arg(right));
                    FTK_CHECK(std::abs(left - 64) <= 2);
                    FTK_CHECK(std::abs(right - 191) <= 2);
                }
            }
            {
                // The chroma of 4:2:2 and 4:2:0 pictures is drawn where it
                // sits (ImageInfo::chromaLocation). A chroma plane
                // stretched over the picture puts each sample between its
                // luma samples, which is right for JPEG and half a pixel
                // to the right for everything else.
                //
                // A gray picture with one chroma sample raised, and two
                // luma samples raised to find it by: the luma is drawn
                // where it is whatever the chroma does, and says which way
                // up the picture came back. The color is centered on the
                // chroma sample's place, measured from the first of the
                // luma samples it covers, as they are stored.
                auto window = createWindow(_context);
                auto render = Render::create(logSystem, fontSystem);
                struct Case
                {
                    ImageType type;
                    ChromaLocation location;
                    bool mirrorY;
                    float x;
                    float y;
                };
                const std::vector<Case> cases =
                {
                    { ImageType::YUV_422P_U8, ChromaLocation::Left, false, 0.F, 0.F },
                    { ImageType::YUV_422P_U8, ChromaLocation::TopLeft, false, 0.F, 0.F },
                    { ImageType::YUV_422P_U8, ChromaLocation::Center, false, .5F, 0.F },
                    { ImageType::YUV_420P_U8, ChromaLocation::Left, false, 0.F, .5F },
                    { ImageType::YUV_420P_U8, ChromaLocation::Center, false, .5F, .5F },
                    // The upper row of the two, which is the first as
                    // stored only when the rows are stored top down.
                    { ImageType::YUV_420P_U8, ChromaLocation::TopLeft, true, 0.F, 0.F },
                    { ImageType::YUV_420P_U8, ChromaLocation::TopLeft, false, 0.F, 1.F },
                    { ImageType::YUV_420SP_U8, ChromaLocation::Left, false, 0.F, .5F },
                    { ImageType::YUV_444P_U8, ChromaLocation::Left, false, 0.F, 0.F }
                };
                const Size2I imageSize(16, 8);
                const V2I markerA(4, 2);
                const V2I markerB(10, 5);
                const V2I chroma(3, 1);
                for (const auto& c : cases)
                {
                    ImageInfo info(imageSize, c.type);
                    info.chromaLocation = c.location;
                    info.layout.mirror.y = c.mirrorY;
                    auto image = Image::create(info);
                    memset(image->getData(), 128, image->getByteCount());
                    uint8_t* data = image->getData();
                    data[markerA.y * imageSize.w + markerA.x] = 228;
                    data[markerB.y * imageSize.w + markerB.x] = 228;
                    const Size2I subsampling = getChromaSubsampling(c.type);
                    const int chromaW = imageSize.w / subsampling.w;
                    const size_t lumaCount = imageSize.w * imageSize.h;
                    const bool sp = ImageType::YUV_420SP_U8 == c.type;
                    // The Cb plane, or the Cb of the interleaved plane.
                    data[lumaCount + (chroma.y * chromaW + chroma.x) * (sp ? 2 : 1)] = 228;

                    struct Draw
                    {
                        int scale;
                        ImageFilter filter;
                    };
                    for (const auto& d : std::vector<Draw>{
                        { 1, ImageFilter::Linear },
                        { 4, ImageFilter::Linear },
                        { 4, ImageFilter::Nearest } })
                    {
                        const Size2I size(imageSize.w * d.scale, imageSize.h * d.scale);
                        auto buffer = OffscreenBuffer::create(size);
                        OffscreenBufferBinding bufferBinding(buffer);
                        render->begin(size);
                        render->clearViewport(Color4F(0.F, 0.F, 0.F, 1.F));
                        ImageOptions imageOptions;
                        imageOptions.imageFilters.minify = d.filter;
                        imageOptions.imageFilters.magnify = d.filter;
                        imageOptions.cache = false;
                        render->drawImage(
                            image,
                            Box2F(0.F, 0.F, size.w, size.h),
                            Color4F(1.F, 1.F, 1.F, 1.F),
                            imageOptions);
                        render->end();
                        auto out = buffer->read(ImageInfo(size, ImageType::RGBA_U8));
                        const uint8_t* px = out->getData();
                        // Red is the luma alone, the Cr being flat, and
                        // blue less green is the Cb alone. The picture's
                        // left half holds the first marker and its right
                        // half the second.
                        const int background = px[0];
                        const int chromaBackground = px[2] - px[1];
                        double a[3] = { 0.0, 0.0, 0.0 };
                        double b[3] = { 0.0, 0.0, 0.0 };
                        double cb[3] = { 0.0, 0.0, 0.0 };
                        for (int y = 0; y < size.h; ++y)
                        {
                            for (int x = 0; x < size.w; ++x)
                            {
                                const uint8_t* q = px + (y * size.w + x) * 4;
                                const double luma = q[0] - background;
                                double* m = x < 7 * d.scale ? a : b;
                                m[0] += luma;
                                m[1] += luma * (x + .5);
                                m[2] += luma * (y + .5);
                                const double v = (q[2] - q[1]) - chromaBackground;
                                cb[0] += v;
                                cb[1] += v * (x + .5);
                                cb[2] += v * (y + .5);
                            }
                        }
                        FTK_CHECK(a[0] > 0.0 && b[0] > 0.0 && cb[0] > 0.0);
                        if (!(a[0] > 0.0 && b[0] > 0.0 && cb[0] > 0.0))
                        {
                            continue;
                        }
                        const double ax = a[1] / a[0];
                        const double ay = a[2] / a[0];
                        const double by = b[2] / b[0];
                        // Which way the rows came back.
                        const double down = by > ay ? 1.0 : -1.0;
                        const double x = markerA.x + (cb[1] / cb[0] - ax) / d.scale;
                        const double y = markerA.y + down * (cb[2] / cb[0] - ay) / d.scale;
                        const double dx = x - chroma.x * subsampling.w;
                        const double dy = y - chroma.y * subsampling.h;
                        _print(Format("Chroma {0} {1} top down {2}, x{3} {4}: {5} {6}, expected {7} {8}").
                            arg(c.type).
                            arg(c.location).
                            arg(c.mirrorY).
                            arg(d.scale).
                            arg(d.filter).
                            arg(dx, 2).
                            arg(dy, 2).
                            arg(c.x, 2).
                            arg(c.y, 2));
                        FTK_CHECK(std::abs(dx - c.x) < .06);
                        FTK_CHECK(std::abs(dy - c.y) < .06);
                        if (ImageFilter::Nearest == d.filter)
                        {
                            // With its pixels showing, a pixel is one
                            // color: the chroma is taken for the luma
                            // sample, not for the point in it.
                            bool flat = true;
                            for (int y = 0; y < size.h; ++y)
                            {
                                for (int x = 0; x < size.w; ++x)
                                {
                                    const uint8_t* q = px + (y * size.w + x) * 4;
                                    const uint8_t* r = px +
                                        ((y / d.scale) * d.scale * size.w + (x / d.scale) * d.scale) * 4;
                                    flat &= 0 == memcmp(q, r, 3);
                                }
                            }
                            FTK_CHECK(flat);
                        }
                    }
                }
            }
        }
    }
}
