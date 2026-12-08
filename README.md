# Rivulet

[Project website](https://ajsd939.github.io/Torrent_test/)

A Windows BitTorrent desktop client named Rivulet, built with C++20, Qt 6 Widgets, CMake, and libtorrent-rasterbar. Its qBittorrent-inspired layout has transfer filters, a detailed queue, and a resizable General information pane. The default interface uses a dark graphite-gray palette, with a light-gray alternative.

Download the latest Windows installer from [GitHub Releases](https://github.com/ajsd939/Torrent_test/releases/latest).

## Features

- Add magnet links or `.torrent` files, including drag-and-drop and command-line opening.
- Register `magnet:` links for the current Windows user. Windows may require selecting Rivulet as the default for the `magnet` link type once.
- Fetch metadata and manage transfers asynchronously through libtorrent; pause, resume, and remove items with the choice to keep or delete downloaded files.
- Restore the transfer queue on the next launch.
- Discover peers through DHT and local peer discovery, with UPnP/NAT-PMP enabled for router port mapping.
- Inspect transfer size, progress, state, seeds, peers, downloaded/uploaded totals, speeds, ETA, share ratio, and save path.
- Customize the theme, compact row density, visible/reorderable transfer columns, download folder, and global speed limits.
- Filter the transfer list by name.

## Windows build

Install Visual Studio Build Tools with the MSVC C++ workload, CMake, Git, and vcpkg. Open a Visual Studio Developer PowerShell, then run:

```powershell
$env:VCPKG_ROOT = "C:\vcpkg"
cmake --preset windows-msvc
cmake --build --preset windows-release
ctest --preset windows-release
```

The vcpkg manifest and pinned registry baseline install Qt Widgets, Qt Test, and libtorrent. The first configure can take a while because vcpkg builds native dependencies. The build copies Qt's Windows platform plugin beside the executable, so run the application directly:

```powershell
.\out\build\Release\Rivulet.exe
```

Pass a magnet URI or `.torrent` path as an argument to open it directly. The first run downloads to the user's `Downloads` folder; change this in **Preferences**.

## Windows installer

After building the Release configuration, install NSIS and run:

```powershell
.\installer\build-installer.ps1
```

The script packages the application, icon, Qt platform plugin, release dependencies, and third-party notices into `out\installer\RivuletSetup.exe`. The x64 installer is per-user and does not require administrator access; it checks for the Windows-provided ICU runtime required by Qt before installing. Uninstalling removes only files installed by Rivulet; it does not delete downloaded torrent contents.

## Tests and verification

`TorrentClientTests` validates magnet URI parsing, rejects malformed input, reads valid and invalid metainfo files, and checks the detailed layout, rectangular progress-bar styling, both appearance presets, state-specific stop actions, and the removal confirmation choices. Queue entries are restored on launch and existing data is rechecked; magnet metadata is fetched again because libtorrent resume-data persistence is not implemented. Live peer discovery and actual swarm throughput require external peers and are not deterministic unit-test cases.
