// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/FrameLogPrivate.h>
#include <ftk/UI/App.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif // __APPLE__

#include <ftk/UI/Capture.h>
#include <ftk/UI/ClipboardSystem.h>
#include <ftk/UI/IconSystem.h>
#include <ftk/UI/Init.h>
#include <ftk/UI/Settings.h>
#include <ftk/UI/ScrollWidget.h>
#include <ftk/UI/TouchGesture.h>
#include <ftk/UI/Util.h>
#include <ftk/UI/VBlankPrivate.h>
#include <ftk/UI/WidgetDump.h>
#include <ftk/UI/Window.h>
#if defined(__APPLE__) && TARGET_OS_IPHONE
#include "UIKitPrivate.h"
#endif // TARGET_OS_IPHONE

#include <ftk/GL/Init.h>
#include <ftk/GL/Mesh.h>
#include <ftk/GL/OffscreenBuffer.h>
#include <ftk/GL/System.h>
#include <ftk/GL/Shader.h>
#include <ftk/GL/Texture.h>
#if defined(FTK_GPU)
#include <ftk/GPU/System.h>
#endif // FTK_GPU

#include <ftk/Core/Context.h>
#include <ftk/Core/Error.h>
#include <ftk/Core/FileLogSystem.h>
#include <ftk/Core/ImageIO.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/LogSystem.h>
#include <ftk/Core/OS.h>
#include <ftk/Core/String.h>
#include <ftk/Core/Time.h>
#include <ftk/Core/Timer.h>
#include <ftk/Core/Path.h>

#if defined(FTK_SDL2)
#include <SDL2/SDL.h>
#elif defined(FTK_SDL3)
#include <SDL3/SDL.h>
#endif // FTK_SDL2

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>
#include <fstream>
#include <iostream>
#include <sstream>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>

#endif // __EMSCRIPTEN__

namespace ftk
{
    namespace
    {
#if defined(__EMSCRIPTEN__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
        //! An exception out of an iteration, where the system owns the loop
        //! and there is no main() to report it. Into the log as well as to
        //! the console, which nobody sees on a tablet: the iteration it left
        //! is abandoned part drawn, and one that fails every frame reads
        //! from outside as an application that has frozen. Logged once
        //! until the message changes, not once a frame.
        void reportException(App* app, const std::string& message)
        {
            printf("Unhandled exception: %s\n", message.c_str());
            static std::string last;
            if (message != last)
            {
                last = message;
                if (const auto& context = app->getContext())
                {
                    context->log(
                        "ftk::App",
                        Format("Unhandled exception: {0}").arg(message),
                        LogType::Error);
                }
            }
        }
#endif // __EMSCRIPTEN__ || TARGET_OS_IPHONE

        const std::chrono::milliseconds timeout(5);
        // An iteration that handled no event and drew nothing: the next
        // sleep is this long rather than the timeout above, so that an
        // application with nothing to do takes a fifth of the processor it
        // took polling two hundred times a second, which on a tablet was
        // a third of a core. Input ends it: the next iteration sees the
        // event, and the one after is back to the timeout.
        const std::chrono::milliseconds idleTimeout(20);

        //! Set before any application exists; see App::setOffscreenDefault().
        bool offscreenDefault = false;
    }

    FTK_ENUM_IMPL(
        ColorStyle,
        "Dark",
        "Light");

    FTK_ENUM_IMPL(
        Renderer,
        "OpenGL",
        "GPU");

    Renderer getDefaultRenderer()
    {
#if defined(FTK_GPU) && \
    ((defined(__APPLE__) && !TARGET_OS_IPHONE) || \
     defined(_WINDOWS) || \
     defined(__linux__))
        return Renderer::GPU;
#else
        return Renderer::OpenGL;
#endif
    }

    bool getDefaultDisplayPaced()
    {
#if defined(__EMSCRIPTEN__) || defined(__linux__)
        return false;
#else
        return true;
#endif
    }

    std::vector<float> getDisplayScales()
    {
        std::vector<float> out =
        {
            1.F,
            1.25F,
            1.5F,
            1.75F,
            2.F,
            2.25F,
            2.5F,
            2.75F,
            3.F,
            3.25F,
            3.5F,
            3.75F,
            4.F
        };
        return out;
    }

    struct App::Private
    {
        //! Paced to the display: while a system is busy (a player
        //! playing), the window showing the picture presents every
        //! refresh, so the loop goes round once a refresh in step with its
        //! display rather than every few milliseconds, and the context is
        //! given the time of the refresh the frame being made will be shown
        //! at, for the player to choose its frame by. See
        //! App::setDisplayPaced() and App::setPacedWindow(). The setting,
        //! and FTK_DISPLAY_PACED over it.
        std::shared_ptr<Observable<bool> > displayPaced =
            Observable<bool>::create(getDefaultDisplayPaced());
        std::optional<bool> displayPacedEnv;
        bool isPaced() const
        {
            return displayPacedEnv.has_value() ? *displayPacedEnv : displayPaced->get();
        }
        std::weak_ptr<IWindow> pacedWindow;
        App::FrameTimeSource frameTimeSource;
        std::optional<std::chrono::steady_clock::time_point> lastFrameTime;

        //! Each window choosing its own frame: the loop goes round after
        //! each refresh of each display with a window on it, rather than
        //! waiting on one window's present (see tick()). Whether it is,
        //! and when the next refresh is.
        bool vblankLoop = false;
        std::optional<std::chrono::steady_clock::time_point> vblankWake;
        //! How the loop last woke, for the log: on a watcher's blank, at
        //! the time, or without waiting.
        char vblankWoke = '-';

        struct CmdLine
        {
            std::shared_ptr<CmdLineFlag> exit;
            std::shared_ptr<CmdLineFlag> offscreen;
            std::shared_ptr<CmdLineOption<float> > displayScale;
            std::shared_ptr<CmdLineOption<ColorStyle> > colorStyle;
            std::shared_ptr<CmdLineOption<Renderer> > renderer;
            std::shared_ptr<CmdLineOption<std::string> > settingsFile;
            std::shared_ptr<CmdLineOption<std::string> > logFile;
            std::shared_ptr<CmdLineFlag> resetSettings;
            std::shared_ptr<CmdLineOption<std::string> > screenshot;
            std::shared_ptr<CmdLineOption<std::string> > widgetDump;
            std::shared_ptr<CmdLineOption<std::string> > captureManifest;
            std::shared_ptr<CmdLineOption<std::string> > captureShot;
            std::shared_ptr<CmdLineOption<std::string> > captureOutput;
        };
        CmdLine cmdLine;

        std::filesystem::path settingsPath;
        std::filesystem::path logFilePath;
        std::shared_ptr<Settings> settings;
        std::shared_ptr<FileLogSystem> fileLogSystem;

        std::shared_ptr<Timer> screenshotTimer;
        int screenshotTicks = 0;
        std::shared_ptr<Timer> widgetDumpTimer;
        int widgetDumpTicks = 0;
        bool offscreen = false;

        std::shared_ptr<FontSystem> fontSystem;
        std::shared_ptr<IconSystem> iconSystem;
        std::shared_ptr<Style> style;
        std::shared_ptr<Observable<ColorStyle> > colorStyle;
        std::shared_ptr<Observable<Renderer> > renderer =
            Observable<Renderer>::create(getDefaultRenderer());
        float defaultDisplayScale = 1.F;
        // The display scale is automatic until the application sets a
        // positive one; the window's correction applies only while it is.
        bool displayScaleAuto = true;
        float windowDisplayScale = 0.F;
        std::shared_ptr<Observable<float> > displayScale;
        std::shared_ptr<Observable<bool> > tooltipsEnabled;
        std::shared_ptr<Observable<bool> > suspended;
        bool active = true;
        bool running = true;
        bool polling = false;
        std::shared_ptr<ObservableList<MonitorInfo> > monitors;
        std::list<std::shared_ptr<IWindow> > windows;
        std::weak_ptr<IWindow> activeWindow;
        std::weak_ptr<IWindow> mouseButtonWindow;
        std::map<std::shared_ptr<IWindow>, V2I> mousePos;
        std::vector<std::string> dropFiles;

        // The fingers on a touch screen. Two of them are a gesture; one
        // alone is left to SDL, which makes it the mouse. The window is the
        // one the first finger touched.
        TouchGestureRecognizer touch;
        std::weak_ptr<IWindow> touchWindow;
        TouchMouseDelay touchMouseDelay;
        float penPressure = 1.F;
        std::vector<SDL_Event> touchMouseHeld;
        // One finger that swipes, before the held mouse would have gone
        // through, scrolls the scroll widget under it rather than
        // pressing what is in it, and keeps moving when it lifts, as a
        // touch screen's lists do. A finger that rests first and then
        // moves is the mouse, dragging what it pressed.
        struct TouchScroll
        {
            bool active = false;
            std::weak_ptr<ScrollWidget> widget;
            V2F pos;
            V2F velocity;
            std::chrono::steady_clock::time_point time;
        };
        TouchScroll touchScroll;
        // One finger that rests, without moving, for long enough is the
        // right button: a context menu where the desktop's right click
        // would open one.
        struct TouchPress
        {
            bool active = false;
            bool moved = false;
            bool longPressed = false;
            std::weak_ptr<IWindow> window;
            V2F pos;
            float threshold = 0.F;
            std::chrono::steady_clock::time_point time;
        };
        TouchPress touchPress;

        std::list<int> tickTimes;
        std::shared_ptr<Timer> logTimer;
    };

    void App::_init(
        const std::shared_ptr<Context>& context,
        const std::vector<std::string>& argv,
        const std::string& name,
        const std::string& summary,
        const std::vector<std::shared_ptr<ICmdLineArg> >& cmdLineArgs,
        const std::vector<std::shared_ptr<ICmdLineOption> >& cmdLineOptions,
        const AppFiles& appFiles)
    {
        FTK_P();
        if (const char* env = std::getenv("FTK_DISPLAY_PACED"))
        {
            p.displayPacedEnv = std::atoi(env) != 0;
        }

#if defined(__APPLE__) && TARGET_OS_IPHONE
        // URLs open through UIKit there; see openURLIOS().
        setOpenURLHandler(openURLIOS);
#endif // TARGET_OS_IPHONE

        // The defaults are shown in the help, so they are worked out before
        // the command line is parsed and then overridden by it.
        if (!appFiles.dirName.empty())
        {
            const std::string baseName = !appFiles.baseName.empty() ?
                appFiles.baseName :
                name;
            const std::string stem = appFiles.version > 0 ?
                Format("{0}.{1}").arg(baseName).arg(appFiles.version).str() :
                baseName;
            p.settingsPath = ::ftk::getSettingsPath(appFiles.dirName, stem + ".json");
            p.logFilePath = ::ftk::getSettingsPath(appFiles.dirName, stem + ".log");
#if defined(__APPLE__) && TARGET_OS_IPHONE
            // On a tablet the log goes where the Files app shows it, in the
            // application's documents: the settings directory is out of
            // reach there, and the log of a crash is for someone to send.
            p.logFilePath = getUserPath(UserPath::Documents) / "Logs" / (stem + ".log");
#endif // TARGET_OS_IPHONE
        }

        std::vector<std::shared_ptr<ICmdLineOption> > cmdLineOptionsTmp = cmdLineOptions;
        p.cmdLine.exit = CmdLineFlag::create(
            { "-exit" },
            "Start the user interface and then exit. The windows are not "
            "shown: there is nobody to show them to, and a window that "
            "appears for a few frames in the middle of a test run is one "
            "that can be clicked into by accident.",
            "Testing");
        cmdLineOptionsTmp.push_back(p.cmdLine.exit);
        p.cmdLine.offscreen = CmdLineFlag::create(
            { "-offscreen" },
            "Run with the windows drawn but not shown, for a run driven by "
            "commands rather than a person: a window that appears for the "
            "length of a scripted job is one that can be clicked into by "
            "accident. Unlike -exit, the application runs until it is told "
            "to stop.",
            "Testing");
        cmdLineOptionsTmp.push_back(p.cmdLine.offscreen);
        p.cmdLine.displayScale = CmdLineOption<float>::create(
            { "-displayScale", "-ds" },
            "Set the display scale.",
            "Style");
        cmdLineOptionsTmp.push_back(p.cmdLine.displayScale);
        p.cmdLine.colorStyle = CmdLineOption<ColorStyle>::create(
            { "-colorStyle", "-cs" },
            "Set the color style.",
            "Style",
            std::optional<ColorStyle>(),
            quotes(getColorStyleLabels()));
        cmdLineOptionsTmp.push_back(p.cmdLine.colorStyle);
        // In every build, with or without the GPU renderer, so that the
        // help is the same wherever it is printed; where there is none
        // OpenGL draws whatever is asked.
        p.cmdLine.renderer = CmdLineOption<Renderer>::create(
            { "-renderer" },
            "Set what the windows are drawn with, for this run: OpenGL, "
            "or the GPU renderer, which is Metal or Vulkan. The setting "
            "is not changed.",
            "Graphics",
            std::optional<Renderer>(),
            quotes(getRendererLabels()));
        cmdLineOptionsTmp.push_back(p.cmdLine.renderer);
        p.cmdLine.screenshot = CmdLineOption<std::string>::create(
            { "-screenshot" },
            "Write a screenshot of the window to this file and then exit.",
            "Testing");
        cmdLineOptionsTmp.push_back(p.cmdLine.screenshot);
        p.cmdLine.widgetDump = CmdLineOption<std::string>::create(
            { "-widgetDump" },
            "Write the window's widget tree as JSON to this file and then exit.",
            "Testing");
        cmdLineOptionsTmp.push_back(p.cmdLine.widgetDump);
        p.cmdLine.captureManifest = CmdLineOption<std::string>::create(
            { "-captureManifest" },
            "Screenshot manifest (JSON).",
            "Capture");
        cmdLineOptionsTmp.push_back(p.cmdLine.captureManifest);
        p.cmdLine.captureShot = CmdLineOption<std::string>::create(
            { "-captureShot" },
            "Id of the single shot to capture.",
            "Capture");
        cmdLineOptionsTmp.push_back(p.cmdLine.captureShot);
        p.cmdLine.captureOutput = CmdLineOption<std::string>::create(
            { "-captureOutput" },
            "Output directory for PNG + JSON.",
            "Capture",
            std::string("."));
        cmdLineOptionsTmp.push_back(p.cmdLine.captureOutput);
        if (!p.settingsPath.empty())
        {
            // The defaults are described rather than printed: they are
            // this user's paths, and the help is also the documentation's
            // command line page, made on one machine and checked on another.
            p.cmdLine.settingsFile = CmdLineOption<std::string>::create(
                { "-settingsFile" },
                "Settings file name. The default is in the application "
                "support directory; System Information shows it.",
                "Files");
            cmdLineOptionsTmp.push_back(p.cmdLine.settingsFile);
            p.cmdLine.logFile = CmdLineOption<std::string>::create(
                { "-logFile" },
                "Log file name. The default is in the application support "
                "directory; System Information shows it.",
                "Files");
            cmdLineOptionsTmp.push_back(p.cmdLine.logFile);
            p.cmdLine.resetSettings = CmdLineFlag::create(
                { "-resetSettings" },
                "Reset the settings to their defaults.",
                "Files");
            cmdLineOptionsTmp.push_back(p.cmdLine.resetSettings);
        }

        IApp::_init(
            context,
            argv,
            name,
            summary,
            cmdLineArgs,
            cmdLineOptionsTmp);
        uiInit(context);

        // The help has been printed and the process leaves as soon as this
        // returns, so the video subsystem is not started for it: that wants
        // a display, and a shell over ssh has none to give.
        const bool video = !hasCmdLineHelp();

        // Writing a screenshot is the whole of such a run, so there is nothing
        // for a window on screen to be good for; see IWindow::setOffscreen().
        // A process that asked for it up front -- a test runner -- gets it
        // whether or not this particular application was asked.
        p.offscreen =
            p.cmdLine.screenshot->found() ||
            p.cmdLine.widgetDump->found() ||
            p.cmdLine.captureShot->found() ||
            p.cmdLine.exit->found() ||
            p.cmdLine.offscreen->found() ||
            offscreenDefault;

        if (!p.settingsPath.empty())
        {
            if (p.cmdLine.settingsFile->found())
            {
                p.settingsPath = toFileSystem(
                    p.cmdLine.settingsFile->getValue());
            }
            else
            {
                // The settings lived under Documents before 0.12. A file
                // there and none here is brought across once, so that the
                // directory moving does not read as the settings being lost.
                // Copied rather than moved, so an older build still finds
                // its own. Nothing here may fail the launch, and after a
                // release or two nothing here is needed.
                std::error_code ec;
                const std::filesystem::path previous =
                    getUserPath(UserPath::Documents) /
                    appFiles.dirName /
                    p.settingsPath.filename();
                if (!std::filesystem::exists(p.settingsPath, ec) &&
                    std::filesystem::exists(previous, ec))
                {
                    std::filesystem::create_directories(
                        p.settingsPath.parent_path(), ec);
                    // Said in the log: deleting the settings directory
                    // brings the old file back each time, and without a
                    // word the settings look as if they came from nowhere.
                    std::filesystem::copy_file(previous, p.settingsPath, ec);
                    context->getLogSystem()->print(
                        "ftk::App",
                        ec ?
                        Format("Cannot copy the settings from their old location: {0}: {1}").
                            arg(previous).
                            arg(ec.message()).str() :
                        Format("Settings copied from their old location: {0}").
                            arg(previous).str(),
                        ec ? LogType::Warning : LogType::Message);
                }
            }
            if (p.cmdLine.logFile->found())
            {
                p.logFilePath = toFileSystem(
                    p.cmdLine.logFile->getValue());
            }
            p.settings = Settings::create(
                context,
                p.settingsPath,
                p.cmdLine.resetSettings->found());

            // Keep the previous run's log. The file is written from the start
            // each time, so without this the log of a crash is destroyed by
            // the launch that follows it -- which is the launch someone makes
            // to go and look at it. One file with a name of our choosing,
            // replaced each run: nothing is searched for and nothing is
            // deleted. A log worth more than that should be copied out of the
            // application.
            {
                std::error_code ec;
                std::filesystem::create_directories(p.logFilePath.parent_path(), ec);
            }
            if (std::filesystem::exists(p.logFilePath))
            {
                std::filesystem::path previous = p.logFilePath;
                previous.replace_extension("prev.log");
                std::error_code ec;
                std::filesystem::rename(p.logFilePath, previous, ec);
                // Not being able to keep it is not a reason to fail to start.
            }

            p.fileLogSystem = FileLogSystem::create(context, p.logFilePath);
        }

        auto logSystem = _context->getSystem<LogSystem>();
        logSystem->print("ftk::App", "Create app...");

        // After the settings, which say which renderer is asked for, and
        // the log file, which is where this is looked for.
        if (p.settings)
        {
            std::string renderer;
            if (p.settings->get("/Renderer", renderer))
            {
                Renderer value = getDefaultRenderer();
                if (from_string(renderer, value))
                {
                    p.renderer->setIfChanged(value);
                }
            }
            bool displayPaced = false;
            if (p.settings->get("/DisplayPaced", displayPaced))
            {
                p.displayPaced->setIfChanged(displayPaced);
            }
        }
        if (video)
        {
            // The video subsystem first, with what is set before it
            // starts, and then the renderer: OpenGL is chosen and loaded
            // only where it is the one that draws.
            auto glSystem = context->getSystem<gl::System>();
            glSystem->init();
            // The default unless the other is asked for: by the command
            // line, and otherwise the environment, and otherwise the
            // setting.
            Renderer renderer = p.renderer->get();
            if (const char* env = std::getenv("FTK_RENDER"))
            {
                renderer = std::string("gpu") == env ? Renderer::GPU : Renderer::OpenGL;
            }
            if (p.cmdLine.renderer->hasValue())
            {
                renderer = p.cmdLine.renderer->getValue();
            }
            bool gpu = false;
            if (Renderer::GPU == renderer)
            {
#if defined(FTK_GPU)
                gpu = gpu::start(context);
#else // FTK_GPU
                logSystem->print(
                    "ftk::App",
                    "Drawing with OpenGL instead: the GPU renderer is not in this build",
                    LogType::Warning);
#endif // FTK_GPU
            }
            if (!gpu)
            {
                glSystem->initGL();
            }
        }

        p.fontSystem = context->getSystem<FontSystem>();
        p.iconSystem = context->getSystem<IconSystem>();
        p.style = Style::create(context);
        p.colorStyle = Observable<ColorStyle>::create(ColorStyle::Dark);
        if (p.cmdLine.colorStyle->hasValue())
        {
            p.colorStyle->setIfChanged(p.cmdLine.colorStyle->getValue());
        }

        if (video)
        {
#if defined(FTK_SDL2)
            float dDpi = 0.F;
            float hDpi = 0.F;
            float vDpi = 0.F;
            if (0 == SDL_GetDisplayDPI(0, &dDpi, &hDpi, &vDpi))
            {
                // The diagonal, which a rotated display does not change: X11
                // reports a rotated display's width in pixels against the
                // physical width it has unrotated, so the horizontal DPI of
                // a portrait panel turned landscape comes out nearly twice
                // what it is. For square pixels the two are the same.
                logSystem->print(
                    "ftk::App",
                    Format("Display DPI: {0}").arg(dDpi));
                p.defaultDisplayScale = std::round(dDpi / getBaseDPI());
            }
#elif defined(FTK_SDL3)
            int sdlDisplayCount = 0;
            if (SDL_DisplayID* sdlDisplays = SDL_GetDisplays(&sdlDisplayCount))
            {
                p.defaultDisplayScale = SDL_GetDisplayContentScale(sdlDisplays[0]);
                SDL_free(sdlDisplays);
            }
#if defined(__APPLE__) || defined(_WINDOWS)
            SDL_AddEventWatch(_eventWatch, this);
#endif // __APPLE__
#endif // FTK_SDL2
        }
        if (p.cmdLine.displayScale->hasValue())
        {
            p.defaultDisplayScale = p.cmdLine.displayScale->getValue();
        }
        if (p.defaultDisplayScale < 1.F)
        {
            p.defaultDisplayScale = 1.F;
        }
        logSystem->print(
            "ftk::App",
            Format("Display scale: {0}").arg(p.defaultDisplayScale));
        p.displayScale = Observable<float>::create(p.defaultDisplayScale);

        p.tooltipsEnabled = Observable<bool>::create(true);
        p.suspended = Observable<bool>::create(false);

        p.monitors = ObservableList<MonitorInfo>::create();

        _monitorsUpdate();
        _styleUpdate();

        p.logTimer = Timer::create(context);
        p.logTimer->setRepeating(true);
        auto weak = std::weak_ptr<App>(std::dynamic_pointer_cast<App>(shared_from_this()));
        p.logTimer->start(
            std::chrono::seconds(10),
            [weak]
            {
                if (auto app = weak.lock())
                {
                    app->_log();
                }
            });
    }

    App::App() :
        _p(new Private)
    {}

    App::~App()
    {
        auto logSystem = _context->getSystem<LogSystem>();
        logSystem->print("ftk::App", "Destroy app...");
#if defined(FTK_SDL3)
#if defined(__APPLE__) || defined(_WINDOWS)
        SDL_RemoveEventWatch(_eventWatch, this);
#endif // __APPLE__
#endif // FTK_SDL3

        // The application runs on the thread that owns the context, so this
        // is where the systems' threads can be stopped while the context is
        // still alive. Left to the context's destructor it would run on
        // whichever thread happened to hold the last reference, which may be
        // a system's own.
        _p.reset();
        _context->shutdown();
    }

    std::shared_ptr<App> App::create(
        const std::shared_ptr<Context>& context,
        int argc,
        char** argv,
        const std::string& name,
        const std::string& summary,
        const std::vector<std::shared_ptr<ICmdLineArg> >& cmdLineArgs,
        const std::vector<std::shared_ptr<ICmdLineOption> >& cmdLineOptions)
    {
        auto out = std::shared_ptr<App>(new App);
        out->_init(context, convert(argc, argv), name, summary, cmdLineArgs, cmdLineOptions);
        return out;
    }

    std::shared_ptr<App> App::create(
        const std::shared_ptr<Context>& context,
        int argc,
        wchar_t* argv[],
        const std::string& name,
        const std::string& summary,
        const std::vector<std::shared_ptr<ICmdLineArg> >& cmdLineArgs,
        const std::vector<std::shared_ptr<ICmdLineOption> >& cmdLineOptions)
    {
        auto out = std::shared_ptr<App>(new App);
        out->_init(context, convert(argc, argv), name, summary, cmdLineArgs, cmdLineOptions);
        return out;
    }

    std::shared_ptr<App> App::create(
        const std::shared_ptr<Context>& context,
        const std::vector<std::string>& args,
        const std::string& name,
        const std::string& summary,
        const std::vector<std::shared_ptr<ICmdLineArg> >& cmdLineArgs,
        const std::vector<std::shared_ptr<ICmdLineOption> >& cmdLineOptions)
    {
        auto out = std::shared_ptr<App>(new App);
        out->_init(context, args, name, summary, cmdLineArgs, cmdLineOptions);
        return out;
    }

    const std::shared_ptr<FontSystem>& App::getFontSystem() const
    {
        return _p->fontSystem;
    }

    const std::shared_ptr<IconSystem>& App::getIconSystem() const
    {
        return _p->iconSystem;
    }

    const std::shared_ptr<Settings>& App::getSettings() const
    {
        return _p->settings;
    }

    const std::filesystem::path& App::getSettingsPath() const
    {
        return _p->settingsPath;
    }

    const std::filesystem::path& App::getLogFilePath() const
    {
        return _p->logFilePath;
    }

    const std::shared_ptr<Style>& App::getStyle() const
    {
        return _p->style;
    }

    Renderer App::getRenderer() const
    {
        return _p->renderer->get();
    }

    std::shared_ptr<IObservable<Renderer> > App::observeRenderer() const
    {
        return _p->renderer;
    }

    void App::setRenderer(Renderer value)
    {
        FTK_P();
        if (p.renderer->setIfChanged(value) && p.settings)
        {
            p.settings->set("/Renderer", to_string(value));
        }
    }

    bool App::isDisplayPaced() const
    {
        return _p->displayPaced->get();
    }

    std::shared_ptr<IObservable<bool> > App::observeDisplayPaced() const
    {
        return _p->displayPaced;
    }

    void App::setDisplayPaced(bool value)
    {
        FTK_P();
        if (p.displayPaced->setIfChanged(value) && p.settings)
        {
            p.settings->set("/DisplayPaced", value);
        }
    }

    ColorStyle App::getColorStyle() const
    {
        return _p->colorStyle->get();
    }

    std::shared_ptr<IObservable<ColorStyle> > App::observeColorStyle() const
    {
        return _p->colorStyle;
    }

    void App::setColorStyle(ColorStyle value)
    {
        FTK_P();
        if (p.colorStyle->setIfChanged(value))
        {
            _styleUpdate();
        }
    }

    const std::shared_ptr<CmdLineOption<ColorStyle> >& App::getColorStyleCmdLineOption() const
    {
        return _p->cmdLine.colorStyle;
    }

    float App::getDefaultDisplayScale() const
    {
        return _p->defaultDisplayScale;
    }

    float App::getAutoDisplayScale() const
    {
        FTK_P();
        return p.windowDisplayScale > 0.F ? p.windowDisplayScale : p.defaultDisplayScale;
    }

    float App::getDisplayScale() const
    {
        return _p->displayScale->get();
    }

    std::shared_ptr<IObservable<float> > App::observeDisplayScale() const
    {
        return _p->displayScale;
    }

    void App::setDisplayScaleFromWindow(float value)
    {
        FTK_P();
        // The window knows its own display scale better than the display
        // does: on macOS SDL_GetDisplayContentScale reports one for
        // external monitors that are in fact scaled, and the truth is
        // only available per window. The command line still wins, and so
        // does a scale the application set: a saved 1.5 was being replaced
        // by the window's 1 at every launch on Linux.
        const bool changed = value > 0.F && value != p.windowDisplayScale;
        if (value > 0.F)
        {
            p.windowDisplayScale = value;
        }
        if (!p.cmdLine.displayScale->hasValue() &&
            p.displayScaleAuto &&
            value > 0.F &&
            value != p.displayScale->get())
        {
            auto logSystem = _context->getSystem<LogSystem>();
            logSystem->print(
                "ftk::App",
                Format("Display scale from the window: {0}").arg(value));
            _displayScaleUpdate(value);
        }
        else if (changed && !p.displayScaleAuto && value != p.displayScale->get())
        {
            // Said once, so that a log has both: what the desktop would
            // have had, and what is drawn with.
            auto logSystem = _context->getSystem<LogSystem>();
            logSystem->print(
                "ftk::App",
                Format("Display scale from the window: {0}, not used: {1} is set").
                    arg(value).
                    arg(p.displayScale->get()));
        }
    }

    void App::setDisplayScale(float value)
    {
        FTK_P();
        const bool displayScaleAuto = value <= 0.F;
        const float displayScale = displayScaleAuto ?
            (p.windowDisplayScale > 0.F ? p.windowDisplayScale : p.defaultDisplayScale) :
            value;
        // The display's scale and the window's are logged as they are
        // found; this is the one in effect where it was set instead, which
        // a log would otherwise not say. Only as it changes: an application
        // sets it again with every change to its settings.
        if (displayScaleAuto != p.displayScaleAuto ||
            (!displayScaleAuto && displayScale != p.displayScale->get()))
        {
            auto logSystem = _context->getSystem<LogSystem>();
            logSystem->print(
                "ftk::App",
                displayScaleAuto ?
                    Format("Display scale: {0}, from the display or the window").arg(displayScale) :
                    Format("Display scale set: {0}").arg(displayScale));
        }
        p.displayScaleAuto = displayScaleAuto;
        _displayScaleUpdate(displayScale);
    }

    float App::getWindowDisplayScale(const IWindow& window) const
    {
        FTK_P();
        float out = p.displayScale->get();
        if (p.displayScaleAuto && !p.cmdLine.displayScale->hasValue())
        {
            const float system = window.getSystemDisplayScale();
            if (system > 0.F)
            {
                out = system;
            }
        }
        return out;
    }

    void App::_displayScaleUpdate(float value)
    {
        FTK_P();
        p.displayScale->setIfChanged(value);
        for (const auto& window : p.windows)
        {
            window->setDisplayScale(getWindowDisplayScale(*window));
        }
    }

    const std::shared_ptr<CmdLineOption<float> >& App::getDisplayScaleCmdLineOption() const
    {
        return _p->cmdLine.displayScale;
    }

    bool App::isSuspended() const
    {
        return _p->suspended->get();
    }

    std::shared_ptr<IObservable<bool> > App::observeSuspended() const
    {
        return _p->suspended;
    }

    bool App::areTooltipsEnabled() const
    {
        return _p->tooltipsEnabled->get();
    }

    std::shared_ptr<IObservable<bool> > App::observeTooltipsEnabled() const
    {
        return _p->tooltipsEnabled;
    }

    void App::setTooltipsEnabled(bool value)
    {
        FTK_P();
        p.tooltipsEnabled->setIfChanged(value);
        for (const auto& window : p.windows)
        {
            window->setTooltipsEnabled(value);
        }
    }

    std::shared_ptr<IObservableList<MonitorInfo> > App::observeMonitors() const
    {
        return _p->monitors;
    }

    const std::list<std::shared_ptr<IWindow> >& App::getWindows() const
    {
        return _p->windows;
    }

    void App::exit()
    {
        _p->running = false;
    }

    //! One iteration of the loop: how it is paced, and what its frames are
    //! for. See App::tick().
    struct App::Tick
    {
        //! The refresh the context's frame is for, and the display's
        //! period, when the loop is paced.
        std::optional<std::chrono::steady_clock::time_point> time;
        double period = 0.0;

        //! The window the loop is paced by, whose presents wait for its
        //! display. None unpaced, and none when each window chooses its
        //! own frame.
        std::shared_ptr<Window> pacedWindow;

        //! Each window choosing its own frame: the windows on screen, the
        //! one the playback clock follows, and when each one's display
        //! next refreshes.
        std::vector<std::shared_ptr<Window> > shown;
        std::shared_ptr<Window> reference;
        std::map<const IWindow*, std::chrono::steady_clock::time_point> nextRefresh;

        //! Another clock the frames are for, a video output device's (see
        //! App::setFrameTimeSource()).
        bool source = false;
        std::chrono::steady_clock::time_point sourceTime;
        double sourcePeriod = 0.0;

        //! FTK_LOG_FRAME_PER_WINDOW: when the iteration started, when its
        //! windows began choosing their frames, and the line.
        bool log = false;
        std::chrono::steady_clock::time_point start;
        std::chrono::steady_clock::time_point perWindowStart;
        std::string logLine;
        std::string logCost;
    };

    namespace
    {
        // Where a window's frame went, for the log: its widgets' ticks, the
        // layout, drawing the widgets, the renderer's end, acquiring the
        // swapchain and submitting, and the costliest widgets to tick and
        // to draw.
        std::string getFrameLogCost(
            const std::shared_ptr<IWindow>& window,
            double tickMs,
            FrameLog& frameLog)
        {
            std::string title;
            if (auto w = std::dynamic_pointer_cast<Window>(window))
            {
                title = w->getTitle();
            }
            char buf[160];
            snprintf(buf, sizeof(buf),
                " | %.9s tick=%.1f size=%.1f draw=%.1f end=%.1f acquire=%.1f submit=%.1f",
                title.c_str(),
                tickMs,
                frameLog.size,
                frameLog.draw,
                frameLog.end,
                frameLog.acquire,
                frameLog.submit);
            std::string out = buf;
            if (!frameLog.sizeBy.empty())
            {
                out += " size by: " + frameLog.sizeBy;
            }
            const std::string ticks = FrameLog::top(frameLog.ticks, 3);
            if (!ticks.empty())
            {
                out += " ticks: " + ticks;
            }
            const std::string draws = FrameLog::top(frameLog.draws, 4);
            if (!draws.empty())
            {
                out += " draws: " + draws;
            }
            frameLog.clear();
            return out;
        }
    }

    void App::tick()
    {
        FTK_P();

        // FTK_LOG_FRAME_PER_WINDOW: a line an iteration, for finding what
        // comes before a present that misses its refresh.
        static const bool logLoop = std::getenv("FTK_LOG_FRAME_PER_WINDOW") != nullptr;
        FrameLog& frameLog = getFrameLog();
        frameLog.enabled = logLoop;

        // The iteration is paced one of three ways:
        //
        // * Not at all: nothing is playing, or pacing is off. The loop
        //   goes round on its timer and the frames are for now.
        // * By one window (_tickPaced()): it presents every refresh, which
        //   waits for its display, so each iteration starts just after a
        //   refresh and the frame made now is for the next.
        // * By the displays (_tickPerWindow()): each window chooses the
        //   frame for its own display's next refresh, none is waited on,
        //   and the loop sleeps until the next refresh of any of them.
        //
        // _tickMode() says which.
        Tick tick;
        tick.log = logLoop;
        tick.start = std::chrono::steady_clock::now();
        _tickMode(tick);
        if (tick.pacedWindow)
        {
            _tickPaced(tick);
        }
        _tickPerWindow(tick);

        p.lastFrameTime = tick.time;
        if (tick.source)
        {
            // Another clock the frames are for: the window's steps above
            // are kept for its own presents, and the frames are chosen
            // for this one.
            tick.time = tick.sourceTime;
            tick.period = tick.sourcePeriod;
        }
        _context->setFrameTime(tick.time, tick.period);
        const auto contextStart = std::chrono::steady_clock::now();
        _context->tick();
        if (logLoop)
        {
            char buf[32];
            snprintf(buf, sizeof(buf), " | context=%.1f",
                getFrameLogMs(contextStart, std::chrono::steady_clock::now()));
            tick.logCost = buf;
        }
        if (_context->isBusy())
        {
            p.active = true;
        }

        for (const auto& window : _tickOrder(tick))
        {
            const auto tickEventStart = std::chrono::steady_clock::now();
            TickEvent tickEvent;
            _tickRecursive(
                window,
                window->isVisible(false),
                window->isEnabled(false),
                tickEvent);
            const auto tickEventDone = std::chrono::steady_clock::now();

            if (window->isVisible(false))
            {
                if (window->_hasSizeUpdate(window) || window->_hasDrawUpdate(window))
                {
                    p.active = true;
                }
                window->_update(p.fontSystem, p.iconSystem, p.style);
            }

            if (logLoop)
            {
                tick.logCost += getFrameLogCost(
                    window,
                    getFrameLogMs(tickEventStart, tickEventDone),
                    frameLog);
            }
        }

        if (logLoop)
        {
            _tickLog(tick);
        }
    }

    void App::_tickMode(Tick& tick)
    {
        FTK_P();

        // Paced while something is playing: by the window the picture is
        // shown in.
        const bool paced = p.isPaced() && _context->isBusy();
        tick.pacedWindow = paced ? _pacedWindow() : nullptr;

        // With two or more windows on screen, each chooses its own frame:
        // the frames chosen for one display's refreshes do not suit
        // another's at another rate (a 60 Hz window beside a 50 Hz one had
        // 500 to 1200 hitches a minute), and a loop that goes round once a
        // refresh of one display cannot show another every frame. Where it
        // can be done: every window's display has its vertical blanks
        // watched, and a present made after one does not wait.
        // FTK_FRAME_PER_WINDOW=0 turns it off, and 2 does it with one
        // window as well.
        static const int perWindow = []
            {
                const char* env = std::getenv("FTK_FRAME_PER_WINDOW");
                return env ? std::atoi(env) : 1;
            }();
        if (perWindow > 0 && tick.pacedWindow)
        {
            for (const auto& window : p.windows)
            {
                auto w = std::dynamic_pointer_cast<Window>(window);
                if (w && w->isVisible(false) && !w->isOffscreen())
                {
                    tick.shown.push_back(w);
                }
            }
        }
        // Another clock the frames are for, a video output device's: then
        // one window chooses its own frame as well, since the device's
        // ticks are not its display's refreshes, and no window is the
        // clock's.
        tick.source =
            p.frameTimeSource &&
            _context->isBusy() &&
            p.frameTimeSource(
                std::chrono::steady_clock::now(),
                tick.sourceTime,
                tick.sourcePeriod);
        p.vblankLoop = tick.shown.size() >= ((perWindow > 1 || tick.source) ? 1 : 2);
        for (const auto& w : tick.shown)
        {
            // Every window's watcher is started, so they are all running
            // when the last of them is.
            const bool watched = w->_watchRefreshes();
            p.vblankLoop &= watched && w->_presentsWithoutWaiting();
        }
        p.vblankWake.reset();
        if (p.vblankLoop)
        {
            // The paced window is the one the playback clock follows.
            tick.reference = tick.pacedWindow;
            tick.pacedWindow.reset();
        }
        for (const auto& window : p.windows)
        {
            if (auto w = std::dynamic_pointer_cast<Window>(window))
            {
                // The others do not wait for their displays: a frame
                // drawn in one would hold the loop up until its display's
                // refresh as well, which is not in step with the paced one.
                w->_setPresentEveryRefresh(w == tick.pacedWindow);
                w->_setSwapWait(!tick.pacedWindow || w == tick.pacedWindow);
            }
        }
    }

    void App::_tickPaced(Tick& tick)
    {
        FTK_P();
        const auto& pacedWindow = tick.pacedWindow;

        // Each frame is for the refresh after the last one's: the
        // window presents once a refresh. Not read off the clock alone
        // as the refresh after the one nearest now: where a present
        // returns partway through a refresh (the GPU renderer on
        // Windows, acquiring a swapchain image as one frees up) an
        // iteration that started more than half a refresh late chose a
        // frame a refresh ahead, and the next one the same frame again
        // (200 hitches a minute on the Dell's A4000).
        const auto now = std::chrono::steady_clock::now();
        // The next refresh, and the one a frame made now can be for at
        // the latest: the one after the refresh nearest now.
        const auto ahead = pacedWindow->_nearestRefresh(now, 0.5);
        const auto latest = pacedWindow->_nearestRefresh(now, 1.0);
        if (ahead && latest)
        {
            tick.period = std::chrono::duration<double>(
                *pacedWindow->_nearestRefresh(*ahead, 1.0) - *ahead).count();
            tick.time = *latest;
            if (p.lastFrameTime)
            {
                // Each frame for the refresh after the last one's. Not
                // later than the latest: the loop can go round twice in
                // a refresh (an OpenGL swap on Windows queued rather
                // than waited for), and stepping each time ran the
                // frames ahead of the clock until they snapped back
                // (the A4000 went from no hitches to a hundred a
                // minute). And a refresh behind the next one at most:
                // with frames in flight an iteration can start up to a
                // refresh after the one its frame is for (the GPU
                // renderer on Windows), and further behind is a loop
                // that fell behind, which skips ahead.
                const auto period = *pacedWindow->_nearestRefresh(*ahead, 1.0) - *ahead;
                const auto step = *pacedWindow->_nearestRefresh(*p.lastFrameTime, 1.0);
                tick.time = std::clamp(step, *ahead - period, *latest);
            }
        }
    }

    void App::_tickPerWindow(Tick& tick)
    {
        FTK_P();

        // The windows that choose their own frames this iteration; the
        // others are given none.
        for (const auto& window : p.windows)
        {
            if (auto w = std::dynamic_pointer_cast<Window>(window))
            {
                const bool own =
                    p.vblankLoop &&
                    std::find(tick.shown.begin(), tick.shown.end(), w) != tick.shown.end();
                w->_setRefreshesWatched(own);
                if (!own)
                {
                    w->_setFrameTime(std::nullopt);
                    w->_setPresentHeld(false);
                    w->_setPresentLabel(std::nullopt);
                }
            }
        }
        if (!p.vblankLoop)
        {
            return;
        }

        // How near its next refresh a window is held back from
        // presenting, in seconds. One, three and six milliseconds measured
        // the same with one window on the Dell's A4000.
        const double margin = 0.003;
        // The refresh a window's frame is chosen for, counted in
        // refreshes from the one its present is shown at, so that the
        // picture and the sound reach the display together. On macOS
        // the refresh before: over HDMI from the M1 Max (Metal) the
        // sound was then -3 to +1 ms from the picture, and 15 to 25 ms
        // after it with the frame chosen for the refresh itself. One
        // window paced by its presents has the same: its frame is on
        // screen a refresh after the one it is chosen for (+5 to +8
        // ms). Elsewhere not measured yet.
#if defined(__APPLE__)
        const double lead = -1.0;
#else // __APPLE__
        const double lead = 0.0;
#endif // __APPLE__
        const auto seconds = [](double value)
            {
                return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(value));
            };
        const auto now = std::chrono::steady_clock::now();
        tick.perWindowStart = now;
        if (tick.log)
        {
            static const auto logStart = now;
            char buf[64];
            snprintf(buf, sizeof(buf), "fpw t=%.1f wake=%c",
                std::chrono::duration<double, std::milli>(now - logStart).count(),
                p.vblankWoke);
            tick.logLine = buf;
        }
        for (const auto& w : tick.shown)
        {
            w->_foldWatchedRefreshes();
            const double period = w->_displayPeriod();
            auto next = w->_nearestRefresh(now, 0.5);
            if (!next)
            {
                w->_setFrameTime(std::nullopt);
                w->_setPresentHeld(false);
                w->_setPresentLabel(std::nullopt);
                continue;
            }
            if ('S' == p.vblankWoke &&
                *next - now < std::chrono::milliseconds(1))
            {
                // Woken by a display's refresh, with one reckoned to
                // be a moment away: it is the one that woke the loop,
                // and the frame is for the one after. The loop is
                // woken at once where it was not asleep (an iteration
                // that ran up to the refresh), sooner than the
                // refreshes are reckoned from its usual waking; held
                // as too close, the window had nothing new to show for
                // the next refresh (an A4000, two displays at 60 Hz).
                next = *next + seconds(period);
            }
            // A present now is shown at the display's next refresh,
            // and one a refresh: held once this refresh has its
            // present, and when the refresh is too near to be sure of.
            const bool tooClose = *next - now < seconds(margin);
            const auto& last = w->_presentedLabel();
            const bool done = last && *next - *last < seconds(period / 2.0);
            const bool held = tooClose || done;
            // Every refresh, drawn or not: a present after a refresh
            // without one reached the screen a refresh sooner than one
            // after another (the M1 Max, Metal), which at 25 fps on 50
            // Hz showed frames for one refresh and three.
            w->_setPresentEveryRefresh(true);
            w->_setPresentHeld(held);
            w->_setPresentLabel(held ? std::nullopt : next);
            const auto chosen = *next + seconds(lead * period);
            if (w == tick.reference && !tick.source)
            {
                // The window the playback clock follows: its frame is the
                // context's.
                tick.time = (tooClose && p.lastFrameTime) ? *p.lastFrameTime : chosen;
                tick.period = period;
                w->_setFrameTime(std::nullopt);
            }
            else if (!held)
            {
                w->_setFrameTime(chosen);
            }
            // The loop sleeps until the first of the next refreshes.
            const auto wake = *next + std::chrono::milliseconds(1);
            if (!p.vblankWake || wake < *p.vblankWake)
            {
                p.vblankWake = wake;
            }
            tick.nextRefresh[w.get()] = *next;
            if (tick.log)
            {
                // The window, how long since its display's last
                // refresh and until its next, and what it does: too
                // close to the next, done for it already, or presents.
                const double toNext =
                    std::chrono::duration<double, std::milli>(*next - now).count();
                char buf[96];
                snprintf(buf, sizeof(buf), " | %.9s%s since=%.1f next=%.1f %s",
                    w->getTitle().c_str(),
                    w == tick.reference ? "*" : "",
                    period * 1000.0 - toNext,
                    toNext,
                    tooClose ? "close" : (done ? "done" : "PRESENT"));
                tick.logLine += buf;
            }
        }
    }

    std::vector<std::shared_ptr<IWindow> > App::_tickOrder(const Tick& tick) const
    {
        FTK_P();

        // The order the windows are drawn in. Each choosing its own frame,
        // the one whose display refreshes first, and of two that refresh
        // together the one the playback clock follows, the window the
        // picture is shown to an audience in: what is drawn second waits
        // for the first, and a long draw there makes it miss its refresh.
        // Two displays on one GPU at 60 Hz refreshed together to a tenth of
        // a millisecond (the Dell's A4000), the main window's draw there
        // took five milliseconds and now and then fourteen, and the
        // secondary window, drawn after it, missed 18 refreshes in 30 s.
        // Otherwise the order they were made in.
        std::vector<std::shared_ptr<IWindow> > out(p.windows.begin(), p.windows.end());
        if (p.vblankLoop)
        {
            const auto time = [&tick](const std::shared_ptr<IWindow>& window)
                {
                    // Windows with no refresh known come last.
                    const auto i = tick.nextRefresh.find(window.get());
                    return i != tick.nextRefresh.end() ?
                        i->second :
                        std::chrono::steady_clock::time_point::max();
                };
            std::stable_sort(
                out.begin(),
                out.end(),
                [&](const std::shared_ptr<IWindow>& a, const std::shared_ptr<IWindow>& b)
                {
                    return time(a) < time(b);
                });
            const auto i = std::find_if(
                out.begin(),
                out.end(),
                [&](const std::shared_ptr<IWindow>& window)
                {
                    return window == tick.reference;
                });
            if (i != out.end() &&
                i != out.begin() &&
                tick.nextRefresh.find(i->get()) != tick.nextRefresh.end() &&
                time(*i) - time(out.front()) < std::chrono::milliseconds(2))
            {
                // Together, to within what the estimates are good for.
                std::rotate(out.begin(), i, i + 1);
            }
        }
        return out;
    }

    void App::_tickLog(const Tick& tick)
    {
        FTK_P();
        const auto ms = [](const std::chrono::steady_clock::duration& value)
            {
                return std::chrono::duration<double, std::milli>(value).count();
            };
        if (p.vblankLoop)
        {
            // The presents made this iteration: how long after it started,
            // and how long before the refresh each was for (negative is
            // after it).
            std::string line = tick.logLine;
            for (const auto& w : tick.shown)
            {
                const auto& time = w->_presentedTime();
                const auto& label = w->_presentedFor();
                if (time && label && *time >= tick.perWindowStart)
                {
                    char buf[96];
                    snprintf(buf, sizeof(buf), " | %.9s at=+%.1f before=%.1f",
                        w->getTitle().c_str(),
                        ms(*time - tick.perWindowStart),
                        ms(*label - *time));
                    line += buf;
                }
            }
            char buf[32];
            snprintf(buf, sizeof(buf), " | took=%.1f",
                ms(std::chrono::steady_clock::now() - tick.perWindowStart));
            line += buf;
            fprintf(stderr, "%s%s\n", line.c_str(), tick.logCost.c_str());
        }
        else if (tick.pacedWindow)
        {
            // Paced by one window's presents: when the iteration started,
            // how long after the last one, the refresh its frame is for,
            // and how long it took.
            static const auto logStart = tick.start;
            static auto logLast = tick.start;
            fprintf(stderr, "fpw paced t=%.1f since=%.1f frame=%.1f took=%.1f%s\n",
                ms(tick.start - logStart),
                ms(tick.start - logLast),
                tick.time ? ms(*tick.time - logStart) : 0.0,
                ms(std::chrono::steady_clock::now() - tick.start),
                tick.logCost.c_str());
            logLast = tick.start;
        }
    }

    namespace
    {
        MouseButton fromSDLMouseButton(int value)
        {
            MouseButton out = MouseButton::None;
            switch (value)
            {
            case SDL_BUTTON_LEFT:   out = MouseButton::Left;   break;
            case SDL_BUTTON_MIDDLE: out = MouseButton::Middle; break;
            case SDL_BUTTON_RIGHT:  out = MouseButton::Right;  break;
            case SDL_BUTTON_X1:     out = MouseButton::Extra1; break;
            case SDL_BUTTON_X2:     out = MouseButton::Extra2; break;
            }
            return out;
        }

#if defined(FTK_SDL2)
        [[maybe_unused]] std::string fromSDLEvent(uint32_t event)
        {
            std::string out = "Unknown";
            switch (event)
            {
            case SDL_FIRSTEVENT: out = "First"; break;
            case SDL_QUIT: out = "Quit"; break;

            case SDL_APP_TERMINATING: out = "App terminating"; break;
            case SDL_APP_LOWMEMORY: out = "Low memory"; break;
            case SDL_APP_WILLENTERBACKGROUND: out = "Will enter background"; break;
            case SDL_APP_DIDENTERBACKGROUND: out = "Did enter background"; break;
            case SDL_APP_WILLENTERFOREGROUND: out = "Will enter foreground"; break;
            case SDL_APP_DIDENTERFOREGROUND: out = "Did enter foreground"; break;

            case SDL_LOCALECHANGED: out = "Local changed"; break;
            case SDL_DISPLAYEVENT: out = "Display"; break;
            case SDL_WINDOWEVENT: out = "Window"; break;
            case SDL_SYSWMEVENT: out = "Sys WM"; break;

            case SDL_KEYDOWN: out = "Key down"; break;
            case SDL_KEYUP: out = "Key up"; break;
            case SDL_TEXTEDITING: out = "Text editing"; break;
            case SDL_TEXTINPUT: out = "Text input"; break;
            case SDL_KEYMAPCHANGED: out = "Keymap changed"; break;
            case SDL_TEXTEDITING_EXT: out = "Text editing ext"; break;

            case SDL_MOUSEMOTION: out = "Mouse motion"; break;
            case SDL_MOUSEBUTTONDOWN: out = "Mouse button down"; break;
            case SDL_MOUSEBUTTONUP: out = "Mouse button up"; break;
            case SDL_MOUSEWHEEL: out = "Mouse wheel"; break;

            case SDL_JOYAXISMOTION: out = "Joy axis motion"; break;
            case SDL_JOYBALLMOTION: out = "Joy ball motion"; break;
            case SDL_JOYHATMOTION: out = "Joy hat motion"; break;
            case SDL_JOYBUTTONDOWN: out = "Joy button down"; break;
            case SDL_JOYBUTTONUP: out = "Joy button up"; break;
            case SDL_JOYDEVICEADDED: out = "Joy device added"; break;
            case SDL_JOYDEVICEREMOVED: out = "Joy device removed"; break;
            case SDL_JOYBATTERYUPDATED: out = "Joy battery updated"; break;

            case SDL_CONTROLLERAXISMOTION: out = "Controller axis motion"; break;
            case SDL_CONTROLLERBUTTONDOWN: out = "Controller button down"; break;
            case SDL_CONTROLLERBUTTONUP: out = "Controller button up"; break;
            case SDL_CONTROLLERDEVICEADDED: out = "Controller device added"; break;
            case SDL_CONTROLLERDEVICEREMOVED: out = "Controller device removed"; break;
            case SDL_CONTROLLERDEVICEREMAPPED: out = "Controller device remapped"; break;
            case SDL_CONTROLLERTOUCHPADDOWN: out = "Controller touch pad down"; break;
            case SDL_CONTROLLERTOUCHPADMOTION: out = "Controller touch pad motion"; break;
            case SDL_CONTROLLERTOUCHPADUP: out = "Controller touch pad up"; break;
            case SDL_CONTROLLERSENSORUPDATE: out = "Controller sensor update"; break;
            case SDL_CONTROLLERUPDATECOMPLETE_RESERVED_FOR_SDL3: out = "Controller reserved for SDL3"; break;
            case SDL_CONTROLLERSTEAMHANDLEUPDATED: out = "Controller steam handle updated"; break; 

            case SDL_FINGERDOWN: out = "Finger down"; break;
            case SDL_FINGERUP: out = "Finger up"; break;
            case SDL_FINGERMOTION: out = "Finger motion"; break;

            case SDL_DOLLARGESTURE: out = "Dollar gesture"; break;
            case SDL_DOLLARRECORD: out = "Dollar record"; break;
            case SDL_MULTIGESTURE: out = "Multi gesture"; break;

            case SDL_CLIPBOARDUPDATE: out = "Clipboard update"; break;

            case SDL_DROPFILE: out = "Drop file"; break;
            case SDL_DROPTEXT: out = "Drop text"; break;
            case SDL_DROPBEGIN: out = "Drop begin"; break;
            case SDL_DROPCOMPLETE: out = "Drop complete"; break;

            case SDL_AUDIODEVICEADDED: out = "Audio device added"; break;
            case SDL_AUDIODEVICEREMOVED: out = "Audio device removed"; break;

            case SDL_SENSORUPDATE: out = "Sensor update"; break;

            case SDL_RENDER_TARGETS_RESET: out = "Render targets reset"; break;
            case SDL_RENDER_DEVICE_RESET: out = "Render device reset"; break;

            case SDL_POLLSENTINEL: out = "Poll sentinel"; break;

            case SDL_USEREVENT: out = "User"; break;

            case SDL_LASTEVENT: out = "Last"; break;

            default: break;
            }
            return out;
        }
#elif defined(FTK_SDL3)
        [[maybe_unused]] std::string fromSDLEvent(uint32_t event)
        {
            std::string out = "Unknown";
            switch (event)
            {
            case SDL_EVENT_QUIT: out = "Quit"; break;
            case SDL_EVENT_TEXT_EDITING: out = "Text editing"; break;
            case SDL_EVENT_TEXT_INPUT: out = "Text input"; break;
            default: break;
            }
            return out;
        }
#endif // FTK_SDL2

#if defined(FTK_SDL2)
        Key fromSDLKey(int32_t value)
        {
            Key out = Key::Unknown;
            switch (value)
            {
            case SDLK_RETURN: out = Key::Return; break;
            case SDLK_ESCAPE: out = Key::Escape; break;
            case SDLK_BACKSPACE: out = Key::Backspace; break;
            case SDLK_TAB: out = Key::Tab; break;
            case SDLK_SPACE: out = Key::Space; break;
            case SDLK_EXCLAIM: out = Key::Exclaim; break;
            case SDLK_QUOTEDBL: out = Key::DoubleQuote; break;
            case SDLK_HASH: out = Key::Hash; break;
            case SDLK_PERCENT: out = Key::Percent; break;
            case SDLK_DOLLAR: out = Key::Dollar; break;
            case SDLK_AMPERSAND: out = Key::Ampersand; break;
            case SDLK_QUOTE: out = Key::DoubleQuote; break;
            case SDLK_LEFTPAREN: out = Key::LeftParen; break;
            case SDLK_RIGHTPAREN: out = Key::RightParen; break;
            case SDLK_ASTERISK: out = Key::Asterisk; break;
            case SDLK_PLUS: out = Key::Plus; break;
            case SDLK_COMMA: out = Key::Comma; break;
            case SDLK_MINUS: out = Key::Minus; break;
            case SDLK_PERIOD: out = Key::Period; break;
            case SDLK_SLASH: out = Key::Slash; break;
            case SDLK_0: out = Key::_0; break;
            case SDLK_1: out = Key::_1; break;
            case SDLK_2: out = Key::_2; break;
            case SDLK_3: out = Key::_3; break;
            case SDLK_4: out = Key::_4; break;
            case SDLK_5: out = Key::_5; break;
            case SDLK_6: out = Key::_6; break;
            case SDLK_7: out = Key::_7; break;
            case SDLK_8: out = Key::_8; break;
            case SDLK_9: out = Key::_9; break;
            case SDLK_COLON: out = Key::Colon; break;
            case SDLK_SEMICOLON: out = Key::Semicolon; break;
            case SDLK_LESS: out = Key::Less; break;
            case SDLK_EQUALS: out = Key::Equals; break;
            case SDLK_GREATER: out = Key::Greater; break;
            case SDLK_QUESTION: out = Key::Question; break;
            case SDLK_AT: out = Key::At; break;
            case SDLK_LEFTBRACKET: out = Key::LeftBracket; break;
            case SDLK_BACKSLASH: out = Key::Backslash; break;
            case SDLK_RIGHTBRACKET: out = Key::RightBracket; break;
            case SDLK_CARET: out = Key::Caret; break;
            case SDLK_UNDERSCORE: out = Key::Underscore;  break;
            case SDLK_BACKQUOTE: out = Key::BackQuote; break;
            case SDLK_a: out = Key::A; break;
            case SDLK_b: out = Key::B; break;
            case SDLK_c: out = Key::C; break;
            case SDLK_d: out = Key::D; break;
            case SDLK_e: out = Key::E; break;
            case SDLK_f: out = Key::F; break;
            case SDLK_g: out = Key::G; break;
            case SDLK_h: out = Key::H; break;
            case SDLK_i: out = Key::I; break;
            case SDLK_j: out = Key::J; break;
            case SDLK_k: out = Key::K; break;
            case SDLK_l: out = Key::L; break;
            case SDLK_m: out = Key::M; break;
            case SDLK_n: out = Key::N; break;
            case SDLK_o: out = Key::O; break;
            case SDLK_p: out = Key::P; break;
            case SDLK_q: out = Key::Q; break;
            case SDLK_r: out = Key::R; break;
            case SDLK_s: out = Key::S; break;
            case SDLK_t: out = Key::T; break;
            case SDLK_u: out = Key::U; break;
            case SDLK_v: out = Key::V; break;
            case SDLK_w: out = Key::W; break;
            case SDLK_x: out = Key::X; break;
            case SDLK_y: out = Key::Y; break;
            case SDLK_z: out = Key::Z; break;
            case SDLK_CAPSLOCK: out = Key::CapsLock; break;
            case SDLK_F1: out = Key::F1; break;
            case SDLK_F2: out = Key::F2; break;
            case SDLK_F3: out = Key::F3; break;
            case SDLK_F4: out = Key::F4; break;
            case SDLK_F5: out = Key::F5; break;
            case SDLK_F6: out = Key::F6; break;
            case SDLK_F7: out = Key::F7; break;
            case SDLK_F8: out = Key::F8; break;
            case SDLK_F9: out = Key::F9; break;
            case SDLK_F10: out = Key::F10; break;
            case SDLK_F11: out = Key::F11; break;
            case SDLK_F12: out = Key::F12; break;
            case SDLK_F13: out = Key::F13; break;
            case SDLK_F14: out = Key::F14; break;
            case SDLK_F15: out = Key::F15; break;
            case SDLK_F16: out = Key::F16; break;
            case SDLK_F17: out = Key::F17; break;
            case SDLK_F18: out = Key::F18; break;
            case SDLK_F19: out = Key::F19; break;
            case SDLK_F20: out = Key::F20; break;
            case SDLK_F21: out = Key::F21; break;
            case SDLK_F22: out = Key::F22; break;
            case SDLK_F23: out = Key::F23; break;
            case SDLK_F24: out = Key::F24; break;
            case SDLK_PRINTSCREEN: out = Key::PrintScreen; break;
            case SDLK_SCROLLLOCK: out = Key::ScrollLock; break;
            case SDLK_PAUSE: out = Key::Pause; break;
            case SDLK_INSERT: out = Key::Insert; break;
            case SDLK_HOME: out = Key::Home; break;
            case SDLK_PAGEUP: out = Key::PageUp; break;
            case SDLK_DELETE: out = Key::Delete; break;
            case SDLK_END: out = Key::End; break;
            case SDLK_PAGEDOWN: out = Key::PageDown; break;
            case SDLK_RIGHT: out = Key::Right; break;
            case SDLK_LEFT: out = Key::Left; break;
            case SDLK_DOWN: out = Key::Down; break;
            case SDLK_UP: out = Key::Up; break;
            case SDLK_NUMLOCKCLEAR: out = Key::NumLock; break;
            case SDLK_KP_DIVIDE: out = Key::KeypadDivide; break;
            case SDLK_KP_MULTIPLY: out = Key::KeypadMultiply; break;
            case SDLK_KP_MINUS: out = Key::KeypadMinus; break;
            case SDLK_KP_PLUS: out = Key::KeypadPlus; break;
            // The keypad's Enter is the Return key: every dialog,
            // text field, and shortcut that answers to one answers
            // to the other.
            case SDLK_KP_ENTER: out = Key::Return; break;
            case SDLK_KP_1: out = Key::Keypad_1; break;
            case SDLK_KP_2: out = Key::Keypad_2; break;
            case SDLK_KP_3: out = Key::Keypad_3; break;
            case SDLK_KP_4: out = Key::Keypad_4; break;
            case SDLK_KP_5: out = Key::Keypad_5; break;
            case SDLK_KP_6: out = Key::Keypad_6; break;
            case SDLK_KP_7: out = Key::Keypad_7; break;
            case SDLK_KP_8: out = Key::Keypad_8; break;
            case SDLK_KP_9: out = Key::Keypad_9; break;
            case SDLK_KP_0: out = Key::Keypad_0; break;
            case SDLK_KP_PERIOD: out = Key::KeypadPeriod; break;
            case SDLK_KP_EQUALS: out = Key::KeypadEquals; break;
            default: break;
            }
            return out;
        }
#elif defined(FTK_SDL3)
        Key fromSDLKey(SDL_Keycode value)
        {
            Key out = Key::Unknown;
            switch (value)
            {
            case SDLK_RETURN: out = Key::Return; break;
            case SDLK_ESCAPE: out = Key::Escape; break;
            case SDLK_BACKSPACE: out = Key::Backspace; break;
            case SDLK_TAB: out = Key::Tab; break;
            case SDLK_SPACE: out = Key::Space; break;
            case SDLK_EXCLAIM: out = Key::Exclaim; break;
            case SDLK_DBLAPOSTROPHE: out = Key::DoubleQuote; break;
            case SDLK_HASH: out = Key::Hash; break;
            case SDLK_PERCENT: out = Key::Percent; break;
            case SDLK_DOLLAR: out = Key::Dollar; break;
            case SDLK_AMPERSAND: out = Key::Ampersand; break;
            case SDLK_APOSTROPHE: out = Key::DoubleQuote; break;
            case SDLK_LEFTPAREN: out = Key::LeftParen; break;
            case SDLK_RIGHTPAREN: out = Key::RightParen; break;
            case SDLK_ASTERISK: out = Key::Asterisk; break;
            case SDLK_PLUS: out = Key::Plus; break;
            case SDLK_COMMA: out = Key::Comma; break;
            case SDLK_MINUS: out = Key::Minus; break;
            case SDLK_PERIOD: out = Key::Period; break;
            case SDLK_SLASH: out = Key::Slash; break;
            case SDLK_0: out = Key::_0; break;
            case SDLK_1: out = Key::_1; break;
            case SDLK_2: out = Key::_2; break;
            case SDLK_3: out = Key::_3; break;
            case SDLK_4: out = Key::_4; break;
            case SDLK_5: out = Key::_5; break;
            case SDLK_6: out = Key::_6; break;
            case SDLK_7: out = Key::_7; break;
            case SDLK_8: out = Key::_8; break;
            case SDLK_9: out = Key::_9; break;
            case SDLK_COLON: out = Key::Colon; break;
            case SDLK_SEMICOLON: out = Key::Semicolon; break;
            case SDLK_LESS: out = Key::Less; break;
            case SDLK_EQUALS: out = Key::Equals; break;
            case SDLK_GREATER: out = Key::Greater; break;
            case SDLK_QUESTION: out = Key::Question; break;
            case SDLK_AT: out = Key::At; break;
            case SDLK_LEFTBRACKET: out = Key::LeftBracket; break;
            case SDLK_BACKSLASH: out = Key::Backslash; break;
            case SDLK_RIGHTBRACKET: out = Key::RightBracket; break;
            case SDLK_CARET: out = Key::Caret; break;
            case SDLK_UNDERSCORE: out = Key::Underscore;  break;
            case SDLK_GRAVE: out = Key::BackQuote; break;
            case SDLK_A: out = Key::A; break;
            case SDLK_B: out = Key::B; break;
            case SDLK_C: out = Key::C; break;
            case SDLK_D: out = Key::D; break;
            case SDLK_E: out = Key::E; break;
            case SDLK_F: out = Key::F; break;
            case SDLK_G: out = Key::G; break;
            case SDLK_H: out = Key::H; break;
            case SDLK_I: out = Key::I; break;
            case SDLK_J: out = Key::J; break;
            case SDLK_K: out = Key::K; break;
            case SDLK_L: out = Key::L; break;
            case SDLK_M: out = Key::M; break;
            case SDLK_N: out = Key::N; break;
            case SDLK_O: out = Key::O; break;
            case SDLK_P: out = Key::P; break;
            case SDLK_Q: out = Key::Q; break;
            case SDLK_R: out = Key::R; break;
            case SDLK_S: out = Key::S; break;
            case SDLK_T: out = Key::T; break;
            case SDLK_U: out = Key::U; break;
            case SDLK_V: out = Key::V; break;
            case SDLK_W: out = Key::W; break;
            case SDLK_X: out = Key::X; break;
            case SDLK_Y: out = Key::Y; break;
            case SDLK_Z: out = Key::Z; break;
            case SDLK_CAPSLOCK: out = Key::CapsLock; break;
            case SDLK_F1: out = Key::F1; break;
            case SDLK_F2: out = Key::F2; break;
            case SDLK_F3: out = Key::F3; break;
            case SDLK_F4: out = Key::F4; break;
            case SDLK_F5: out = Key::F5; break;
            case SDLK_F6: out = Key::F6; break;
            case SDLK_F7: out = Key::F7; break;
            case SDLK_F8: out = Key::F8; break;
            case SDLK_F9: out = Key::F9; break;
            case SDLK_F10: out = Key::F10; break;
            case SDLK_F11: out = Key::F11; break;
            case SDLK_F12: out = Key::F12; break;
            case SDLK_F13: out = Key::F13; break;
            case SDLK_F14: out = Key::F14; break;
            case SDLK_F15: out = Key::F15; break;
            case SDLK_F16: out = Key::F16; break;
            case SDLK_F17: out = Key::F17; break;
            case SDLK_F18: out = Key::F18; break;
            case SDLK_F19: out = Key::F19; break;
            case SDLK_F20: out = Key::F20; break;
            case SDLK_F21: out = Key::F21; break;
            case SDLK_F22: out = Key::F22; break;
            case SDLK_F23: out = Key::F23; break;
            case SDLK_F24: out = Key::F24; break;
            case SDLK_PRINTSCREEN: out = Key::PrintScreen; break;
            case SDLK_SCROLLLOCK: out = Key::ScrollLock; break;
            case SDLK_PAUSE: out = Key::Pause; break;
            case SDLK_INSERT: out = Key::Insert; break;
            case SDLK_HOME: out = Key::Home; break;
            case SDLK_PAGEUP: out = Key::PageUp; break;
            case SDLK_DELETE: out = Key::Delete; break;
            case SDLK_END: out = Key::End; break;
            case SDLK_PAGEDOWN: out = Key::PageDown; break;
            case SDLK_RIGHT: out = Key::Right; break;
            case SDLK_LEFT: out = Key::Left; break;
            case SDLK_DOWN: out = Key::Down; break;
            case SDLK_UP: out = Key::Up; break;
            case SDLK_NUMLOCKCLEAR: out = Key::NumLock; break;
            case SDLK_KP_DIVIDE: out = Key::KeypadDivide; break;
            case SDLK_KP_MULTIPLY: out = Key::KeypadMultiply; break;
            case SDLK_KP_MINUS: out = Key::KeypadMinus; break;
            case SDLK_KP_PLUS: out = Key::KeypadPlus; break;
            // The keypad's Enter is the Return key: every dialog,
            // text field, and shortcut that answers to one answers
            // to the other.
            case SDLK_KP_ENTER: out = Key::Return; break;
            case SDLK_KP_1: out = Key::Keypad_1; break;
            case SDLK_KP_2: out = Key::Keypad_2; break;
            case SDLK_KP_3: out = Key::Keypad_3; break;
            case SDLK_KP_4: out = Key::Keypad_4; break;
            case SDLK_KP_5: out = Key::Keypad_5; break;
            case SDLK_KP_6: out = Key::Keypad_6; break;
            case SDLK_KP_7: out = Key::Keypad_7; break;
            case SDLK_KP_8: out = Key::Keypad_8; break;
            case SDLK_KP_9: out = Key::Keypad_9; break;
            case SDLK_KP_0: out = Key::Keypad_0; break;
            case SDLK_KP_PERIOD: out = Key::KeypadPeriod; break;
            case SDLK_KP_EQUALS: out = Key::KeypadEquals; break;
            default: break;
            }
            return out;
        }
#endif // FTK_SDL2

        int fromSDLKeyModifier(uint16_t value)
        {
            int out = 0;
#if defined(FTK_SDL2)
            if (value & KMOD_SHIFT)
            {
                out |= static_cast<int>(KeyModifier::Shift);
            }
            if (value & KMOD_CTRL)
            {
                out |= static_cast<int>(KeyModifier::Control);
            }
            if (value & KMOD_ALT)
            {
                out |= static_cast<int>(KeyModifier::Alt);
            }
            if (value & KMOD_GUI)
            {
                out |= static_cast<int>(KeyModifier::Super);
            }
#elif defined(FTK_SDL3)
            if (value & SDL_KMOD_SHIFT)
            {
                out |= static_cast<int>(KeyModifier::Shift);
            }
            if (value & SDL_KMOD_CTRL)
            {
                out |= static_cast<int>(KeyModifier::Control);
            }
            if (value & SDL_KMOD_ALT)
            {
                out |= static_cast<int>(KeyModifier::Alt);
            }
            if (value & SDL_KMOD_GUI)
            {
                out |= static_cast<int>(KeyModifier::Super);
            }
#endif // FTK_SDL2
            return out;
        }
    }

    void App::run()
    {
        FTK_P();
        auto t0 = std::chrono::steady_clock::now();

        // Set up a capture run before the visibility check below: begin()
        // makes the application offscreen and then shows the window itself.
        std::shared_ptr<Capture> capture;
        if (p.cmdLine.captureShot->found())
        {
            capture = _createCapture(
                toFileSystem(p.cmdLine.captureManifest->getValue()),
                p.cmdLine.captureShot->getValue(),
                toFileSystem(p.cmdLine.captureOutput->getValue()));
            if (!capture || !capture->begin())
            {
                throw std::runtime_error(Format(
                    "Cannot set up capture: {0}").
                    arg(p.cmdLine.captureShot->getValue()));
            }
        }

        // Make sure one of the windows is visible.
        bool visible = false;
        for (const auto& window : p.windows)
        {
            visible |= window->isVisible(false);
        }
        if (!visible && !p.windows.empty())
        {
            p.windows.front()->show();
        }

        if (p.cmdLine.screenshot->found())
        {
            _screenshotInit(p.cmdLine.screenshot->getValue());
        }
        if (p.cmdLine.widgetDump->found())
        {
            _widgetDumpInit(p.cmdLine.widgetDump->getValue());
        }

#if defined(__EMSCRIPTEN__)
        // The browser owns the loop: it calls back once a frame, and a
        // blocking loop here would hang the tab. The pacing is the
        // browser's as well, so there is no sleep to take. This returns
        // right away, which unwinds main() and its locals, so the
        // application keeps itself alive for the page: there is no
        // quitting a web page from the inside.
        static std::shared_ptr<App> alive;
        alive = std::static_pointer_cast<App>(shared_from_this());
        emscripten_set_main_loop_arg(
            [](void* app)
            {
                // On the desktop an exception out of the loop lands in
                // main(), which reports it. Here there is no main() any
                // more, and an exception out of this callback kills the
                // loop and the page with it -- so it is caught and said.
                try
                {
                    static_cast<App*>(app)->_runIteration();
                }
                catch (const std::exception& e)
                {
                    reportException(static_cast<App*>(app), e.what());
                }
                catch (...)
                {
                    reportException(static_cast<App*>(app), "(unknown)");
                }
            },
            this,
            0,
            EM_FALSE);
#elif defined(__APPLE__) && TARGET_OS_IPHONE
        // The system owns the loop on iOS as well. SDL starts this program
        // from a timer of the main run loop, and a loop that never
        // returned from that timer starved UIKit of its own run loop: with
        // a second screen attached the application's scene never became
        // active, and touches went nowhere. The display link calls back
        // once a frame, SDL's own pump stays out of the way since the run
        // loop now delivers the events itself, and main() returns, which
        // SDL allows for: the application keeps itself alive, as on the
        // web.
        static std::shared_ptr<App> alive;
        alive = std::static_pointer_cast<App>(shared_from_this());
        if (!p.windows.empty())
        {
            if (SDL_Window* sdlWindow = SDL_GetWindowFromID(p.windows.front()->getID()))
            {
                SDL_SetiOSEventPump(false);
                SDL_SetiOSAnimationCallback(
                    sdlWindow,
                    1,
                    [](void* app)
                    {
                        try
                        {
                            // Timed as the desktop loop is: one frame,
                            // from the start of this iteration to the
                            // start of the next.
                            static auto t0 = std::chrono::steady_clock::now();
                            auto self = static_cast<App*>(app);
                            self->_runIteration();
                            const auto t1 = std::chrono::steady_clock::now();
                            self->_p->tickTimes.push_back(
                                std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count());
                            while (self->_p->tickTimes.size() > 10)
                            {
                                self->_p->tickTimes.pop_front();
                            }
                            t0 = t1;
                        }
                        catch (const std::exception& e)
                        {
                            reportException(static_cast<App*>(app), e.what());
                        }
                        catch (...)
                        {
                            reportException(static_cast<App*>(app), "(unknown)");
                        }
                    },
                    this);
            }
        }
#else // __EMSCRIPTEN__
        while (p.running && !p.windows.empty())
        {
            const auto iterationStart = std::chrono::steady_clock::now();
            _runIteration();

            auto t1 = std::chrono::steady_clock::now();
            std::shared_ptr<Window> pacedWindow;
            if (p.isPaced() && _context->isBusy())
            {
                pacedWindow = _pacedWindow();
            }
            if (p.vblankLoop)
            {
                // Until just after the next refresh of any of the
                // displays; at once when it has gone by.
                if (p.vblankWake)
                {
                    // On a watcher's blank where a timer would wake late
                    // (see waitVBlank()), and otherwise at the time.
                    if (*p.vblankWake > t1)
                    {
                        p.vblankWoke = waitVBlank(*p.vblankWake) ? 'S' : 'T';
                    }
                    else
                    {
                        p.vblankWoke = '-';
                    }
                }
                else
                {
                    sleep(timeout, t0, t1);
                }
            }
            else if (pacedWindow)
            {
                // The present waited for the display, and the next
                // iteration is the next refresh's: no sleep. An iteration
                // that did not wait (nothing presented yet, a present that
                // went straight through) sleeps until just after the next
                // refresh instead of going round again at once.
                if (t1 - iterationStart < std::chrono::milliseconds(2))
                {
                    if (auto next = pacedWindow->_nearestRefresh(t1, 0.5))
                    {
                        const auto wake = *next + std::chrono::milliseconds(1);
                        if (wake > t1)
                        {
                            ftk::sleep(std::chrono::duration_cast<std::chrono::microseconds>(wake - t1));
                        }
                    }
                    else
                    {
                        sleep(timeout, t0, t1);
                    }
                }
            }
            else
            {
                sleep(p.active ? timeout : idleTimeout, t0, t1);
            }
            t1 = std::chrono::steady_clock::now();
            const auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0);
            p.tickTimes.push_back(diff.count());
            while (p.tickTimes.size() > 10)
            {
                p.tickTimes.pop_front();
            }
            t0 = t1;

            if (p.cmdLine.exit->found())
            {
                break;
            }
        }

        if (capture && !capture->succeeded())
        {
            throw std::runtime_error(Format(
                "Cannot capture shot: {0}").
                arg(p.cmdLine.captureShot->getValue()));
        }
#endif // __EMSCRIPTEN__
    }

    void App::setPacedWindow(const std::shared_ptr<IWindow>& value)
    {
        _p->pacedWindow = value;
    }

    void App::setFrameTimeSource(const FrameTimeSource& value)
    {
        _p->frameTimeSource = value;
    }

    std::shared_ptr<Window> App::_pacedWindow() const
    {
        FTK_P();
        if (auto window = p.pacedWindow.lock())
        {
            if (window->isVisible(false) && !window->isOffscreen())
            {
                if (auto out = std::dynamic_pointer_cast<Window>(window))
                {
                    return out;
                }
            }
        }
        for (const auto& window : p.windows)
        {
            if (window->isVisible(false) && !window->isOffscreen())
            {
                if (auto out = std::dynamic_pointer_cast<Window>(window))
                {
                    return out;
                }
            }
        }
        return nullptr;
    }

    void App::_runIteration()
    {
        FTK_P();
        p.active = false;
        {
            auto logSystem = _context->getSystem<LogSystem>();
            SDL_Event event;
            p.polling = true;
            // The window a mouse event is for is the one SDL tagged it with,
            // as for the keyboard below. Following the enter and leave
            // events instead lost the pointer between windows: a leave for
            // the window just left can arrive after the enter for the one
            // just entered and cleared it, and a window that is shown makes
            // itself the active one wherever the pointer is. On the web
            // every window shares the one canvas and SDL's mouse focus is
            // not to be trusted, so there the active window still decides.
            const auto mouseWindow = [&]([[maybe_unused]] uint32_t id)
            {
#if !defined(__EMSCRIPTEN__)
                if (auto window = _getWindow(id))
                {
                    p.activeWindow = window;
                    return window;
                }
#endif // __EMSCRIPTEN__
                return p.activeWindow.lock();
            };
            // A finger on a touch screen, at a position normalized to the
            // window, to the recognizer in pixels. The gestures it makes are
            // taken after the events, so that fingers moving together move
            // as one.
            enum class FingerEvent { Down, Motion, Up };
            const auto finger = [&](
                FingerEvent type,
                uint64_t id,
                const V2F& pos,
                uint32_t windowID)
            {
                auto window = p.touchWindow.lock();
                if (!window)
                {
                    window = mouseWindow(windowID);
                    p.touchWindow = window;
                    if (window)
                    {
                        // Past the threshold a gesture is a pan or a pinch.
                        p.touch.setThreshold(12.F * window->getDisplayScale());
                    }
                }
                if (window)
                {
                    const Size2I& size = window->getBufferSize();
                    const V2F posPixels(pos.x * size.w, pos.y * size.h);
                    switch (type)
                    {
                    case FingerEvent::Down:
                        p.touch.fingerDown(id, posPixels);
                        if (p.touch.isMouseBlocked() && p.touchMouseDelay.isHolding())
                        {
                            // The second finger, in time: the first was
                            // never the mouse.
                            p.touchMouseHeld.clear();
                            p.touchMouseDelay.drop();
                        }
                        // A new finger ends a one finger scroll and its
                        // momentum; the second finger of a gesture takes
                        // over from here.
                        p.touchScroll.active = false;
                        p.touchScroll.velocity = V2F();
                        break;
                    case FingerEvent::Motion: p.touch.fingerMove(id, posPixels); break;
                    case FingerEvent::Up: p.touch.fingerUp(id); break;
                    }
                }
            };

            // A mouse event to its window.
            const auto mouseDispatch = [&](const SDL_Event& event)
            {
                switch (event.type)
                {
#if defined(FTK_SDL2)
                case SDL_MOUSEMOTION:
#elif defined(FTK_SDL3)
                case SDL_EVENT_MOUSE_MOTION:
#endif // FTK_SDL2
                    if (auto window = mouseWindow(event.motion.windowID))
                    {
                        const float contentScale = window->getContentScale();
                        const V2I pos(
                            event.motion.x * contentScale,
                            event.motion.y * contentScale);
                        window->_touch(SDL_TOUCH_MOUSEID == event.motion.which);
                        window->_keyModifiers(fromSDLKeyModifier(static_cast<uint16_t>(SDL_GetModState())));
                        window->_cursorPos(pos);
                        p.mousePos[window] = pos;
                        if (p.touchPress.active &&
                            length(V2F(pos.x, pos.y) - p.touchPress.pos) > p.touchPress.threshold)
                        {
                            p.touchPress.moved = true;
                        }
                    }
                    break;

#if defined(FTK_SDL2)
                case SDL_MOUSEBUTTONDOWN:
#elif defined(FTK_SDL3)
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
#endif // FTK_SDL2
                    if (auto window = mouseWindow(event.button.windowID))
                    {
                        p.mouseButtonWindow = window;
                        window->_touch(SDL_TOUCH_MOUSEID == event.button.which);
                        window->_mouseButton(
                            fromSDLMouseButton(event.button.button),
                            true,
                            fromSDLKeyModifier(static_cast<uint16_t>(SDL_GetModState())));
                        if (SDL_TOUCH_MOUSEID == event.button.which &&
                            SDL_BUTTON_LEFT == event.button.button)
                        {
                            const float contentScale = window->getContentScale();
                            p.touchPress.active = true;
                            p.touchPress.moved = false;
                            p.touchPress.longPressed = false;
                            p.touchPress.window = window;
                            p.touchPress.pos = V2F(
                                event.button.x * contentScale,
                                event.button.y * contentScale);
                            p.touchPress.threshold = 12.F * window->getDisplayScale();
                            p.touchPress.time = std::chrono::steady_clock::now();
                        }
                    }
                    break;

#if defined(FTK_SDL2)
                case SDL_MOUSEBUTTONUP:
#elif defined(FTK_SDL3)
                case SDL_EVENT_MOUSE_BUTTON_UP:
#endif // FTK_SDL2
                {
                    // The release goes to the window that saw the press.
                    // The cursor may be somewhere else by now -- on the
                    // web it can be outside the window entirely, which
                    // cleared the active window, and dropping the release
                    // left the button stuck down.
                    auto window = p.mouseButtonWindow.lock();
                    if (!window)
                    {
                        window = mouseWindow(event.button.windowID);
                    }
                    p.mouseButtonWindow.reset();
                    if (window)
                    {
                        window->_touch(SDL_TOUCH_MOUSEID == event.button.which);
                        window->_mouseButton(
                            fromSDLMouseButton(event.button.button),
                            false,
                            fromSDLKeyModifier(static_cast<uint16_t>(SDL_GetModState())));
                    }
                    if (SDL_TOUCH_MOUSEID == event.button.which)
                    {
                        p.touchPress.active = false;
                    }
                    break;
                }
                default: break;
                }
            };

            // The mouse a finger makes is held back until it is clear the
            // finger is not the first of a gesture; see TouchMouseDelay.
            const auto touchMouseSend = [&]()
            {
                auto held = std::move(p.touchMouseHeld);
                p.touchMouseHeld.clear();
                p.touchMouseDelay.sent();
                for (const auto& event : held)
                {
                    mouseDispatch(event);
                }
            };
            // The scroll widget under a point that a swipe would scroll:
            // one that takes scroll events and has more than fits. The
            // timeline's own turns scroll events off and takes the
            // fingers itself.
            const auto touchScrollTarget = [&](
                const std::shared_ptr<IWindow>& window,
                const V2F& pos) -> std::shared_ptr<ScrollWidget>
            {
                std::shared_ptr<ScrollWidget> out;
                const auto widgets = window->_getUnderCursor(
                    IWindow::UnderCursor::Hover,
                    V2I(pos.x, pos.y));
                for (const auto& widget : widgets)
                {
                    if (auto scroll = std::dynamic_pointer_cast<ScrollWidget>(widget))
                    {
                        const ScrollInfo info = scroll->getScrollInfo();
                        if (scroll->areScrollEventsEnabled() &&
                            (info.scrollSize.w > info.viewport.w() ||
                            info.scrollSize.h > info.viewport.h()))
                        {
                            out = scroll;
                            break;
                        }
                    }
                }
                return out;
            };
            const auto touchScrollPan = [&](const V2F& pan)
            {
                if (auto scroll = p.touchScroll.widget.lock())
                {
                    GestureEvent event(
                        V2I(p.touchScroll.pos.x, p.touchScroll.pos.y),
                        pan,
                        1.F);
                    scroll->gestureEvent(event);
                }
            };
            const auto mouse = [&](const SDL_Event& event)
            {
#if defined(FTK_SDL2)
                const bool motion = SDL_MOUSEMOTION == event.type;
                const bool release = SDL_MOUSEBUTTONUP == event.type;
#elif defined(FTK_SDL3)
                const bool motion = SDL_EVENT_MOUSE_MOTION == event.type;
                const bool release = SDL_EVENT_MOUSE_BUTTON_UP == event.type;
#endif // FTK_SDL2
                const bool touchEvent = SDL_TOUCH_MOUSEID ==
                    (motion ? event.motion.which : event.button.which);
                if (touchEvent && p.touchScroll.active)
                {
                    // The finger is scrolling: its movement goes to the
                    // widget, and the speed it lifts at carries on.
                    auto window = mouseWindow(motion ? event.motion.windowID : event.button.windowID);
                    const float contentScale = window ? window->getContentScale() : 1.F;
                    const V2F pos(
                        (motion ? event.motion.x : event.button.x) * contentScale,
                        (motion ? event.motion.y : event.button.y) * contentScale);
                    const auto now = std::chrono::steady_clock::now();
                    const V2F pan = pos - p.touchScroll.pos;
                    const double dt = std::chrono::duration<double>(now - p.touchScroll.time).count();
                    if (dt > 0.0)
                    {
                        const V2F v(pan.x / dt, pan.y / dt);
                        p.touchScroll.velocity = p.touchScroll.velocity * .6F + v * .4F;
                    }
                    p.touchScroll.pos = pos;
                    p.touchScroll.time = now;
                    if (motion)
                    {
                        touchScrollPan(pan);
                    }
                    else if (release)
                    {
                        p.touchScroll.active = false;
                        if (length(p.touchScroll.velocity) < 50.F)
                        {
                            p.touchScroll.velocity = V2F();
                        }
                    }
                    return;
                }
                if (touchEvent && p.touchPress.longPressed)
                {
                    // The long press became the right button; the rest
                    // of the touch is nobody's.
                    if (release)
                    {
                        p.touchPress.active = false;
                        p.touchPress.longPressed = false;
                        p.mouseButtonWindow.reset();
                    }
                    return;
                }
                if (p.touch.isMouseBlocked())
                {
                    // A gesture is under way, which let go of the press
                    // when it started; a long press is not counted from
                    // it either.
                    p.touchPress.active = false;
                    if (release)
                    {
                        p.mouseButtonWindow.reset();
                    }
                    return;
                }
                const bool touch = SDL_TOUCH_MOUSEID ==
                    (motion ? event.motion.which : event.button.which);
                if (touch)
                {
                    auto window = mouseWindow(motion ? event.motion.windowID : event.button.windowID);
                    const float contentScale = window ? window->getContentScale() : 1.F;
                    const V2F pos(
                        (motion ? event.motion.x : event.button.x) * contentScale,
                        (motion ? event.motion.y : event.button.y) * contentScale);
                    if (!p.touchMouseDelay.isHolding() && window)
                    {
                        p.touchMouseDelay.setThreshold(12.F * window->getDisplayScale());
                    }
                    // A finger landing on a widget that takes it at once,
                    // one that draws, is not held back: the stroke starts
                    // where the finger lands, and a second finger cancels
                    // it as it cancels any press. Nor does a long press
                    // there become the right button, which would cancel a
                    // stroke begun slowly.
                    if (!p.touchMouseDelay.isHolding() &&
                        !motion &&
                        !release &&
                        window)
                    {
                        const auto widgets = window->_getUnderCursor(
                            IWindow::UnderCursor::Hover,
                            V2I(pos.x, pos.y));
                        bool immediate = false;
                        for (auto widget = widgets.empty() ? nullptr : widgets.front();
                            widget;
                            widget = widget->getParent())
                        {
                            if (widget->isTouchImmediate())
                            {
                                immediate = true;
                                break;
                            }
                        }
                        if (immediate)
                        {
                            p.touchMouseDelay.pass();
                            mouseDispatch(event);
                            p.touchPress.active = false;
                            return;
                        }
                    }
                    const auto now = std::chrono::steady_clock::now();
                    if (p.touchMouseDelay.event(pos, release, now))
                    {
                        p.touchMouseHeld.push_back(event);
                        if (p.touchMouseDelay.isReady(now))
                        {
                            // A swipe over a scroll widget scrolls it,
                            // and the mouse it would have been is dropped.
                            std::shared_ptr<ScrollWidget> scroll;
                            if (p.touchMouseDelay.hasMoved() && window && !p.touchMouseHeld.empty())
                            {
                                const auto& first = p.touchMouseHeld.front();
                                const V2F start(
                                    first.button.x * contentScale,
                                    first.button.y * contentScale);
                                scroll = touchScrollTarget(window, start);
                                if (scroll)
                                {
                                    p.touchMouseHeld.clear();
                                    p.touchMouseDelay.drop();
                                    p.touchScroll.active = true;
                                    p.touchScroll.widget = scroll;
                                    p.touchScroll.pos = start;
                                    p.touchScroll.velocity = V2F();
                                    p.touchScroll.time = now;
                                    const V2F pan = pos - start;
                                    p.touchScroll.pos = pos;
                                    touchScrollPan(pan);
                                }
                            }
                            if (!scroll)
                            {
                                touchMouseSend();
                            }
                        }
                        return;
                    }
                }
                else if (p.touchMouseDelay.isHolding())
                {
                    // Another mouse: what was held goes first, in order.
                    touchMouseSend();
                }
                mouseDispatch(event);
            };

            while (SDL_PollEvent(&event))
            {
                p.active = true;
                //std::cout << "Event: " << fromSDLEvent(event.type) << std::endl;
                switch (event.type)
                {
#if defined(FTK_SDL2)
                case SDL_DISPLAYEVENT:
#elif defined(FTK_SDL3)
                case SDL_EVENT_DISPLAY_ORIENTATION:
                case SDL_EVENT_DISPLAY_ADDED:
                case SDL_EVENT_DISPLAY_REMOVED:
                case SDL_EVENT_DISPLAY_MOVED:
                case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
                case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
                case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
#endif // FTK_SDL2
                    logSystem->print("ftk::App", "SDL Display Event");
                    _monitorsUpdate();
                    break;

#if defined(FTK_SDL2)
                case SDL_WINDOWEVENT:
                {
                    switch (event.window.event)
                    {
                    case SDL_WINDOWEVENT_SHOWN:
                        //std::cout << "Window event shown" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->_setVisibleFromEvent(true);
                            // Unhiding the application arrives as only this
                            // event -- no expose, and no enter unless the
                            // pointer re-crosses the window -- so this also
                            // does what an expose does: without it the window
                            // comes back stale and no longer the active one,
                            // and input goes nowhere.
                            if (SDL_Window* sdlWindow = SDL_GetWindowFromID(event.window.windowID))
                            {
                                Size2I windowSize;
                                Size2I frameBufferSize;
                                SDL_GetWindowSize(sdlWindow, &windowSize.w, &windowSize.h);
                                SDL_GL_GetDrawableSize(sdlWindow, &frameBufferSize.w, &frameBufferSize.h);
                                window->_setSize(windowSize, frameBufferSize);
                            }
                            window->_cursorEnter(true);
                            p.activeWindow = window;
                        }
                        break;
                    case SDL_WINDOWEVENT_HIDDEN:
                        //std::cout << "Window event hidden" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->_setVisibleFromEvent(false);
                        }
                        break;
                    case SDL_WINDOWEVENT_EXPOSED:
                        //std::cout << "Window event exposed" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            if (SDL_Window* sdlWindow = SDL_GetWindowFromID(event.window.windowID))
                            {
                                Size2I windowSize;
                                Size2I frameBufferSize;
                                SDL_GetWindowSize(sdlWindow, &windowSize.w, &windowSize.h);
                                SDL_GL_GetDrawableSize(sdlWindow, &frameBufferSize.w, &frameBufferSize.h);
                                window->_setSize(windowSize, frameBufferSize);
                            }
                            window->_cursorEnter(true);
                            p.activeWindow = window;
                        }
                        break;
                    case SDL_WINDOWEVENT_SIZE_CHANGED:
                        //std::cout << "Window event size changed" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            if (SDL_Window* sdlWindow = SDL_GetWindowFromID(event.window.windowID))
                            {
                                Size2I windowSize;
                                Size2I frameBufferSize;
                                SDL_GetWindowSize(sdlWindow, &windowSize.w, &windowSize.h);
                                SDL_GL_GetDrawableSize(sdlWindow, &frameBufferSize.w, &frameBufferSize.h);
                                window->_setSize(windowSize, frameBufferSize);
                            }
                            window->_geometryFromEvent();
                        }
                        break;
                    case SDL_WINDOWEVENT_MOVED:
                    case SDL_WINDOWEVENT_MAXIMIZED:
                    case SDL_WINDOWEVENT_RESTORED:
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->_geometryFromEvent(
                                SDL_WINDOWEVENT_MAXIMIZED == event.window.event);
                        }
                        break;
                    case SDL_WINDOWEVENT_ENTER:
                        //std::cout << "Window event enter" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->_cursorEnter(true);
                            p.activeWindow = window;
                        }
                        break;
                    case SDL_WINDOWEVENT_LEAVE:
                        //std::cout << "Window event leave" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->_cursorEnter(false);
#if !defined(__EMSCRIPTEN__)
                            // On the web every window shares the one canvas,
                            // and SDL's mouse focus flips to whichever window
                            // an app created last -- a hidden offscreen GL
                            // window makes every mouse move a leave/enter
                            // pair. A leave cannot mean the cursor left the
                            // page's only canvas, so the active window stays.
                            // Elsewhere only the window leaving stops being
                            // the active one; see mouseWindow above.
                            if (p.activeWindow.lock() == window)
                            {
                                p.activeWindow.reset();
                            }
#endif // __EMSCRIPTEN__
                        }
                        break;
                    case SDL_WINDOWEVENT_CLOSE:
                        //std::cout << "Window event close" << std::endl;
                        if (auto window = _getWindow(event.window.windowID))
                        {
                            window->close();
                        }
                        break;
                    default: break;
                    }
                    break;
                }
#elif defined(FTK_SDL3)
                case SDL_EVENT_WINDOW_SHOWN:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_setVisibleFromEvent(true);
                        // Unhiding the application arrives as only this
                        // event -- no expose, and no enter unless the
                        // pointer re-crosses the window -- so this also
                        // does what an expose does: without it the window
                        // comes back stale and no longer the active one,
                        // and input goes nowhere.
                        if (SDL_Window* sdlWindow = SDL_GetWindowFromID(event.window.windowID))
                        {
                            Size2I windowSize;
                            Size2I frameBufferSize;
                            SDL_GetWindowSize(sdlWindow, &windowSize.w, &windowSize.h);
                            SDL_GetWindowSizeInPixels(sdlWindow, &frameBufferSize.w, &frameBufferSize.h);
                            window->_setSize(windowSize, frameBufferSize);
                        }
                        window->_cursorEnter(true);
                        p.activeWindow = window;
                    }
                    break;
                case SDL_EVENT_WINDOW_HIDDEN:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_setVisibleFromEvent(false);
                    }
                    break;
                case SDL_EVENT_WINDOW_EXPOSED:
                case SDL_EVENT_WINDOW_RESIZED:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        _windowResized(window, event.window.windowID);
                        window->_geometryFromEvent();
                    }
                    break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    // A window dragged to a display of another scale: on
                    // Auto it draws for that display, and the main window's
                    // is the application's (DJV #732). It was read once,
                    // when the window was made.
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        if (!p.windows.empty() && window == p.windows.front())
                        {
                            setDisplayScaleFromWindow(window->getSystemDisplayScale());
                        }
                        window->setDisplayScale(getWindowDisplayScale(*window));
                    }
                    break;
                case SDL_EVENT_WINDOW_MOVED:
                case SDL_EVENT_WINDOW_MAXIMIZED:
                case SDL_EVENT_WINDOW_RESTORED:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_geometryFromEvent(
                            SDL_EVENT_WINDOW_MAXIMIZED == event.type);
                    }
                    break;
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_displayFromEvent(event.window.data1);
                    }
                    break;
                case SDL_EVENT_WINDOW_MOUSE_ENTER:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_cursorEnter(true);
                        p.activeWindow = window;
                    }
                    break;
                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_cursorEnter(false);
                        // Only the window leaving stops being the active
                        // one; see mouseWindow above.
                        if (p.activeWindow.lock() == window)
                        {
                            p.activeWindow.reset();
                        }
                    }
                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->close();
                    }
                    break;
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    if (auto window = _getWindow(event.window.windowID))
                    {
                        window->_fullScreenFromEvent(
                            SDL_EVENT_WINDOW_ENTER_FULLSCREEN == event.type);
                    }
                    break;
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_MOUSEMOTION:
                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP:
#elif defined(FTK_SDL3)
                case SDL_EVENT_MOUSE_MOTION:
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
#endif // FTK_SDL2
                    mouse(event);
                    break;

#if defined(FTK_SDL2)
                case SDL_MOUSEWHEEL:
                    if (auto window = mouseWindow(event.wheel.windowID))
                    {
                        // In wheel detents, not pixels: the consumers count
                        // steps -- a slider tick, a combo box item, a frame
                        // of a scrub -- and a scroll area converts to pixels
                        // with its own display scale. Multiplying by the
                        // content scale here made one detent two of
                        // everything on a high DPI display.
                        window->_scroll(V2F(
                            event.wheel.preciseX,
                            event.wheel.preciseY),
                            fromSDLKeyModifier(static_cast<uint16_t>(SDL_GetModState())));
                    }
                    break;
#elif defined(FTK_SDL3)
                case SDL_EVENT_MOUSE_WHEEL:
                    if (auto window = mouseWindow(event.wheel.windowID))
                    {
                        // In wheel detents, not pixels; see the SDL2 case.
                        window->_scroll(V2F(
                            event.wheel.x,
                            event.wheel.y),
                            fromSDLKeyModifier(static_cast<uint16_t>(SDL_GetModState())));
                    }
                    break;
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_FINGERDOWN:
                case SDL_FINGERMOTION:
                case SDL_FINGERUP:
                    // Only a touch screen: the fingers on a touch pad are
                    // already the mouse and its scrolling.
                    if (SDL_TOUCH_DEVICE_DIRECT == SDL_GetTouchDeviceType(event.tfinger.touchId))
                    {
                        finger(
                            SDL_FINGERDOWN == event.type ? FingerEvent::Down :
                            SDL_FINGERUP == event.type ? FingerEvent::Up :
                            FingerEvent::Motion,
                            static_cast<uint64_t>(event.tfinger.fingerId),
                            V2F(event.tfinger.x, event.tfinger.y),
                            event.tfinger.windowID);
                    }
                    break;
#elif defined(FTK_SDL3)
                // A pen's movements and presses arrive as the mouse's as
                // well (SDL's pen mouse events, left on), so the widgets
                // need nothing new; what the pen adds is how hard it
                // presses and which end is down, kept on the window and
                // stamped on those events. They come before the movement
                // they belong to.
                case SDL_EVENT_PEN_DOWN:
                case SDL_EVENT_PEN_UP:
                    if (auto window = mouseWindow(event.ptouch.windowID))
                    {
                        if (SDL_EVENT_PEN_UP == event.type)
                        {
                            p.penPressure = 1.F;
                        }
                        window->_pen(
                            SDL_EVENT_PEN_DOWN == event.type,
                            p.penPressure,
                            event.ptouch.eraser);
                    }
                    break;
                case SDL_EVENT_PEN_AXIS:
                    if (SDL_PEN_AXIS_PRESSURE == event.paxis.axis)
                    {
                        p.penPressure = std::clamp(event.paxis.value, 0.F, 1.F);
                        if (auto window = mouseWindow(event.paxis.windowID))
                        {
                            window->_pen(
                                (event.paxis.pen_state & SDL_PEN_INPUT_DOWN) != 0,
                                p.penPressure,
                                (event.paxis.pen_state & SDL_PEN_INPUT_ERASER_TIP) != 0);
                        }
                    }
                    break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED:
                    // Only a touch screen; see the SDL2 case.
                    if (SDL_TOUCH_DEVICE_DIRECT == SDL_GetTouchDeviceType(event.tfinger.touchID))
                    {
                        finger(
                            SDL_EVENT_FINGER_DOWN == event.type ? FingerEvent::Down :
                            SDL_EVENT_FINGER_MOTION == event.type ? FingerEvent::Motion :
                            FingerEvent::Up,
                            static_cast<uint64_t>(event.tfinger.fingerID),
                            V2F(event.tfinger.x, event.tfinger.y),
                            event.tfinger.windowID);
                    }
                    break;
#if SDL_VERSION_ATLEAST(3, 4, 0)
                case SDL_EVENT_PINCH_BEGIN:
                case SDL_EVENT_PINCH_UPDATE:
                case SDL_EVENT_PINCH_END:
                    // A touch pad pinch, which has no position of its own:
                    // it zooms around the pointer. The fingers' dragging
                    // stays the scrolling it already is. Not with fingers on
                    // a touch screen, whose pinch the finger events already
                    // make into a gesture about the fingers: a tablet sends
                    // this as well, and taking it zoomed a second time about
                    // a pointer that sits in the corner.
                    if (p.touch.isTouching())
                    {
                        break;
                    }
                    if (auto window = mouseWindow(event.pinch.windowID))
                    {
                        if (SDL_EVENT_PINCH_END == event.type)
                        {
                            window->_gestureEnd();
                        }
                        else
                        {
                            window->_gesture(
                                window->getCursorPos(),
                                V2F(),
                                SDL_EVENT_PINCH_BEGIN == event.type ? 1.F : event.pinch.scale);
                        }
                    }
                    break;
#endif // SDL_VERSION_ATLEAST
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_KEYDOWN:
                    // To the window SDL tagged the event with, which is the
                    // one holding the keyboard. Sending it where the pointer
                    // is instead meant typing went to whatever the mouse was
                    // over, and nowhere at all once it left the window.
                    if (auto window = _getWindow(event.key.windowID))
                    {
                        window->_key(
                            fromSDLKey(event.key.keysym.sym),
                            true,
                            fromSDLKeyModifier(event.key.keysym.mod));
                    }
                    break;
#elif defined(FTK_SDL3)
#if defined(SDL_EVENT_SCREEN_KEYBOARD_SHOWN) || SDL_VERSION_ATLEAST(3, 4, 0)
                case SDL_EVENT_SCREEN_KEYBOARD_SHOWN:
                    for (const auto& window : p.windows)
                    {
                        window->_screenKeyboardShown();
                    }
                    break;
#endif // SDL_EVENT_SCREEN_KEYBOARD_SHOWN
                case SDL_EVENT_KEY_DOWN:
                    // To the window SDL tagged the event with, which is the
                    // one holding the keyboard. Sending it where the pointer
                    // is instead meant typing went to whatever the mouse was
                    // over, and nowhere at all once it left the window.
                    if (auto window = _getWindow(event.key.windowID))
                    {
                        window->_key(
                            fromSDLKey(event.key.key),
                            true,
                            fromSDLKeyModifier(event.key.mod));
                    }
                    break;
#endif // FTK_SDL3

#if defined(FTK_SDL2)
                case SDL_KEYUP:
                    if (auto window = _getWindow(event.key.windowID))
                    {
                        window->_key(
                            fromSDLKey(event.key.keysym.sym),
                            false,
                            fromSDLKeyModifier(event.key.keysym.mod));
                    }
                    break;
#elif defined(FTK_SDL3)
                case SDL_EVENT_KEY_UP:
                    if (auto window = _getWindow(event.key.windowID))
                    {
                        window->_key(
                            fromSDLKey(event.key.key),
                            false,
                            fromSDLKeyModifier(event.key.mod));
                    }
                    break;
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_TEXTINPUT:
                    if (auto window = _getWindow(event.text.windowID))
                    {
                        window->_text(event.text.text);
                    }
                    break;
                case SDL_TEXTEDITING:
                    if (auto window = _getWindow(event.edit.windowID))
                    {
                        window->_textEditing(event.edit.text, event.edit.start);
                    }
                    break;
#if defined(SDL_HINT_IME_SUPPORT_EXTENDED_TEXT)
                case SDL_TEXTEDITING_EXT:
                    // Long compositions arrive here instead, with the
                    // text allocated by SDL.
                    if (auto window = _getWindow(event.editExt.windowID))
                    {
                        window->_textEditing(
                            event.editExt.text ? event.editExt.text : "",
                            event.editExt.start);
                    }
                    SDL_free(event.editExt.text);
                    break;
#endif // SDL_HINT_IME_SUPPORT_EXTENDED_TEXT
#elif defined(FTK_SDL3)
                case SDL_EVENT_TEXT_INPUT:
                    if (auto window = _getWindow(event.text.windowID))
                    {
                        window->_text(event.text.text);
                    }
                    break;
                case SDL_EVENT_TEXT_EDITING:
                    if (auto window = _getWindow(event.edit.windowID))
                    {
                        window->_textEditing(
                            event.edit.text ? event.edit.text : "",
                            event.edit.start);
                    }
                    break;
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_CLIPBOARDUPDATE:
                {
                    const std::string text = SDL_GetClipboardText();
                    _context->getSystem<ClipboardSystem>()->setText(text);
                    break;
                }
#elif defined(FTK_SDL3)
                case SDL_EVENT_CLIPBOARD_UPDATE:
                {
                    const std::string text = SDL_GetClipboardText();
                    _context->getSystem<ClipboardSystem>()->setText(text);
                    break;
                }
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_DROPFILE:
                    p.dropFiles.push_back(event.drop.file);
                    SDL_free(event.drop.file);
                    break;
#elif defined(FTK_SDL3)
                case SDL_EVENT_DROP_FILE:
                    p.dropFiles.push_back(event.drop.data);
                    break;
#endif // FTK_SDL2

#if defined(FTK_SDL2)
                case SDL_DROPBEGIN:
#elif defined(FTK_SDL3)
                case SDL_EVENT_DROP_BEGIN:
#endif // FTK_SDL2
                    p.dropFiles.clear();
                    break;

#if defined(FTK_SDL2)
                case SDL_DROPCOMPLETE:
#elif defined(FTK_SDL3)
                case SDL_EVENT_DROP_COMPLETE:
#endif // FTK_SDL2
                {
                    bool found = false;
                    for (const auto& window : p.windows)
                    {
                        if (window->getID() == event.drop.windowID)
                        {
                            found = true;
                            V2I mousePos;
#if defined(FTK_SDL2)
                            SDL_GetGlobalMouseState(&mousePos.x, &mousePos.y);
#elif defined(FTK_SDL3)
                            V2F mousePosF;
                            SDL_GetGlobalMouseState(&mousePosF.x, &mousePosF.y);
                            mousePos.x = mousePosF.x;
                            mousePos.y = mousePosF.y;
#endif // FTK_SDL2
                            SDL_Window* sdlWindow = SDL_GetWindowFromID(event.drop.windowID);
                            V2I windowPos;
                            SDL_GetWindowPosition(sdlWindow, &windowPos.x, &windowPos.y);
                            const float contentScale = window->getContentScale();
                            const V2I pos(
                                (mousePos.x - windowPos.x) * contentScale,
                                (mousePos.y - windowPos.y) * contentScale);
                            window->_cursorPos(pos);
                            p.mousePos[window] = pos;
                            window->_drop(pos, std::make_shared<DragDropTextData>(p.dropFiles));
                            break;
                        }
                    }
                    if (!found)
                    {
                        // This handles drops on the application icon.
                        if (auto window = p.activeWindow.lock())
                        {
                            window->_drop(V2I(), std::make_shared<DragDropTextData>(p.dropFiles));
                        }
                        else if (!p.windows.empty())
                        {
                            p.windows.front()->_drop(V2I(), std::make_shared<DragDropTextData>(p.dropFiles));
                        }
                    }
                    break;
                }

#if defined(FTK_SDL2)
                case SDL_QUIT:
#elif defined(FTK_SDL3)
                case SDL_EVENT_QUIT:
#endif // FTK_SDL2
                    exit();
                    break;

                default: break;
                }
            }
            p.polling = false;

            // The held mouse, once it has waited long enough.
            const auto now = std::chrono::steady_clock::now();
            if (p.touchMouseDelay.isReady(now))
            {
                touchMouseSend();
            }

            // A one finger scroll keeps moving after the finger lifts,
            // slowing as a list on a touch screen does.
            if (!p.touchScroll.active && length(p.touchScroll.velocity) > 0.F)
            {
                p.active = true;
                const double dt = std::chrono::duration<double>(now - p.touchScroll.time).count();
                p.touchScroll.time = now;
                touchScrollPan(p.touchScroll.velocity * static_cast<float>(dt));
                p.touchScroll.velocity = p.touchScroll.velocity *
                    static_cast<float>(std::exp(-dt / .35));
                if (length(p.touchScroll.velocity) < 20.F || !p.touchScroll.widget.lock())
                {
                    p.touchScroll.velocity = V2F();
                }
            }

            // A finger that rests for long enough is the right button.
            if (p.touchPress.active &&
                !p.touchPress.moved &&
                !p.touchPress.longPressed &&
                now - p.touchPress.time >= std::chrono::milliseconds(500))
            {
                p.touchPress.longPressed = true;
                if (auto window = p.touchPress.window.lock())
                {
                    window->_mouseCancel(true);
                    window->_mouseButton(MouseButton::Right, true, 0);
                    window->_mouseButton(MouseButton::Right, false, 0);
                }
            }

            // The touch gestures, now that every finger has moved.
            if (auto window = p.touchWindow.lock())
            {
                for (const auto& gesture : p.touch.takeGestures())
                {
                    switch (gesture.type)
                    {
                    case TouchGestureType::Begin:
                    case TouchGestureType::Update:
                        window->_gesture(gesture.pos, gesture.pan, gesture.zoom);
                        break;
                    case TouchGestureType::End:
                        window->_gestureEnd();
                        break;
                    }
                }
                if (!p.touch.isMouseBlocked() && !p.touch.isTouching())
                {
                    p.touchWindow.reset();
                }
            }

            tick();
        }
    }

    bool App::isOffscreen() const
    {
        return _p->offscreen;
    }

    void App::setOffscreenDefault(bool value)
    {
        offscreenDefault = value;
    }

    void App::setOffscreen(bool value)
    {
        FTK_P();
        p.offscreen = value;
        for (const auto& window : p.windows)
        {
            window->setOffscreen(value);
        }
    }

    void App::_addWindow(const std::shared_ptr<IWindow>& window)
    {
        FTK_P();
        const auto i = std::find(p.windows.begin(), p.windows.end(), window);
        if (i == p.windows.end())
        {
            window->setDisplayScale(p.displayScale->get());
            window->setTooltipsEnabled(p.tooltipsEnabled->get());
            // A run that exists to write a screenshot has no reason to put a
            // window on screen, and one that is on screen can be clicked or
            // hovered while the shot is being taken.
            window->setOffscreen(p.offscreen);
            p.windows.push_back(window);
        }
    }

    void App::_removeWindow(const std::shared_ptr<IWindow>& window)
    {
        FTK_P();
        const auto i = std::find(p.windows.begin(), p.windows.end(), window);
        if (i != p.windows.end())
        {
            p.windows.erase(i);
        }
        if (const auto j = p.mousePos.find(window); j != p.mousePos.end())
        {
            p.mousePos.erase(j);
        }
    }

    void App::_windowResized(const std::shared_ptr<IWindow>& window, uint32_t id)
    {
        if (SDL_Window* sdlWindow = SDL_GetWindowFromID(id))
        {
            Size2I windowSize;
            Size2I frameBufferSize;
            SDL_GetWindowSize(sdlWindow, &windowSize.w, &windowSize.h);
            SDL_GetWindowSizeInPixels(sdlWindow, &frameBufferSize.w, &frameBufferSize.h);
            window->_setSize(windowSize, frameBufferSize);
        }
    }

#if defined(FTK_SDL3)
    // While a window is being resized macOS and Windows run a modal loop
    // of their own, and the run loop gets no turn until the mouse is
    // released: the window showed its last frame stretched until then.
    // SDL calls an event watch synchronously from inside that loop, so
    // the resized window is laid out and drawn from here. Only that
    // window, and nothing else: this runs from the middle of the event
    // pump the run loop is in, and the event still arrives there
    // afterwards to be handled the ordinary way. Only while the run loop
    // is polling, too -- the modal loop lives inside that call, and a
    // window being made or destroyed sends the same event at a moment
    // it cannot be drawn.
    //
    // Only installed on macOS and Windows. Linux has no modal loop, the
    // run loop draws each resize itself, and on Wayland the second draw
    // this added waited on the compositor every time: resizing crawled.
    void App::_liveResize(uint32_t id)
    {
        FTK_P();
        if (!p.polling || !SDL_IsMainThread())
        {
            return;
        }
        if (auto window = _getWindow(id))
        {
            _windowResized(window, id);
            if (window->isVisible(false))
            {
                window->_update(p.fontSystem, p.iconSystem, p.style);
            }
        }
    }

    bool App::_eventWatch(void* userdata, SDL_Event* event)
    {
        switch (event->type)
        {
        case SDL_EVENT_WINDOW_RESIZED:
            static_cast<App*>(userdata)->_liveResize(event->window.windowID);
            break;
        // The system's word that the application is going away, which
        // comes here rather than through the queue: on a phone or a
        // tablet the application may not run again before it is killed,
        // so what is to be kept is saved now.
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
        case SDL_EVENT_TERMINATING:
            static_cast<App*>(userdata)->_suspend(true);
            break;
        case SDL_EVENT_WILL_ENTER_FOREGROUND:
            static_cast<App*>(userdata)->_suspend(false);
            break;
        default: break;
        }
        return true;
    }

    void App::_suspend(bool value)
    {
        FTK_P();
        if (p.suspended->setIfChanged(value) && value)
        {
            // After the observers, which is when an application has
            // written what it keeps into the settings.
            if (p.settings)
            {
                p.settings->save();
            }
        }
    }
#endif // FTK_SDL3

    std::shared_ptr<IWindow> App::_getWindow(uint32_t id) const
    {
        FTK_P();
        const auto i = std::find_if(
            p.windows.begin(),
            p.windows.end(),
            [id](const std::shared_ptr<IWindow>& window)
            {
                return window->getID() == id;
            });
        return i != p.windows.end() ? *i : nullptr;
    }

    void App::_tickRecursive(
        const std::shared_ptr<IWidget>& widget,
        bool visible,
        bool enabled,
        const TickEvent& event)
    {
        FTK_P();
        const bool parentsVisible = visible && widget->isVisible(false);
        const bool parentsEnabled = enabled && widget->isEnabled(false);
        for (const auto& child : widget->getChildren())
        {
            _tickRecursive(
                child,
                parentsVisible,
                parentsEnabled,
                event);
        }
        FrameLog& frameLog = getFrameLog();
        if (frameLog.enabled)
        {
            const auto start = std::chrono::steady_clock::now();
            widget->tickEvent(visible, enabled, event);
            const double ms = getFrameLogMs(start, std::chrono::steady_clock::now());
            if (ms >= 0.05)
            {
                const std::string& name = widget->getObjectName();
                frameLog.ticks[name.empty() ? "(unnamed)" : name] += ms;
            }
        }
        else
        {
            widget->tickEvent(visible, enabled, event);
        }
    }

    void App::_screenshotInit(const std::string& fileName)
    {
        FTK_P();

        // Driven from a timer inside the event loop, which is what realizes
        // and sizes the window and leaves a readable offscreen buffer behind.
        // The buffer is a frame behind, so the first ticks are let go by.
        p.screenshotTimer = Timer::create(_context);
        p.screenshotTimer->setRepeating(true);
        auto weak = std::weak_ptr<App>(std::dynamic_pointer_cast<App>(shared_from_this()));
        p.screenshotTimer->start(
            std::chrono::milliseconds(100),
            [weak, fileName]
            {
                auto app = weak.lock();
                if (!app)
                    return;
                auto& p2 = *app->_p;
                ++p2.screenshotTicks;
                if (p2.screenshotTicks < 5)
                    return;
                app->writeScreenshot(toFileSystem(fileName));
                app->exit();
            });
    }

    void App::_widgetDumpInit(const std::string& fileName)
    {
        FTK_P();

        // Driven from a timer inside the event loop like the screenshot,
        // which is what realizes and lays out the window; the first ticks
        // are let go by so the layout has settled.
        p.widgetDumpTimer = Timer::create(_context);
        p.widgetDumpTimer->setRepeating(true);
        auto weak = std::weak_ptr<App>(std::dynamic_pointer_cast<App>(shared_from_this()));
        p.widgetDumpTimer->start(
            std::chrono::milliseconds(100),
            [weak, fileName]
            {
                auto app = weak.lock();
                if (!app)
                    return;
                auto& p2 = *app->_p;
                ++p2.widgetDumpTicks;
                if (p2.widgetDumpTicks < 5)
                    return;
                app->writeWidgetDump(toFileSystem(fileName));
                // A screenshot asked for in the same run gets to finish
                // before the exit.
                if (!p2.cmdLine.screenshot->found())
                {
                    app->exit();
                }
            });
    }

    bool App::writeWidgetDump(const std::filesystem::path& path)
    {
        FTK_P();
        auto logSystem = _context->getSystem<LogSystem>();
        if (p.windows.empty())
        {
            logSystem->print("ftk::App", "No window to dump.", LogType::Error);
            return false;
        }
        std::ofstream file(path);
        if (!file)
        {
            logSystem->print(
                "ftk::App",
                Format("Cannot write widget dump to \"{0}\"").arg(fromFileSystem(path)),
                LogType::Error);
            return false;
        }
        file << widgetDump(p.windows.front()).dump(2) << std::endl;
        logSystem->print(
            "ftk::App",
            Format("Wrote widget dump to \"{0}\"").arg(fromFileSystem(path)));
        return true;
    }

    bool App::isCaptureRun() const
    {
        return _p->cmdLine.captureShot->found();
    }

    std::shared_ptr<Capture> App::_createCapture(
        const std::filesystem::path& manifest,
        const std::string& shotId,
        const std::filesystem::path& outputDir)
    {
        return Capture::create(
            _context,
            std::static_pointer_cast<App>(shared_from_this()),
            manifest,
            shotId,
            outputDir);
    }

    bool App::writeScreenshot(const std::filesystem::path& path)
    {
        FTK_P();
        auto logSystem = _context->getSystem<LogSystem>();
        if (p.windows.empty())
        {
            logSystem->print("ftk::App", "No window to capture.", LogType::Error);
            return false;
        }
        auto image = p.windows.front()->screenshot();
        if (!image)
        {
            logSystem->print(
                "ftk::App",
                "Screenshot returned no image, the offscreen buffer was not ready.",
                LogType::Error);
            return false;
        }

        // Blending is done with straight alpha, so a semi-transparent overlay
        // -- a dialog's dimming, say -- leaves that region with alpha < 1 even
        // though its color is the correct darkened result. A window capture is
        // logically opaque; left alone those pixels let whatever the image is
        // shown against come through and the dimming reads inverted.
        if (uint8_t* data = image->getData())
        {
            const Size2I size = image->getSize();
            const size_t bytes = image->getByteCount();
            if (bytes == static_cast<size_t>(size.w) * size.h * 4)
            {
                for (size_t i = 3; i < bytes; i += 4)
                {
                    data[i] = 255;
                }
            }
        }

        auto io = _context->getSystem<ImageIO>();
        auto writer = io->write(path, image->getInfo());
        if (!writer)
        {
            logSystem->print(
                "ftk::App",
                Format("Cannot write screenshot to \"{0}\"").arg(fromFileSystem(path)),
                LogType::Error);
            return false;
        }
        writer->write(image);
        logSystem->print(
            "ftk::App",
            Format("Screenshot written to \"{0}\"").arg(fromFileSystem(path)));
        return true;
    }

    void App::_monitorsUpdate()
    {
        FTK_P();
        std::vector<MonitorInfo> monitors;

#if defined(FTK_SDL2)
        const int displayCount = SDL_GetNumVideoDisplays();
        for (int i = 0; i < displayCount; ++i)
        {
            MonitorInfo monitor;
            monitor.name = SDL_GetDisplayName(i);
            SDL_DisplayMode sdlDisplayMode;
            SDL_GetCurrentDisplayMode(i, &sdlDisplayMode);
            monitor.size.w = sdlDisplayMode.w;
            monitor.size.h = sdlDisplayMode.h;
            monitor.refreshRate = sdlDisplayMode.refresh_rate;
            float dDpi = 0.F;
            SDL_GetDisplayDPI(i, &dDpi, &monitor.dpi.x, &monitor.dpi.y);
            SDL_Rect sdlRect;
            SDL_GetDisplayBounds(i, &sdlRect);
            monitor.bounds = Box2I(sdlRect.x, sdlRect.y, sdlRect.w, sdlRect.h);
            monitors.push_back(monitor);
        }
        p.monitors->setIfChanged(monitors);
#elif defined(FTK_SDL3)
        int sdlDisplayCount = 0;
        if (SDL_DisplayID* sdlDisplays = SDL_GetDisplays(&sdlDisplayCount))
        {
            for (int i = 0; i < sdlDisplayCount; ++i)
            {
                MonitorInfo monitor;
                if (const char* sdlName = SDL_GetDisplayName(sdlDisplays[i]))
                {
                    monitor.name = sdlName;
                }
                if (const SDL_DisplayMode* sdlDisplayMode = SDL_GetCurrentDisplayMode(sdlDisplays[i]))
                {
                    monitor.size.w = sdlDisplayMode->w;
                    monitor.size.h = sdlDisplayMode->h;
                    monitor.refreshRate = sdlDisplayMode->refresh_rate;
                    //! \todo DPI
                    SDL_Rect sdlRect;
                    SDL_GetDisplayBounds(sdlDisplays[i], &sdlRect);
                    monitor.bounds = Box2I(sdlRect.x, sdlRect.y, sdlRect.w, sdlRect.h);
                    monitors.push_back(monitor);
                }
            }
            SDL_free(sdlDisplays);
        }
        p.monitors->setIfChanged(monitors);
#endif // FTK_SDL2

        std::vector<std::string> lines;
        if (!monitors.empty())
        {
            lines.push_back(std::string());
        }
        for (size_t i = 0; i < monitors.size(); ++i)
        {
            lines.push_back(Format("    Monitor: {0}").arg(monitors[i].name));
            lines.push_back(Format("    * Size: {0}").arg(monitors[i].size));
            lines.push_back(Format("    * Refresh rate: {0}").arg(monitors[i].refreshRate));
            lines.push_back(Format("    * DPI: {0}").arg(monitors[i].dpi.x));
            lines.push_back(Format("    * Bounds: {0}").arg(monitors[i].bounds));
        }
        if (!lines.empty())
        {
            auto logSystem = _context->getSystem<LogSystem>();
            logSystem->print(
                "ftk::App",
                join(lines, '\n'));
        }
    }

    void App::_styleUpdate()
    {
        FTK_P();
        std::map<ColorRole, Color4F> colorRoles;
        ColorControls colorControls = p.style->getColorControls();
        switch (p.colorStyle->get())
        {
        case ColorStyle::Dark:
            colorRoles = getDefaultColorRoles();
            colorControls.disabledAlpha = getDefaultColorControls().disabledAlpha;
            break;
        case ColorStyle::Light:
            colorRoles = getLightColorRoles();
            colorControls.disabledAlpha = getLightColorControls().disabledAlpha;
            break;
        default: break;
        }
        p.style->setColorRoles(colorRoles);
        p.style->setColorControls(colorControls);
    }

    void App::_log()
    {
        FTK_P();
        double tickAverage = 0.0;
        if (!p.tickTimes.empty())
        {
            for (auto t : p.tickTimes)
            {
                tickAverage += t;
            }
            tickAverage /= static_cast<double>(p.tickTimes.size());
        }
        auto logSystem = _context->getSystem<LogSystem>();
        logSystem->print("ftk::App", Format("Average tick time: {0}ms").arg(tickAverage));
    }
}
