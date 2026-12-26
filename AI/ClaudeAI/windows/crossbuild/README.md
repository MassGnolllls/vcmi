# Building the Windows files of Claude AI on Linux

Made on 26.12.2026, when GitHub Actions was switched off for this fork and a session could not publish releases.
It builds only what Claude AI adds to the published package "fairai-latest" (commit 9e30824): `ClaudeAI.dll`,
the launcher with the entry "Claude AI", and two files of `config`. That works as long as `lib/` and `include/`
are unchanged since 9e30824, because the library has to fit the published `VCMI_lib.dll`:

    git diff --stat 9e30824 HEAD -- lib include     (must be empty)

Working folder: `CAI_WIN` (default `/home/claude/win`). Tools: clang-cl 18, lld-link 18, llvm-lib 18, llvm-rc 18, ninja,
the Qt 5.15 build tools (`qtbase5-dev-tools`, `qttools5-dev-tools`), zip; wine 64 for the test.

1. `dl/`: `VCMI-FairAI-windows-x64.zip` from the release `fairai-latest` of this fork, unpacked to `pkg/`;
   `dependencies-windows-x64.txz` from github.com/vcmi/vcmi-dependencies, release 2026-07-07 (the one named in
   `CI/install_conan_dependencies.sh`), unpacked to `deps/`.
2. `ms/`: headers and import libraries of MSVC 14.29 and of the Windows SDK 10.0.22621, unpacked with
   `unpack.py FOLDER ms` from the .vsix/.zip files of the owner's build kit. Microsoft's files: never into this repository.
3. `overlay.py` (view of the headers that ignores upper and lower case, import libraries under lower-case names),
   then `implib.py pkg/VCMI_lib.dll VCMI_lib.dll lib/vcmi.lib` and the same for `VCMI_vcmiqt.dll` -> `lib/vcmiqt.lib`;
   `lib/MSVCRT.lib` and `lib/OLDNAMES.lib` as links to the lower-case names.
4. `build_ai.py`, then `ninja` in `o_ai` -> `ClaudeAI.dll` (3 minutes on two cores).
5. `inno/`: github.com/vcmi/innoextract at the commit of the submodule `launcher/lib/innoextract`; `build_inno.py`,
   `ninja` in `o_inno`; then `build_launcher.py`, `ninja` in `o_la` -> `VCMI_launcher.exe`. Only when the launcher changed.
6. `pack.sh "2026-12-26 23:17 (c242438)"` -> `out/`: the folder "Claude AI - Paket" (package and `Version.txt` with the
   checksums) and the installer from `../local`. These go into the owner's project folder; the installer there
   copies his VCMI-FairAI to VCMI-ClaudeAI and puts the package on top. His other folders are only read.

Test: the package on top of a copy of `pkg/` runs under wine (`wine64`, without the variables `MALLOC_*` in the
environment): headless arena games, the launcher and the normal game window.

`../Claude AI installieren oder aktualisieren.bat` is the other installer: it loads a complete package from the release
`claudeai-latest`, which the workflow `fairai-windows.yml` makes when GitHub Actions is allowed for the fork.
