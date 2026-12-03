#!/usr/bin/env bash
# Audio Reaction System
# Cem Akkaya | https://www.cemakkaya.com

set -euo pipefail

Device="${AUDIO_DEVICE:-plughw:CARD=Device,DEV=0}"
if [[ "${1:-}" == "--device" ]]; then
    if [[ $# -lt 2 || -z "$2" ]]; then
        echo "Usage: ./listen.sh [--device ALSA_DEVICE] [threshold] [repeat_seconds] [match_delay_seconds]" >&2
        exit 2
    fi
    Device="$2"
    shift 2
fi

if [[ $# -gt 3 ]]; then
    echo "Usage: ./listen.sh [--device ALSA_DEVICE] [threshold] [repeat_seconds] [match_delay_seconds]" >&2
    exit 2
fi

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

if [[ ! -f samples/Sample.wav ]]; then
    echo "Missing samples/Sample.wav. Record a sample before listening." >&2
    exit 1
fi

if [[ -x ./AudioLevelMonitor ]]; then
    Monitor=./AudioLevelMonitor
elif [[ -x ./cmake-build-audio/AudioLevelMonitor ]]; then
    Monitor=./cmake-build-audio/AudioLevelMonitor
else
    echo "AudioLevelMonitor was not found. Build the project first." >&2
    exit 1
fi

echo "Listening on ALSA device: $Device" >&2
arecord -D "$Device" -q -f S16_LE -r 16000 -c 1 -t raw | "$Monitor" listen "$@"
