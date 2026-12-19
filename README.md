# Veyra Launcher

A native desktop launcher for **Minecraft: Java Edition**, written for Linux (Arch / KDE Plasma / Wayland)
and Windows in C++20 with Qt 6 (Qt Widgets). It manages Minecraft versions and instances, detects Java runtimes,
signs in with a Microsoft account (or plays offline), installs mods from **Modrinth**, imports
**modpacks** and launches the game.

The UI follows the system theme: every colour comes from the active `QPalette` or from the KDE
semantic colours in `kdeglobals` — there are no hardcoded hex values in the UI code or in the theme code.

---

## 1. Requirements
### Build dependencies (Arch)

```bash
sudo pacman -S --needed base-devel cmake ninja zlib \
    qt6-base qt6-tools
```

* `qt6-base` → QtCore, QtGui, QtWidgets, QtNetwork, QtConcurrent
* `zlib` → used by the built-in ZIP extractor, so no `unzip` binary is required
* `qt6-tools` → the linguist tools (`lupdate`, `lrelease`) that compile the translation files.
  Without them the build still works, the interface simply stays in English.

### Build dependencies (Windows)

* **Qt 6.5+** (online installer: Qt 6.x → MSVC or MinGW) and **CMake** (the one bundled with
  Visual Studio or Qt works), plus **Ninja** if you use the `-G Ninja` commands below.
* The compiler and the Qt build have to match: with a **MinGW** Qt start the build from the
  *"Qt 6.x (MinGW 64-bit)"* command prompt that the Qt installer puts into the Start menu
  (it also provides the matching g++, CMake and Ninja); with **MSVC** install the *msvc_64*
  build of Qt and use a *Developer Command Prompt*. CMake aborts with an explanation when
  the pair does not match.
* MSVC (Visual Studio 2022 + the "Desktop development with C++" workload) **or** the MinGW
  toolchain that ships with Qt.
* `zlib` — no system package needed: when CMake finds no zlib it builds the
  bundled upstream 1.3.1 (stored in `third_party/`, see its README) statically
  into the executable, so configuring works offline. A zlib from vcpkg or the
  system is picked up first when present (`vcpkg install zlib:x64-windows` +
  `-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake`).

### Runtime

* A Java runtime for the game itself (Java 21+ for recent versions; the launcher detects and lists
  every JDK/JRE it finds).
* Optional but recommended: `breeze-icons` (symbolic icons) and `kdeglobals` from the KDE Plasma
  framework for the semantic accent colours. On Windows the interface icons come from a Breeze
  copy that is embedded in the executable, and the colours fall back to the light/dark mode of
  the system.

### Microsoft sign-in (optional)

The launcher uses the official Microsoft device-code flow. It needs an **Azure application
(client) ID** of a *public client*:

1. Open <https://portal.azure.com> → **App registrations** → **New registration**.
2. Name it e.g. `Veyra Launcher`, account type **Personal Microsoft accounts only**
   (or "Accounts in this organizational directory" for a work account).
3. Either add the platform **Mobile and desktop applications**, or set
   **Allow public client flows → Yes**. Without one of the two, Microsoft answers
   `AADSTS70002` ("the client application must be marked as 'mobile'").
4. Copy the **Application (client) ID** into `Settings → Microsoft client ID`, or export
   `VEYRA_MS_CLIENT_ID=<client-id>` before starting the launcher.

The **tenant** can be configured as well (`Settings` → `auth/tenant`, or `VEYRA_MS_TENANT`):

| Tenant | Accounts |
| --- | --- |
| `consumers` (default) | personal Microsoft accounts only |
| `common` | personal and organisational accounts |
| `<tenant GUID>` | only accounts of one directory |

Without a client ID the Microsoft sign-in button stays disabled and the reason is shown in the UI —
the launcher never fakes a successful login. **Offline sessions** work without any client ID.

---

## 2. Build, test, run
```bash
# configure
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug

# build
cmake --build build -j"$(nproc)"

# run the unit tests
ctest --test-dir build --output-on-failure

# run the launcher
./build/veyra
```

Release build:

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j"$(nproc)"
```

Windows (in a *Native Tools Command Prompt* / Qt MinGW shell; packaging in one
step with `dist/windows/package.ps1`). Either with Ninja:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
dist/windows/package.ps1 -BuildDir build -OutDir dist/windows/out
```

or with the default Visual Studio generator (the executable then lands in
`build/Release/`, which the packaging script finds on its own):

```powershell
cmake -S . -B build
cmake --build build --config Release -j
dist/windows/package.ps1 -BuildDir build
```

The packaging script deploys the Qt runtime with `windeployqt` into a single
folder and zips it. The release executable carries its icon and version
information from `src/veyra.rc.in` and runs without a console window; started
from a terminal, it attaches to it and keeps logging to it.

### Environment variables

| Variable | Meaning |
| --- | --- |
| `VEYRA_DATA_DIR` | Overrides the data directory (`~/.local/share/veyra`) |
| `VEYRA_CONFIG_DIR` | Overrides the config directory (`~/.config/veyra`) |
| `VEYRA_CACHE_DIR` | Overrides the cache directory (default `<data>/cache`) |
| `VEYRA_MS_CLIENT_ID` | Microsoft public-client application ID (overrides the setting) |
| `VEYRA_MS_TENANT` | Microsoft identity tenant (`consumers`, `common` or a tenant GUID) |
| `VEYRA_NO_START_MENU` | (Windows) set to any value to skip the Start Menu shortcut |
| `http_proxy` / `https_proxy` / `all_proxy` | Proxy for every download of the launcher. The same proxy is passed to the Java installer of Forge and NeoForge, because Java does not read these variables itself |
| `no_proxy` | Hosts that are reached without the proxy |
| `QT_ASSUME_STDERR_HAS_CONSOLE=1` | Show Qt warnings on stderr instead of the journal |

### Development aids

* `VEYRA_SCREENSHOT=<path>` grabs the window and quits, `VEYRA_SCREENSHOT_SIZE=WxH` resizes it.
* `VEYRA_SCREENSHOT_SEARCH=<query>` runs a Modrinth search before the screenshot is taken.
* `VEYRA_SCREENSHOT_PROJECT=<id>` opens the Modrinth project details.
* `VEYRA_SCREENSHOT_INSTALL=<id>` installs a Modrinth project, the screenshot catches the download.
* `VEYRA_SCREENSHOT_LANGUAGE=<lang>` switches the interface language before the screenshot.

---

## 3. Data layout
```
~/.local/share/veyra/
├── assets/                    # the resource objects and the asset indexes
├── libraries/                 # the libraries of every installed version
├── versions/                  # the game versions and the instances
│   ├── 1.21.1/                # a version: the client jar, the metadata, the natives
│   │   ├── 1.21.1.jar
│   │   ├── 1.21.1.json
│   │   └── natives/
│   ├── neoforge-21.1.264/     # a mod loader version
│   └── Test 1.21.1/           # an instance: the data of the game itself
│       ├── mods/  saves/  config/  defaultconfigs/  data/
│       ├── resourcepacks/  shaderpacks/  options.txt  logs/
├── instances/<uuid>/          # the metadata of the instances
│   ├── instance.json          # name, version, java path, loader, game directory
│   ├── loader.json            # mod loader profile (Fabric / Quilt)
│   └── mods.json              # index of the installed mods
├── cache/                     # version manifest, downloaded loaders, …
└── logs/                      # launcher + game logs

~/.config/veyra/
├── settings.ini               # user settings (QSettings, INI)
└── accounts.json              # all accounts + refresh tokens (mode 0600)
```

The layout follows the one of the official launcher: the shared game data sits at the top
(`assets`, `libraries`, `versions`) and every instance is a directory in `versions` that holds
the data of the game itself (the mods, the worlds, the configuration).

**Windows is portable by default** (the PCL/HMCL convention): when the directory of
`veyra.exe` is writable, the whole data tree lives next to the executable in `<exe>/data`
(with the settings in `<exe>/data/config`), so the launcher can be moved or copied with all of
its instances. From a read-only location (Program Files) it automatically uses
`%APPDATA%\Veyra\veyra` instead. `VEYRA_DATA_DIR` / `VEYRA_CONFIG_DIR` override both.

**Version isolation.** Every instance owns its game data: worlds (`saves`), mods, configuration,
resource packs, shader packs and the options file never leave the instance. Since an instance is
bound to exactly one Minecraft version and one mod loader, this isolates the versions from each
other as well.

The data that is identical for every instance of a version — the assets, the libraries and the
version jars — is stored **once** at the top of the data directory and is passed to the game with
the launch arguments (`-cp <libraries>/…`, `--assetsDir <assets>`, `--gameDir <instance>`,
`-Djava.library.path <versions>/<version>/natives`). An instance therefore contains no links and
no copies of the shared data, and a second instance of the same version needs neither additional
downloads nor additional disk space.

### Settings keys (`settings.ini`)

| Key | Meaning | Default |
| --- | --- | --- |
| `performance/memoryMb` | Max heap size passed as `-Xmx`; when unset, three quarters of the currently available memory (clamped 1024-8192 MB), recomputed at launch | *(auto)* |
| `java/path` | Global Java override | *(auto-detect)* |
| `auth/clientId` | Microsoft public-client application ID | *(empty)* |
| `auth/tenant` | Microsoft identity tenant | `consumers` |
| `versions/showSnapshots` | No longer used by the interface (the install dialog picks a version category instead) | *(unused)* |
| `ui/language` | Interface language: `auto` (system), `en` or `zh_CN` | `auto` |
| `state/lastInstanceId` | Last selected instance | *(empty)* |
| `state/lastPage` | Last selected page | `overview` |

---

## 4. Architecture
```
src/core/          pure C++ business logic, no UI dependencies
├── Paths, JsonUtil, Settings
├── Instance / InstanceManager
├── JavaDetector
├── minecraft/      VersionManifest, VersionMeta, VersionCatalog,
│                   DownloadManager, VersionInstaller, ZipExtractor
├── modrinth/       ModrinthApi (public API v2, no key required)
├── mods/           ModManager, LoaderManager, LoaderProfile, ModpackInstaller,
│                   InstanceTransfer (export, import, duplicate)
├── auth/           AuthEndpoints, MicrosoftAuth, AccountManager, OfflineSession
└── launch/         LaunchBuilder, GameLauncher

src/ui/             Qt Widgets UI
├── Theme           colours from QPalette + kdeglobals
├── Widgets         shared widgets, icons and stylesheet
├── pages/          the eight pages of the main window
├── MainWindow      sidebar, page stack and dialogs
└── AppController   state and actions used by the pages
tests/              QtTest suite (tst_core.cpp)
```

### Design notes

* **Everything is metadata-driven.** The launcher arguments, the classpath and the native library
  layout come from the version JSON of the Mojang piston-meta API
  (`https://piston-meta.mojang.com/mc/game/version_manifest_v2.json`). Rules are evaluated against
  the current platform (`os`, `arch`, `features`), `${…}` placeholders are expanded, and both the
  modern `jvm`/`game` argument arrays and the legacy `minecraftArguments` string are supported.
* **Modern vs. legacy natives.** Newer versions (LWJGL 3.4.x, 24w+ splits) use
  `java.library.path=<natives>/java` plus `SharedLibraryExtractPath=<natives>/lwjgl`; older versions
  use a flat `<natives>` directory. The launcher detects this from the metadata instead of guessing.
* **Mod loaders are overlays.** A Fabric or Quilt profile (from `meta.fabricmc.net` /
  `meta.quiltmc.org`) adds its libraries to the classpath, replaces the main class and contributes
  its own JVM and game arguments. The vanilla installation stays untouched.
* **Forge and NeoForge run their official installer.** The installer is downloaded from
  `maven.minecraftforge.net` / `maven.neoforged.net`, the launcher profile files that the installer
  expects are written into the game directory and the installer is executed with a Java runtime.
  Its exit code is checked. The installer creates a version JSON that inherits the Minecraft
  version; the launcher merges both metadata sets (libraries, arguments, client jar, natives) before
  it starts the game.
* **Downloads are verified.** Every artefact is checked against the SHA-1 and the size from the
  version JSON; mod files are additionally checked against the SHA-512 published by Modrinth.
  Existing files are re-verified before being reused; downloads use `QSaveFile` so a cancelled or
  failed transfer never leaves a truncated file behind. Retries with back-off are applied to
  transient server errors.
* **Mirrors are fallbacks, never the primary source.** Official URLs are always tried first.
  On network errors or non-2xx responses the launcher rotates through the community mirrors:
  BMCLAPI for Mojang metadata/assets/libraries and the Fabric, Forge and NeoForge repositories,
  ForgeCDN for the NeoForge repository, and MCIM for the Modrinth API/CDN and CurseForge
  API/edge CDN (`mediafilez.forgecdn.net` is not mirrored by MCIM). The same fallback applies to
  the Modrinth client, the version manifest, loader metadata, loader library downloads and every
  `DownloadManager` request. For Forge and NeoForge the libraries from the installer's embedded
  `install_profile.json` are downloaded (with hash validation and mirror fallback) into the
  instance's `libraries/` directory before the official installer runs, so the installer reuses
  them instead of depending only on the official maven hosts.
* **One progress bar for every download.** The game installation, the loader installation, the mods,
  the modpacks, the instance copies and the authlib-injector all report their progress to the same
  place. `AppController` collects it (`downloadActive`, `downloadProgress`, `downloadTitle`,
  `downloadDetail`) and the window shows it in a bar at the bottom, no matter which page the download
  was started from. The progress is based on the transferred bytes, the number of files and the size
  are shown as the detail. A download whose size is unknown before it starts uses the content length
  of the reply, so the bar never jumps backwards or exceeds one hundred percent.
* **Threads.** All network I/O and file hashing happen on `QNetworkAccessManager` and
  `QThreadPool`; the UI thread only receives signals. ZIP extraction is done in the core library on a
  worker thread.
* **No private Qt APIs.** The ZIP extractor is implemented in-tree on top of zlib (raw inflate with
  CRC-32 and size checks, and rejection of paths escaping the target directory).
* **Secrets.** Access/refresh tokens are never written to the log, never exposed to the UI and never
  put on the command line in a readable form; the launcher's own log output redacts
  `--accessToken`, `--session` and the `X-Auth-Token`/`Authorization` headers.

---

## 5. Accounts
Several accounts can be stored side by side (`accounts.json`, format version 2, owner-only
permissions). One of them is selected and used for launching; the others stay stored, including
their refresh tokens.

* **Microsoft accounts** — the full chain is implemented:
  `device code → Xbox user auth → XSTS → login_with_xbox → entitlements/mcstore → profile`.
  A successful Microsoft login is **not** treated as ownership: the launcher additionally queries
  `entitlements/mcstore` and requires a `product_minecraft` entitlement before an online launch.
* **Offline sessions** — a local player name (1–16 characters). The UUID is derived the same way the
  vanilla client does it (`UUID v3` over `OfflinePlayer:<name>`). The game starts without
  contacting Microsoft or Minecraft Services, so singleplayer and local worlds work while online
  servers, Realms and the skin service stay unavailable. Offline sessions are clearly marked as
  such in the interface.

---

## 6. Mods and modpacks
### Mod loaders

The **Mods** page works on the selected instance:

1. Install a loader for the instance: **Fabric**, **Quilt**, **Forge** or **NeoForge**. The version
   list comes from the official metadata of the loader (the maven repository for Forge and
   NeoForge, the loader metadata service for Fabric and Quilt).
2. Search Modrinth — the search is filtered by the Minecraft version of the instance and by its
   loader.
3. Install a project: the newest compatible version is downloaded, its **required dependencies**
   are resolved through the Modrinth API and installed as well, and every file is verified against
   the published SHA-1/SHA-512 hashes.
4. **Check for updates**: one click asks Modrinth for the newest compatible version of every
   installed mod; outdated ones are listed (current → newest) with an Update button that runs the
   normal install path (which replaces the old file). Projects that were removed from Modrinth are
   skipped silently.
4. Installed mods are listed with their version and can be removed again. Installing a newer
   version of the same project removes the old file, so the game never loads two versions of one
   mod. A failed installation removes the files it downloaded, so that the game never loads a mod
   that the launcher does not know about. Mods that were deleted by hand disappear from the list,
   and mods that Modrinth marks as incompatible with an installed one produce a warning.

The Modrinth API v2 needs no API key.

### Modpacks

**Instances → Import modpack** imports a Modrinth modpack (`.mrpack`):

* `modrinth.index.json` is read from the archive: Minecraft version, loader and all files.
* The Minecraft version is installed, then the loader of the pack, then all files of the pack
  (verified against the pack hashes) and the `overrides/` and `client-overrides/` directories are
  copied into the game directory.
* The file can be selected with a file dialog or by dropping it onto the instances page.

CurseForge modpacks (`manifest.json`) are not supported: resolving them needs a CurseForge API
key, and Veyra does not use one.

### Instances

The instance page can rename, duplicate, export and import instances:

* **Rename** changes the name of the instance (the game directory stays the same).
* **Duplicate** copies the whole game directory into a new instance.
* **Export** writes the game directory, the mod index and the loader profile into a ZIP archive
  (`.veyra-instance.zip`).
* **Import** restores such an archive as a new instance.

The instance page buttons open the `resourcepacks`, `shaderpacks` and `datapacks` directories and
create them when they do not exist yet. Three pages manage this content on the selected instance:

* **Resource packs** — list, import, remove, and enable/disable with ordering. The enabled packs
  and their order are the `resourcePacks` entry of `options.txt`; the file is written back with
  every other line preserved, and a malformed line is never overwritten.
* **Data packs** — per world: list (including the packs the game has disabled), import, remove.
  The enabled state is managed in the game with `/datapack`.
* **Shader packs** — list, import, remove, and search Modrinth (project type `shaders`) to install
  a pack straight into `shaderpacks/` with hash verification and the shared download progress bar.

---

## 7. Status
### Implemented and verified

* Version list from the official piston-meta manifest. The install dialog picks a version category (release, snapshots, old versions, April fools) and then the version; the April fools versions are recognized by a maintained id list.
* **Progress bars for every download**: the game installation, the loader installation, the mods,
  the modpacks and the authlib-injector show their progress in a bar at the bottom of the window,
  and the pages that started the download show it as well. The progress is based on the transferred
  bytes, the number of files is shown next to it.
* Full install pipeline: client JAR, libraries, asset index + 5147 assets, logging config and the
  native archives for the current platform — verified end-to-end with **Minecraft 26.3** (69
  libraries, 11 native archives).
* ZIP extraction of the native archives into the correct layout (flat for legacy versions, split
  `java/` + `lwjgl/` for modern ones) — verified; LWJGL self-extracted into
  `natives/lwjgl/3.4.3+4/x64/`.
* Java detection: finds JDKs/JREs on the system, parses `java -version`, matches the Java version
  required by the selected Minecraft version, and supports a per-instance override.
* Launching: the game process was started with the correct Java 25, LWJGL 3.4.3+4 and OpenGL 4.6
  (Mesa / Intel Arc) and reached the main menu.
* **Quick Play**: an instance can be launched straight into a world or a server
  (`--quickPlaySingleplayer` / `--quickPlayMultiplayer`, Minecraft 1.20 and newer). Empty targets
  omit the arguments entirely.
* **Fabric loader 0.20.1 for Minecraft 26.3** was installed from the official loader metadata and
  the game was started with it: the log shows
  `Loading Minecraft 26.3 with Fabric Loader 0.20.1`.
* **Modrinth**: searching for "sodium" for 26.3/Fabric returns the expected projects; Sodium
  0.9.3-beta.1 was downloaded, hash-verified and **loaded by the game** (log:
  `Loaded configuration file for Sodium: 37 options available`). A mod with required dependencies
  (Iris) pulled its dependency (Sodium) in automatically. The project page shows the icon, the
  description, the categories, the readme and the links to the issue tracker and the source code.
* **Forge**: the launcher downloaded the official installer of Forge 66.0.13 for Minecraft 26.3,
  wrote the launcher profile the installer needs, ran it (exit code 0) and used the version it
  created. The game was then started with it: the log shows
  `ModLauncher running: args [… --launchTarget, forge_client]` and
  `[forge] Found status: BETA_OUTDATED Current: 66.0.0 Target: 66.0.13`.
* **Instance export and import**: an instance was exported into a ZIP archive and imported again; the
  mods and the configuration of the copy are identical to the original.
* **Modrinth project page**: the dialog shows the icon, the description, the categories, the
  screenshots, the readme (the markdown is converted into plain text) and the links to the issue
  tracker and the source code.
* **Third party login**: the complete LittleSkin authorisation code flow was verified with a real
  application: the browser authorised the launcher, the local callback server received the
  redirect, the code was exchanged for a token, the characters of the account were listed, a
  character was selected and the account was stored with its Minecraft token and its `textures`
  property. The launch plan of such an account contains the `-javaagent` argument for the
  authlib-injector (downloaded from its GitHub release) and the access token of the third party
  server. The password login and the OAuth device code request were verified against the real
  server as well (they are answered with "wrong user name or password" and `invalid_client`, so
  the request formats are right).
* **Offline session**: the game was started with a local session (offline UUID, placeholder
  token) and reached the menu together with the mod loader and the mods.
* **Multiple accounts**: two accounts (Microsoft and offline) are stored, listed, switchable and
  removable; the selection survives a restart.
* **Modpack import**: a `.mrpack` was imported end-to-end — the Minecraft version was installed,
  the loader of the pack was installed, the mod file was downloaded and hash-verified and the
  overrides were copied into the game directory (the client overrides win over the shared ones).
  The imported instance was then started with the game: the log shows
  `Loading Minecraft 26.3 with Fabric Loader 0.20.1` and Sodium loading its configuration.
* **Instance creation with a loader**: the install dialog offers "None / Fabric / Quilt"; the
  newest stable loader version is installed into the new instance afterwards (verified with
  Fabric 0.19.5 for Minecraft 26.3, which then started the game).
* Error handling: the exit code of the game process is captured and shown; the launcher itself
  never crashes on a failed download, a wrong SHA-1 or an invalid Microsoft client ID.
* Theming: dark (KDE/Wayland) and light colour schemes, live update when the system colour scheme
  changes, minimum window size 920×600.

### Implemented but not fully verified

* **NeoForge** is implemented like Forge (the same installer flow and the same maven repository),
  but the NeoForge maven (`maven.neoforged.net`) is not reachable from the machine this was
  developed on — the host resolves to an address that does not answer — so the NeoForge path could
  not be verified end-to-end here. The Forge path uses the same code and was verified.

* The Microsoft sign-in was verified **up to the Mojang boundary**: device code → Microsoft token
  → Xbox Live → XSTS all succeeded with a real Azure application, and Minecraft Services rejected
  the session because that account has no Java Edition entitlement (HTTP 401). The parts behind
  `login_with_xbox` (entitlements, profile) could therefore not be verified with a real account.
* The modpack importer was verified with a `.mrpack` that follows the official format and points
  to real Modrinth download URLs. Downloading a pack *from* Modrinth (instead of a local file) was
  not exercised.
* Retrying and resuming of interrupted downloads for very large asset archives.

### Design / placeholder

* The **Microsoft client ID field** in the settings is intentionally empty by default — the sign-in
  button stays disabled until a real client ID is configured. Nothing is stubbed or faked.
* The launcher log viewer shows the output of the game process; there is no log file browser yet.

### Still to do

* The dependency tree of a project is not drawn, only the dependencies of an installed version are
  resolved.
* A third party account needs the authlib-injector for the skin; the game versions that no longer
  accept `--userProperties` (26.x) rely on it completely.
* The LittleSkin services sometimes reject a freshly issued token for a moment (the token store
  of the service catches up); the launcher retries the request four times in that case.
* LittleSkin does not implement the `authserver/refresh` endpoint of the Yggdrasil protocol (it
  answers with 404), so the launcher keeps the OAuth refresh token of the authorisation code flow and
  uses it to get a new Minecraft token. A token that is still valid is used as it is, so a launch
  does not need a request at all.
* The skin of a third party account was not verified in the game, because the launcher was not
  started with that account.
* Installer of the game on non-Linux platforms (the game installation itself is platform
  independent; the platform-specific integration — Java detection via the registry, available
  memory via `GlobalMemoryStatusEx`, Start Menu shortcut, portable data layout — is implemented,
  but was not yet verified on a real Windows machine).



---

## 8. Third party accounts (Yggdrasil / LittleSkin)
Next to the Microsoft accounts and the local sessions, the launcher can use an account of a
**Yggdrasil** server (the protocol of `authlib-injector`, used by LittleSkin and many other
servers). Such an account provides the skin of the character and the access to the servers of that
server; it does not replace a Microsoft account.

Two sign in flows are available on the **Accounts** page:

1. **User name and password** — the classic Yggdrasil login
   (`POST {api}/authserver/authenticate`). The address of the API can be given in the short form
   (`littleskin.cn`); the launcher completes it to the full API address
   (`https://littleskin.cn/api/yggdrasil`).
2. **LittleSkin without a password** — the OAuth device code flow of LittleSkin
   (`https://open.littleskin.cn/oauth/device_code`). The launcher shows a code, the user confirms
   it in the browser and the selected character is taken from the ID token. The application has to
   be registered at LittleSkin and allow-listed for the device code flow
   (https://aka.ms/AppRegInfo is the approval form of Mojang, the device code flow of LittleSkin
   is requested by mail).
3. **Authorisation code with the browser** — the classic OAuth authorisation code flow. The
   launcher opens the browser, the user authorises there and the browser redirects back to a
   local address of the launcher (`http://127.0.0.1:18080/callback` by default, it has to be
   registered with the application). The characters of the account are listed afterwards and the
   user picks one. LittleSkin does not support PKCE, so the client secret of the application is
   needed for this flow.

After the sign in the launcher stores the Minecraft token of the Yggdrasil API and the `textures`
property of the character. The property is passed to the game as `--userProperties`, and the
**authlib-injector** (https://github.com/yushijinhun/authlib-injector) is downloaded once and
activated with `-javaagent` so that the game asks the third party server for the session instead of
Mojang. That is the only way the skin of a third party account is loaded in the current game
versions.

---

## 9. Interface language
The launcher is translated with the Qt linguist tools. The English strings are the source, the
Chinese translation lives in `translations/veyra_zh_CN.ts` and is compiled into the binary.

* The language is chosen in **Settings → Language** (`auto`, `English`, `简体中文`). `auto` follows
  the locale of the system.
* Switching the language takes effect immediately, the widgets are retranslated without a
  restart.
* Every user-visible string is marked: `tr()` in C++. The C++ strings of the
  core library use the class name as the translation context.

To update the translation after changing a string:

```bash
# collect the new strings
lupdate src -ts translations/veyra_zh_CN.ts -no-obsolete -locations none
# translate the new entries in the .ts file, then
lrelease translations/veyra_zh_CN.ts -qm translations/veyra_zh_CN.qm
```

The build compiles the `.ts` file with `qt_add_translations()` and embeds the result under
`/i18n`, so the application does not need any translation files on disk.

---

## 10. Tests
`tests/tst_core.cpp` (QtTest) covers:

* version manifest parsing and rule evaluation (os / arch / features),
* version metadata parsing (client download without an explicit path, flat and split natives),
* launch-argument building for modern and legacy versions, unresolved-placeholder rejection and
  token redaction,
* Java version parsing and `java -version` output parsing,
* launching an external process and reading its exit code,
* the download manager: retry on a server error, cancellation of an in-flight transfer (no truncated
  file left behind) and SHA-1 mismatch rejection,
* the ZIP extractor: successful extraction, rejection of path traversal, reading a single entry and
  extracting a sub directory,
* the shared game data: the assets, the libraries and the versions live at the top of the data
  directory, an instance is a directory in the versions folder that holds the data of the game only,
* the ZIP writer: an archive is written and read back by the extractor,
* the log4j parser: the events of a log are turned into readable lines, including the stack traces,
* the version metadata of a mod loader is merged into the metadata of the Minecraft version,
* the loader version discovery: the maven metadata of a loader repository is filtered by the
  Minecraft version and the newest version comes first,
* the Modrinth client: parsing of search results and versions, the URL and facet building,
* the loader profile: parsing and the Maven path of the loader libraries,
* modpack index parsing (version, loader, files, overrides),
* offline sessions: UUID derivation, name validation and the session contents,
* multiple accounts: adding, switching, removing and storing them,
* the mod index: a new version of a project replaces the old entry and its file, a mod that was
  deleted by hand disappears from the list,
* the formatting of the download progress: the sizes and the file counts,
* the compiled Chinese translation: a UI string, a core string and a placeholder are checked.

```bash
ctest --test-dir build --output-on-failure
```

---

## 11. Known limitations
* Windows support is implemented but was developed without a Windows machine: the registry-based
  Java detection, `GlobalMemoryStatusEx` memory detection, the Start Menu shortcut, the portable
  data layout and the icon/version resource compile only on Windows and have not been verified
  end-to-end there yet. The Windows-specific code is isolated in `#if defined(Q_OS_WIN)` blocks.
* The Microsoft sign-in needs your own Azure application ID (see §1); Veyra ships without one.
* Forge and NeoForge are installed by running their official installer, which needs a Java
  runtime and writes into the game directory.
* Asset downloads run with a concurrency of 6, so the first install of a version can still take a
  while.
* The game window is launched as a child process; Veyra does not embed it.
* The native file dialog of Qt needs a desktop entry for the application. Veyra writes it into
  `~/.local/share/applications/veyra.desktop` on the first start (a system wide entry is never
  shadowed); it is also installed to `share/applications` by `cmake --install`. Without it the file
  dialog falls back to the path field. On Windows the equivalent Start Menu shortcut
  (`%APPDATA%\Microsoft\Windows\Start Menu\Programs\Veyra Launcher.lnk`) is written on the first
  start instead; `VEYRA_NO_START_MENU` skips it.
