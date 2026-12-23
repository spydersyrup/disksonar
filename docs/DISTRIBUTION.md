# Distribution Guide (Linux & Windows)

DiskDive builds self-contained native executables for both Linux (`x86_64-linux-gnu`) and Windows (`x86_64-w64-mingw32`) from a single C11 codebase.

## 1. Building Release Archives

Run the packaging script from the repository root:

```bash
./scripts/package_app.sh
```

This produces:
- `dist/DiskDive-1.0.0-linux-x86_64.tar.gz` containing `bin/diskdive`, `share/applications/diskdive.desktop`, and `share/icons/hicolor/512x512/apps/diskdive.png`.
- `dist/DiskDive-1.0.0-windows-x86_64.tar.gz` containing `DiskDive.exe` and `diskdive.png`.
- `dist/SHA256SUMS.txt` containing SHA-256 checksums for all archives.

## 2. Linux Installation & Permissions

To install locally on a FreeDesktop.org desktop environment:

```bash
tar -xzf dist/DiskDive-1.0.0-linux-x86_64.tar.gz
cp dist/DiskDive-1.0.0-linux-x86_64/bin/diskdive ~/.local/bin/
cp dist/DiskDive-1.0.0-linux-x86_64/share/applications/diskdive.desktop ~/.local/share/applications/
cp dist/DiskDive-1.0.0-linux-x86_64/share/icons/hicolor/512x512/apps/diskdive.png ~/.local/share/icons/hicolor/512x512/apps/
```

DiskDive runs unprivileged by default so it only reads directories accessible to your user account and counts `EACCES`/`EPERM` directories in the unreadable-folders banner.

## 3. Windows Installation & Code Signing

`dist/DiskDive.exe` links exclusively against standard Win32 system DLLs (`user32.dll`, `gdi32.dll`, `shell32.dll`, `ole32.dll`, `comdlg32.dll`, `psapi.dll`) present on every Windows 10 and Windows 11 installation.

To sign the executable for SmartScreen reputation with `osslsigncode` or `signtool.exe`:

```bash
osslsigncode sign -certs cert.pem -key key.pem \
  -n "DiskDive" -i "https://github.com/spydersyrup/disksonar" \
  -t "http://timestamp.digicert.com" \
  -in dist/DiskDive.exe -out dist/DiskDive-signed.exe
```
