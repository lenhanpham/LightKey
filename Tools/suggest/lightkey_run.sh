#!/bin/bash
# LightKey's suggestion bar for a cases file (iOS/Tests/SuggestionBenchTests, the real keyboard in English):
#   Tools/suggest/lightkey_run.sh <sim udid> <cases.json> <out.jsonl>
set -euo pipefail
cases="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
out="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
log="${out%.jsonl}.log"
cd "$(dirname "$0")/../../iOS"
xcodegen generate -q
TEST_RUNNER_CASES="$cases" xcodebuild test -project LightKeyiOS.xcodeproj -scheme LightKey \
  -destination "id=$1" -derivedDataPath "${TMPDIR:-/tmp}/vksuggest-dd" -only-testing:LightKeyTests/SuggestionBenchTests \
  CODE_SIGNING_ALLOWED=NO > "$log" 2>&1 || { tail -20 "$log"; exit 1; }
grep "^LIGHTKEY$(printf '\t')" "$log" | cut -f2- > "$out"
echo "$(wc -l < "$out") cases read → $out"
