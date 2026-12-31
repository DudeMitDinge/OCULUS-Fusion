#pragma once
#include <juce_core/juce_core.h>

namespace fusion {
// The isolated player and test hosts may point at a separate local profile.
// The normal plugin uses the same per-user directory as the preset library.
inline juce::File profileDirectory() {
    const auto path=juce::SystemStats::getEnvironmentVariable("OCULUS_FUSION_PROFILE",{});
    if (path.isNotEmpty() && juce::File::isAbsolutePath(path)) return juce::File(path);
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("OCULUS").getChildFile("Fusion");
}
}
