// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/UI/Export.h>
#include <ftk/UI/IWidget.h>

#include <vector>

#include <ftk/Core/Util.h>

namespace ftk
{
    class App;

    //! Window offscreen buffer types.
    enum class FTK_UI_API_TYPE WindowBufferType
    {
        U8,
        F16,
        F32,

        Count,
        First = U8
    };
    FTK_ENUM(FTK_UI_API, WindowBufferType);

    //! Get the default window buffer type, for the graphics API in use:
    //! half float on OpenGL and eight bit on OpenGL ES.
    FTK_UI_API WindowBufferType getWindowBufferTypeDefault();

    //! High dynamic range, as a window has it.
    //!
    //! Everything drawn is display encoded with one as white, and where
    //! the window is HDR what is drawn above one is brighter than white
    //! by the same curve: twice the light is not twice the number. See
    //! gpu::Present.
    struct FTK_UI_API_TYPE WindowHDR
    {
        //! Whether values above one are shown brighter than white.
        bool enabled = false;
        //! How many times brighter than white can be shown.
        float headroom = 1.F;
        //! The luminance of white, in nits; zero where the system does not
        //! say, as macOS does not.
        float whiteNits = 0.F;

        bool operator == (const WindowHDR&) const = default;
    };

    //! Mouse cursor shapes.
    enum class FTK_UI_API_TYPE CursorShape
    {
        Arrow,
        Crosshair,
        Hand,
        Move,

        Count,
        First = Arrow
    };
    FTK_ENUM(FTK_UI_API, CursorShape);

    //! What a text input takes, for a keyboard that can change its layout.
    enum class TextInputType
    {
        Text,
        Number
    };

    //! Base class for windows.
    class FTK_UI_API_TYPE IWindow : public IWidget
    {
    protected:
        FTK_UI_API void _init(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<App>&,
            const std::string& title);

        FTK_UI_API IWindow();

    public:
        FTK_UI_API virtual ~IWindow() = 0;

        //! Get the application.
        FTK_UI_API std::shared_ptr<App> getApp() const;

        //! Get the window ID.
        FTK_UI_API virtual uint32_t getID() const = 0;

        //! Get which screen the window is on.
        FTK_UI_API virtual int getScreen() const = 0;

        //! Get the display scale the system reports for this window, or
        //! zero where the platform has no answer.
        FTK_UI_API virtual float getSystemDisplayScale() const;

        //! Get the ratio of framebuffer pixels to window size units: one
        //! where a window is sized in pixels (Windows, X11), the pixel
        //! density where it is sized in points (macOS).
        FTK_UI_API virtual float getPixelDensity() const;

        //! Window Title
        ///@{

        //! Get the window title.
        FTK_UI_API const std::string& getTitle() const;
        FTK_UI_API virtual void setTitle(const std::string&);

        ///@}

        //! Window Size
        ///@{

        //! Get the window size, in the units the window system sizes windows
        //! in, which are not pixels everywhere; see getPixelDensity().
        FTK_UI_API const Size2I& getSize() const;
        FTK_UI_API virtual void setSize(const Size2I&);

        //! Get the minimum window size, in the same units.
        FTK_UI_API Size2I getMinSize() const;
        FTK_UI_API virtual void setMinSize(const Size2I&);

        //! Get the widget the minimum window size follows.
        FTK_UI_API std::shared_ptr<IWidget> getMinSizeWidget() const;

        //! Set a widget for the minimum window size to follow: the window
        //! is not made smaller than the widget's size hint, where what is
        //! in it would be drawn over each other. With none the minimum is
        //! what setMinSize() was given.
        FTK_UI_API void setMinSizeWidget(const std::shared_ptr<IWidget>&);

        ///@}

        //! Fullscreen
        ///@{

        //! Get whether the window has been set to full screen with
        //! setFullScreen().
        FTK_UI_API bool isFullScreen() const;
        //! Observe whether the window has been set to full screen.
        FTK_UI_API std::shared_ptr<IObservable<bool> > observeFullScreen() const;
        FTK_UI_API virtual void setFullScreen(bool);

        ///@}

        //! Float On Top
        ///@{

        //! Get whether the window is set to float on top of the other windows.
        FTK_UI_API bool isFloatOnTop() const;
        //! Observe whether the window floats on top.
        FTK_UI_API std::shared_ptr<IObservable<bool> > observeFloatOnTop() const;
        FTK_UI_API virtual void setFloatOnTop(bool);

        //! Raise the window above the others and give it the input focus.
        //! Does nothing where there is no window manager to ask.
        FTK_UI_API virtual void raise();

        ///@}

        //! Buffer
        ///@{

        //! Get the size of the window's buffer, in pixels: what the widgets are
        //! laid out and drawn in.
        FTK_UI_API const Size2I& getBufferSize() const;

        //! Get the type of the offscreen buffer the window is drawn into.
        FTK_UI_API WindowBufferType getBufferType() const;
        //! Observe the offscreen buffer type.
        FTK_UI_API std::shared_ptr<IObservable<WindowBufferType> > observeBufferType() const;
        FTK_UI_API void setBufferType(WindowBufferType);

        //! Dithering of what is shown, where the window's surface is eight
        //! bit: a little noise below a step, in a fixed pattern, so that a
        //! gradient drawn with more precision does not band. Only what is
        //! shown: a screenshot or a buffer read is of the picture before
        //! it. Off by default, since it changes what is shown.
        FTK_UI_API bool getDither() const;
        FTK_UI_API std::shared_ptr<IObservable<bool> > observeDither() const;
        FTK_UI_API void setDither(bool);

        ///@}

        //! Display Scale
        ///@{

        //! Get the display scale the window's widgets are sized and drawn at.
        //! The application sets it; see App::getWindowDisplayScale().
        FTK_UI_API float getDisplayScale() const;
        //! Observe the display scale.
        FTK_UI_API std::shared_ptr<IObservable<float> > observeDisplayScale() const;
        FTK_UI_API void setDisplayScale(float);

        //! Get the ratio of the buffer size to the window size, or zero before
        //! the window has a size.
        FTK_UI_API float getContentScale() const;

        ///@}

        //! Key Focus and Text Input
        ///@{

        //! Get the widget with the key focus, or null for none.
        FTK_UI_API std::shared_ptr<IWidget> getKeyFocus() const;
        FTK_UI_API void setKeyFocus(const std::shared_ptr<IWidget>&);
        //! Get the widget after the given one in the order Tab moves the key
        //! focus in: the enabled widgets that accept the focus, in the window's
        //! last child, the one on top. It wraps around, gives the first widget
        //! for one not in the order, and null when the order is empty.
        FTK_UI_API std::shared_ptr<IWidget> getNextKeyFocus(const std::shared_ptr<IWidget>&);
        //! Get the widget before the given one in the key focus order; see
        //! getNextKeyFocus(). It gives the last widget for one not in the
        //! order.
        FTK_UI_API std::shared_ptr<IWidget> getPrevKeyFocus(const std::shared_ptr<IWidget>&);

        //! Get whether the key focus is shown. The focus follows every
        //! interaction, but it is only drawn once the keyboard navigates
        //! it -- a mouse user is not shown focus rings they never asked
        //! for. Tab and Shift+Tab show the focus, and pressing a mouse
        //! button hides it again.
        FTK_UI_API bool isKeyFocusVisible() const;

        //! Was the last press a key, rather than a mouse button or a
        //! finger? A menu opened from the keyboard starts on its first
        //! item; one opened by a pointer starts on nothing.
        FTK_UI_API bool isLastPressKey() const;

        //! Show or hide the key focus, the way Tab and a mouse press do.
        //! Dialogs set this when they open; see IDialog::open().
        FTK_UI_API void setKeyFocusVisible(bool);

        FTK_UI_API bool hasTextInput() const;

        //! Start or stop text input, saying what the text is: a touch
        //! screen's keyboard takes its layout from it.
        FTK_UI_API virtual void setTextInput(bool, TextInputType = TextInputType::Text);

        //! Set the text input area: where an input method places its
        //! candidate window, in framebuffer coordinates.
        FTK_UI_API virtual void setTextInputArea(const Box2I&);

        //! The on-screen keyboard is up: the text area is told again, now
        //! that the keyboard's height is known, so a tablet lifts the window
        //! clear of it whatever order the two arrived in.
        FTK_UI_API virtual void _screenKeyboardShown();

        ///@}

        //! Tooltips
        ///@{

        //! Get whether tooltips are shown in the window.
        FTK_UI_API bool getTooltipsEnabled() const;
        FTK_UI_API void setTooltipsEnabled(bool);

        ///@}

        //! Cursor and Drag and Drop
        ///@{

        //! Get the cursor position.
        FTK_UI_API const V2I& getCursorPos() const;

        //! Set the shape of the mouse cursor. The default implementation
        //! does nothing, for windows with no cursor to show.
        FTK_UI_API virtual void setCursor(CursorShape);

        //! Get whether a drag and drop is in progress. Drag events only
        //! reach the widget under the cursor, so a widget that reacts to a
        //! drag being anywhere near it -- a scroll area moving a drop target
        //! into reach -- asks here.
        FTK_UI_API bool isDragDropActive() const;

        ///@}

        //! Automation
        //!
        //! Working the window without a person at it: tests, screenshot
        //! harnesses, demos, anything that has to press a button and see what
        //! happens. Public rather than protected because the callers are not
        //! all tests -- an application that captures its own screenshots
        //! needs exactly this.
        ///@{

        //! Lay the window out at a size, as a resize from the window system
        //! would.
        //!
        //! Until this happens the window and everything in it has an empty
        //! geometry, and nothing is under the cursor -- so a test that reads a
        //! geometry, or aims at one, is reading and aiming at nothing. It does
        //! not fail; it passes, having checked nothing.
        FTK_UI_API void layout(const Size2I&);

        //! Move the cursor to a position without pressing anything,
        //! for driving hover-dependent behavior from tests.
        FTK_UI_API void hover(const V2I& pos);

        //! Move the cursor there, then press and release a mouse button.
        FTK_UI_API void click(
            const V2I&,
            MouseButton = MouseButton::Left,
            int modifiers = 0);

        //! Move the cursor there and press a button, leaving it held: the
        //! hover() calls that follow reach the pressed widget as a drag,
        //! and release() ends it. This is how a drag is looked at while it
        //! is in progress, which drag() cannot show.
        FTK_UI_API void press(
            const V2I&,
            MouseButton = MouseButton::Left,
            int modifiers = 0);

        //! Move the cursor there and release the button held by press().
        FTK_UI_API void release(
            const V2I&,
            MouseButton = MouseButton::Left,
            int modifiers = 0);

        //! Press at the first point, move through the rest, release.
        //!
        //! Moved in steps between the points rather than jumped, because a
        //! widget that treats a drag as one gesture and a widget that treats
        //! every move as a separate edit look identical from a single move --
        //! and the difference between them is the whole question for undo.
        //! Points beyond the second are how a drag that goes somewhere and
        //! comes back is written.
        FTK_UI_API void drag(
            const std::vector<V2I>&,
            int modifiers = 0,
            bool release = true,
            int holdModifiers = 0);

        //! Make the mouse events that follow a finger's, or a mouse's
        //! again, for the widgets that treat a fingertip differently.
        FTK_UI_API void setTouchInput(bool);

        //! Let go of what press() holds, cancelled rather than released,
        //! the way a second finger landing takes a press away.
        FTK_UI_API void cancelPress();

        //! Move the cursor there and scroll the mouse wheel.
        FTK_UI_API void scroll(
            const V2I& pos,
            const V2F& value,
            int modifiers = 0);

        //! Put two fingers down around a position, then move them by the
        //! pan and pinch them by the zoom, then lift them.
        FTK_UI_API void gesture(
            const V2I& pos,
            const V2F& pan,
            float zoom = 1.F);

        //! Press a key and release it.
        FTK_UI_API void keyPress(Key, int modifiers = 0);

        //! Enter text, the way typing does after the key events: letters
        //! reach a widget as text input, not as key presses.
        FTK_UI_API void text(const std::string&);

        //! Send an input method composition, the way an IME does while
        //! text is being composed; committing is text().
        FTK_UI_API void textEditing(const std::string&, int cursor = 0);

        ///@}

        //! Set the window icon.
        //! 
        //! Icon images should be of type ImageType::RGBA_U8, with no
        //! mirroring, memory alignment of one, and LSB memory endian.
        //!
        //! Window icons are not supported on macOS.
        FTK_UI_API virtual void setIcon(const std::shared_ptr<Image>&);

        //! Get whether the window is drawn without being shown.
        FTK_UI_API bool isOffscreen() const;

        //! Set whether the window is drawn without being shown.
        //!
        //! The widgets still tick and draw into the offscreen buffer, so
        //! screenshot() returns the same picture as it would from a window on
        //! screen. What changes is that there is no window to be clicked,
        //! hovered or raised over, which would otherwise put a highlight or a
        //! tooltip into an automated capture.
        FTK_UI_API void setOffscreen(bool);

        //! Capture a screenshot.
        FTK_UI_API virtual std::shared_ptr<Image> screenshot(const Box2I & = Box2I(0, 0, -1, -1));

        //! Close the window.
        FTK_UI_API virtual void close();

        //! Set the window close callback.
        FTK_UI_API void setCloseCallback(const std::function<void(void)>&);

        //! Set a function called once the window has entered or left full
        //! screen. On macOS the change animates, and setFullScreen() is only
        //! its start: what is drawn during the animation is a snapshot of the
        //! window stretched to the screen.
        FTK_UI_API void setFullScreenCallback(const std::function<void(bool)>&);

        //! Get what the window can show past the white of the user
        //! interface: whether what is drawn above one is shown brighter
        //! than white, by how much, and what white is where that is known.
        FTK_UI_API virtual WindowHDR getHDR() const;

        //! Observe what the window can show past the white of the user
        //! interface. It changes when the window is moved to another
        //! display, or the display's HDR is turned on or off.
        FTK_UI_API std::shared_ptr<IObservable<WindowHDR> > observeHDR() const;

        //! Get the window information.
        FTK_UI_API virtual std::vector<std::pair<std::string, std::string> > getWindowInfo() const;

        FTK_UI_API void setVisible(bool) override;
        FTK_UI_API void childAddEvent(const ChildAddEvent&) override;
        FTK_UI_API void tickEvent(
            bool parentsVisible,
            bool parentsEnabled,
            const TickEvent&) override;
        FTK_UI_API void sizeHintEvent(const SizeHintEvent&) override;
        FTK_UI_API void drawOverlayEvent(const Box2I&, const DrawEvent&) override;

    protected:
        FTK_UI_API virtual void _setSize(
            const Size2I& windowSize,
            const Size2I& bufferSize);

        //! The platform reported the window shown or hidden: update the
        //! widgets without commanding the platform window. The window
        //! flags trail the event queue, so answering these events with
        //! show or hide acts on stale state and feeds back -- hiding the
        //! application on macOS turned into an endless shown/hidden loop.
        FTK_UI_API void _setVisibleFromEvent(bool);

        //! The platform reported what the window can show past white.
        FTK_UI_API void _setHDR(const WindowHDR&);

        //! The platform reported the window entered or left full screen.
        FTK_UI_API void _fullScreenFromEvent(bool);

        //! The platform reported the window moved, resized, maximized or
        //! restored; "maximized" for when it reported it maximized. The
        //! default does nothing.
        FTK_UI_API virtual void _geometryFromEvent(bool maximized = false);

        //! The platform reported the window is on another display, given
        //! by the platform's ID for it. The default does nothing.
        FTK_UI_API virtual void _displayFromEvent(uint32_t);

        //! Get the part of the buffer the widgets are laid out in: the
        //! whole of it, unless the system draws over some of the window,
        //! as a tablet does along its edges. The window is given this as
        //! its geometry, so a subclass laying its own widgets out to the
        //! window's geometry keeps clear as well.
        FTK_UI_API virtual Box2I _getSafeArea(const Box2I&) const;

        // Exported, with the constructor and the recursive draw below: a
        // window outside the library (tlRender's C interface hosts widgets
        // in one) is built on them, and a DLL only hands out what is
        // marked.
        FTK_UI_API virtual void _update(
            const std::shared_ptr<FontSystem>&,
            const std::shared_ptr<IconSystem>&,
            const std::shared_ptr<Style>&);

        FTK_UI_API bool _hasDrawUpdate(const std::shared_ptr<IWidget>&) const;
        FTK_UI_API bool _hasSizeUpdate(const std::shared_ptr<IWidget>&) const;

        bool _key(Key, bool press, int modifiers);
        void _text(const std::string&);
        void _textEditing(const std::string&, int cursor);
        FTK_UI_API void _cursorEnter(bool enter);
        FTK_UI_API void _cursorPos(const V2I&);
        FTK_UI_API void _mouseButton(MouseButton, bool press, int modifiers);
        //! The pen on the surface, how hard it presses, and whether with
        //! its eraser end: stamped on the mouse events that follow, which
        //! are the pen's own since the system sends a pen's movements as a
        //! mouse's.
        FTK_UI_API void _pen(bool down, float pressure, bool eraser = false);
        //! Whether the mouse events that follow are a finger's.
        FTK_UI_API void _touch(bool);
        //! The keyboard modifiers held now, for the mouse moves that follow.
        FTK_UI_API void _keyModifiers(int);
        //! Let go of whatever the mouse pressed, cancelled rather than
        //! released: a button under it does not click. A drag and drop in
        //! flight is dropped nowhere.
        FTK_UI_API void _mouseCancel(bool longPress = false);
        void _scroll(const V2F&, int modifiers);
        FTK_UI_API void _gesture(const V2I& pos, const V2F& pan, float zoom);
        FTK_UI_API void _gestureEnd();
        void _drop(const V2I& pos, const std::shared_ptr<IDragDropData>&);

        FTK_UI_API void _drawEventRecursive(
            const std::shared_ptr<IWidget>&,
            const Box2I&,
            const DrawEvent&);
        void _styleEventRecursive(
            const std::shared_ptr<IWidget>&,
            const StyleEvent&);
        void _sizeHintEventRecursive(
            const std::shared_ptr<IWidget>&,
            const SizeHintEvent&);
        void _clipEventRecursive(
            const std::shared_ptr<IWidget>&,
            const Box2I&,
            bool clipped);

    private:
        enum class UnderCursor
        {
            Hover,
            Tooltip
        };
        std::list<std::shared_ptr<IWidget> > _getUnderCursor(
            UnderCursor,
            const V2I&);
        void _getUnderCursor(
            UnderCursor,
            const std::shared_ptr<IWidget>&,
            const V2I&,
            std::list<std::shared_ptr<IWidget> >&);

        void _hoverUpdate(MouseMoveEvent&);

        bool _contextMenu(const std::list<std::shared_ptr<IWidget> >&);

        std::vector<std::shared_ptr<IWidget> > _getKeyFocusOrder();
        static std::shared_ptr<IWidget> _stepKeyFocus(
            const std::vector<std::shared_ptr<IWidget> >&,
            const std::shared_ptr<IWidget>&,
            bool prev,
            size_t steps);
        void _getKeyFocus(
            const std::shared_ptr<IWidget>&,
            std::list<std::shared_ptr<IWidget> >&);

        void _trace(const std::string&);
        void _closeTooltip();

        friend class App;

        FTK_PRIVATE();
    };
}
