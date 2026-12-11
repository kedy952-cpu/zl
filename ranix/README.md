# ZL on Ranix

Static Linux x86-64 ZL programs (no libraries needed) that run on [Ranix](https://github.com/RasifoX/ranix):

- `zl-merhaba` — hello program (`merhaba.zl`)
- `zl-satranc` — chess against a bot in the terminal (`../examples/satranc_terminal.zl`)

In the Ranix shell:

    curl -LO https://raw.githubusercontent.com/kedy952-cpu/zl/main/ranix/zl-satranc
    chmod +x zl-satranc
    ./zl-satranc

Build them yourself:

    ZL_LDFLAGS="-static -s" zl compile examples/satranc_terminal.zl ranix/zl-satranc
    ZL_LDFLAGS="-static -s" zl compile ranix/merhaba.zl ranix/zl-merhaba

`ranix_zl.png`: both running on Ranix 0.9.3 in QEMU (serial console).
