#include <juce_audio_processors/juce_audio_processors.h>

// Runs every juce::UnitTest registered anywhere in this binary (that's
// ProcessorTests.cpp below, plus whatever future milestones add) and exits
// non-zero if anything failed, so CI can fail the build on a test failure.
int main (int, char**)
{
    juce::UnitTestRunner runner;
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
