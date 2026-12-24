#include "engine/diagnostics/LogWriter.h"

#include <cstdlib>
#include <exception>
#include <format>

namespace Mdk::Engine::Diagnostics
{
    void LogWriter::Write(std::string_view value)
    {
        std::lock_guard guard(_lock);
        // The log file has it all; a terminal the game was started from stays clean.
        if (!_inner.IsTerminal() || !_ring.HasFile())
        {
            _inner.Write(value);
        }

        for (char c : value)
        {
            Collect(c);
        }
    }

    void LogWriter::Collect(char c)
    {
        if (c == '\r')
        {
            return;
        }

        if (c != '\n')
        {
            _line += c;
            return;
        }

        _ring.Add(_line);
        _line.clear();
    }

    LogRing& Log::Capture(int capacity)
    {
        if (_ring != nullptr)
        {
            return *_ring;
        }

        _ring = new LogRing(capacity);
        Console::SetOut(new LogWriter(Console::Out(), *_ring));
        _terminal = Console::Error().IsTerminal() ? &Console::Error() : nullptr;
        Console::SetError(new LogWriter(Console::Error(), *_ring));
        WatchCrashes();
        return *_ring;
    }

    void Log::WatchCrashes()
    {
        // C++ has no unhandled-exception event: the terminate handler logs, then aborts.
        std::set_terminate([]
        {
            std::string what = "unknown";
            if (auto current = std::current_exception())
            {
                try
                {
                    std::rethrow_exception(current);
                }
                catch (const std::exception& e)
                {
                    what = e.what();
                }
                catch (...)
                {
                }
            }

            const auto line = std::format("Unhandled exception: {}", what);
            Console::Error().WriteLine(line);
            // A crash is told on the terminal too.
            if (_terminal != nullptr && _ring->HasFile())
            {
                _terminal->WriteLine(line);
            }

            std::abort();
        });
    }
}
