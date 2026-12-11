#!/bin/sh
# Finder'da çift tıkla: ZL'yi, .zl dosya simgesini, çift tıklayarak çalıştırmayı ve VS Code eklentisini kurar
cd "$(dirname "$0")" || exit 1
clear
echo "ZL kuruluyor..."
echo
if sh install.sh; then
  echo
  echo "Tamam. VS Code açıksa bir kere kapatıp aç (ya da 'Developer: Reload Window')."
else
  echo
  echo "Kurulum bitmedi, yukarıdaki mesaja bak."
fi
echo
printf "Kapatmak için Enter'a bas..."
read x
