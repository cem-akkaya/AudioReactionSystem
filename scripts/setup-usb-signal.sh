#!/usr/bin/env bash
# Audio Reaction System
# Cem Akkaya | https://www.cemakkaya.com

set -euo pipefail

Gadget=/sys/kernel/config/usb_gadget/audio_reaction_signal
InstalledScript=/usr/local/sbin/audio-reaction-signal
ServiceFile=/etc/systemd/system/audio-reaction-signal.service

if [[ $EUID -ne 0 ]]; then
    echo "Run this script with sudo." >&2
    exit 1
fi

if [[ "${1:-}" == "--start" ]]; then
    modprobe libcomposite
    mkdir -p /sys/kernel/config
    if ! mountpoint -q /sys/kernel/config; then
        mount -t configfs configfs /sys/kernel/config
    fi

    for Attempt in {1..50}; do
        Controllers=(/sys/class/udc/*)
        if [[ -e "${Controllers[0]}" ]]; then
            break
        fi
        sleep 0.1
    done
    if [[ ! -e "${Controllers[0]}" ]]; then
        echo "No USB device controller found. Enable the Pi 5 peripheral overlay and reboot." >&2
        exit 1
    fi

    if [[ ! -d "$Gadget" ]]; then
        mkdir -p "$Gadget"
    fi
    if [[ -z "$(cat "$Gadget/UDC")" ]]; then
        printf '0x1d6b' > "$Gadget/idVendor"
        printf '0x0104' > "$Gadget/idProduct"
        printf '0x0200' > "$Gadget/bcdUSB"
        printf '0x0100' > "$Gadget/bcdDevice"

        mkdir -p "$Gadget/strings/0x409" "$Gadget/configs/c.1/strings/0x409" "$Gadget/functions/hid.usb0"
        printf 'AudioReactionSystem' > "$Gadget/strings/0x409/serialnumber"
        printf 'Cem Akkaya' > "$Gadget/strings/0x409/manufacturer"
        printf 'Audio Reaction Signal' > "$Gadget/strings/0x409/product"
        printf 'Signal' > "$Gadget/configs/c.1/strings/0x409/configuration"
        printf '1' > "$Gadget/functions/hid.usb0/protocol"
        printf '1' > "$Gadget/functions/hid.usb0/subclass"
        printf '8' > "$Gadget/functions/hid.usb0/report_length"

        Descriptor='\x05\x01\x09\x06\xa1\x01\x05\x07\x19\xe0\x29\xe7\x15\x00\x25\x01'
        Descriptor+='\x75\x01\x95\x08\x81\x02\x95\x01\x75\x08\x81\x03\x95\x05\x75\x01'
        Descriptor+='\x05\x08\x19\x01\x29\x05\x91\x02\x95\x01\x75\x03\x91\x03\x95\x06'
        Descriptor+='\x75\x08\x15\x00\x25\x65\x05\x07\x19\x00\x29\x65\x81\x00\xc0'
        printf '%b' "$Descriptor" > "$Gadget/functions/hid.usb0/report_desc"

        if [[ ! -e "$Gadget/configs/c.1/hid.usb0" ]]; then
            ln -s "$Gadget/functions/hid.usb0" "$Gadget/configs/c.1/hid.usb0"
        fi
        printf '%s' "${Controllers[0]##*/}" > "$Gadget/UDC"
    fi

    for Attempt in {1..20}; do
        if [[ -e /dev/hidg0 ]]; then
            chgrp audio /dev/hidg0
            chmod 0660 /dev/hidg0
            exit 0
        fi
        sleep 0.1
    done
    echo "USB gadget started, but /dev/hidg0 did not appear." >&2
    exit 1
fi

if [[ $# -ne 0 ]]; then
    echo "Usage: sudo ./scripts/setup-usb-signal.sh" >&2
    exit 2
fi

if ! grep -Fxq 'dtoverlay=dwc2,dr_mode=peripheral' /boot/firmware/config.txt; then
    printf '\n[pi5]\ndtoverlay=dwc2,dr_mode=peripheral\n' >> /boot/firmware/config.txt
fi

install -m 0755 "$0" "$InstalledScript"
cat > "$ServiceFile" <<'UNIT'
[Unit]
Description=Audio Reaction System USB signal output
After=systemd-modules-load.service

[Service]
Type=oneshot
ExecStart=/usr/local/sbin/audio-reaction-signal --start
RemainAfterExit=yes

[Install]
WantedBy=multi-user.target
UNIT

systemctl daemon-reload
for ExistingService in /etc/systemd/system/audio-reaction-usb-*.service; do
    if [[ -e "$ExistingService" ]]; then
        systemctl disable "$(basename "$ExistingService")"
    fi
done
systemctl enable audio-reaction-signal.service
echo "USB signal setup installed. Reboot the Pi to enable it."
