// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/VBlankPrivate.h>

#include <ftk/Core/Time.h>

#include <SDL3/SDL.h>

#include <CoreGraphics/CoreGraphics.h>
#include <CoreVideo/CoreVideo.h>
#include <mach/mach_time.h>

#include <mutex>

// CVDisplayLink is deprecated from macOS 15 for CADisplayLink, which needs
// a view or a screen and macOS 14; it still works, and macOS 12 is the
// minimum.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace ftk
{
    namespace
    {
        //! The CoreGraphics display a window is on: SDL's display, matched
        //! by its position on the desktop.
        CGDirectDisplayID findDisplay(SDL_Window* window)
        {
            SDL_Rect rect;
            const SDL_DisplayID id = SDL_GetDisplayForWindow(window);
            if (id && SDL_GetDisplayBounds(id, &rect))
            {
                CGDirectDisplayID ids[16];
                uint32_t count = 0;
                if (kCGErrorSuccess == CGGetActiveDisplayList(16, ids, &count))
                {
                    for (uint32_t i = 0; i < count; ++i)
                    {
                        const CGRect bounds = CGDisplayBounds(ids[i]);
                        if (static_cast<int>(bounds.origin.x) == rect.x &&
                            static_cast<int>(bounds.origin.y) == rect.y)
                        {
                            return ids[i];
                        }
                    }
                }
            }
            return CGMainDisplayID();
        }
    }

    bool getVBlankPrimary()
    {
        return false;
    }

    bool waitVBlank(const std::chrono::steady_clock::time_point& until)
    {
        const auto now = std::chrono::steady_clock::now();
        if (until > now)
        {
            sleep(std::chrono::duration_cast<std::chrono::microseconds>(until - now));
        }
        return false;
    }

    struct VBlankWatcher::Private
    {
        SDL_Window* window = nullptr;
        CVDisplayLinkRef link = nullptr;
        CGDirectDisplayID display = 0;
        std::chrono::steady_clock::time_point displayTime;
        mach_timebase_info_data_t timebase = { 1, 1 };

        mutable std::mutex mutex;
        std::vector<std::chrono::steady_clock::time_point> vblanks;
        std::chrono::steady_clock::time_point latest;
    };

    VBlankWatcher::VBlankWatcher(SDL_Window* window, bool) :
        _p(new Private)
    {
        Private* p = _p.get();
        p->window = window;
        mach_timebase_info(&p->timebase);
        p->display = findDisplay(window);
        p->displayTime = std::chrono::steady_clock::now();
        if (kCVReturnSuccess != CVDisplayLinkCreateWithCGDisplay(p->display, &p->link))
        {
            p->link = nullptr;
            return;
        }
        CVDisplayLinkSetOutputCallback(
            p->link,
            [](CVDisplayLinkRef,
                const CVTimeStamp* inNow,
                const CVTimeStamp*,
                CVOptionFlags,
                CVOptionFlags*,
                void* context) -> CVReturn
            {
                // The refresh the callback is for, on the steady clock: the
                // host time is mach_absolute_time()'s, taken back from now.
                Private* p = static_cast<Private*>(context);
                const auto now = std::chrono::steady_clock::now();
                const uint64_t host = mach_absolute_time();
                const int64_t ticks =
                    static_cast<int64_t>(host) - static_cast<int64_t>(inNow->hostTime);
                const int64_t ns = ticks * p->timebase.numer / p->timebase.denom;
                const auto vblank = now - std::chrono::nanoseconds(ns);
                std::lock_guard<std::mutex> lock(p->mutex);
                p->vblanks.push_back(vblank);
                if (p->vblanks.size() > 8)
                {
                    p->vblanks.erase(p->vblanks.begin());
                }
                p->latest = now;
                return kCVReturnSuccess;
            },
            p);
        CVDisplayLinkStart(p->link);
    }

    VBlankWatcher::~VBlankWatcher()
    {
        if (_p->link)
        {
            CVDisplayLinkStop(_p->link);
            CVDisplayLinkRelease(_p->link);
        }
    }

    bool VBlankWatcher::isActive() const
    {
        std::lock_guard<std::mutex> lock(_p->mutex);
        return std::chrono::steady_clock::now() - _p->latest < std::chrono::milliseconds(100);
    }

    std::vector<std::chrono::steady_clock::time_point> VBlankWatcher::take()
    {
        Private* p = _p.get();
        if (p->link)
        {
            // The window can be moved to another display.
            const auto now = std::chrono::steady_clock::now();
            if (now - p->displayTime > std::chrono::seconds(1))
            {
                p->displayTime = now;
                const CGDirectDisplayID display = findDisplay(p->window);
                if (display != p->display)
                {
                    p->display = display;
                    CVDisplayLinkSetCurrentCGDisplay(p->link, display);
                    std::lock_guard<std::mutex> lock(p->mutex);
                    p->vblanks.clear();
                }
            }
        }
        std::lock_guard<std::mutex> lock(p->mutex);
        std::vector<std::chrono::steady_clock::time_point> out;
        out.swap(p->vblanks);
        return out;
    }
}
