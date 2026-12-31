// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/FileBrowser.h>

#include <ftk/UI/App.h>
#include <ftk/UI/FileBrowserWidgets.h>
#include <ftk/UI/RecentFilesModel.h>
#include <ftk/UI/Window.h>

#include <ftk/Core/Path.h>
#include <ftk/Core/Timer.h>

#if defined(FTK_NFD)
#include <nfd.hpp>
#if defined(_WIN32) && defined(FTK_SDL3)
#include <SDL3/SDL.h>
#endif // _WIN32 && FTK_SDL3
#endif // FTK_NFD
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include "FileBrowserIOSPrivate.h"
#endif // TARGET_OS_IPHONE
#endif // __APPLE__

#include <nlohmann/json.hpp>

#include <sstream>

namespace ftk
{
#if defined(FTK_NFD)
    namespace
    {
        //! The window a native dialog belongs to, so that it opens above
        //! it. On Windows SDL keeps a full screen window that has the focus
        //! above all the others, and a dialog without one opened under it:
        //! the application waited on a dialog nobody could see, and looked
        //! hung. Elsewhere none, as before.
        nfdwindowhandle_t getParentWindow(
            [[maybe_unused]] const std::shared_ptr<IWindow>& window)
        {
            nfdwindowhandle_t out = {};
#if defined(_WIN32) && defined(FTK_SDL3)
            if (window)
            {
                if (SDL_Window* sdlWindow = SDL_GetWindowFromID(window->getID()))
                {
                    if (void* hwnd = SDL_GetPointerProperty(
                        SDL_GetWindowProperties(sdlWindow),
                        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                        nullptr))
                    {
                        out.type = NFD_WINDOW_HANDLE_TYPE_WINDOWS;
                        out.handle = hwnd;
                    }
                }
            }
#endif // _WIN32 && FTK_SDL3
            return out;
        }
    }
#endif // FTK_NFD

    struct FileBrowserSystem::Private
    {
        bool native = true;
        bool floating = false;
        bool pinned = false;
        Size2I windowSize = Size2I(1024, 720);
        std::shared_ptr<FileBrowserModel> model;
        //! The directories chosen in, which is what the recent list shows.
        std::shared_ptr<RecentFilesModel> recentDirsModel;
        //! The directory last chosen from, for each purpose.
        std::map<std::string, std::filesystem::path> dirs;
        std::shared_ptr<IFileBrowserThumbnails> thumbnails;

        std::shared_ptr<FileBrowser> fileBrowser;

        std::shared_ptr<Window> window;
        std::shared_ptr<FileBrowserWidget> widget;
        //! What the browser in the window was opened for, which decides
        //! whether another request can use it as it is.
        FileBrowserMode mode = FileBrowserMode::Open;
        //! The window the browser was opened from, to be given the focus
        //! back when the browser goes.
        std::weak_ptr<IWindow> openedFrom;
        //! Keeps the browser in the same layer as the window it was
        //! opened from. See _openWindow().
        std::shared_ptr<Observer<bool> > floatOnTopObserver;
        //! The window being let go of, and the timer that lets go. See
        //! the close callback in _openWindow().
        std::shared_ptr<Window> closing;
        std::shared_ptr<Timer> closeTimer;

        bool nfdInit = false;
    };

    FileBrowserSystem::FileBrowserSystem(const std::shared_ptr<Context>& context) :
        ISystem(context, "ftk::FileBrowserSystem"),
        _p(new Private)
    {
        FTK_P();

        p.model = FileBrowserModel::create(context);
        p.recentDirsModel = RecentFilesModel::create(context);
        p.closeTimer = Timer::create(context);
#if defined(__APPLE__) && TARGET_OS_IPHONE
        restoreDocumentAccess();
#endif // TARGET_OS_IPHONE
    }

    FileBrowserSystem::~FileBrowserSystem()
    {
        FTK_P();
#if defined(FTK_NFD)
        if (p.nfdInit)
        {
            NFD::Quit();
        }
#endif // FTK_NFD
    }

    std::shared_ptr<FileBrowserSystem> FileBrowserSystem::create(
        const std::shared_ptr<Context>& context)
    {
        return std::shared_ptr<FileBrowserSystem>(new FileBrowserSystem(context));
    }

    void FileBrowserSystem::open(
        const std::shared_ptr<IWindow>& window,
        const std::function<void(const Path&)>& callback,
        const FileBrowserOpenOptions& options)
    {
        // The first of them: a caller that takes one file gets one whatever
        // the options say, rather than silently losing the rest.
        open(
            window,
            [callback](const std::vector<Path>& value)
            {
                if (!value.empty())
                {
                    callback(value.front());
                }
            },
            options);
    }

    void FileBrowserSystem::open(
        const std::shared_ptr<IWindow>& window,
        const std::function<void(const std::vector<Path>&)>& callback,
        const FileBrowserOpenOptions& options)
    {
        FTK_P();
        if (!options.purpose.empty())
        {
            // Opened where a file was last chosen for this purpose, unless
            // the caller says where, and the directory of what is chosen
            // this time kept for the next.
            FileBrowserOpenOptions named = options;
            named.purpose.clear();
            if (named.path.empty())
            {
                const auto i = p.dirs.find(options.purpose);
                std::error_code ec;
                if (i != p.dirs.end() &&
                    std::filesystem::is_directory(i->second, ec))
                {
                    named.path = i->second;
                }
            }
            const std::string purpose = options.purpose;
            const FileBrowserMode mode = options.mode;
            open(
                window,
                [this, callback, purpose, mode](const std::vector<Path>& value)
                {
#if defined(__APPLE__) && TARGET_OS_IPHONE
                    // Saving there is to a temporary file first, which is
                    // not a place to come back to.
                    const bool remember = mode != FileBrowserMode::Save;
#else // TARGET_OS_IPHONE
                    const bool remember = true;
#endif // TARGET_OS_IPHONE
                    if (remember && !value.empty())
                    {
                        const std::string dir = FileBrowserMode::Dir == mode ?
                            value.front().get() :
                            value.front().getDir();
                        if (!dir.empty())
                        {
                            _p->dirs[purpose] = toFileSystem(dir);
                        }
                    }
                    callback(value);
                },
                named);
            return;
        }
        bool native = p.native && !options.builtIn;
#if defined(FTK_NFD) && defined(_WIN32)
        // Not over a full screen window: Windows can show such a window
        // directly rather than through the desktop's compositing, and a
        // native dialog only appears with the window's next present, which
        // does not come while the application waits on the dialog. It
        // stayed out of sight, owned or not, and the application looked
        // hung: always with Vulkan on an RX 580, now and then with OpenGL.
        // The built-in browser is drawn in the window.
        if (native && window && window->isFullScreen())
        {
            native = false;
        }
#endif // FTK_NFD && _WIN32
#if defined(FTK_NFD)
        // Initialized here rather than at startup. On macOS it makes the
        // application object, and SDL only makes an application a regular
        // one -- in the dock and the application switcher -- when it makes
        // that object itself; an application launched from a shell was left
        // an accessory with neither. By the first dialog SDL has made it,
        // and NFD leaves a regular application as it is.
        if (native && !p.nfdInit)
        {
            p.nfdInit = NFD_OKAY == NFD::Init();
            native = p.nfdInit;
        }
        if (native)
        {
            // Build a single native filter group from the extensions. NFD wants
            // a comma-separated spec without leading dots, e.g. "djvr" or
            // "png,jpg".
            std::string spec;
            for (const auto& ext : options.extensions)
            {
                std::string e = ext;
                if (!e.empty() && '.' == e.front())
                {
                    e.erase(0, 1);
                }
                if (e.empty())
                {
                    continue;
                }
                if (!spec.empty())
                {
                    spec += ",";
                }
                spec += e;
            }
            std::vector<nfdu8filteritem_t> filterItems;
            if (!spec.empty())
            {
                filterItems.push_back({ options.extensionsLabel.c_str(), spec.c_str() });
            }
            const nfdu8filteritem_t* filterList = filterItems.empty() ? nullptr : filterItems.data();
            const nfdfiltersize_t filterCount = static_cast<nfdfiltersize_t>(filterItems.size());
            const std::string defaultPathStr = fromFileSystem(options.path);
            const nfdu8char_t* defaultPath = defaultPathStr.empty() ? nullptr : defaultPathStr.c_str();
            const nfdwindowhandle_t parent = getParentWindow(window);

            // Opening more than one is its own call and returns a path set
            // rather than a path, so it is handled apart from the rest.
            if (FileBrowserMode::Open == options.mode && options.multiple)
            {
                const nfdpathset_t* outPaths = nullptr;
                if (NFD_OKAY == NFD::OpenDialogMultiple(
                    outPaths, filterList, filterCount, defaultPath, parent))
                {
                    std::vector<Path> paths;
                    nfdpathsetsize_t count = 0;
                    NFD::PathSet::Count(outPaths, count);
                    for (nfdpathsetsize_t i = 0; i < count; ++i)
                    {
                        nfdu8char_t* outPath = nullptr;
                        if (NFD_OKAY == NFD::PathSet::GetPath(outPaths, i, outPath))
                        {
                            paths.push_back(Path(std::string(outPath)));
                            NFD::PathSet::FreePath(outPath);
                        }
                    }
                    NFD::PathSet::Free(outPaths);
                    if (!paths.empty())
                    {
                        _addRecentDirs(paths, options.mode);
                        callback(paths);
                    }
                }
            }
            else
            {
                nfdu8char_t* outPath = nullptr;
                switch (options.mode)
                {
                case FileBrowserMode::Open:
                    NFD::OpenDialog(outPath, filterList, filterCount, defaultPath, parent);
                    break;
                case FileBrowserMode::Save:
                    NFD::SaveDialog(
                        outPath,
                        filterList,
                        filterCount,
                        defaultPath,
                        options.fileName.empty() ?
                            nullptr :
                            options.fileName.c_str(),
                        parent);
                    break;
                case FileBrowserMode::Dir:
                    NFD::PickFolder(outPath, defaultPath, parent);
                    break;
                default: break;
                }
                if (outPath)
                {
                    const std::vector<Path> paths = { Path(std::string(outPath)) };
                    NFD::FreePath(outPath);
                    _addRecentDirs(paths, options.mode);
                    callback(paths);
                }
            }
        }
#elif defined(__APPLE__) && TARGET_OS_IPHONE
        // The system's document picker, which answers later rather than
        // here: the application runs on under it. Saving is in two steps,
        // since the picker can only move a file that is there: the file
        // is written to the application's own temporary files first, at
        // the path the callback is given, and the picker then moves it to
        // where the user chooses and says where through options.saved.
        if (native && FileBrowserMode::Save == options.mode)
        {
            std::error_code ec;
            const std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
            const std::string name = options.fileName.empty() ? "Untitled" : options.fileName;
            const Path file(fromFileSystem(dir / name));
            std::filesystem::remove(dir / name, ec);
            callback({ file });
            if (std::filesystem::exists(dir / name, ec))
            {
                const auto saved = options.saved;
                exportDocument(
                    file,
                    [saved](const std::vector<Path>& paths)
                    {
                        if (saved)
                        {
                            saved(!paths.empty() ? paths.front() : Path());
                        }
                    },
                    [saved, dir, name]
                    {
                        std::error_code ec;
                        std::filesystem::remove(dir / name, ec);
                        if (saved)
                        {
                            saved(Path());
                        }
                    });
            }
            else if (options.saved)
            {
                options.saved(Path());
            }
            return;
        }
        if (native)
        {
            const FileBrowserMode mode = options.mode;
            openDocumentPicker(
                options,
                [this, callback, mode](const std::vector<Path>& paths)
                {
                    _addRecentDirs(paths, mode);
                    callback(paths);
                });
            return;
        }
        native = false;
#else  // FTK_NFD
        native = false;
#endif  // FTK_NFD
        if (!native)
        {
            if (auto context = _context.lock())
            {
                // A window of its own needs the application to make one. A
                // window that has outlived its application has none, and the
                // dialog is the answer that always works.
                std::shared_ptr<App> app;
                if (p.floating && window)
                {
                    app = window->getApp();
                }
                if (app)
                {
                    p.openedFrom = window;
                    if (_raiseWindow(callback, options))
                    {
                        return;
                    }
                }

                // When a filter is given, use a dedicated model so the shared
                // model (configured elsewhere, e.g. for media) is left untouched.
                std::shared_ptr<FileBrowserModel> model = p.model;
                if (!options.extensions.empty())
                {
                    model = FileBrowserModel::create(context);
                    model->setOptions(p.model->getOptions());
                    // Carry the shared model's location across: a fresh one
                    // starts at the working directory, which is not where the
                    // user was.
                    model->setPath(p.model->getPath());
                    model->setExtsFilter(options.extensions, options.extensionsLabel);
                }

                if (app)
                {
                    _openWindow(context, app, callback, options, model);
                }
                else
                {
                    _openDialog(context, window, callback, options, model);
                }
            }
        }
    }

    void FileBrowserSystem::_openDialog(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWindow>& window,
        const std::function<void(const std::vector<Path>&)>& callback,
        const FileBrowserOpenOptions& options,
        const std::shared_ptr<FileBrowserModel>& model)
    {
        FTK_P();
        p.fileBrowser = FileBrowser::create(
            context,
            options.title,
            options.path,
            options.mode,
            model);
        p.fileBrowser->setTitle(options.title);
        p.fileBrowser->setMultiple(
            FileBrowserMode::Open == options.mode && options.multiple);
        p.fileBrowser->setRecentFilesModel(p.recentDirsModel);
        p.fileBrowser->setFileName(options.fileName);
        p.fileBrowser->open(window);
        const FileBrowserMode mode = options.mode;
        p.fileBrowser->setCallback(
            [this, callback, mode](const std::vector<Path>& value)
            {
                _addRecentDirs(value, mode);
                callback(value);
                _p->fileBrowser->close();
            });
        p.fileBrowser->setCloseCallback(
            [this]
            {
                _p->fileBrowser.reset();
            });
    }

    bool FileBrowserSystem::_raiseWindow(
        const std::function<void(const std::vector<Path>&)>& callback,
        const FileBrowserOpenOptions& options)
    {
        FTK_P();

        // A browser already up for the same kind of request is the one to
        // use: brought to the front, where it is, showing where it was left.
        // Only the mode and the filter are fixed when the browser is made,
        // so those decide; everything else the request asks for is set on
        // it again.
        if (!p.window || !p.widget || options.mode != p.mode)
        {
            return false;
        }
        const auto& model = p.widget->getModel();
        const bool sameFilter = options.extensions.empty() ?
            model == p.model :
            (model != p.model &&
                model->getExtsFilter() == options.extensions &&
                model->getExtsFilterLabel() == options.extensionsLabel);
        if (!sameFilter)
        {
            return false;
        }

        p.window->setTitle(options.title);
        p.widget->setMultiple(
            FileBrowserMode::Open == options.mode && options.multiple);
        p.widget->setFileName(options.fileName);
        _setWindowCallback(callback);
        p.window->raise();
        return true;
    }

    void FileBrowserSystem::_setWindowCallback(
        const std::function<void(const std::vector<Path>&)>& callback)
    {
        FTK_P();
        p.widget->setCallback(
            [this, callback](const std::vector<Path>& value)
            {
                _addRecentDirs(value, _p->mode);
                callback(value);
                // Pinned, the browser stays up for the next one. The caller
                // has already been told about this one, so what it does with
                // the window underneath is its own business.
                if (!_p->pinned)
                {
                    close();
                }
            });
    }

    void FileBrowserSystem::_openWindow(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::function<void(const std::vector<Path>&)>& callback,
        const FileBrowserOpenOptions& options,
        const std::shared_ptr<FileBrowserModel>& model)
    {
        FTK_P();

        // One at a time, the way the dialog is one at a time. Opening the
        // browser again while it is up replaces it rather than leaving two
        // windows answering different callbacks.
        close();

        p.window = Window::create(context, app, options.title, p.windowSize);
        p.mode = options.mode;
        p.widget = FileBrowserWidget::create(
            context,
            options.path,
            options.mode,
            model,
            p.window);
        p.widget->setMultiple(
            FileBrowserMode::Open == options.mode && options.multiple);
        p.widget->setRecentFilesModel(p.recentDirsModel);
        p.widget->setFileName(options.fileName);

        // No smaller than the browser needs: narrower than the row of
        // controls along the bottom, they were drawn over each other
        // (DJV #1006).
        p.window->setMinSizeWidget(p.widget);

        // A browser underneath an always on top window is one that cannot
        // be seen, which is the opposite of what a window of its own is
        // for. Observed rather than read once: the window it was opened
        // from stays usable while the browser is up, so this can be turned
        // on and off underneath it.
        if (auto openedFrom = p.openedFrom.lock())
        {
            p.floatOnTopObserver = Observer<bool>::create(
                openedFrom->observeFloatOnTop(),
                [this](bool value)
                {
                    if (_p->window)
                    {
                        _p->window->setFloatOnTop(value);
                    }
                });
        }

        // Only a window of its own can be pinned, so this is the only place
        // the pin is offered.
        p.widget->setPinVisible(true);
        p.widget->setPinned(p.pinned);
        p.widget->setPinnedCallback(
            [this](bool value)
            {
                _p->pinned = value;
            });

        _setWindowCallback(callback);
        p.widget->setCancelCallback(
            [this]
            {
                close();
            });
        p.window->setCloseCallback(
            [this]
            {
                FTK_P();
                // Asked while there is still a window to ask, so that
                // opening the browser again puts it back the size it was
                // left at.
                p.windowSize = p.window->getSize();

                // Freeing the window here would take the widget whose
                // callback is running down with it, and the OpenGL context
                // with that, from inside that window's own event handling.
                // So it is held until the next tick and let go of there.
                p.floatOnTopObserver.reset();
                p.closing = p.window;
                p.window.reset();
                p.widget.reset();
                p.closeTimer->start(
                    std::chrono::milliseconds(0),
                    [this]
                    {
                        FTK_P();
                        p.closing.reset();
                        // A browser that replaced this one is up by now, and
                        // raising the window it was opened from would put
                        // that in front of it; the new browser keeps the
                        // window to go back to.
                        if (p.window)
                        {
                            return;
                        }
                        // After letting go of it, so that the window being
                        // given the focus is not the one being taken away.
                        // Which window the platform would otherwise pick is
                        // up to it, and it is not always the one asked from.
                        if (auto openedFrom = p.openedFrom.lock())
                        {
                            openedFrom->raise();
                        }
                        p.openedFrom.reset();
                    });
            });
        p.window->show();
    }

    void FileBrowserSystem::close()
    {
        FTK_P();
        if (auto window = p.window)
        {
            // The close callback does the letting go.
            window->close();
        }
    }

    bool FileBrowserSystem::isPinned() const
    {
        return _p->pinned;
    }

    void FileBrowserSystem::setPinned(bool value)
    {
        FTK_P();
        p.pinned = value;
        if (p.widget)
        {
            p.widget->setPinned(value);
        }
    }

    bool FileBrowserSystem::isFloating() const
    {
        return _p->floating;
    }

    void FileBrowserSystem::setFloating(bool value)
    {
        _p->floating = value;
    }

    Size2I FileBrowserSystem::getWindowSize() const
    {
        FTK_P();
        // An open window is the one that knows: it may have been resized
        // since it was created, and the size is not written down until it
        // closes.
        return p.window ? p.window->getSize() : p.windowSize;
    }

    void FileBrowserSystem::setWindowSize(const Size2I& value)
    {
        _p->windowSize = value;
    }

    bool FileBrowserSystem::isNativeFileDialogAvailable() const
    {
#if defined(FTK_NFD)
        return true;
#elif defined(__APPLE__) && TARGET_OS_IPHONE
        return true;
#else  // FTK_NFD
        return false;
#endif  // FTK_NFD
    }

    bool FileBrowserSystem::isNativeFileDialog() const
    {
        return _p->native;
    }

    void FileBrowserSystem::setNativeFileDialog(bool value)
    {
        _p->native = value;
    }

    const std::shared_ptr<FileBrowserModel>& FileBrowserSystem::getModel() const
    {
        return _p->model;
    }

    const std::shared_ptr<RecentFilesModel>& FileBrowserSystem::getRecentDirsModel() const
    {
        return _p->recentDirsModel;
    }

    void FileBrowserSystem::setRecentDirsModel(const std::shared_ptr<RecentFilesModel>& value)
    {
        _p->recentDirsModel = value;
    }

    void FileBrowserSystem::_addRecentDirs(
        const std::vector<Path>& paths,
        FileBrowserMode mode)
    {
        FTK_P();
        if (!p.recentDirsModel)
        {
            return;
        }
        for (const auto& path : paths)
        {
            // The directory the choice was made in: a chosen directory is
            // that directory, anything else is in one. Recorded with its
            // separator, which is how the list tells a directory from a file
            // without asking the file system.
            const std::string dir = FileBrowserMode::Dir == mode ?
                appendSeparator(path.get()) :
                path.getDir();
            if (!dir.empty())
            {
                p.recentDirsModel->addRecent(Path(dir));
            }
        }
    }

    const std::map<std::string, std::filesystem::path>& FileBrowserSystem::getDirs() const
    {
        return _p->dirs;
    }

    void FileBrowserSystem::setDirs(const std::map<std::string, std::filesystem::path>& value)
    {
        _p->dirs = value;
    }

    const std::shared_ptr<IFileBrowserThumbnails>& FileBrowserSystem::getThumbnails() const
    {
        return _p->thumbnails;
    }

    void FileBrowserSystem::setThumbnails(const std::shared_ptr<IFileBrowserThumbnails>& value)
    {
        _p->thumbnails = value;
    }
}
