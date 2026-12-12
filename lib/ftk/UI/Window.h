// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <chrono>
#include <optional>

#include <ftk/UI/Export.h>
#include <ftk/UI/IWindow.h>

namespace ftk
{
    //! Window.
    class FTK_UI_API_TYPE Window : public IWindow
    {
    protected:
        FTK_UI_API void _init(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<App>&,
            const std::string& title,
            const Size2I&,
            int screen = -1);

        FTK_UI_API Window();

    public:
        FTK_UI_API virtual ~Window();

        //! Create a new window. The screen is an index into the monitors,
        //! or -1 for wherever the system puts a window; see
        //! gl::Window::create().
        FTK_UI_API static std::shared_ptr<Window> create(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<App>&,
            const std::string& title,
            const Size2I& = Size2I(1280, 960),
            int screen = -1);

        FTK_UI_API uint32_t getID() const override;
        FTK_UI_API float getSystemDisplayScale() const override;
        FTK_UI_API float getPixelDensity() const override;
        FTK_UI_API int getScreen() const override;
        FTK_UI_API void setTitle(const std::string&) override;
        FTK_UI_API void setSize(const Size2I&) override;
        FTK_UI_API void setMinSize(const Size2I&) override;
        FTK_UI_API void setFullScreen(bool) override;

        //! Get the window position, in screen coordinates; zero where the
        //! platform keeps it to itself.
        FTK_UI_API V2I getPos() const;

        //! Set the window position. The window is kept on the screen.
        FTK_UI_API void setPos(const V2I&);

        //! Get whether the window is maximized.
        FTK_UI_API bool isMaximized() const;

        //! Set whether the window is maximized.
        FTK_UI_API void setMaximized(bool);

        //! Get the position and size the window has when it is neither
        //! maximized nor full screen: what to remember it by.
        FTK_UI_API Box2I getNormalGeometry() const;

        FTK_UI_API void setFloatOnTop(bool) override;
        FTK_UI_API void raise() override;
        FTK_UI_API void setCursor(CursorShape) override;
        FTK_UI_API void setTextInput(bool, TextInputType) override;
        FTK_UI_API void setTextInputArea(const Box2I&) override;
        FTK_UI_API void _screenKeyboardShown() override;
        FTK_UI_API void setIcon(const std::shared_ptr<Image>&) override;
        FTK_UI_API std::shared_ptr<Image> screenshot(const Box2I& = Box2I(0, 0, -1, -1)) override;
        FTK_UI_API WindowHDR getHDR() const override;
        FTK_UI_API std::vector<std::pair<std::string, std::string> > getWindowInfo() const override;

        FTK_UI_API Size2I getSizeHint() const override;
        FTK_UI_API void setGeometry(const Box2I&) override;

        //! The time of the refresh this window's frame being made is for,
        //! where it is not the one the context gives
        //! (Context::getFrameTime()): with each window choosing its own
        //! frame (FTK_FRAME_PER_WINDOW), a window on another display than
        //! the one the playback clock follows. Nothing otherwise.
        FTK_UI_API const std::optional<std::chrono::steady_clock::time_point>& getFrameTime() const;

    protected:
        FTK_UI_API Box2I _getSafeArea(const Box2I&) const override;

    public:
        FTK_UI_API void setVisible(bool) override;
        FTK_UI_API void drawEvent(const Box2I&, const DrawEvent&) override;

        FTK_UI_API void _geometryFromEvent(bool maximized = false) override;
        FTK_UI_API void _displayFromEvent(uint32_t) override;

    protected:
        FTK_UI_API void _makeCurrent();
        void _clearCurrent();

        FTK_UI_API void _update(
            const std::shared_ptr<FontSystem>&,
            const std::shared_ptr<IconSystem>&,
            const std::shared_ptr<Style>&) override;

    private:
        void _updateGPU(
            const std::shared_ptr<FontSystem>&,
            const std::shared_ptr<IconSystem>&,
            const std::shared_ptr<Style>&,
            bool draw);

        //! Present each refresh, drawn or not: the buffer as it was drawn
        //! last when nothing changed. A present waits for the display, so
        //! the application's loop runs once a refresh, in step with it.
        void _setPresentEveryRefresh(bool);

        //! Whether a present waits for the display; see
        //! gl::Window::setSwapWait().
        void _setSwapWait(bool);

        //! The display's refreshes, as the window's presents mark them: a
        //! present waits for the display, so it returns just after one.
        //! The estimate keeps to the earliest returns, which are the ones
        //! nearest the refresh, and follows the display's rate.
        void _presented();

        //! The refresh nearest the given time plus a number of refresh
        //! periods, from the estimate; nothing until a present has marked
        //! one. Nearest rather than first after, since the returns the
        //! estimate is made of fall either side of it.
        std::optional<std::chrono::steady_clock::time_point> _nearestRefresh(
            const std::chrono::steady_clock::time_point&,
            double periods) const;

        //! Each window choosing its own frame (see App::tick()): this
        //! one's frame time, whether it is held from presenting this
        //! iteration, the refresh a present this iteration is for, and the
        //! one the last present was for.
        void _setFrameTime(const std::optional<std::chrono::steady_clock::time_point>&);
        void _setPresentHeld(bool);
        void _setPresentLabel(const std::optional<std::chrono::steady_clock::time_point>&);
        const std::optional<std::chrono::steady_clock::time_point>& _presentedLabel() const;

        //! When the last present was made, and the refresh it was meant
        //! for, for the loop's log (FTK_LOG_FRAME_PER_WINDOW).
        const std::optional<std::chrono::steady_clock::time_point>& _presentedTime() const;
        const std::optional<std::chrono::steady_clock::time_point>& _presentedFor() const;

        //! The period of the display the window is on, in seconds.
        double _displayPeriod();

        //! Watch the vertical blanks of the display the window is on,
        //! where the system gives them. Returns whether they are coming
        //! in.
        bool _watchRefreshes();

        //! Whether a present made after a refresh returns without waiting
        //! for the next: the GPU renderer's, and on Windows OpenGL's, which
        //! is queued. OpenGL's synced swap waits on macOS.
        bool _presentsWithoutWaiting() const;

        //! Set whether the refresh estimate is kept from the display's
        //! vertical blanks (_foldWatchedRefreshes()) rather than from when
        //! the window's presents return, for a window that is not waited
        //! on.
        void _setRefreshesWatched(bool);
        void _foldWatchedRefreshes();

        void _updatePeriod(bool vblankPrimary);
        void _foldRefreshes(const std::vector<std::chrono::steady_clock::time_point>&);

        friend class App;

        FTK_PRIVATE();
    };
}
