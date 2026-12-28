#!/bin/sh
set -eu
unset XDG_RUNTIME_DIR
rulo=${1:-./rulo}
out=tests/out
same() { [ "$2" = "$3" ] || { printf 'FAIL %s\n  got  %s\n  want %s\n' "$1" "$2" "$3"; exit 1; }; }

same version "$($rulo -v)" "rulo $(sed -n 's/^#define RULO_VERSION "\(.*\)"/\1/p' src/update.hpp)"
printf 'a,b\n1,2\n3,4\n' > $out/cli.csv
same evaluate "$($rulo $out/cli.csv -e 'SUM(A:B)')" 10
same stdin "$(printf '5\n6\n' | $rulo - -e 'SUM(A:A)')" 11
cp $out/cli.csv "$out/ñandú 日本.csv"
same "unicode name" "$($rulo "$out/ñandú 日本.csv" -e 'SUM(A:B)')" 10
$rulo $out/cli.csv -o $out/cli.xlsx
same convert "$($rulo $out/cli.xlsx -p | tr -d '\r')" "$(cat $out/cli.csv)"
if $rulo $out/missing.csv -p 2>/dev/null; then echo 'FAIL missing file'; exit 1; fi
reply=$(printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"evaluate","arguments":{"formula":"6*7"}}}' | $rulo --mcp)
case $reply in *'"name":"rulo"'*42*) ;; *) echo "FAIL mcp: $reply"; exit 1 ;; esac
echo 'command line passed'
