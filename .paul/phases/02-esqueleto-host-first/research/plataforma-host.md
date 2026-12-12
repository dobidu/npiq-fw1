# Fase 2 — pesquisa preliminar: o que a plataforma oferece ao esqueleto host-first

Data: 2026-12-12 (sessão autônoma, só leitura + o build de 01-01). Rascunho de entrada para `/paul:research-phase 2` e `/paul:plan 2`; não é decisão.

## Contrato de áudio (fm1-base `include/plat.h`, `app/hello/app.h`)

- `void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)`: roda na interrupção de áudio; `n` quadros estéreo intercalados, 24 bits (±8 388 607); `APP_BLOCK 256` = 5,8 ms a 44,1 kHz.
- `app_frame()`: a interface, cerca de 60 Hz, no laço principal. `app_tick` (1 kHz) roda na interrupção do timer; `app_tick_fast` existe para relógio MIDI em tempo real.
- **Medida de custo:** `plat_ticks24()` (24 ticks/µs, TIMER4; no host usa o relógio monotônico do PC, então não mede o pi32v2); `plat_cpu_pct()` (% do orçamento de render); `plat_xruns()`; `plat_cpu_khz()` (360000 no clock de fábrica).
- `plat_cpu_396()`: a plataforma pode subir a CPU a 396 MHz (`fm1.toml cpu_clock = 396`). Isso é novo em relação à HANDOFF (360 MHz) e mexe no orçamento e talvez na falha mul64. Decidir na fase 2; medir só depois do M0.
- Segundo núcleo (`plat_cpu2_*`): existe, mas a HANDOFF §4 manda **um núcleo só**. Fica fora.
- FPU: só precisão simples (checagem do build "no soft-double routines"). Usar `float` e sufixo `f` em toda constante. Comportamento de denormais/FTZ: **não verificado** (pendência herdada).
- Compilação: plataforma em `-Os`; unidades listadas em `o2 = [...]` no fm1.toml em `-O2`. O DSP de `core/` deve ir em `o2`.

## Simulador de host (`host/plat_host.c`, binário `app/<x>/build/host/<x>_host SCRIPT OUTDIR`)

Comandos úteis para golden files e testes de STAGE:

| Comando | Uso no npiq |
|---|---|
| `wav FILE` / `wavstop` | grava a saída: golden de áudio (AC-02, AC-03) |
| `shot FILE.png`, `fbdump FILE` (240×240 RGB565) | golden de tela: STAGE estático (AC-13, AC-14) |
| `clock N [MS]` | relógio MIDI externo: testes de TIME/DRAG/JITTER |
| `midi PORT B0 B1 B2`, `key`, `turn`, `press` | entrada |
| `expect WHAT VALUE`, `expect_out` | asserções; saída ≠ 0 em falha |
| `reboot`, `power`, `flash_dump`/`flash_load` | persistência (SCENE, TUNING) sem tocar flash real |

O tempo é simulado. **Determinismo confirmado em 2026-12-12:** `basic.txt` rodado duas vezes deu master.wav, note.wav, boot.png, key.png e midi_out.txt idênticos byte a byte, e master.wav com o mesmo sha256 (`0378f7f6…`) da execução registrada em 01-01-EVIDENCE.md. Golden files por hash exato são viáveis no simulador. O `core/` puro (C99, sem SDK) deve ter também o próprio renderizador de WAV, sem o simulador, para os golden files do HANDOFF; o simulador fica para integração.

## Emulador (fm1-emulator, QEMU com CPU pi32v2, GPL-2.0, ferramenta externa)

- Roda `.bin` de aplicação ou `.fwsc` sem compressão; release `build-67` (linux-amd64, sha256 `5e28620c…a706a`).
- `icount shift=3` = 8 ns por instrução (125 MIPS fixos): **conta instruções, não ciclos**. Serve de proxy de custo por bloco antes do M0 (instruções por `app_render`), não de medida real. O orçamento real (8 160 ciclos/amostra a 360 MHz) só se mede no aparelho [M0].
- Compatibilidade com apps do fm1-base: não verificada. O README cita o firmware de fábrica e o Felucca. Testar com `app/hello/build/hello.bin` no plano da fase 2.

## Persistência — achado para o M0

`app/hello/app.h` (do template): `APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}`. **Corrigido 2026-12-12** (mapa do `fm1_unbrick.py`): 0xFC000–0xFEFFF é a área de globals da família Felucca, **apagada de fábrica**; as configurações do V15 ficam no "VM" 0x93000–0xE8FFF (dado de fábrica só no setor 0x93000). 0xEA000–0xFBFFF são vozes de fábrica (nunca tocar). Consequências:
1. Instalar um app do fm1-base [M0] não apaga dado de fábrica em 0xFC000; mas 0xDC000/0xDE000 e o atualizador (0xE0000–0xE4FFF) caem dentro do VM do V15, que depois leria as sobras como configurações.
2. Voltar ao oficial = `restore --verify-v15` + `repair-settings --factory <dump próprio>` (escrita, [M0]).
3. Teste de build: mover OBJ_SETTINGS para 0xDA000 compila (o build aceita o data area 0x97000–0xE0000), mas piora: fica dentro do VM. Manter 0xFC000.
3. Para o npiq: escolher o `APP_STORE_MAP` de propósito na fase 2, documentado em `docs/PLATFORM.md`, sem herdar o do template sem pensar.

## Perguntas para o plano da fase 2

1. 396 MHz: usar, ignorar ou medir depois do M0?
2. Golden files: renderizador próprio de `core/` (independente do fm1-base) **e** simulador, ou só um dos dois?
3. Emulador como proxy de custo: vale o tempo de integração?
4. `APP_STORE_MAP` do npiq.
5. Harness de testes de `core/`: a skill `/plugin-test-harness` é JUCE; precisa da tabela de adaptação de SPECIAL-FLOWS (unittest em C puro + scripts do simulador).

## 396 MHz — leitura das docs do fm1-base (2026-12-12)

- `cpu_clock = 396` (fm1.toml) sobe o PLL1 de 360 para 396 MHz. O build avisa em todo build: passa do limite da JieLi para produção em série, foi testado em **um** FM-1 só, e uma unidade que não aguenta volta a 360 depois de dois boots travados (`tools/build.py`, `docs/SECOND-CORE.md`).
- A falha mul64 (`bsp/docs/CPU.md`) foi vista a 360 MHz; baixar a tensão (SYSVDD 13) não mudou nada; ninguém sabe se 320 MHz escapa dela. Efeito de subir o clock: desconhecido.
- **Recomendação para o plano da fase 2:** orçamentos de CPU medidos e fixados a 360 MHz (o que a HANDOFF assume). 396 MHz fica como folga opcional, só depois do M0, medido em mais de uma unidade, nunca como requisito.
