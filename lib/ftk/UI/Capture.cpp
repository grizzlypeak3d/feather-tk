// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/Capture.h>

#include <ftk/UI/App.h>
#include <ftk/UI/ComboBox.h>
#include <ftk/UI/IButton.h>
#include <ftk/UI/IWindow.h>
#include <ftk/UI/Label.h>
#include <ftk/UI/LineEdit.h>
#include <ftk/UI/ScreenshotTag.h>
#include <ftk/UI/ScrollWidget.h>
#include <ftk/UI/TabBar.h>
#include <ftk/UI/TabWidget.h>
#include <ftk/UI/Tooltip.h>
#include <ftk/Core/Context.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/LogSystem.h>
#include <ftk/Core/ObservableList.h>
#include <ftk/Core/Path.h>
#include <ftk/Core/String.h>
#include <ftk/Core/Timer.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <optional>

namespace ftk
{
    namespace
    {
        // Budgets in ticks of the timer below, which fires on the clock
        // rather than once per drawn frame -- so these are durations, and
        // the machine being fast or slow does not change them.
        const std::chrono::milliseconds tickInterval(30);
        const int settleTicks = 15;     // 450ms to settle before capturing
        const int reloadGraceTicks = 4; // 120ms for a reload to begin
        const int timeoutTicks = 400;   // 12s hard cap waiting for media

        void collect(
            const std::shared_ptr<IWidget>& widget,
            std::vector<std::shared_ptr<IWidget> >& out)
        {
            if (!widget)
                return;
            if (hasScreenshotTag(widget) && widget->isVisible(true))
                out.push_back(widget);
            for (const auto& child : widget->getChildren())
                collect(child, out);
        }

        //! The text a widget is showing, for the kinds that show any. A
        //! tagged widget is often a row or a container rather than the
        //! label itself, so this looks down the tree and joins what it
        //! finds: the point is to make what is on screen readable from the
        //! sidecar instead of by cropping the image and looking at it.
        std::string widgetText(
            const std::shared_ptr<IWidget>& widget,
            bool buttonState = true)
        {
            std::vector<std::string> out;
            // Only what is on screen. A hidden child still has its text,
            // and reporting it would say the capture shows something it
            // does not -- which is the one thing this must not do.
            if (!widget->isVisible(true))
            {
                return std::string();
            }
            if (auto label = std::dynamic_pointer_cast<Label>(widget))
            {
                out.push_back(label->getText());
            }
            else if (auto lineEdit = std::dynamic_pointer_cast<LineEdit>(widget))
            {
                out.push_back(lineEdit->getText());
            }
            else if (auto comboBox = std::dynamic_pointer_cast<ComboBox>(widget))
            {
                const auto& items = comboBox->getItems();
                const int i = comboBox->getCurrentIndex();
                if (i >= 0 && i < static_cast<int>(items.size()))
                {
                    out.push_back(items[i].text);
                }
            }
            else if (auto button = std::dynamic_pointer_cast<IButton>(widget))
            {
                // A button reads as its label plus its state, since the
                // state is usually the thing under test. Most of the tool
                // bar has an icon and no label, and "[unchecked]" on its own
                // says nothing about which button it was, so fall back to
                // the icon name.
                std::string s = button->getText();
                if (s.empty())
                {
                    s = button->getIcon();
                }
                if (buttonState && button->isCheckable())
                {
                    s += button->isChecked() ? " [checked]" : " [unchecked]";
                }
                out.push_back(s);
            }
            else
            {
                for (const auto& child : widget->getChildren())
                {
                    const std::string s = widgetText(child, buttonState);
                    if (!s.empty())
                    {
                        out.push_back(s);
                    }
                }
            }
            out.erase(
                std::remove_if(
                    out.begin(),
                    out.end(),
                    [](const std::string& value) { return value.empty(); }),
                out.end());
            return join(out, " ");
        }

        //! The tab bar with a tab of the given name: a tab widget's, or
        //! one used on its own.
        std::shared_ptr<TabBar> findTabBar(
            const std::shared_ptr<IWidget>& widget,
            const std::string& tab)
        {
            if (auto tabBar = std::dynamic_pointer_cast<TabBar>(widget))
            {
                const auto& tabs = tabBar->getTabs();
                if (std::find(tabs.begin(), tabs.end(), tab) != tabs.end())
                    return tabBar;
            }
            for (const auto& child : widget->getChildren())
            {
                if (auto found = findTabBar(child, tab))
                    return found;
            }
            return nullptr;
        }

        //! Find a tagged widget whether or not it is visible, for the
        //! expectations: "not visible" is something a shot can assert.
        std::shared_ptr<IWidget> findTagged(
            const std::shared_ptr<IWidget>& widget,
            const std::string& tag)
        {
            if (!widget)
                return nullptr;
            if (getScreenshotTag(widget) == tag)
                return widget;
            for (const auto& child : widget->getChildren())
            {
                if (auto found = findTagged(child, tag))
                    return found;
            }
            return nullptr;
        }

        //! What makes a widget as wide as it is: its widest child, and so
        //! on down, with their widths in points.
        std::string widestPath(
            const std::shared_ptr<IWidget>& widget,
            float scale)
        {
            std::string out;
            for (auto i = widget; i;)
            {
                std::shared_ptr<IWidget> widest;
                for (const auto& child : i->getChildren())
                {
                    if (child->isVisible(false) &&
                        (!widest || child->getSizeHint().w > widest->getSizeHint().w))
                    {
                        widest = child;
                    }
                }
                i = widest;
                if (i)
                {
                    out += " > " + i->getObjectName() + " " +
                        std::to_string(static_cast<int>(i->getSizeHint().w / scale));
                    if (i->getChildren().empty())
                    {
                        out += " \"" + widgetText(i, false) + "\"";
                    }
                }
            }
            return out;
        }

        int parseModifiers(const nlohmann::json& step)
        {
            int out = 0;
            if (step.contains("modifier"))
            {
                KeyModifier modifier = KeyModifier::None;
                if (from_string(
                    step.at("modifier").get<std::string>(), modifier))
                {
                    out = static_cast<int>(modifier);
                }
            }
            return out;
        }

        enum class Phase { WaitReady, ApplyRest, Reload, Settle, Done };
    }

    struct Capture::Private
    {
        std::weak_ptr<Context> context;
        std::weak_ptr<App> app;
        std::string appName;
        std::filesystem::path manifest;
        std::string shotId;
        std::filesystem::path outputDir;

        nlohmann::json shot;
        bool expectMedia = false;

        std::shared_ptr<Timer> timer;
        Phase phase = Phase::WaitReady;
        int ticks = 0;
        int settleLeft = settleTicks;
        int settleTicksShot = settleTicks; // per-shot, from the "settle" field
        int reloadGrace = reloadGraceTicks;
        std::vector<nlohmann::json> lateSteps;  // applied after first settle
        size_t lateNext = 0;                   // next late step to apply
        int waitTicks = 0;                     // from the "wait" step
        bool cursorPlaced = false; // a step has moved the cursor; see "key"
        bool done = false;
        bool failed = false;   // a step or expectation failed; see _fail()
        // A step whose tagged widget was scrolled into view, to be applied
        // again once the scroll is laid out; see _aim().
        bool retryStep = false;
        bool retried = false;
        bool success = false;

        // With { "strict": true } an error written to the log fails the
        // shot: a scripted session is then checked for what it does not
        // show as well as for what it does.
        bool strict = false;
        std::vector<std::string> logErrors;
        std::shared_ptr<ListObserver<LogItem> > logObserver;
    };

    void Capture::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::filesystem::path& manifest,
        const std::string& shotId,
        const std::filesystem::path& outputDir)
    {
        FTK_P();
        p.context = context;
        p.app = app;
        p.appName = app->getName();
        p.manifest = manifest;
        p.shotId = shotId;
        p.outputDir = outputDir;
    }

    Capture::Capture() :
        _p(new Private)
    {}

    Capture::~Capture()
    {}

    std::shared_ptr<Capture> Capture::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::filesystem::path& manifest,
        const std::string& shotId,
        const std::filesystem::path& outputDir)
    {
        auto out = std::shared_ptr<Capture>(new Capture);
        out->_init(context, app, manifest, shotId, outputDir);
        return out;
    }

    bool Capture::begin()
    {
        FTK_P();
        auto context = p.context.lock();
        auto app = p.app.lock();
        if (!context || !app)
            return false;

        // Resolve the requested shot from the manifest.
        try
        {
            std::ifstream f(p.manifest);
            if (!f.is_open())
                throw std::runtime_error(Format(
                    "cannot open manifest \"{0}\"").arg(fromFileSystem(p.manifest)));
            nlohmann::json doc;
            f >> doc;
            bool found = false;
            for (const auto& shot : doc.at("shots"))
            {
                if (shot.value("id", std::string()) == p.shotId)
                {
                    p.shot = shot;
                    found = true;
                    break;
                }
            }
            if (!found)
                throw std::runtime_error("shot id not found in manifest");
        }
        catch (const std::exception& e)
        {
            _note(e.what());
            return false;
        }

        // A shot may widen the settle window (in seconds) to let slow async
        // work finish before the capture -- e.g. timeline thumbnails, which
        // stream in after the media is ready. Defaults to settleTicks.
        const double settleSeconds = p.shot.value("settle", 0.0);
        if (settleSeconds > 0.0)
        {
            int ticks = static_cast<int>(
                settleSeconds * 1000.0 / tickInterval.count());
            if (ticks < settleTicks)
                ticks = settleTicks;
            p.settleTicksShot = ticks;
        }

        p.strict = p.shot.value("strict", false);
        p.logObserver = ListObserver<LogItem>::create(
            context->getLogSystem()->observeLogItems(),
            [this](const std::vector<LogItem>& items)
            {
                for (const auto& item : items)
                {
                    if (LogType::Error == item.type)
                    {
                        _p->logErrors.push_back(item.prefix + ": " + item.message);
                    }
                }
            });

        if (app->getWindows().empty())
        {
            _note("no window was created");
            return false;
        }
        auto window = app->getWindows().front();

        // Deterministic presentation. Capture runs should also pass
        // -resetSettings so saved window state can't override this. Dark
        // unless the shot names a style, e.g. { "colorStyle": "Light" }.
        ColorStyle colorStyle = ColorStyle::Dark;
        if (p.shot.contains("colorStyle"))
        {
            from_string(p.shot.at("colorStyle").get<std::string>(), colorStyle);
        }
        app->setColorStyle(colorStyle);
        app->setTooltipsEnabled(false);
        if (p.shot.contains("window"))
        {
            const auto& w = p.shot.at("window");
            if (w.contains("scale"))
                app->setDisplayScale(w.at("scale").get<float>());
            if (w.contains("w") && w.contains("h"))
            {
                // The size is in display-scale units, so a shot lays out
                // the same wherever it runs. SDL sizes a window in points
                // on macOS, where this factor is one, but in pixels on
                // Windows: on a 200% display an unscaled window held half
                // the layout, and the shots' clicks landed on widgets that
                // were not on screen (DJV capture tests at 200% scale).
                const float scale = app->getDisplayScale();
                const float density = window->getPixelDensity();
                const float k = scale > 0.F && density > 0.F ?
                    scale / density : 1.F;
                window->setSize(Size2I(
                    static_cast<int>(w.at("w").get<int>() * k + .5F),
                    static_cast<int>(w.at("h").get<int>() * k + .5F)));
            }
            _setupWindow(w);
        }
        // Nobody is watching a capture run, and a window on screen can be
        // clicked or hovered while the shot is being taken, which puts a
        // highlight or a tooltip into it.
        app->setOffscreen(true);
        window->show();

        // Apply the early setup steps now; the rest of the setup waits
        // until the content is ready (handled in the timer state machine).
        _applyEarly(p.shot.value("setup", nlohmann::json::array()));

        // Arm the capture timer. It fires from inside App::run(), after
        // the window is realized and drawing.
        p.timer = Timer::create(context);
        p.timer->setRepeating(true);
        auto weak = std::weak_ptr<Capture>(shared_from_this());
        p.timer->start(tickInterval, [weak] {
            if (auto self = weak.lock())
                self->_onTick();
        });
        return true;
    }

    bool Capture::succeeded() const
    {
        return _p->success;
    }

    void Capture::_setupWindow(const nlohmann::json&)
    {}

    void Capture::_applyEarly(const nlohmann::json&)
    {}

    bool Capture::_ready() const
    {
        return true;
    }

    bool Capture::_frameReady() const
    {
        return true;
    }

    std::string Capture::_mediaError() const
    {
        return std::string();
    }

    std::string Capture::_waitingFor() const
    {
        return "the shot to become ready";
    }

    bool Capture::_isEarlyStep(const nlohmann::json&) const
    {
        return false;
    }

    bool Capture::_isLateStep(const nlohmann::json& step) const
    {
        // A click, hover, or drag aims at a widget's laid-out geometry, and
        // a key press needs the focused widget to exist. A tab selection
        // searches the widget tree, so it must wait until whatever a
        // preceding step created has been laid out.
        return
            step.contains("click") ||
            step.contains("scroll") ||
            step.contains("drag") ||
            step.contains("hover") ||
            step.contains("press") ||
            step.contains("release") ||
            step.contains("tooltip") ||
            step.contains("expect") ||
            step.contains("key") ||
            step.contains("tab") ||
            step.contains("wait");
    }

    bool Capture::_applyStep(const nlohmann::json& step)
    {
        FTK_P();
        auto app = p.app.lock();
        if (!app)
            return false;
        std::shared_ptr<IWindow> window;
        if (!app->getWindows().empty())
            window = app->getWindows().front();
        if (step.contains("tab"))
        {
            // Select a tab by name, e.g. { "tab": "Movie" }. Searches the
            // window for a tab bar with the given tab name, a tab widget's
            // or one on its own.
            // Deferred to the late phase so the tool from a preceding step
            // has been created (see _applyRest).
            const std::string name = step.at("tab").get<std::string>();
            std::shared_ptr<TabBar> tabBar;
            if (window)
            {
                tabBar = findTabBar(window, name);
            }
            if (tabBar)
            {
                // Through a click on the tab's button, the way a person
                // selects it, so that whatever the application does when
                // a tab is chosen happens too: selecting it directly only
                // shows the page. The direct way is the fallback, for a tab
                // bar that is not laid out.
                std::shared_ptr<IButton> button;
                std::function<void(const std::shared_ptr<IWidget>&)> find =
                    [&find, &button, &name](const std::shared_ptr<IWidget>& widget)
                    {
                        if (button)
                            return;
                        if (auto i = std::dynamic_pointer_cast<IButton>(widget);
                            i && i->getText() == name)
                        {
                            button = i;
                            return;
                        }
                        for (const auto& child : widget->getChildren())
                        {
                            find(child);
                        }
                    };
                find(tabBar);
                const Box2I g = button ? button->getGeometry() : Box2I();
                if (button && button->isVisible(true) && g.isValid())
                {
                    window->click(V2I(g.x() + g.w() / 2, g.y() + g.h() / 2));
                }
                else
                {
                    // Through the tab widget when there is one, which
                    // shows the page as well.
                    const auto& tabs = tabBar->getTabs();
                    const int index = std::find(tabs.begin(), tabs.end(), name) - tabs.begin();
                    std::shared_ptr<TabWidget> tabWidget;
                    for (auto parent = tabBar->getParent(); parent && !tabWidget;
                        parent = parent->getParent())
                    {
                        tabWidget = std::dynamic_pointer_cast<TabWidget>(parent);
                    }
                    if (tabWidget)
                    {
                        tabWidget->setCurrent(index);
                    }
                    else
                    {
                        tabBar->setCurrent(index);
                    }
                }
            }
            else
            {
                _fail(Format("tab not found: \"{0}\"").arg(name));
            }
        }
        else if (step.contains("wait"))
        {
            // Hold this many seconds before the next step, for the things
            // that happen outside the app -- a render adding frames to a
            // sequence the shot is about to reload. e.g. { "wait": 2.0 }.
            // The wait spends the shot's overall timeout budget.
            p.waitTicks = static_cast<int>(
                step.at("wait").get<double>() * 1000.0 /
                tickInterval.count());
        }
        else if (step.contains("scroll"))
        {
            // Scroll the mouse wheel over a tagged widget or a window
            // position, aimed the way "click" is aimed. e.g.
            // { "scroll": "MainWindow.Viewport", "delta": [0, 1] },
            // { "scroll": [160, 90], "delta": [0, -1], "modifier":
            // "Control" }. Deferred by _applyRest like "click".
            const auto& v = step.at("scroll");
            const int modifiers = parseModifiers(step);
            V2F delta(0.F, 1.F);
            if (step.contains("delta") &&
                step.at("delta").is_array() &&
                step.at("delta").size() >= 2)
            {
                delta.x = step.at("delta")[0].get<float>();
                delta.y = step.at("delta")[1].get<float>();
            }
            const std::optional<V2I> pos = _aim("scroll", v);
            if (pos.has_value() && window)
            {
                window->scroll(pos.value(), delta, modifiers);
            }
        }
        else if (step.contains("click"))
        {
            // Click on the widget with a screenshot tag, or at a window
            // position in framebuffer pixels -- on a display with a scale
            // of two the numbers are twice the requested window size, so
            // the tag form is preferred where a tag exists. The button
            // defaults to the left, e.g.
            // { "click": "Files.CompareMode" },
            // { "click": "MainWindow.Viewport", "button": "Right" },
            // { "click": [160, 90], "modifier": "Ctrl" }. This goes through
            // the window the way a real click does -- including the mouse
            // bindings, so an action needs the modifier it is bound to.
            // { "click": "Files.Thumbnail", "count": 2 } double clicks:
            // the clicks follow each other at once, inside any widget's
            // double click time. Deferred by _applyRest so the widget
            // under it is laid out.
            const auto& v = step.at("click");
            const int modifiers = parseModifiers(step);
            MouseButton button = MouseButton::Left;
            if (step.contains("button"))
            {
                from_string(
                    step.at("button").get<std::string>(), button);
            }
            const int count = std::max(1, step.value("count", 1));
            const std::optional<V2I> pos = _aim("click", v);
            if (pos.has_value() && window)
            {
                for (int i = 0; i < count; ++i)
                {
                    window->click(pos.value(), button, modifiers);
                }
            }
        }
        else if (step.contains("press") || step.contains("release"))
        {
            // Press a button and leave it held, or release it, aimed the
            // way "click" is aimed. Between the two, "hover" steps move
            // the pressed widget as a drag -- so this is how a drag is
            // captured while it is in progress, which "drag" cannot show.
            // e.g. { "press": "Playback.FrameShuttle" },
            // { "hover": [400, 500] }, { "release": [400, 500] }.
            // Deferred by _applyRest like "click".
            const bool press = step.contains("press");
            const auto& v = step.at(press ? "press" : "release");
            const int modifiers = parseModifiers(step);
            MouseButton button = MouseButton::Left;
            if (step.contains("button"))
            {
                from_string(
                    step.at("button").get<std::string>(), button);
            }
            const std::optional<V2I> pos = _aim(press ? "press" : "release", v);
            if (pos.has_value() && window)
            {
                if (press)
                {
                    window->press(pos.value(), button, modifiers);
                }
                else
                {
                    window->release(pos.value(), button, modifiers);
                }
            }
        }
        else if (step.contains("tooltip"))
        {
            // Hover and wait for the tooltip, aimed the way "click" is
            // aimed, e.g. { "tooltip": "Review.Pen" }. Tooltips are off
            // for a capture (see begin()), so this turns them on, and
            // holds the next step and the capture until the tooltip
            // timeout has passed.
            const auto& v = step.at("tooltip");
            const std::optional<V2I> pos = _aim("tooltip", v);
            if (pos.has_value() && window)
            {
                app->setTooltipsEnabled(true);
                window->hover(pos.value());
                p.waitTicks = static_cast<int>(
                    (tooltipTimeout.count() + 200) / tickInterval.count());
            }
        }
        else if (step.contains("expect"))
        {
            // Assert the state of a tagged widget; a mismatch fails the
            // shot. Deferred like "click" so the widget is laid out and
            // the step before this one has taken effect.
            _expect(step);
        }
        else if (step.contains("hover"))
        {
            // Move the cursor without pressing, aimed the way "click"
            // is aimed, for what only shows on hover -- the status
            // bar's menu hints, say. Deferred by _applyRest like
            // "click", e.g.
            // { "hover": "Files.CompareMode" },
            // { "hover": [160, 90] }.
            const auto& v = step.at("hover");
            const std::optional<V2I> pos = _aim("hover", v);
            if (pos.has_value() && window)
            {
                window->hover(pos.value());
            }
        }
        else if (step.contains("drag"))
        {
            // Press at the first point, move through the rest, release --
            // the window's drag helper, aimed the way "click" is aimed.
            // Each entry is a screenshot tag, whose widget's center is
            // used, or a position in framebuffer pixels, e.g.
            // { "drag": ["Files.Thumbnail", [160, 300]] },
            // { "drag": [[100, 50], [100, 250]], "modifier": "Ctrl" }.
            // "hold" is a key pressed after the button, held through the
            // moves: { "drag": [...], "hold": "Shift" }.
            // Deferred by _applyRest like "click".
            const auto& v = step.at("drag");
            const int modifiers = parseModifiers(step);
            int holdModifiers = 0;
            if (step.contains("hold"))
            {
                KeyModifier hold = KeyModifier::None;
                if (from_string(step.at("hold").get<std::string>(), hold))
                {
                    holdModifiers = static_cast<int>(hold);
                }
            }
            std::vector<V2I> path;
            bool pathOK = v.is_array() && window;
            if (pathOK)
            {
                for (const auto& entry : v)
                {
                    const std::optional<V2I> pos = _aim("drag", entry);
                    if (pos.has_value())
                    {
                        path.push_back(pos.value());
                    }
                    else
                    {
                        pathOK = false;
                    }
                }
            }
            if (pathOK && path.size() < 2)
            {
                _fail("drag: needs at least two points");
            }
            else if (pathOK)
            {
                window->drag(path, modifiers, true, holdModifiers);
            }
        }
        else if (step.contains("text"))
        {
            // Type text, the way typing does after the key events:
            // letters reach a widget as text input, not as key
            // presses. e.g. { "text": "-0.50" }. Deferred like "click",
            // so the field it lands in is laid out and focused.
            if (window)
            {
                window->text(step.at("text").get<std::string>());
            }
        }
        else if (step.contains("key"))
        {
            // Press and release a key through the window's dispatch,
            // e.g. { "key": "Escape" }, { "key": "M", "modifier":
            // "Shift" }. Deferred like "click" so the focused widget
            // exists.
            Key key = Key::Unknown;
            if (from_string(step.at("key").get<std::string>(), key) &&
                Key::Unknown != key)
            {
                if (window)
                {
                    // A key goes to the focused widget, failing that to
                    // the widgets under the cursor. A capture's cursor
                    // starts at the window's origin, where the menu bar
                    // takes the arrow keys; a user's cursor is somewhere
                    // in the window, so put it at the center unless a
                    // step has placed it.
                    if (!p.cursorPlaced)
                    {
                        const Box2I g = window->getGeometry();
                        window->hover(V2I(g.x() + g.w() / 2, g.y() + g.h() / 2));
                        p.cursorPlaced = true;
                    }
                    window->keyPress(key, parseModifiers(step));
                }
            }
            else
            {
                _fail(
                    "key: unknown key \"" +
                    step.at("key").get<std::string>() + "\"");
            }
        }
        else
        {
            return false;
        }
        return true;
    }

    std::shared_ptr<Context> Capture::_getContext() const
    {
        return _p->context.lock();
    }

    std::shared_ptr<App> Capture::_getApp() const
    {
        return _p->app.lock();
    }

    const std::string& Capture::_getShotId() const
    {
        return _p->shotId;
    }

    const nlohmann::json& Capture::_getShot() const
    {
        return _p->shot;
    }

    void Capture::_setExpectMedia(bool value)
    {
        _p->expectMedia = value;
    }

    void Capture::_addLateStep(const nlohmann::json& step)
    {
        _p->lateSteps.push_back(step);
    }

    void Capture::_note(const std::string& msg) const
    {
        FTK_P();
        std::cerr << p.appName << " capture [" << p.shotId << "]: " <<
            msg << std::endl;
    }

    void Capture::_fail(const std::string& msg)
    {
        _note(msg);
        _p->failed = true;
    }

    void Capture::_noteLogErrors()
    {
        FTK_P();
        // Pick up what was logged this tick as well.
        if (auto context = p.context.lock())
        {
            context->getLogSystem()->tick();
        }
        for (const auto& error : p.logErrors)
        {
            _note("logged error: " + error);
        }
    }

    std::optional<V2I> Capture::_aim(
        const std::string& verb,
        const nlohmann::json& v)
    {
        // A position in framebuffer pixels depends on the display scale,
        // so a shot that must run the same everywhere aims by tag: the
        // widget's center, or [tag, fx, fy], a point at those fractions
        // of its geometry -- a third of the way across the viewport, say.
        std::optional<V2I> out;
        std::string tag;
        V2F fraction(.5F, .5F);
        if (v.is_array() && v.size() >= 2 && v[0].is_number())
        {
            out = V2I(v[0].get<int>(), v[1].get<int>());
        }
        else if (v.is_array() && v.size() >= 3 && v[0].is_string())
        {
            tag = v[0].get<std::string>();
            fraction = V2F(v[1].get<float>(), v[2].get<float>());
        }
        else if (v.is_string())
        {
            tag = v.get<std::string>();
        }
        else
        {
            _fail(verb + ": not a tag or a position: " + v.dump());
        }
        if (!tag.empty())
        {
            std::shared_ptr<IWindow> window;
            if (auto app = _p->app.lock())
            {
                if (!app->getWindows().empty())
                    window = app->getWindows().front();
            }
            std::vector<std::shared_ptr<IWidget> > tagged;
            collect(window, tagged);
            for (const auto& w : tagged)
            {
                if (getScreenshotTag(w) == tag)
                {
                    const Box2I g = w->getGeometry();
                    out = V2I(
                        g.x() + static_cast<int>(g.w() * fraction.x),
                        g.y() + static_cast<int>(g.h() * fraction.y));

                    // A widget scrolled out of its scroll area is still
                    // visible to the widget tree, and a click at its place
                    // lands on whatever is drawn there: a button at the
                    // bottom of a tool panel was missed on a platform whose
                    // panel came out taller. Scrolled into view, and the
                    // step applied again once that is laid out.
                    std::shared_ptr<ScrollWidget> scroll;
                    for (auto parent = w->getParent(); parent && !scroll; parent = parent->getParent())
                    {
                        scroll = std::dynamic_pointer_cast<ScrollWidget>(parent);
                    }
                    if (scroll && scroll->getWidget())
                    {
                        const Box2I view = scroll->getGeometry();
                        const V2I& pos = out.value();
                        const bool inView =
                            pos.x >= view.min.x && pos.x <= view.max.x &&
                            pos.y >= view.min.y && pos.y <= view.max.y;
                        if (!inView)
                        {
                            if (_p->retried)
                            {
                                _fail(verb + ": \"" + tag + "\" is out of view");
                            }
                            else
                            {
                                scroll->scrollTo(move(g, -scroll->getWidget()->getGeometry().min));
                                _p->retryStep = true;
                            }
                            return std::nullopt;
                        }
                    }
                    break;
                }
            }
            if (!out.has_value())
            {
                _fail(verb + ": no visible widget tagged \"" + tag + "\"");
            }
        }
        if (out.has_value())
        {
            _p->cursorPlaced = true;
        }
        return out;
    }

    void Capture::_expect(const nlohmann::json& step)
    {
        // { "expect": "Review.Pen", "checked": true } -- a checkable
        // button's state; "enabled" and "visible" are any widget's; "text"
        // is what the widget shows, exactly (a label's or a line edit's
        // text, a combo box's current item, a button's label or icon, or
        // for a container what its children show joined with spaces);
        // "contains" matches a part of it. Several may be given at once.
        // "maxWidth" is the most the widget may ask for, in points: how
        // narrow it can be made.
        // A tag with no widget at all counts as not visible, since the
        // widget a tool creates on demand does not exist before the tool
        // is opened; any other expectation of it fails.
        const auto& v = step.at("expect");
        if (!v.is_string())
        {
            _fail("expect: not a tag: " + v.dump());
            return;
        }
        const std::string tag = v.get<std::string>();
        std::shared_ptr<IWidget> widget;
        if (auto app = _p->app.lock())
        {
            if (!app->getWindows().empty())
                widget = findTagged(app->getWindows().front(), tag);
        }
        const std::string prefix = "expect " + tag + ": ";
        if (step.contains("visible"))
        {
            const bool expected = step.at("visible").get<bool>();
            const bool actual = widget && widget->isVisible(true);
            if (expected != actual)
            {
                _fail(prefix + (actual ? "visible" : "not visible"));
            }
        }
        bool checked = false;
        for (const auto& key : { "checked", "enabled", "text", "contains", "maxWidth" })
        {
            checked = checked || step.contains(key);
        }
        if (!checked)
        {
            return;
        }
        if (!widget)
        {
            _fail(prefix + "no widget with that tag");
            return;
        }
        if (step.contains("checked"))
        {
            const bool expected = step.at("checked").get<bool>();
            if (auto button = std::dynamic_pointer_cast<IButton>(widget))
            {
                if (button->isChecked() != expected)
                {
                    _fail(prefix + (button->isChecked() ? "checked" : "not checked"));
                }
            }
            else
            {
                _fail(prefix + "not a button");
            }
        }
        if (step.contains("enabled"))
        {
            const bool expected = step.at("enabled").get<bool>();
            const bool actual = widget->isEnabled(true);
            if (expected != actual)
            {
                _fail(prefix + (actual ? "enabled" : "not enabled"));
            }
        }
        if (step.contains("maxWidth"))
        {
            const auto window = widget->getWindow();
            const float scale = window ? window->getDisplayScale() : 1.F;
            const int expected = step.at("maxWidth").get<int>();
            const int actual = std::ceil(widget->getSizeHint().w / scale);
            if (actual > expected)
            {
                _fail(
                    prefix + std::to_string(actual) + " points wide, more than " +
                    std::to_string(expected) + ":" + widestPath(widget, scale));
            }
        }
        if (step.contains("text") || step.contains("contains"))
        {
            const std::string actual = widgetText(widget, false);
            if (step.contains("text") &&
                actual != step.at("text").get<std::string>())
            {
                _fail(prefix + "text is \"" + actual + "\"");
            }
            if (step.contains("contains") &&
                actual.find(step.at("contains").get<std::string>()) ==
                    std::string::npos)
            {
                _fail(prefix + "text is \"" + actual + "\"");
            }
        }
    }

    void Capture::_onTick()
    {
        FTK_P();
        if (p.done)
            return;
        ++p.ticks;
        // The budget grows with the steps a shot has, each of which is
        // given a settle: a long scripted session is not a slow one.
        if (p.ticks > timeoutTicks + (p.settleTicksShot - settleTicks) +
            static_cast<int>(p.lateSteps.size()) * p.settleTicksShot)
        {
            _note(Format("timed out waiting for {0}").
                arg(p.expectMedia ?
                    _waitingFor() :
                    std::string("the shot to become ready")));
            _noteLogErrors();
            _finish(false);
            return;
        }

        switch (p.phase)
        {
        case Phase::WaitReady:
            if (!p.expectMedia || _ready())
            {
                p.phase = Phase::ApplyRest;
            }
            else
            {
                const std::string error = _mediaError();
                if (!error.empty())
                {
                    _note(Format("cannot read the media: {0}").
                        arg(error));
                    _noteLogErrors();
                    _finish(false);
                    return;
                }
            }
            break;
        case Phase::ApplyRest:
            _applyRest(p.shot.value("setup", nlohmann::json::array()));
            p.phase = Phase::Reload;
            p.reloadGrace = reloadGraceTicks;
            break;
        case Phase::Reload:
            // Setup steps that change the content (A/B, compare) make it
            // reload. Give the reload a moment to begin, then wait until
            // the content is ready again before settling.
            if (p.reloadGrace > 0)
                --p.reloadGrace;
            else if (!p.expectMedia || (_ready() && _frameReady()))
            {
                p.phase = Phase::Settle;
                p.settleLeft = p.settleTicksShot;
            }
            break;
        case Phase::Settle:
            if (--p.settleLeft <= 0)
            {
                if (p.lateNext < p.lateSteps.size())
                {
                    // The window is now sized and laid out; apply the
                    // deferred steps one per settle rather than in one go,
                    // so each one is drawn before the next runs. A step that
                    // reads the rendered image needs the step before it to
                    // have reached the screen first -- and a shot that reads
                    // and then changes the image is testing what happens
                    // when the image changes underneath the reader, which
                    // cannot happen if both land in the same frame.
                    //
                    // Copied because applying a step can append another.
                    const nlohmann::json step = p.lateSteps[p.lateNext++];
                    if (!_applyStep(step))
                    {
                        _fail("unknown step: " + step.dump());
                    }
                    // Once more after a scroll into view; see _aim().
                    if (p.retryStep)
                    {
                        p.lateSteps.insert(p.lateSteps.begin() + p.lateNext, step);
                        p.retryStep = false;
                        p.retried = true;
                    }
                    else
                    {
                        p.retried = false;
                    }
                    p.settleLeft = std::max(p.settleTicksShot, p.waitTicks);
                    p.waitTicks = 0;
                }
                else
                {
                    p.phase = Phase::Done; // captured below this switch
                }
            }
            break;
        default:
            break;
        }

        if (Phase::Done == p.phase && !p.done)
        {
            std::error_code ec;
            std::filesystem::create_directories(p.outputDir, ec);
            const auto png = p.outputDir / (p.shotId + ".png");
            const auto json = p.outputDir / (p.shotId + ".json");
            bool ok = _writePNG(png);
            if (ok)
            {
                _writeMetadata(json);
                _note(Format("captured {0}").arg(fromFileSystem(png)));
            }
            if (p.strict)
            {
                _noteLogErrors();
                if (!p.logErrors.empty())
                {
                    p.failed = true;
                }
            }
            if (p.failed)
            {
                _note("failed");
            }
            _finish(ok && !p.failed);
        }
    }

    void Capture::_applyRest(const nlohmann::json& setup)
    {
        FTK_P();
        // Everything after the first deferred step is deferred too. Only
        // some steps have to wait, but applying the rest immediately would
        // run them before the ones that waited, quietly reordering the
        // manifest -- a shot that reads the image and then changes it would
        // become one that changes and then reads, which samples the settled
        // result and can never catch a stale one.
        bool late = false;
        for (const auto& step : setup)
        {
            if (_isEarlyStep(step))
                continue;
            late = late || _isLateStep(step);
            if (late)
            {
                p.lateSteps.push_back(step);
                continue;
            }
            if (!_applyStep(step))
            {
                _fail("unknown step: " + step.dump());
            }
        }
    }

    void Capture::_finish(bool ok)
    {
        FTK_P();
        p.success = ok;
        p.done = true;
        if (p.timer)
            p.timer->stop();
        if (auto app = p.app.lock())
            app->exit();
    }

    bool Capture::_writePNG(const std::filesystem::path& path) const
    {
        FTK_P();
        auto app = p.app.lock();
        if (!app)
            return false;
        if (!app->writeScreenshot(path))
        {
            _note(Format("cannot capture \"{0}\"").arg(fromFileSystem(path)));
            return false;
        }
        return true;
    }

    void Capture::_writeMetadata(const std::filesystem::path& path) const
    {
        FTK_P();
        auto app = p.app.lock();
        if (!app || app->getWindows().empty())
            return;
        auto window = app->getWindows().front();

        std::vector<std::shared_ptr<IWidget> > tagged;
        collect(window, tagged);

        nlohmann::json widgets = nlohmann::json::array();
        for (const auto& w : tagged)
        {
            const Box2I g = w->getGeometry();
            nlohmann::json widget = {
                { "id", getScreenshotTag(w) },
                { "box", { g.x(), g.y(), g.w(), g.h() } } };
            const std::string text = widgetText(w);
            if (!text.empty())
            {
                widget["text"] = text;
            }
            widgets.push_back(widget);
        }

        // Boxes and the screenshot share the offscreen buffer's pixel space
        // (window size x display scale), so they already line up regardless
        // of scale. Record the display scale as "dpr" so make_svg can show a
        // high-DPI capture at its logical size -- crisp, not enlarged.
        const Size2I size = window->getGeometry().size();
        nlohmann::json out = {
            { "shot", p.shotId },
            { "image", p.shotId + ".png" },
            { "dpr", app->getDisplayScale() },
            { "window", { { "w", size.w }, { "h", size.h } } },
            { "widgets", widgets } };
        if (p.shot.contains("annotate"))
            out["annotate"] = p.shot.at("annotate");
        // Per-shot make_svg options pass straight through to the sidecar so
        // the SVG step is driven entirely by the sidecar -- build_screenshots
        // never has to re-parse the manifest to forward them.
        if (p.shot.contains("crop"))
            out["crop"] = p.shot.at("crop");
        if (p.shot.contains("layout"))
            out["layout"] = p.shot.at("layout");
        if (p.shot.contains("cropFit"))
            out["cropFit"] = p.shot.at("cropFit");

        std::ofstream f(path);
        f << out.dump(2) << std::endl;
    }
}
