<p align="center"><img src="media/opening.gif" width="720" alt="The opening of Ticotico: a sparrow flies in and lands on the name, over the words based on TIC-80"></p>

<p align="center"><b>English</b> · <a href="README.pt-BR.md">Português</a></p>

**Ticotico** is a fantasy computer for making, playing and sharing tiny games. It is based on [TIC-80](https://github.com/nesbox/TIC-80) by Vadim Grigoruk (Nesbox) and its contributors: the same 240x136 screen, 16 colors, 4 sound channels and editors for code, sprites, maps, sound and music, with more room for code that grows.

The name comes from the *tico-tico*, the rufous-collared sparrow, a small bird found all over Brazil.

<p align="center"><img src="media/screens.png" width="726" alt="Four screens: the code editor suggesting functions, a cart running, the sprite editor and the git screen"></p>

## What changes from TIC-80

| | In Ticotico |
| --- | --- |
| **Files** | A cart holds several files, each in its own language: `require` a Lua file from TypeScript and call its functions |
| **Languages** | TypeScript, Lua 5.5, C, Rust and, on the computer, [Rhai](https://rhai.rs), next to the ones TIC-80 has |
| **git** | A git screen (ALT+7) with commit, history, branches, pull and push, on the computer and on Android. Tiles and maps show as pictures, and conflicts are solved piece by piece. Or `project game` keeps the cart in a folder of text files, for your own editor and git |
| **Code editor** | Suggestions as you type, types and errors checked with TypeScript, which `install typescript` downloads, or with LuaLS, when you add it, find and replace, go to definition |
| **AI assistants** | `ticotico --mcp` is a server for Claude and other assistants: they make a cart, draw, run it and see the screen, while you have it open in the editor |
| **Safety copies** | What you have not saved comes back after a crash, and `backup` opens any of the last 20 saves of a cart |
| **Animation preview** | P in the sprite editor plays the selected sprite and the next ones while you draw them, at the speed your cart will use |
| **Clock** | A 3.58 MHz clock, as in the consoles of the time, for the carts that ask for it. F10 shows how much of it the game spends, and how full its memory is |
| **Game menu** | A game makes its own options, such as the volume and the difficulty, with `menuset`, and changes them while it runs |
| **vVPU** | Thousands of vectors moved and drawn in one call, in 64 KB of their own |
| **Look** | Its own bird, opening and TICOTICO palette. The other palettes are in the sprite editor's menu |
| **Carts** | Saved as `.tico`. TIC-80's `.tic` carts open as they are |

## Download

Everything is on the page of the [latest version](https://github.com/pessoa736/ticotico/releases/latest):

| System | File |
| --- | --- |
| Windows | [ticotico-windows.zip](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-windows.zip) |
| Linux | [x64](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-linux.zip) · [arm64](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-linux-arm64.zip) |
| macOS | [Apple Silicon](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-macos-arm64.zip) · [Intel](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-macos-intel.zip) |
| Android | [ticotico-android.apk](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-android.apk) |
| Web page | [ticotico-html.zip](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-html.zip) |

The programs are not signed by Microsoft or Apple, so the system may warn you the first time. On Windows, choose *More info* and *Run anyway*. On macOS, open it, close the warning, and choose *Open Anyway* in System Settings, Privacy & Security.

## First steps

1. Open Ticotico and type `new ts` to start in TypeScript, or `new lua` for Lua.
2. Press ESC for the editors, and F1 to F5 to go from code to sprites, map, sound and music.
3. Press CTRL+R to run the cart, and ESC to come back.
4. Type `save mygame` in the console. `folder` opens the folder it went to.

`help` lists the rest, with a short page for each thing that is new, such as `help files`, `help git` and `help vpu`. `wiki` opens the whole wiki inside the program, with a search, and runs its examples. This is a whole cart, with one file in TypeScript and another in Lua:

```ts
// script: ts
// clock:  3.58

const wave = require("wave")
let t: number = 0

function TIC(): void {
	cls(0)
	for(let i = 0; i < 30; i++)
		circ(i * 8 + 4, 68 + wave.height(i, t) * 40, 3, 1 + i % 12)
	t++
}
// @@@ file: wave.lua
function height(i, t)
	return math.sin(i / 4 + t / 20)
end
```

C carts are compiled by the [clang](https://clang.llvm.org) of your computer, and Rust ones by its [rustc](https://rustup.rs), after `rustup target add wasm32-unknown-unknown`. On Android, the app has both inside. The compiled cart runs anywhere, with no compiler.

## Carts and TIC-80

- Every TIC-80 cart is meant to run here the same way. If one doesn't, that is a bug: [tell us](https://github.com/pessoa736/ticotico/issues).
- A cart that uses only what TIC-80 has runs there too: `save mygame.tic` writes the old extension.
- Several files, TypeScript, Lua 5.5, C, Rust, Rhai, the clock and the vVPU exist only here. `export` makes a game with Ticotico's own player, so all of that runs in it, except Rhai on the web. It also joins the files into one script when they are all Lua 5.3 or all JavaScript, and turns a C or Rust cart into a WASM one, so the cart inside runs on TIC-80 too.
- A cart sees nothing of your computer: no files outside the cart, no commands and no network.

## Build

```
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

This is for Linux. [BUILD.md](BUILD.md) has the packages to install first, and Windows, macOS, FreeBSD, Raspberry Pi and the rest.

## Help and ideas

Report a problem or suggest something in the [issues](https://github.com/pessoa736/ticotico/issues). A problem that also happens in TIC-80 is better reported [there](https://github.com/nesbox/TIC-80/issues), where it helps everyone. The API that both share is in [TIC-80's wiki](https://github.com/nesbox/TIC-80/wiki).

What is planned is in the [roadmap](https://github.com/pessoa736/ticotico/blob/doc/ROADMAP.md), and what was done is in the [changelog](https://github.com/pessoa736/ticotico/blob/doc/CHANGELOG.md), both in Portuguese.

## Credits and license

Ticotico exists because TIC-80 does. TIC-80 is made by [Nesbox](https://github.com/nesbox) and the people below. If you like it, [support it](https://nesbox.itch.io/tic80).

<details>
<summary>People who made TIC-80</summary>

* Filippo Rivato — [Twitter @HomineLudens](https://twitter.com/HomineLudens)
* Fred Bednarski — [Twitter @FredBednarski](https://twitter.com/FredBednarski)
* Al Rado — [Twitter @alrado2](https://twitter.com/alrado2)
* Trevor Martin — [Twitter @trelemar](https://twitter.com/trelemar)
* MonstersGoBoom — [Twitter @MonstersGoBoom](https://twitter.com/MonstersGo)
* Matheus Lessa — [Twitter @matheuslrod](https://twitter.com/matheuslrod)
* CliffsDover — [Twitter @DancingBottle](https://twitter.com/DancingBottle)
* Frantisek Jahoda — [GitHub @jahodfra](https://github.com/jahodfra)
* Guilherme Medeiros — [GitHub @frenetic](https://github.com/frenetic)
* Andrei Rudenko — [GitHub @AndreiRudenko](https://github.com/AndreiRudenko)
* Phil Hagelberg — [@technomancy](https://technomancy.us/colophon)
* Rob Loach — [Twitter @RobLoach](https://twitter.com/RobLoach) [GitHub @RobLoach](https://github.com/RobLoach)
* Wade Brainerd — [GitHub @wadetb](https://github.com/wadetb)
* Paul Robinson — [GitHub @paul59](https://github.com/paul59)
* Stefan Devai — [GitHub @stefandevai](https://github.com/stefandevai) [Blog stefandevai.me](https://stefandevai.me)
* Damien de Lemeny — [GitHub @ddelemeny](https://github.com/ddelemeny)
* Adrian Siekierka — [GitHub @asiekierka](https://github.com/asiekierka) [Website](https://asie.pl/)
* Jay Em (Sweetie16 palette) — [Twitter @GrafxKid](https://twitter.com/GrafxKid)
* msx80 — [Twitter @msx80](https://twitter.com/msx80) [Github msx80](https://github.com/msx80)
* Josh Goebel — [Twitter @dreamer3](https://twitter.com/dreamer3) [Github joshgoebel](https://github.com/joshgoebel)
* Joshua Minor — [GitHub @jminor](https://github.com/jminor)
* Julia Nelz — [Github @remi6397](https://github.com/remi6397) [WWW](https://nelz.pl)
* Thorben Krüger — [Mastodon @benthor@chaos.social](https://chaos.social/@benthor)
* David St—Hilaire — [GitHub @sthilaid](https://github.com/sthilaid)
* Alec Troemel — [Github @alectroemel](https://github.com/AlecTroemel)
* Kolten Pearson — [Github @koltenpearson](https://github.com/koltenpearson)
* Cort Stratton — [Github @cdwfs](https://github.com/cdwfs)
* Alice — [Github @aliceisjustplaying](https://github.com/aliceisjustplaying)
* Sven Knebel — [Github @sknebel](https://github.com/sknebel)
* Graham Bates — [Github @grahambates](https://github.com/grahambates)
* Kii — [Github @kiikrindar](https://github.com/kiikrindar)
* Matt Westcott — [Github @gasman](https://github.com/gasman)
* NuSan — [Github @TheNuSan](https://github.com/thenusan)
* Li Jin — [Github @pigpigyyy](https://github.com/pigpigyyy)
* Dania Rifki — [Github @Kaleidosium](https://github.com/Kaleidosium)
* Carsten Teibes — [GitHub @carstene1ns](https://github.com/carstene1ns)

</details>

Both are under the [MIT license](LICENSE). The licenses of the libraries inside are in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) and in the [LICENSES](LICENSES) folder.
