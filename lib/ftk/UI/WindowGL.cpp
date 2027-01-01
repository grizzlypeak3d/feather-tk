// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/FrameLogPrivate.h>
#include <ftk/UI/Window.h>

#include <ftk/UI/App.h>

#include <ftk/UI/IconSystem.h>
#include <ftk/UI/Style.h>
#include <ftk/UI/Util.h>
#include <ftk/UI/VBlankPrivate.h>

#include <ftk/GL/GL.h>
#include <ftk/GL/OffscreenBuffer.h>
#include <ftk/GL/System.h>
#include <ftk/GL/Window.h>
#include <ftk/GL/Init.h>
#include <ftk/GL/Mesh.h>
#include <ftk/GL/Shader.h>

#if defined(FTK_GPU)
#include <ftk/GPU/OffscreenBuffer.h>
#include <ftk/GPU/Present.h>
#include <ftk/GPU/Render.h>
#include <ftk/GPU/System.h>
#endif // FTK_GPU

#include <ftk/Core/Context.h>
#include <ftk/Core/DiagSystem.h>

#if defined(FTK_SDL2)
#include <SDL2/SDL.h>
#elif defined(FTK_SDL3)
#include <SDL3/SDL.h>
#endif // FTK_SDL2

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include <functional>
#include <map>
#include <stdexcept>
#include <ftk/Core/Format.h>
#include <ftk/Core/LogSystem.h>
#include <ftk/Core/FontSystem.h>

namespace ftk
{
    namespace
    {
        // The windows the frame samplers read. The samplers are added once,
        // by the first window, so they read every window rather than that
        // one: a presentation window is where the work is, and the first
        // window may be closed before the others.
        std::vector<std::weak_ptr<Window> > diagWindows;
    }

    struct Window::Private
    {
        std::weak_ptr<Context> context;

        //! See _presented().
        struct RefreshClock
        {
            bool valid = false;
            std::chrono::steady_clock::time_point phase;
            double period = 1.0 / 60.0;
            std::chrono::steady_clock::time_point periodTime;
        };
        RefreshClock refreshClock;

        //! Present each refresh, drawn or not; see App.
        bool presentEveryRefresh = false;
        std::unique_ptr<VBlankWatcher> vblank;

        //! Each window choosing its own frame; see App::tick().
        std::optional<std::chrono::steady_clock::time_point> frameTime;
        bool presentHeld = false;
        //! The refresh a present this iteration is for, and the one the
        //! last present was for.
        std::optional<std::chrono::steady_clock::time_point> presentLabel;
        std::optional<std::chrono::steady_clock::time_point> presentedLabel;
        std::optional<std::chrono::steady_clock::time_point> presentedTime;
        std::optional<std::chrono::steady_clock::time_point> presentedFor;
        std::unique_ptr<VBlankWatcher> displayWatcher;
        bool refreshesWatched = false;

        //! For FTK_LOG_PRESENTS, which logs each window on its own.
        std::chrono::steady_clock::time_point glDrawStart;
        std::chrono::steady_clock::time_point glSwapStart;
        bool glDrew = false;
        std::chrono::steady_clock::time_point logLast;
        int logCount = 0;
        std::string logLine;

        std::shared_ptr<gl::Window> window;
        Box2I textInputArea;

        CursorShape cursor = CursorShape::Arrow;
        std::map<CursorShape, SDL_Cursor*> sdlCursors;

        std::shared_ptr<gl::OffscreenBuffer> buffer;
        std::shared_ptr<IRender> render;
        // What the buffer is drawn to the window with on OpenGL ES, which
        // is asked to copy one frame buffer to another less readily than
        // OpenGL is.
        std::shared_ptr<gl::Shader> shader;
        std::shared_ptr<gl::VBO> vbo;
        std::shared_ptr<gl::VAO> vao;
        Size2I vboSize;
        size_t vboTriangles = 0;

#if defined(FTK_GPU)
        // Drawn with SDL's GPU API instead: the window has no OpenGL
        // context, and what the renderer draws into is copied to the
        // window's swapchain.
        bool gpu = false;
        std::shared_ptr<gpu::System> gpuSystem;
        std::shared_ptr<gpu::OffscreenBuffer> gpuBuffer;
        bool gpuClaimed = false;
        std::shared_ptr<gpu::Present> gpuPresent;
        gpu::Composition gpuComposition = gpu::Composition::SDR;
        // Whether the swapchain follows the display, which it does unless
        // one was asked for by name.
        bool gpuCompositionAuto = true;
        //! What the swapchain was last chosen for: the display the window
        //! is on and whether its HDR is on. It is chosen again only when
        //! one of them changes: asking what the window supports queries
        //! the surface, which took AMD's Vulkan driver on Windows about
        //! 13 ms of a busy core each time (an RX 580 played 60 fps at 30
        //! ms a frame when it was asked every frame, 2026-11-28).
        SDL_DisplayID gpuCompositionDisplay = 0;
        bool gpuCompositionHDR = false;
        //! What was last said of the swapchain in the log, to say when
        //! it changes: a window dragged to another display.
        float gpuWhiteLevel = 0.F;
        float gpuHeadroom = 0.F;
#endif // FTK_GPU
    };

    void Window::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::string& title,
        const Size2I& size,
        int screen)
    {
        IWindow::_init(context, app, title);
        FTK_P();

        p.context = context;

        int windowOptions = static_cast<int>(gl::WindowOptions::DoubleBuffer);
#if defined(FTK_GPU)
        p.gpu = gpu::isEnabled();
        if (p.gpu)
        {
            p.gpuSystem = context->getSystem<gpu::System>();
            windowOptions = static_cast<int>(gl::WindowOptions::NoContext);
            if ("vulkan" == p.gpuSystem->getDriver())
            {
                windowOptions |= static_cast<int>(gl::WindowOptions::Vulkan);
            }
        }
#endif // FTK_GPU
        p.window = gl::Window::create(
            context,
            title,
            size,
            windowOptions,
            nullptr,
            screen);
#if defined(FTK_GPU)
        if (p.gpu)
        {
            SDL_GPUDevice* device = p.gpuSystem->getDevice();
            p.gpuClaimed = SDL_ClaimWindowForGPUDevice(device, p.window->getSDLWindow());
            if (!p.gpuClaimed)
            {
                throw std::runtime_error(Format("Cannot claim window: {0}").arg(SDL_GetError()));
            }
            p.gpuPresent = gpu::Present::create(p.gpuSystem);
            p.gpuCompositionAuto = !gpu::hasCompositionRequest();
            p.gpuCompositionDisplay = SDL_GetDisplayForWindow(p.window->getSDLWindow());
            p.gpuCompositionHDR = SDL_GetBooleanProperty(
                SDL_GetWindowProperties(p.window->getSDLWindow()),
                SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN,
                false);
            p.gpuComposition = gpu::setComposition(
                p.gpuSystem,
                p.window->getSDLWindow(),
                p.gpuCompositionAuto ?
                    gpu::getComposition(p.gpuSystem, p.window->getSDLWindow()) :
                    gpu::getCompositionRequest());
            const SDL_PropertiesID props = SDL_GetWindowProperties(p.window->getSDLWindow());
            p.gpuWhiteLevel = gpu::getSDRWhiteLevel(p.window->getSDLWindow(), p.gpuComposition);
            p.gpuHeadroom = SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.F);
            context->getSystem<LogSystem>()->print(
                "ftk::Window",
                Format(
                    "Drawing with the GPU renderer: {0}\n"
                    "    * Swapchain: {1}\n"
                    "    * SDR white level: {2}\n"
                    "    * HDR headroom: {3}").
                arg(p.gpuSystem->getDriver()).
                arg(gpu::getLabel(p.gpuComposition)).
                arg(p.gpuWhiteLevel).
                arg(p.gpuHeadroom));
            _setHDR(getHDR());
        }
#endif // FTK_GPU

        // Now that the platform window exists it can say what display
        // scale it really has; _addWindow ran before it existed and could
        // not.
        // The main window's is the application's; another window, a second
        // one on a TV, draws for its own display without changing it.
        const auto& windows = app->getWindows();
        if (!windows.empty() && windows.front().get() == this)
        {
            app->setDisplayScaleFromWindow(p.window->getDisplayScale());
        }
        setDisplayScale(app->getWindowDisplayScale(*this));

        // The initial sizes, asked for rather than waited for: a window
        // that is never shown -- an offscreen screenshot run -- gets no
        // SHOWN or EXPOSED event to deliver them, and without a buffer
        // size nothing ever draws.
        const Size2I initialSize = p.window->getSize();
        const Size2I initialBufferSize = p.window->getFrameBufferSize();
        if (initialSize.isValid() && initialBufferSize.isValid())
        {
            _setSize(initialSize, initialBufferSize);
        }

#if defined(FTK_GPU)
        if (p.gpu)
        {
            p.render = p.gpuSystem->getRenderFactory()->createRender(
                context->getLogSystem(),
                context->getSystem<FontSystem>());
        }
#endif // FTK_GPU
        if (!p.render)
        {
            p.render = context->getSystem<gl::System>()->getRenderFactory()->createRender(
                context->getLogSystem(),
                context->getSystem<FontSystem>());
        }

        diagWindows.push_back(std::dynamic_pointer_cast<Window>(shared_from_this()));
        // The largest value over the windows that are showing: the slowest
        // window is the one that holds playback back.
        const auto diagMax = [](const std::function<int64_t(const RenderDiag&)>& value)
        {
            int64_t out = 0;
            for (auto i = diagWindows.begin(); i != diagWindows.end();)
            {
                if (auto window = i->lock())
                {
                    if (window->isVisible(false) && window->_p->render)
                    {
                        out = std::max(out, value(window->_p->render->getDiag()));
                    }
                    ++i;
                }
                else
                {
                    i = diagWindows.erase(i);
                }
            }
            return out;
        };
        auto diagSystem = context->getSystem<DiagSystem>();
        diagSystem->addSampler(
            "Frame/Time: {0}ms",
            [diagMax] { return diagMax([](const RenderDiag& diag) { return diag.time; }); },
            // Sampled in microseconds so the graph keeps its detail, read in
            // milliseconds because that is the unit a frame is thought about
            // in.
            DiagFormat{ 1000.0, 1 });
        diagSystem->addSampler(
            "Frame/Peak: {0}ms",
            [diagMax] { return diagMax([](const RenderDiag& diag) { return diag.timePeak; }); },
            DiagFormat{ 1000.0, 1 });
        diagSystem->addSampler(
            "Draw/Triangles: {0}",
            [diagMax] { return diagMax([](const RenderDiag& diag) { return diag.triangles; }); });
        // Textures drawn from in a frame, not textures alive; those are
        // "GPU objects/Textures".
        diagSystem->addSampler(
            "Draw/Image textures: {0}",
            [diagMax] { return diagMax([](const RenderDiag& diag) { return diag.textures; }); });
        diagSystem->addSampler(
            "Draw/Glyphs: {0}",
            [diagMax] { return diagMax([](const RenderDiag& diag) { return diag.glyphs; }); });

        setVisible(false);
    }

    Window::Window() :
        _p(new Private)
    {}

    Window::~Window()
    {
        FTK_P();
        for (const auto& i : p.sdlCursors)
        {
#if defined(FTK_SDL2)
            SDL_FreeCursor(i.second);
#elif defined(FTK_SDL3)
            SDL_DestroyCursor(i.second);
#endif // FTK_SDL2
        }
        // There is no window when making one failed: the application
        // already holds this one by then, and lets go of it like any other.
        if (p.window)
        {
            p.window->makeCurrent();
        }
        p.render.reset();
        p.buffer.reset();
#if defined(FTK_GPU)
        p.gpuBuffer.reset();
        p.gpuPresent.reset();
        if (p.gpuClaimed && p.window)
        {
            SDL_ReleaseWindowFromGPUDevice(p.gpuSystem->getDevice(), p.window->getSDLWindow());
        }
#endif // FTK_GPU
    }

    std::shared_ptr<Window> Window::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::string& title,
        const Size2I& size,
        int screen)
    {
        auto out = std::shared_ptr<Window>(new Window);
        out->_init(context, app, title, size, screen);
        return out;
    }

    uint32_t Window::getID() const
    {
        // Zero, which SDL gives no window, until the platform window
        // exists: the window is in the application's list from
        // IWindow::_init, and creating the platform window can resize it
        // (fitToDisplay), which on Windows arrives at once in the live
        // resize handler, looking the window up by its ID.
        return _p->window ? _p->window->getID() : 0;
    }

    float Window::getSystemDisplayScale() const
    {
        FTK_P();
        return p.window ? p.window->getDisplayScale() : 0.F;
    }

    float Window::getPixelDensity() const
    {
        FTK_P();
        float out = 1.F;
        if (p.window)
        {
            const Size2I size = p.window->getSize();
            const Size2I buffer = p.window->getFrameBufferSize();
            if (size.w > 0 && buffer.w > 0)
            {
                out = buffer.w / static_cast<float>(size.w);
            }
        }
        return out;
    }

    int Window::getScreen() const
    {
        return _p->window->getScreen();
    }

    void Window::setTitle(const std::string& value)
    {
        IWindow::setTitle(value);
        _p->window->setTitle(value);
    }

    void Window::setSize(const Size2I& value)
    {
        IWindow::setSize(value);
        _p->window->setSize(value);
    }

    void Window::setMinSize(const Size2I& value)
    {
        IWindow::setMinSize(value);
        _p->window->setMinSize(value);
    }

    void Window::setFullScreen(bool value)
    {
        IWindow::setFullScreen(value);
        _p->window->setFullScreen(value);
#if defined(FTK_SDL2)
        // SDL2 does not say when the change is done; it is as done as it
        // will be told.
        _fullScreenFromEvent(value);
#endif // FTK_SDL2
    }

    V2I Window::getPos() const
    {
        return _p->window->getPos();
    }

    void Window::setPos(const V2I& value)
    {
        _p->window->setPos(value);
    }

    bool Window::isMaximized() const
    {
        return _p->window->isMaximized();
    }

    void Window::setMaximized(bool value)
    {
        _p->window->setMaximized(value);
    }

    Box2I Window::getNormalGeometry() const
    {
        return _p->window->getNormalGeometry();
    }

    void Window::_geometryFromEvent(bool maximized)
    {
        _p->window->geometryChanged(maximized);
    }

    void Window::_displayFromEvent(uint32_t displayID)
    {
        _p->window->displayChanged(displayID);
    }

    void Window::setFloatOnTop(bool value)
    {
        IWindow::setFloatOnTop(value);
        _p->window->setFloatOnTop(value);
    }

    void Window::raise()
    {
        _p->window->raise();
    }

    void Window::setCursor(CursorShape value)
    {
        FTK_P();
        if (value == p.cursor)
            return;
        p.cursor = value;
        // The SDL cursor is process wide, not per window: the shape set
        // last wins wherever the pointer is. Callers set it from the
        // widget the pointer is over, which keeps that honest.
        const auto i = p.sdlCursors.find(value);
        SDL_Cursor* cursor = nullptr;
        if (i != p.sdlCursors.end())
        {
            cursor = i->second;
        }
        else
        {
#if defined(FTK_SDL2)
            SDL_SystemCursor id = SDL_SYSTEM_CURSOR_ARROW;
#elif defined(FTK_SDL3)
            SDL_SystemCursor id = SDL_SYSTEM_CURSOR_DEFAULT;
#endif // FTK_SDL2
            switch (value)
            {
            case CursorShape::Crosshair:
                id = SDL_SYSTEM_CURSOR_CROSSHAIR;
                break;
#if defined(FTK_SDL2)
            case CursorShape::Hand:
                id = SDL_SYSTEM_CURSOR_HAND;
                break;
            case CursorShape::Move:
                id = SDL_SYSTEM_CURSOR_SIZEALL;
                break;
#elif defined(FTK_SDL3)
            case CursorShape::Hand:
                id = SDL_SYSTEM_CURSOR_POINTER;
                break;
            case CursorShape::Move:
                id = SDL_SYSTEM_CURSOR_MOVE;
                break;
#endif // FTK_SDL2
            default: break;
            }
            cursor = SDL_CreateSystemCursor(id);
            p.sdlCursors[value] = cursor;
        }
        if (cursor)
        {
            SDL_SetCursor(cursor);
        }
    }

    void Window::setTextInput(bool value, TextInputType type)
    {
        IWindow::setTextInput(value, type);
        _p->window->setTextInput(value, TextInputType::Number == type);
    }

    void Window::setTextInputArea(const Box2I& value)
    {
        _p->textInputArea = value;
        _p->window->setTextInputArea(value);
    }

    void Window::_screenKeyboardShown()
    {
        FTK_P();
        if (hasTextInput() && p.textInputArea.isValid())
        {
            p.window->setTextInputArea(p.textInputArea);
        }
    }

    void Window::setIcon(const std::shared_ptr<Image>& icon)
    {
        _p->window->setIcon(icon);
    }

    std::shared_ptr<Image> Window::screenshot(const Box2I& rect)
    {
        FTK_P();
        std::shared_ptr<Image> out;
#if defined(FTK_GPU)
        if (p.gpuBuffer)
        {
            // Read whole, and handed over the way OpenGL reads: the bottom
            // row first, and the rectangle counted from the bottom.
            const auto image = p.gpuBuffer->readU8();
            Box2I rect2 = rect;
            if (!rect.isValid())
            {
                rect2 = Box2I(V2I(), image->getSize());
            }
            if (rect2.isValid())
            {
                out = Image::create(rect2.w(), rect2.h(), ImageType::RGBA_U8);
                const int h = image->getHeight();
                const size_t srcRow = static_cast<size_t>(image->getWidth()) * 4;
                const size_t dstRow = static_cast<size_t>(rect2.w()) * 4;
                for (int y = 0; y < rect2.h(); ++y)
                {
                    const int srcY = h - 1 - (rect2.y() + y);
                    if (srcY >= 0 && srcY < h)
                    {
                        std::memcpy(
                            out->getData() + y * dstRow,
                            image->getData() + srcY * srcRow + static_cast<size_t>(rect2.x()) * 4,
                            dstRow);
                    }
                }
            }
            return out;
        }
#endif // FTK_GPU
        if (p.buffer)
        {
            Box2I rect2 = rect;
            if (!rect.isValid())
            {
                rect2 = Box2I(V2I(), p.buffer->getSize());
            }
            if (rect2.isValid())
            {
                out = Image::create(rect2.w(), rect2.h(), ImageType::RGBA_U8);
                p.window->makeCurrent();
                gl::OffscreenBufferBinding bufferBinding(p.buffer);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                if (!gl::isGLES())
                {
                    glPixelStorei(GL_PACK_SWAP_BYTES, 0);
                }
                glReadPixels(
                    rect2.x(),
                    rect2.y(),
                    rect2.w(),
                    rect2.h(),
                    GL_RGBA,
                    GL_UNSIGNED_BYTE,
                    out->getData());
            }
        }
        return out;
    }

    WindowHDR Window::getHDR() const
    {
        FTK_P();
        WindowHDR out;
#if defined(FTK_GPU)
        // The composition alone does not say: an SDR display can have the
        // float surface too, for more than eight bits (see gpu::getComposition).
        if (p.gpu && p.gpuComposition != gpu::Composition::SDR &&
            SDL_GetBooleanProperty(
                SDL_GetWindowProperties(p.window->getSDLWindow()),
                SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN,
                false))
        {
            const SDL_PropertiesID props = SDL_GetWindowProperties(p.window->getSDLWindow());
            out.enabled = true;
            out.headroom = SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.F);
#if !defined(__APPLE__)
            // In units of eighty nits, which is what one is in scRGB. On
            // macOS one is the white of the display, whatever that is set
            // to, and the system keeps its luminance to itself.
            out.whiteNits =
                gpu::getSDRWhiteLevel(p.window->getSDLWindow(), p.gpuComposition) * 80.F;
#endif // __APPLE__
        }
#endif // FTK_GPU
        return out;
    }

    std::vector<std::pair<std::string, std::string> > Window::getWindowInfo() const
    {
        FTK_P();
        std::vector<std::pair<std::string, std::string> > out;
#if defined(FTK_GPU)
        if (p.gpu)
        {
            return p.gpuSystem->getInfo();
        }
#endif // FTK_GPU
        const auto& glInfo = p.window->getGLInfo();
        out.push_back(std::make_pair("GL vendor", glInfo.vendor));
        out.push_back(std::make_pair("GL renderer", glInfo.renderer));
        out.push_back(std::make_pair("GL version", glInfo.version));
        return out;
    }
    
    Size2I Window::getSizeHint() const
    {
        Size2I out;
        for (const auto& child : getChildren())
        {
            const Size2I& childSizeHint = child->getSizeHint();
            out.w = std::max(out.w, childSizeHint.w);
            out.h = std::max(out.h, childSizeHint.h);
        }
        return out;
    }

    void Window::setGeometry(const Box2I& value)
    {
        IWindow::setGeometry(value);
        for (const auto& child : getChildren())
        {
            child->setGeometry(value);
        }
    }

    Box2I Window::_getSafeArea(const Box2I& value) const
    {
        FTK_P();
        Box2I out = value;
#if defined(FTK_SDL3)
        // What the system draws over the window is kept clear: on a tablet
        // the status bar along the top, and the home indicator along the
        // bottom. SDL says where that leaves the window's own area, in the
        // window's coordinates, which are the pixels scaled by the density.
        //
        // Not for an offscreen window, which is on no screen: it is laid
        // out at a size of its own, and the hidden window behind it has
        // the platform's default size, whose safe area cut a test's
        // 1920x1080 layout down to 1024x768 on Linux.
        SDL_Rect safe;
        SDL_Window* sdlWindow = p.window && !isOffscreen() ? p.window->getSDLWindow() : nullptr;
        if (sdlWindow && SDL_GetWindowSafeArea(sdlWindow, &safe))
        {
            int w = 0;
            int h = 0;
            int pw = 0;
            int ph = 0;
            SDL_GetWindowSize(sdlWindow, &w, &h);
            SDL_GetWindowSizeInPixels(sdlWindow, &pw, &ph);
            if (w > 0 && h > 0)
            {
                const float sx = pw / static_cast<float>(w);
                const float sy = ph / static_cast<float>(h);
                out = intersect(
                    value,
                    Box2I(
                        value.min.x + static_cast<int>(safe.x * sx),
                        value.min.y + static_cast<int>(safe.y * sy),
                        static_cast<int>(safe.w * sx),
                        static_cast<int>(safe.h * sy)));
            }
        }
#endif // FTK_SDL3
        return out;
    }

    void Window::setVisible(bool value)
    {
        IWindow::setVisible(value);
        FTK_P();
        // An offscreen window is visible to the widgets -- it ticks, lays out
        // and draws into the buffer a screenshot is read from -- while the
        // platform window it would be shown in stays hidden.
        if (isOffscreen())
        {
            return;
        }
        if (value)
        {
            p.window->show();
        }
        else
        {
            p.window->hide();
        }
    }
    
    void Window::drawEvent(const Box2I& drawRect, const DrawEvent& event)
    {
        IWindow::drawEvent(drawRect, event);
    }
    
    namespace
    {
        // For FTK_GPU_TIMING: the widgets that asked for a draw, by name,
        // counted over a second. The walk stops at a widget that asked, as
        // IWindow::_hasDrawUpdate() does: it is drawn whole.
        std::map<std::string, int> drawnBy;

        void addDrawnBy(const std::shared_ptr<IWidget>& widget)
        {
            if (widget->isClipped())
            {
                return;
            }
            if (widget->hasDrawUpdate())
            {
                std::string name = widget->getObjectName();
                if (name.empty())
                {
                    name = "(unnamed)";
                }
                ++drawnBy[name];
                return;
            }
            for (const auto& child : widget->getChildren())
            {
                addDrawnBy(child);
            }
        }

        gl::TextureType getTextureType(WindowBufferType value)
        {
            gl::TextureType out = gl::TextureType::None;
            switch (value)
            {
            case WindowBufferType::U8: out = gl::TextureType::RGBA_U8; break;
            case WindowBufferType::F16: out = gl::TextureType::RGBA_F16; break;
            case WindowBufferType::F32: out = gl::TextureType::RGBA_F32; break;
            default: break;
            }
            return out;
        }
    }

    void Window::_update(
        const std::shared_ptr<FontSystem>& fontSystem,
        const std::shared_ptr<IconSystem>& iconSystem,
        const std::shared_ptr<Style>& style)
    {
        IWindow::_update(fontSystem, iconSystem, style);
        FTK_P();
        if (p.presentHeld)
        {
            // Not this iteration: what changed is drawn when the window's
            // own refresh comes up.
            return;
        }
#if defined(FTK_GPU)
        if (p.gpu)
        {
            const bool draw = _hasDrawUpdate(shared_from_this());
            if (draw || (p.presentEveryRefresh && p.gpuBuffer && !isOffscreen()))
            {
                _updateGPU(fontSystem, iconSystem, style, draw);
            }
            return;
        }
#endif // FTK_GPU
        // Drawn when something changed; presented as well when the
        // application asks for every refresh, the buffer as it is.
        const bool draw = _hasDrawUpdate(shared_from_this());
        if (draw || (p.presentEveryRefresh && p.buffer && !isOffscreen()))
        {
            p.glDrawStart = std::chrono::steady_clock::now();
            p.glDrew = draw;
            p.window->makeCurrent();

            const Size2I& bufferSize = getBufferSize();
            const WindowBufferType bufferType = getBufferType();
            const gl::TextureType textureType = getTextureType(bufferType);
            if (draw && gl::doCreate(p.buffer, bufferSize, textureType))
            {
                p.buffer = gl::OffscreenBuffer::create(bufferSize, textureType);
            }
            if (draw && p.buffer)
            {
                gl::OffscreenBufferBinding bufferBinding(p.buffer);
                p.render->begin(bufferSize);
                const Box2I drawRect(V2I(), bufferSize);
                p.render->setClipRectEnabled(false);
                p.render->setClipRect(drawRect);
                DrawEvent drawEvent(
                    fontSystem,
                    iconSystem,
                    getDisplayScale(),
                    style,
                    p.render);
                _drawEventRecursive(
                    shared_from_this(),
                    drawRect,
                    drawEvent);
                p.render->setClipRectEnabled(false);
                p.render->end();
            }

            // The desktop blits the buffer to the window, which is the
            // fastest way there is; OpenGL ES has no blit between formats,
            // and dithering needs a shader on both.
            const bool gles = gl::isGLES();
            const bool shader = gles || getDither();
            if (p.buffer && !shader)
            {
                glBindFramebuffer(
                    GL_READ_FRAMEBUFFER,
                    p.buffer->getID());
                glBlitFramebuffer(
                    0,
                    0,
                    bufferSize.w,
                    bufferSize.h,
                    0,
                    0,
                    bufferSize.w,
                    bufferSize.h,
                    GL_COLOR_BUFFER_BIT,
                    GL_LINEAR);
            }
            if (p.buffer && shader && !p.shader)
            {
                try
                {
                    const std::string vertexSource =
                        "\n"
                        "in vec3 vPos;\n"
                        "in vec2 vTexture;\n"
                        "out vec2 fTexture;\n"
                        "\n"
                        "struct Transform\n"
                        "{\n"
                        "    mat4 mvp;\n"
                        "};\n"
                        "\n"
                        "uniform Transform transform;\n"
                        "\n"
                        "void main()\n"
                        "{\n"
                        "    gl_Position = transform.mvp * vec4(vPos, 1.0);\n"
                        "    fTexture = vTexture;\n"
                        "}\n";
                    const std::string fragmentSource =
                        "out vec4 outColor;\n"
                        "\n"
                        "in vec2 fTexture;\n"
                        "\n"
                        "uniform sampler2D textureSampler;\n"
                        "uniform int dither;\n"
                        "\n"
                        "// The 8x8 Bayer matrix, as a threshold in [0, 1).\n"
                        "float bayer8(vec2 p)\n"
                        "{\n"
                        "    int x = int(p.x) & 7;\n"
                        "    int y = int(p.y) & 7;\n"
                        "    int a = x ^ y;\n"
                        "    int v = ((a & 1) << 5) | ((y & 1) << 4) | ((a & 2) << 2) |\n"
                        "        ((y & 2) << 1) | ((a & 4) >> 1) | ((y & 4) >> 2);\n"
                        "    return (float(v) + 0.5) / 64.0;\n"
                        "}\n"
                        "\n"
                        "void main()\n"
                        "{\n"
                        "    outColor = texture(textureSampler, fTexture);\n"
                        "    if (dither != 0)\n"
                        "    {\n"
                        "        // Less than one eight bit step, either way, in\n"
                        "        // a fixed pattern: the rounding to eight bits\n"
                        "        // then lands on each side in proportion.\n"
                        "        outColor.rgb += vec3((bayer8(gl_FragCoord.xy) - 0.5) / 255.0);\n"
                        "    }\n"
                        "}\n";
                    p.shader = gl::Shader::create(vertexSource, fragmentSource);
                }
                catch (const std::exception& e)
                {
                    if (auto context = p.context.lock())
                    {
                        context->getSystem<LogSystem>()->print(
                            "ftk::Window",
                            Format("Cannot compile shader: {0}").arg(e.what()),
                            LogType::Error);
                    }
                }
            }
            if (p.buffer && shader && p.shader)
            {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glDisable(GL_BLEND);
                glDisable(GL_SCISSOR_TEST);
                // A present pass has no back faces worth keeping: the
                // winding that survives culling on the desktop is the one
                // ANGLE culls.
                glDisable(GL_CULL_FACE);

                p.shader->bind();
                p.shader->setUniform(
                    "transform.mvp",
                    ortho(
                        0.F,
                        static_cast<float>(bufferSize.w),
                        0.F,
                        static_cast<float>(bufferSize.h),
                        -1.F,
                        1.F));
                p.shader->setUniform("textureSampler", 0);
                p.shader->setUniform("dither", getDither() ? 1 : 0);

                glActiveTexture(static_cast<GLenum>(GL_TEXTURE0));
                glBindTexture(GL_TEXTURE_2D, p.buffer->getColorID());

                if (!p.vbo || !p.vao || p.vboSize != bufferSize)
                {
                    const auto mesh = ftk::mesh(Box2I(
                        0,
                        0,
                        bufferSize.w,
                        bufferSize.h));
                    const auto vboData = gl::convert(
                        mesh,
                        gl::VBOType::Pos2_F32_UV_U16,
                        RangeSizeT(0, mesh.triangles.size() - 1));
                    p.vbo = gl::VBO::create(mesh.triangles.size() * 3, gl::VBOType::Pos2_F32_UV_U16);
                    p.vbo->copy(vboData);
                    p.vao = gl::VAO::create(gl::VBOType::Pos2_F32_UV_U16, p.vbo->getID());
                    p.vboSize = bufferSize;
                    p.vboTriangles = mesh.triangles.size();
                }
                p.vao->bind();
                p.vao->draw(GL_TRIANGLES, 0, p.vboTriangles * 3);
            }

            // Presenting to the windowing system, which an offscreen window
            // has nothing to present to. The swap interval is 1, so this waits
            // for the display: skipping it is what lets a headless run go
            // faster than the monitor's refresh rate.
            if (!isOffscreen())
            {
                p.glSwapStart = std::chrono::steady_clock::now();
                p.window->swap();
                _presented();
            }
        }
    }

#if defined(FTK_GPU)
    void Window::_updateGPU(
        const std::shared_ptr<FontSystem>& fontSystem,
        const std::shared_ptr<IconSystem>& iconSystem,
        const std::shared_ptr<Style>& style,
        bool draw)
    {
        FTK_P();
        static const bool timingDraws = gpu::getEnvFlag("FTK_GPU_TIMING");
        if (timingDraws && draw)
        {
            addDrawnBy(shared_from_this());
        }
        // The swapchain follows the display: a window moved to an HDR
        // display, or a display whose HDR is turned on, is given an HDR
        // swapchain, and back again.
        if (p.gpuCompositionAuto && !isOffscreen())
        {
            SDL_Window* sdlWindow = p.window->getSDLWindow();
            const SDL_DisplayID display = SDL_GetDisplayForWindow(sdlWindow);
            const bool hdr = SDL_GetBooleanProperty(
                SDL_GetWindowProperties(sdlWindow),
                SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN,
                false);
            gpu::Composition composition = p.gpuComposition;
            if (display != p.gpuCompositionDisplay || hdr != p.gpuCompositionHDR)
            {
                p.gpuCompositionDisplay = display;
                p.gpuCompositionHDR = hdr;
                composition = gpu::getComposition(p.gpuSystem, sdlWindow);
            }
            bool changed = false;
            if (composition != p.gpuComposition)
            {
                p.gpuComposition = gpu::setComposition(
                    p.gpuSystem,
                    p.window->getSDLWindow(),
                    composition);
                changed = true;
            }
            // Said as well when what white is or how far above it the
            // display goes changes, which the swapchain's kind does not
            // show: two HDR displays with different headroom, say.
            const SDL_PropertiesID props = SDL_GetWindowProperties(p.window->getSDLWindow());
            const float whiteLevel = gpu::getSDRWhiteLevel(p.window->getSDLWindow(), p.gpuComposition);
            const float headroom = SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.F);
            if (std::abs(whiteLevel - p.gpuWhiteLevel) > .01F ||
                std::abs(headroom - p.gpuHeadroom) > .01F)
            {
                p.gpuWhiteLevel = whiteLevel;
                p.gpuHeadroom = headroom;
                changed = true;
            }
            if (changed)
            {
                if (auto context = p.context.lock())
                {
                    context->getSystem<LogSystem>()->print(
                        "ftk::Window",
                        Format("Swapchain: {0}, HDR: {1}, SDR white level: {2}, HDR headroom: {3}").
                            arg(gpu::getLabel(p.gpuComposition)).
                            arg(getHDR().enabled ? "yes" : "no").
                            arg(p.gpuWhiteLevel).
                            arg(p.gpuHeadroom));
                }
            }
        }
        // Here rather than with the swapchain's change above: a swapchain
        // that was asked for by name stays as it is while the display's
        // HDR is turned on and off under it.
        if (!isOffscreen())
        {
            _setHDR(getHDR());
        }

        const Size2I& bufferSize = getBufferSize();
        gpu::BufferType bufferType = gpu::BufferType::RGBA_U8;
        switch (getBufferType())
        {
        case WindowBufferType::F16: bufferType = gpu::BufferType::RGBA_F16; break;
        case WindowBufferType::F32: bufferType = gpu::BufferType::RGBA_F32; break;
        default: break;
        }
        if (bufferSize.isValid() &&
            (!p.gpuBuffer ||
                p.gpuBuffer->getSize() != bufferSize ||
                p.gpuBuffer->getType() != bufferType))
        {
            p.gpuBuffer = gpu::OffscreenBuffer::create(p.gpuSystem, bufferSize, bufferType);
        }
        if (!p.gpuBuffer)
            return;

        // FTK_GPU_TIMING prints, each second, the time between the frames
        // the window presented, and the longest wait in Render::end() (the
        // frame before last finishing), in acquiring the swapchain and in
        // submitting, which presents (where a driver can wait too): for
        // telling uneven presentation from waiting, where playback judders
        // on one machine and not another.
        static const bool timing = gpu::getEnvFlag("FTK_GPU_TIMING");
        auto endStart = std::chrono::steady_clock::now();
        auto endDone = endStart;
        // Nothing new: the buffer as it was drawn last is presented again.
        if (draw)
        {
            // The window's renderer may be one built on the GPU renderer;
            // the target is said to the one that draws.
            auto gpuRender = gpu::getRender(p.render);
            if (!gpuRender)
                return;
            gpuRender->setTarget(p.gpuBuffer);
            const auto& render = p.render;
            const auto drawStart = std::chrono::steady_clock::now();
            render->begin(bufferSize);
            const Box2I drawRect(V2I(), bufferSize);
            render->setClipRectEnabled(false);
            render->setClipRect(drawRect);
            DrawEvent drawEvent(
                fontSystem,
                iconSystem,
                getDisplayScale(),
                style,
                p.render);
            _drawEventRecursive(
                shared_from_this(),
                drawRect,
                drawEvent);
            render->setClipRectEnabled(false);
            if (gpu::getEnvFlag("FTK_GPU_HDR_TEST"))
            {
                // Something to look at on an HDR display: patches at one, two,
                // four and eight times the user interface's white. Display
                // encoded, as everything drawn here is.
                const float h = 40.F * getDisplayScale();
                float x = 0.F;
                for (const float linear : { 1.F, 2.F, 4.F, 8.F })
                {
                    const float v = 1.055F * std::pow(linear, 1.F / 2.4F) - .055F;
                    render->drawRect(Box2F(x, 0.F, h * 2.F, h), Color4F(v, v, v));
                    x += h * 2.F;
                }
            }
            endStart = std::chrono::steady_clock::now();
            render->end();
            endDone = std::chrono::steady_clock::now();
            FrameLog& frameLog = getFrameLog();
            if (frameLog.enabled)
            {
                frameLog.draw += getFrameLogMs(drawStart, endStart);
                frameLog.end += getFrameLogMs(endStart, endDone);
            }
        }
        auto acquireDone = endDone;
        auto submitDone = endDone;

        // To the window, which an offscreen one does not have. The
        // swapchain's texture is the window's for this frame only, and
        // submitting the command buffer is what presents it.
        if (!isOffscreen())
        {
            SDL_GPUDevice* device = p.gpuSystem->getDevice();
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
            SDL_GPUTexture* swapchain = nullptr;
            Uint32 w = 0;
            Uint32 h = 0;
            const bool acquired = cmd &&
                SDL_WaitAndAcquireGPUSwapchainTexture(cmd, p.window->getSDLWindow(), &swapchain, &w, &h);
            acquireDone = std::chrono::steady_clock::now();
            _presented();
            if (acquired && swapchain)
            {
                // The white level moves with the display the window is on
                // and with its brightness, so it is asked for each frame.
                SDL_Window* sdlWindow = p.window->getSDLWindow();
                p.gpuPresent->draw(
                    cmd,
                    p.gpuBuffer->getTexture(),
                    swapchain,
                    static_cast<int>(SDL_GetGPUSwapchainTextureFormat(device, sdlWindow)),
                    p.gpuComposition,
                    gpu::getSDRWhiteLevel(sdlWindow, p.gpuComposition),
                    getDither());
            }
            if (cmd)
            {
                SDL_SubmitGPUCommandBuffer(cmd);
            }
            submitDone = std::chrono::steady_clock::now();
            FrameLog& frameLog = getFrameLog();
            if (frameLog.enabled)
            {
                frameLog.acquire += getFrameLogMs(endDone, acquireDone);
                frameLog.submit += getFrameLogMs(acquireDone, submitDone);
            }
        }

        if (timing)
        {
            struct Timing
            {
                std::chrono::steady_clock::time_point last;
                std::chrono::steady_clock::time_point second;
                std::vector<int> intervals;
                double endMax = 0.0;
                double acquireMax = 0.0;
                double submitMax = 0.0;
            };
            static Timing t;
            const auto now = std::chrono::steady_clock::now();
            if (t.last.time_since_epoch().count() > 0)
            {
                t.intervals.push_back(static_cast<int>(std::lround(
                    std::chrono::duration<double, std::milli>(now - t.last).count())));
            }
            else
            {
                t.second = now;
            }
            t.last = now;
            t.endMax = std::max(t.endMax,
                std::chrono::duration<double, std::milli>(endDone - endStart).count());
            t.acquireMax = std::max(t.acquireMax,
                std::chrono::duration<double, std::milli>(acquireDone - endDone).count());
            t.submitMax = std::max(t.submitMax,
                std::chrono::duration<double, std::milli>(submitDone - acquireDone).count());
            if (now - t.second >= std::chrono::seconds(1))
            {
                std::string list;
                for (int i : t.intervals)
                {
                    list += " " + std::to_string(i);
                }
                // Which widgets asked for the draws: a present that only
                // a label wanted, between two frames of a movie, can take
                // the display's refresh from the next frame.
                std::string by;
                for (const auto& i : drawnBy)
                {
                    by += (by.empty() ? "" : ", ") + i.first + " " + std::to_string(i.second);
                }
                drawnBy.clear();
                std::fprintf(stderr,
                    "ftk gpu timing: %d frames, ms between:%s; longest end() %.1f ms, acquire %.1f ms, submit %.1f ms; drawn by: %s\n",
                    static_cast<int>(t.intervals.size()), list.c_str(), t.endMax, t.acquireMax, t.submitMax, by.c_str());
                t.intervals.clear();
                t.endMax = 0.0;
                t.acquireMax = 0.0;
                t.submitMax = 0.0;
                t.second = now;
            }
        }
    }
#endif // FTK_GPU

    void Window::_makeCurrent()
    {
        // There is no window when making one failed, and a window that is
        // let go of then still gets here: an application's makes its
        // context current to take down what it drew with.
        if (_p->window)
        {
            _p->window->makeCurrent();
        }
    }

    void Window::_clearCurrent()
    {
        if (_p->window)
        {
            _p->window->clearCurrent();
        }
    }

    void Window::_setPresentEveryRefresh(bool value)
    {
        _p->presentEveryRefresh = value;
#if defined(__linux__)
        // Linux has no watcher for the vertical blanks, so the refreshes
        // are estimated from when the presents return, and NVIDIA's on X11
        // return before the refresh, as much as two milliseconds either
        // side of it: the estimate followed the application's own
        // schedule. Waiting for the swap to finish puts the returns on the
        // refreshes. Rocky 9 on the A4000, OpenGL, paced: 6, 6 and 22
        // hitches a minute at 60, 30 and 24 fps, none with this.
        if (_p->window)
        {
            _p->window->setSwapFinish(value);
        }
#endif // __linux__
    }

    void Window::_setSwapWait(bool value)
    {
        if (_p->window)
        {
            _p->window->setSwapWait(value);
        }
    }

    void Window::_presented()
    {
        FTK_P();
        if (p.presentLabel)
        {
            // The refresh this present is for. One that comes too late for
            // it is shown at the refresh after, whose place it takes.
            p.presentedLabel = *p.presentLabel;
            p.presentedTime = std::chrono::steady_clock::now();
            p.presentedFor = *p.presentLabel;
            if (*p.presentedTime > *p.presentLabel)
            {
                p.presentedLabel = *p.presentLabel +
                    std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                        std::chrono::duration<double>(p.refreshClock.period));
            }
        }
        const auto now = std::chrono::steady_clock::now();
        static const bool logPresents = std::getenv("FTK_LOG_PRESENTS") != nullptr;
        if (logPresents)
        {
            if (0 == p.logCount && p.logLine.empty())
            {
                p.logLast = now;
            }
            const double interval =
                std::chrono::duration<double, std::milli>(now - p.logLast).count();
            p.logLine += std::to_string(static_cast<int>(interval * 10.0 + .5)) + " ";
#if defined(FTK_GPU)
            const bool gpu = p.gpu;
#else // FTK_GPU
            const bool gpu = false;
#endif // FTK_GPU
            if (!gpu && interval > 20.0)
            {
                // A late one: how long its drawing and its swap took.
                fprintf(stderr, "%s: late present %.1f ms: %s %.1f ms, swap %.1f ms\n",
                    getTitle().c_str(),
                    interval,
                    p.glDrew ? "draw" : "re-present",
                    std::chrono::duration<double, std::milli>(p.glSwapStart - p.glDrawStart).count(),
                    std::chrono::duration<double, std::milli>(now - p.glSwapStart).count());
            }
            p.logLast = now;
            if (++p.logCount % 60 == 0)
            {
                fprintf(stderr, "%s: presents (0.1 ms): %s\n",
                    getTitle().c_str(), p.logLine.c_str());
                p.logLine.clear();
            }
        }
        // Whether the estimate follows the primary monitor (see
        // getVBlankPrimary()): an OpenGL window only.
#if defined(FTK_GPU)
        const bool vblankPrimary = !p.gpu && getVBlankPrimary();
#else // FTK_GPU
        const bool vblankPrimary = getVBlankPrimary();
#endif // FTK_GPU
        _updatePeriod(vblankPrimary);
        if (p.refreshesWatched)
        {
            // The estimate is kept from the display's blanks (see
            // _foldWatchedRefreshes()); a present that did not wait marks
            // none.
            return;
        }
        // What the estimate is made from: the monitor's vertical blanks
        // where the system gives them (a watcher is started the first time
        // the window is paced; see VBlankWatcher), and otherwise when the
        // presents returned. On Windows a present can return at once, the
        // driver queueing it, and the earliest returns were nowhere near
        // the refreshes: the Dell's A4000 played worse paced at 60 fps.
#if !defined(__APPLE__)
        if (p.presentEveryRefresh && !p.vblank && !isOffscreen())
        {
            p.vblank = std::make_unique<VBlankWatcher>(
                p.window->getSDLWindow(),
                vblankPrimary);
        }
#endif // __APPLE__
        std::vector<std::chrono::steady_clock::time_point> marks;
        if (p.vblank && p.vblank->isActive())
        {
            marks = p.vblank->take();
        }
        else
        {
            marks.push_back(now);
        }
        _foldRefreshes(marks);
    }

    void Window::_updatePeriod(bool vblankPrimary)
    {
        FTK_P();
        auto& c = p.refreshClock;
        const auto now = std::chrono::steady_clock::now();
        // The period from the display the window is on, asked again now and
        // then: the window can be moved to another.
        if (!c.valid || now - c.periodTime > std::chrono::seconds(1))
        {
            c.periodTime = now;
#if defined(FTK_SDL3)
            if (SDL_Window* sdlWindow = p.window->getSDLWindow())
            {
                if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(vblankPrimary ?
                    SDL_GetPrimaryDisplay() :
                    SDL_GetDisplayForWindow(sdlWindow)))
                {
                    if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
                    {
                        c.period =
                            static_cast<double>(mode->refresh_rate_denominator) /
                            mode->refresh_rate_numerator;
                    }
                    else if (mode->refresh_rate > 0.F)
                    {
                        c.period = 1.0 / mode->refresh_rate;
                    }
                }
            }
#endif // FTK_SDL3
        }
    }

    void Window::_foldRefreshes(const std::vector<std::chrono::steady_clock::time_point>& marks)
    {
        FTK_P();
        auto& c = p.refreshClock;
        for (const auto& mark : marks)
        {
            if (!c.valid)
            {
                c.phase = mark;
                c.valid = true;
                continue;
            }
            // How far this mark is from the nearest refresh of the
            // estimate. A mark comes after its refresh, never before, so an
            // earlier one than the estimate moves it there at once, and a
            // later one only a little, which follows a display whose rate
            // is not quite the one it gives without being pulled by a mark
            // that was held up. Measured against an average of the marks on
            // the M1 Max: with the GPU renderer, no hitches in two minutes
            // against a few a minute; the average is pulled late by the
            // late ones.
            const double t = std::chrono::duration<double>(mark - c.phase).count();
            const double k = std::round(t / c.period);
            const double r = t - k * c.period;
            const double move = r < 0.0 ? r : r * 0.02;
            c.phase += std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(k * c.period + move));
        }
    }

    const std::optional<std::chrono::steady_clock::time_point>& Window::getFrameTime() const
    {
        return _p->frameTime;
    }

    void Window::_setFrameTime(const std::optional<std::chrono::steady_clock::time_point>& value)
    {
        _p->frameTime = value;
    }

    void Window::_setPresentHeld(bool value)
    {
        _p->presentHeld = value;
    }

    void Window::_setPresentLabel(const std::optional<std::chrono::steady_clock::time_point>& value)
    {
        _p->presentLabel = value;
    }

    const std::optional<std::chrono::steady_clock::time_point>& Window::_presentedLabel() const
    {
        return _p->presentedLabel;
    }

    const std::optional<std::chrono::steady_clock::time_point>& Window::_presentedTime() const
    {
        return _p->presentedTime;
    }

    const std::optional<std::chrono::steady_clock::time_point>& Window::_presentedFor() const
    {
        return _p->presentedFor;
    }

    double Window::_displayPeriod()
    {
        _updatePeriod(false);
        return _p->refreshClock.period;
    }

    bool Window::_watchRefreshes()
    {
        FTK_P();
        if (isOffscreen())
        {
            return false;
        }
        if (!p.displayWatcher)
        {
            p.displayWatcher = std::make_unique<VBlankWatcher>(
                p.window->getSDLWindow(),
                false);
        }
        return p.displayWatcher->isActive();
    }

    bool Window::_presentsWithoutWaiting() const
    {
#if defined(FTK_GPU)
        if (_p->gpu)
        {
            return true;
        }
#endif // FTK_GPU
#if defined(_WIN32)
        return true;
#else // _WIN32
        return false;
#endif // _WIN32
    }

    void Window::_setRefreshesWatched(bool value)
    {
        _p->refreshesWatched = value;
    }

    void Window::_foldWatchedRefreshes()
    {
        FTK_P();
        _updatePeriod(false);
        if (p.displayWatcher && p.displayWatcher->isActive())
        {
            _foldRefreshes(p.displayWatcher->take());
        }
    }

    std::optional<std::chrono::steady_clock::time_point> Window::_nearestRefresh(
        const std::chrono::steady_clock::time_point& time,
        double periods) const
    {
        FTK_P();
        const auto& c = p.refreshClock;
        if (!c.valid)
        {
            return std::nullopt;
        }
        const double t = std::chrono::duration<double>(time - c.phase).count() +
            periods * c.period;
        const double k = std::round(t / c.period);
        return c.phase + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(k * c.period));
    }
}
