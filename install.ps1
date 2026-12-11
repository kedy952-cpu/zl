# ZL kurulumu: Windows
# ZL, Windows'ta WSL (Windows'un içindeki Linux) üzerinde çalışır. Pencereler WSLg ile Windows masaüstünde açılır.
# Çift tıkla: "ZL Kurulum.bat"   ya da PowerShell'de:  powershell -ExecutionPolicy Bypass -File install.ps1

$ErrorActionPreference = "Stop"
$Repo = Split-Path -Parent $MyInvocation.MyCommand.Path
$ZlDir = Join-Path $env:USERPROFILE ".zl"
New-Item -ItemType Directory -Force -Path $ZlDir | Out-Null

function Say($t) { Write-Host $t }

# ---- 1. WSL var mı ----
$wsl = Get-Command wsl.exe -ErrorAction SilentlyContinue
$distros = @()
if ($wsl) {
    try { $distros = (wsl.exe -l -q 2>$null) -replace "`0", "" | Where-Object { $_.Trim() -ne "" } } catch { $distros = @() }
}
if (-not $wsl -or $distros.Count -eq 0) {
    Say "ZL, Windows'ta WSL ile calisir ve WSL kurulu degil."
    $c = Read-Host "Simdi kurayim mi? (Yonetici izni ister, sonra bilgisayari yeniden baslatman gerekir) [e/h]"
    if ($c -match '^[eEyY]') {
        Start-Process -Verb RunAs -Wait wsl.exe -ArgumentList "--install -d Ubuntu"
        Say ""
        Say "WSL kuruldu. Bilgisayari yeniden baslat, Ubuntu bir kere acilip kullanici adi/sifre sorsun, sonra bu kurulumu tekrar calistir."
    } else {
        Say "Elle kurmak icin yonetici PowerShell'de:  wsl --install -d Ubuntu"
    }
    exit 1
}

# ---- 2. Linux tarafındaki araçlar ----
Say "WSL bulundu. Gerekli araclar kontrol ediliyor..."
$need = wsl.exe -e sh -c "command -v c++ >/dev/null && command -v pkg-config >/dev/null && pkg-config --exists x11 freetype2 && command -v zip >/dev/null && echo ok"
if (("$need").Trim() -ne "ok") {
    Say "Derleyici ve pencere kutuphaneleri kuruluyor (Linux sifren sorulabilir)..."
    wsl.exe -e sh -c "sudo apt-get update -qq && sudo apt-get install -y -qq g++ pkg-config libx11-dev libfreetype-dev fontconfig fonts-dejavu-core zip curl"
}

# ---- 3. ZL'yi WSL içine kur (install.sh Linux kısmını yapar) ----
Say "ZL derleniyor..."
wsl.exe --cd "$Repo" -e sh install.sh
if ($LASTEXITCODE -ne 0) { Say "Kurulum bitmedi, yukaridaki mesaja bak."; exit 1 }

# ---- 4. Windows komutu: zl ----
$shim = @'
@echo off
wsl.exe --cd "%CD%" -e bash -lc "~/bin/zl \"$@\"" zl %*
'@
Set-Content -Path (Join-Path $ZlDir "zl.cmd") -Value $shim -Encoding Ascii
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
if (-not $userPath) { $userPath = "" }
if (($userPath -split ";") -notcontains $ZlDir) {
    [Environment]::SetEnvironmentVariable("Path", ($userPath.TrimEnd(";") + ";" + $ZlDir).TrimStart(";"), "User")
    Say "zl komutu PATH'e eklendi (yeni acilan terminallerde gecerli)."
}

# ---- 5. .zl dosyalarına çift tıklama + simge ----
$runner = @'
@echo off
title ZL - %~nx1
wsl.exe --cd "%~dp1" -e bash -lc "~/bin/zl run \"$0\"" "%~nx1"
echo.
pause
'@
$runFile = Join-Path $ZlDir "zl-run.cmd"
Set-Content -Path $runFile -Value $runner -Encoding Ascii
$ico = Join-Path $ZlDir "zl.ico"
Copy-Item -Force (Join-Path $Repo "assets\zl.ico") $ico

$cls = "HKCU:\Software\Classes"
New-Item -Force -Path "$cls\.zl" | Out-Null
Set-ItemProperty -Path "$cls\.zl" -Name "(default)" -Value "ZL.Source"
Set-ItemProperty -Path "$cls\.zl" -Name "Content Type" -Value "text/plain"
New-Item -Force -Path "$cls\ZL.Source\DefaultIcon" | Out-Null
Set-ItemProperty -Path "$cls\ZL.Source" -Name "(default)" -Value "ZL kaynak dosyasi"
Set-ItemProperty -Path "$cls\ZL.Source\DefaultIcon" -Name "(default)" -Value "`"$ico`""
New-Item -Force -Path "$cls\ZL.Source\shell\open\command" | Out-Null
Set-ItemProperty -Path "$cls\ZL.Source\shell\open" -Name "(default)" -Value "ZL ile calistir"
Set-ItemProperty -Path "$cls\ZL.Source\shell\open\command" -Name "(default)" -Value "`"$runFile`" `"%1`""
New-Item -Force -Path "$cls\ZL.Source\shell\edit\command" | Out-Null
Set-ItemProperty -Path "$cls\ZL.Source\shell\edit" -Name "(default)" -Value "Duzenle"
Set-ItemProperty -Path "$cls\ZL.Source\shell\edit\command" -Name "(default)" -Value "notepad.exe `"%1`""
Add-Type -Namespace ZL -Name Shell -MemberDefinition '[DllImport("shell32.dll")] public static extern void SHChangeNotify(int e, int f, System.IntPtr a, System.IntPtr b);'
[ZL.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)
Say ".zl dosyalari artik cift tiklayinca calisir."

# ---- 6. VS Code eklentisi (Windows tarafı) ----
$codes = @("code", "code-insiders", "codium", "cursor") | Where-Object { Get-Command "$_.cmd" -ErrorAction SilentlyContinue }
if ($codes.Count -gt 0) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $vsix = Join-Path $env:TEMP "zl-lang.vsix"
    if (Test-Path $vsix) { Remove-Item -Force $vsix }
    $zip = [System.IO.Compression.ZipFile]::Open($vsix, "Create")
    function AddEntry($file, $name) { [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file, $name) | Out-Null }
    AddEntry (Join-Path $Repo "vscode\packaging\[Content_Types].xml") "[Content_Types].xml"
    AddEntry (Join-Path $Repo "vscode\packaging\extension.vsixmanifest") "extension.vsixmanifest"
    $src = Join-Path $Repo "vscode"
    foreach ($item in @("package.json", "extension.js", "language-configuration.json", "README.md", "icons", "syntaxes", "snippets")) {
        $p = Join-Path $src $item
        if (Test-Path -LiteralPath $p -PathType Leaf) { AddEntry $p ("extension/" + $item) }
        elseif (Test-Path -LiteralPath $p) {
            Get-ChildItem -LiteralPath $p -Recurse -File | ForEach-Object {
                $rel = $_.FullName.Substring($src.Length + 1).Replace("\", "/")
                AddEntry $_.FullName ("extension/" + $rel)
            }
        }
    }
    $zip.Dispose()
    foreach ($c in $codes) {
        foreach ($o in @("toprakyagmur.zl-language", "zl-lang.intellisense", "zlang.zl-language")) { & "$c.cmd" --uninstall-extension $o 2>$null | Out-Null }
        & "$c.cmd" --install-extension $vsix --force | Out-Null
        Say "VS Code eklentisi kuruldu ($c)"
    }
    Remove-Item -Force $vsix
}

Say ""
Say "Tamam. Yeni bir terminal acip dene:  zl run examples\satranc.zl"
