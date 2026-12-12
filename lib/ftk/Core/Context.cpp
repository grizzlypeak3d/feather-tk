// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/Core/Context.h>

#include <ftk/Core/DiagSystem.h>
#include <ftk/Core/FontSystem.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/ImageIO.h>
#include <ftk/Core/OS.h>
#include <ftk/Core/Timer.h>
#include <ftk/Core/Version.h>

namespace ftk
{
    void Context::_init()
    {
        _logSystem = LogSystem::create(shared_from_this());
        addSystem(_logSystem);

        _logSystem->print(
            "ftk::Context",
            Format("ftk version: {0}").arg(FTK_VERSION_FULL));

        const auto sysInfo = getSysInfo();
        _logSystem->print(
            "ftk::Context",
            Format(
                "System information:\n"
                "    * Name:      {0}\n"
                "    * Cores:     {1}\n"
                "    * RAM:       {2}GB\n"
                "    * Locale:    {3}\n"
                "    * Code page: {4}").
            arg(sysInfo.name).
            arg(sysInfo.cores).
            arg(sysInfo.ramGB).
            arg(sysInfo.locale).
            arg(sysInfo.codePage).
            str() +
            (!sysInfo.desktop.empty() ?
                Format("\n    * Desktop:   {0}").arg(sysInfo.desktop).str() :
                std::string()));

        addSystem(TimerSystem::create(shared_from_this()));
        addSystem(DiagSystem::create(shared_from_this()));
        addSystem(FontSystem::create(shared_from_this()));
        addSystem(ImageIO::create(shared_from_this()));
    }

    Context::~Context()
    {
        shutdown();
    }

    std::shared_ptr<Context> Context::create()
    {
        auto out = std::shared_ptr<Context>(new Context);
        out->_init();
        return out;
    }

    void Context::addSystem(const std::shared_ptr<IBaseSystem>& system)
    {
        _systems.push_front(system);
        _systemTimes[system] = std::chrono::steady_clock::now();
    }

    const std::list<std::shared_ptr<IBaseSystem> >& Context::getSystems() const
    {
        return _systems;
    }

    std::shared_ptr<IBaseSystem> Context::getSystemByName(const std::string& name) const
    {
        std::shared_ptr<IBaseSystem> out;
        for (const auto& system : _systems)
        {
            if (name == system->getName())
            {
                out = system;
                break;
            }
        }
        return out;
    }

    void Context::log(const std::string& prefix, const std::string& value, LogType type)
    {
        _logSystem->print(prefix, value, type);
    }

    void Context::shutdown()
    {
        // Stops the threads and leaves the systems in place. They are still
        // referenced by whatever is being torn down around them, and one of
        // them is the log system that the rest talk to on their way out.
        // Stopped newest first, so a system still using an older one is
        // stopped before it; systems are pushed to the front of the list.
        for (const auto& system : _systems)
        {
            system->shutdown();
        }
    }

    void Context::tick()
    {
        const auto now = std::chrono::steady_clock::now();
        // A new frame time is a new frame to choose, however soon after
        // the last tick: the loop can go round twice within a millisecond
        // (a pass just before a display's refresh that presents nothing,
        // and the one after it), and a player not ticked in the second
        // had no frame for that refresh. Only the systems that tick each
        // frame as it is: one that ticks each second still does.
        const bool frameTimeChanged = _frameTime && _frameTime != _tickFrameTime;
        _tickFrameTime = _frameTime;
        const auto framePeriod = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::duration<double>(_framePeriod));
        for (auto& i : _systemTimes)
        {
            const auto tickTime = i.first->getTickTime();
            if (tickTime > std::chrono::milliseconds(0) &&
                ((frameTimeChanged && tickTime <= framePeriod) ||
                    (i.second + tickTime) <= now))
            {
                i.first->tick();
                i.second = now;
            }
        }
    }

    void Context::setFrameTime(
        const std::optional<std::chrono::steady_clock::time_point>& value,
        double period)
    {
        _frameTime = value;
        _framePeriod = value ? period : 0.0;
    }

    double Context::getFramePeriod() const
    {
        return _framePeriod;
    }

    const std::optional<std::chrono::steady_clock::time_point>& Context::getFrameTime() const
    {
        return _frameTime;
    }

    bool Context::isBusy() const
    {
        for (const auto& system : _systems)
        {
            if (system->isBusy())
            {
                return true;
            }
        }
        return false;
    }
}
