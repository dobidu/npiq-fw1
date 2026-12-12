# Phase Context

**Phase:** 1 — Reconhecimento e segurança (HANDOFF 00)
**Generated:** 2026-12-12
**Status:** Ready for planning

Insumos: `RESEARCH.md` (mesma pasta) e `HANDOFF.md` v0.9 (atualizado nesta discussão; mudanças na §13).

## Goals

- **Saber que aparelho temos.** Já resolvido em boa parte: unidade de Carlos lida com `fm1_unbrick.py info` em 2026-12-12 — chave 0x980F, flash **0xB36014** (UC25HQ80, tipo 0x03), tela nova (logo sob a tela); softkey por USB-MIDI funciona no firmware de fábrica.
- **Ter caminho de volta garantido antes de gravar qualquer coisa:** dump completo verificado guardado fora do repositório, pacote V15 guardado, Unbricker exercitado em leitura, Pico pronta como chave de leitura.
- **Base pronta para a fase 2:** fm1-base fixado num commit, toolchain JieLi instalada no WSL2, build do alvo do template gerando imagem (sem gravar) e host sim passando.
- **Fechar o M0** com checklist assinado por Carlos.

## Approach

Decisões de Carlos nesta discussão:

| # | Decisão |
|---|---------|
| 1 | **Base = fm1-base** (charlesvestal) + submódulo felucca-bsp, fixados num commit. **MPL-2.0 admitida** na lista de licenças (HANDOFF §4.3). `lcd_slow_newer = true` (obrigatório nesta unidade). Sem BT/WiFi binários da JieLi. Dinghy = plano B; Felucca = referência de DSP e testes. |
| 2 | **m-bootloader: reavaliar depois do M0** (HANDOFF §12.10). Nada de área de boot na fase 1. |
| 3 | **Recuperação: Unbricker primário** (loader `wl82loader.bin`, aceita 0xB36014). **Pico + Transporter só leitura** e entrada no modo download (o `write` dele recusa 0xB36014). Sem M-Flasher. Plano B MicroPython só com fiação corrigida (sem VBUS). |
| 4 | **Bloco de áudio = 256 quadros** (5,8 ms). |
| 5 | **mul64:** núcleo em `float`; toda multiplicação `int64` em `core/` num helper `noinline`; checagem `mul64_near_loads` no build do alvo com aviso = erro (HANDOFF §4.11). |
| 6 | **LEDs:** fraco = glow compartilhado, forte = aceso, respiração por dithering. Basta. |
| 7 | **HANDOFF atualizado agora** para 0.9 (feito nesta discussão). |
| 8 | **Ordem: host primeiro, depois leitura.** |

Estrutura de planos proposta (a confirmar em `/paul:plan`):

- **01-01 Base e toolchain (host, sem aparelho):** `.gitignore` para dumps/backups/imagens de firmware; instalar toolchain JieLi (`~/.jieli`) e SDK na tag (só os 3 arquivos usados); adicionar fm1-base como submódulo fixado (ou vendor) em `platform/`; `LICENSES/` com GPL-3.0 e MPL-2.0; `fm1.toml` com `lcd_slow_newer = true` e rádios desligados; build do template no host (sim) e no alvo (imagem gerada, **não gravada**); rodar a checagem `mul64_near_loads`; registrar comandos em `docs/BUILDING.md` (inglês).
- **01-02 Backup só com cabo [leitura] — executado por Carlos:** roteiro passo a passo para o Unbricker (softkey → `backup DIR` em dupla leitura → hash do cabeçalho de boot vs V15/V16 → identificar se a unidade está em V15 ou V16 via SysEx); guardar dump em dois lugares fora do repo; baixar e guardar o pacote V15 (e V16, se for o instalado). Claude escreve o roteiro e confere as saídas coladas; não executa nada contra o aparelho.
- **01-03 Chave Pico [leitura] + checklist do M0:** montagem da Pico (Transporter, `-DPICO_BOARD=pico`, VBUS desligado), ensaio `info` e `dump` comparado ao dump do Unbricker; checklist M0 preenchido; decisão de Carlos sobre o ato de abertura (exercício de escrita da AC-01).

## Constraints

- Nada é gravado no aparelho antes do M0; nenhum comando contra o FM-1 é executado por Claude. Passos [leitura] são executados por Carlos; Claude prepara roteiro e confere resultado.
- Área de boot (`0x0–0x3FFF`) intocável.
- Dumps privados: fora do git, nunca restaurar dump de outra unidade.
- `plat.h` do fm1-base é beta: commit fixado, atualização só por decisão explícita.
- Entregáveis no repositório em inglês (docs, código, commits); planejamento em português.

## Open Questions

1. **M0 exige "§3 sem [VERIFICAR]"**, mas restam dois itens: o orifício (Carlos confere com lanterna; sem impacto) e o efeito do clock na falha mul64 (só medível rodando código no aparelho, isto é, depois do M0). Proposta: o M0 aceita o segundo como pendência da fase 2 [M0]. **Resposta (2026-12-12): aceito como pendência da fase 2**; orifício conferido por Carlos (nada visível, manual sem microfone).
2. **Ato de abertura do M0 (AC-01 com escrita):** restaurar o próprio dump com o Unbricker é o teste de escrita mais seguro (não toca o boot se feito com `restore` da região de aplicação). Confirmar se é esse o ato, ou se basta o ensaio de leitura e a primeira escrita real é o primeiro firmware npiq. **Resposta (2026-12-12): ida e volta do AC-01**, uma vez, com Carlos presente: instalar `app/hello`, conferir o boot, voltar com `full-restore --image <dump próprio>` e conferir o V15.
3. **Unidade em V15 ou V16?** Se V16, o `restore` simples não serve para voltar ao oficial (precisa `full-restore`, que escreve a área de boot). Muda o roteiro de retorno ao oficial e o AC-01. **Resposta (2026-12-12): V15** (`softkey`: `FM-1_015`); retorno por `restore --verify-v15`. **Atualizado (2026-12-12, depois do dump):** firmware de fábrica ≠ pacote público (0/143 setores) → Carlos escolheu `full-restore --image <dump próprio>`.
4. **fm1-base como submódulo ou vendor?** Submódulo mantém licença e histórico limpos; vendor congela de vez. Decidir no plano 01-01.
5. **usbipd-win no WSL2** para as ferramentas de leitura, ou rodar o Unbricker no Windows nativo? (O `info` de hoje já rodou em algum lugar — registrar onde.) **Resposta (2026-12-12): Windows nativo**, via venv em `C:\Users\carlo\npiq-private`; o passo de backup precisa de PowerShell de administrador.
6. AC-01 cita "XIAO RP2040"; a chave real é Pico. Atualizar o critério. **Resposta (2026-12-12): "Pico"** (ACCEPTANCE já dizia; HANDOFF §12 corrigido).

## Additional Context

- Já confirmado pela pesquisa: clock 360 MHz (8.160 ciclos/amostra), encoders sem clique, sem entrada analógica/mic, LEDs multiplexados sem PWM, toolchain atende nesta máquina (Ubuntu 24.04, glibc 2.39).
- fm1-base tem SAFE MODE (duas quedas no boot → tela que aceita REC para o modo update) — rede de segurança extra para a fase 2 em diante.
- Emuladores de imagem real (fm1-emu, fm1-emulator) podem testar o binário do alvo antes do M0.

---

*Created by /paul:discuss, consumed by /paul:plan.*
