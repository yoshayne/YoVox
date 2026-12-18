#include <juce_audio_processors/juce_audio_processors.h>

#include <iostream>

namespace
{
    // JUCE's default log goes to the debugger on Windows (nothing reaches
    // the CI log there), so print every line to the console, flushed, so
    // a crash shows which test was running.
    class ConsoleRunner final : public juce::UnitTestRunner
    {
    public:
        void logMessage (const juce::String& message) override
        {
            std::cout << message << std::endl;
        }
    };

    // If a test crashes, print what crashed and where (function names and
    // lines come from the test program's debug symbols), so the CI log
    // shows the cause instead of a bare "SegFault".
    void printCrash (void* platformInfo)
    {
        std::cout << "\n*** YoVoxTests crashed";
       #if JUCE_WINDOWS
        // platformInfo is an EXCEPTION_POINTERS*: its first member points to
        // the EXCEPTION_RECORD, which starts with the exception code
        // (C0000005 = access violation, C00000FD = stack overflow).
        if (platformInfo != nullptr)
            std::cout << " (exception code " << juce::String::toHexString ((int) **static_cast<unsigned long**> (platformInfo)) << ")";
       #else
        juce::ignoreUnused (platformInfo);
       #endif
        std::cout << ". Stack:\n" << juce::SystemStats::getStackBacktrace() << std::endl;
    }
}

// Runs every juce::UnitTest registered anywhere in this binary (that's
// ProcessorTests.cpp below, plus whatever future milestones add) and exits
// non-zero if anything failed, so CI can fail the build on a test failure.
int main (int, char**)
{
    juce::SystemStats::setApplicationCrashHandler (printCrash);

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);

    // YOVOX_TEST_FILTER=<text> runs only the test groups whose name contains
    // <text> (handy while working on one module); unset runs everything.
    const auto filter = juce::SystemStats::getEnvironmentVariable ("YOVOX_TEST_FILTER", {});

    if (filter.isEmpty())
    {
        runner.runTestsInCategory ("YoVox"); // our tests only, not JUCE's own internal ones
    }
    else
    {
        juce::Array<juce::UnitTest*> selected;
        // Tools (category YoVoxTools, e.g. the preset audition) run only when
        // named by the filter, never in the normal run.
        for (const auto* category : { "YoVox", "YoVoxTools" })
            for (auto* test : juce::UnitTest::getTestsInCategory (category))
                if (test->getName().containsIgnoreCase (filter))
                    selected.add (test);
        runner.runTests (selected);
    }

    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* result = runner.getResult (i);

        if (result->failures > 0)
            return 1;
    }

    return 0;
}
