// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <chrono>
#include <map>
#include <string>

namespace ftk
{
    //! Where a window's frame goes, for the loop's log
    //! (FTK_LOG_FRAME_PER_WINDOW): filled in while a window is ticked,
    //! laid out and drawn, and cleared by the loop once it has printed it.
    struct FrameLog
    {
        bool enabled = false;

        //! Milliseconds in each widget's own tick and draw events, by
        //! object name.
        std::map<std::string, double> ticks;
        std::map<std::string, double> draws;

        //! The widgets that asked for the layout, by object name.
        std::string sizeBy;

        //! Milliseconds in the window's layout, in drawing its widgets,
        //! in the renderer's end, in acquiring the swapchain and in
        //! submitting.
        double size = 0.0;
        double draw = 0.0;
        double end = 0.0;
        double acquire = 0.0;
        double submit = 0.0;

        void clear();

        //! The costliest of a list, as text.
        static std::string top(const std::map<std::string, double>&, size_t count);
    };

    //! Get the frame log.
    FrameLog& getFrameLog();

    //! Get milliseconds between two times.
    inline double getFrameLogMs(
        const std::chrono::steady_clock::time_point& a,
        const std::chrono::steady_clock::time_point& b)
    {
        return std::chrono::duration<double, std::milli>(b - a).count();
    }
}
