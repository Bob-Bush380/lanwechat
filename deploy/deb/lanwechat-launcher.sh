#!/bin/sh
# Launcher installed to /usr/bin/lanwechat by the Debian package.
# The client is self-contained under /opt/lanwechat.
DIR=/opt/lanwechat

export QT_PLUGIN_PATH="$DIR/plugins"
export LD_LIBRARY_PATH="$DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

exec "$DIR/wechat-ui" "$@"
