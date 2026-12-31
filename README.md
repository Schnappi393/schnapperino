<p align="center">
  <img src="resources/icon.svg" width="112" alt="Schnapperino icon">
</p>

# Schnapperino

Schnapperino is a Twitch chat client based on [JilChat Chatterino](https://github.com/Jilence/jilchat-chatterino), which in turn is based on [Chatterino](https://github.com/Chatterino/chatterino2). It keeps everything JilChat Chatterino has and adds many more badge providers and the username paints of cyex.tv.

**[Download the latest release](https://github.com/Schnappi393/schnapperino/releases/latest)**

## What Schnapperino adds

### Badges

| Provider | Twitch | Kick | Pick your badge in the app |
| --- | :---: | :---: | :---: |
| Satorino | ✓ | | ✓ |
| Moddex | ✓ | | ✓ |
| Betterino, with frame overlays | ✓ | | ✓ |
| Poland_BOT | ✓ | | |
| UChat | ✓ | ✓ | |
| Cyex TV | ✓ | ✓ | ✓ |
| Cyex Deck | ✓ | | ✓ |
| Chatty | ✓ | | |
| TurtegBot | ✓ | | ✓ |
| FlossChat | ✓ | | |
| Thisge | ✓ | | ✓ |
| Twir | ✓ | | |
| Previews | ✓ | ✓ | |

Wydios badges, which JilChat Chatterino shows already, can be picked in the app too. Every provider has its own switch in the settings, and the order of the badges can be changed.

### cyex.tv username paints

Shown in chat, tooltips, usercards and the channel header. Which paints are used is set in Settings → Advanced → Miscellaneous → Username paints. Your own paint is picked in the Cyex Paint tab of the Select Badge window.

## Install

All files are on the [release page](https://github.com/Schnappi393/schnapperino/releases/latest). Each of these versions updates itself from inside the app.

### Linux: Flatpak

Download `schnapperino.flatpak`, then:

```sh
flatpak install --user schnapperino.flatpak
flatpak run io.github.schnappi393.schnapperino
```

It needs the KDE runtime from [Flathub](https://flathub.org/setup), which Flatpak installs along with it.

### Linux: AppImage

Download `Schnapperino-x86_64.AppImage`, then:

```sh
chmod +x Schnapperino-x86_64.AppImage
./Schnapperino-x86_64.AppImage
```

### Windows (x64): setup

Download and run `Schnapperino-x86-64.Installer.exe`.

### Windows (x64): portable

Unpack `Schnapperino-x86-64.Portable.zip` into a folder of your choice and start `Schnapperino.exe`. Its settings stay in that folder.

> [!NOTE]
> The Windows files aren't signed, so SmartScreen may warn when you first start them. Choose **More info**, then **Run anyway**. To check a download, compare it with `sha256-checksums.txt` on the release page.

### Your existing settings

Except for the portable version, Schnapperino uses the same settings folder as Chatterino and JilChat Chatterino: `~/.local/share/chatterino` on Linux, `%APPDATA%\Chatterino2` on Windows. Settings, tabs and the Twitch and Kick logins carry over. Don't run two of these programs at the same time, or one may overwrite the settings of the other.

Coming from the JilChat Chatterino Flatpak, log in once more to JilTV, TikTok and the providers in the Select Badge window. Flatpak keeps those logins in a keyring that only the app that saved them can open.

## Building

In addition to the existing Chatterino build dependencies, building the native engine requires the [Rust toolchain](https://rustup.rs/).

Clone the repository with its required submodules:

```sh
git clone --recurse-submodules https://github.com/Schnappi393/schnapperino.git
```

For existing clones, initialize and update the submodules:

```sh
git submodule update --init --recursive
```

Platform-specific build instructions:

- [Windows](BUILDING_ON_WINDOWS.md)
- [Windows with vcpkg](BUILDING_ON_WINDOWS_WITH_VCPKG.md)
- [Linux](BUILDING_ON_LINUX.md)
- [macOS](BUILDING_ON_MAC.md)
- [FreeBSD](BUILDING_ON_FREEBSD.md)

### AVIF Support

If a static build of `libavif` is unavailable, the bundled AVIF plugin can be disabled by defining `CHATTERINO_NO_AVIF_PLUGIN` in CMake.

Alternatively, an installed `qavif.so` plugin from [KDE kimageformats](https://invent.kde.org/frameworks/kimageformats) can provide AVIF support.

## Development

### Code Style

The C++ codebase uses [clang-format](https://clang.llvm.org/docs/ClangFormat.html). The configuration is available in [`.clang-format`](.clang-format).

### Git Blame

To exclude large formatting commits from Git blame:

```sh
git config blame.ignoreRevsFile .git-blame-ignore-revs
```

### Documentation

Additional documentation for the underlying Chatterino codebase is available through the following resources:

- [Chatterino Wiki](https://wiki.chatterino.com)
- [Contribution Guidelines](https://wiki.chatterino.com/Contributing%20for%20Developers/)
- [Doxygen Documentation](https://doxygen.chatterino.com)

### Releasing

Push a tag like `v1.1` (`git tag v1.1 && git push origin main v1.1`), or start the [Build workflow](.github/workflows/build.yml) by hand with a version. Both build the Linux and Windows files and publish the release. The version shown in the app is that tag. The notes come from `.github/release-notes/<tag>.md` if there is one, otherwise from the commits.

Installed versions find an update by comparing commits, so never rewrite the history of `main` after a release. Changes from JilChat Chatterino are merged, not rebased:

```sh
git fetch upstream
git merge upstream/main
```

## Issues

Please report bugs and feature requests in the [issue tracker](https://github.com/Schnappi393/schnapperino/issues) of this repository, not to JilChat or Chatterino.

## Credits

Schnapperino is based on [JilChat Chatterino](https://github.com/Jilence/jilchat-chatterino) by Jilence and [Chatterino 2](https://github.com/Chatterino/chatterino2) by its contributors. Through JilChat Chatterino it also contains work from:

- [Chatterino7](https://github.com/SevenTV/chatterino7)
- [Technorino](https://github.com/2547techno/technorino)
- [chatterino7 by itzAlex](https://github.com/itzAlex/chatterino7)
- [Moltorino7](https://github.com/EEVA-inc/Moltorino7)
- [Leafyrino](https://leafyrino.leafyzito.dev/)

It is an independent project and not affiliated with JilChat, Chatterino, 7TV or any of the badge providers.

## License

Schnapperino is licensed under the [MIT license](LICENSE), like Chatterino. Third-party parts keep their own licenses, see [LICENSES](LICENSES) and [resources/licenses](resources/licenses).

`jiltv-core` and `jiltv-render` are Copyright © 2026 [JilTV](https://jiltv.app/) and licensed under the Apache License 2.0.
