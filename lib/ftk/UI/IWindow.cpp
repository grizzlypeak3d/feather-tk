// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/IWindow.h>

#include <ftk/UI/App.h>
#include <ftk/UI/IDialog.h>
#include <ftk/UI/IPopup.h>
#include <ftk/UI/Menu.h>
#include <ftk/UI/Tooltip.h>

#include <ftk/GL/Init.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>
#include <ftk/UI/FrameLogPrivate.h>

#include <ftk/Core/LogSystem.h>
#include <ftk/Core/OS.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>
#include <array>
#include <sstream>

namespace ftk
{
    namespace
    {
        // How soon one press follows another to be the same double or
        // triple click.
        const std::chrono::milliseconds multiClickTime(500);

        // And how near, in points: the hand moves a little between clicks,
        // and two clicks further apart are two places clicked.
        const float multiClickDistance = 4.F;

        // Set FTK_TRACE_EVENTS to log key and mouse button dispatch: each
        // widget the event is offered to, in order, and which one accepted
        // it. The dispatch rules are subtle enough that when input goes to
        // the wrong place, seeing the walk beats reasoning it out.
        bool traceEvents()
        {
            static const bool out = []
            {
                std::string value;
                return getEnv("FTK_TRACE_EVENTS", value) &&
                    !value.empty() &&
                    "0" != value;
            }();
            return out;
        }
    }

    FTK_ENUM_IMPL(
        WindowBufferType,
        "U8",
        "F16",
        "F32");

    WindowBufferType getWindowBufferTypeDefault()
    {
        return gl::isGLES() ? WindowBufferType::U8 : WindowBufferType::F16;
    }

    FTK_ENUM_IMPL(
        CursorShape,
        "Arrow",
        "Crosshair",
        "Hand",
        "Move");

    struct IWindow::Private
    {
        std::weak_ptr<App> app;
        std::string title;
        Size2I windowSize;
        Size2I minSize;
        std::weak_ptr<IWidget> minSizeWidget;
        Size2I bufferSize;
        bool offscreen = false;
        std::shared_ptr<Observable<bool> > fullScreen;
        std::shared_ptr<Observable<bool> > floatOnTop;
        std::shared_ptr<Observable<WindowBufferType> > bufferType;
        std::shared_ptr<Observable<bool> > dither;
        std::shared_ptr<Observable<float> > displayScale;
        std::shared_ptr<Observable<WindowHDR> > hdr;
        std::function<void(void)> closeCallback;
        std::function<void(bool)> fullScreenCallback;

        bool inside = false;
        V2I cursorPos;
        V2I cursorPosPrev;
        bool penDown = false;
        float penPressure = 1.F;
        bool penEraser = false;
        bool touch = false;
        int keyModifiers = 0;
        std::weak_ptr<IWidget> hover;
        std::weak_ptr<IWidget> mousePress;
        MouseClickEvent mouseClickEvent;
        std::weak_ptr<IWidget> keyFocus;
        std::weak_ptr<IWidget> keyPress;
        KeyEvent keyEvent;
        bool textInput = false;

        std::shared_ptr<IDragDropData> dragDropData;
        std::shared_ptr<Image> dragDropCursor;
        V2I dragDropCursorHotspot;
        std::weak_ptr<IWidget> dragDropHover;

        bool gesture = false;
        std::weak_ptr<IWidget> gestureWidget;

        // Nothing is hovered from a touch gesture until the mouse moves:
        // the cursor is where a finger last was, not a pointer.
        bool hoverSuspended = false;

        // Keep the context menu alive; Menu::close() unparents itself and
        // then keeps running, so the window's child list must not be the
        // only owner. Released on the tick after it closes.
        std::shared_ptr<Menu> contextMenu;

        bool tooltipsEnabled = true;
        bool keyFocusVisible = false;
        bool lastPressKey = false;
        // The last mouse press, for counting the ones that follow it
        // closely as double and triple clicks.
        MouseButton clickButton = MouseButton::None;
        V2I clickPos;
        std::chrono::steady_clock::time_point clickTime;
        int clickCount = 0;
        std::shared_ptr<Tooltip> tooltip;
        V2I tooltipPos;
        std::chrono::steady_clock::time_point tooltipTimer;

        struct StyleData
        {
            float displayScale = 0.F;
            std::map<SizeRole, int> sizeRoles;
            std::map<ColorRole, Color4F> colorRoles;
            std::map<FontType, std::string> fonts;
        };
        StyleData style;

        struct SizeData
        {
            int dl = 0;
        };
        SizeData size;
    };

    void IWindow::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<App>& app,
        const std::string& title)
    {
        IWidget::_init(context, "ftk::IWindow", nullptr);
        FTK_P();

        p.app = app;
        p.title = title;
        p.fullScreen = Observable<bool>::create(false);
        p.floatOnTop = Observable<bool>::create(false);
        p.bufferType = Observable<WindowBufferType>::create(getWindowBufferTypeDefault());
        p.dither = Observable<bool>::create(false);
        p.displayScale = Observable<float>::create(1.F);
        p.hdr = Observable<WindowHDR>::create(WindowHDR());

        setBackgroundRole(ColorRole::Window);

        if (app)
        {
            app->_addWindow(std::dynamic_pointer_cast<IWindow>(shared_from_this()));
        }
    }

    IWindow::IWindow() :
        _p(new Private)
    {}

    IWindow::~IWindow()
    {}

    float IWindow::getSystemDisplayScale() const
    {
        return 0.F;
    }

    float IWindow::getPixelDensity() const
    {
        return 1.F;
    }

    std::shared_ptr<App> IWindow::getApp() const
    {
        return _p->app.lock();
    }

    const std::string& IWindow::getTitle() const
    {
        return _p->title;
    }

    void IWindow::setTitle(const std::string& value)
    {
        _p->title = value;
    }

    const Size2I& IWindow::getSize() const
    {
        return _p->windowSize;
    }

    void IWindow::setSize(const Size2I& value)
    {
        _p->windowSize = value;
    }

    Size2I IWindow::getMinSize() const
    {
        return _p->minSize;
    }

    void IWindow::setMinSize(const Size2I& value)
    {
        _p->minSize = value;
    }

    std::shared_ptr<IWidget> IWindow::getMinSizeWidget() const
    {
        return _p->minSizeWidget.lock();
    }

    void IWindow::setMinSizeWidget(const std::shared_ptr<IWidget>& value)
    {
        _p->minSizeWidget = value;
        setSizeUpdate();
    }

    bool IWindow::isFullScreen() const
    {
        return _p->fullScreen->get();
    }

    std::shared_ptr<IObservable<bool> > IWindow::observeFullScreen() const
    {
        return _p->fullScreen;
    }

    void IWindow::setFullScreen(bool value)
    {
        _p->fullScreen->setIfChanged(value);
    }

    bool IWindow::isFloatOnTop() const
    {
        return _p->floatOnTop->get();
    }

    std::shared_ptr<IObservable<bool> > IWindow::observeFloatOnTop() const
    {
        return _p->floatOnTop;
    }

    void IWindow::setFloatOnTop(bool value)
    {
        _p->floatOnTop->setIfChanged(value);
    }

    void IWindow::raise()
    {}

    const Size2I& IWindow::getBufferSize() const
    {
        return _p->bufferSize;
    }

    WindowBufferType IWindow::getBufferType() const
    {
        return _p->bufferType->get();
    }

    std::shared_ptr<IObservable<WindowBufferType> > IWindow::observeBufferType() const
    {
        return _p->bufferType;
    }

    void IWindow::setBufferType(WindowBufferType value)
    {
        if (_p->bufferType->setIfChanged(value))
        {
            setDrawUpdate();
        }
    }

    bool IWindow::getDither() const
    {
        return _p->dither->get();
    }

    std::shared_ptr<IObservable<bool> > IWindow::observeDither() const
    {
        return _p->dither;
    }

    void IWindow::setDither(bool value)
    {
        if (_p->dither->setIfChanged(value))
        {
            setDrawUpdate();
        }
    }

    float IWindow::getDisplayScale() const
    {
        return _p->displayScale->get();
    }

    std::shared_ptr<IObservable<float> > IWindow::observeDisplayScale() const
    {
        return _p->displayScale;
    }

    void IWindow::setDisplayScale(float value)
    {
        FTK_P();
        if (p.displayScale->setIfChanged(value))
        {
            setSizeUpdate();
            setDrawUpdate();
        }
    }

    float IWindow::getContentScale() const
    {
        FTK_P();
        return p.windowSize.w > 0 ?
            (p.bufferSize.w / static_cast<float>(p.windowSize.w)) :
            0.F;
    }

    std::shared_ptr<IWidget> IWindow::getKeyFocus() const
    {
        return _p->keyFocus.lock();
    }

    void IWindow::setKeyFocus(const std::shared_ptr<IWidget>& value)
    {
        FTK_P();
        auto prev = p.keyFocus.lock();
        if (value == prev)
            return;
        p.keyFocus = value;
        if (prev)
        {
            prev->keyFocusEvent(false);
            setDrawUpdate();
        }
        // Losing the focus can disable the widget about to receive it: a
        // button that acts on the focused widget goes dim the moment the
        // focus leaves its target. Re-check after the loss callback, so
        // the focus does not land on what just became unfocusable -- and
        // only finish the handoff this call started, in case the callback
        // moved the focus itself.
        auto next = p.keyFocus.lock();
        if (next == value &&
            next &&
            (!next->isEnabled() || !next->acceptsKeyFocus()))
        {
            p.keyFocus.reset();
            next.reset();
        }
        if (next && next == value)
        {
            next->keyFocusEvent(true);
            setDrawUpdate();
        }
    }

    std::vector<std::shared_ptr<IWidget> > IWindow::_getKeyFocusOrder()
    {
        std::vector<std::shared_ptr<IWidget> > out;
        const auto& children = getChildren();
        if (!children.empty())
        {
            std::list<std::shared_ptr<IWidget> > list;
            _getKeyFocus(children.back(), list);
            out.insert(out.end(), list.begin(), list.end());
        }
        return out;
    }

    std::shared_ptr<IWidget> IWindow::_stepKeyFocus(
        const std::vector<std::shared_ptr<IWidget> >& widgets,
        const std::shared_ptr<IWidget>& value,
        bool prev,
        size_t steps)
    {
        std::shared_ptr<IWidget> out;
        const int size = static_cast<int>(widgets.size());
        if (size > 0)
        {
            int start = -1;
            for (int i = 0; i < size; ++i)
            {
                if (widgets[i] == value)
                {
                    start = i;
                    break;
                }
            }
            const int step = prev ? -1 : 1;
            const int n = static_cast<int>(steps);
            int j = start >= 0 ?
                (start + step * n + size * n) % size :
                (prev ? size - n : n - 1);
            j = ((j % size) + size) % size;
            out = widgets[j];
        }
        return out;
    }

    std::shared_ptr<IWidget> IWindow::getNextKeyFocus(const std::shared_ptr<IWidget>& value)
    {
        return _stepKeyFocus(_getKeyFocusOrder(), value, false, 1);
    }

    std::shared_ptr<IWidget> IWindow::getPrevKeyFocus(const std::shared_ptr<IWidget>& value)
    {
        return _stepKeyFocus(_getKeyFocusOrder(), value, true, 1);
    }

    bool IWindow::isLastPressKey() const
    {
        return _p->lastPressKey;
    }

    bool IWindow::isKeyFocusVisible() const
    {
        return _p->keyFocusVisible;
    }

    void IWindow::setKeyFocusVisible(bool value)
    {
        FTK_P();
        if (value != p.keyFocusVisible)
        {
            p.keyFocusVisible = value;
            if (auto focus = p.keyFocus.lock())
            {
                focus->setDrawUpdate();
            }
        }
    }

    bool IWindow::hasTextInput() const
    {
        return _p->textInput;
    }

    void IWindow::setTextInput(bool value, TextInputType)
    {
        _p->textInput = value;
    }

    bool IWindow::getTooltipsEnabled() const
    {
        return _p->tooltipsEnabled;
    }

    const V2I& IWindow::getCursorPos() const
    {
        return _p->cursorPos;
    }

    void IWindow::setCursor(CursorShape)
    {}

    bool IWindow::isDragDropActive() const
    {
        return _p->dragDropData.get() != nullptr;
    }

    void IWindow::setTooltipsEnabled(bool value)
    {
        FTK_P();
        if (value == p.tooltipsEnabled)
            return;
        p.tooltipsEnabled = value;
        if (!value)
        {
            _closeTooltip();
        }
    }

    void IWindow::setIcon(const std::shared_ptr<Image>&)
    {}

    std::shared_ptr<Image> IWindow::screenshot(const Box2I&)
    {
        return nullptr;
    }

    void IWindow::close()
    {
        FTK_P();
        if (auto app = p.app.lock())
        {
            app->_removeWindow(std::dynamic_pointer_cast<IWindow>(shared_from_this()));
        }
        if (p.closeCallback)
        {
            p.closeCallback();
        }
    }

    void IWindow::setCloseCallback(const std::function<void(void)>& value)
    {
        _p->closeCallback = value;
    }

    void IWindow::setFullScreenCallback(const std::function<void(bool)>& value)
    {
        _p->fullScreenCallback = value;
    }

    WindowHDR IWindow::getHDR() const
    {
        return WindowHDR();
    }

    std::shared_ptr<IObservable<WindowHDR> > IWindow::observeHDR() const
    {
        return _p->hdr;
    }

    void IWindow::_setHDR(const WindowHDR& value)
    {
        _p->hdr->setIfChanged(value);
    }

    std::vector<std::pair<std::string, std::string> > IWindow::getWindowInfo() const
    {
        return {};
    }

    bool IWindow::isOffscreen() const
    {
        return _p->offscreen;
    }

    void IWindow::setOffscreen(bool value)
    {
        _p->offscreen = value;
    }

    void IWindow::setVisible(bool value)
    {
        const bool changed = value != isVisible(false);
        IWidget::setVisible(value);
        FTK_P();
        if (changed && !isVisible(false))
        {
            if (auto hover = p.hover.lock())
            {
                p.hover.reset();
                hover->mouseLeaveEvent();
            }
            if (auto pressed = p.mousePress.lock())
            {
                p.mousePress.reset();
                p.mouseClickEvent.pos = p.cursorPos;
                p.mouseClickEvent.accept = false;
                pressed->mouseReleaseEvent(p.mouseClickEvent);
            }
            if (auto focus = p.keyFocus.lock())
            {
                p.keyFocus.reset();
                focus->keyFocusEvent(false);
            }
            if (auto keyPress = p.keyPress.lock())
            {
                p.keyPress.reset();
                p.keyEvent.pos = p.cursorPos;
                p.keyEvent.accept = false;
                keyPress->keyReleaseEvent(p.keyEvent);
            }
            if (auto dragDropWidget = p.dragDropHover.lock())
            {
                p.dragDropHover.reset();
                DragDropEvent event(
                    p.cursorPos,
                    p.cursorPosPrev,
                    p.dragDropData);
                dragDropWidget->dragLeaveEvent(event);
            }
            p.dragDropData.reset();
            p.dragDropCursor.reset();
            _clipEventRecursive(shared_from_this(), getGeometry(), true);
        }
    }

    void IWindow::_setVisibleFromEvent(bool value)
    {
        IWindow::setVisible(value);
    }

    void IWindow::_geometryFromEvent(bool)
    {}

    void IWindow::_displayFromEvent(uint32_t)
    {}

    void IWindow::_fullScreenFromEvent(bool value)
    {
        FTK_P();
        // What the window is, however it got there: the system can change
        // it too (a title bar button), and the observers have to follow.
        p.fullScreen->setIfChanged(value);
        if (p.fullScreenCallback)
        {
            p.fullScreenCallback(value);
        }
    }

    void IWindow::childAddEvent(const ChildAddEvent& event)
    {
        _styleEventRecursive(event.child, StyleEvent(true));
    }

    void IWindow::tickEvent(
        bool parentsVisible,
        bool parentsEnabled,
        const TickEvent& event)
    {
        IWidget::tickEvent(parentsVisible, parentsEnabled, event);
        FTK_P();

        if (p.contextMenu && !p.contextMenu->isOpen())
        {
            p.contextMenu.reset();
        }

        // Not after a touch gesture, until the mouse moves: the cursor is
        // where a finger touched, and what scrolls under it, or is there
        // when the fingers lift, is not being hovered.
        if (p.inside && !p.hoverSuspended)
        {
            if (!p.mousePress.lock())
            {
                MouseMoveEvent mouseMoveEvent(p.cursorPos, p.cursorPos);
                _hoverUpdate(mouseMoveEvent);
            }

            if (p.tooltipsEnabled)
            {
                const auto tooltipTime = std::chrono::steady_clock::now();
                const auto tooltipDiff = std::chrono::duration_cast<std::chrono::milliseconds>(tooltipTime - p.tooltipTimer);
                if (tooltipDiff > tooltipTimeout && !p.tooltip && !p.mousePress.lock())
                {
                    if (auto context = getContext())
                    {
                        std::string text;
                        const auto widgets = _getUnderCursor(UnderCursor::Tooltip, p.cursorPos);
                        for (const auto& widget : widgets)
                        {
                            text = widget->getTooltip();
                            if (!text.empty())
                            {
                                break;
                            }
                        }
                        if (!text.empty())
                        {
                            p.tooltip = Tooltip::create(
                                context,
                                text,
                                p.cursorPos,
                                shared_from_this());
                            p.tooltipPos = p.cursorPos;
                        }
                    }
                }
            }
        }
    }

    void IWindow::sizeHintEvent(const SizeHintEvent& event)
    {
        FTK_P();
        p.size.dl = event.style->getSizeRole(SizeRole::DragLength, event.displayScale);
    }

    void IWindow::drawOverlayEvent(const Box2I& clipRect, const DrawEvent& event)
    {
        FTK_P();
        if (p.dragDropCursor)
        {
            event.render->drawImage(
                p.dragDropCursor,
                Box2F(
                    p.cursorPos.x - p.dragDropCursorHotspot.x,
                    p.cursorPos.y - p.dragDropCursorHotspot.y,
                    p.dragDropCursor->getWidth(),
                    p.dragDropCursor->getHeight()),
                Color4F(1.F, 1.F, 1.F));
        }
    }

    void IWindow::_setSize(
        const Size2I& windowSize,
        const Size2I& bufferSize)
    {
        FTK_P();
        p.windowSize = windowSize;
        p.bufferSize = bufferSize;
        setSizeUpdate();
        setDrawUpdate();
    }

    //! Nothing here is drawn unless something set an update flag: events
    //! that change what a widget shows must call setSizeUpdate() and/or
    //! setDrawUpdate(), and a missed flag fails silently -- the screen
    //! just stays as it was. The style comparison below sets the flags
    //! itself because the style event only resets the widgets' caches.
    Box2I IWindow::_getSafeArea(const Box2I& value) const
    {
        return value;
    }

    void FrameLog::clear()
    {
        ticks.clear();
        draws.clear();
        sizeBy.clear();
        size = 0.0;
        draw = 0.0;
        end = 0.0;
        acquire = 0.0;
        submit = 0.0;
    }

    std::string FrameLog::top(const std::map<std::string, double>& value, size_t count)
    {
        std::vector<std::pair<double, std::string> > sorted;
        for (const auto& i : value)
        {
            sorted.push_back({ i.second, i.first });
        }
        std::sort(sorted.begin(), sorted.end(), std::greater<>());
        std::string out;
        for (size_t i = 0; i < sorted.size() && i < count && sorted[i].first >= 0.1; ++i)
        {
            char buf[128];
            snprintf(buf, sizeof(buf), "%s%s %.1f",
                out.empty() ? "" : ", ",
                sorted[i].second.c_str(),
                sorted[i].first);
            out += buf;
        }
        return out;
    }

    FrameLog& getFrameLog()
    {
        static FrameLog log;
        return log;
    }

    namespace
    {
        // The widgets that asked for a layout. The walk stops at one that
        // asked, as IWindow::_hasSizeUpdate() does.
        void addSizeBy(const std::shared_ptr<IWidget>& widget, std::string& out)
        {
            if (widget->hasSizeUpdate())
            {
                const std::string& name = widget->getObjectName();
                out += (out.empty() ? "" : ", ") + (name.empty() ? "(unnamed)" : name);
            }
            else if (widget->isVisible(false))
            {
                for (const auto& child : widget->getChildren())
                {
                    addSizeBy(child, out);
                }
            }
        }
    }

    void IWindow::_update(
        const std::shared_ptr<FontSystem>& fontSystem,
        const std::shared_ptr<IconSystem>& iconSystem,
        const std::shared_ptr<Style>& style)
    {
        FTK_P();
        const float displayScale = getDisplayScale();
        const auto sizeRoles = style->getSizeRoles();
        const auto colorRoles = style->getColorRoles();
        const auto fonts = style->getFonts();
        StyleEvent styleEvent;
        styleEvent.displayScaleChange = displayScale != p.style.displayScale;
        styleEvent.sizeRoleChange = sizeRoles != p.style.sizeRoles;
        styleEvent.colorRoleChange = colorRoles != p.style.colorRoles;
        styleEvent.fontChange = fonts != p.style.fonts;
        if (styleEvent.hasChanges())
        {
            _styleEventRecursive(shared_from_this(), styleEvent);
            p.style.displayScale = displayScale;
            p.style.sizeRoles = sizeRoles;
            p.style.colorRoles = colorRoles;
            p.style.fonts = fonts;
            // The event only resets the widgets' caches; without these
            // nothing is marked dirty and a change to the colors alone --
            // switching between the dark and light styles -- never reaches
            // the screen. The display scale changes only worked because
            // setDisplayScale() sets the flags itself.
            if (styleEvent.displayScaleChange ||
                styleEvent.sizeRoleChange ||
                styleEvent.fontChange)
            {
                setSizeUpdate();
            }
            setDrawUpdate();
        }

        const bool sizeUpdate = _hasSizeUpdate(shared_from_this());
        if (sizeUpdate)
        {
            FrameLog& frameLog = getFrameLog();
            const auto sizeStart = frameLog.enabled ?
                std::chrono::steady_clock::now() :
                std::chrono::steady_clock::time_point();
            if (frameLog.enabled)
            {
                addSizeBy(shared_from_this(), frameLog.sizeBy);
            }
            SizeHintEvent sizeHintEvent(
                fontSystem,
                iconSystem,
                displayScale,
                style);
            _sizeHintEventRecursive(shared_from_this(), sizeHintEvent);

            // The size hint is in pixels and the window is sized in the
            // window system's units.
            if (auto widget = p.minSizeWidget.lock())
            {
                const float contentScale = getContentScale();
                if (contentScale > 0.F)
                {
                    const Size2I& sizeHint = widget->getSizeHint();
                    const Size2I minSize(
                        static_cast<int>(std::ceil(sizeHint.w / contentScale)),
                        static_cast<int>(std::ceil(sizeHint.h / contentScale)));
                    if (minSize != p.minSize)
                    {
                        setMinSize(minSize);
                    }
                }
            }

            setGeometry(_getSafeArea(Box2I(V2I(), getBufferSize())));

            _clipEventRecursive(
                shared_from_this(),
                getGeometry(),
                !isVisible(false));
            if (frameLog.enabled)
            {
                frameLog.size += getFrameLogMs(sizeStart, std::chrono::steady_clock::now());
            }
        }
    }

    bool IWindow::_hasDrawUpdate(const std::shared_ptr<IWidget>& widget) const
    {
        bool out = false;
        if (!widget->isClipped())
        {
            out = widget->hasDrawUpdate();
            if (out)
            {
                //std::cout << "Draw update: " << widget->getObjectName() << std::endl;
            }
            else
            {
                for (const auto& child : widget->getChildren())
                {
                    out |= _hasDrawUpdate(child);
                }
            }
        }
        return out;
    }

    bool IWindow::_hasSizeUpdate(const std::shared_ptr<IWidget>& widget) const
    {
        bool out = widget->hasSizeUpdate();
        if (widget->isVisible(false))
        {
            if (out)
            {
                //std::cout << "Size update: " << widget->getObjectName() << std::endl;
            }
            else
            {
                for (const auto& child : widget->getChildren())
                {
                    out |= _hasSizeUpdate(child);
                }
            }
        }
        return out;
    }

    //! Key dispatch order: nothing while a mouse press holds the grab;
    //! then the key focus widget and its ancestors, stopping at a dialog;
    //! then the widgets under the cursor, deepest first, ending at the
    //! window itself; then tab navigation. The first widget to set the
    //! event's accept flag ends the search and receives the release --
    //! an unaccepted key falls through to the next widget in the order,
    //! so a handler that acts without accepting acts twice.
    bool IWindow::_key(
        Key key,
        bool press,
        int modifiers)
    {
        FTK_P();
        if (press)
        {
            p.lastPressKey = true;
        }
        // Navigating the focus shows it; see isKeyFocusVisible(). Only
        // Tab reveals: a bare modifier is a statement about the next key,
        // and the operating keys -- arrows, Return -- have effects of
        // their own to show.
        if (press && !p.keyFocusVisible &&
            Key::Tab == key &&
            (0 == modifiers ||
                static_cast<int>(KeyModifier::Shift) == modifiers))
        {
            p.keyFocusVisible = true;
            if (auto focus = p.keyFocus.lock())
            {
                focus->setDrawUpdate();
            }
        }
        if (p.mousePress.lock())
        {
            if (traceEvents() && press)
            {
                _trace(Format("Key {0} ignored, a mouse press holds the grab").
                    arg(to_string(key)));
            }
            return false;
        }
        _closeTooltip();
        p.keyEvent = KeyEvent(key, modifiers, p.cursorPos);
        if (press)
        {
            if (traceEvents())
            {
                _trace(Format("Key {0} modifiers \"{1}\"").
                    arg(to_string(key)).
                    arg(getKeyModifierLabel(modifiers)));
            }

            // Send event to the focused widget or parent.
            if (auto widget = p.keyFocus.lock())
            {
                while (widget)
                {
                    widget->keyPressEvent(p.keyEvent);
                    if (traceEvents())
                    {
                        _trace(Format("    focus chain: {0}{1}").
                            arg(widget->getObjectName()).
                            arg(p.keyEvent.accept ? " (accepted)" : ""));
                    }
                    if (p.keyEvent.accept)
                    {
                        p.keyPress = widget;
                        break;
                    }
                    if (std::dynamic_pointer_cast<IDialog>(widget))
                    {
                        break;
                    }
                    widget = widget->getParent();
                }
            }

            // Send event to the hovered widget.
            if (!p.keyEvent.accept)
            {
                auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
                for (auto i = widgets.begin(); i != widgets.end(); ++i)
                {
                    (*i)->keyPressEvent(p.keyEvent);
                    if (traceEvents())
                    {
                        _trace(Format("    hover chain: {0}{1}").
                            arg((*i)->getObjectName()).
                            arg(p.keyEvent.accept ? " (accepted)" : ""));
                    }
                    if (p.keyEvent.accept)
                    {
                        p.keyPress = *i;
                        break;
                    }
                }
            }

            if (traceEvents() && !p.keyEvent.accept)
            {
                _trace("    unaccepted");
            }

            // Handle tab key navigation.
            if (!p.keyEvent.accept && Key::Tab == key)
            {
                const bool prev =
                    modifiers == static_cast<int>(KeyModifier::Shift);
                // The order is collected once and walked until a handoff is
                // accepted: moving the focus can disable a widget on the
                // way -- a button that acts on the focused widget goes dim
                // when the focus leaves its target -- and setKeyFocus()
                // refuses such a widget. The walk continues past it in the
                // same direction rather than dropping the focus.
                const auto widgets = _getKeyFocusOrder();
                const auto keyFocus = p.keyFocus.lock();
                for (size_t i = 0; i < widgets.size(); ++i)
                {
                    const auto candidate =
                        _stepKeyFocus(widgets, keyFocus, prev, i + 1);
                    if (!candidate ||
                        candidate == keyFocus ||
                        !candidate->isEnabled())
                    {
                        continue;
                    }
                    setKeyFocus(candidate);
                    if (p.keyFocus.lock() == candidate)
                    {
                        break;
                    }
                }
            }
        }
        else if (auto widget = p.keyPress.lock())
        {
            widget->keyReleaseEvent(p.keyEvent);
        }
        return p.keyEvent.accept;
    }

    void IWindow::_text(const std::string& value)
    {
        FTK_P();
        if (p.mousePress.lock())
            return;
        _closeTooltip();
        TextEvent event(value);
        if (auto widget = p.keyFocus.lock())
        {
            while (widget)
            {
                widget->textEvent(event);
                if (event.accept)
                {
                    break;
                }
                widget = widget->getParent();
            }
        }
    }

    void IWindow::setTextInputArea(const Box2I&)
    {}

    void IWindow::_screenKeyboardShown()
    {}

    void IWindow::_textEditing(const std::string& value, int cursor)
    {
        FTK_P();
        if (p.mousePress.lock())
            return;
        TextEditingEvent event(value, cursor);
        if (auto widget = p.keyFocus.lock())
        {
            while (widget)
            {
                widget->textEditingEvent(event);
                if (event.accept)
                {
                    break;
                }
                widget = widget->getParent();
            }
        }
    }

    void IWindow::_cursorEnter(bool enter)
    {
        FTK_P();
        // A window that is never shown cannot be pointed at. It is told the
        // cursor entered anyway -- the platform reports that when the window
        // is exposed rather than when the pointer arrives -- and the position
        // it would then hover is the origin, which is inside whatever sits in
        // the top left corner, and raises that widget's tooltip a moment
        // later.
        p.inside = enter && !p.offscreen;
        if (!p.inside)
        {
            if (auto hover = p.hover.lock())
            {
                hover->mouseLeaveEvent();
            }
            p.hover.reset();
        }
    }

    void IWindow::layout(const Size2I& size)
    {
        _setSize(size, size);
    }

    // The cursor is inside for the input verbs whatever the window's state: they are
    // input from a test, which drives an offscreen window on purpose, and
    // _cursorEnter() takes an offscreen window for one the cursor cannot be
    // in -- which is right for the platform's enter events and would here
    // send every widget a leave between one step and the next.
    void IWindow::hover(const V2I& pos)
    {
        _p->inside = true;
        _cursorPos(pos);
    }

    void IWindow::click(const V2I& pos, MouseButton button, int modifiers)
    {
        _p->inside = true;
        _cursorPos(pos);
        _mouseButton(button, true, modifiers);
        _mouseButton(button, false, modifiers);
    }

    void IWindow::press(const V2I& pos, MouseButton button, int modifiers)
    {
        _p->inside = true;
        _cursorPos(pos);
        _mouseButton(button, true, modifiers);
    }

    void IWindow::release(const V2I& pos, MouseButton button, int modifiers)
    {
        _p->inside = true;
        _cursorPos(pos);
        _mouseButton(button, false, modifiers);
    }

    void IWindow::drag(
        const std::vector<V2I>& path,
        int modifiers,
        bool release,
        int holdModifiers)
    {
        if (path.size() < 2)
            return;
        _p->inside = true;
        _p->keyModifiers = modifiers;
        _cursorPos(path[0]);
        _mouseButton(MouseButton::Left, true, modifiers);
        // What is held during the moves: a key pressed after the button.
        _p->keyModifiers = modifiers | holdModifiers;
        const int steps = 8;
        for (size_t leg = 1; leg < path.size(); ++leg)
        {
            const V2I& from = path[leg - 1];
            const V2I& to = path[leg];
            for (int i = 1; i <= steps; ++i)
            {
                _cursorPos(V2I(
                    from.x + (to.x - from.x) * i / steps,
                    from.y + (to.y - from.y) * i / steps));
            }
        }
        if (release)
        {
            _mouseButton(MouseButton::Left, false, modifiers);
        }
        _p->keyModifiers = 0;
    }

    void IWindow::scroll(const V2I& pos, const V2F& value, int modifiers)
    {
        _p->inside = true;
        _cursorPos(pos);
        _scroll(value, modifiers);
    }

    void IWindow::setTouchInput(bool value)
    {
        _touch(value);
    }

    void IWindow::cancelPress()
    {
        _mouseCancel();
    }

    void IWindow::gesture(const V2I& pos, const V2F& pan, float zoom)
    {
        _gesture(pos, V2F(), 1.F);
        _gesture(V2I(pos.x + pan.x, pos.y + pan.y), pan, zoom);
        _gestureEnd();
    }

    void IWindow::keyPress(Key key, int modifiers)
    {
        _key(key, true, modifiers);
        _key(key, false, modifiers);
    }

    void IWindow::text(const std::string& value)
    {
        _text(value);
    }

    void IWindow::textEditing(const std::string& value, int cursor)
    {
        _textEditing(value, cursor);
    }

    void IWindow::_pen(bool down, float pressure, bool eraser)
    {
        FTK_P();
        p.penDown = down;
        p.penPressure = pressure;
        p.penEraser = eraser;
    }

    void IWindow::_touch(bool value)
    {
        _p->touch = value;
    }

    void IWindow::_keyModifiers(int value)
    {
        _p->keyModifiers = value;
    }

    void IWindow::_cursorPos(const V2I& pos)
    {
        FTK_P();

        p.cursorPosPrev = p.cursorPos;
        p.cursorPos = pos;
        p.hoverSuspended = false;
        // Every move of a drag, with what made it: a stray position from
        // a second pointing device shows here as a jump and nowhere else.
        if (traceEvents() && p.mousePress.lock())
        {
            _trace(Format("Mouse move to {0},{1}{2}{3}").
                arg(pos.x).
                arg(pos.y).
                arg(p.penDown ? (p.penEraser ? " (pen eraser)" : " (pen)") : "").
                arg(p.touch ? " (touch)" : ""));
        }

        // The button doing the dragging travels with the move, so a widget
        // does not have to remember it from the press.
        auto widget = p.mousePress.lock();
        MouseMoveEvent event(
            p.cursorPos,
            p.cursorPosPrev,
            widget ? p.mouseClickEvent.button : MouseButton::None,
            widget ? p.mouseClickEvent.modifiers : 0);
        event.pen = p.penDown;
        event.pressure = p.penDown ? p.penPressure : 1.F;
        event.eraser = p.penDown && p.penEraser;
        event.touch = p.touch;
        event.keyModifiers = p.keyModifiers;
        if (widget)
        {
            if (p.dragDropData)
            {
                // Find the drag and drop hover widget.
                DragDropEvent event(
                    p.cursorPos,
                    p.cursorPosPrev,
                    p.dragDropData);
                auto hover = p.dragDropHover.lock();
                auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
                std::shared_ptr<IWidget> widget;
                while (!widgets.empty())
                {
                    if (hover == widgets.front())
                    {
                        break;
                    }
                    widgets.front()->dragEnterEvent(event);
                    if (event.accept)
                    {
                        widget = widgets.front();
                        break;
                    }
                    widgets.pop_front();
                }
                if (widget)
                {
                    if (hover)
                    {
                        hover->dragLeaveEvent(event);
                    }
                    p.dragDropHover = widget;
                }
                else if (widgets.empty() && hover)
                {
                    p.dragDropHover.reset();
                    hover->dragLeaveEvent(event);
                }
                hover = p.dragDropHover.lock();
                if (hover)
                {
                    DragDropEvent event(
                        p.cursorPos,
                        p.cursorPosPrev,
                        p.dragDropData);
                    hover->dragMoveEvent(event);
                }
            }
            else
            {
                widget->mouseMoveEvent(event);

                p.dragDropData = event.dragDropData;
                p.dragDropCursor = event.dragDropCursor;
                p.dragDropCursorHotspot = event.dragDropCursorHotspot;
                if (p.dragDropData)
                {
                    // Start a drag and drop.
                    widget->mouseReleaseEvent(p.mouseClickEvent);
                    widget->mouseLeaveEvent();
                }
            }
        }
        else
        {
            _hoverUpdate(event);
        }

        if (widget && p.dragDropCursor)
        {
            setDrawUpdate();
        }

        if (length(p.cursorPos - p.tooltipPos) > p.size.dl)
        {
            _closeTooltip();
        }
    }

    void IWindow::_mouseButton(MouseButton button, bool press, int modifiers)
    {
        FTK_P();
        // A mouse press hides the key focus again; see isKeyFocusVisible().
        if (press && p.keyFocusVisible)
        {
            p.keyFocusVisible = false;
            if (auto focus = p.keyFocus.lock())
            {
                focus->setDrawUpdate();
            }
        }
        _closeTooltip();
        if (press)
        {
            p.lastPressKey = false;
        }
        if (press)
        {
            // Another press of the same button, soon after the last and in
            // about the same place, is the next click of a double or a
            // triple click.
            const auto now = std::chrono::steady_clock::now();
            if (button == p.clickButton &&
                now - p.clickTime < multiClickTime &&
                length(p.cursorPos - p.clickPos) <=
                    multiClickDistance * p.displayScale->get())
            {
                ++p.clickCount;
            }
            else
            {
                p.clickCount = 1;
            }
            p.clickButton = button;
            p.clickPos = p.cursorPos;
            p.clickTime = now;
        }
        p.mouseClickEvent = MouseClickEvent(button, modifiers, p.cursorPos);
        p.mouseClickEvent.clicks = std::max(p.clickCount, 1);
        p.mouseClickEvent.pen = p.penDown;
        p.mouseClickEvent.pressure = p.penDown ? p.penPressure : 1.F;
        p.mouseClickEvent.eraser = p.penDown && p.penEraser;
        p.mouseClickEvent.touch = p.touch;
        if (press)
        {
            if (traceEvents())
            {
                _trace(Format("Mouse button {0} press at {1},{2}").
                    arg(static_cast<int>(button)).
                    arg(p.cursorPos.x).
                    arg(p.cursorPos.y));
            }
            const auto focusBefore = p.keyFocus.lock();
            auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
            if (p.touch)
            {
                // A finger's press goes first to the innermost widget that
                // takes it ahead of the widgets inside it; see
                // IWidget::isTouchHandle(). Not to one behind an open popup:
                // a menu over a splitter would otherwise lose the taps on
                // its items to the split.
                const V2I pos = p.cursorPos;
                const auto end = std::find_if(
                    widgets.begin(),
                    widgets.end(),
                    [](const std::shared_ptr<IWidget>& widget)
                    {
                        return std::dynamic_pointer_cast<IPopup>(widget).get();
                    });
                const auto j = std::find_if(
                    widgets.begin(),
                    end,
                    [pos](const std::shared_ptr<IWidget>& widget)
                    {
                        return widget->isTouchHandle(pos);
                    });
                if (j != end)
                {
                    widgets.splice(widgets.begin(), widgets, j);
                }
            }
            auto i = widgets.begin();
            for (; i != widgets.end(); ++i)
            {
                (*i)->mousePressEvent(p.mouseClickEvent);
                if (traceEvents())
                {
                    _trace(Format("    under cursor: {0}{1}").
                        arg((*i)->getObjectName()).
                        arg(p.mouseClickEvent.accept ? " (accepted)" : ""));
                }
                if (p.mouseClickEvent.accept)
                {
                    p.mousePress = *i;
                    // The press moves the key focus with it: a press handler
                    // that wants the focus somewhere has put it there by now
                    // -- on itself, or on the menu it opened -- and pressing
                    // anything else sends the focus away. The focus is not
                    // drawn for the mouse, so leaving it where it was parks
                    // it invisibly on the last value widget clicked, which
                    // then answers every arrow key however long ago that
                    // click was. Pressing inside the focused widget keeps
                    // it: clicking a row of a focused list is using the
                    // list.
                    if (auto focus = p.keyFocus.lock();
                        focus && focus == focusBefore)
                    {
                        bool inside = false;
                        for (auto widget = *i; widget;
                            widget = widget->getParent())
                        {
                            if (widget == focus)
                            {
                                inside = true;
                                break;
                            }
                        }
                        if (!inside)
                        {
                            if (traceEvents())
                            {
                                _trace("    key focus moved away by the press");
                            }
                            setKeyFocus(nullptr);
                        }
                    }
                    break;
                }
            }
            if (!p.mouseClickEvent.accept)
            {
                // Nothing claimed the button, so it is free to open a
                // context menu. A widget that wants the right button for
                // itself keeps it simply by accepting the press.
                if (!(MouseButton::Right == button && _contextMenu(widgets)))
                {
                    if (traceEvents())
                    {
                        _trace("    unaccepted, key focus cleared");
                    }
                    setKeyFocus(nullptr);
                }
                else if (traceEvents())
                {
                    _trace("    unaccepted, context menu opened");
                }
            }
        }
        else
        {
            if (auto widget = p.mousePress.lock())
            {
                if (traceEvents())
                {
                    _trace(Format("Mouse button {0} release to {1}").
                        arg(static_cast<int>(button)).
                        arg(widget->getObjectName()));
                }
                p.mousePress.reset();
                if (auto hover = p.dragDropHover.lock())
                {
                    // Finish a drag and drop.
                    p.dragDropHover.reset();
                    DragDropEvent event(
                        p.cursorPos,
                        p.cursorPosPrev,
                        p.dragDropData);
                    hover->dropEvent(event);
                    hover->dragLeaveEvent(event);
                }
                else
                {
                    widget->mouseReleaseEvent(p.mouseClickEvent);
                }
                p.dragDropData.reset();
                p.dragDropCursor.reset();
                setDrawUpdate();
            }

            if (p.touch)
            {
                // A finger has no hover: the cursor stays where it lifted,
                // and what is there would stay lit -- a splitter handle, a
                // button -- until the next touch somewhere else. Nothing is
                // hovered until the mouse moves, as after a gesture.
                p.hoverSuspended = true;
                if (auto hover = p.hover.lock())
                {
                    p.hover.reset();
                    hover->mouseLeaveEvent();
                }
            }
            else
            {
                MouseMoveEvent event(
                    p.cursorPos,
                    p.cursorPosPrev);
                _hoverUpdate(event);
            }
        }
    }

    void IWindow::_scroll(const V2F& value, int modifiers)
    {
        FTK_P();
        _closeTooltip();

        // Send event to the hovered widget.
        ScrollEvent event(value, modifiers, p.cursorPos);
        auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
        for (auto i = widgets.begin(); i != widgets.end(); ++i)
        {
            (*i)->scrollEvent(event);
            if (event.accept)
            {
                break;
            }
            if (std::dynamic_pointer_cast<IDialog>(*i))
            {
                break;
            }
        }
    }

    void IWindow::_mouseCancel(bool longPress)
    {
        FTK_P();
        if (auto pressed = p.mousePress.lock())
        {
            p.mousePress.reset();
            if (auto hover = p.dragDropHover.lock())
            {
                p.dragDropHover.reset();
                DragDropEvent event(
                    p.cursorPos,
                    p.cursorPosPrev,
                    p.dragDropData);
                hover->dragLeaveEvent(event);
            }
            else
            {
                p.mouseClickEvent.pos = p.cursorPos;
                p.mouseClickEvent.accept = false;
                p.mouseClickEvent.cancel = true;
                p.mouseClickEvent.longPress = longPress;
                pressed->mouseReleaseEvent(p.mouseClickEvent);
                p.mouseClickEvent.cancel = false;
                p.mouseClickEvent.longPress = false;
            }
            p.dragDropData.reset();
            p.dragDropCursor.reset();
            setDrawUpdate();
        }
    }

    void IWindow::_gesture(const V2I& pos, const V2F& pan, float zoom)
    {
        FTK_P();
        GestureEvent event(pos, pan, zoom);
        if (!p.gesture)
        {
            p.gesture = true;
            _closeTooltip();

            // The first finger was the mouse until the second came down,
            // so whatever it pressed is let go.
            _mouseCancel();

            // Nothing is hovered while fingers are on the screen, or after,
            // until the mouse moves: the first finger's hover would
            // otherwise stay lit under the gesture.
            p.hoverSuspended = true;
            if (auto hover = p.hover.lock())
            {
                p.hover.reset();
                hover->mouseLeaveEvent();
            }

            // The widget under the fingers that accepts the start of the
            // gesture keeps it, wherever the fingers go after.
            if (traceEvents())
            {
                _trace(Format("Gesture at {0},{1}").arg(pos.x).arg(pos.y));
            }
            auto widgets = _getUnderCursor(UnderCursor::Hover, pos);
            for (auto i = widgets.begin(); i != widgets.end(); ++i)
            {
                (*i)->gestureEvent(event);
                if (event.accept)
                {
                    if (traceEvents())
                    {
                        _trace(Format("    accepted by {0}").
                            arg((*i)->getObjectName()));
                    }
                    p.gestureWidget = *i;
                    break;
                }
                if (std::dynamic_pointer_cast<IDialog>(*i))
                {
                    break;
                }
            }
        }
        else if (auto widget = p.gestureWidget.lock())
        {
            widget->gestureEvent(event);
        }
    }

    void IWindow::_gestureEnd()
    {
        FTK_P();
        p.gesture = false;
        p.gestureWidget.reset();
    }

    void IWindow::_drop(const V2I& pos, const std::shared_ptr<IDragDropData>& data)
    {
        FTK_P();
        DragDropEvent event(pos, pos, data);
        auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
        for (auto i = widgets.begin(); i != widgets.end(); ++i)
        {
            (*i)->dropEvent(event);
            if (event.accept)
            {
                break;
            }
            if (std::dynamic_pointer_cast<IDialog>(*i))
            {
                break;
            }
        }
    }

    void IWindow::_drawEventRecursive(
        const std::shared_ptr<IWidget>& widget,
        const Box2I& drawRect,
        const DrawEvent& event)
    {
        const Box2I& g = widget->getGeometry();
        if (!widget->isClipped() && g.w() > 0 && g.h() > 0)
        {
            // Cleared before the drawing rather than only after it, so that
            // a redraw asked for during the drawing can be told apart from
            // the one that got us here. Either way it is thrown away, which
            // is a thing to be caught rather than left to be discovered: a
            // widget that needs another drawing has to ask from tickEvent().
            widget->setDrawUpdate(false);
            FrameLog& frameLog = getFrameLog();
            if (frameLog.enabled)
            {
                const auto start = std::chrono::steady_clock::now();
                widget->drawEvent(drawRect, event);
                const std::string& name = widget->getObjectName();
                frameLog.draws[name.empty() ? "(unnamed)" : name] +=
                    getFrameLogMs(start, std::chrono::steady_clock::now());
            }
            else
            {
                widget->drawEvent(drawRect, event);
            }
            FTK_ASSERT(!widget->hasDrawUpdate());
            widget->setDrawUpdate(false);
            const Box2I childrenClipRect = intersect(
                widget->getChildrenClipRect(),
                drawRect);
            bool clipRectEnabledPrev = event.render->getClipRectEnabled();
            const Box2I clipRectPrev = event.render->getClipRect();
            if (widget->doesClipChildren())
            {
                event.render->setClipRectEnabled(true);
                event.render->setClipRect(childrenClipRect);
            }
            for (const auto& child : widget->getChildren())
            {
                const Box2I& childGeometry = child->getGeometry();
                if (intersects(childGeometry, childrenClipRect))
                {
                    _drawEventRecursive(
                        child,
                        intersect(childGeometry, childrenClipRect),
                        event);
                }
            }
            if (widget->doesClipChildren())
            {
                event.render->setClipRectEnabled(clipRectEnabledPrev);
                event.render->setClipRect(clipRectPrev);
            }
            widget->drawOverlayEvent(drawRect, event);
        }
    }

    void IWindow::_styleEventRecursive(
        const std::shared_ptr<IWidget>& widget,
        const StyleEvent& event)
    {
        widget->styleEvent(event);
        for (const auto& child : widget->getChildren())
        {
            _styleEventRecursive(child, event);
        }
    }

    void IWindow::_sizeHintEventRecursive(
        const std::shared_ptr<IWidget>& widget,
        const SizeHintEvent& event)
    {
        for (const auto& child : widget->getChildren())
        {
            _sizeHintEventRecursive(child, event);
        }
        widget->sizeHintEvent(event);
        widget->setSizeUpdate(false);
    }

    void IWindow::_clipEventRecursive(
        const std::shared_ptr<IWidget>& widget,
        const Box2I& clipRect,
        bool clipped)
    {
        const Box2I& g = widget->getGeometry();
        clipped |= !intersects(g, clipRect);
        clipped |= !widget->isVisible(false);
        const Box2I intersectedClipRect = intersect(g, clipRect);
        widget->clipEvent(intersectedClipRect, clipped);
        const Box2I childrenClipRect = intersect(
            widget->getChildrenClipRect(), intersectedClipRect);
        for (const auto& child : widget->getChildren())
        {
            const Box2I& childGeometry = child->getGeometry();
            _clipEventRecursive(
                child,
                intersect(childGeometry, childrenClipRect),
                clipped);
        }
    }

    std::list<std::shared_ptr<IWidget> > IWindow::_getUnderCursor(
        UnderCursor type,
        const V2I& pos)
    {
        FTK_P();
        std::list<std::shared_ptr<IWidget> > out;
        _getUnderCursor(type, shared_from_this(), pos, out);
        if (UnderCursor::Tooltip == type)
        {
            auto i = out.begin();
            for (; i != out.end() && !std::dynamic_pointer_cast<IPopup>(*i); ++i)
                ;
            if (i != out.end())
            {
                out.erase(i, out.end());
            }
        }
        return out;
    }

    void IWindow::_getUnderCursor(
        UnderCursor type,
        const std::shared_ptr<IWidget>& widget,
        const V2I& pos,
        std::list<std::shared_ptr<IWidget> >& out)
    {
        if (!widget->isClipped() &&
            (UnderCursor::Tooltip == type ? true : widget->isEnabled()) &&
            contains(widget->getGeometry(), pos))
        {
            for (auto i = widget->getChildren().rbegin();
                i != widget->getChildren().rend();
                ++i)
            {
                _getUnderCursor(type, *i, pos, out);
            }
            out.push_back(widget);
        }
    }

    void IWindow::_hoverUpdate(MouseMoveEvent& event)
    {
        FTK_P();
        const auto widgets = _getUnderCursor(UnderCursor::Hover, p.cursorPos);
        std::shared_ptr<IWidget> hover;
        auto prev = p.hover.lock();
        for (const auto& widget : widgets)
        {
            if (widget == prev)
            {
                widget->mouseMoveEvent(event);
                hover = widget;
                break;
            }
            MouseEnterEvent enterEvent(p.cursorPos);
            widget->mouseEnterEvent(enterEvent);
            if (enterEvent.accept)
            {
                if (prev)
                {
                    prev->mouseLeaveEvent();
                }
                widget->mouseMoveEvent(event);
                hover = widget;
                break;
            }
        }
        if (!hover && prev)
        {
            prev->mouseLeaveEvent();
        }
        p.hover = hover;
    }

    void IWindow::_getKeyFocus(
        const std::shared_ptr<IWidget>& widget,
        std::list<std::shared_ptr<IWidget> >& out)
    {
        if (widget->acceptsKeyFocus())
        {
            out.push_back(widget);
        }
        for (const auto& child : widget->getChildren())
        {
            if (!child->isClipped() && child->isEnabled())
            {
                _getKeyFocus(child, out);
            }
        }
    }

    bool IWindow::_contextMenu(
        const std::list<std::shared_ptr<IWidget> >& widgets)
    {
        FTK_P();
        bool out = false;
        for (const auto& widget : widgets)
        {
            // A popup is already under the cursor and gets the click for
            // its own dismissal; don't stack a menu on top of it.
            if (std::dynamic_pointer_cast<IPopup>(widget))
                break;

            const auto& callback = widget->getContextMenuCallback();
            if (!callback)
                continue;
            auto menu = callback();
            if (!menu || menu->isEmpty())
                continue;

            p.contextMenu = menu;
            menu->open(
                std::dynamic_pointer_cast<IWindow>(shared_from_this()),
                p.cursorPos);
            out = true;
            break;
        }
        return out;
    }

    void IWindow::_trace(const std::string& message)
    {
        if (auto context = getContext())
        {
            context->getLogSystem()->print("ftk::IWindow", message);
        }
    }

    void IWindow::_closeTooltip()
    {
        FTK_P();
        if (p.tooltip)
        {
            p.tooltip->close();
            p.tooltip.reset();
        }
        p.tooltipTimer = std::chrono::steady_clock::now();
        p.tooltipPos = p.cursorPos;
    }
}
