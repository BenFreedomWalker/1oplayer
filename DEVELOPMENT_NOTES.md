# Development Notes

## Platform scope

- The Windows version is considered finished.
- Do not modify Windows-specific source code, resources, build rules, or behavior unless the user explicitly requests or authorizes a Windows-side change.
- Ongoing development and changes should be limited to the Linux version.

## Linux direction

- Target 32-bit x86 Linux; a 64-bit build is not required.
- FLTK is intended for the Linux GUI only. Do not introduce FLTK into the Windows build or Windows source.
- The preferred distribution goal is a single, statically linked Linux executable, accepting a modest increase in file size in exchange for portability.
- musl is a candidate C runtime for the portable static build. The target environment and its available toolchain/libraries should be checked before choosing the final build configuration.
- Keep Linux-specific implementation and dependencies isolated from the completed Windows version.
