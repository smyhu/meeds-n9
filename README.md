# MeeDS – Synology NAS file browser for the Nokia N9

MeeDS lets a Nokia N9 (MeeGo 1.2 Harmattan, PR1.3) browse the files on a
Synology DiskStation, in the spirit of Synology's own mobile file apps.
It talks to the official **File Station Web API** of DSM 6 and DSM 7.

*Not affiliated with Synology Inc. "Synology" and "DiskStation" are trademarks of Synology Inc.*

![Shared folders](screenshots/shares.png) ![Photo grid](screenshots/grid.png) ![Search on the NAS](screenshots/search.png) ![Upload from the phone](screenshots/upload.png)

## Features

- Log in over HTTP (port 5000) or HTTPS (port 5001, or any port you type)
- 2-step verification: the 6-digit code is asked once, then the NAS trusts the phone (device token)
- Self-signed NAS certificate: shown with its SHA-1 fingerprint, trusted once, warned if it changes
- Shared folders and sub-folders as a list or a photo grid, with thumbnails made by the NAS
- Sort by name, date or size; search the current folder by pulling the list down
- Full-screen picture viewer: swipe, pinch or double tap to zoom
- Download any file to `MyDocs/Downloads/MeeDS` (progress, cancel, free-space and 4 GB FAT checks)
  and open it in the phone's own app (Gallery, Music, Videos, Documents…)
- Upload files from the phone (MyDocs, several at once) with progress and cancel; asks before replacing files
- New folder, rename and delete (with confirmation) on the NAS
- Search on the NAS, in a folder and its sub-folders or on the whole NAS: the NAS does the work.
  Folders indexed by Universal Search answer at once; elsewhere File Station searches and results arrive while it runs
- The session is closed on exit; an expired session is renewed automatically
- English and Polish

## Requirements

- Nokia N9 with PR1.3; for HTTPS the TLS 1.2 patch [n9-tls](https://github.com/smyhu/n9-tls)
- A DSM account with access to File Station (a separate account for the phone is a good idea)
- Outside your home network: a VPN to your home (e.g. [MeeVPN](https://github.com/smyhu/meevpn-n9)); QuickConnect is not supported

## Install

Copy `dist/meeds-n9_0.2.2_armel.deb` to the phone and install it as root:

    aegis-dpkg -i meeds-n9_0.2.2_armel.deb

## Build

Cross-built with clang and the Harmattan SDK sysroot (see `build.sh`, `packaging/make-deb.sh`).
`tools/fake-synology.py` is a small stand-in for the File Station API used to test the app in an emulator.
`src/3rdparty/contentaction/contentaction.h` is Nokia's libcontentaction header (LGPL 2.1).

## Credits

Designed and written by Claude (Anthropic) together with [smyhu](https://github.com/smyhu) for the Nokia N9.
MIT License, Copyright (c) 2026 smyhu.
