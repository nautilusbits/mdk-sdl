#include "game/RideTest.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

#include "core/Console.h"
#include "core/DotNet.h"
#include "engine/platform/Input.h"
#include "game/kurt/Kurt.h"
#include "game/scripts/Bomber.h"
#include "game/scripts/Rides.h"
#include "game/scripts/ScriptRuntime.h"
#include "game/Viewer.h"

namespace Mdk::Game
{
    using Engine::Platform::Input;
    using Engine::Platform::Key;
    using Scripts::ScriptRuntime;

    TeleportTarget TeleportTarget::Parse(const std::string& text)
    {
        // The arena and x, y, z; the yaw may follow.
        constexpr size_t PlaceParts = 4;
        constexpr size_t YawPart = PlaceParts;
        auto parts = Str::Split(text, ',');
        if (parts.size() < PlaceParts || parts.size() > YawPart + 1)
        {
            throw FormatException("--teleport=ARENA,x,y,z[,yaw]: " + text);
        }

        std::vector<float> v;
        for (size_t i = 1; i < parts.size(); i++)
        {
            v.push_back(Str::ParseFloat(parts[i]));
            if (!std::isfinite(v.back()))
            {
                throw FormatException("--teleport: " + parts[i]);
            }
        }

        auto target = TeleportTarget{ parts[0], Vector3(v[0], v[1], v[2]) };
        if (parts.size() > YawPart)
        {
            target.Yaw = v.back();
        }

        return target;
    }

    void RideTest::Step(Kurt::Kurt& kurt, ScriptRuntime& scripts, Input& input, float time)
    {
        if (time < _options.Delay)
        {
            return;
        }

        if (!_started)
        {
            _started = true;
            Start(scripts);
        }

        if (_options.Bomber.has_value())
        {
            StepBomber(kurt, scripts, input, time, *_options.Bomber);
        }
    }

    void RideTest::Report(ScriptRuntime& scripts)
    {
        if (auto ridden = scripts.Rides->Ridden)
        {
            Console::WriteLine(std::format("riding {}", ridden->TypeName));
        }

        if (auto bomber = scripts.Rides->Bomber)
        {
            Console::WriteLine(std::format("bomber view {:.1f}, locked {}, bombs {}", bomber->ViewHeight, bomber->Locked() ? "true" : "false",
                bomber->BombsLeft));
        }
    }

    void RideTest::Start(ScriptRuntime& scripts)
    {
        if (_options.Teleport.has_value())
        {
            scripts.TeleportKurt(_options.Teleport->Arena, _options.Teleport->Position, _options.Teleport->Yaw);
        }

        if (_options.Kill.has_value())
        {
            if (auto killed = scripts.FindObjectNamed(*_options.Kill))
            {
                scripts.Kill(*killed);
            }
        }

        if (_options.Ride.has_value())
        {
            if (auto walker = scripts.FindObjectNamed(*_options.Ride))
            {
                scripts.Rides->RideWalker(*walker);
            }
        }
    }

    void RideTest::StepBomber(Kurt::Kurt& kurt, ScriptRuntime& scripts, Input& input, float time, BomberTest test)
    {
        if (!_called && time >= _options.Delay + BomberCallDelay)
        {
            _called = true;
            scripts.HitGroup(BomberArena, BomberCallGroup, 1, ScriptRuntime::HitChainGun, 0);
        }

        if (_called && !_boarded)
        {
            auto found = std::find_if(scripts.Objects.begin(), scripts.Objects.end(),
                [](const auto& o) { return o->TypeName == "XE" && (o->Flags & Scripts::Rides::FlagRideable) != 0; });
            if (found != scripts.Objects.end())
            {
                auto& xe = **found;
                _boarded = true;
                auto top = scripts.GetWorldBounds(xe).Max.Z;
                auto feet = xe.Position;
                feet.Z = top + AboveXe;
                kurt.Teleport(feet, kurt.Yaw);
            }
        }

        if (test != BomberTest::Drop || scripts.Rides->Bomber == nullptr || scripts.Rides->Bomber->Locked())
        {
            return;
        }

        _fireSteps = _fireSteps < 0 ? FireSteps : Math::Max(_fireSteps - 1, 0);
        input.Hold(Key::Fire, _fireSteps > 0 ? Input::State::Down : Input::State::Up);
    }
}
