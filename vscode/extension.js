const vscode = require("vscode");
const os = require("os");
const fs = require("fs");
const path = require("path");
const K = vscode.CompletionItemKind;

const builtins = {
 log: "log(...) — yazdırır, sonunda satır atlar",
 input: "input(soru) — kullanıcıdan bir satır okur",
 len: "len(x) — uzunluk", typeof: "typeof(x) — tipi", append: "append(liste, x)",
 substr: "substr(yazi, bas, son)", replace: "replace(yazi, eski, yeni)", range: "range(a, b)",
 int: "int(x)", float: "float(x)", string: "string(x)", bool: "bool(x)",
 abs: "abs(x)", sqrt: "sqrt(x)", exp: "exp(x)", ln: "ln(x)", tanh: "tanh(x)", floor: "floor(x)",
 rand: "rand() — 0..1", randn: "randn() — normal dağılım", seed: "seed(n)",
 chr: "chr(65) → \"A\"", ord: "ord(\"A\") → 65", bytes: "bytes(yazi) → bayt listesi", text_of: "text_of(ints) → yazı",
 copy: "copy(dizi)", floats: "floats(n) — hızlı ondalık dizi", ints: "ints(n) — hızlı tam sayı dizisi",
 wait: "wait(saniye) / wait(200, \"ms\")", sleep: "sleep(saniye)",
 key: "key() — basılan tuş, beklemez", waitkey: "waitkey() — tuşa basılana kadar bekler", lastkey: "lastkey()",
 zasm: "zasm(kod) — assembly karşılığı", zasm_file: "zasm_file(yol)",
 repo: "repo(adres) — git repository (url)", request: "request(link, hedef, arama) — indir (url)",
 isanum: "isanum(x)", isaletter: "isaletter(x)", startsandbox: "startsandbox()"
};

const members = {
 f: ["open","read","write","append","create","delete","exists","isdir","size","mkdir","copy","move","list","files","folders","zip","unzip","savearray","loadarray"],
 media: ["open","play","playlist","formats","convert","create","graphics","scaling","component","window","ai","zp4_mode","player_app","pause","resume","toggle","seek","skip","volume","next","prev","stop","position","playing","play_audio","to_wav","read_pcm","write_pcm","fullscreen_toggle"],
 url: ["repo","request","search","show","download","grab","get","json","post","put","patch","delete","upload","status","exists","open","header","encode","to_json","from_json","online","site","only","lang","timeout"],
 yt: ["download","audio","playlist","search","show","info","update","quality","subtitles","folder"],
 zai: ["createmodel","train","predict","trainllm","generate","chat","ask","save","load","tokenizer","loadtokenizer","hf"],
 re: ["test","match","match_all","find","find_all","groups","replace","split","tokenize"],
 zargv: ["read_terminal","lines","args","count","get","has","option","command","program","env","piped","error","exit"],
 zgraphics: ["App","window","qml"],
 system: ["exec"], sandbox: ["exec"], gpu: ["available"],
 py: ["eval","exec","set","get","install","import"]
};
const appMethods = ["label","button","entry","password","textbox","checkbox","switch","radio","slider","progressbar","optionmenu","frame","theme","bg","update","run","mouse","close"];
const widgetMethods = ["get","set","text","set_text","clicked","changed","command","hide","show","enable","disable","focus","move","size","color","hover_color","text_color","border_color","bg_color","radius","font","options","configure","cget","destroy"];
const repoMethods = ["add","remove","write","read","list","has","status","commit","push","pull","save","history","branch","switch","info","git","path"];
const stringMethods = ["lower","upper","capitalize","title","swapcase","casefold","split","rsplit","splitlines","join","partition","rpartition","replace","find","rfind","index","rindex","count","strip","lstrip","rstrip","removeprefix","removesuffix","startswith","endswith","isalpha","isdigit","isalnum","isnumeric","isdecimal","isspace","islower","isupper","istitle","isidentifier","isprintable","isascii","format","format_map","center","ljust","rjust","zfill","expandtabs","encode","maketrans","translate"];
const keywords = ["if","elif","else","while","for","in","parallel","return","break","continue","compute","scenario","scene","default","listen","keypressed","module","const","unsafe","asm","qml","self","true","false","None","void","int","int64","uint8","uint16","uint32","uint64","float","double","bool","string","char","any","ints","floats","_struct","__construct__","cpu","cuda","metal","auto"];
const libraries = ["media","url","yt","zai","re","zargv","zgraphics","zmath","py:","c:","cpp:"];

function clean(text) {
 return text.replace(/"(?:\\.|[^"\\])*"|\/\/[^\n]*|\/\*[\s\S]*?\*\//g, s => s.replace(/[^\n]/g, " "));
}

function symbols(doc) {
 const src = clean(doc.getText());
 const out = [];
 const re = /\b(?:module|_struct|void|int|int64|float|double|string|bool|any|ints|floats|uint8|uint16|uint32|uint64)\s+([A-Za-z_]\w*)|\b([A-Za-z_]\w*)\s*=(?!=)/g;
 let m;
 while ((m = re.exec(src))) {
  const name = m[1] || m[2];
  out.push({ name, index: m.index + m[0].indexOf(name), kind: m[1] ? K.Function : K.Variable });
 }
 return out;
}

// what an object is: a library, a zgraphics app / widget, a repo, a module made in this file, or text
function membersOf(doc, object, offset) {
 if (members[object]) return members[object].map(n => [n, K.Method]);
 const src = clean(doc.getText()).slice(0, offset);
 const full = clean(doc.getText());
 let made = null;
 for (const m of src.matchAll(new RegExp("\\b" + object + "\\s*=\\s*([\\w.]+)\\s*\\(", "g"))) made = m[1];
 if (made) {
  if (/zgraphics\.(App|window)$/.test(made)) return appMethods.map(n => [n, K.Method]);
  if (/^\w+\.(label|button|entry|password|textbox|checkbox|switch|radio|slider|progressbar|optionmenu|frame)$/.test(made)) return widgetMethods.map(n => [n, K.Method]);
  if (made === "repo" || made === "url.repo") return repoMethods.map(n => [n, K.Method]);
  const type = made.split(".").pop();
  const block = new RegExp("\\b(?:module|_struct)\\s+" + type + "\\s*\\{").exec(full);
  if (block) {
   let i = block.index + block[0].length, d = 1, start = i;
   while (i < full.length && d) { if (full[i] === "{") d++; if (full[i] === "}") d--; i++; }
   const body = full.slice(start, i - 1);
   const set = new Set();
   for (const m of body.matchAll(/^\s*(?:void|int|float|double|string|bool|any|[A-Z]\w*)\s+(\w+)\s*\(|\bself\.(\w+)\s*=(?!=)/gm)) set.add(m[1] || m[2]);
   set.delete("__construct__");
   return [...set].map(n => [n, K.Method]);
  }
 }
 if (new RegExp("\\b" + object + "\\s*=\\s*[\"']").test(src)) return stringMethods.map(n => [n, K.Method]);
 return [];
}

function compiler() {
 const set = vscode.workspace.getConfiguration("zl").get("compilerPath");
 if (set) return set;
 const home = path.join(os.homedir(), "bin", process.platform === "win32" ? "zl.exe" : "zl");
 return fs.existsSync(home) ? home : "zl";
}

function activate(context) {
 const selector = { language: "zl" };

 // Copilot stays off in .zl files (it does not know ZL and suggests wrong code)
 const copilot = vscode.workspace.getConfiguration("github.copilot");
 const enabled = copilot.get("enable") || {};
 if (enabled.zl !== false) copilot.update("enable", { ...enabled, zl: false }, vscode.ConfigurationTarget.Global).then(undefined, () => {});

 context.subscriptions.push(
  vscode.languages.registerCompletionItemProvider(selector, {
   provideCompletionItems(doc, pos) {
    const line = doc.lineAt(pos.line).text.slice(0, pos.character);
    const dot = line.match(/(\w+|"[^"]*"|'[^']*')\.(\w*)$/);
    if (dot) {
     const obj = dot[1];
     const list = /^["']/.test(obj) ? stringMethods.map(n => [n, K.Method]) : membersOf(doc, obj, doc.offsetAt(pos));
     return list.map(([n, k]) => new vscode.CompletionItem(n, k));
    }
    if (/#import\s*\{[^}]*$/.test(line)) return libraries.map(n => new vscode.CompletionItem(n, K.Module));
    const items = [];
    for (const k of keywords) items.push(new vscode.CompletionItem(k, K.Keyword));
    for (const [n, doc_] of Object.entries(builtins)) { const it = new vscode.CompletionItem(n, K.Function); it.documentation = doc_; items.push(it); }
    for (const lib of Object.keys(members)) items.push(new vscode.CompletionItem(lib, K.Module));
    const seen = new Set();
    for (const s of symbols(doc)) if (!seen.has(s.name)) { seen.add(s.name); items.push(new vscode.CompletionItem(s.name, s.kind)); }
    return items;
   }
  }, ".", "#", "{"),

  vscode.languages.registerHoverProvider(selector, {
   provideHover(doc, pos) {
    const r = doc.getWordRangeAtPosition(pos);
    if (!r) return;
    const w = doc.getText(r);
    if (builtins[w]) return new vscode.Hover(new vscode.MarkdownString("`" + builtins[w] + "`"));
    if (members[w]) return new vscode.Hover(new vscode.MarkdownString("**" + w + "**: " + members[w].join(", ")));
   }
  }),

  vscode.languages.registerDefinitionProvider(selector, {
   provideDefinition(doc, pos) {
    const r = doc.getWordRangeAtPosition(pos);
    if (!r) return;
    const name = doc.getText(r);
    const hit = symbols(doc).find(s => s.name === name);
    if (hit) return new vscode.Location(doc.uri, doc.positionAt(hit.index));
   }
  }),

  vscode.languages.registerDocumentSymbolProvider(selector, {
   provideDocumentSymbols(doc) {
    return symbols(doc).filter(s => s.kind === K.Function).map(s => {
     const p = doc.positionAt(s.index);
     return new vscode.SymbolInformation(s.name, vscode.SymbolKind.Function, "", new vscode.Location(doc.uri, p));
    });
   }
  })
 );

 const quote = s => process.platform === "win32" ? "\"" + s + "\"" : "'" + s.replace(/'/g, "'\\''") + "'";
 let terminal;
 for (const [id, mode] of [["zl.run", "run"], ["zl.compile", "compile"], ["zl.kernel", "kernel"], ["zl.asm", "asm"]]) {
  context.subscriptions.push(vscode.commands.registerCommand(id, async () => {
   const ed = vscode.window.activeTextEditor;
   if (!ed || ed.document.languageId !== "zl") return;
   if (ed.document.isUntitled) { vscode.window.showWarningMessage("Önce ZL dosyasını kaydet."); return; }
   if (!await ed.document.save()) return;
   const file = ed.document.uri.fsPath, out = file.replace(/\.zl$/, ""), zl = quote(compiler());
   if (!terminal || terminal.exitStatus) terminal = vscode.window.createTerminal("ZL");
   const cmd = mode === "kernel" ? zl + " kernel -r " + quote(file) + " " + quote(out + ".elf")
    : mode === "compile" ? zl + " compile " + quote(file) + " " + quote(out)
    : mode === "asm" ? zl + " emit-asm " + quote(file) + " " + quote(out + ".s")
    : zl + " run " + quote(file);
   terminal.show();
   terminal.sendText("cd " + quote(path.dirname(file)) + " && " + cmd);
   if (mode === "asm") setTimeout(() => vscode.workspace.openTextDocument(out + ".s").then(d => vscode.window.showTextDocument(d, { preview: true }), () => {}), 1500);
  }));
 }
}

exports.activate = activate;
exports.deactivate = function () {};
