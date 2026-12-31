// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UITest/FileBrowserTest.h>

#include <ftk/UI/App.h>
#include <ftk/UI/FileBrowserPrivate.h>
#include <ftk/UI/RecentFilesModel.h>
#include <ftk/UI/PushButton.h>
#include <ftk/UI/LineEdit.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/Window.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/Time.h>
#include <ftk/Core/Path.h>

#include <nlohmann/json.hpp>

#include <fstream>
#include <thread>

namespace ftk
{
    namespace ui_test
    {
        FileBrowserTest::FileBrowserTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::ui_test::FileBrowserTest")
        {}

        FileBrowserTest::~FileBrowserTest()
        {}

        std::shared_ptr<FileBrowserTest> FileBrowserTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<FileBrowserTest>(new FileBrowserTest(context));
        }
                
        void FileBrowserTest::run()
        {
            _shortcuts();
            _view();
            _selection();
            _extGroups();
            _widget();
            _dialog();
            _floating();
        }

        void FileBrowserTest::_shortcuts()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                auto model = FileBrowserModel::create(_context);
                auto panel = FileBrowserPanel::create(_context, model, window);
                auto recentFilesModel = RecentFilesModel::create(_context);
                recentFilesModel->addRecent(Path(fromFileSystem(std::filesystem::current_path())));
                panel->setRecentFilesModel(recentFilesModel);
            }
        }

        void FileBrowserTest::_view()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                auto model = FileBrowserModel::create(_context);
                auto view = FileBrowserView::create(_context, FileBrowserMode::Open, model, window);
                auto path = std::filesystem::current_path();
                model->setPath(path);
                model->setPath(path);
                FTK_CHECK(path == model->getPath());
                view->reload();
                FileBrowserOptions options;
                options.dirList.sortReverse = true;
                model->setOptions(options);
                model->setOptions(options);
                FTK_CHECK(options == model->getOptions());
                view->setCallback(
                    [](const std::vector<Path>&)
                    {
                    });

                // Every thumbnail size, since each one changes how large the
                // rows are and what is asked of the thumbnails.
                for (auto thumbnails : getFileBrowserThumbnailsEnums())
                {
                    options.thumbnails = thumbnails;
                    model->setOptions(options);
                    app->tick();
                    FTK_CHECK(thumbnails == model->getOptions().thumbnails);

                    // And survives being written down.
                    nlohmann::json json;
                    to_json(json, options);
                    FileBrowserOptions out;
                    from_json(json, out);
                    FTK_CHECK(options == out);
                }
                options.thumbnails = FileBrowserThumbnails::Medium;
                model->setOptions(options);

                options.dirList.sort = DirListSort::Extension;
                model->setOptions(options);
                app->tick();
                options.dirList.sort = DirListSort::Size;
                model->setOptions(options);
                app->tick();
                options.dirList.sort = DirListSort::Time;
                model->setOptions(options);
                app->tick();
            }
        }

        void FileBrowserTest::_extGroups()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                const std::filesystem::path path =
                    std::filesystem::temp_directory_path() / "ftkFileBrowserExtGroupsTest";
                std::filesystem::remove_all(path);
                std::filesystem::create_directories(path);
                for (const auto& fileName : {
                    "alpha.png",
                    "beta.exr",
                    "gamma.mov",
                    "delta.txt" })
                {
                    std::ofstream(path / fileName);
                }

                auto model = FileBrowserModel::create(_context);
                auto view = FileBrowserView::create(
                    _context, FileBrowserMode::Open, model, window);
                size_t itemCount = 0;
                auto itemCountObserver = Observer<size_t>::create(
                    view->observeItemCount(),
                    [&itemCount](size_t value) { itemCount = value; });
                model->setPath(path);
                view->reload();
                _listed(app, view);
                FTK_CHECK(4 == itemCount);

                model->setExts({ ".exr", ".mov", ".png" });
                model->setExtGroups({
                    { "Images", { ".exr", ".png" } },
                    { "Movies", { ".mov" } } });
                FTK_CHECK(2 == model->getExtGroups().size());

                // A group filters by all of its extensions.
                model->setExtGroup("Images");
                _listed(app, view);
                FTK_CHECK(2 == itemCount);
                model->setExtGroup("Movies");
                _listed(app, view);
                FTK_CHECK(1 == itemCount);

                // A group and a single extension are alternatives.
                model->setExt(".png");
                FTK_CHECK(model->getExtGroup().empty());
                _listed(app, view);
                FTK_CHECK(1 == itemCount);
                model->setExtGroup("Images");
                FTK_CHECK(model->getExt().empty());

                // A group that is gone is not filtered by.
                model->setExtGroups({ { "Movies", { ".mov" } } });
                FTK_CHECK(model->getExtGroup().empty());
                _listed(app, view);
                FTK_CHECK(4 == itemCount);

                // A list of files in place of the directory: in the order
                // given, whatever extension the model has chosen, and
                // searched by the whole path. A file that is not there is
                // still listed.
                model->setExtGroup("Movies");
                FTK_CHECK(!view->hasPaths());
                const std::vector<Path> paths =
                {
                    Path(fromFileSystem(path / "delta.txt")),
                    Path(fromFileSystem(path / "alpha.png")),
                    Path(fromFileSystem(path / "missing.exr")),
                    Path(appendSeparator(fromFileSystem(path)))
                };
                view->setPaths(paths);
                view->setPaths(paths);
                FTK_CHECK(view->hasPaths());
                FTK_CHECK(paths == view->getPaths());
                app->tick();
                FTK_CHECK(4 == itemCount);

                // A directory in the list is handed to the callback.
                {
                    std::vector<Path> opened;
                    view->setCallback(
                        [&opened](const std::vector<Path>& value)
                        {
                            opened = value;
                        });
                    view->takeKeyFocus();
                    view->setCurrent(3);
                    window->keyPress(Key::Return);
                    app->tick();
                    FTK_CHECK(1 == opened.size());
                    if (!opened.empty())
                    {
                        FTK_CHECK(paths[3] == opened.front());
                    }
                    view->setCallback(nullptr);
                }
                window->keyPress(Key::Tab);
                view->takeKeyFocus();
                window->keyPress(Key::Home);
                app->tick();
                FTK_CHECK(1 == view->getSelection().size());
                if (!view->getSelection().empty())
                {
                    FTK_CHECK(paths[0] == view->getSelection().front());
                }
                view->setSearch("ALPHA");
                app->tick();
                FTK_CHECK(1 == itemCount);
                view->setSearch("ftkFileBrowserExtGroupsTest");
                app->tick();
                FTK_CHECK(4 == itemCount);
                view->setSearch(std::string());

                // As tiles the files are side by side, and the left and
                // right arrows move between them.
                window->layout(Size2I(1280, 960));
                app->tick();
                const Box2I listRect0 = view->getRect(0);
                const Box2I listRect1 = view->getRect(1);
                FTK_CHECK(listRect1.min.y > listRect0.min.y);
                FTK_CHECK(listRect1.min.x == listRect0.min.x);
                {
                    FileBrowserOptions tilesOptions = model->getOptions();
                    tilesOptions.layout = FileBrowserLayout::Tiles;
                    model->setOptions(tilesOptions);
                    window->layout(Size2I(1280, 960));
                    app->tick();
                    app->tick();
                    FTK_CHECK(4 == itemCount);
                    const Box2I tileRect0 = view->getRect(0);
                    const Box2I tileRect1 = view->getRect(1);
                    FTK_CHECK(tileRect1.min.y == tileRect0.min.y);
                    FTK_CHECK(tileRect1.min.x > tileRect0.max.x - 1);
                    FTK_CHECK(view->getSizeHint().h >= tileRect0.h());
                    view->takeKeyFocus();
                    view->setCurrent(0);
                    window->keyPress(Key::Right);
                    app->tick();
                    if (!view->getSelection().empty())
                    {
                        FTK_CHECK(paths[1] == view->getSelection().front());
                    }
                    window->keyPress(Key::Left);
                    window->keyPress(Key::Left);
                    app->tick();
                    if (!view->getSelection().empty())
                    {
                        FTK_CHECK(paths[0] == view->getSelection().front());
                    }
                    tilesOptions.layout = FileBrowserLayout::List;
                    model->setOptions(tilesOptions);
                    app->tick();
                }
                FTK_CHECK(FileBrowserLayout::Tiles ==
                    [] {
                        FileBrowserOptions a;
                        a.layout = FileBrowserLayout::Tiles;
                        nlohmann::json json;
                        to_json(json, a);
                        FileBrowserOptions b;
                        from_json(json, b);
                        return b.layout;
                    }());

                view->clearPaths();
                view->clearPaths();
                FTK_CHECK(!view->hasPaths());
                _listed(app, view);
                FTK_CHECK(1 == itemCount);
                model->setExtGroup(std::string());

                std::filesystem::remove_all(path);
            }
        }

        void FileBrowserTest::_selection()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                // A directory of our own, so that what is selected can be
                // counted against what is there.
                const std::filesystem::path path =
                    std::filesystem::temp_directory_path() / "ftkFileBrowserSelectionTest";
                std::filesystem::remove_all(path);
                std::filesystem::create_directories(path);
                // Named rather than numbered: files that differ only by a
                // number are one image sequence to the listing, and would be
                // one thing to select rather than four.
                const std::vector<std::string> fileNames =
                {
                    "alpha.txt",
                    "beta.txt",
                    "gamma.txt",
                    "delta.txt"
                };
                const size_t fileCount = fileNames.size();
                for (const auto& fileName : fileNames)
                {
                    std::ofstream(path / fileName);
                }

                auto model = FileBrowserModel::create(_context);
                auto view = FileBrowserView::create(
                    _context, FileBrowserMode::Open, model, window);
                model->setPath(path);
                view->reload();
                _listed(app, view);

                std::vector<Path> selection;
                view->setSelectCallback(
                    [&selection](const std::vector<Path>& value)
                    {
                        selection = value;
                    });

                FTK_CHECK(!view->isMultiple());
                view->setMultiple(true);
                FTK_CHECK(view->isMultiple());

                // The first one.
                KeyEvent key(Key::Home, 0, V2I());
                view->keyPressEvent(key);
                FTK_CHECK(1 == view->getSelection().size());
                FTK_CHECK(1 == selection.size());

                // Shift extends from it rather than replacing it.
                key = KeyEvent(Key::Down, static_cast<int>(KeyModifier::Shift), V2I());
                view->keyPressEvent(key);
                FTK_CHECK(2 == view->getSelection().size());
                FTK_CHECK(2 == selection.size());

                // And to the end of the listing.
                key = KeyEvent(Key::End, static_cast<int>(KeyModifier::Shift), V2I());
                view->keyPressEvent(key);
                FTK_CHECK(fileCount == view->getSelection().size());

                // Without the shift it is one again.
                key = KeyEvent(Key::Home, 0, V2I());
                view->keyPressEvent(key);
                FTK_CHECK(1 == view->getSelection().size());

                // What was selected while several were allowed cannot be
                // handed to something that takes one.
                key = KeyEvent(Key::End, static_cast<int>(KeyModifier::Shift), V2I());
                view->keyPressEvent(key);
                FTK_CHECK(fileCount == view->getSelection().size());
                view->setMultiple(false);
                FTK_CHECK(1 == view->getSelection().size());

                // A press selects, and a touch gesture that takes the press
                // puts the selection back: the first finger of a pan was
                // not choosing anything.
                {
                    const std::vector<Path> before = view->getSelection();
                    const Box2I& g = view->getGeometry();
                    const V2I row(g.min.x + g.w() / 2, g.min.y + 4);
                    window->drag({ row, row }, 0, false);
                    const std::vector<Path> pressed = view->getSelection();
                    FTK_CHECK(1 == pressed.size());
                    FTK_CHECK(before != pressed);
                    window->gesture(row, V2F(0.F, -20.F));
                    FTK_CHECK(before == view->getSelection());
                    FTK_CHECK(before == selection);
                }

                // And the whole way through the widget: what the view has
                // selected is what the Ok button hands back.
                {
                    auto widget = FileBrowserWidget::create(
                        _context, path, FileBrowserMode::Open, model, window);
                    widget->setMultiple(true);
                    std::vector<Path> accepted;
                    widget->setCallback(
                        [&accepted](const std::vector<Path>& value)
                        {
                            accepted = value;
                        });
                    _listed(app, widget->getView());

                    auto widgetView = widget->getView();
                    KeyEvent k(Key::Home, 0, V2I());
                    widgetView->keyPressEvent(k);
                    k = KeyEvent(Key::End, static_cast<int>(KeyModifier::Shift), V2I());
                    widgetView->keyPressEvent(k);
                    FTK_CHECK(fileCount == widgetView->getSelection().size());

                    _click(widget, "Ok");
                    FTK_CHECK(fileCount == accepted.size());
                }

                // Saving composes the chosen directory and the typed name.
                // The directory arrives without a trailing separator, which
                // once read as a file name that setFileName() replaced --
                // saving to the parent of the directory that was chosen.
                {
                    auto widget = FileBrowserWidget::create(
                        _context, path, FileBrowserMode::Save, model, window);
                    std::vector<Path> accepted;
                    widget->setCallback(
                        [&accepted](const std::vector<Path>& value)
                        {
                            accepted = value;
                        });
                    app->tick();
                    widget->setFileName("playlist.otio");
                    FTK_CHECK("playlist.otio" == widget->getFileName());
                    _click(widget, "Ok");
                    FTK_CHECK(1 == accepted.size());
                    FTK_CHECK(
                        appendSeparator(fromFileSystem(path)) + "playlist.otio" ==
                        accepted.front().getFileName(true));

                    // Return in the name accepts as well, so a name can be
                    // typed and taken without a trip to the "Ok" button.
                    accepted.clear();
                    widget->setFileName("typed.otio");
                    auto edit = _findLineEdit(widget);
                    FTK_CHECK(edit.get());
                    edit->takeKeyFocus();
                    app->tick();
                    KeyEvent k(Key::Return, 0, V2I());
                    edit->keyPressEvent(k);
                    FTK_CHECK(1 == accepted.size());
                    FTK_CHECK(
                        appendSeparator(fromFileSystem(path)) + "typed.otio" ==
                        accepted.front().getFileName(true));
                }

                // Chosen with the mouse rather than the keyboard, which is
                // how it is actually done: shift extends from the last click.
                {
                    auto widget = FileBrowserWidget::create(
                        _context, path, FileBrowserMode::Open, model, window);
                    widget->setMultiple(true);
                    std::vector<Path> accepted;
                    widget->setCallback(
                        [&accepted](const std::vector<Path>& value)
                        {
                            accepted = value;
                        });
                    window->setGeometry(Box2I(0, 0, 1280, 960));
                    _listed(app, widget->getView());

                    auto widgetView = widget->getView();
                    auto pos = [widgetView](int index)
                    {
                        const Box2I r = widgetView->getRect(index);
                        return widgetView->getGeometry().min +
                            V2I(r.min.x + 1, r.min.y + 1);
                    };

                    MouseClickEvent press(MouseButton::Left, 0, pos(0));
                    widgetView->mousePressEvent(press);
                    MouseClickEvent release(MouseButton::Left, 0, pos(0));
                    widgetView->mouseReleaseEvent(release);
                    FTK_CHECK(1 == widgetView->getSelection().size());

                    const int shift = static_cast<int>(KeyModifier::Shift);
                    press = MouseClickEvent(MouseButton::Left, shift, pos(3));
                    widgetView->mousePressEvent(press);
                    release = MouseClickEvent(MouseButton::Left, shift, pos(3));
                    widgetView->mouseReleaseEvent(release);
                    FTK_CHECK(fileCount == widgetView->getSelection().size());

                    _click(widget, "Ok");
                    FTK_CHECK(fileCount == accepted.size());
                }

                // Added to one at a time, and opened with the keyboard: the
                // Ok button is not the only way out of the browser, and the
                // other ways were handing back the current item alone.
                {
                    auto widget = FileBrowserWidget::create(
                        _context, path, FileBrowserMode::Open, model, window);
                    widget->setMultiple(true);
                    std::vector<Path> accepted;
                    widget->setCallback(
                        [&accepted](const std::vector<Path>& value)
                        {
                            accepted = value;
                        });
                    window->setGeometry(Box2I(0, 0, 1280, 960));
                    _listed(app, widget->getView());

                    auto widgetView = widget->getView();
                    auto pos = [widgetView](int index)
                    {
                        const Box2I r = widgetView->getRect(index);
                        return widgetView->getGeometry().min +
                            V2I(r.min.x + 1, r.min.y + 1);
                    };

                    // The command key adds rather than replaces.
                    const int command = static_cast<int>(commandKeyModifier);
                    for (size_t i = 0; i < fileCount; ++i)
                    {
                        MouseClickEvent press(
                            MouseButton::Left, command, pos(static_cast<int>(i)));
                        widgetView->mousePressEvent(press);
                        MouseClickEvent release(
                            MouseButton::Left, command, pos(static_cast<int>(i)));
                        widgetView->mouseReleaseEvent(release);
                    }
                    FTK_CHECK(fileCount == widgetView->getSelection().size());

                    KeyEvent k(Key::Return, 0, V2I());
                    widgetView->keyPressEvent(k);
                    FTK_CHECK(fileCount == accepted.size());

                    // One on its own is still the one opened, whichever it is.
                    accepted.clear();
                    MouseClickEvent press(MouseButton::Left, 0, pos(1));
                    widgetView->mousePressEvent(press);
                    MouseClickEvent release(MouseButton::Left, 0, pos(1));
                    widgetView->mouseReleaseEvent(release);
                    k = KeyEvent(Key::Return, 0, V2I());
                    widgetView->keyPressEvent(k);
                    FTK_CHECK(1 == accepted.size());
                }

                // And the way an application reaches it: through the system,
                // which is where the choice between this browser and the
                // platform's own is made.
                {
                    auto system = _context->getSystem<FileBrowserSystem>();
                    const bool native = system->isNativeFileDialog();
                    system->setNativeFileDialog(false);

                    // Acted on one at a time, and acting reaches back into
                    // the browser: an application that adds the directories
                    // of what it opened is changing the list the browser
                    // that is still up is showing.
                    auto recentDirsModel2 = RecentFilesModel::create(_context);
                    system->setRecentDirsModel(recentDirsModel2);
                    std::vector<Path> opened;
                    FileBrowserOpenOptions openOptions;
                    openOptions.multiple = true;
                    openOptions.path = path;
                    system->open(
                        window,
                        [&opened, recentDirsModel2](const std::vector<Path>& value)
                        {
                            for (const auto& i : value)
                            {
                                opened.push_back(i);
                                recentDirsModel2->addRecent(Path(i.getDir()));
                            }
                        },
                        openOptions);
                    app->tick();

                    auto dialog = _find<FileBrowser>(window);
                    FTK_CHECK(dialog);

                    // No pin here: a dialog that would not close covers what
                    // it was opened from for good.
                    auto dialogWidget = _find<FileBrowserWidget>(dialog);
                    FTK_CHECK(dialogWidget);
                    FTK_CHECK(!dialogWidget->isPinVisible());
                    auto dialogView = std::dynamic_pointer_cast<FileBrowserView>(
                        dialog->getKeyFocus());
                    FTK_CHECK(dialogView);
                    if (dialogView)
                    {
                        _listed(app, dialogView);
                    }
                    KeyEvent k(Key::Home, 0, V2I());
                    dialogView->keyPressEvent(k);
                    k = KeyEvent(Key::End, static_cast<int>(KeyModifier::Shift), V2I());
                    dialogView->keyPressEvent(k);
                    FTK_CHECK(fileCount == dialogView->getSelection().size());

                    _click(dialog, "Ok");
                    FTK_CHECK(fileCount == opened.size());

                    system->setNativeFileDialog(native);
                }

                std::filesystem::remove_all(path);
            }
        }

        void FileBrowserTest::_floating()
        {
            std::vector<std::string> argv;
            argv.push_back("FileBrowserTest");
            auto app = App::create(
                _context,
                argv,
                "FileBrowserTest",
                "File browser test");
            auto window = Window::create(_context, app, "FileBrowserTest");
            window->show();
            app->tick();

            const std::filesystem::path path =
                std::filesystem::temp_directory_path() / "FileBrowserFloating";
            std::filesystem::remove_all(path);
            std::filesystem::create_directory(path);
            {
                std::ofstream os(path / "file.txt");
                os << "file" << std::endl;
            }

            auto system = _context->getSystem<FileBrowserSystem>();
            const bool native = system->isNativeFileDialog();
            const bool floating = system->isFloating();
            system->setNativeFileDialog(false);
            system->setFloating(true);

            std::vector<Path> opened;
            FileBrowserOpenOptions openOptions;
            openOptions.path = path;
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();

            // A window of its own, rather than something covering the one it
            // was opened from: that window is untouched and there is now a
            // second one.
            FTK_CHECK(!_find<FileBrowser>(window));
            FTK_CHECK(2 == app->getWindows().size());
            auto browserWindow = app->getWindows().back();
            FTK_CHECK(browserWindow != window);
            auto widget = _find<FileBrowserWidget>(browserWindow);
            FTK_CHECK(widget);
            FTK_CHECK(!widget->isPinned());

            // The window is no smaller than the browser needs: narrower
            // than the row of controls along the bottom, they were drawn
            // over each other (DJV #1006). The minimum follows the size
            // hint a tick behind when laying the browser out changes it: on
            // a screen too small for the window it opens narrower than it
            // needs, and the scroll bar that shows then adds to its height.
            for (int i = 0; i < 3; ++i)
            {
                app->tick();
            }
            {
                const float contentScale = browserWindow->getContentScale();
                const Size2I& sizeHint = widget->getSizeHint();
                const Size2I minSize = browserWindow->getMinSize();
                _print(Format("Size hint: {0}, content scale: {1}, minimum size: {2}").
                    arg(sizeHint).
                    arg(contentScale).
                    arg(minSize));
                FTK_CHECK(contentScale > 0.F);
                FTK_CHECK(sizeHint.w > 0 && sizeHint.h > 0);
                FTK_CHECK(minSize.w * contentScale >= sizeHint.w);
                FTK_CHECK(minSize.h * contentScale >= sizeHint.h);
            }

            // Choosing reports the file and takes the window away again.
            auto view = widget->getView();
            _listed(app, view);
            KeyEvent k(Key::Home, 0, V2I());
            view->keyPressEvent(k);
            _click(browserWindow, "Ok");
            FTK_CHECK(1 == opened.size());
            app->tick();
            FTK_CHECK(1 == app->getWindows().size());

            // Pinned, choosing reports the file and leaves the browser up,
            // so the next one can be chosen without asking for it again.
            opened.clear();
            system->setPinned(true);
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            browserWindow = app->getWindows().back();
            widget = _find<FileBrowserWidget>(browserWindow);
            FTK_CHECK(widget);
            FTK_CHECK(widget->isPinned());
            // The pin is offered only here: a dialog that would not close
            // would cover what it was opened from for good.
            FTK_CHECK(widget->isPinVisible());
            view = widget->getView();
            _listed(app, view);
            k = KeyEvent(Key::Home, 0, V2I());
            view->keyPressEvent(k);
            _click(browserWindow, "Ok");
            FTK_CHECK(1 == opened.size());
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            system->close();
            app->tick();
            FTK_CHECK(1 == app->getWindows().size());
            system->setPinned(false);

            // Closing it without choosing reports nothing and does the same.
            opened.clear();
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            system->close();
            app->tick();
            FTK_CHECK(opened.empty());
            FTK_CHECK(1 == app->getWindows().size());

            // Escape cancels, on the first press: the list holding the key
            // focus is not a reason to spend one on leaving it.
            opened.clear();
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            browserWindow = app->getWindows().back();
            widget = _find<FileBrowserWidget>(browserWindow);
            FTK_CHECK(widget);
            // Laid out, so that the browser stops being clipped and takes
            // the key focus for the list. Nothing is clipped or unclipped in
            // a window that was never given a size.
            browserWindow->layout(Size2I(1024, 720));
            app->tick();
            FTK_CHECK(widget->getView()->hasKeyFocus());

            // Clicked in the list, which is where the pointer has to be
            // for the presses below, and puts the focus back on the list.
            browserWindow->click(V2I(700, 500));
            app->tick();
            FTK_CHECK(widget->getView()->hasKeyFocus());

            // The mouse put the focus down invisibly, and a focus nobody
            // can see does not eat the key: Escape closes on the first
            // press.
            browserWindow->keyPress(Key::Escape);
            app->tick();
            FTK_CHECK(opened.empty());
            FTK_CHECK(1 == app->getWindows().size());

            // With the keyboard in use the focus shows, and Escape is
            // overloaded: the first press puts the list down -- closing
            // here would leave no way to let go of the focus -- and the
            // second closes.
            // A tick first: the window that just closed is let go of on
            // the tick after, and reopening in the same breath can race
            // its teardown.
            app->tick();
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            browserWindow = app->getWindows().back();
            widget = _find<FileBrowserWidget>(browserWindow);
            FTK_CHECK(widget);
            browserWindow->layout(Size2I(1024, 720));
            app->tick();
            browserWindow->keyPress(Key::Tab, static_cast<int>(KeyModifier::Shift));
            browserWindow->keyPress(Key::Tab);
            app->tick();
            FTK_CHECK(browserWindow->isKeyFocusVisible());
            browserWindow->click(V2I(700, 500));
            app->tick();
            // The click hid the focus again; a step back and forward shows it
            // on the list. Both presses in the same breath: what comes before
            // the list is the side panel, which changes as the drives arrive
            // from their polling thread, so a lone Shift+Tab lands somewhere
            // different from run to run and can be clipped out of the focus
            // before Escape.
            browserWindow->keyPress(Key::Tab, static_cast<int>(KeyModifier::Shift));
            browserWindow->keyPress(Key::Tab);
            app->tick();
            FTK_CHECK(widget->getView()->hasKeyFocus());
            FTK_CHECK(browserWindow->isKeyFocusVisible());
            browserWindow->keyPress(Key::Escape);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            browserWindow->keyPress(Key::Escape);
            app->tick();
            FTK_CHECK(opened.empty());
            FTK_CHECK(1 == app->getWindows().size());

            // Asked for again while it is up, the same browser comes to the
            // front rather than being made anew, which would lose where it
            // was and what it showed; the new request's callback is the one
            // that answers.
            app->tick();
            std::vector<Path> first;
            system->open(
                window,
                [&first](const std::vector<Path>& value)
                {
                    first = value;
                },
                openOptions);
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            const auto reused = app->getWindows().back();
            opened.clear();
            system->open(
                window,
                [&opened](const std::vector<Path>& value)
                {
                    opened = value;
                },
                openOptions);
            app->tick();
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            FTK_CHECK(reused == app->getWindows().back());
            widget = _find<FileBrowserWidget>(reused);
            FTK_CHECK(widget);
            view = widget->getView();
            _listed(app, view);
            k = KeyEvent(Key::Home, 0, V2I());
            view->keyPressEvent(k);
            _click(reused, "Ok");
            FTK_CHECK(first.empty());
            FTK_CHECK(1 == opened.size());
            app->tick();
            app->tick();
            FTK_CHECK(1 == app->getWindows().size());

            // A different kind of request replaces it, and the replacement
            // stays up through the old one being let go of on the next tick.
            system->open(window, [](const std::vector<Path>&) {}, openOptions);
            app->tick();
            const auto replaced = app->getWindows().back();
            FileBrowserOpenOptions dirOptions = openOptions;
            dirOptions.mode = FileBrowserMode::Dir;
            system->open(window, [](const std::vector<Path>&) {}, dirOptions);
            app->tick();
            app->tick();
            FTK_CHECK(2 == app->getWindows().size());
            FTK_CHECK(replaced != app->getWindows().back());
            system->close();
            app->tick();
            app->tick();
            FTK_CHECK(1 == app->getWindows().size());

            // A choice records the directory it was made in, whatever it was
            // for, in the list the browser shows.
            {
                const auto recentDirs = RecentFilesModel::create(_context);
                system->setRecentDirsModel(recentDirs);
                app->tick();
                system->open(window, [](const std::vector<Path>&) {}, openOptions);
                app->tick();
                auto recentWindow = app->getWindows().back();
                auto recentWidget = _find<FileBrowserWidget>(recentWindow);
                FTK_CHECK(recentWidget);
                FTK_CHECK(recentWidget->getRecentFilesModel() == recentDirs);
                auto recentView = recentWidget->getView();
                _listed(app, recentView);
                KeyEvent key(Key::Home, 0, V2I());
                recentView->keyPressEvent(key);
                _click(recentWindow, "Ok");
                app->tick();
                app->tick();
                FTK_CHECK(1 == recentDirs->getRecent().size());
                if (!recentDirs->getRecent().empty())
                {
                    _print(Format("Recent directory: {0}").
                        arg(recentDirs->getRecent().front().get()));
                    FTK_CHECK(recentDirs->getRecent().front().get() ==
                        appendSeparator(fromFileSystem(path)));
                }
                system->setRecentDirsModel(RecentFilesModel::create(_context));
            }

            // A purpose remembers the directory its last choice was made
            // in, apart from the other purposes and from where the browser
            // was last left.
            {
                const std::filesystem::path other = path / "other";
                std::filesystem::create_directories(other);
                {
                    std::ofstream os(other / "other.txt");
                    os << "other" << std::endl;
                }
                const auto choose = [&](const FileBrowserOpenOptions& options)
                {
                    system->open(window, [](const std::vector<Path>&) {}, options);
                    app->tick();
                    auto chooseWindow = app->getWindows().back();
                    auto chooseWidget = _find<FileBrowserWidget>(chooseWindow);
                    FTK_CHECK(chooseWidget);
                    auto chooseView = chooseWidget->getView();
                    _listed(app, chooseView);
                    // The last entry: a file, with the directories first.
                    KeyEvent key(Key::End, 0, V2I());
                    chooseView->keyPressEvent(key);
                    _click(chooseWindow, "Ok");
                    app->tick();
                    app->tick();
                };
                FTK_CHECK(system->getDirs().empty());

                // Without a purpose nothing is remembered.
                choose(openOptions);
                FTK_CHECK(system->getDirs().empty());

                // Each purpose keeps the directory of its own choice.
                FileBrowserOpenOptions a = openOptions;
                a.purpose = "A";
                choose(a);
                FileBrowserOpenOptions b = openOptions;
                b.purpose = "B";
                b.path = other;
                choose(b);
                const auto dirs = system->getDirs();
                for (const auto& i : dirs)
                {
                    _print(Format("Purpose {0}: {1}").
                        arg(i.first).
                        arg(fromFileSystem(i.second)));
                }
                FTK_CHECK(2 == dirs.size());
                const auto equivalent = [](
                    const std::filesystem::path& x,
                    const std::filesystem::path& y)
                {
                    std::error_code ec;
                    return std::filesystem::equivalent(x, y, ec);
                };
                FTK_CHECK(dirs.count("A") && equivalent(dirs.at("A"), path));
                FTK_CHECK(dirs.count("B") && equivalent(dirs.at("B"), other));

                // The browser was left in the other directory; opened for
                // the first purpose with no path, it is back in that one's.
                FTK_CHECK(equivalent(system->getModel()->getPath(), other));
                FileBrowserOpenOptions again;
                again.purpose = "A";
                system->open(window, [](const std::vector<Path>&) {}, again);
                app->tick();
                FTK_CHECK(equivalent(system->getModel()->getPath(), path));
                system->close();
                app->tick();
                app->tick();

                // A path that is given is where it opens, whatever is
                // remembered; and a directory that has gone is not used.
                FileBrowserOpenOptions given;
                given.purpose = "A";
                given.path = other;
                system->open(window, [](const std::vector<Path>&) {}, given);
                app->tick();
                FTK_CHECK(equivalent(system->getModel()->getPath(), other));
                system->close();
                app->tick();
                app->tick();
                system->setDirs({ { "A", path / "gone" } });
                system->open(window, [](const std::vector<Path>&) {}, again);
                app->tick();
                FTK_CHECK(equivalent(system->getModel()->getPath(), other));
                system->close();
                app->tick();
                app->tick();
                system->setDirs({});
            }

            // Closing one that is not open is not an error: an application
            // does this when its own window goes away.
            system->close();
            app->tick();
            FTK_CHECK(1 == app->getWindows().size());

            system->setFloating(floating);
            system->setNativeFileDialog(native);
            std::filesystem::remove_all(path);
        }

        std::shared_ptr<LineEdit> FileBrowserTest::_findLineEdit(
            const std::shared_ptr<IWidget>& widget)
        {
            if (auto edit = std::dynamic_pointer_cast<LineEdit>(widget))
            {
                if (edit->isVisible(false))
                {
                    return edit;
                }
            }
            for (const auto& child : widget->getChildren())
            {
                if (auto edit = _findLineEdit(child))
                {
                    return edit;
                }
            }
            return nullptr;
        }

        void FileBrowserTest::_click(
            const std::shared_ptr<IWidget>& widget,
            const std::string& text)
        {
            if (auto button = std::dynamic_pointer_cast<PushButton>(widget))
            {
                if (text == button->getText())
                {
                    button->click();
                    return;
                }
            }
            for (const auto& child : widget->getChildren())
            {
                _click(child, text);
            }
        }

        void FileBrowserTest::_listed(
            const std::shared_ptr<App>& app,
            const std::shared_ptr<FileBrowserView>& view)
        {
            app->tick();
            while (view->isListing())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                app->tick();
            }
        }

        void FileBrowserTest::_widget()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                auto path = std::filesystem::current_path();
                auto model = FileBrowserModel::create(_context);
                auto fileBrowserWidget = FileBrowserWidget::create(
                    _context,
                    path,
                    FileBrowserMode::Open,
                    model,
                    window);
                FileBrowserOptions options;
                options.dirList.sortReverse = true;
                model->setOptions(options);
                model->setOptions(options);
                FTK_CHECK(options == model->getOptions());
                auto recentFilesModel = RecentFilesModel::create(_context);
                fileBrowserWidget->setRecentFilesModel(recentFilesModel);
                fileBrowserWidget->setCallback(
                    [](const std::vector<Path>&)
                    {
                    });
                fileBrowserWidget->setMultiple(true);
                FTK_CHECK(fileBrowserWidget->isMultiple());
                fileBrowserWidget->setMultiple(false);
                bool cancel = false;
                fileBrowserWidget->setCancelCallback(
                    [&cancel]
                    {
                        cancel = true;
                    });
            }
        }

        void FileBrowserTest::_dialog()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FileBrowserTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FileBrowserTest",
                    "File browser test.");
                auto window = Window::create(_context, app, "FileBrowserTest");
                window->show();
                app->tick();

                auto path = std::filesystem::current_path();
                auto model = FileBrowserModel::create(_context);
                auto fileBrowser = FileBrowser::create(
                    _context,
                    "Open",
                    path,
                    FileBrowserMode::Open,
                    model);
                FileBrowserOptions options;
                options.dirList.sortReverse = true;
                model->setOptions(options);
                FTK_CHECK(model->getOptions() == options);
                auto recentFilesModel = RecentFilesModel::create(_context);
                fileBrowser->setRecentFilesModel(recentFilesModel);
                FTK_CHECK(recentFilesModel == fileBrowser->getRecentFilesModel());
                fileBrowser->setCallback(
                    [](const std::vector<Path>&)
                    {
                    });
                fileBrowser->setMultiple(true);
                FTK_CHECK(fileBrowser->isMultiple());
                fileBrowser->setMultiple(false);
                bool close = false;
                fileBrowser->setCloseCallback(
                    [&close]
                    {
                        close = true;
                    });

                fileBrowser->open(window);
                app->tick();
                FTK_CHECK(fileBrowser->isOpen());
                fileBrowser->close();
                app->tick();
                FTK_CHECK(!fileBrowser->isOpen());
            }
        }
    }
}

