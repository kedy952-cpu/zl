<p align="center"><img src="assets/zl_logo.png" width="140" alt="ZL"></p>

# ZL rehberi

Bu dosyada ZL'de ne varsa topladım: dilin kendisi, gömülü kütüphaneler, komut satırı. Her şeyin yanında küçük bir örnek var, çoğunu kopyalayıp direkt çalıştırabilirsin.

Kurulum:

| Sistem | Çift tıkla | Ya da terminalde |
|---|---|---|
| macOS | `ZL Kurulum.command` | `sh install.sh` |
| Linux | | `sh install.sh` |
| Windows | `ZL Kurulum.bat` | `powershell -ExecutionPolicy Bypass -File install.ps1` |

Mac'te "Xcode license" diye bir şey çıkarsa önce `sudo xcodebuild -license accept` yaz, sonra tekrar kur. Linux'ta pencereli programlar için `libx11-dev libfreetype-dev pkg-config` gerekiyor, kurulum eksikse söylüyor.

Windows'ta ZL, WSL (Windows'un içindeki Linux) ile çalışıyor. WSL yoksa kurulum soruyor ve kendisi kuruyor (bir kere yeniden başlatmak gerekiyor). Pencereler normal Windows penceresi gibi açılıyor.

Çalıştırmak için `zl run dosya.zl`. Ya da `.zl` dosyasına çift tıkla: Mac'te Terminal'de, Linux'ta terminalde, Windows'ta komut penceresinde açılıyor. Kurulum sırasında çalışma ortamı da bir kere derleniyor, ilk program beklemeden açılıyor.

GitHub'a yüklemek için `GitHub Yukle.command` (Mac'te çift tıkla, Linux'ta `sh "GitHub Yukle.command"`).

---

## İçindekiler

1. [Komut satırı](#1-komut-satırı)
2. [Temeller](#2-temeller)
3. [Tipler](#3-tipler)
4. [Koşullar ve döngüler](#4-koşullar-ve-döngüler)
5. [Fonksiyonlar](#5-fonksiyonlar)
6. [Modüller (sınıflar) ve struct](#6-modüller-sınıflar-ve-struct)
7. [Hazır fonksiyonlar](#7-hazır-fonksiyonlar)
8. [Yazı metotları](#8-yazı-metotları)
9. [Listeler ve diziler](#9-listeler-ve-diziler)
10. [Dosyalar: f](#10-dosyalar-f)
11. [Klavye ve bekleme](#11-klavye-ve-bekleme)
12. [Güvenlik: const, unsafe, güven listesi](#12-güvenlik-const-unsafe-güven-listesi)
13. [Hız: compute, parallel, gpu, native](#13-hız-compute-parallel-gpu-native)
14. [Sistem: system, sandbox, asm, zasm](#14-sistem-system-sandbox-asm-zasm)
15. [scenario / scene](#15-scenario--scene)
16. [Kütüphaneler: import](#16-kütüphaneler-import)
17. [re (regex)](#17-re-regex)
18. [zargv (argümanlar)](#18-zargv-argümanlar)
19. [zai (yapay zeka)](#19-zai-yapay-zeka)
20. [media (oynatıcı, çevirici, kayıt)](#20-media-oynatıcı-çevirici-kayıt)
21. [url (internet, repository)](#21-url-internet-repository)
22. [yt (YouTube)](#22-yt-youtube)
23. [zgraphics (pencere ve arayüz)](#23-zgraphics-pencere-ve-arayüz)
24. [qml { }](#24-qml--)
25. [Python, C ve C++](#25-python-c-ve-c)
26. [zmath ve zray3d](#26-zmath-ve-zray3d)
27. [Kernel modu](#27-kernel-modu)

---

## 1. Komut satırı

```
zl run program.zl [argümanlar]        # derle ve çalıştır
zl compile program.zl cikti           # çalıştırılabilir dosya yap
zl compile -r program.zl cikti a b    # yap ve hemen çalıştır
zl emit-asm program.zl cikti.s        # assembly'sini göster
zl expand program.zl birlesik.zl      # import'ları açılmış hali
zl install isim                       # kütüphane kur (py:numpy, cpp:sqlite, github:kisi/repo da olur)
zl uninstall / update / info isim
zl list
zl trust                              # güven listesini göster
zl trust isim / zl untrust isim
zl kernel kernel.zl kernel.elf        # işletim sistemsiz çekirdek
```

`zl compile program.zl ~/bin/komut` dersen her yerden `komut` diye çalışan bir program olur.

## 2. Temeller

```zl
// tek satır yorum
/* çok satırlı
   yorum */

isim = "Ahmet"
yas = 17
log("Merhaba ", isim, ", yaşın ", yas)
```

`log` istediğin kadar şeyi yan yana yazar, sonunda satır atlar. Satır sonuna `;` koymana gerek yok, koyarsan da kızmaz.

Yazılarda kullanılan kaçış karakterleri: `\n \t \r \\ \" \'`. Başka bir şey yazarsan, mesela `"\d"`, ters bölü olduğu gibi kalır. Regex yazarken işe yarıyor.

Değişkene değer vermeden okuyamazsın, derlerken hata verir:

```zl
log(x)      // hata: 'x' is used before it gets a value
```

## 3. Tipler

Tip yazmak zorunda değilsin ama yazarsan program hızlanıyor (bkz. [Hız](#13-hız-compute-parallel-gpu-native)).

| Tip | Ne |
|---|---|
| `int`, `int64`, `uint8`, `uint16`, `uint32`, `uint64` | tam sayılar |
| `float`, `double` | ondalıklı |
| `bool` | `true` / `false` (ekrana 1 / 0 yazar) |
| `string`, `char` | yazı |
| `ints`, `floats` | hızlı sayı dizileri |
| `any` | ne olursa |
| `void` | fonksiyon bir şey döndürmüyor |

```zl
int sayac = 0
float pi = 3.14
string ad = "ZL"
bool hazir = true
```

Bir değişken tipini korur. `x = 5` dedikten sonra `x = "yazı"` dersen çalışırken hata verir (None her şeye dönebilir, int ile float karışabilir). Tam sayı taşarsa da program durur, sessizce yanlış sayı vermez.

Çevirme: `int("42")`, `float(x)`, `string(5)`, `bool(x)`. Tip öğrenme: `typeof(x)`.

## 4. Koşullar ve döngüler

```zl
if (yas >= 18) {
    log("reşit")
} elif (yas >= 13) {
    log("genç")
} else {
    log("çocuk")
}
```

Operatörler: `+ - * / %`, `== != < > <= >=`, `&& || !`, `+= -= *= /=`, `++ --`.

```zl
while (sayac < 10) {
    sayac += 1
}

for (int i = 0; i < 5; i++) {
    log(i)
}

for (x in [3, 5, 7]) { log(x) }
for (harf in "merhaba") { log(harf) }
for (i in range(1, 10)) { log(i) }
for x in [1, 2] { log(x) }              // parantezsiz de olur
for (satir in f.open("a.txt")) { log(satir) }
for (yol in f.files("klasor")) { log(f.read(yol)) }
```

`break` ve `continue` her döngüde çalışıyor.

## 5. Fonksiyonlar

```zl
int topla(int a, int b) {
    return a + b
}

void selamla(isim, selam = "Merhaba") {
    log(selam, " ", isim)
}

selamla("Mehmet")
selamla("Mehmet", "Selam")
log(topla(2, 3))
```

Fonksiyonlar ana programdaki değişkenleri okuyabiliyor (Python'daki global gibi):

```zl
ayar = "karanlık"
void yaz() { log(ayar) }
yaz()
```

Fonksiyonu değişkene koyup başka yere verebilirsin. Arayüzde buton bağlarken lazım oluyor:

```zl
void tikla() { log("tıklandı") }
f2 = tikla
f2()
```

## 6. Modüller (sınıflar) ve struct

```zl
module Sayac {
    __construct__(self, baslangic) {
        self.n = baslangic
    }

    void art(self) {
        self.n = self.n + 1
    }

    int deger(self) {
        return self.n
    }
}

s = Sayac(5)
s.art()
log(s.deger())     // 6
```

Metotların başına dönüş tipini yazmak gerekiyor (`void`, `int`, `string`, `bool`, `any`...).

Parametresiz `__construct__(self)` olan bir modül tek kopya gibi davranır. Adıyla direkt kullanılır: `zmath.sin(1.0)`. Gömülü kütüphanelerin çoğu böyle.

Struct:

```zl
_struct nokta {
    int x = 0
    int y = 0
}

p = nokta()
p.x = 5
```

## 7. Hazır fonksiyonlar

Import gerekmeyenler:

| Fonksiyon | Ne yapar |
|---|---|
| `log(...)` | ekrana yazar |
| `input("soru")` | kullanıcıdan satır okur |
| `len(x)` | uzunluk (yazı, liste, dizi) |
| `typeof(x)` | tipi |
| `append(liste, x)` | listeye ekler (`liste.add(x)` da olur) |
| `substr(yazi, bas, son)` | yazının bir parçası |
| `replace(yazi, eski, yeni)` | değiştir |
| `range(a, b)` | a'dan b'ye sayılar |
| `int() float() string() bool()` | çevirme |
| `abs sqrt exp ln tanh floor` | matematik |
| `rand() randn() seed(n)` | rastgele |
| `chr(65)`, `ord("A")` | karakter / kod |
| `bytes("yazı")`, `text_of(ints)` | yazı ↔ bayt |
| `isanum(x)`, `isaletter(x)` | rakam mı / harf mi |
| `wait(1)`, `sleep(1)` | bekle |
| `key()`, `waitkey()`, `lastkey()` | klavye |

## 8. Yazı metotları

Python'dakilerin hepsi var. Türkçe i/İ kuralı varsayılan:

```zl
log("İSMAİL".lower())              // ismail
log("ismail".upper())              // İSMAİL
log("istanbul".upper("en"))        // ISTANBUL (İngilizce kural)
log("merhaba dünya".capitalize())  // Merhaba dünya
log("merhaba dünya".title())       // Merhaba Dünya
log("AbÇ".swapcase())              // aBç
log("Straße".casefold())           // strasse
```

Bölme, birleştirme:

```zl
"a b  c".split()             // ["a", "b", "c"]
"a,b,c".split(",")           // ["a", "b", "c"]
"a,b,c".rsplit(",", 1)       // ["a,b", "c"]
"x\ny".splitlines()          // ["x", "y"]
"-".join(["a", "b"])         // a-b
"ad=değer".partition("=")    // ["ad", "=", "değer"]
"a=b=c".rpartition("=")      // ["a=b", "=", "c"]
```

Arama, sayma, değiştirme:

```zl
"elma".replace("e", "a")     // alma
"şeker".find("k")            // 2 (yoksa -1)
"abcabc".rfind("b")          // 4
"abc".index("z")             // bulamazsa hata verir
"abcabc".count("bc")         // 2
```

Temizleme: `strip()`, `lstrip()`, `rstrip()`, `strip("x")`, `removeprefix("pre_")`, `removesuffix(".zl")`.

Kontrol (true/false): `startswith`, `endswith`, `isalpha`, `isdigit`, `isalnum`, `isnumeric`, `isdecimal`, `isspace`, `islower`, `isupper`, `istitle`, `isidentifier`, `isprintable`, `isascii`.

Biçim:

```zl
"{} + {} = {}".format(1, 2, 3)
"{ad} {yas}".format(ad="Ayşe", yas=7)
"{:.2f}".format(3.14159)        // 3.14
"{:05d}".format(42)             // 00042
"{:,}".format(1234567)          // 1,234,567
"{:^9}".format("orta")          // ortalar
"hi".center(8, "*")             // ***hi***
"hi".ljust(5)  "hi".rjust(5, ".")
"42".zfill(5)                   // 00042
"a\tb".expandtabs(4)
```

`format_map(nesne)` değerleri bir nesneden alır.

Kodlama: `"ğ".encode()` → `[196, 159]` (utf-8, utf-16, ascii, latin-1). `t = "".maketrans("abc", "xyz", "d")` sonra `"abcd".translate(t)` → `xyz`.

## 9. Listeler ve diziler

```zl
liste = [1, "iki", 3.0]
liste.add(4)
log(liste[0], " ", len(liste))
```

Liste işlevleri Python'daki gibi: `add`, `insert(i, x)`, `pop()`, `pop(i)`, `remove(x)`, `index(x)`, `find(x)` (yoksa -1), `count(x)`, `contains(x)`, `extend(liste2)`, `reverse()`, `sort()`, `sort(true)` (büyükten küçüğe), `copy()`, `clear()`.

Hızlı sayı dizileri (sınır kontrollü, C hızında):

```zl
a = floats(1000)
b = ints(10)
a[0] = 1.5
c = copy(a)
f.savearray("a.bin", a)
d = f.loadarray("a.bin")
```

Bir fonksiyonun içinde yapılan ve sadece orada kullanılan dizi, fonksiyon bitince kendiliğinden silinir. Parametre olarak gelen dizi ödünç sayılır. Sadece fonksiyonun içinde yapılan dizi `return` edilebilir. Bir nevi Rust'ın sahiplik kuralı.

## 10. Dosyalar: f

`f` dilin içinde, import gerekmez.

```zl
f.write("notlar/a.txt", "elma\n")      // klasör yoksa açar
f.append("notlar/a.txt", "armut\n")
log(f.read("notlar/a.txt"))

d = f.open("a.txt", "w")               // r, w, a, rb, wb, ab
d.write("merhaba\n")
d.close()

d = f.open("a.txt", "r", "UTF-8")       // ISO-8859-9 eski Türkçe Windows dosyaları için
log(d.readline())
satirlar = d.lines()
d.close()
```

Diğerleri: `f.create`, `f.mkdir`, `f.exists`, `f.isdir`, `f.size`, `f.copy`, `f.move`, `f.delete(yol)` (klasörü içiyle silmek için `f.delete(klasor, true)`), `f.list`, `f.files`, `f.folders`, `f.zip`, `f.unzip`.

## 11. Klavye ve bekleme

```zl
wait(1)            // 1 saniye
wait(200, "ms")
wait(1, "dk")

k = waitkey()      // tuşa basılana kadar bekler
k = key()          // beklemez, basılmadıysa ""
```

Oyun gibi şeyler için:

```zl
x = 0
listen {                              // Esc'e basınca biter
    keypressed("d") { x += 1 }
    keypressed("a") { x -= 1 }
    keypressed("space") { log("zıpla") }
    keypressed("q") { break }
    keypressed() { log(lastkey()) }   // herhangi bir tuş
}
```

`keypressed` tuşu beklemiyor, o an bakıyor. O yüzden döngü içinde olmalı. Tek seferlik soru için `if (waitkey() == "e") { ... }` daha mantıklı.

Tuş adları: harfler, rakamlar, Türkçe harfler, `space enter esc tab backspace up down left right`.

## 12. Güvenlik: const, unsafe, güven listesi

```zl
const MAX = 10
MAX = 5          // derlerken hata
```

`asm(...)` ve `native.*(...)` sadece `unsafe { }` içinde yazılabiliyor:

```zl
unsafe {
    native.puts("C'den merhaba")
}
```

**Güven listesi:** `zl install` ile kurduğun kütüphaneler ve `py:`, `c:`, `cpp:` kütüphaneleri listede değilse sadece `unsafe { }` içinde kullanılabiliyor. Çalışırken de bir kere soruyor:

```
the hesap library is untrusted do you still want to run it [y/n/t]
y = yes n = no t = trust(adds the library to the trust list)
used blocks from the library :
1.kare()
2.Sayac()
```

`t` dersen listeye ekleniyor, bir daha sormuyor. Liste `~/.zl/trust.txt` dosyasında. Gömülü kütüphaneler (media, url, zgraphics...) ve programının yanındaki kendi dosyaların zaten güvenilir sayılıyor.

## 13. Hız: compute, parallel, gpu, native

Tipi belli olan değişkenler (`int n = 0` ya da hep sayı verilenler) direkt makine koduna çevriliyor. Parametreleri ve dönüşü sayı olan fonksiyonlar tamamen native oluyor. Bende 2 milyon adımlık bir döngü 2,2 saniyeden 0,02 saniyeye indi. Taşma ve sıfıra bölme kontrolü yine yapılıyor.

```zl
float mesafe(float x, float y) {
    return sqrt(x * x + y * y)
}
```

Hesabı belirli bir cihazda yapmak için:

```zl
compute (metal) {          // cpu, cuda, metal, rocm, auto
    sonuc = a * b + c
}
log(gpu.available())
```

GPU'da paralel döngü:

```zl
parallel (int i = 0; i < n; i++) {
    a[i] = a[i] * 2.0
}
```

### Bellek

ZL'de çöp toplayıcı yok, bellek C++'taki gibi yönetiliyor. Her değer kendisini kaç değişkenin, listenin ve alanın tuttuğunu sayıyor (`shared_ptr` gibi). Kimsenin tutmadığı değerler o satır biter bitmez siliniyor, tıpkı C++'ta geçici değerlerin ifade sonunda yok edilmesi gibi. Arka planda tarama ya da duraklama olmuyor.

`s = s + "a"` gibi eklemeler, yazıyı başka kimse tutmuyorsa yerinde uzatılıyor (`std::string +=` gibi), kopyalanmıyor.

## 14. Sistem: system, sandbox, asm, zasm

```zl
cikti = system.exec("ls -la")           // komut çalıştırır, çıktıyı verir
startsandbox()                           // Linux'ta bubblewrap gerekiyor
sandbox.exec("sh", "echo selam")

unsafe {
    asm("nop")
}

log(zasm("x = 1 + 2"))      // bu kodun assembly'si
log(zasm_file("prog.zl"))
```

## 15. scenario / scene

switch-case gibi bir şey:

```zl
scenario (secim) {
    scene 1 { log("bir") }
    scene 2 { log("iki") }
    scene default { log("başka") }
}
```

## 16. Kütüphaneler: import

```zl
#import { media }
#import { url, yt }
#import {
    re
    zargv
}
```

Sıra şöyle: önce programın yanındaki `isim.zl` dosyasına bakıyor, sonra gömülü kütüphanelere, en son `~/.zl/libs` klasörüne. Orada da yoksa `zl install` ile indirmeye çalışıyor.

Gömülü olanlar: `re`, `zargv`, `zai`, `media`, `url`, `yt`, `zgraphics`. Bunlar dışında `f` ve diğer hazır fonksiyonlar import gerektirmiyor.

## 17. re (regex)

```zl
#import { re }

re.test("abc123", "\d+")                 // true
re.match("abc123", "\d+")                // 3 (konum, yoksa -1)
re.match_all("a1b22", "\d+")
re.find("abc123", "\d+")                 // "123"
re.find_all("a1b22", "\d+")              // ["1", "22"]
re.groups("ad=Mehmet", "(\w+)=(\w+)")
re.replace("a1b2", "\d", "#")            // a#b#  ($1 ile grup kullanılır)
re.split("a,b;c", "[,;]")

tokenler = re.tokenize("x = 42", [["NAME", "[a-z]+"], ["NUMBER", "\d+"], ["EQ", "="], ["SKIP", "\s+"]])
for (t in tokenler) { log(t.type, " ", t.value) }
```

En uzun eşleşme kazanıyor. `SKIP` kuralları atılıyor, tanınmayan karakter `ERROR` oluyor.

## 18. zargv (argümanlar)

`argv` ve `argc` her programda hazır. `argv[0]` programın kendisi, `argv[1]` ilk argüman.

```zl
#import { zargv }

dosya = zargv.get(1, "varsayilan.txt")   // yoksa varsayılan
zargv.has("hizli")                        // --hizli var mı
zargv.option("isim", "misafir")           // --isim=Ahmet veya --isim Ahmet
zargv.count()  zargv.args()  zargv.command()  zargv.program()
zargv.env("HOME", "")
zargv.read_terminal(1)                    // girişin 1. satırı
zargv.lines()  zargv.piped()
zargv.error("bir şey ters gitti")
zargv.exit(1)
```

## 19. zai (yapay zeka)

Tamamen ZL ile yazıldı, hızlı yoldan makine koduna çevriliyor.

```zl
#import { zai }

// basit: sayılar / etiketler
zai.train([[0,0],[0,1],[1,0],[1,1]], [0,1,1,0])
log(zai.predict([1, 0]))

m = zai.createmodel("xor", "nn")          // auto, linear, nn
zai.train(m, x, y, 2000)
zai.predict(m, [1, 0])

// küçük GPT
m = zai.createmodel("model1", "llm")
m.config(128, 128, 4, 4, 16)              // context, dim, layers, heads, batch
zai.trainllm(m, "cumleler.txt", 3000)
log(zai.generate(m, "Merhaba", 100, 0.8))
zai.chat(m, "nasılsın", "sen yardımcı bir botsun")
zai.save(m, "m.zai")
m2 = zai.load("m.zai")
```

Eğitimde her adım karışık bir parti alıyor. Her tur bitince veri yeniden karıştırılıyor.

Tokenizer: `tok = zai.tokenizer()`, `tok.train(yazi, boyut)`, `tok.trainfile(yol, boyut)`, `tok.encode`, `tok.decode`, `tok.tokens`, `tok.add_special`, `tok.save`, `zai.loadtokenizer`.

Hugging Face: `zai.hf.search("turkish")`, `zai.hf.files(repo)`, `zai.hf.download(repo, dosya)`, `zai.hf.text(repo, satir, sutun)` (veri setini txt yapar, direkt trainllm'e verilir). Özel repolar için `HF_TOKEN` ortam değişkeni.

Ollama: `m = zai.createmodel("llama3.2", "ollama")`, `zai.ask(m, "soru")`.

## 20. media (oynatıcı, çevirici, kayıt)

ffmpeg lazım (`brew install ffmpeg`), mpv önerilir (`brew install mpv`).

```zl
#import { media }

m = media.open("film.mp4")
m.info()                         // tür, süre, çözünürlük, fps

media.play("film.mp4")
media.play("film.mp4", "", false)   // arka planda
media.playlist(["a.mp4", "b.mp3"])
media.formats()

media.player_app("mpv")          // window, mpv, ffplay, auto
media.pause()  media.resume()  media.toggle()  media.seek(90)  media.skip(-10)
media.volume(50)  media.next()  media.prev()  media.stop()
log(media.position())
```

Görüntü ve donanım:

```zl
media.graphics("1080p")              // 4k, 8k, 1440p, auto ya da (w, h, tamekran, fps)
media.scaling("lanczos")
media.component("metal")             // metal, cuda, cpu, auto
media.window(1280, 720)
```

Çevirme ve kayıt:

```zl
media.convert("film.mkv", "mp4")
media.convert("film.mp4", "zp4", "videolar/film.zp4")
media.convert("sarki.mp3", "zp3")

media.create("bos.zp4", "zp4")
media.create("ekran.mp4", "mp4", "screen", 10)
media.create("bolge.mp4", "mp4", "region", 10, [0, 0, 800, 600])
media.create("kamera.mp4", "mp4", "camera", 10)
media.create("ses.zp3", "zp3", "mic", 0)        // 0 = q'ya basana kadar
```

**zp3 / zp4:** kendi formatlarımız. zp3 kayıpsız ses, FLAC'a benziyor. zp4'ün iki modu var:

- `small` (varsayılan): videonun kendi görüntüsü yeniden sıkıştırılmadan saklanıyor. Boyut kaynakla aynı, kalite kaybı yok.
- `lossless`: her pikseli saklıyor. Kayıpsız ama çok büyük (2 dakika 1080p ≈ 15 GB).

```zl
media.zp4_mode("lossless")
```

Kodlayıcı C++ ile yazıldı, bütün çekirdekleri kullanıyor. Çevirme sırasında tek satırlık ilerleme çubuğu ve kalan süre (`EST:`) çıkıyor.

**AI:** `media.ai(true)` açınca oynatırken görüntü keskinleşiyor. `convert` ve `create` sırasında da video yerel bir AI modeliyle büyütülüp netleştiriliyor (Upscayl / Real-ESRGAN, API gerekmiyor). İlk seferde modeli kendisi kuruyor.

```zl
media.ai(true)
media.ai("realesrgan-x4plus")    // başka model
media.graphics(1920, 1080, false, 30)
yeni = media.convert("video.mp4", "mp4")
```

Ses yardımcıları: `media.play_audio`, `media.to_wav`, `media.read_pcm`, `media.write_pcm`.

## 21. url (internet, repository)

```zl
#import { url }

rep = repo("https://github.com/kisi/proje")   // klonlar; yerel klasör de olur
rep.add("notlar.txt")
rep.write("a.txt", "içerik")
rep.remove("eski.txt")
rep.save("güncelleme")       // commit + push
rep.list()  rep.read("a.txt")  rep.pull()  rep.history(5)  rep.info()
rep.branch("yeni")  rep.switch("main")  rep.status()

request("https://site.com/veri.csv", "indir/")
request("youtube.com", "muzik/sarki.mp3", "lofi")     // sitede ara, ilk sonucu indir
request("yt:lofi", "videolar/")
request("tr.wikipedia:Ankara", "metin/")
request("https://huggingface.co/gpt2", "modeller/")

s = url.search("huggingface", "turkish bert", 5)      // youtube, soundcloud, huggingface,
url.show(s)                                            // hf-datasets, github, wikipedia
s[0].download("modeller/")
url.only = "\\.json$"

url.get(link)  url.json(link)  url.post(link, veri)  url.put  url.patch  url.delete
url.upload(link, "dosya.png")  url.status(link)  url.exists(link)  url.open(link)
url.header("Authorization: Bearer TOKEN")
url.encode("çay & şeker")  url.to_json(x)  url.from_json(yazi)  url.online()
```

## 22. yt (YouTube)

```zl
#import { yt }

yt.quality = 720              // best, 2160, 1080, 720, 480
yt.subtitles = "tr"
vid = yt.download("https://www.youtube.com/watch?v=...", "videolar/")
yt.download("lofi hip hop", "videolar/")      // arar, ilk sonucu indirir
yt.audio("lofi", "muzik/")                    // sadece ses
yt.playlist(link, "liste/")
yt.show(yt.search("zig", 5))
bilgi = yt.info(link)
yt.update()                                   // indirme bozulursa
```

yt-dlp ilk kullanımda kendisi kuruluyor. Sadece izin verilen videoları indir.

## 23. zgraphics (pencere ve arayüz)

CustomTkinter tarzı arayüz:

```zl
#import { zgraphics }

void gonder() {
    log("merhaba ", isim.get())
    bar.set(ses.get() / 100)
}

app = zgraphics.App(480, 380, "Uygulama")
app.theme("dark", "blue")          // dark / light / system ; blue, green, dark-blue, "#hex"

baslik = app.label("Kayıt formu", 20, 16)
baslik.font(20, true)
isim  = app.entry(20, 60, 220, "adını yaz")
sifre = app.password(20, 100, 220, "şifre")
app.button("Gönder", 20, 145, gonder)
hatirla = app.checkbox("Beni hatırla", 20, 190)
mod = app.switch("Karanlık mod", 20, 228)
ses = app.slider(20, 270, 220, 0, 100)
bar = app.progressbar(20, 305, 220)
sehir = app.optionmenu(["İstanbul", "Ankara"], 270, 60, 180)
r1 = app.radio("Öğrenci", 270, 110)
r2 = app.radio("Öğretmen", 270, 145)
notlar = app.textbox(270, 185, 190, 140)
app.frame(10, 10, 200, 100)

app.run()
```

Her öğede: `get()`, `set(x)`, `text()`, `set_text()`, `clicked()`, `changed()`, `command(fonksiyon)`, `hide()`, `show()`, `enable()`, `disable()`, `focus()`, `move(x, y)`, `size(w, h)`, `color()`, `hover_color()`, `text_color()`, `border_color()`, `bg_color()`, `radius()`, `font(boyut, kalın)`, `options(liste)`, `configure(ad, değer)`, `cget(ad)`, `destroy()`.

Kendi çizimin için tuval (canvas) var. Çizimler değişmedikçe tekrar hesaplanmaz, Retina'da da keskin görünür:

```zl
t = app.canvas(20, 20, 300, 300)
t.clear()
t.rect(0, 0, 300, 300, "#779556")
t.rect(10, 10, 80, 40, "#ffffff", 8)          // son sayı köşe yuvarlaklığı
t.circle(150, 150, 30, "#e5484d")
t.ring(150, 150, 50, 6, "#00000040")           // halka: yarıçap, kalınlık
t.polygon([10, 290, 60, 200, 110, 290], "#f9f9f9")
t.lines([10, 290, 60, 200, 110, 290], "#333333", 3, true)
t.line(0, 0, 300, 300, "#000000", 2)
t.write("Merhaba", 150, 20, "#ffffff", 18, true, "center")

if (t.clicked()) {
    k = t.click_pos()      // [x, y], tuvale göre
}
```

Renkler `#rrggbb` ya da saydamlık için `#rrggbbaa`. Tam örnek: `examples/satranc.zl`.

Kendi döngünü yazmak istersen:

```zl
while (app.update()) {
    if (buton.clicked()) { log("bastı") }
}
```

Eski piksel API'si de duruyor:

```zl
g = Zgraphics(320, 240)
g.clear(0, 0, 0)
g.rect(10, 10, 50, 50, 255, 0, 0)
g.pixel(100, 100, 0, 255, 0)
while (g.running()) { g.present() }
```

## 24. qml { }

Qt ile arayüz. Bir kere `brew install qt` gerekiyor.

```zl
isim = "Ahmet"
qml {
    ApplicationWindow {
        visible: true
        width: 400; height: 200
        Button {
            text: "Merhaba {{isim}}"
            onClicked: console.log("tıklandı")
        }
    }
}
log("pencere kapandı")
```

`{{ifade}}` ZL'deki değeri QML'in içine koyuyor (`{{sayac * 2}}` gibi hesap da olur). `import` yazmazsan QtQuick, Controls, Layouts kendiliğinden ekleniyor. `zgraphics.qml { }` de aynı şeyi yapıyor.

## 25. Python, C ve C++

```zl
#import { py:numpy=np }
#import { py:os.path }

unsafe {                                  // güven listesinde değilse
    a = np.array([1, 2, 3])
    log(a.sum())
}
```

Eksik Python modülü kendiliğinden kuruluyor. Python fonksiyonlarına isimli parametre verilebiliyor: `ursina.Entity(model="cube", scale=2)`. Diğerleri: `py.eval("1+1")`, `py.exec("kod")`, `py.set("ad", x)`, `py.get("ad")`, `py.install("paket")`.

C / C++:

```zl
#import { c:sqlite3 }
#import { cpp:yardimci.cpp }

unsafe {
    sonuc = native.topla(2, 3)     // extern "C" fonksiyon, en fazla 6 argüman
}
```

## 26. zmath ve zray3d

Bunlar gömülü değil, ayrı kütüphaneler. `~/.zl/libs` klasörüne konunca kullanılabiliyor.

```zl
#import { zmath }
zmath.component(cpu)
log(zmath.sin(1.0), " ", zmath.cos(1.0), " ", zmath.sqrt(2.0), " ", zmath.rad(180.0))
```

```zl
#import { zray3d }
sahne = Zray3D(640, 480)
sahne.component(metal)
sahne.entity(...)          // küp, küre vb. sahneye ekle
sahne.run()
```

Vektör yardımcıları: `vadd`, `vsub`, `vmul`, `dot`, `cross`, `length`, `normalize`.

## 27. Kernel modu

İşletim sistemi olmadan çalışan küçük 32-bit x86 çekirdeği:

```
zl kernel examples/kernel/kernel.zl kernel.elf
zl kernel -r examples/kernel/kernel.zl kernel.elf     # qemu ile açar
```

Burada şimdilik sadece VGA'ya yazı, `while (true)`, basit `asm` ve argümansız yardımcı fonksiyonlar var. Normal ZL'nin hepsini çıplak donanıma taşımak üzerinde hâlâ çalışıyorum.

---

Bir şey eksik ya da yanlışsa söyleyin, düzeltirim.
