#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p "$HOME/bin" "$HOME/.zl/libs"
if ! c++ --version </dev/null >/dev/null 2>&1; then
  echo "ZL kurulamadi: C++ derleyicisi calismiyor."
  echo "Xcode lisansi kabul edilmemis olabilir. Bir kere sunu calistir:  sudo xcodebuild -license accept"
  echo "Xcode yoksa:  xcode-select --install"
  echo "Linux'ta:  sudo apt install g++   (Fedora: sudo dnf install gcc-c++)"
  exit 1
fi
c++ -std=c++17 -O2 zl.cpp -o "$HOME/bin/zl.new"
cp runtime.cpp "$HOME/.zl/runtime.cpp"
mv "$HOME/bin/zl.new" "$HOME/bin/zl"
# window / widget bridge for zgraphics (macOS); the old one stays if this one does not build
if [ "$(uname -s)" = Darwin ]; then
  mkdir -p "$HOME/.zl/graphics"
  if clang++ -std=c++17 -O2 -fobjc-arc -shared graphics/bridge.mm -o "$HOME/.zl/graphics/bridge.so.new" -framework Cocoa -framework Metal -framework CoreText; then
    mv "$HOME/.zl/graphics/bridge.so.new" "$HOME/.zl/graphics/bridge.so"
  else
    echo "zgraphics: the new window bridge did not build; the old one is kept"
  fi
fi
# Linux / WSL: X11 pencere köprüsü
if [ "$(uname -s)" = Linux ]; then
  mkdir -p "$HOME/.zl/graphics"
  if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists x11 freetype2 2>/dev/null; then
    if c++ -std=c++17 -O2 -shared -fPIC graphics/bridge_x11.cpp -o "$HOME/.zl/graphics/bridge.so.new" $(pkg-config --cflags --libs x11 freetype2); then
      mv "$HOME/.zl/graphics/bridge.so.new" "$HOME/.zl/graphics/bridge.so"
    fi
  else
    echo "zgraphics penceresi icin gerekli paketler eksik. Ubuntu/Debian: sudo apt install pkg-config libx11-dev libfreetype-dev fontconfig"
    echo "  Fedora: sudo dnf install pkgconf libX11-devel freetype-devel fontconfig   Arch: sudo pacman -S pkgconf libx11 freetype2 fontconfig"
  fi
fi
mkdir -p "$HOME/.zl/assets" && cp assets/zl_logo.png assets/zl_256.png assets/zl.icns assets/zl.ico "$HOME/.zl/assets/" 2>/dev/null || true

# ---- double-click .zl files ----
case "$(uname -s)" in
Darwin)
  APP="$HOME/Applications/ZL.app"
  mkdir -p "$HOME/Applications"
  rm -rf "$APP"
  sed "s|__ZL__|$HOME/bin/zl|g" assets/ZL.applescript > /tmp/zl-launcher.applescript
  osacompile -o "$APP" /tmp/zl-launcher.applescript
  rm -f /tmp/zl-launcher.applescript
  P="$APP/Contents/Info.plist"; B=/usr/libexec/PlistBuddy
  $B -c "Set :CFBundleIdentifier org.zl-lang.launcher" "$P" 2>/dev/null || $B -c "Add :CFBundleIdentifier string org.zl-lang.launcher" "$P"
  $B -c "Set :CFBundleName ZL" "$P" 2>/dev/null || true
  cp assets/zl.icns "$APP/Contents/Resources/applet.icns"
  cp assets/zl.icns "$APP/Contents/Resources/zldoc.icns"
  $B -c "Delete :CFBundleDocumentTypes" "$P" 2>/dev/null || true
  $B -c "Add :CFBundleDocumentTypes array" "$P"
  $B -c "Add :CFBundleDocumentTypes:0 dict" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:CFBundleTypeName string 'ZL source'" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:CFBundleTypeRole string Viewer" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:LSHandlerRank string Owner" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:CFBundleTypeIconFile string zldoc" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:LSItemContentTypes array" "$P"
  $B -c "Add :CFBundleDocumentTypes:0:LSItemContentTypes:0 string org.zl-lang.source" "$P"
  $B -c "Delete :UTExportedTypeDeclarations" "$P" 2>/dev/null || true
  $B -c "Add :UTExportedTypeDeclarations array" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0 dict" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeIdentifier string org.zl-lang.source" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeDescription string 'ZL source'" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeIconFile string zldoc" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeConformsTo array" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeConformsTo:0 string public.source-code" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeConformsTo:1 string public.plain-text" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeTagSpecification dict" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeTagSpecification:public.filename-extension array" "$P"
  $B -c "Add :UTExportedTypeDeclarations:0:UTTypeTagSpecification:public.filename-extension:0 string zl" "$P"
  codesign --force --deep -s - "$APP" >/dev/null 2>&1 || true
  touch "$APP"
  LSREG=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
  [ -x "$LSREG" ] && "$LSREG" -f "$APP" || true
  if clang -w -framework CoreServices -framework Foundation assets/zl_default.m -o /tmp/zl-default 2>/dev/null; then
    /tmp/zl-default && echo "ZL.app: .zl dosyalari artik cift tiklayinca calisir" || echo "ZL.app: Finder'da bir .zl dosyasina sag tik > Bilgi Al > Birlikte Ac: ZL > Tumunu Degistir"
    rm -f /tmp/zl-default
  fi
  ;;
Linux)
  D="$HOME/.local/share"
  mkdir -p "$D/applications" "$D/mime/packages" "$D/icons/hicolor/256x256/apps"
  cp assets/zl_256.png "$D/icons/hicolor/256x256/apps/zl.png"
  cat > "$D/mime/packages/zl.xml" <<XML
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="text/x-zl"><comment>ZL source</comment><icon name="zl"/><glob pattern="*.zl"/></mime-type>
</mime-info>
XML
  cat > "$D/applications/zl.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=ZL
Comment=Run ZL programs
Icon=zl
Terminal=true
Exec=sh -c 'cd "\$(dirname "%f")" && "$HOME/bin/zl" run "%f"; echo; printf "[ZL] Kapatmak icin Enter..."; read x'
MimeType=text/x-zl;
DESK
  update-mime-database "$D/mime" >/dev/null 2>&1 || true
  update-desktop-database "$D/applications" >/dev/null 2>&1 || true
  xdg-mime default zl.desktop text/x-zl 2>/dev/null || true
  ;;
esac

# ---- VS Code eklentisi (VS Code, Insiders, VSCodium, Cursor) ----
vsix_build() {
  T="$(mktemp -d)"; mkdir -p "$T/pkg/extension"
  cp -R vscode/package.json vscode/extension.js vscode/language-configuration.json vscode/README.md vscode/icons vscode/syntaxes vscode/snippets "$T/pkg/extension/"
  cp "vscode/packaging/[Content_Types].xml" vscode/packaging/extension.vsixmanifest "$T/pkg/"
  if command -v zip >/dev/null 2>&1; then (cd "$T/pkg" && zip -qr ../zl.vsix .) && echo "$T/zl.vsix" && return 0; fi
  if command -v python3 >/dev/null 2>&1; then python3 -c "import shutil,sys;shutil.make_archive(sys.argv[1],'zip',sys.argv[2])" "$T/zl" "$T/pkg" && mv "$T/zl.zip" "$T/zl.vsix" && echo "$T/zl.vsix" && return 0; fi
  return 1
}
if [ -d vscode ]; then
  VSIX="$(vsix_build || true)"
  OLD="toprakyagmur.zl-language zl-lang.intellisense zlang.zl-language"
  FOUND=0
  for CLI in code code-insiders codium cursor \
      "/Applications/Visual Studio Code.app/Contents/Resources/app/bin/code" \
      "/Applications/Visual Studio Code - Insiders.app/Contents/Resources/app/bin/code" \
      "/Applications/VSCodium.app/Contents/Resources/app/bin/codium" \
      "/Applications/Cursor.app/Contents/Resources/app/bin/cursor"; do
    if command -v "$CLI" >/dev/null 2>&1 || [ -x "$CLI" ]; then
      FOUND=1
      for o in $OLD; do "$CLI" --uninstall-extension "$o" >/dev/null 2>&1 || true; done
      if [ -n "$VSIX" ] && "$CLI" --install-extension "$VSIX" --force >/dev/null 2>&1; then echo "VS Code eklentisi kuruldu ($CLI)"; fi
    fi
  done
  # eski, elle kopyalanmış ZL eklenti klasörleri yenisiyle çakışmasın diye kenara alınır
  for EXT in "$HOME/.vscode/extensions" "$HOME/.vscode-insiders/extensions" "$HOME/.vscode-oss/extensions" "$HOME/.cursor/extensions"; do
    [ -d "$EXT" ] || continue
    for d in "$EXT"/zl-vscode "$EXT"/toprakyagmur.zl-language-* "$EXT"/zl-lang.intellisense-*; do
      [ -e "$d" ] || continue
      mkdir -p "$HOME/.zl/eski-eklentiler" && mv "$d" "$HOME/.zl/eski-eklentiler/" 2>/dev/null || true
    done
    if [ "$FOUND" = 0 ]; then rm -rf "$EXT/zl-lang.zl-2.0.0"; mkdir -p "$EXT/zl-lang.zl-2.0.0"; cp -R vscode/package.json vscode/extension.js vscode/language-configuration.json vscode/README.md vscode/icons vscode/syntaxes vscode/snippets "$EXT/zl-lang.zl-2.0.0/"; echo "VS Code eklentisi kopyalandı: $EXT"; fi
  done
  [ -n "$VSIX" ] && rm -rf "$(dirname "$VSIX")"
fi

# çalışma ortamını şimdi derle; ilk programda beklenmesin
T="$(mktemp -d)"; printf 'log("ZL hazir")\n' > "$T/hazir.zl"
"$HOME/bin/zl" run "$T/hazir.zl" || echo "ZL: deneme programi calismadi, yukaridaki mesaja bak"
rm -rf "$T"

if ! command -v zl >/dev/null 2>&1; then
  echo 'Add $HOME/bin to PATH if needed: export PATH="$HOME/bin:$PATH"'
fi
printf 'Installed ZL: %s\n' "$HOME/bin/zl"
