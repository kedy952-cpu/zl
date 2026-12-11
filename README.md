<p align="center"><img src="assets/zl_logo.png" width="160" alt="ZL"></p>

# ZL v2 — native assembly compiler
Install: macOS/Linux `sh install.sh` (or double-click `ZL Kurulum.command` on Mac), Windows: double-click `ZL Kurulum.bat` (runs ZL inside WSL; windows open through WSLg). C++17 compiler required. The installer replaces ~/bin/zl and installs hosted runtime source in ~/.zl. Add ~/bin to PATH if necessary. No Python or LLVM API. Hosted programs use a C++ runtime for system operations, kernel builds do not.

## Beginner examples
`zl compile -r examples/features.zl output`
`zl kernel examples/kernel/kernel.zl kernel.elf`
`zl compile examples/kernel/kernel.zl kernel.elf --freestanding`
`zl kernel -r examples/kernel/kernel.zl kernel.elf` (requires qemu-system-i386)
`zl kernel -r examples/zlos/shell.zl zlos.elf` boots ZLOS, a small kernel with a shell (help, clear, time from the CMOS clock, echo, reboot, shutdown; arrow keys recall earlier commands). Kernel code can use `print(x)` (no new line), `log(x)`, `log.clear()`, `input(prompt)`, `inb/outb/inw/outw/inl/outl`, functions, `if/elif/else`, `while`, string `==`.
Kernel is a 32-bit x86 Multiboot ELF, not a complete operating system. Linux requires GNU as/ld; macOS requires clang and ld.lld on PATH (for example via Homebrew lld). QEMU is separate. 

## Source libraries
`#import { screen }` or multiline imports. Local files take precedence over cached packages in ~/.zl/libs (override ZL_LIB_DIR). Set `ZL_REPOSITORY` to a trusted HTTPS directory serving NAME.zl files; `zl install NAME` downloads and caches a source library. Missing imports automatically download from that directory. No public ZL registry is supplied; network installation not tested. Imports expand recursively, duplicate canonical files are skipped, cycles fail. `zl expand input.zl combined.zl` shows the merged source. Use only trusted source packages; no signatures or version resolution. In kernel mode helper functions with no arguments and no return value are inlined; no runtime imports or libc. Only supported kernel statements are allowed.

## Current limitations
Hosted _struct supports basic named fields, not C++ binary layout. isanum checks ASCII digit strings or integer values; isaletter checks ASCII letters. system.exec runs shell commands, returns captured stdout or a string exit status if capture_output=false; UTF-8 only (no transcoding). startsandbox and sandbox.exec require Linux bubblewrap; macOS fails closed. Sandbox script is provided as stdin to the command. Sandbox execution not tested. Kernel supports VGA text output, constant uint16 pointer writes, while(true), limited inline asm and no-argument helper functions. General functions, interrupts, paging, full structs and hosted APIs in kernels are not implemented. Windows runs through WSL (see install). Existing Ursina example unsupported.

## Built-in library: re (regex)
`#import { re }` works without any file (internal library, native C++ std::regex engine, ECMAScript syntax: groups, `|`, `{n,m}`, `\d \w \s`, lookahead). A file named re.zl next to your program overrides it.
`re.test(text, p)`, `re.match(text_or_list, p)` (position or -1), `re.match_all`, `re.find`, `re.find_all`, `re.groups`, `re.replace(text, p, new)` (`$1` for groups), `re.split`, `re.tokenize(text, [["TYPE", "pattern"], ...])` → list of tokens with `.type`, `.value`, `.pos`, `.show()`. Longest match wins; `SKIP` rules are dropped; unknown characters become `ERROR` tokens.
Strings: `"\d"` now keeps the backslash (only `\n \t \r \\ \" \'` are escapes). New built-ins: `len`, `typeof`, `append`, `substr`, and `text[i]` indexing (UTF-8 characters). Positions count characters; character classes like `[çğ]` work on bytes, so use plain text for Turkish letters.

## Built-in library: zai (AI, written in ZL)
`#import { zai }` — the whole library is ZL code (stdlib/zai_*.zl), compiled to machine code by the fast path.
- Numbers / labels: `zai.train(x, y)`, `zai.predict(x)`, or `m = zai.createmodel("name", "auto" | "linear" | "nn")`, `zai.train(m, x, y, steps)`, `zai.predict(m, x)`.
- Language models (small GPT transformer): `m = zai.createmodel("name", "llm")`, optional `m.config(context, dim, layers, heads, batch)`, `zai.trainllm(m, "file.txt", steps)` (a BPE tokenizer is learned from the file if none is given), `zai.generate(m, "start", length, temperature)`, `zai.chat(m, "message", "system prompt")` for files in chat format (`<|system|>...<|end|> <|user|>...<|end|> <|assistant|>...<|end|>`), `zai.save(m, "m.zai")`, `zai.load("m.zai")`.
- Training shuffles the data: every step takes a new random batch (reshuffled after each pass).
- Tokenizer: `tok = zai.tokenizer()`, `tok.train(text, size)` / `tok.trainfile(path, size)`, `tok.encode`, `tok.decode`, `tok.tokens`, `tok.add_special`, `tok.save(path)`, `zai.loadtokenizer(path)`.
- Hugging Face: `zai.hf.search("query")`, `zai.hf.files(repo)`, `zai.hf.download(repo, file)`, `zai.hf.text(repo, rows, column)` (rows of any dataset saved as a .txt file, ready for trainllm). Uses curl; set HF_TOKEN for private/gated repos. Files go to ~/.zl/hf.
- Ollama: `zai.createmodel("llama3.2", "ollama")`, `zai.ask(m, "question")`.

## Typed arrays and ownership
`floats(n)`, `ints(n)`, `copy(a)`, `len(a)`, `a[i]`, plus `exp`, `ln`, `sqrt`, `tanh`, `abs`, `floor`, `rand`, `randn`, `seed`, `bytes(text)`, `text_of(ints)`, `replace(text, old, new)`, `chr`, `ord`, `f.savearray(path, a)`, `f.loadarray(path)`. Arrays are bounds-checked. An array made in a function and only used there is freed when the function ends; parameters are borrowed; only arrays made inside a function can be returned. The runtime is compiled once and cached as runtime.cpp.o.

## Command line: argv / zargv
`argv` and `argc` are always available: `argv[0]` is the command, `argv[1]` the first argument. Pass arguments with `zl run prog.zl a b` or `zl compile -r prog.zl out a b`.
`#import { zargv }` adds: `zargv.read_terminal(n)` (line n of the input, starting at 1) or `zargv.read_terminal()` (all input), `zargv.lines()`, `zargv.args()`, `zargv.count()`, `zargv.get(i, default)`, `zargv.has("fast")` (`--fast`), `zargv.option("name", default)` (`--name=x` or `--name x`), `zargv.command()`, `zargv.program()`, `zargv.env("HOME", default)`, `zargv.piped()`, `zargv.error(msg)`, `zargv.exit(code)`.

## zasm: see the assembly of ZL code
`log(zasm("x = 1 + 2"))` prints the assembly the compiler makes for that code; `zasm_file("prog.zl")` does the same for a file. No import needed. It runs the installed `zl` (~/bin/zl, or set ZL_COMPILER). Output is for this computer's CPU (arm64 on Apple Silicon, x86-64 on Intel).

## Built-in library: f (files and folders)
`#import { f }` — `d = f.open(path, mode, encoding)` with modes `r`, `w`, `a`/`add`, `rb`, `wb`, `ab` and encodings UTF-8 (default), ASCII, LATIN-1, ISO-8859-9 (Turkish Windows files). File methods: `d.read()`, `d.read(n)`, `d.readline()`, `d.lines()`, `d.write(x)`, `d.eof()`, `d.close()`; in `rb`/`wb` modes data is a list of byte numbers.
`f.create(path)` (new empty file, false if it exists), `f.delete(path)` (file or empty folder; `f.delete(folder, true)` removes a folder with its contents), `f.zip(path[, out.zip])`, `f.unzip(zip[, folder])` (uses the system zip/unzip), `f.list(folder)`, `f.read(path)`, `f.write(path, text)`, `f.append(path, text)`, `f.exists`, `f.isdir`, `f.size`, `f.mkdir`, `f.copy`, `f.move`. `log` now prints lists like `["a", "b"]`.

## f is built in (no import)
`f.open`, `f.read`, `f.list`, ... work in every program. `f.files(folder)` / `f.folders(folder)` give full paths. A variable named `f` simply hides it. `#import { f }` still compiles.

## for-in loops (Python style)
`for (x in list) { }`, `for (c in "text") { }`, `for (line in f.open("a.txt")) { }`, `for (path in f.files("folder")) { content = f.read(path) }`, `for (i in range(1, 10)) { }`. Parentheses are optional: `for x in [1, 2] { }`. `break` and `continue` work.

## Safety (Rust-inspired)
Checked when compiling: reading a variable before it has a value is an error; `const NAME = value` cannot be changed or declared twice; `asm(...)` and `native.*(...)` must be inside `unsafe { ... }`.
Checked while running: a variable keeps its type (None can become anything, int and float mix); integer overflow stops the program instead of wrapping; list and string indexes are bounds-checked.
Not like Rust: there is no borrow checker (ZL manages memory itself, there are no pointers to misuse), and type errors are found at run time, not compile time. Kernel mode (`zl kernel`) is unchanged.

## Speed: native fast path (C++ style)
Variables whose type is known — declared (`int n = 0`, `float x`, `bool ok`) or inferred because every value given to them is a number/bool — are kept unboxed in registers/stack and compiled to plain machine instructions. Functions whose parameters and return type are all `int`/`float`/`bool`/`void` and whose bodies only do number work are compiled as native functions (they can still be called from any code). Everything else uses the dynamic path as before. Overflow and division by zero are still checked. Example: a 2-million-step sum loop went from 2.2 s / 1.5 GB to 0.02 s / 3 MB.
Tip: give types to hot code — `float mesafe(float x, float y) { ... }` — strings, lists and objects stay dynamic.

## Built-in library: media (player, converter, recorder)
`#import { media }` — needs ffmpeg (`brew install ffmpeg`); for the full player window install mpv (`brew install mpv`), otherwise ffplay is used.
- `media.open(path)` (info: type, length, size, fps), `media.play(path)` / `media.play(path, "flv")` (force a decoder) / `media.play(path, "", false)` (play in the background), `media.playlist([...])`, `media.formats()`.
- On Mac video plays in ZL's player window (player.mm, built by install.sh into ~/.zl/media/player.so): play/pause, seek bar, time, volume, fullscreen; keys: space, left/right (5 s), up/down (volume), f, esc, q. Video is decoded at full size with lanczos + accurate colour and scaled smoothly by the window (sharp on Retina). Without it: ZL's simple window (the zgraphics bridge): `media.window(width, height)` sets its size on screen, the picture inside follows `media.graphics(...)`; close the window to stop. `media.player_app("mpv")` switches to mpv.
- Player window (mpv): buttons, seek bar, volume, playlist, subtitles; keyboard: space pause, arrows seek, f fullscreen. From code while it plays in the background: `media.pause()`, `resume()`, `toggle()`, `seek(s)`, `skip(s)`, `volume(0-100)`, `next()`, `prev()`, `stop()`, `position()`.
- Picture: `media.graphics("4k" | "8k" | "1440p" | "1080p" | "auto")` or `media.graphics(width, height, fullscreen, fps)`, `media.scaling("lanczos" | "bicubic" | "bilinear")`.
- Hardware: `media.component("metal" | "cuda" | "cpu" | "auto")` — VideoToolbox on Mac, NVDEC/NVENC on NVIDIA; falls back to cpu if it fails.
- `media.convert(path, "zp3" | "zp4" | "mp3" | "mp4" | "wav" | "mkv" ...)`.
- `media.create(target, kind)` makes an empty file; `media.create(target, kind, "screen" | "region" | "camera" | "mic", seconds, [x, y, w, h])` records (seconds = 0: until q). On Mac allow the terminal under Privacy & Security > Screen Recording / Camera / Microphone.
- 4k / 8k: on Mac, h264 / hevc / prores files play with hardware decoding (AVFoundation) straight to the screen; other formats go through ffmpeg with VideoToolbox decoding. `media.graphics("4k")` renders the picture at 3840x2160.
- `media.ai(true)`: AI layer while playing — noise cleanup, high quality upscale to 4k, detail sharpening and automatic tone / colour from Apple's image analysis (Core Image, on the GPU). If the program also defines `api = "https://..."` (and optional `api_key`), convert / create send the file to that API (form field `file`) and save the answer as name_ai.ext.
- zp3 / zp4 are lossless formats written in ZL (stdlib/media_codec.zl): prediction (FLAC style for sound, previous frame / left pixel for video, key frame every 60 frames) + zero runs + Rice codes. Typical size: zp3 about 1/3 of WAV, zp4 about 1/3 of raw frames — much bigger than mp4, but exact.

## Python and C / C++ libraries
- Install: `zl install py:numpy` (into ~/.zl/python, which also sees your system packages), `zl install cpp:sqlite` (Homebrew on Mac, apt on Linux), `zl install github:user/repo`; also `zl uninstall`, `zl update`, `zl info`, `zl list`.
- Python: `#import { py:numpy }`, `#import { py:numpy=np }` (other name), `#import { py:os.path }`. A missing module is installed automatically. Then `np.array([1, 2])`, `obj.attribute`, `obj[i]`, `for (x in obj)`, `len(obj)`. Numbers, text, lists and dicts come back as ZL values (dicts as objects: `d.key` or `d["key"]`); everything else stays a Python object you can keep calling. Also `py.eval("expr")`, `py.exec("code")` (runs in Python's __main__, so e.g. Ursina's `update()` can be defined there), `py.set("name", value)` / `py.get("name")` to share values, `py.install("package")`. Named arguments work for Python calls: `ursina.Entity(model="cube", scale=2)`. `zl install NAME` falls back to PyPI when NAME is not a ZL library.
- C / C++: `#import { c:sqlite3 }` links a library (pkg-config when available), `#import { cpp:helper.cpp }` compiles your own C/C++ file into the program. Call `extern "C"` functions inside `unsafe { }` with `native.name(...)`: up to six arguments, ints, text (as `const char*`) and ints/floats arrays (as pointers); the result is an int.

## Platforms: macOS, Linux, Windows (WSL)
Every built-in library works on macOS, Linux and Windows. On Windows ZL runs inside WSL (`ZL Kurulum.bat`), and the libraries reach the Windows side where it matters:

| library | macOS | Linux | Windows (WSL) |
|---|---|---|---|
| zgraphics | Cocoa window | X11 window | WSLg window |
| media play | ZL player / mpv / ffplay | mpv / ffplay | mpv / ffplay (WSLg) |
| media record | avfoundation | x11grab, v4l2, pulse | Windows desktop, camera, mic through Windows' `ffmpeg.exe` (`winget install ffmpeg`) |
| media hardware | VideoToolbox | NVIDIA cuda / nvenc | NVIDIA cuda / nvenc |
| media AI | Upscayl / Real-ESRGAN | Real-ESRGAN (Linux build, downloaded) | same as Linux |
| disk | diskutil, ~/Desktop ... | lsblk, ~/Desktop ... | Windows drives (C:, D:), Windows Desktop / Documents (also in OneDrive), Explorer |
| url / yt | Homebrew or pip yt-dlp, `open` | pip or apt yt-dlp, `xdg-open` | pip or apt yt-dlp, Windows browser |
| zai Ollama | localhost | localhost | localhost, then Ollama on Windows |
| sounds | macOS sounds | freedesktop sounds | Windows sounds |

`#import { platform }` gives the same tools to your programs: `platform.name` ("mac", "linux", "wsl"), `platform.mac` / `linux` / `wsl`, `platform.open(path_or_link)`, `platform.sound(file)`, `platform.beep("move" | "capture" | "check" | "end" | "error")`, `platform.has("ffmpeg")`, `platform.install("yt-dlp")` (Homebrew / pip / apt / dnf / pacman), `platform.hint("mpv")`, and on WSL `platform.winhome()`, `platform.winfolder("Desktop")`, `platform.winpath(p)`, `platform.linuxpath(p)`, `platform.powershell(code)`.

## Built-in library: disk (hard disks, volumes, folders)
`#import { disk }` — works on macOS and Linux (uses `df`, `du`, `find`; `diskutil` on Mac, `lsblk` on Linux). Paths may start with `~/`.

```zl
#import { disk }
disk.drive("USB")                         // choose the disk to work on: volume name, mount ("/Volumes/USB"),
                                          //   device ("disk4s1", "/dev/sdb1"), "C:" on Windows/WSL, or "/"
disk.drive()                              // the chosen disk;  disk.drive("") = back to the current folder
disk.show()                               // table of every mounted disk
for (v in disk.list()) {                  // disk.list(true) also shows system/virtual volumes
    log(v.name, " ", v.mount, " ", disk.human(v.free), " free of ", disk.human(v.total))
}
v = disk.info(".")                        // the disk a file/folder is on: .device .mount .total .used .free .percent .name
disk.free()   disk.total()   disk.used()   disk.percent()   // chosen disk (or pass a path: disk.free("/"))
disk.human(123456789)                     // "117.7 MB"
disk.usage("~/Downloads")                 // size of a folder in bytes (du)
disk.biggest("~/Downloads", 10)           // 10 largest files: [[bytes, path], ...]
disk.find("~/Desktop", "*.zl")            // search by name, recursive, case ignored
disk.walk("examples")                     // every file below a folder (full paths)
disk.modified("a.txt")                    // last change time (unix seconds)
disk.home()   disk.desktop()   disk.downloads()   disk.root()   disk.system()
log(disk.drives())                        // physical disks and partitions
log(disk.details("disk0"))                // diskutil info / lsblk details
b = disk.sector("/dev/disk0", 0)          // raw bytes of one sector, READ ONLY, run with sudo
disk.open("~/Desktop")                    // open in Finder / file manager

disk.create_mainfolder("Projects")        // a main folder like Desktop / Downloads (home, or the chosen disk's root)
disk.mainfolder("Downloads")              // full path of a main folder ("İndirilenler", "Masaüstü" work too)
disk.mainfolders()                        // the main folders
disk.createfolder("photos/2025", "~/Projects")   // a folder inside a folder (parents are made)
disk.create("~/Projects/notes.txt", "hello")     // a new file, with optional text
disk.read("~/Projects/notes.txt")         // text of a file; for a folder, the names inside it
```
After `disk.drive(...)`, relative paths (`disk.find("photos", "*.jpg")`, `disk.usage("")`) are inside the chosen disk. See `examples/disk_ornek.zl`.

## url — internet and repositories

```zl
#import { url }
rep = repo("https://github.com/user/project")  // clone / open (a local folder works too)
rep.add("file.txt")      rep.remove("old.txt")    rep.save("message")   // commit + push
rep.write("a.txt", "text")  rep.read("a.txt")  rep.list()  rep.pull()  rep.history()  rep.info()

request("https://site.com/data.csv", "downloads/")       // download a file
request("youtube.com", "music/song.mp3", "lofi")        // SEARCH the site, download the first hit
request("yt:lofi", "videos/")                           // short form  (site:query)
request("https://huggingface.co/gpt2", "models/")       // a whole model
request("https://github.com/someone/project")           // clone a repository

result = url.search("huggingface", "turkish")  // youtube, soundcloud, huggingface,
url.show(result)                               //  hf-datasets, github, wikipedia
result[0].download("models/")
url.only = "\\.json$"                          // HF: only matching files

url.get(link)  url.json(link)  url.post(link, data)  url.put  url.patch  url.delete
url.upload(link, "file.png")  url.status(link)  url.exists(link)  url.open(link)
url.header("Authorization: Bearer TOKEN")   url.lang = "en"   (HF_TOKEN environment variable)
```
For YouTube/SoundCloud, `yt-dlp` is installed on first use (brew or pip).

## yt — YouTube

```zl
#import { yt }
yt.download("https://www.youtube.com/watch?v=...")   // download a video
yt.download("lofi hip hop", "videos/")                // search, download the first hit
yt.audio(link, "music/")                              // audio only (mp3)
yt.playlist(link, "playlist/")                        // a whole playlist
yt.quality = 720          yt.subtitles = "en"         // quality, subtitles
yt.show(yt.search("words", 5))    yt.info(link)    yt.update()
```
Download only videos you are allowed to (your own, or ones whose license allows it).

## qml { } — user interfaces with QML

```zl
name = "Ahmet"
qml {
    ApplicationWindow {
        visible: true; width: 400; height: 200
        Button { text: "Hello {{name}}"; onClicked: console.log("clicked") }
    }
}
log("window closed")
```
`{{expression}}` puts a ZL value into the QML. If you write no `import`, QtQuick, Controls and Layouts are added automatically.
Requires: `brew install qt` (once). The program continues when the window closes.

## Keyboard: keypressed / listen / key

```zl
listen {                                  // ends when Esc is pressed
    keypressed("w") { log("forward") }
    keypressed("space") { log("jump") }
    keypressed("q") { break }
    keypressed() { log("key: ", lastkey()) }   // any key
}
k = waitkey()       // waits until a key is pressed
k = key()           // does not wait, "" if nothing was pressed
wait(1)  wait(200, "ms")  sleep(1)
```
Key names: letters/digits, "space" "enter" "esc" "tab" "backspace" "up" "down" "left" "right".

## Run by double-clicking

After `sh install.sh`, double-clicking a `.zl` file runs it in Terminal.
- macOS: `~/Applications/ZL.app` is installed and `.zl` files show the ZL logo.
- Linux: `zl.desktop` and the `text/x-zl` file type are installed; windows open through the X11 bridge (graphics/bridge_x11.cpp).
- Windows: `ZL Kurulum.bat` registers `.zl` files with the ZL icon and runs them inside WSL on double-click; the `zl` command is added to PATH too.

## String methods (Python style)

```zl
"ALİ".lower()   "ali".upper()   "merhaba dünya".title()   "a,b".split(",")   "-".join(["a", "b"])
"  x ".strip()   "elma".replace("e", "a")   "abc".find("c")   "{} {name}".format(1, name="Ali")   "42".zfill(5)
```
Turkish i/İ rules are the default; for English use `"istanbul".upper("en")`.

## zgraphics: CustomTkinter-style interfaces

```zl
#import { zgraphics }
void send() { log("hello ", name.get()) }
app = zgraphics.App(480, 360, "App")
app.theme("dark", "blue")
name = app.entry(20, 20, 220, "type your name")
app.button("Send", 20, 60, send)
app.checkbox("Remember me", 20, 100)
app.switch("Dark mode", 20, 135)
app.slider(20, 175, 200, 0, 100)
app.optionmenu(["Istanbul", "Ankara"], 260, 20)
app.textbox(260, 60, 200, 120)
app.run()
```
Also: `label`, `password`, `radio`, `progressbar`, `frame`; every widget has `get()`, `set()`, `clicked()`, `pressed()` (mouse button held on it, for drag and drop), `configure(...)`, `hide()`, `color(...)`, `font(...)`.
QML also runs with `zgraphics.qml { ... }`.

### Moving things: zgraphics.move_to + tween
`zgraphics.move_to(object, where, tween)` moves a widget (or any object with `x` / `y`). `where` is a pixel position `[x, y]`, a grid cell `zgraphics.grid(col, row)` or another widget. `tween` is optional: without it the object jumps at once; with it the object glides smoothly, like Roblox TweenService.

```zl
#import { zgraphics }
app = zgraphics.App(500, 400, "Game")
box = app.button("Box", 20, 20)

tw = zgraphics.tween(1, "quad", "out")             // like TweenInfo.new(time, EasingStyle, EasingDirection, RepeatCount, Reverses, DelayTime)
zgraphics.move_to(box, [300, 120], tw)             // to a pixel position
zgraphics.gridsize(40)                             // grid cell size (gridsize(w, h, start_x, start_y))
zgraphics.move_to(box, zgraphics.grid(3, 2), tw)   // to column 3, row 2
zgraphics.move_to(box, [10, 10], 0.5)              // a number = time in seconds (quad, out)
zgraphics.move_to(box, [10, 10])                   // no tween: jump
app.run()
```
- `zgraphics.tween(time = 1, style = "quad", direction = "out", repeat = 0, reverses = false, delay = 0)` (also `zgraphics.TweenInfo(...)`). Styles: `linear`, `sine`, `quad`, `cubic`, `quart`, `quint`, `exponential`, `circular`, `back`, `bounce`, `elastic`; directions: `in`, `out`, `inout`. Roblox names such as `"Enum.EasingStyle.Back"` work too. `repeat = -1` repeats forever; `reverses = true` goes back after each run.
- `move_to` returns the running tween: `.wait()` (wait until it ends, the window keeps drawing), `.pause()`, `.play()`, `.cancel()`, `.done()`. A new `move_to` on the same widget replaces the old one.
- Tweens advance inside `app.update()` / `app.run()`; in your own loop just call `app.update()`. Also: `zgraphics.pos(obj)` → `[x, y]`, `zgraphics.ease(style, direction, t)`.
See `examples/tween_ornek.zl`.

### Images: zgraphics.image
`zgraphics.image(path, where, scaling, zoffset)` shows a picture in the last opened window and returns it as a widget (so `move_to`, `move`, `hide`, `destroy` work on it).
```zl
app = zgraphics.App(600, 400, "Pictures")
cat = zgraphics.image("cat.png", [100, 50])                        // natural size at a position
icon = zgraphics.image("icon.jpg", zgraphics.grid(2, 1), [0.5, 0.5], 3)   // grid cell, half size, layer 3
web = zgraphics.image("https://example.com/a.png", [0, 0], 2)      // downloaded once into ~/.zl/images
zgraphics.move_to(cat, [300, 200], zgraphics.tween(1, "bounce", "out"))
cat.source("dog.png")   cat.scale(2)   cat.scale(1, 0.5)   cat.zindex(5)   cat.opacity(0.5)
canvas.image("cat.png", x, y, w, h)       // draw a picture inside a canvas (w / h = 0: natural size)
zgraphics.image_size("cat.png")           // [width, height]
```
- `scaling` is a number or `[x, y]` factors; `zoffset` is the layer (higher is drawn on top; canvases and widgets have `zindex(n)` too).
- PNG is decoded by ZL itself (all PNG types, transparency, interlaced); JPG, GIF, WebP, HEIC, BMP... are converted with `sips` (Mac), `ffmpeg` or ImageMagick. A picture that cannot be read shows a crossed box.
- Pictures are smoothly scaled and sharp on Retina. Image widgets let clicks through to what is under them.

Full game example: `examples/satranc.zl` — chess.com-style chess against a bot (drag and drop, sliding pieces, chess clocks for you and the bot with increments, move list, eval bar, captured pieces, promotion picker, undo, flip, hint, resign). The pieces are `zgraphics.image` widgets moved with `move_to`; the images are in `examples/satranc_taslar/` (the "cburnett" set by Colin M.L. Burnett, CC BY-SA 3.0 / GPL, as used by lichess). If that folder is missing they are downloaded, and without internet the pieces are drawn with shapes.

## Trust list

A library that is not on the trust list (installed ZL libraries, `py:`, `c:`, `cpp:`) can only be used inside `unsafe { }` and asks when it runs: `y` yes, `n` no, `t` add to the list.
`zl trust` shows the list, `zl trust name` adds, `zl untrust name` removes. The list: `~/.zl/trust.txt`.
