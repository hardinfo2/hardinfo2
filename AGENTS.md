# Repository guidance

Hardinfo2 is a Linux system-information and benchmark application written in C (GTK3/GLib, CMake). See `README.md` for distro package dependencies, install steps, runtime dependencies, and the documented CMake feature flags.

## Build and verification

- Build out of source, as CI does (`.github/workflows/test.yml`):

  ```sh
  cmake -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build
  ```

  Build options sit near the top of `CMakeLists.txt`; the distro-detection block keyed on `/etc/os-release` can silently override them.
- There is no automated test suite, `ctest` target, or lint/format config; the Build workflow builds the default configuration on Ubuntu. A separate workflow runs C/C++ analysis (`.github/workflows/codeql.yml`). A successful build is the baseline check for C changes. `Debug` builds also add AddressSanitizer to the C build flags (not the C++ `deps/qgears2` target), except for the distro carve-outs in `CMakeLists.txt`.
- When fixing an incorrect reading, trace the value from the data source through the module to the UI or report. Compare the output before and after the fix for both the failing input and a previously working case.
- For a compile-only build without Qt/Vulkan dependencies, pass `-DHARDINFO2_QT5=0 -DHARDINFO2_QT6=0 -DHARDINFO2_VK=0`; `modules/benchmark/opengl.c` and `vulkan.c` are then not compiled.
- Runtime paths are compiled in: `config.h` supplies `LIBPREFIX`/`PREFIX` (modules from `LIBPREFIX/modules`, data from `PREFIX`), and `LOCALEDIR` is a separate compile definition; many data files prefer `~/.config/hardinfo2/` overrides before falling back to `PREFIX`. `CMakeLists.txt` sets `CMAKE_INSTALL_PREFIX` to `/usr` with a plain `SET`, so `-DCMAKE_INSTALL_PREFIX` does not relocate them, and a build-tree binary looks for installed modules and data, which may belong to a different build. Install under those paths to test your changes; `README.md` covers building and installing the package (`make package`). `hardinfo2.1` documents CLI report and benchmark options.
- For a version/path check, point `XDG_CONFIG_HOME` at an empty temporary directory before running `hardinfo2 -v`. It exits before loading modules, but `hardinfo2/hardinfo.c` first checks the version in `$XDG_CONFIG_HOME/hardinfo2/settings.ini` and can remove a predefined set of local `.ids` and `.json` files and update the settings if the saved version is missing or differs.
- Version and release date are `HARDINFO2_VERSION` and `HARDINFO2_RELEASE_DATE` near the top of `CMakeLists.txt`; configure substitutes them into the AppStream template `tools/org.hardinfo2.hardinfo2.metainfo.xml` (edit the template, not the generated build-dir copy), while `hardinfo2.1` has a hard-coded header version/date.

## Code layout

- `hardinfo2/` is the main executable (entry point `hardinfo2/hardinfo.c`, module loader in `hardinfo2/util.c`, shared helpers). `shell/` contains the GTK UI, report generation, and sync manager. `includes/` holds shared headers plus per-architecture headers under `includes/<arch>/`.
- `modules/` builds four runtime-loadable modules (`computer`, `devices`, `benchmark`, `network`) as `.so` files loaded from `<LIBPREFIX>/modules/`; the loaded names are hard-coded in `hardinfo2/util.c`. Source lists are explicit in the root `CMakeLists.txt`, and the main executable list is duplicated for the GTK3 and GTK2 branches, so new `hardinfo2/` or `shell/` sources must be added to both. Some `.c` files are `#include`d and must not be listed in CMake: `modules/benchmark.c` includes `benchmark/bench_results.c` and `benchmark/benches.c`; only the x86, arm, and riscv `processor.c` include `*_data.c`; `deps/sysobj_early/src/util_edid.c` includes `util_edid_svd_table.c`. Architecture-specific device code is selected in `CMakeLists.txt` too (for example `modules/devices/${HARDINFO2_ARCH}/processor.c`).
- `deps/sysobj_early` is a static helper library linked whole-archive into the executable; `deps/qgears2` (Qt OpenGL) and `deps/vkgears` (Vulkan) build helper executables installed into the modules dir, not `.so` modules. `vkgears` generates gitignored `gear.vert.spv.h`/`gear.frag.spv.h` from the shaders via `glslangValidator` at build time (edit the `.vert`/`.frag` sources, not those generated headers).
- `data/` holds runtime resource files; only those listed in `HARDINFO2_RESOURCES` in `CMakeLists.txt` are installed under `share/hardinfo2` (for example `data/cpuflags.json` is not installed). Some are downloaded and overwritten by `tools/update_data.sh`, or regenerated and overwritten by `tools/update-kernel-module-icons.sh`; do not run those scripts unless intentionally refreshing the files.

## Translations

- `po/README.md` is the translator guide. Run `./updatepo.sh` from inside `po/`. It extracts strings from `hardinfo2/`, `shell/`, `modules/`, `includes/`, and `deps/sysobj_early/` using the `_`, `N_`, `C_`, and `NC_` keywords from `includes/gettext.h`, rebuilds `po/hardinfo2.pot`, and then merges the template into every `po/*.po` (so all language files change). Use `./updatepo.sh --pot-only` (or CMake target `pot`) to regenerate only `hardinfo2.pot`. The `.pot` is generated output; edit the `*.po` files instead.
- x86 CPU flag descriptions use the `x86-flag` context. `updatepo.sh` extracts them from both the built-in `NC_` table in `modules/devices/x86/x86_data.c` and `data/cpuflags.json`; at runtime the user-config copy downloaded to `~/.config/hardinfo2/cpuflags.json` is preferred over the built-in table.
- The build compiles all `po/*.po` files with `msgfmt` via `cmake/Translations.cmake`. To check just the translations after configuring, run `cmake --build build --target i18n` from the project root. Reconfigure after adding a language so the file glob picks it up. `po/updatepo.sh` prints per-language status but does not update the status list in `po/README.md`; that list is maintained by hand. `po/NEW` is the template for new languages.

## Notes

- Scripts under `tools/` are maintainer helpers with side effects; read them before running. `git_latest_release.sh` and `git_unstable_master.sh` pull and switch branches; `rm_hardinfo.sh`, `create_debian_source.sh`, `create_fedora_source.sh`, and `build_and_install_sysbench_*.sh` remove or install system files (some via `sudo`); `check_license.sh` expects cwd `tools/` and deletes/recreates `../build`; `update_data.sh` and `update-kernel-module-icons.sh` expect cwd `tools/` and overwrite files under `../data/`.
- Recent commit subjects use uppercase prefixes such as `FIX`, `TRANSLATE`/`TRANSLATION`, `VERSION`, `PACKAGE`/`PACKAGING`, and `DOC`.
