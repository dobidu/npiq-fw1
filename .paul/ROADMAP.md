---
description: "npiq FW-1 — milestone and phase structure"
type: Roadmap
about: "npiq FW-1"
---

# Roadmap: npiq FW-1

## Overview

Firmware autoral de quatro TRACKS para o M-VAVE FM-1 em que todo parâmetro importante é uma DEVIATION controlada da GRID — em TIME, PITCH e SIGNAL — com interface de gráfico de resíduo. Modelo de investimento com portões (HANDOFF §7): **M0** libera gravar no aparelho; **M1** libera o resto do escopo. Fases 1 e 2 rodam quase inteiras no host; tudo que toca o aparelho espera o M0.

## Correspondência de numeração

O PAUL numera fases inteiras a partir de 1 (diretórios `01-…`, inserções decimais 2.1, 2.2). O HANDOFF numera de 00 a 07. A ordem é a mesma; a fase PAUL N = fase HANDOFF N−1.

| PAUL | HANDOFF | Nome |
|------|---------|------|
| 1 | 00 | Reconhecimento e segurança |
| 2 | 01 | Esqueleto host-first |
| 3 | 02 | Relógio, sequenciador e KIT |
| 4 | 03 | FM, CLOUD e desvio de tom |
| 5 | 04 | Desvio de sinal |
| 6 | 05 | TAPE e glitch |
| 7 | 06 | Persistência, MIDI e acabamento |
| 8 | 07 | Endurecimento e 1.0 |

## Convenção de bloqueio

- **[M0]** — passo que toca o aparelho (gravar, instalar, flashar, medir ou testar no FM-1). Bloqueado até o portão M0 ser aprovado por Carlos. Nenhum comando de instalação ou gravação no FM-1 é executado antes, nem para "só testar".
- **[leitura]** — acesso só de leitura ao aparelho (`info`, `dump`), permitido antes do M0 porque é o que o M0 exige. Nenhum byte é escrito.
- Sem marca — roda no host, no simulador ou no emulador.

## Current Milestone

**v0.1 Initial Release** (v0.1.0) — fases 1 a 8, até a 1.0
Status: In progress
Phases: 1 of 8 complete

## Phases

| Phase | Name | Plans | Status | Portão | Completed |
|-------|------|-------|--------|--------|-----------|
| 1 | Reconhecimento e segurança | 3 | ✅ Complete (M0 aberto 2026-12-28) | **M0** | 2026-12-12 |
| 2 | Esqueleto host-first | 5 | ✅ Complete (02-05 no aparelho 2026-12-28) | — | 2026-12-28 |
| 3 | Relógio, sequenciador e KIT | 8 | Complete | **M1** aprovado | 2026-12-28 |
| 4 | FM, CLOUD e desvio de tom | 9 + [M0] | In progress (9/9 host; [M0]) | — | 2026-12-20 (host) |
| 5 | Desvio de sinal | 7 + [M0] | In progress (7/7 host; [M0]) | — | 2026-12-23 (host) |
| 6 | TAPE e glitch | 6 + [M0] | In progress (6/6 host; [M0]) | — | 2026-12-26 (host) |
| 7 | Persistência, MIDI e acabamento | 8 + [M0] | In progress (8/8; [M0] parte no aparelho) | — | 2026-12-28 (host) |
| 8 | Endurecimento e 1.0 | 4 (est.) | Planning | 1.0 | - |

## Gates

### M0 — libera gravar no aparelho (fim da fase 1)

Aprovado por Carlos quando: base escolhida e justificada; toolchain no WSL2; tabela da HANDOFF §3 sem [VERIFICAR]; variantes de flash e de tela da unidade identificadas; dump completo de fábrica guardado em dois lugares e verificado; pacote oficial V15 guardado; rota de restauração pelo Unbricker pronta; chave de hardware (Pico RP2040 + FM-1 Transporter, ou plano B MicroPython com fiação sem VBUS) testada em leitura; pré-condições de AC-01 cumpridas.

**Estado (2026-12-28): ABERTO por Carlos, sem a chave testada (#8), "sim".** No mesmo dia: ida e volta do AC-01 PASS (hello, full-restore com leitura de volta = dump de fábrica), npiq 07-07 instalado. Histórico — **estado (2026-12-12): fechado.** 7 de 9 critérios cumpridos (`docs/M0-CHECKLIST.md`); faltam a chave testada em leitura e, por consequência, as pré-condições de AC-01. Mudança de regra (Carlos, 2026-12-12): Carlos pode abrir o M0 sem a chave testada, assumindo o risco, em decisão própria e explícita. Ato de abertura: `docs/M0-ROUNDTRIP.md`.

### M1 — libera o resto do escopo (fim da fase 3)

Uma batida de 4 trilhas com DRAG, JITTER e RICOCHET toca no aparelho, sem falha de áudio, e Carlos julga de ouvido que o balanço está certo. Se o hardware não sustentar isso, o projeto é repensado antes de gastar em motores e efeitos (fases 4–8).

**Aprovado em 2026-12-28** (Carlos: B2–B4 de ouvido na 1.ª sessão; B1 "1min tocando sem corte" na 2.ª).

## Phase Details

### Phase 1: Reconhecimento e segurança (HANDOFF 00)

**Goal:** Saber exatamente que aparelho temos e ter caminho de volta garantido antes de gravar qualquer coisa.
**Depends on:** Nothing (first phase)
**Research:** Likely (todos os [VERIFICAR] da HANDOFF §3; escolha de base da §4.1; m-bootloader)
**Gate:** M0

**Scope:**
- Base escolhida e justificada — decidido: fm1-base + felucca-bsp (CONTEXT.md)
- Toolchain JieLi clang 4.0.1 + AC79 SDK instalada no WSL2; build de exemplo da base no host
- Tabela da HANDOFF §3 sem [VERIFICAR] (o que só se resolve no aparelho fica para leitura ou para depois do M0, registrado)
- ~~**[leitura]** Variante de flash e de tela da unidade identificadas~~ — feito em 2026-12-12 (Unbricker `info`: 0xB36014, tela nova)
- **[leitura]** Backup: dump completo do flash de fábrica, verificado, em dois lugares; presets de fábrica; pacote V15 guardado
- **[leitura]** Chave de hardware (Pico + Transporter) montada e testada em leitura (`info`, `dump`); com flash 0xB36014 ela não restaura — restauração pelo Unbricker
- **[M0]** Rota de recuperação exercida com escrita (restaurar o dump / instalar e voltar ao oficial, AC-01) — só como ato de abertura do portão, com aprovação explícita de Carlos
- m-bootloader: decidido reavaliar depois do M0

**Plans:**
- [x] 01-01: Base fm1-base fixada, toolchain, app/hello no host e no alvo (sem gravar), licenças e .gitignore — concluído 2026-12-12
- [x] 01-02: Roteiro de backup só com cabo [leitura], executado por Carlos — concluído 2026-12-12 (dump c8d3d829, V15, dois lugares; 01-02-SUMMARY.md)
- [x] 01-03: Chave Pico em leitura + checklist do M0 — fechado 2026-12-12 com o teste da Pico pendente e o M0 segurado (01-03-SUMMARY.md)

### Phase 2: Esqueleto host-first (HANDOFF 01)

**Goal:** `core/` e `host/` produzindo áudio e telas verificáveis no desktop, com orçamentos medidos.
**Depends on:** Phase 1 (base e toolchain escolhidas)
**Research:** Likely (custo por amostra no pi32v2, desenho da fonte npiq)

**Scope:**
- `core/` + `host/` renderizando WAV; golden files (AC-02, AC-03)
- Orçamento de CPU e de RAM (estimado no host; **[M0]** medição real no aparelho)
- Renderizador por banda e fonte npiq; STAGE estático no simulador com PNG de referência (AC-13, AC-14)
- Mapa físico de controles fechado no emulador
- **[M0]** Tom de teste, teclas, encoders, LEDs e tela no aparelho

**Plans:**
- [x] 02-01: `core/` C99 + `host/` renderizando WAV; golden (AC-02), independência de bloco (AC-03); core também no JieLi clang — concluído 2026-12-12 (golden d065e8d6)
- [x] 02-02: orçamentos de CPU (teto 60 % = 4 896 ciclos/quadro) e RAM estimados no host (360 MHz); `APP_STORE_MAP` do npiq — concluído 2026-12-12 (packed; sonda 206 ciclos/quadro)
- [x] 02-03: renderizador por banda, fonte npiq, STAGE estático no host com PNG (AC-13, AC-14, AC-18) — concluído 2026-12-12 (aprovado por Carlos)
- [x] 02-04: app npiq no fm1-base ligando `core/`; mapa físico de controles no simulador/emulador; checagem mul64 no ELF — concluído 2026-12-12 (pacote construído, não instalado)
- [x] 02-05 **[M0]**: tom de teste, teclas, encoders, LEDs e tela no aparelho — PASS em 2026-12-28 (npiq 07-07), achado M0-UI-01 (07-08)

### Phase 3: Relógio, sequenciador e KIT (HANDOFF 02)

**Goal:** O coração do projeto — desvio de TIME — tocando de verdade.
**Depends on:** Phase 2 (esqueleto, harness, renderizador)
**Research:** Unlikely (física do RICOCHET é interna)
**Gate:** M1

**Scope:**
- HANDOFF §5.2 completa: relógio ≥ 1/384, DRAG, JITTER, RICOCHET, polimetria, probabilidade, param-locks (AC-04 a AC-07)
- KIT sintetizado (8 instrumentos)
- STAGE e TIME vivos no simulador; modos KEYS e STEPS; trava por passo; gravação em tempo real e por passo
- **[M0]** Tudo isso no aparelho; batida de 4 trilhas para o julgamento de ouvido do M1

**Plans:**
- [x] 03-01: relógio inteiro exato (384/tempo) e sequenciador: DRAG, JITTER, polimetria, probabilidade, condições, param-locks (AC-04, AC-05, AC-07) — concluído 2026-12-12
- [x] 03-02: KIT de 8 instrumentos e RICOCHET (AC-06) — concluído 2026-12-12
- [x] 03-03: o app toca: motor com sequenciador + KIT, entrega do padrão no limite de bloco (RT-01), PLAY, knobs do STAGE editando o padrão, LANES vivas — concluído 2026-12-13 (linhas de CPU: KIT 2 640, FM 230, CLOUD 170)
- [x] 03-04: modo STEPS (entrada de passos = gravação por passo), LEDs das teclas, escolha de TRACK e tipo de passo, trava por passo (tempo e chance), vermelho só com passo segurado — concluído 2026-12-13 (core/ intocado)
- [x] 03-05: modo KEYS (fila de notas ao vivo para o render, carimbo de posição); gravação em tempo real (fora da grade = passo mais próximo + trava de tempo) — concluído 2026-12-13 (replay ≤ 2 amostras)
- [x] 03-06: tela TIME (ENV) página 1: KIT em 4 bandas (kick/snare/hats/rest), FM/CLOUD/TAPE em 4 páginas; knobs DRAG, JITTER, chance, RICOCHET do instrumento em foco (JITTER e chance por instrumento no core/) — concluído 2026-12-13
- [x] 03-07: tela TIME página 2: figura do RICOCHET com régua (grav, bounce, count, decay) — concluído 2026-12-13
- [x] 03-08 **[M0]**: no aparelho; batida de 4 trilhas para o M1 — 2026-12-28: B2–B4 PASS de ouvido; B1 confirmado na 2.ª sessão ("1min tocando sem corte"); **portão M1 aprovado** (sons das TRACKS 1–3 decididos neste plano; velocity e pressão)

### Phase 4: FM, CLOUD e desvio de tom (HANDOFF 03)

**Goal:** Desvio de PITCH completo com os motores FM e CLOUD.
**Depends on:** Phase 3 (M1 aprovado). Exceção (Carlos, 2026-12-13): trabalho de host começa antes do M1, risco aceito
**Research:** Likely (MTS SysEx). FM decidido: motor próprio de 4 operadores em C99 (Carlos, 2026-12-13)

**Scope:**
- HANDOFF §5.1 (FM, CLOUD) e §5.3: TUNING, DRIFT, glide, unísono (AC-08)
- Telas PITCH e SOUND
- Auditoria de aliasing antes de fechar a fase
- **[M0]** Custo de CPU e escuta no aparelho

**Plans:**
- [x] 04-01: núcleo de PITCH: TUNING (8 de fábrica, 4 autorais como 12-TET até Carlos definir, 8 de usuário), nota → frequência, DRIFT, glide, vibrato; demo com seno de teste — concluído 2026-12-14 (18,0 ciclos/quadro e 100 B por voz)
- [x] 04-02: voz FM de 4 operadores (8 algoritmos, feedback, envelopes no tick, poly + mono-legato), custo por voz, auditoria de aliasing — concluído 2026-12-18 (243,0 ciclos/quadro ×2 por voz; linha 230 mantida até o M0, V = 2 provisório)
- [x] 04-03: FM no motor, sequenciador e app (track 1 soa; V = 2; patches de fábrica; golden fm_beat; custo e RAM code declarados) — concluído 2026-12-18 (linha de RAM code 24 576 → 32 768; código FM do motor 142,3 a ×2)
- [x] 04-04: voz CLOUD (unísono limitado em banda, DRIFT por oscilador, SVF, envelopes lentos), custo, auditoria de aliasing; V e N no checkpoint — concluído 2026-12-19 (tabelas mip-map, SAR ≥ 74,5 dB; V = N = 2 provisório, pior caso 930,3 a ×2 com renúncia 948,0; RAM code 5 416 B para a 04-05)
- [x] 04-05: reconhecimento do fm1-emu (MIT, fora do repo): o .fwsc do npiq boota, desenha o STAGE e soa no emulador? `make emu-smoke` sem gate; só indício, nunca critério nem substituto do M0
- [x] 04-06: CLOUD no motor e no app — concluído 2026-12-19 (roteamento compartilhado com o FM; golden cloud_beat 4ce52326, antigos iguais; pool 930,3 / código 84,0 a ×2; CLOUD em XIP até o M0, RAM code 29 568 de 32 768)
- [x] 04-07: tela PITCH (LFO): desvio de PITCH por TRACK no padrão (TUNING, DRIFT, glide, vibrato, unísono), RICOCHET rise soando, 12 classes de altura com as notas vagando, página 2 figura da DRIFT
- [x] 04-08: tela SOUND (EDIT): figura do motor por TRACK, patch salvo no padrão — concluído 2026-12-19 (golden sound_beat; padrão 2 736 B; FM_GLUE_MAX 143,5, CLOUD_GLUE_MAX 89,5; RAM code 31 324 de 32 768)
- [x] 04-09: fechamento: auditoria de aliasing, MTS SysEx (bulk e single note), pendências, transição de fase — concluído 2026-12-20 (docs/ALIASING.md: todo alias restante aceito por Carlos; MTS nas tabelas de usuário 8–15, ouvidas a 0,035 cent; KIT+SEQ 3 061,5 de 3 063; RAM code 31 548 de 32 768)
- **[M0]** custo e escuta no aparelho

**Fase fechada no host em 2026-12-20** (como as fases 2 e 3: o passo [M0] fica aberto e marcado; a fase 5 pode começar no host, regra de Carlos de 2026-12-13).

### Phase 5: Desvio de sinal (HANDOFF 04)

**Goal:** Desvio de SIGNAL completo e a tela que se desgasta com o som.
**Depends on:** Phase 4
**Research:** Likely (FDN/Schroeder barato, eco com auto-oscilação controlada)

**Scope:**
- WEAR, PUMP, eco, reverb, limitador
- Tela SIGNAL; desgaste visual da interface (AC-15, AC-19)
- Auditoria de aliasing antes de fechar a fase
- **[M0]** Pior caso de CPU e tela no aparelho

**Plans** (ordem aprovada por Carlos, 2026-12-20):
- [x] 05-01: barramento de mix (bloco de sinal por TRACK no padrão: level, pan, sends eco/reverb, PUMP reservado; buses de send mono) + limitador de pico no master antes do MASTER
- [x] 05-02: WEAR (saturação → taxa → bits → wow/flutter → ruído/crepitação → compressor; macro 0–100 % e estágio isolado), aliasing medido
- [x] 05-03: eco de fita (atraso modulado, filtro no laço, realimentação > 100 % com saturação) + reverb FDN pequeno só em send
- [x] 05-04: PUMP (ducking pela chave, padrão bumbo do KIT; profundidade, release, roteável por TRACK)
- [x] 05-05: tela SIGNAL (FX): resíduo do sinal, curva e figura da PUMP, knobs de WEAR/PUMP/eco/reverb, hit manual na LAYER do FX (AC-12), tap do resíduo no core
- [x] 05-06: desgaste visual da interface + CLEAN SCREEN (AC-15, AC-19)
- [x] 05-07: fechamento: auditoria de aliasing, peak hold de 5 ms do limitador (05-01), aliasing da saturação do WEAR em drive alto (oversampling ou ADAA2, 05-02), pendências, transição
- **[M0]** pior caso de CPU e tela no aparelho

**Fase fechada no host em 2026-12-23** (como as fases 2–4: o passo [M0] fica aberto e marcado; a fase 6 começa no host). Decisões do fechamento (Carlos): saturação do WEAR (c) como está, peak hold e ADAA1 no eco mantidos, NPIQ_RAM_RAMCODE 45 568.

### Phase 6: TAPE e glitch (HANDOFF 05)

**Goal:** O "sampler" volátil e o glitch tocável.
**Depends on:** Phase 5
**Research:** Unlikely

**Scope:**
- Regravação, fatias, varispeed, reverso (TAPE ≤ 256 KiB, mono, ≥ 4 s)
- LAYER de glitch com pressão (ARP segurado)
- **[M0]** Pressão das teclas e RAM real no aparelho

**Plans** (divisão aprovada por Carlos, 2026-12-23; TAPE grava o master depois do WEAR com dub; entrada USB adiada):
- [x] 06-01: motor da TAPE: linha int16 a Fs/2 (256 KiB, 5,94 s), gravação do master depois do WEAR com dub 0–100 %, varispeed 25–200 %, reverso, apagar; TRACK 4 no mix e na PUMP; REC/SOUND no app; aliasing medido
- [x] 06-02: fatias e sequenciador (passo da TAPE dispara fatia; DRAG, JITTER, chance, RICOCHET)
- [x] 06-03: LAYER de glitch (ARP segurado): congelar, repetir 1/4–1/64, reverso, meia velocidade; pressão (fixa no simulador)
- [x] 06-04: telas da TAPE: SOUND com carretéis, régua, onda e fatias (AC-22); LANE no STAGE/TIME; pictograma TAPE gravando (AC-24)
- [x] 06-05: fechamento: auditoria de aliasing (P2, J1) e RT, mutantes do scan, demo; checkpoint 1a 2a 3a 4a (Carlos, 2026-12-26)
- [x] 06-06: punch-in/out sem degrau (R4, decisão 4a): fade de 32 amostras com cauda no disarm, decimador rodando tocando; R4 0,0576 → 0,00520, gate no alias-phase6; goldens tape_* só pela cauda — concluído 2026-12-26
- **[M0]** pressão das teclas e RAM real no aparelho

**Fase fechada no host em 2026-12-26** (como as fases 2–5: o passo [M0] fica aberto e marcado; a fase 7 começa no host). Decisões do fechamento (Carlos): P2 aceito, entrada USB na fase 7, custo da TAPE no M0, punch-in corrigido (06-06); stop/panic armado segue cortando sem fade.

### Phase 7: Persistência, MIDI e acabamento (HANDOFF 06)

**Goal:** Instrumento completo para palco e estúdio.
**Depends on:** Phase 6
**Research:** Likely (API de persistência da base; USB-MIDI OUT com microtiming)

**Scope:**
- Legendas de LAYER em tudo (AC-17), SCENES A/B com morph, SETUP, abertura
- Save/load com formato versionado (AC-11; host com driver de flash simulado nas duas variantes)
- Clock externo, MIDI OUT com microtiming (AC-20), mapa de CC em `docs/MIDI.md`
- Entrada USB na TAPE (HANDOFF §12 #4; decisão 2a da 06-05): ao lado do USB-MIDI; notas USB-MIDI entram pelo laço principal (06-05 RT-01: key_req/erase_req têm um escritor só)
- **[M0]** Escrita real em flash, USB-MIDI com o Ableton, clock USB/TRS no aparelho

**Plans** (divisão aprovada por Carlos, 2026-12-26; 8 slots de projeto; pressão das teclas = profundidade da DRIFT em todas as TRACKS; figurinha fora da 1.0):
- [x] 07-01: SCENES A/B com morph (DRAG/JITTER, PITCH em cents no FM/CLOUD, WEAR, mutes; KNOB 1 do STAGE p2; OP5/OP6; REC + OP1–OP4)
- [x] 07-02: save/load versionado (AC-11 host): padrão, SCENES, TUNINGS de usuário; versão e CRC; driver simulado nas duas variantes, corte no meio da escrita; SAVE segurado = desfazer
- [x] 07-03: MIDI USB: IN (notas, CC, Program Change, clock), OUT por TRACK com microtiming (AC-20 host), mapa em docs/MIDI.md
- [x] 07-04: clock externo (interno/USB/TRS) na banda de status; entrada USB na TAPE se a base oferecer UAC
- [x] 07-05: o painel se explica: legenda de LAYER (AC-17), ajuda no HOME, LEDs em três estados com respiração (divisão aprovada por Carlos, 2026-12-27) — fechado 2026-12-27, 07-05-SUMMARY.md
- [x] 07-06: SETUP no GLO (CLEAN SCREEN, andamento, ajustes) e abertura — fechado 2026-12-28, 07-06-SUMMARY.md
- [x] 07-07: fechamento: RT-03 corrigido, D1, revisão RT (RT-01 S2 corrigido; RT-03/RT-04 S3 → fase 8), 22 scripts / 797 mutantes, docs/ACCEPTANCE-STATUS.md, demo-phase7 — concluído 2026-12-28
- [x] 07-08: registro da 1.ª sessão no aparelho (M0 aberto, AC-01 PASS, 02-05, M1 de ouvido) e armadilhas do painel M0-UI-01..05; caminhada de navegação; roteiro DEVICE-TEST-07-08 — fechado 2026-12-28 (07-08-SUMMARY.md)
- **[M0]** escrita real em flash, USB-MIDI com o Ableton, clock USB/TRS no aparelho

**Fase fechada no host em 2026-12-28** (como as fases 2–6: o passo [M0] fica aberto e marcado; a fase 8 começa no host). Lista [M0] da fase 7: primeira escrita real nas duas variantes de flash e o travamento do erase em cauda longa; USB-MIDI com o Ableton (AC-20 ≤ 1 ms); clock USB/TRS com DAW; rota de áudio USB na TAPE; legibilidade de legendas, ajuda, SETUP e abertura, e o instante da abertura no aparelho.

### Phase 8: Endurecimento e 1.0 (HANDOFF 07)

**Goal:** 1.0 instalável, estável e reversível.
**Depends on:** Phase 7
**Research:** Unlikely

**Scope:**
- Auditoria RT (AC-10) e auditoria de aliasing finais
- Instalador; retorno ao firmware oficial documentado
- **[M0]** Teste de longa duração (AC-09, 30 min sem underrun), AC-16, AC-21, AC-01 completo no aparelho

**Plans** (divisão aprovada por Carlos, 2026-12-28):
- [ ] 08-01: build de medição: sonda de ciclos do render, metades atrasadas, bandas por quadro, passada, pilhas; leitura APP_LOG sem flash; estado de pior caso por SysEx; ferramentas Windows (leitura, log de 30 min, captura MIDI AC-20); DEVICE-TEST-08-01
- [ ] 08-02: registro da sessão de medição, fator de calibração, decisões de orçamento (linhas e renúncias), AC-09/AC-16/AC-20
- [ ] 08-03: auditorias finais RT (AC-10) e aliasing; SEL + PRESETS; RT-03/RT-04 S3
- [ ] 08-04: instalador e retorno ao oficial documentados, AC-21, AC-01 completo, 1.0

## Post-1.0 (não planejar agora)

FORM — automações lentas de minutos, SCENES encadeadas, modo generativo.

---
*Roadmap created: 2026-12-12*
*Last updated: 2026-12-28 (fase 7 fechada no host: 07-07 concluído)*
