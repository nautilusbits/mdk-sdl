#include <random>
#include <string>
#include <vector>

#include <doctest.h>

#include "core/Console.h"
#include "core/Files.h"
#include "engine/diagnostics/LogRing.h"
#include "engine/diagnostics/LogWriter.h"

using namespace Mdk;
using namespace Mdk::Engine::Diagnostics;

// The log the console shows: the last lines printed, still written to the output.

namespace
{
    // System.IO.StringWriter.
    class StringWriter final : public TextWriter
    {
    public:
        void Write(std::string_view text) override { Text += text; }

        std::string Text;
    };
}

TEST_CASE("LogTests.RingKeepsTheLastLines")
{
    LogRing ring(3);
    for (const char* line : {"a", "b", "c", "d"})
    {
        ring.Add(line);
    }

    CHECK(ring.Lines() == std::vector<std::string>{"b", "c", "d"});
    CHECK(ring.Lines(2) == std::vector<std::string>{"c", "d"});
    ring.Clear();
    CHECK(ring.Lines().empty());
}

TEST_CASE("LogTests.WriterCopiesWholeLinesToTheRing")
{
    LogRing ring(10);
    StringWriter output;
    LogWriter writer(output, ring);

    // Parts of a line wait for its end; \r\n ends a line too.
    writer.Write("Level 3: ");
    writer.Write(std::to_string(42));
    writer.WriteLine(" arenas");
    writer.Write("one\r\ntwo\nthree");

    CHECK(output.Text == "Level 3: 42 arenas\none\r\ntwo\nthree");
    CHECK(ring.Lines() == std::vector<std::string>{"Level 3: 42 arenas", "one", "two"});
}

TEST_CASE("LogTests.RingWritesItsLinesToAFile")
{
    std::random_device random;
    auto path = Path::Combine(Path::GetTempPath(), "mdk_log_" + std::to_string(random()) + std::to_string(random()) + ".log");
    LogRing ring(10);
    ring.Add("before");

    // The lines kept so far, then each new one as it comes.
    ring.WriteTo(path);
    ring.Add("after");
    ring.Close();

    CHECK(File::ReadAllLines(path) == std::vector<std::string>{"before", "after"});
    File::Delete(path);
}

namespace
{
    // An output that keeps what it's given, as a terminal's window or a redirected one.
    class Kept final : public TextWriter
    {
        bool _terminal;

    public:
        std::string Text;

        explicit Kept(bool terminal) : _terminal(terminal) {}

        void Write(std::string_view text) override { Text += text; }
        bool IsTerminal() const override { return _terminal; }
    };
}

// Once mdk.log is open, a terminal is left alone; a redirected output (tests parse it) isn't.
TEST_CASE("LogTests.TheLogFileSparesTheTerminal")
{
    auto path = (std::filesystem::temp_directory_path() / "mdk-log-terminal.log").string();
    LogRing ring(10);
    Kept terminal(true);
    Kept pipe(false);
    LogWriter toTerminal(terminal, ring);
    LogWriter toPipe(pipe, ring);

    toTerminal.WriteLine("before");
    ring.WriteTo(path);
    toTerminal.WriteLine("during");
    toPipe.WriteLine("during");
    ring.Close();
    toTerminal.WriteLine("after");

    CHECK(terminal.Text == "before\nafter\n");
    CHECK(pipe.Text == "during\n");
    CHECK(ring.Lines().size() == 4);
    std::filesystem::remove(path);
}
