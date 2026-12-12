// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/VBlankPrivate.h>

#include <ftk/Core/Time.h>

namespace ftk
{
    struct VBlankWatcher::Private
    {};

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

    VBlankWatcher::VBlankWatcher(SDL_Window*, bool) :
        _p(new Private)
    {}

    VBlankWatcher::~VBlankWatcher()
    {}

    bool VBlankWatcher::isActive() const
    {
        return false;
    }

    std::vector<std::chrono::steady_clock::time_point> VBlankWatcher::take()
    {
        return {};
    }
}
