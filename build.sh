#!/bin/sh
set -eu
cd "$(dirname "$0")"
pio test -e "${1:-ipad}"
