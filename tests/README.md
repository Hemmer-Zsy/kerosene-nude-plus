# Offline regression tests

Run these tests from the source tree on Windows x64. They use synthetic records and a simulated Kerosene menu. No game installation, ASI, ViceHook DLL, user settings, or network access is required.

## Run

Use PowerShell 7 and the same C++17 toolchain as [build.ps1](../build.ps1). Set `$Sdk` to the directory containing both `VC\Tools\MSVC` and `Windows Kits\10`, and `$Bin` to the directory containing `clang-cl.exe` and `lld-link.exe`.

```powershell
# From the repository root, replace the two example directories.
$Sdk = 'D:\toolchain\winsysroot'
$Bin = 'D:\toolchain\llvm\bin'
.\tests\run.ps1 -Sdk $Sdk -Bin $Bin
```

To rerun a single suite, append `-Suite collection`, `-Suite restore` or `-Suite menu`. The optional `-Project` parameter selects a different source root. It defaults to the parent of this directory.

Each run creates a fresh `tests/.build-*` directory for generated includes, objects and test executables. The runner removes it on normal exit and on caught errors. It prints each result to the console and throws on a missing source marker, compile or link error, or failed test. A successful run ends with `All requested suites passed.`

## Version 1.0 retest

The default command passed on Windows x64 with PowerShell 7.7.0, clang-cl 23.1.7, MSVC 14.44.17.14 libraries and Windows SDK 10.0.26100.

| Suite | Result | Main checks |
| --- | --- | --- |
| [Collection](collection.cpp) | 55 of 55 cases passed | Exact variants, duplicate and shared references, lost or unexpected entries, optional items, 32-bit mask limits, 64-item batches and the 512-entry collection limit |
| [Restore](restore.cpp) | 100 of 100 cases passed, 1,499 assertions | Head and face accessories, jewelry, mixed equipment slots, missing body layers, identity changes, rollback, busy requests, incomplete reads, independent confirmations, profile and recovery record retention |
| [Menu](menu.cpp) | 9 of 9 locales passed on startup and during live switching, 12,372 assertions | 143 dictionary entries per language, translated notices, UTF-8 truncation, action order, shared toggle, slider visibility, stale character callbacks, help and version text |

The menu suite checks en-US, zh-CN, fr-FR, de-DE, pl-PL, es-MX, pt-BR, ru-RU and tr-TR. A dictionary check verifies that the localized text is present and resolves to the expected entry. Human review is still needed for translation quality and visual layout.

## Scope

The [runner](run.ps1) reads the current implementations in [metaped.cpp](../src/metaped.cpp), [nudeplus.cpp](../src/nudeplus.cpp) and [np_locale.cpp](../src/np_locale.cpp) into temporary includes. The menu test compiles [panel.cpp](../src/panel.cpp) and the live [dictionary](../src/np_strings.inc). If a refactor changes a function signature or moves a source marker, review the extraction boundaries in the runner.

The collection suite simulates the native collection service. The restore suite supplies its own character records, clock, wardrobe responses and pending-operation results. The menu suite supplies addon callbacks, a synthetic language buffer and a title setter. No test attaches to a process, loads game resources or writes profiles.

These results cover the tested decisions and failure paths. Engine behavior, rendered frames, timing and compatibility with a particular installation require separate checks. See the [validation notes](../docs/validation.md).
