# RESEARCH — Fase 1: Reconhecimento e segurança

2026-12-12 · `/paul:research-phase 1` · 3 agentes em paralelo · só leitura e builds de host; nada tocou o FM-1.
Detalhe e evidências (arquivos, linhas, URLs):
- [research/bases.md](research/bases.md) — comparação das bases
- [research/perifericos.md](research/perifericos.md) — clock, encoders, LEDs, orifício, entrada de áudio
- [research/variantes-compilador-toolchain.md](research/variantes-compilador-toolchain.md) — variantes de tela/flash, falha mul64, toolchain, recuperação

Esta pesquisa informa; não altera HANDOFF, PROJECT nem planos. As mudanças propostas ficam para `/paul:discuss 1`.

## 1. Itens [VERIFICAR] da HANDOFF §3

| Item | Resposta | Confiança |
|---|---|---|
| Clock ≈ 360 MHz | **360 MHz** com o bootloader de fábrica (leitura de registradores). 8.160 ciclos/amostra por núcleo a 44.117,647 Hz. **Com m-bootloader cai para 320 MHz (≈ 7.253 ciclos).** Ajustável até 396 MHz (fora de produção). | CONFIRMADO |
| Unidade de Carlos: tela/flash nova | Logo sob a tela = **tela nova** (precisa da sequência completa de init da V15 e SPI a 12 MHz). Flash nova (`0xB36014`, UC25HQ80) **na maioria** das unidades com logo, não em todas. Só o `info`/`probe` responde. | PROVÁVEL (tela) · ABERTO (flash) |
| Encoders têm clique | **Não.** Quadratura A/B pura; 1 detente = 4 transições. | CONFIRMADO |
| Cor e brilho dos LEDs | Botões e teclas **brancos**; REC **vermelho**; PLAY bicolor (verde + vermelho/âmbar). Sem PWM de hardware: multiplexado 1/11 por 74HC595. Níveis por LED: apagado, glow (nível único compartilhado), mid (frame-skip), aceso; respiração por dithering. | CONFIRMADO (acionamento) · PROVÁVEL (cores) |
| Orifício entre ENV e LFO | Nada na PCB sob ele (só R58, R5); sem mic, sensor ou reset. Provavelmente mecânico. | DESCONHECIDO (provável mecânico) |
| Entrada analógica / microfone | **Não há.** DAC I2S sem ADC; codec interno do SoC não ligado. Única entrada = USB áudio (UAC1). | CONFIRMADO |
| Bug de compilador mul64 | **Não é do compilador:** felucca-bsp documenta como comportamento da CPU. Multiplicação 32×32→64 inline perto de cargas de 16 (e raramente 32) bits corrompe um bit de registrador. Contorno: helper `noinline` por multiplicação; fm1-base tem checagem de build `mul64_near_loads`. Causa raiz e efeito do clock desconhecidos. | CONFIRMADO (relato) |

Extras confirmados: detecção de fone em PB5; mute do falante só por hardware (chave do jack); bateria em PB1/ADC canal 3; MASTER = potenciômetro em PB6/ADC 4; reset = PB1 baixo por 8 s (não acessível pelo painel).

## 2. Bases candidatas (HANDOFF §4.1)

| | fm1-base (+ felucca-bsp) | Dinghy | Felucca |
|---|---|---|---|
| Tela nova | Sim (sequência M-VAVE; 12 MHz só com `lcd_slow_newer = true`) | Sim (sempre 12 MHz) | Sim |
| Duas flashes | Sim, JEDEC em runtime | Sim | Sim |
| Simulador de host | **Completo** (WAV, PNG, teclas, encoders, LEDs, MIDI, flash) — compilou e passou aqui | WAV + PNG — compilou aqui | Só DSP + 98 golden — passou aqui com contorno |
| Emulador | Navegador (WASM), mesmo código da app | Não | Navegador (WASM) |
| Licença | **MPL-2.0** (compatível com GPL-3.0-only, sem BT/WiFi binários da JieLi) | GPL-3.0-only | GPL-3.0-only |
| Manutenção | Muito ativa (295 commits/30 dias, 17 autores); `plat.h` beta | 1 autor, sem PRs integrados | "not actively maintained" |
| Fronteira app/HAL | `include/plat.h` | Não formal | Monolítica |

**Recomendação da pesquisa:** fm1-base fixado num commit (com submódulo felucca-bsp), `lcd_slow_newer = true`, rádios desligados. Dinghy como plano B; Felucca como referência de DSP e testes.

Emuladores de imagem real (úteis para teste pré-M0 do binário): simonjohansson/fm1-emulator (QEMU, GPL-2.0+), joakimeriksson/fm1-emu (MIT, usado em CI). Nenhum foi testado com imagem do fm1-base.

m-bootloader (MIT, ativo): modo download por REC, menu por PLAY, checksum. Mas reescreve a área de boot, quebra o "Return to V15" da família Felucca (`FAILED -5`), baixa o clock para 320 MHz e, se falhar, só a USB_KEY salva.

## 3. Toolchain

JieLi clang 4.0.1 (`jieli-linux-toolchains-20260730.1`, 26 MB) + SDK AC79 na tag (Apache-2.0, só 3 arquivos usados). ELF x86-64, glibc ≥ 2.15, sem 32 bits. **Esta máquina (Ubuntu 24.04 WSL2, glibc 2.39, 651 GB livres) atende a tudo.** Ainda não instalada.

## 4. Recuperação — fatos que mudam o plano

- **Dump só com cabo funciona a partir do firmware de fábrica** (soft key SysEx → ROM → loader em RAM; nada escrito). Ferramenta preferida: Unbricker/fm1-mac-recovery com `wl82loader.bin`. **Evitar o loader do M-Flasher** (leu branco num UC25HQ80).
- **FM-1 Transporter não aceita a flash nova:** `info` imprime NO e `write` recusa `0xB36014`. Se a unidade tiver UC25HQ80, a Pico serve para **ler** (`dump`) mas não para regravar com o Transporter atual; o `fm1_transporter_recover.py` do Unbricker aceita os dois IDs.
- **Pico (RP2040) é "builds, untested"** no Transporter; há recuperação real com Pico 2 W. Não ligar VBUS. O plano B MicroPython **liga VBUS e não tem resistores** — não usar a fiação dele como está.
- **Últimos 4 KiB do dump (`0xFF000`) são dados de fábrica da unidade:** dumps são privados, nunca restaurar dump de outra unidade, **nunca commitar dump no git**.
- Escrever a área de boot (`0x0–0x3FFF`) é o único passo que quebra toda a rota → reforça o limite "não alterar boot/loader" e pesa contra o m-bootloader.

## 5. Decisões para `/paul:discuss 1`

1. **Admitir MPL-2.0** na lista de dependências (HANDOFF §4.3 só tem MIT, Apache-2.0, CC0, OFL) para usar fm1-base — ou ficar com Dinghy (GPL, menor, um mantenedor).
2. **m-bootloader:** a pesquisa pesa contra (área de boot, 320 MHz, quebra o retorno à V15). Proposta: não instalar na 1.0.
3. **Rota de recuperação com tela/flash nova:** Unbricker como ferramenta primária de dump/restauração; Pico + Transporter só leitura até o Transporter aceitar `0xB36014`; avaliar Pico 2 W.
4. **Bloco de áudio:** 256 (padrão fm1-base, 5,8 ms) ou 128 (≈ 2,9 ms, HANDOFF).
5. **mul64:** regra de código — núcleo em `float`; toda multiplicação `int64` em helper `noinline` e checagem `mul64_near_loads` no build. Corrigir HANDOFF §3 ("falha da CPU", não do compilador).
6. **LEDs:** "fraco" da HANDOFF §5.5.5 = glow compartilhado; respiração por dithering. Confirmar que basta.
7. **Atualizar HANDOFF §3** com o que foi confirmado (passo 14 da §11).

## 6. Só o aparelho responde — todos [leitura], executados por Carlos

1. JEDEC: `0x856014` ou `0xB36014` (`fm1_unbrick.py info` ou fm1-mac-recovery `probe`, depois da soft key).
2. Painel novo? Logo bate com o chip?
3. Firmware instalado: `FM-1_015` ou `FM-1_016` (SysEx `F0 00 32 45 00 00 00 40 7F F7`).
4. Soft key funciona? `WL82 UBOOT1.00` aparece no WSL2 via usbipd-win?
5. Dump completo em dupla leitura; hash do cabeçalho de boot vs V15 `d9f431917776…` / V16 `8f5228c2d6ea…`.
6. Inspeção visual: cor dos LEDs acesos, lanterna no orifício.
7. **[M0]** Falha mul64 no clock real; leitura de clock por app em RAM.
