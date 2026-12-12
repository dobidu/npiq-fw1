# Pesquisa — comparação das bases candidatas (HANDOFF §4.1)

Fase 1 · 2026-12-12 · agente general-purpose · só leitura e builds de host; nenhum instalador, flasher ou ferramenta de resgate executado.
Clones em `/tmp/claude-1000/s/698918917583/scratchpad/repos/<nome>`.

**Correção ao HANDOFF:** `fm1-base` = https://github.com/charlesvestal/fm1-base, que usa https://github.com/hugelton/felucca-bsp como submódulo git em `bsp/`. Ambos MPL-2.0. A camada de hardware do Felucca hoje é o felucca-bsp.

## Tabela

| | fm1-base (+ felucca-bsp) | Dinghy | Felucca |
|---|---|---|---|
| Licença | MPL-2.0; uso em GPL-3.0-only permitido (MPL §3.3), exceto bibliotecas binárias BT/WiFi da JieLi | GPL-3.0-only | GPL-3.0-only |
| Manutenção | Muito ativa: 667 commits desde 2026-10-17, 295 nos últimos 30 dias, 17 autores, 71 PRs integrados, 12 PRs e 4 issues abertos, 55 forks. Rotulada beta | 1 autor, 17 commits, último em 2026-11-26, 0 PRs integrados, 6 abertos | Último commit 2026-12-11, 103 commits, 8 autores; README: "not actively maintained" (autor migrou para Fune) |
| Tela nova | Sim: sequência M-VAVE do ST7789V ligada por padrão (compilação); clock do painel escolhido em runtime pelo JEDEC da flash | Sim: sequência M-VAVE sempre, a 12 MHz | Sim (`firmware/src/lcd.c:98–111`) |
| Duas flashes | Sim: JEDEC em runtime, `0x856014` e `0xB36014` | Sim, mesma checagem (desde 0.5) | Sim (`firmware/src/project.c:1196`) |
| Simulador de host | Sim: roteiro, WAV + PNG, teclas, encoders, LEDs, MIDI, jack TRS, reboot e flash | Sim: roteiro, WAV + PNG | Só DSP: WAV + golden files, sem tela |
| Emulador | Navegador (WASM via emcc) com o mesmo código da aplicação | Não | Navegador (WASM), fontes do firmware contra FM-1 simulado |
| Infraestrutura | A mais completa (abaixo) | Update, resgate USB, USB-MIDI, TRS IN, USB áudio, painel, tela com DMA, armazenamento | Completa, mas não separada em camada reutilizável |
| Toolchain | JieLi clang 4.0.1 pi32v2 + 3 arquivos do SDK `AC79NN_SDK_V1.2.1_2023-12-13`; Linux x86-64 nativo | Igual | Igual |
| Build local | Host sim **OK** (WASM não tentado, sem emcc) | Host sim **OK** | DSP + regressão **OK** com contorno |

## fm1-base + felucca-bsp

- **Licença:** SPDX MPL-2.0 em todo arquivo. `LICENSING.md`: firmware GPL "may use all of fm1-base" (nenhum arquivo traz "Incompatible With Secondary Licenses"). Exceção: bibliotecas binárias BT/WiFi da JieLi (`ble = true`, `wifi = true`) exigem permissão §7 de todos os detentores; as pilhas próprias (`ble_stack = "own"`, `wifi_stack = "own"`) evitam o problema. Ableton Link (`link = true`) é GPL-3.0-only e exige `licence = "GPL-3.0-only"` em `fm1.toml`. Código do Felucca relicenciado para MPL com permissão do autor (felucca-bsp issue #4).
- **Fronteira app/HAL:** a aplicação só vê `include/plat.h`. Implementa `app_init`, `app_frame` (≈ 60 Hz), `app_render`, `app_tick` opcional (1 kHz) e `app_config`. Dispositivo em `device/` (`plat_fm1.c`, `main_fm1.c`), host em `host/plat_host.c`, navegador em `web/emu/emu_web.c` (`DESIGN.md` §Layers).
- **Flash e tela:**
  - `device/fm1_flash_ok.h:21`: `FM1B_FLASH_JEDEC_OK(id)` = `0x856014 || 0xB36014`, checado no boot (`device/main_fm1.c:~1497`); chip desconhecido → armazenamento só em RAM.
  - `device/lcd.c` envia a sequência M-VAVE quando `lcd_panel` está ligado (padrão em `tools/build.py` `OPT_ON`).
  - SPI da tela a **60 MHz** por padrão; `fm1.toml lcd_slow_newer = true` baixa para 12 MHz só em unidades com flash `0xB36014` (decisão em runtime). O `docs/NEWER-FM1-SCREEN.md` do Dinghy diz que painéis novos precisam de 12 MHz → **usar `lcd_slow_newer = true`.**
- **Modelo de áudio:** `app_render(int32_t *lr, n, master_q12)` chamado pela interrupção de meio-buffer do DMA do I2S (`fm1_alnk0_irq`). Bloco `APP_BLOCK` = **256 quadros por padrão** (5,8 ms); 24 bits estéreo. Commit "render aside" opcional (`device/audio_commit.c`).
- **Segundo núcleo:** opcional (`cpu2 = true`, `plat_cpu2_run`/`plat_cpu2_wait`, `docs/SECOND-CORE.md`); beta segundo o felucca-bsp.
- **Infraestrutura:** OTA (`chip/ota.c` + loader próprio); SAFE MODE após duas quedas no boot, REC nele entra no modo de update do chip (`main_fm1.c:1373`); `fm1_rescue` no felucca-bsp; USB-MIDI, TRS MIDI (`midi_uart.c`), BLE MIDI opcional; USB áudio in/out (até stems de 8 canais); tela com DMA não bloqueante; velocity e pressão (`APP_TOUCH`, `lib/touch.h`); LEDs (`plat_leds`, `plat_glow`); encoders (`plat_enc`); armazenamento A/B (`plat_store_load/save`) + `plat_data*`; SD, WiFi, A2DP opcionais.
- **Build:** `python3 tools/build.py template --host` em 1,6 s (só avisos); `template/build/host/template_host template/tests/basic.txt <outdir>` → 0, todos os expects passam, gera `boot.png`, `key.png`, `note.wav`, `master.wav`, `midi_out.txt`. `--web` precisa de `emcc` (não instalado). Firmware: `tools/get_toolchain.sh` (servidor JieLi) ou `tools/setup_toolchain.sh` (fixado em `tools/toolchain.lock`: `jieli-linux-toolchains-20260730.1` de `jl-update.oss-cn-shenzhen.aliyuncs.com`; SDK de `gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK` na tag).
- **Ressalva:** README — "Expect the platform interface (`include/plat.h`) and `fm1.toml`'s settings to change before 1.0."

## Dinghy

- `firmware/src/dinghy.c` = app; `platform.c` = encanamento; `firmware/hal/*.h` = hardware. API: `app_audio(int32_t *out, n)` na ISR, Q15, `HALF_FRAMES` 256, + `app_main()`. Sem cabeçalho de plataforma formal: a app inclui a plataforma (`platform.c:18,106,378`, `docs/API.md`).
- Flash: `fm1_flash_map.h:22` `FL_JEDEC_OK`, os dois chips. Tela: sequência M-VAVE a 12 MHz sempre; tabela própria para SMK-37.
- Segundo núcleo: não encontrado (não confirmado que falte).
- 0.6 testada só no host; 0.3 testada em hardware.
- Build: `sh tests/run_host.sh` em 0,7 s → `build/host/dinghy.wav` + 2 PNG.

## Felucca

- README linha 5: "Felucca is not actively maintained. I'm now developing Fune." Ainda recebe merges (2026-12-11).
- App monolítica, sem fronteira app/plataforma; hardware agora em felucca-bsp.
- Build: `tests/run_tests.sh` aborta sem imagem de firmware ("run ./build.sh first"). Contorno: rodar os 8 `tools/gen_*.py` e `cc -O2 -w -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 tests/regress.c -lm` → 98 renders golden, 0 falhas; `hostsim` gera `render.wav`.

## Emuladores

- **simonjohansson/fm1-emulator** — GPL-2.0-or-later (QEMU 11.1.2 + modelo de CPU pi32v2). Roda **imagens reais** (`.bin`, `.fwsc`/`.ufw` sem compressão) com painel SDL, áudio e console. Último commit 2026-10-13. Build precisa de mise, clang 23 e QEMU compilado; não compilado.
- **joakimeriksson/fm1-emu** — MIT, último push 2026-12-11. Roda imagens da comunidade sem modificação, no navegador ou nativo; usado por DimmKirr/setup-fm1-emulator em CI. Código não inspecionado.
- **shcherbakov7** — Rust/WASM, emula os dois núcleos, roda `.fwsc` sem modificação (só pela lista curada).

## m-bootloader (nota, não instalado)

https://github.com/jvitkauskas/m-bootloader — MIT, ativo (2026-12-10). Substitui o bootloader de fábrica e acrescenta: modo de download segurando REC ao ligar; menu de recuperação segurando PLAY; reinstalação em modo MIDI; checksum do firmware antes do boot.
Riscos: reescreve a área de boot (M-Flasher ou `.fwsc` via M-UPGRADE); o "Return to V15" da família Felucca falha com `FAILED -5` porque a área de boot difere; versões antigas mostravam `BAD CONFIG`; se quebrar, só a chave USB_KEY recupera. **Com ele o clock cai para 320 MHz** (ver `perifericos.md` §1). O instalador web do fm1-base inclui uma etapa de m-bootloader (`web/m-bootloader/`).

## Recomendação do agente

**fm1-base fixado num commit, com o submódulo felucca-bsp:** licença compatível com GPL-3.0-only (sem BT/WiFi binários da JieLi); trata as duas flashes em runtime e a tela nova; fronteira mais limpa (`plat.h`) com o mesmo app C99 no aparelho, no simulador de host e no navegador; host sim compilou e passou aqui; de longe a mais mantida e com mais infraestrutura.
Cuidados: `plat.h` beta (fixar commit); `lcd_slow_newer = true`; rádios desligados ou pilhas próprias.
Dinghy = plano B (base GPL pequena e própria, mas um mantenedor e sem fronteira de API). Felucca = referência de DSP e testes de regressão.

## Conflitos com o HANDOFF (para `/paul:discuss`)

1. **Licença:** HANDOFF §4.3 admite só MIT, Apache-2.0, CC0, OFL. fm1-base/felucca-bsp são **MPL-2.0** — compatível com GPL-3.0-only, mas fora da lista. Decisão: admitir MPL-2.0 (registrar em `LICENSES/`) ou ir de Dinghy.
2. **Bloco de áudio:** fm1-base usa 256 quadros por padrão; HANDOFF §3 fala em 128 ou 256. Afeta latência e AC-03.
3. **Segundo núcleo:** HANDOFF §4 manda planejar para um; fm1-base oferece `cpu2` opcional (beta). Manter a decisão.
4. **SPI da tela:** HANDOFF §5.5.8 calcula a 12 MHz. Com flash `0xB36014` + `lcd_slow_newer`, 12 MHz; a 60 MHz o orçamento de banda seria 5× folgado. Depende da variante da unidade.

## Perguntas abertas

1. 60 MHz no SPI é seguro em todos os painéis novos, ou `lcd_slow_newer` é obrigatório? (doc do Dinghy × padrão do fm1-base)
2. `tests/run_tests.sh` do fm1-base e testes do bsp não rodados por cautela (acionam instalador e ferramentas de porta contra falsos); build WASM não verificado (sem emsdk).
3. Toolchain JieLi no WSL2 não testada (não instalada).
4. Estabilidade do `cpu2` em hardware e orçamento de CPU com bloco de 256 não verificados.
5. fm1-emu / fm1-emulator rodando imagens do fm1-base não verificado.
6. Ausência de segundo núcleo no Dinghy não confirmada.
