Get the file for your system from the [releases](https://github.com/pessoa736/ticotico/releases).

| System | File | How to open it |
| --- | --- | --- |
| Windows | `ticotico-windows.zip` | Unzip and open `ticotico.exe`. If Windows warns you, choose *More info*, then *Run anyway* |
| Linux | `ticotico-linux.zip` or `ticotico-linux-arm64.zip` | Unzip and run `./ticotico` |
| macOS | `ticotico-macos-arm64.zip` (Apple Silicon) or `ticotico-macos-intel.zip` | Unzip and open it. If macOS stops it, choose *Open Anyway* in System Settings, Privacy & Security |
| Android | `ticotico-android.apk` | Open the file and let the phone install it |
| Web page | `ticotico-html.zip` | Put the files on a site of your own |

The warnings appear because the programs are not signed by Microsoft or Apple. For any other system, see [BUILD.md](https://github.com/pessoa736/ticotico/blob/master/BUILD.md).

## Where the carts are

The `folder` command opens the folder on a computer:

| System | Folder |
| --- | --- |
| Windows | `%APPDATA%\Ticotico` |
| macOS | `~/Library/Application Support/Ticotico` |
| Linux | `~/.local/share/Ticotico` |
| Android | `Ticotico`, in the Files app |

The first time it opens on a computer, Ticotico copies the folder of TIC-80, if there is one. TIC-80's own folder stays as it was, and from then on the two are separate. To use another folder, start with `ticotico --fs=path`.

## New versions

The console tells you when there is a newer version, and a click opens its page. On a computer, put the new program in the place of the old one. On Android, install over it. The carts stay where they are.

The Android versions up to 26 December 2026 were another app, called TIC-80. Copy your carts out of it, with the Files app, before you uninstall it.

## `.tico` and `.tic`

Carts are saved as `.tico`. The contents are the same as in a `.tic`, and both open here.

| Command | What it does |
| --- | --- |
| `save game` | Saves `game.tico` |
| `save game.tic` | Saves with TIC-80's extension |
| `convert` | Makes the `.tico` of the open cart |
| `convert all` | Makes the `.tico` of every `.tic` in the folder |

`convert` never changes the `.tic`, nor replaces a `.tico` that is already there.

## Safety copies

What you have not saved is kept every few seconds. If the program or the computer stops, the next start offers it back.

Each save of a cart keeps the one before it, up to 20. `backup` lists them, and `backup 3` opens the third one. The file of the cart changes only when you save.
