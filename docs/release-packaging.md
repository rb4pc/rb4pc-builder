# Release packaging

Version 0.4560.0 makes the public Windows package focused and self-contained.
It contains exactly two project executables:

- `RB4PCBuilderGUI.exe`, the graphical Builder with its dedicated icon;
- `RB4PCBuilder.exe`, the command-line Builder without a custom icon resource.

Both link the internal `rb4pc_inspection` static library directly. Neither
requires a project DLL or launches the diagnostic probes. Development builds
still produce independent probes, runtime experiments, and tests, but those
binaries are intentionally excluded from installation and packaging. On
non-Windows platforms, the command-line target remains `rb4pc-builder`.

Run the following commands from the repository root:

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
cpack --preset release
```

The archive name includes the project version, platform, and architecture, for
example `rb4pc-builder-0.4560.0-win-x64.zip`. Besides the two executables, it
contains configuration, project documentation, official branding, notices, and
an empty `songs/` directory. No game content is copied into the package.
