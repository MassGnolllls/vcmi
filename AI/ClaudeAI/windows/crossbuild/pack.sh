#!/bin/bash
# pack.sh "VERSION": the package for the owner's folder - Claude AI, the launcher and the two config files, on top of VCMI 9e30824
set -e
W=${CAI_WIN:-/home/claude/win}; S=$(cd "$(dirname "$0")/../../../.." && pwd); O=$W/paket; rm -rf $O $W/out; mkdir -p $O/AI $O/config/ai/claudeai $O/config/schemas "$W/out/Claude AI - Paket"
cp $W/o_ai/ClaudeAI.dll $O/AI/; cp $W/o_la/VCMI_launcher.exe $O/
sed 's/\r$//; s/$/\r/' $S/config/ai/claudeai/profile.json > $O/config/ai/claudeai/profile.json
sed 's/\r$//; s/$/\r/' $S/config/schemas/settings.json > $O/config/schemas/settings.json
(cd $O && rm -f "$W/out/Claude AI - Paket/ClaudeAI-Paket.zip" && zip -q -9 -r "$W/out/Claude AI - Paket/ClaudeAI-Paket.zip" .)
printf 'Claude AI fuer VCMI 1.7.5 (Windows x64). Diese Datei liest "Claude AI installieren oder aktualisieren.bat".\r\nVersion: %s\r\nPaket: %s\r\nBasis: %s\r\n' "$1" "$(sha256sum "$W/out/Claude AI - Paket/ClaudeAI-Paket.zip" | cut -c1-64)" "$(sha256sum $W/pkg/VCMI_lib.dll | cut -c1-64)" > "$W/out/Claude AI - Paket/Version.txt"
cp "$S/AI/ClaudeAI/windows/local/Claude AI installieren oder aktualisieren.bat" $W/out/
find $W/out -type f -exec ls -la {} \;; cat "$W/out/Claude AI - Paket/Version.txt"
