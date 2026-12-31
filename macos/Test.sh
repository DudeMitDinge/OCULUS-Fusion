#!/bin/bash
# Installs only on the fresh GitHub-hosted CI machine.
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" == true && "${RUNNER_ENVIRONMENT:-}" == github-hosted ]] || exit 1
build="$PWD/out/mac"
host="$build/FusionCheck_artefacts/Release/FusionCheck"
plugins=/Library/Audio/Plug-Ins
vst="VST3/OCULUS Fusion.vst3"
au="Components/OCULUS Fusion.component"
for relative in "$vst" "$au"; do
    test ! -e "$plugins/$relative"
    test ! -e "$HOME$plugins/$relative"
done
sudo installer -pkg "$build"/package/*.pkg -target /
for relative in "$vst" "$au"; do
    diff -r "$build/stage/$relative" "$plugins/$relative"
    codesign --verify --strict --all-architectures --verbose=2 "$plugins/$relative"
done

# Allow the system registrar to discover the newly installed AU.
for attempt in {1..15}; do
    auval -a > "$build/components.txt"
    if grep -E 'aumf +OcFu +Ocul' "$build/components.txt"; then break; fi
    sleep 2
done
auval -v aumf OcFu Ocul | tee "$build/auval.txt"
grep -q 'AU VALIDATION SUCCEEDED' "$build/auval.txt"

lipo "$host" -verify_arch arm64 x86_64
for cpu in arm64 x86_64; do
    if [[ "$cpu" == x86_64 ]] && ! arch -x86_64 /usr/bin/true; then
        echo "::warning::Rosetta unavailable. Intel binaries checked statically only."
        continue
    fi
    echo "Testing installed plug-ins as $cpu"
    mkdir "$build/$cpu"
    cd "$build/$cpu"

    export OCULUS_FUSION_PROFILE="$build/$cpu/profile"
    arch "-$cpu" "$host" "$plugins/$vst" | tee VST3.txt
    grep -qx PASS VST3.txt
    arch "-$cpu" "$host" "AudioUnit:Effects/aumf,OcFu,Ocul" | tee AudioUnit.txt
    grep -qx PASS AudioUnit.txt
    shasum -a 256 VST3.f32 AudioUnit.f32
    python3 - <<'PY'
import array
def read(p):
    data=array.array('f')
    with open(p,'rb') as f: data.frombytes(f.read())
    return data
a,b=read('VST3.f32'),read('AudioUnit.f32')
assert len(a)==len(b)>0
error=max(abs(x-y) for x,y in zip(a,b))
print('AU vs VST3 maximum sample difference',error)
assert error < 2e-5
PY
done
