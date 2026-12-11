<p align="center"><img src="assets/zl_logo.png" width="160" alt="ZL"></p>

# ZL v2 — native assembly compiler
Install: macOS/Linux `sh install.sh` (or double-click `ZL Kurulum.command` on Mac), Windows: double-click `ZL Kurulum.bat` (runs ZL inside WSL; windows open through WSLg). C++17 compiler required. The installer replaces ~/bin/zl and installs hosted runtime source in ~/.zl. Add ~/bin to PATH if necessary. No Python or LLVM API. Hosted programs use a C++ runtime for system operations, kernel builds do not.

## Beginner examples
`zl compile -r examples/features.zl output`
`zl kernel examples/kernel/kernel.zl kernel.elf`
`zl compile examples/kernel/kernel.zl kernel.elf --freestanding`
`zl kernel -r examples/kernel/kernel.zl kernel.elf` (requires qemu-system-i386)
Kernel is a 32-bit x86 Multiboot ELF, not a complete operating system. Linux requires GNU as/ld; macOS requires clang and ld.lld on PATH (for example via Homebrew lld). QEMU is separate. Tested ELF creation on Linux only, not booted.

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

## url — internet ve repository

```zl
#import { url }
rep = repo("https://github.com/kullanici/proje")  // klonla / aç (yerel klasör de olur)
rep.add("dosya.txt")      rep.remove("eski.txt")    rep.save("mesaj")   // commit + push
rep.write("a.txt", "metin")  rep.read("a.txt")  rep.list()  rep.pull()  rep.history()  rep.info()

request("https://site.com/veri.csv", "indir/")          // dosya indir
request("youtube.com", "muzik/sarki.mp3", "lofi")      // sitede ARA, ilk sonucu indir
request("yt:lofi", "videolar/")                         // kısa yazım  (site:arama)
request("https://huggingface.co/gpt2", "modeller/")     // bütün model
request("https://github.com/kisi/proje")                // repository klonla

sonuc = url.search("huggingface", "turkish")   // youtube, soundcloud, huggingface,
url.show(sonuc)                                //  hf-datasets, github, wikipedia
sonuc[0].download("modeller/")
url.only = "\\.json$"                          // HF: sadece eşleşen dosyalar

url.get(link)  url.json(link)  url.post(link, veri)  url.put  url.patch  url.delete
url.upload(link, "dosya.png")  url.status(link)  url.exists(link)  url.open(link)
url.header("Authorization: Bearer TOKEN")   url.lang = "tr"   (HF_TOKEN ortam değişkeni)
```
YouTube/SoundCloud için `yt-dlp` ilk kullanımda kurulur (brew veya pip).

## yt — YouTube

```zl
#import { yt }
yt.download("https://www.youtube.com/watch?v=...")   // video indir
yt.download("lofi hip hop", "videolar/")              // ara, ilk sonucu indir
yt.audio(link, "muzik/")                              // sadece ses (mp3)
yt.playlist(link, "liste/")                           // bütün playlist
yt.quality = 720          yt.subtitles = "tr"         // kalite, altyazı
yt.show(yt.search("kelime", 5))    yt.info(link)    yt.update()
```

## qml { } — QML ile arayüz

```zl
isim = "Ahmet"
qml {
    ApplicationWindow {
        visible: true; width: 400; height: 200
        Button { text: "Merhaba {{isim}}"; onClicked: console.log("tıklandı") }
    }
}
log("pencere kapandı")
```
`{{ifade}}` ZL değerini QML'e koyar. `import` yazmazsan QtQuick, Controls ve Layouts kendiliğinden eklenir.
Gerekli: `brew install qt` (bir kere). Pencere kapanınca program devam eder.

## Klavye: keypressed / listen / key

```zl
listen {                                  // Esc'e basınca biter
    keypressed("w") { log("ileri") }
    keypressed("space") { log("zıpla") }
    keypressed("q") { break }
    keypressed() { log("tuş: ", lastkey()) }   // herhangi bir tuş
}
k = waitkey()       // bir tuşa basılana kadar bekler
k = key()           // beklemez, basılmadıysa ""
wait(1)  wait(200, "ms")  sleep(1)
```
Tuş adları: harfler/rakamlar, "space" "enter" "esc" "tab" "backspace" "up" "down" "left" "right".

## Çift tıklayarak çalıştırma

`sh install.sh` sonrası bir `.zl` dosyasına çift tıklayınca Terminal'de çalışır.
- macOS: `~/Applications/ZL.app` kurulur, `.zl` dosyaları ZL logosuyla görünür.
- Linux: `zl.desktop` ve `text/x-zl` dosya türü kurulur, pencereler X11 köprüsüyle (graphics/bridge_x11.cpp) açılır.
- Windows: `ZL Kurulum.bat`, `.zl` dosyalarını ZL simgesiyle kaydeder, çift tıklayınca WSL içinde çalıştırır; `zl` komutu da PATH'e eklenir.

## Yazı metotları (Python gibi)

```zl
"ALİ".lower()   "ali".upper()   "merhaba dünya".title()   "a,b".split(",")   "-".join(["a", "b"])
"  x ".strip()   "elma".replace("e", "a")   "abc".find("c")   "{} {ad}".format(1, ad="Ali")   "42".zfill(5)
```
Türkçe i/İ kuralları varsayılan; İngilizce için `"istanbul".upper("en")`.

## zgraphics: CustomTkinter gibi arayüz

```zl
#import { zgraphics }
void gonder() { log("merhaba ", isim.get()) }
app = zgraphics.App(480, 360, "Uygulama")
app.theme("dark", "blue")
isim = app.entry(20, 20, 220, "adını yaz")
app.button("Gönder", 20, 60, gonder)
app.checkbox("Beni hatırla", 20, 100)
app.switch("Karanlık mod", 20, 135)
app.slider(20, 175, 200, 0, 100)
app.optionmenu(["İstanbul", "Ankara"], 260, 20)
app.textbox(260, 60, 200, 120)
app.run()
```
Ayrıca: `label`, `password`, `radio`, `progressbar`, `frame`; her öğede `get()`, `set()`, `clicked()`, `configure(...)`, `hide()`, `color(...)`, `font(...)`.
`zgraphics.qml { ... }` ile QML de çalıştırılabilir.

## Güven listesi

Güven listesinde olmayan bir kütüphane (yüklenen ZL kütüphaneleri, `py:`, `c:`, `cpp:`) sadece `unsafe { }` içinde kullanılabilir ve çalışırken sorar: `y` evet, `n` hayır, `t` listeye ekle.
`zl trust` listeyi gösterir, `zl trust ad` ekler, `zl untrust ad` çıkarır. Liste: `~/.zl/trust.txt`.

