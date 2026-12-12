# Pesquisa — periféricos [VERIFICAR] da HANDOFF §3

Fase 1 · 2026-12-12 · agente general-purpose · só leitura, nenhum aparelho tocado.
Clones em `/tmp/claude-1000/s/698918917583/scratchpad/repos/` (felucca-bsp, fm1-base, fm1-emulator, dinghy-periph, FM-1-RE-periph, lunar-modulator-var). Linhas citadas referem-se a esses clones.

## 1. Clock da CPU — CONFIRMADO

- 360 MHz com o bootloader da M-VAVE: cristal 24 MHz → PLL1 540 MHz → sys = 2/3 = 360 MHz; HSB /2 = 180 MHz; LSB /3 = 60 MHz.
- **Com m-bootloader 1.2 a mesma unidade roda a 320 MHz** (PLL1 desligado, `0x10014 = 2`): ≈ 11 % mais lento, periféricos ≈ 53 MHz. → pesa na decisão do m-bootloader.
- Ajustável: `fm1_clock_pll1_ram(mul)` (felucca-bsp); mul 297 → 396 MHz ("não para produção em massa" segundo o SDK). HSB/LSB escalam junto (ajustar divisores de SPI da tela e UART); PLL0 de áudio é independente.
- "240 MHz" do AL-255 vem de leitura estática de `pll_clock_init(24M,240M)` na imagem; superado pela leitura de registradores em runtime.

| sys clock | ciclos/amostra a 44.117,647 Hz (24 MHz/544) |
|---|---|
| 360 MHz | **8.160** por núcleo |
| 320 MHz | ≈ 7.253 |
| 396 MHz | ≈ 8.976 |

Valor de 5.440 em `lunar-modulator-var/notes/2026-10-01-chompi-evaluation.md:39` assume 240 MHz — obsoleto.

Evidência: `felucca-bsp/chip/fm1_clock.h:3-33` (`0x119A8=0x0940022B`, `0x119AC=0x0750310C`, `0x10014[7:0]=6`, laço de 1 instrução = 51,43 it/µs), `:87-110`; `felucca-bsp/boards/fm1/fm1_audio.h`; `felucca-bsp/docs/BOARD_IO.md:55-61`; `FM-1-RE/docs/io/01-boot.md:191-210`.
Confirmar no aparelho **[M0]**: app em RAM que só lê `0x10014`, `0x119A8`, `0x119AC` e cronometra contra TIMER4 (`fm1_clock_read()`, `fm1_clock_is_stock()`); nunca `fm1_clock_stock()` (escreve).

## 2. Encoders têm clique? — CONFIRMADO: não

- Os 7 são quadratura A/B com detente; na matriz de diodos 11×6 cada encoder só tem A e B (`FM1_ENC[7][4]`), sem ID de tecla para switch.
- Foto da PCB: corpo com uma fileira de 3 pinos + abas; sem fileira de 2 pinos de switch.
- 1 detente = 1 ciclo completo (4 transições). MASTER = potenciômetro RW1 em PB6, ADC canal 4. RDEC (decodificador de hardware) não usado.

Evidência: `dinghy/firmware/hal/fm1_input.h:3-8,25-34,64-81`; `lunar-modulator/docs/01-hardware.md:153,183`; `lunar-modulator/photos/2026-09-29/3-top.jpg`; Rust BSP (docs.rs/fm1) só expõe deltas.
Confirmar: apertar cada knob (sem clique).

## 3. LEDs: cor e brilho

**Acionamento — CONFIRMADO:** LEDs dividem a matriz de teclas. Dois 74HC595 (U2, U3) selecionam 11 colunas (ativo baixo); firmware de fábrica usa SPI2 em `0x11E00`, os abertos fazem bit-bang (PA4 SER, PA3 SRCLK, PA1 RCLK). Quatro linhas de LED (PA9, PA10, PH6, PH9) ativas em alto. Sem CI driver, sem PWM de hardware. 44 posições para 41 LEDs (14 botões + 27 teclas) + 2º LED do PLAY (coluna 8, linha PA5).

**Cores:**
- Botões e teclas: brancos (encapsulamento de fósforo amarelo na foto) — PROVÁVEL.
- REC: vermelho — PROVÁVEL.
- PLAY/STOP: bicolor, canal quente (vermelho em fm1-base / âmbar no Rust BSP) + verde; estados Off/Green/Red/Both — CONFIRMADO. Só K33 (PLAY) tem LED34 populado.

**Brilho — CONFIRMADO:** duty máx. ≈ 1/11 (≈ 95 µs por quadro de 1,1 ms, ≈ 909 Hz). Níveis por software:
- glow: pulso curto por quadro, 500–4.000 ns (`plat_dim_ns`), padrão 3.200 ns (≈ 1/30) e 1.600 ns (≈ 1/60);
- mid: aceso 1 em 8 ou 1 em 12 quadros (≈ 12 % / 8 %);
- respiração: dithering em passos de 1/64.
- **Limite:** uma só largura de pulso por quadro para toda a camada fraca. Níveis independentes por LED, na prática: apagado, glow, mid, aceso.

→ Os três estados da HANDOFF §5.5.5 (apagado, fraco, forte) cabem. "Respirar devagar" é viável por dithering/frame-skip, mas todos os LEDs em glow compartilham o mesmo nível.

Evidência: `dinghy/firmware/hal/fm1_input.h:3-8,35-43,85-86`; `fm1-base/bsp/boards/fm1/fm1_input.h:45-83`; `fm1-base/include/plat.h:91,97-104,118`; `fm1-base/device/plat_fm1.c:183-186`; `fm1-emulator/docs/architecture.md:58-66`; `felucca-bsp/boards/fm1/fm1_led_anim.h`; `lunar-modulator/docs/01-hardware.md:155-156`.
Confirmar: olhar os LEDs acesos sob o firmware de fábrica (cor de REC e dos demais).

## 4. Orifício entre ENV e LFO — DESCONHECIDO (provavelmente mecânico)

- Na PCB `DX7 MB V07`, entre ENV (K36) e LFO (K34) há só R58 e R5: sem microfone, LDR, fotodiodo ou chave.
- Nenhum firmware lê sensor de luz ou microfone.
- Não há botão de reset/recovery: o único reset é segurar PB1 em nível baixo por 8 s (`RESET=PB01_08_0` em `isd_config`), que é o pino do ADC de bateria e não alcançável pelo painel.
- LED de carga = LED2, na borda superior junto à chave liga/desliga.
- Hipótese: furo de moldagem/posicionamento ou guia de luz sem uso.

Evidência: `lunar-modulator/photos/2026-09-29/3-top.jpg`; `lunar-modulator/docs/01-hardware.md:162-163`.
Confirmar: lanterna no furo; com o gabinete aberto, ver se alinha com algo na PCB.

## 5. Entrada de áudio / microfone — CONFIRMADO: não há

- Só saída estéreo e TRS MIDI IN (só entrada, UART1 RX em PH8).
- Saída: ALNK0 I2S — PC0 MCLK, PC1 SCLK, PC2 LRCK, PC6 dados (canal 3), Q23 em palavras de 32 bits.
- DAC sem configuração (pinos de strap, trava no MCLK; nenhum código escreve registrador de codec); provável U9, 10 terminais, marcação não lida (candidato classe CS4344) → sem caminho de ADC. Peça: DESCONHECIDA.
- Codec interno do SoC (`JL_AUDIO` em `0x12F00`) tem ADC/mic, mas não está ligado a nada.
- Única "entrada de áudio": USB UAC1 (host → aparelho).

Evidência: `lunar-modulator/notes/2026-11-08-alnk0-codec-driver.md:20-45`; `lunar-modulator/docs/01-hardware.md:148,161,186-187`; `felucca-bsp/docs/BOARD_IO.md:170-171`; `fm1-base/include/plat.h:754-760`.
Confirmar: ler as marcações de U9 e U5 com lupa.

## Extras

- **Bateria:** PB1, SARADC canal 3, divisor, 10 bits; limiares de fábrica 531/561/591. Carga via registradores P33 `LDO5V_DET`, `CHARGE_EN`, `CHG_READ` (não medidos no FM-1). `felucca-bsp/boards/fm1/fm1_adc.h:4,26-33`; `fm1-base/include/plat.h:70-85`.
- **Detecção de fone:** PB5, lê 0 com plugue, ≈ 150 ms de bounce na inserção, medido em hardware. `felucca-bsp/boards/fm1/fm1_jack.h`.
- **Mute do falante:** sem GPIO; mute por hardware pela chave do jack. `plat.h:76-79`.
- **ADC da matriz:** linhas PA7 e PA8 também ligadas aos canais ADC 0 e 1 (usado pelo fm1-velocity).

## Fontes

docs.rs/fm1 · github.com/AL-255/FM-1-RE · github.com/hugelton/felucca-bsp · github.com/zvenson/dinghy · github.com/charlesvestal/fm1-base · github.com/simonjohansson/fm1-emulator · github.com/ip2k/lunar-modulator
