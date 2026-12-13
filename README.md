# GameBOX · Amazon Games

Official Windows x64 store adapter for GameBOX Plugin API 1. The adapter runs as a separate process and uses a bundled, modified Nile 1.2.0 helper. Players do not need to install Python or an additional launcher.

## Build

Use Visual Studio 2022, CMake 3.21+, Python 3.11 and Qt 6.8 MSVC x64. In PowerShell, adjust the Qt directory as needed.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build build --config Release
cpack --config build/CPackConfig.cmake -C Release -B build
$env:PYTHONPATH = "build/nile-bundle/src/nile-1.2.0"
build/nile-env/Scripts/python.exe test_nile_resume.py
```

CMake verifies the upstream source digest and creates an isolated build environment. Keep the helper, corresponding source archive, notice and license together. The host supplies the Qt Core runtime.

## Protocol

See the [SDK](https://github.com/orhangazi/gamebox-plugin-sdk). The host passes a dedicated absolute data directory in `GAMEBOX_PLUGIN_DATA`. Existing GameBOX installations retain their Amazon directory. Never commit this data or log authentication responses.

- `beginAuthentication` returns a login URL and a temporary challenge. The host opens the Amazon HTTPS URL and accepts the user's callback. `authenticate` takes the authorization code and challenge via stdin.
- `getLibrary` checks the synchronization marker and returns product identifiers, titles and ASINs. The host retains its previous library on failure.
- `getDownloadSize`, `install`, `resumeDownload`, `verify`, `launch`, `uninstall` and `logout` wrap Nile operations. Download progress uses absolute bytes. Pause and cancel are notifications sent to the active process. Only the host manages the persistent download queue.
- The helper resumes partial downloads when the server accepts byte ranges, checks hashes and retries a corrupt partial file from the beginning.

See [NOTICE.md](NOTICE.md) for upstream attribution. This integration is not affiliated with Amazon.
