#!/bin/bash
# Bu klasörü GitHub'a yükler. Mac'te çift tıkla, Linux'ta: sh "GitHub Yukle.command"
cd "$(dirname "$0")" || exit 1
AD="${1:-zl}"
echo "ZL GitHub'a yukleniyor (depo adi: $AD)"
echo
if ! command -v git >/dev/null 2>&1; then echo "git yok. Mac: xcode-select --install   Linux: sudo apt install git"; read -r x; exit 1; fi
if ! command -v gh >/dev/null 2>&1; then
  if command -v brew >/dev/null 2>&1; then echo "GitHub araci (gh) kuruluyor..."; brew install gh || { read -r x; exit 1; }
  else echo "gh yok. Kur: https://cli.github.com  (Mac: brew install gh, Ubuntu: sudo apt install gh)"; read -r x; exit 1; fi
fi
if ! gh auth status >/dev/null 2>&1; then
  echo "GitHub hesabina giris yapilacak; tarayicida onayla."
  gh auth login --hostname github.com --git-protocol https --web || { read -r x; exit 1; }
fi
gh auth setup-git >/dev/null 2>&1
[ -n "$(git config user.name)" ] || git config user.name "$(gh api user -q .login)"
[ -n "$(git config user.email)" ] || git config user.email "$(gh api user -q .id)+$(gh api user -q .login)@users.noreply.github.com"
[ -d .git ] || git init -q -b main
git add -A
git commit -q -m "ZL" || git commit -q -m "ZL guncelleme" || true
if git remote get-url origin >/dev/null 2>&1; then
  git push -u origin HEAD
else
  gh repo create "$AD" --public --source=. --remote=origin --push --description "ZL programlama dili"
fi
echo
gh repo view --web >/dev/null 2>&1 || true
echo "Bitti. Kapatmak icin Enter'a bas."
read -r x
