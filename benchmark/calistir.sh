#!/bin/sh
# ZL hız testi: aynı işleri ZL, C++, JavaScript ve Python'da yapar, süreleri yan yana yazar
cd "$(dirname "$0")" || exit 1
c++ -O2 b.cpp -o /tmp/zl-bench-cpp || exit 1
zl compile b.zl /tmp/zl-bench-zl || exit 1
now() { python3 -c 'import time;print(time.time())'; }
printf "%-8s %10s %10s %10s %10s\n" test ZL C++ JS Python
for t in fib loop mandel array list text; do
  line=$(printf "%-8s" "$t")
  for c in "/tmp/zl-bench-zl $t" "/tmp/zl-bench-cpp $t" "node b.js $t" "python3 b.py $t"; do
    if command -v ${c%% *} >/dev/null 2>&1 || [ -x "${c%% *}" ]; then
      s=$(now); $c >/dev/null 2>&1; e=$(now)
      line="$line $(python3 -c "print(f'{$e-$s:9.3f}s')")"
    else line="$line         -"; fi
  done
  echo "$line"
done
rm -f /tmp/zl-bench-cpp /tmp/zl-bench-zl
