#!/bin/sh
# Assemble self-contained KTextEditor scripts from src/.
set -e
cd "$(dirname "$0")"
mkdir -p script/indentation script/commands
cat src/indent-head.js   src/scl-core.js src/indent-tail.js   > script/indentation/scl.js
cat src/commands-head.js src/scl-core.js src/commands-tail.js > script/commands/scl.js
echo "built script/indentation/scl.js script/commands/scl.js"
