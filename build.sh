#!/usr/bin/env bash
# One-command build: configures (fetching JUCE on first run), builds the plug-in, the tests and
# the offline render tool, then runs the unit tests.
#   ./build.sh            Release build into ./build
#   ./build.sh --install  also copy the VST3 into the user's plug-in folder
#   ./build.sh --qa       also run the offline render QA suite (needs python3 + numpy/scipy)
set -euo pipefail
cd "$(dirname "$0")"

INSTALL=OFF; QA=0
for a in "$@"; do
  case "$a" in
    --install) INSTALL=ON ;;
    --qa) QA=1 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done

GEN=(); command -v ninja >/dev/null 2>&1 && GEN=(-G Ninja)
EXTRA=()
[ -n "${JUCE_DIR:-}" ] && EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$JUCE_DIR")
command -v ccache >/dev/null 2>&1 && EXTRA+=(-DCMAKE_CXX_COMPILER_LAUNCHER=ccache)

cmake -S . -B build "${GEN[@]}" -DCMAKE_BUILD_TYPE=Release -DQS_COPY_AFTER_BUILD=$INSTALL "${EXTRA[@]}"
cmake --build build --config Release --parallel
ctest --test-dir build --output-on-failure -C Release
if [ "$QA" = 1 ]; then python3 tools/qa.py; python3 amalgam/tools/qa.py; python3 spool/tools/qa.py; python3 pbj/tools/qa.py; python3 ripsaw/tools/qa.py; python3 whiteout/tools/qa.py; python3 weft/tools/qa.py; fi
echo
echo "Built: build/Quicksilver_artefacts/Release/VST3/Quicksilver.vst3"
echo "       build/Quicksilver_artefacts/Release/Standalone/"
echo "       build/amalgam/Amalgam_artefacts/Release/VST3/Amalgam.vst3"
echo "       build/amalgam/Amalgam_artefacts/Release/Standalone/"
echo "       build/spool/Spool_artefacts/Release/VST3/Spool.vst3"
echo "       build/spool/Spool_artefacts/Release/Standalone/"
echo "       build/pbj/PBJ_artefacts/Release/VST3/PBJ.vst3"
echo "       build/pbj/PBJ_artefacts/Release/Standalone/"
echo "       build/ripsaw/Ripsaw_artefacts/Release/VST3/Ripsaw.vst3"
echo "       build/ripsaw/Ripsaw_artefacts/Release/Standalone/"
echo "       build/whiteout/Whiteout_artefacts/Release/VST3/Whiteout.vst3"
echo "       build/whiteout/Whiteout_artefacts/Release/Standalone/"
echo "       build/weft/Weft_artefacts/Release/VST3/Weft.vst3"
echo "       build/weft/Weft_artefacts/Release/Standalone/"
