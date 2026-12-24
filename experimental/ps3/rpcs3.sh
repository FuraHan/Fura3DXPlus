#!/bin/bash
# rpcs3.sh SELF: RPCS3 for tests, with a home of its own (ps3/home), so a window the user has open does not matter
H=$(cd "$(dirname "$0")" && pwd)/home$JOB
XDG_CONFIG_HOME=$H/config XDG_CACHE_HOME=$H/cache exec ~/Applications/rpcs3.appimage --no-gui "$1"
