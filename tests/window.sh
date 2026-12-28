#!/bin/sh
set -eu
rulo=${1:-./rulo}
cp example.xlsx tests/out/window.xlsx
$rulo tests/out/window.xlsx &
window=$!
trap 'kill $window 2>/dev/null || true' EXIT
sleep 3
kill -0 $window
ask() { printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$1" "$2" | $rulo --mcp; }
ask write '{"at":"Z1","rows":[[6,"=Z1*7"]]}' >/dev/null
case $(ask read '{"range":"AA1"}') in *42*) ;; *) echo 'FAIL live window'; exit 1 ;; esac
ask save "{}" >/dev/null
[ "$($rulo tests/out/window.xlsx -e AA1)" = 42 ] || { echo 'FAIL saved file'; exit 1; }
kill -0 $window
echo 'window passed'
