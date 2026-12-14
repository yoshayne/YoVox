#include <juce_audio_processors/juce_audio_processors.h>

// Runs every juce::UnitTest registered anywhere in this binary (that's
// ProcessorTests.cpp below, plus whatever future milestones add) and exits
// non-zero if anything failed, so CI can fail the build on a test failure.
int main (int, char**)
{
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("YoVox"); // our tests only, not JUCE's own internal ones

    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* result = runner.getResult (i);

        if (result->failures > 0)
            return 1;
    }

    return 0;
}
