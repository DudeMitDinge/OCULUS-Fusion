# Build Fusion on macOS

Use Xcode with the macOS SDK, CMake 3.22 or later, Ninja, Python 3 and the bundled JUCE sources. Run these commands in a fresh checkout from the repository root.

~~~sh
cmake -S Plugin -B out/mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DJUCE_DIR="$PWD/JUCE-9.0.7" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
  '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build out/mac --parallel 3 --target OculusFusion_VST3 OculusFusion_AU FusionCheck
bash macos/Package.sh
~~~

Both plug-ins are signed ad hoc. The unsigned, unnotarized package in out/mac/package targets the system VST3 and Components folders under /Library/Audio/Plug-Ins. It contains the plug-ins and license notices. No source ZIP or installer scripts are included.

The [macOS workflow](../.github/workflows/macos.yml) checks the architecture slices and expanded package, installs only on a fresh GitHub-hosted runner, and runs auval and the [offline host](../Plugin/Check.cpp). The host checks a stereo key, editor creation, audio processing, state recall, MIDI triggering and latency. It compares AU and VST3 output on each architecture that the runner can execute. Rosetta testing does not replace testing on physical Intel hardware.
