# Pesquisa — variantes, falha mul64, toolchain e cadeia de recuperação

Fase 1 · 2026-12-12 · agente general-purpose · só leitura; nenhum USB, serial ou flasher tocado.
Clones em `/tmp/claude-1000/s/698918917583/scratchpad/repos/*-var`. O tarball da toolchain foi baixado e parcialmente desempacotado em `/tmp/claude-1000/s/698918917583/scratchpad/tcinspect` só para inspeção (nada instalado; tentativa de executar o binário bloqueada pela checagem automática — versão lida por `strings`).

## A. Variantes de hardware

### A1. O que muda

- **Flash:** só o byte de fabricante do JEDEC. Antigas: Puya P25Q80H `0x856014`. Novas ("vendidas desde o outono de 2026"): UCUN UC25HQ80 `0xB36014`. Comandos, setores de 4 KiB, páginas de 256 B e bits de status iguais. V15/V16 de fábrica salvam nas duas. Firmware que só aceita `0x856014` roda no chip novo mas **perde o save ao desligar** (Felucca 1.8.0, SLOOP 2.8.4; Felucca #319, SLOOP #238). [CONFIRMADO: fm1-mac-recovery `docs/firmware-and-chips.md`, thefirmwarehub]
- **Tela:** mesmo ST7789V 240×240 IPS (INVON). Painéis novos mostram cor lavada, sem vermelho ou tela em branco quando o firmware manda só init mínimo e deixa VCOM/power/gamma/porch no padrão do painel. [CONFIRMADO: dinghy `docs/NEWER-FM1-SCREEN.md`; Felucca `firmware/src/lcd.c` (#334/#338/#339); fm1-base `bsp/boards/fm1/fm1_lcd_init.h`]
  - **Correção:** sequência completa da V15 na ordem da M-VAVE: SWRESET, DISPOFF, SLPOUT, B2/B7/BB/C0/C2/C3/C4/C6/D0, gamma E0/E1, `36 00`, `3A 55`, `E7 00`, `51 FF`, `21`, `13`, DISPON depois do primeiro quadro.
  - **SPI a 12 MHz nas unidades novas** (fm1-base usa 60 MHz por padrão). Painéis antigos ficam iguais com essa sequência.
  - Descoberta de Jake Handy (h1 0.3.1); entrou no Dinghy 0.6.1 e no Felucca 1.8.4.
- **Orientação/offset:** MADCTL `0x00`, janela 0..239 nas duas. [PROVÁVEL]
- **Outras diferenças:** nenhuma documentada. [DESCONHECIDO]
- **Detecção no código:** ninguém lê o ID do painel (RDDID); o JEDEC da flash serve de proxy. fm1-base: `fl_jedec()` (`bsp/chip/fm1_flash_api.h`), `device/main_fm1.c:1497-1500` passa a `LCD_BAUD_NEWER` (12 MHz) com `0xB36014` (`lcd_panel`, `lcd_slow_newer`). Felucca e Dinghy mandam a sequência completa a todos. Nada usa a string de versão. [CONFIRMADO]

### A2. Logo sob a tela

Indicador conhecido, mas aproximado. Dinghy: "units with the FM-1 / M-VAVE logo under the screen (most with the UC25HQ80 flash, 0xB36014)"; fm1-base: "Newer FM-1s (the FM-1 / M-VAVE logo under the screen)"; fm1-mac-recovery: "a rough guide". → **Logo = tela nova; flash nova na maioria, não sempre.** Sem foto comparativa encontrada.

### A3. Identificação só com leitura — todos **[leitura]**, executados por Carlos, nunca por Claude

1. **Identidade do firmware por SysEx (sem acesso à flash):** enviar `F0 00 32 45 00 00 00 40 7F F7`; resposta de 41 bytes → `FM-1_015` (V15) ou `FM-1_016` (V16). Ferramentas: lunar-modulator `tools/fm1_identify.py` ou `python3 FM-1-RE/tools/fm1_ota.py scan`. Diz o firmware, **não** a variante. Não há como ver a versão na tela de fábrica (não documentado).
2. **JEDEC da flash só com cabo** (soft key → modo download da ROM → loader em RAM; nada escrito):
   - Unbricker: `python3 fm1_unbrick.py softkey` (digitar `UBOOT`), depois `sudo modprobe sg; sudo .venv/bin/python fm1_unbrick.py info` → chave `0x980F` e ID `0x856014` ou `0xB36014` (ambos aceitos desde 1.2.1).
   - Dump completo: `sudo .venv/bin/python fm1_unbrick.py backup DIR` (lê duas vezes e compara; `--package FM-1.fwsc` compara com pacote).
   - fm1-mac-recovery `probe` → p.ex. `Chip key 0x980F flash 0xB36014 (UCUN UC25HQ80, tested)`. M-Flasher também mostra o ID.
3. **FM-1 Transporter `info`:** `python3 tools/fm1t.py --loader wl82loader.bin info` → `OK key=980F type=3 id=<JEDEC>` e `expected WL82 key 980F and flash 856014: yes/NO`. **Num UC25HQ80 imprime NO, e `write` recusa tudo que não seja `856014`** (`fm1t.py:137-144,257,315`; AGENTS.md: "stop otherwise"). `dump backup.bin` é só leitura. O `fm1_transporter_recover.py` do Unbricker aceita os dois IDs (`EXPECTED`, linha 728).
4. **Por que V16 é recusado e V15 exigido:** `restore` do Unbricker e o Transporter só escrevem a região de aplicação `0x4000..0x92FFF`. A imagem V16 vai até `0xA8FFF` (`0xA9000` bytes vs `0x93000` da V15), traz bootloader novo e configura settings em `0xC2000-0xFBFFF`; escrevê-la na região da V15 seria meio firmware sobre o store de settings da V15 (`0x93000..`). Daí `full-restore V16-FM-1.fwsc` (escreve também o cabeçalho de boot). Voltar de V16 para V15 pode embaralhar presets (reset de fábrica ou restaurar backup pré-V16). Nada a ver com o chip de flash. [CONFIRMADO]

## B. Falha "multiplicação de 64 bits ao lado de carga de 16 bits"

- **Origem:** felucca-bsp `docs/CPU.md`, commit `f20c2c3` (2026-10-17), espelhado em fm1-base `bsp/docs/CPU.md`. Achada pelo fm1-radio no decodificador AAC da PacketVideo (filterbank SBR, `-O2`), out/2026. [CONFIRMADO]
- **Sintoma:** multiplicações 32×32→64 inline (`rN_rM = rA * rB`) ao lado de cargas de 16 bits (`h[...]`) às vezes deixam um registrador com um bit errado (índice `0x12` lido como `0x00800012`; `sp` uma palavra fora). A memória de origem está intacta.
- **Medições:** falha persiste com interrupções desligadas, com pareamento desligado (`-mllvm -pi32v2-parallel-pack=false`), com `nop` após cada multiplicação e com SYSVDD 13. 1,2 bilhão de multiplicações sozinhas e 2 bilhões de cargas de 16 bits sozinhas: zero erros. Cargas de 32 bits ao lado de multiplicações: 2 erros em 4 bilhões. Helpers `noinline`: 8 minutos limpos.
- **Natureza:** o documento trata como comportamento da **CPU**, não bug do clang. Causa raiz DESCONHECIDA. → **Corrige a HANDOFF §3**, que fala em "bug de compilador".
- **Versões afetadas:** vista a 360 MHz (clock do bootloader de fábrica). Se 320 MHz evita, e quais pares de instrução falham: DESCONHECIDO. Só existe clang 4.0.1 em uso.
- **Repro mínimo:** filterbank SBR com entrada fixa, cai em menos de um minuto; sem arquivo de repro publicado.
- **Contorno:** cada multiplicação num helper próprio, p.ex. `static __attribute__((noinline)) int32_t mul_q31(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)>>31);}`. Custou ≈ 50 % da velocidade do decodificador do fm1-radio.
- **Sem macro comum.** fm1-base traz helpers ad hoc (`uac_hc_mul` em `bsp/chip/usb.c:2795`, `lk_mul` em `link/link.c:72`) e uma **checagem de build**: `mul64_near_loads()` em `tools/build.py:1714` lista funções com carga a até 2 instruções antes de uma multiplicação ou do uso do produto; `mul64_check_skip` em `fm1.toml` isenta funções; teste `tests/mul64_note_test.py`. [CONFIRMADO]
- **Impacto no npiq:** o núcleo é `float` (FPU de precisão simples); evitar aritmética Q31 com produto de 64 bits no caminho quente reduz a exposição. Toda multiplicação `int64` em `core/` passa pela checagem `mul64_near_loads` e por helper `noinline`.

## C. Toolchain no WSL2

- **Origem:** `https://pkgman.jieliapp.com/s/linux-toolchain` → `jieli-linux-toolchains-20260730.1.tar.xz`, 26.027.508 bytes, sha256 `a1545cdd…7647bd`, 134 MiB desempacotado (`pi32`, `pi32v2`, `q32s`, `common`). `pi32v2/bin/clang` → `common/bin/clang`, "clang -cc1 version 4.0.1 / LLVM 4.0.1". [CONFIRMADO por HEAD e listagem do tar]
- **Instalação** (Felucca/Dinghy `tools/get_toolchain.sh`): `curl -fL https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C ~/.jieli` + symlink `~/.jieli/toolchain`; sobrescrever com `JIELI_TOOLCHAIN`. README do fabricante: `ulimit -n 8192` antes de linkar. fm1-base fixa a versão em `tools/toolchain.lock`.
- **Requisitos:** ELF x86-64, glibc ≥ 2.14/2.15, libstdc++, libgcc_s, libpthread, librt, libdl. **Sem i386 nem libs de 32 bits.** [CONFIRMADO: readelf]
- **SDK:** `git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK` (sobrescrever com `AC79_SDK`). Tag existe (`d179b448`), licença **Apache-2.0** (API do gitee). Só três arquivos usados: `cpu/wl82/tools/uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`. Tamanho do clone: DESCONHECIDO (provavelmente centenas de MB).
- **Comunidade:** Felucca e Dinghy nativos em Linux x86-64 (macOS via contêiner Docker `linux/amd64` `debian:bookworm-slim`); README do Dinghy aceita WSL explicitamente. fm1-nes só verificado em Windows.
- **Esta máquina:** Ubuntu 24.04.4 LTS, kernel 6.18.33.2-microsoft-standard-WSL2, x86_64; glibc 2.39; libs presentes; `ulimit -n` 1.048.576; sem i386 (não precisa); 651 GB livres; `~/.jieli` e `~/fw-AC79_AIoT_SDK` ainda não existem. **Atende a todos os requisitos.** [CONFIRMADO]
- **WSL2 e USB:** gravar a partir do WSL2 exigiria usbipd-win e suporte `sg`/usb-storage no kernel do WSL. Só importa para trabalho no aparelho. [PROVÁVEL]

## D. Cadeia de recuperação e segurança

- **Banco único, sem botão:** um banco de aplicação (`NEW_FLASH_FS` single-backup); sem JTAG/UART, sem pads de teste, sem botão de recovery; `UPDATE_JUMP=0`. O bootloader da M-VAVE (V15 e V16) não tem tecla para o modo download; entra-se por **soft key SysEx `F0 22 24 35 7D F7`** a partir do firmware rodando. Segurar OCT−/OCT+ 5 s só funciona em Felucca, SLOOP e Snoop37; OCT− ao ligar = espera de update, não modo download. [CONFIRMADO]
- **USB_KEY:** a ROM observa D+/D− ao ligar (e após reset de watchdog) esperando a chave de 16 bits `0x16EF`, MSB primeiro, **D+ como clock**, depois pulsos de 1 ms no lugar dos SOF. Enumera como `WL82 UBOOT1.00` (`4C4A:8057`, mass storage com CDBs de fabricante). Nenhum update apaga essa ROM. Loader `wl82loader.bin` (jl-uboot-tool) vai para `0x1C02000`. Dump de 1 MiB e gravação da região de aplicação já feitos assim numa unidade que não bootava (lunar-modulator, 2026-10-26). [CONFIRMADO]
- **Raspberry Pi Pico:** README do Transporter lista Pico (GP0/GP1) e Pico 2 como "Builds, untested"; Pico 2 pode precisar de pull-downs de 15 kΩ (errata E9 do RP2350). O dono do lunar-modulator recuperou uma unidade com **Pico 2 W** + patch local para RP2350. Compilar com `-DPICO_BOARD=pico`. **Não ligar VBUS.** [CONFIRMADO]
- **Plano B MicroPython:** gist sem licença de czietz (`9a94cf3c…`): chave via SPI1 a 50 kHz (GP10 = D+, GP11 = D−), depois onda de 1 kHz em D+, em laço; funciona em ≈ 1 de 2 ligações; depois o cabo vai para o PC e usa-se jl-uboot-tool. Relatado em dois FM-1. **Cuidado: a fiação dele liga o VBUS (5 V) da Pico ao FM-1 e não tem resistores em série — contraria a regra do Transporter.**
- **Dump só com cabo a partir do firmware de fábrica: sim.** Soft key a partir da V15/V16 (Unbricker `softkey`, botão "Download mode" do M-Flasher, ou automático no fm1-mac-recovery) → loader lê 1 MiB inteiro; nada escrito. Ressalvas:
  - loader roda da RAM; a ROM reseta após ≈ 3–4 s sem USB;
  - **o loader do M-Flasher leu só dados em branco de um UC25HQ80 depois de instalado o m-bootloader** → preferir `wl82loader.bin` da JieLi (Unbricker, fm1-mac-recovery);
  - **os últimos 4 KiB (`0xFF000`) guardam dados de fábrica por unidade: dumps são privados e nunca se restaura o dump de outra unidade.**
- **Escrever a área de boot (`0x0-0x3FFF`) é o único passo capaz de quebrar toda essa rota.** [CONFIRMADO]

## Só o aparelho responde

1. JEDEC desta unidade: `0x856014` ou `0xB36014`.
2. Se o painel é o novo (init mínimo fica lavado?) e se o logo bate com o chip.
3. Identidade de fábrica instalada: `FM-1_015` ou `FM-1_016` (resposta SysEx) — diz também qual bootloader está no cabeçalho.
4. Se a soft key funciona nesse firmware e se `WL82 UBOOT1.00` aparece no WSL2 via usbip.
5. Se esta unidade mostra a falha mul64 no clock real, e se 320 MHz a evita.
6. Primeiro dump completo verificado em dupla leitura: hash do cabeçalho de boot comparado com V15 `d9f431917776…` e V16 `8f5228c2d6ea…`.
