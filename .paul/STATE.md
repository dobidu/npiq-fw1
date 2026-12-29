---
description: "npiq FW-1 — current position and accumulated context"
type: ProjectState
about: "npiq FW-1"
---

# Project State

## Project Reference

See: .paul/PROJECT.md (updated 2026-12-26)

**Core value:** Um instrumento em que o que se toca é o afastamento da grade — DRAG, JITTER, RICOCHET, TUNING, DRIFT, WEAR — medido, visível e tocável.
**Current focus:** Fase 7 (Persistência, MIDI e acabamento): 07-01 SCENES, 07-02 save/load, 07-03 MIDI USB e 07-04 clock externo + entrada USB na TAPE, 07-05 legenda/ajuda/LEDs e 07-06 SETUP + abertura fechados (6/7); 07-07 fechamento; fases 4–6 fechadas no host ([M0] abertos); 03-08 e 02-05 [M0] esperam o M0

## Current Position

Milestone: v0.1 Initial Release
Phase: 8 of 8 (Endurecimento e 1.0) — Planning (fases 2–7 fechadas; M0 aberto, M1 aprovado 2026-12-28)
Plan: 08-01 APPLY tasks 1-2 feitas, task 3 parcial (mutações 11 de 24 scripts); sessão no aparelho parcial: idle + demo lidos, W1 travou a ferramenta no PC (pausa 2026-12-28)
Status: PLAN created, ready for AUDIT/APPLY; checkpoint D1 (crash_history para medir pilhas) no início do APPLY
Last activity: 2026-12-28 — Audit of 08-01 (3 must-have, 5 strongly recommended applied; 3 deferred)

Progress:
- Milestone: [██████░░░░] 62% (fases 2–7 fechadas no host; [M0] abertos)
- Phase 2: [████████░░] 80% (02-05 [M0])
- Phase 3: [██████████] 8 de 8 (03-08 no aparelho; M1 aprovado 2026-12-28)
- Phase 4: [██████████] 9 de 9 planos de host (04-01 a 04-09); [M0] custo e escuta no aparelho
- Phase 5: [██████████] 7 de 7 planos de host (05-01 a 05-07); [M0] pior caso de CPU e tela no aparelho
- Phase 6: [██████████] 6 de 6 planos de host (06-01 a 06-06); [M0] pressão das teclas e RAM real no aparelho
- Phase 7: [██████████] 8 de 8 planos (07-01 a 07-08; 07-08 = 1.ª sessão no aparelho); [M0] flash real, USB-MIDI com Ableton, clock USB/TRS, rota de áudio USB, legibilidade

## Loop Position

Current loop state:
```
PLAN ──▶ APPLY ──▶ UNIFY
  ✓        ○        ○     [08-01 plan created, awaiting approval]
```

## Accumulated Context

### Decisions
- 2026-12-28: 08-01 D1 (Carlos): d1-a — crash_history = true no build de medição (pilhas pintadas, plat_stack_left; registro de crash na flash da plataforma 0xE2000–0xE3FFF só em crash; leitura só com fm1_remote crashes, nunca --clear) | Phase 8 | 08-01 Task 1
- 2026-12-28: Enterprise audit on 08-01-PLAN.md. Applied 3 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 8 | W em níveis 1..4, cifra do modelo por estado, comando M para o AC-20 com contagem de notas, contadores saturam, sonda ≤ 40 instr., check_perf_log, SAVE recusado em estado de medição, hashes das ferramentas
- 2026-12-28: fase 8 dividida (Carlos, recomendado): 08-01 build de medição no host + roteiro; sessão no aparelho; 08-02 registro, fator de calibração e decisões de orçamento; 08-03 auditorias finais + SEL+PRESETS; 08-04 instalador/retorno, AC-21, 1.0. Leitura pelo APP_LOG ao vivo (sem flash) | Phase 8 | 08-01
- 2026-12-28: 2.ª sessão no aparelho (pacote 07-08 fa16c89f instalado): correções 2.1–2.10 ok, navegação ok (LFO/EDIT `none` com foco KIT = previsto), bloco C ok (SETUP e save após desligar, Ableton, clock, legendas); B1 "1min tocando sem corte" → **M1 aprovado**, 03-08 fechado | Phase 3/7 | notas privadas npiq-private/m0
- 2026-12-28: M0-UI-05 (duas linhas de tempo embaixo) = canvas escrito durante o DMA do lcd_blit anterior; canvas_take() chama lcd_sync antes de desenhar (como o gfx.c do fm1-base) | Phase 7 | 07-08 Task 2
- 2026-12-28: M0-UI-02 (navegação) recomendação de Claude na ausência de Carlos ("fazendo o recomendado"): HOME e FX navegam soltos em < 600 ms (NAV_TAP_MS) sem uso; segurados mais = espiada (AC-17 mantido); páginas começam em 1; a confirmar no aparelho (DEVICE-TEST-07-08 §2.9, §4) | Phase 7 | 07-08 Task 2
- 2026-12-28: HANDOFF emendado para 0.9.2 (já estava em 0.9.1 desde 12-12; o plano dizia 0.9.1) | Phase 7 | 07-08 Task 2
- 2026-12-28: 07-08 checkpoint (Carlos, "faz o recomendado"): D1-a undo = SAVE segurado >= 1000 ms sem tecla, com sinal antes de soltar; 300-999 ms nada; D2-a EDIT_HOLD_MS 800 -> 1500, SAY_MS 1300 -> 2000; HANDOFF 5.5.3 emendado (0.9.1) | Phase 7 | 07-08 Task 2
- 2026-12-28: Enterprise audit on 07-08-PLAN.md. Applied 3 must-have, 5 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 7 | sem nome de usuário/caminhos privados no git, M1 = PASS de ouvido com B1 a confirmar (03-08 segue aberto), sinal visível do undo antes de soltar (D1-a), pacote 07-07 guardado para voltar, --info igual nos dois builds (prova por sha256), grep de ^= nos encoders, resolução de ms do simulador
- 2026-12-28: M0 aberto por Carlos sem a chave Pico testada (#8), "sim"; AC-01 PASS no aparelho (hello e full-restore, leitura de volta c8d3d829 = fábrica); npiq 07-07 instalado (FM-1_479700); 02-05 bloco A PASS (M0-UI-01); M1 de ouvido PASS, B1 a confirmar; bloco C parado (M0-UI-02..04) | Phase 7 | notas privadas npiq-private/m0 → 07-08
- 2026-12-28: 07-07 UNIFY: checkpoint aprovado (Carlos, "vamos seguir"); fase 7 fechada no host; RT-03 (07-02) corrigido no app (up_wait, retry no topo do quadro), D1 (`fail` na falha dos ajustes), revisão RT aprovada com S3: RT-01 [S2] (erase com nota MIDI segurada) e RT-02 corrigidos, RT-03/RT-04 [S3] → fase 8; 4 scripts de mutação desatualizados consertados, 22 scripts / 797 mutantes pegos; .bss +32 (linha), SRAM livre 12 352, .app_ram 46 064, imagem 285 172; docs/ACCEPTANCE-STATUS.md, make demo-phase7 | Phase 7 | 07-07-SUMMARY.md
- 2026-12-28: 07-07 PLAN: rascunho aprovado (Carlos, "aprovado"): RT-03 (a) solturas pendentes no app, D1 (a) `fail` ao falhar ajustes, SEL+PRESETS → fase 8, sem medição de aliasing nova, nenhuma linha muda (.bss ≤ 32 B); Carlos quer MVP para testar → aparelho só após M0 | Phase 7 | 07-07-PLAN.md
- 2026-12-28: 07-06 UNIFY: checkpoint aprovado e linha de .bss da 07-06 = 48 B (Carlos, "(a)": vão +48, símbolos +29, resto alinhamento; reserva 8 192 com 4 192 de folga); 7 ACs pass; desvios: abertura desligada no simulador, GLO no lugar de MASTER na ajuda, `ext` enquanto lidera, versão em strings.h, BPM inteiro na coluna, midi religado sem FA, emu-smoke a 3,5 s, sem marca de não salvo; adiados: aviso de falha de gravação, legibilidade e tempo da abertura no aparelho [M0], RT do ramo midi off no app_render → 07-07 | Phase 7 | 07-06-SUMMARY.md
- 2026-12-28: 07-06 APPLY Tasks 1–3: SETUP no GLO (5 linhas, cursor, OCT−/GLO volta à tela e página), bits em rsv[0] (load mantém SET_BITS), gravação parada e assentada + nova tentativa após falha; andamento STAGE p2 KNOB 2 (1 BPM, 0,1 com SEL, gesto de undo, recusado sob clock externo com `ext`; knob = comando amostra a amostra); clock int (perda), midi off (offs e Stop antes); abertura bidu→npiq, fm-1→fw-1 (t por passada, tecla pula mascarada); goldens em 4 grupos; mutantes 31/31; .app_ram 46 064; SRAM livre 12 384: vão .bss +48 B (símbolos +29) > linha 32 → Carlos; desvios: abertura desligada no simulador (`opening 1`), GLO no lugar de MASTER na ajuda, `ext` enquanto o clock lidera, versão em strings.h, coluna do knob em BPM inteiro, midi religado tocando segue sem FA, emu-smoke 1,5 s depois (abertura) | Phase 7 | 07-06-EVIDENCE.md
- 2026-12-28: Enterprise audit on 07-06-PLAN.md. Applied 5 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 7 | settings_load mantém rsv[0] & SET_BITS (hoje zera), midi off manda offs antes, clock int = caminho de perda, i não é simétrico (último passo = rot180 exato, depois npiq plano), t travado por passada de tela, goldens movidos em 4 grupos com REASON, tempo_set(from_panel) abre gesto e comando bpm inalterado
- 2026-12-27 (Carlos, decisões 07-06: todas (a), "aceito todas as recomendadas"): andamento no STAGE p2 KNOB 2 (1 BPM, 0,1 com SEL; recusado com clock externo); SETUP = clean, tempo, clock auto/int, midi on/off, about; linha por banda, SELECT cursor, KNOB 1/OCT+ muda na hora, OCT−/GLO sai e grava; w = rot180 m (goldens com w/m movem com REASON); abertura bidu→npiq, fm-1→fw-1, ~2 s, pulável | Phase 7 | 07-06-PLAN.md
- 2026-12-27: 07-05 UNIFY: checkpoint aprovado (Carlos, "aprovado"); 6 ACs pass; legenda de LAYER e ajuda no HOME por overlay de blocos (gate único), luzes REC/SEL = tabela, respiração 4 s, SAVE 1 Hz; desvios aceitos (giro esconde legenda, preset fora da SEL, HOME na soltura, log no stdout); adiados: RT-03 → 07-07, legibilidade/respiração no aparelho [M0], SEL+PRESETS | Phase 7 | 07-05-SUMMARY.md
- 2026-12-27: 07-05 APPLY Tasks 1–3: overlay de blocos (gate único em ui_stage_band, nunca gasto nem vermelho), tabelas layers.c (8 estados), legenda aos 300 ms, ajuda no HOME (tap na soltura), LEDs de REC/SEL = lista, respiração 800–3 200 ns/4 s (plat_dim_ns só na troca), SAVE pendente 1 Hz; self-check 697/0, mutantes 38/38, check_leds + 2 negativos; 18 goldens novos, antigos idênticos; .app_ram 46 064, SRAM livre 12 432 (−32 B); desvios: giro esconde a legenda, preset fora da SEL, 4 goldens extras, HOME na soltura, log de LED no stdout | Phase 7 | 07-05-EVIDENCE.md
- 2026-12-27: Enterprise audit on 07-05-PLAN.md. Applied 4 must-have, 4 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 7 | tabelas layers.c na Task 1 (ordem), redesenho pelo modelo atual com gate único em ui_stage_band, regra de 1 Hz isenta quadro de entrada/batida (+2.º negativo), predicados nomeados no self-check, plat_dim_ns só na troca, .bss ≤ 64 B, largura ≤ 58 px, bordas HOME/LAYER
- 2026-12-27 (Carlos, "aceito"): fase 7 redividida: 07-05 legenda de LAYER + ajuda no HOME + LEDs; 07-06 SETUP + abertura; 07-07 fechamento. Decisões 07-05 todas (a): legenda em grade de blocos 4×4 (tecla/ação, branco e cinza); legenda segue subestado (SAVE+REC copy, REC KEYS/STEPS), LEDs de REC/SEL = lista; ajuda com o mesmo renderizador (bandas, encoders, MASTER); camada fraca respira por plat_dim_ns (4 s, 800–3 200 ns); SAVE pendente 1 Hz; RT-03 → 07-07 | Phase 7 | 07-05-PLAN.md
- 2026-12-27: 07-04 UNIFY: checkpoint aprovado (Carlos, "aprovado"); 10 ACs pass (AC-4 com limite: SPP via TRS não seguido, fm1-base intocado); clock externo USB/TRS seguido (pior 0,755 ms em 64 compassos), start em frame/tick, TAPE grava o áudio USB, monitor segue o bloco; orçamento a1 (UNALLOCATED 0, reserva 8,2 %); adiados: SPP via TRS (decisão de Carlos sobre fm1-base), D e rota no aparelho [M0], RT-01 S3 → 07-06 | Phase 7 | 07-04-SUMMARY.md
- 2026-12-26: Enterprise audit on 07-02-PLAN.md: 7 must-have (formato congelado por versão + impressão do layout + project_v1.bin; bytes determinísticos; índices seguros com render ASan; load limpa edições pendentes; tap/hold 300 ms; nada grava tocando, save pendente único; slots travados) + 3 recomendados aplicados; 4 adiados. Veredito: condicionalmente aceitável → pronto para APPLY | Phase 7 | 07-02-AUDIT.md
- 2026-12-26 (Carlos, rascunho 07-02: "aceito as recomendações"): todas (a): projeto = padrão + SCENES + morph + andamento, TUNINGs globais em OBJ_TUNING; SAVE + REC + tecla branca copia; undo = snapshot em RAM (~2,9 KB), redo; SAVE tocando espera STOP (LED pisca); load tocando na hora; projetos só leitura no companion | Phase 7 | 07-02-PLAN.md
- 2026-12-27: 07-04 APPLY Tasks 1–3: start no frame/tick (npiq_render_start_at, restart_at), fonte TAPE bus|usb; follower por reta de mínimos quadrados (DLL rejeitado) + lock P, 64 compassos pior 0,755 ms; monitor segue o bloco (achado AC-8: queda/silêncio na troca de rota, corrigido, usbroute.txt); SPP via TRS não chega (fm1-base descarta system common; fm1-base intocado); STOP de custo: NPIQ_CYC_SEQ 240 → 248 (6 não alocados + 2 da reserva 405, piso 8,2 %, Carlos a1); mutantes start 31/31, tape 133/133, clockin 61; .app_ram 46 064; SRAM livre 12 464 | Phase 7 | 07-04-EVIDENCE.md
- 2026-12-27: Enterprise audit on 07-04-PLAN.md. Applied 6 must-have, 7 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 7 | ECHO sync não oscila com o lock (±4 % só adquirindo, ±0,5 % travado, zona morta 0,25 ms), bpm100 sem divisão 64-bit, pulso 0 = 1.º F8 após FA, verdade de tempo no relógio de amostra simulado (±100 ppm), ponteiro USB vive um render, troca de rota em dois passos
- 2026-12-27 (Carlos, decisões 07-04: todas (a), "sim"): lock de tempo+fase no app (±4 %); start em stamp+D (D = 3 blocos, [M0]); F8 perdido = freewheel + lost; STOP sempre para, PLAY ignorado com F8; SPP posiciona, FB parte do SPP; fonte TAPE bus|usb no SOUND p2 KNOB 1, mono, monitor pela TRACK 4; TAPE 256 → 248 KiB (NPIQ_TAPE_LEN 126 976, NPIQ_RAM_TAPE muda) | Phase 7 | 07-04-PLAN.md
- 2026-12-27: 07-03 UNIFY: checkpoint aprovado (Carlos, "aprovado"); 11 ACs pass; adiados SPP/Continue, BLE out, [M0] AC-20 no aparelho e L final, clock de entrada → 07-04 | Phase 7 | 07-03-SUMMARY.md
- 2026-12-26 (Carlos, "(a)"): SRAM 96 B abaixo da folga de 8 192 → tap com frame 16 bits e 24 entradas (6 B cada): livre 8 208; (b) anel 32 / (c) pool_spare 7 680 não tomadas | Phase 7 | docs/BUDGETS.md "Plan 07-03"
- 2026-12-26: 07-03 APPLY Tasks 1–2: tap no render (goldens iguais em todo split), midi.c (linha linear, anel SPSC 64, off antes de on, FIFO de offs curtos), app (tick 4 pacotes, in/CC/PC, CC out, FA/FC, AC-9); test_midi_tap 1,1 M, test_midi 250, midi.txt; mutantes 56/56; custo MIDI 147,8 + 211,7 de 407 da reserva; tick 0,67 µs; .app_ram 45 852; RT aprovado | Phase 7 | 07-03-EVIDENCE.md
- 2026-12-26: Enterprise audit on 07-03-PLAN.md. Applied 7 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 7 | linha de tempo linear (re-lock > 2 ms), índice publicado depois dos due, offs nunca perdidos (reserva), off antes de on na mesma nota, sem ouvinte/replug, só USB+TRS, off de MIDI-in retentado, clock carimbado pelo render
- 2026-12-26 (Carlos, decisões 07-03: todas (a)): TRACK 1–4 = canais 1–4, KIT em notas fixas; saída agendada no app_tick_fast por plat_midi_rt com L = 2 blocos; notas sequenciadas + painel saem, MIDI-in não ecoa, CC de edições, clock/Start/Stop; clock de entrada → 07-04; notas de entrada tocam e gravam como teclas; PC 0–7 → slots; mapa de CC fixo (20–23, 102–117, 14, 15, 123) | Phase 7 | 07-03-PLAN.md
- 2026-12-26: 07-02 UNIFY: projetos versionados em 8 slots (padrão, SCENES, morph, tempo; formato v1, palavra de layout 0x1993CD7B, project_v1.bin congelado); sanitize de todo índice/contagem; corte a cada micro-operação nas duas flashes (fm1-base plat_file_* real sobre modelo NOR) = antigo ou novo; SAVE / LAYER SAVE / desfazer; TUNINGs no OBJ_TUNING; nada grava tocando (500 ms quieto, 1 apagamento/frame, slot 2 s depois: RT-01); undo reusa boot_pat (SRAM livre 9 520); mutantes 76/76; goldens de áudio idênticos | Phase 7 | 07-02-SUMMARY.md
- 2026-12-26 (Carlos, checkpoint 07-02: "aprovado"): EVIDENCE, PNGs save-*.png e docs/PROJECT-FORMAT.md como o formato que a 1.0 congela | Phase 7 | 07-02-EVIDENCE.md
- 2026-12-26 (Carlos, decisões 07-02: todas (a)): projeto = padrão + SCENES + morph + tempo; LAYER SAVE; um undo em RAM; save espera STOP; carga na hora; companion só leitura | Phase 7 | 07-02-PLAN.md
- 2026-12-26: 07-01 UNIFY: SCENES A/B com morph (8 ACs pass); mute pela rampa do mix, cents no evento da nota + deslocamento no npiq_pmod_set (tick inalterado; pool FM 848,6 = renúncia); SCENES no app como fonte de verdade, aplicadas por último no handover + clamp de DRAG (M3–M5); STAGE p2 morph, OP5/OP6, REC+OP1–OP4; scene_beat fb34ee15, UI +2 cenas; mutantes 35/35 + 14 scripts 100 %; RT aprovado com S3 | Phase 7 | 07-01-SUMMARY.md
- 2026-12-26 (Carlos, checkpoint 07-01: "aprovado"): scene_beat, PNGs (stage2-morph, stage-scenes) e o morph com sinal como o JITTER aprovados | Phase 7 | 07-01-EVIDENCE.md
- 2026-12-26 (Carlos, parada M1 da 07-01: "sim", opção A): NPIQ_RAM_RAMCODE 45 568 → 46 080 (+512); .app_ram 45 784, sobram 296 B; NPIQ_RAM_FREE 5 120 | Phase 7 | core/budget.h, docs/BUDGETS.md
- 2026-12-26: Enterprise audit on 07-01-PLAN.md: 6 must-have, 4 strongly-recommended applied, 4 deferred. Verdict: conditionally acceptable → ready | Phase 7 | 07-01-AUDIT.md
- 2026-12-26: Fase 7 dividida em 07-01 SCENES, 07-02 save/load, 07-03 MIDI USB, 07-04 clock externo + entrada USB na TAPE, 07-05 acabamento, 07-06 fechamento; 8 slots; pressão = profundidade da DRIFT em todas (HANDOFF §12 #7); figurinha fora da 1.0 (§12 #9) | Phase 7 | Carlos, "aprovado"
- 2026-12-26: 07-01: SCENE = DRAG/JITTER por TRACK e instrumento do KIT, PITCH em cents (FM/CLOUD), WEAR, mutes; morph no KNOB 1 do STAGE p2; mute = REC + OP1–OP4 (sequencia e dispara PUMP); mutes trocam a 50 %; B = A no boot | Phase 7 | 07-01-PLAN.md
- 2026-12-26: 06-06 UNIFY: punch-in/out sem degrau (8 ACs pass); fade de 32 com cauda, decimador primado; R4 0,0576 → 0,00520 (saída 0,00128), gate; 3 goldens só pela cauda (4615–4643); custo TAPE 1 199,9 estático (+52,7, render ×2 216 %, M0 decide); SRAM livre 10 192; mutantes 458/458; desvios: faixa da previsão em 2 de 3 goldens, cauda no restart (wasp), mutante da costura | Phase 6 | 06-06-SUMMARY.md; fase 6 fechada no host
- 2026-12-26 (Carlos, checkpoint 06-06: "1) sim; 2) faz como você recomenda."): goldens novos tape_beat c88473b1, tape_slices 81ce2726, tape_glitch 0bad5489 aprovados; stop/panic armado segue cortando sem fade (degrau 0,0797 reportado, sem plano) | Phase 6 | 06-06-EVIDENCE.md
- 2026-12-26: Enterprise audit on 06-06-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 6 | cauda como contador com rec = IDLE (enum intocado, app/ lê rec); play planeja 32 escritas, rec deriva pw nas mesmas amostras; costura com 1 + pw(dub−1); test_punch com modelo de referência ≤ 1 LSB (o limite sozinho não mata fade 32→8); transições FIRST/WAIT/re-arm/erase/panic/stop; blocos 1–4096; degrau de stop/panic armado medido e levado ao checkpoint; WAVs "antes" e sizeof/.bss no EVIDENCE
- 2026-12-26 (Carlos, rascunho 06-06): "aprovado": fade de punch pw 0→1/1→0 em NPIQ_TAPE_RAMP (32) no arm do meio do laço e no disarm (cauda = mesma escrita, só o peso cai); decimador roda sempre que a TAPE toca; pw = 1 escreve pela expressão antiga (bit a bit); previsão de golden: só tape_beat, tape_slices, tape_glitch | Phase 6 | 06-06-PLAN.md
- 2026-12-26: 06-05 UNIFY: fechamento das auditorias da fase 6 (6 ACs pass); P2 acima como T2 (aceito), J1 173 saltos no limite, RT aprovado com S3 (RT-01 para a fase 7), mutantes 449/449, demo-phase6; R4 achado → 06-06 | Phase 6 | 06-05-SUMMARY.md
- 2026-12-26 (Carlos, checkpoint 06-05: "todas as recomendadas"): 1a P2 aceito (imagens do T2, mesmo nível em qualquer velocidade); 2a entrada USB da TAPE na fase 7, junto do USB-MIDI; 3a custo da TAPE decidido no M0; 4a R4 (punch-in mid-loop grava degrau 0,058) corrigido no plano 06-06 antes de fechar a fase 6 | Phase 6 | 06-05-EVIDENCE.md; a transição da fase 6 passa para depois da 06-06
- 2026-12-25: Enterprise audit on 06-05-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 6 | J1 só pelo limite da 2.ª diferença (SAR não se aplica a salto), P2 pela palavra glitch_req e npiq_tape_begin medido depois do glide, 1b com previsão de golden e 3b vira 06-06, RT com o modelo de um núcleo e cada intercalação das leituras da UI; P2 com rev+half, J1 sob overdub, flag de demo com goldens conferidos, decisões em EVIDENCE/STATE/PROJECT/ROADMAP
- 2026-12-25 (Carlos, rascunho 06-05): "aprovado": fechamento da fase 6 com aliasing P2 (meia velocidade sob TAPE lenta) e J1 (saltos de fatia e janela), RT da TAPE inteira e do lado da UI, mutantes do scan, words.tsv, demo da fase; checkpoint com 3 decisões (recomendação 1a aceitar P2, 2a entrada USB na fase 7, 3a custo decidido no M0) | Phase 6 | 06-05-PLAN.md
- 2026-12-25: 06-04 UNIFY: telas da TAPE concluídas (6 ACs pass); checkpoint aprovado (Carlos: "1) sim; 2) ok; 3) tudo certo": layout da SOUND, densidade do pontilhado e cores do carretel como construídos); diferido: mutantes do scan, custo de UI no aparelho [M0], words.tsv | Phase 6 | 06-04-SUMMARY.md
- 2026-12-25: 06-04 APPLY: 6 ACs satisfeitos no host; 4 cenas novas de UI (ui.sha256 só +4 linhas, 30 antigas e todos os goldens de áudio bit a bit); --status-sweep 9 216 estados, --knob-step 1 px por unidade; SRAM livre 10 224 (−320, alvo ≤ 600); .app_ram 45 464 igual; zero do live_stage_init em flash; custo igual à 06-03; desvios: cenas usam a demo da TAPE, bug de "set" no live_tape_fill achado pelo teste, cast volatile removido (regra do app-device), método do AC-18 | Phase 6 | 06-04-EVIDENCE.md
- 2026-12-25: Enterprise audit on 06-04-PLAN.md. Applied 5 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 6 | tape_rec 1 continua vermelho (rec.png igual), 2 = armado branco; AC-24 por tabela de caixas fixas; carretel com um raio marcado a ½ volta/s (sem wagon-wheel a 200 %); leituras volatile da linha; test_tape_scan/test_tape_fill em test_live; .bss por símbolo; LANE marca a cabeça que soa; primeira passada = estado vazio + carretel vermelho
- 2026-12-25 (Carlos, rascunho 06-04): "sim" às recomendações: A (a) onda da LANE no eixo dos passos (laço = comprimento da TRACK 4; cabeça onde está, afastada do cursor em varispeed/glitch); B carretéis com raios pela posição da cabeça, fita por pos/len, régua de speed 25–200 % a 1 px por %, seta fwd/rev, barras dub/input 1 px por %; C bandas 3–4 da SOUND: onda do laço, 8 fatias, cabeças, janela do glitch e palavra do modo (freeze, repeat, rev, half); D pictograma cinza/branco armado/vermelho gravando; E onda pontilhada atrás dos pontos; F página 2 da SOUND da TAPE fora | Phase 6 | 06-04-PLAN.md
- 2026-12-25: 06-03 UNIFY: LAYER de glitch concluído (5 ACs pass); 5 desvios (costura do laço de teste, expectativas de teste, clamp da janela em len, exclusividade de LAYER entre ARP e FX/REC/SEL, laço fixo no --tape-glitch); RT-01 S3 (modo 3 = repeat) corrigido; janela do tempo em 32 bits (sem __udivdi3); tape_glitch aac30ed1; TAPE 1 147,2 ×2, render ×2 9 643,1; .app_ram 45 464 igual; mutantes 433/433 | Phase 6 | 06-03-SUMMARY.md
- 2026-12-25 (Carlos, checkpoint 06-03): "aprovado, pode seguir": demo tape_glitch aprovado; meia velocidade com TAPE abaixo de 50 % aceita como ouvida (sem T2 a); queda de até 26 ms em freeze + overdub fora de 100 % aceita; custo registrado para o M0; um LAYER por vez como feito confirmado | Phase 6 | 06-03-EVIDENCE.md
- 2026-12-25: Enterprise audit on 06-03-PLAN.md. Applied 6 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 6 | ganho próprio por cabeça (nível do glitch vs sg do fluxo, G1), início do laço e fatias movem o fluxo em silêncio durante o gesto (G2), janelas/zona na cabeça que soa (G3), parar/apagar/panic encerram o gesto (G4), velocidade por amostra com glide e direção (G5), campos da palavra (G6); trocas do golden em quadros pares, um LAYER por vez, glitch_win conferido, queda sob a cabeça de gravação medida
- 2026-12-25 (Carlos, rascunho 06-03): "sim" às recomendações: gestos só na reprodução da TAPE (1a); cabeça de glitch, fluxo segue andando e a soltura volta a ele (2a); ARP + brancas 1 freeze, 2–6 repeat 1/4–1/64, 7 reverso, 8 meia velocidade, pretas nada, freeze/repeat último vence, rev/half somam; repeat sem quantizar; freeze janela de 1 024 meias-amostras (46 ms); pressão = intensidade, fixa em 127 (APP_TOUCH no [M0]); TAPE armada segue gravando o gesto (7a) | Phase 6 | 06-03-PLAN.md
- 2026-12-25: 06-02 UNIFY: fatias da TAPE concluídas (4 ACs pass); 6 desvios (rota da tecla por key_req em npiq_tape_begin, teclas brancas, nota 60 do boot, termo FIRST redundante, harness eng(), slice_late conta esperas); tape_slices 32d9d299; TAPE 1 022,4 ×2, render ×2 9 518,2; .app_ram 45 464 (sobram 104 B) | Phase 6 | 06-02-SUMMARY.md
- 2026-12-24 (Carlos, checkpoint 06-02): "1) aprovada; 2) aceitável; 3) a; 4) ok; 5) ok": demo tape_slices aprovado; A7 (passo 0 fora da grade = dois saltos) aceito; M6 (a) TRACK 4 do boot sem passos (npiq_pattern_tape_clear); M5 mantido (REC com foco TAPE arma só a TAPE); teclas brancas e rota da tecla confirmadas | Phase 6 | 06-02-EVIDENCE.md
- 2026-12-24: Enterprise audit on 06-02-PLAN.md. Applied 6 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 6 | evento no 1.º meio-sample ≥ frame (paridade do chunk), salto durante crossfade espera (slice_late), fatia sob a cabeça de gravação vai a w + HEAD (slice_near), skips contados no retorno quieto, gravação em tempo real da TAPE só com notas armadas (pergunta no checkpoint), passos da TRACK 4 do boot picotam o laço do app (decisão no checkpoint)
- 2026-12-24 (Carlos, rascunho 06-02): "aceito as recomendações": N = 8 fatias iguais fixas; evento pula a cabeça de leitura para a fatia e segue tocando (chopper); velocity = ganho; rise do RICOCHET não usado (06-03 pode) | Phase 6 | 06-02-PLAN.md
- 2026-12-24: 06-01 UNIFY: motor da TAPE concluído (5 ACs pass); 12 desvios aprovados (zona em duas corridas, peso da costura, primeira passada até o fim da linha, MIN_LEN 512, três chamadas por render, 3 funções em XIP, NOINLINE, folga do motor no host, mutante equivalente, hot bus a +6 dB); T1 aplicado; tape_beat 206757f0 | Phase 6 | 06-01-SUMMARY.md
- 2026-12-24 (Carlos, checkpoint 06-01): "ouvi a demo, aceito as recomendações, pode seguir": custo TAPE 851,5 ×2 contra 100 registrado para o M0 (render ×2 9 347,3, 208 %); T1 (a) cabeça de leitura para frente no inteiro 3 (leitura plana a 100 %, deriva 22 µs mais cedo por passada); aliasing T2–T5 aceitos; desvios 1–12, margens de RAM e as 3 funções em XIP aprovados; nenhuma linha muda | Phase 6 | 06-01-EVIDENCE.md
- 2026-12-23: Enterprise audit on 06-01-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 6 | leitura adiantada D (sem laço curto no overdub), head gap G (independência de bloco gravando), len = gravado (sem resto velho após apagar), relógio do laço pelo início do TRACK 4 (seq), pitch_set recusa a TAPE, clamp na grade
- 2026-12-23 (Carlos): fase 6 em 5 planos: 06-01 motor da TAPE, 06-02 fatias + sequenciador, 06-03 LAYER de glitch, 06-04 telas da TAPE, 06-05 fechamento; TAPE grava o master depois do WEAR e antes do limitador, incluindo a própria TAPE, com regravação (dub) 0–100 % (a); só o master na 1.0 por ora, entrada USB adiada (HANDOFF §12 #4) | Phase 6 | 06-01-PLAN.md
- 2026-12-23 (Carlos, checkpoint 05-07): "pode seguir com suas recomendações": WEAR saturação (c) como está; peak hold mantido (casos de 1 kHz aceitos); ADAA1 no laço do eco mantido (repetições mais escuras aceitas, sem mudar o tom); D2 mantido; NPIQ_RAM_RAMCODE 45 056 → 45 568 (NPIQ_RAM_FREE 6 144 → 5 632); plano não dividido | Phase 5 | 05-07-EVIDENCE.md
- 2026-12-23T11:20: Enterprise audit on 05-07-PLAN.md. Applied 5 must-have, 7 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | ADAA1 do eco é filtro no laço (≈ −2,4 dB por repetição a 5 kHz: medido e decidido por Carlos), ADAA2 modelado em float32, pente do crossfade de (a) e clique de entrada de (b) medidos, previsão de goldens com --no-limiter, um commit por mudança (revert se rejeitada), custo/RAM do D2
- 2026-12-23 (Carlos, rascunho 05-07): "aprovado": um plano só; peak hold de 5 ms no limitador; ADAA1 na saturação do laço do eco (meia amostra devolvida no atraso); WEAR em drive alto medido em três opções (a) ADAA2, (b) 2× na saturação, (c) aceitar, decisão no checkpoint; D2 = quadro de pico |worn − clean| por grupo no tap (scratch no npiq_scope); auditoria de aliasing da fase em docs/ALIASING.md; transição no UNIFY | Phase 5 | 05-07-PLAN.md
- 2026-12-23: 05-06 UNIFY: desgaste visual + CLEAN SCREEN concluídos (5 ACs pass); 9 desvios (varredura no ui_render, UI_WEAR_RECTS 20, API note+frame do medidor, passada em camada + escrita reversa, otimização com pixels iguais, formas do AC-18 a ≥ 66 não asseridas, sondas extras, PITCH com foco FM, flash_max 0 relatado); custo da UI e proxy do estrobo para o M0 | Phase 5 | 05-06-SUMMARY.md
- 2026-12-23 (Carlos, checkpoint 05-06): "sim" sem ajustes: estágios de força como estão; parceiros do fantasma KIT ↔ FM, CLOUD ↔ TAPE; marcas na cor da TRACK (cursor, contorno do algoritmo FM, envelopes, barras de DRIFT) desgastam, sem área protegida; flash_max 0 em todas as telas aceito (medidor provado pelos testes unitários); custo ~432 ciclos/quadro sustentado e ~1 619 no pior quadro registrado para o M0; .bss +608 B; UI_WEAR_RECTS 20; AC-18 em WEAR ≥ 66 coberto pela CLEAN SCREEN | Phase 5 | 05-06-EVIDENCE.md
- 2026-12-22T15:30: Enterprise audit performed on .paul/phases/05-desvio-de-sinal/05-06-PLAN.md. Applied 5 must-have, 6 strongly-recommended upgrades. Deferred 3. Verdict: conditionally acceptable | Phase 5 | Plan strengthened for enterprise standards
- 2026-12-22 (Carlos, rascunho 05-06): "sim" com as recomendações: passada de desgaste sobre as bandas 1–4 já desenhadas (pixels GRID/TEXT/RED e caixas de texto protegidos); fantasma no par da paleta KIT ↔ FM, CLOUD ↔ TAPE (sem vermelho); CLEAN SCREEN = flag do app + comando do host, item do SETUP na fase 7; todas as telas (dado das bandas 1–4); D2 fica para a 05-07; medidor + guarda de estrobo | Phase 5 | 05-06-PLAN.md
- 2026-12-22: 05-05 UNIFY: tela SIGNAL concluída (5 ACs pass); 8 correções automáticas (API do scope com npiq_scope do app, seed/mode nos buracos de alinhamento, guarda de NaN, saturação no padrão do eco, live_signal com os blocos, atk/rel, snap+keep, 25 mutantes); D2 (decimação min/max) adiado | Phase 5 | 05-05-SUMMARY.md
- 2026-12-22 (Carlos, checkpoint 05-05): "aprovo" as decisões 1–6 como apresentadas: legibilidade, layout dos knobs, ALGORITHM = macro WEAR do master, FX segurado + tecla branca 1 = hit do PUMP, RAM (motor 24 456, .app_ram 44 928 de 45 056, anéis 1 036 B do NPIQ_RAM_FREE, bus_chunk no ram_code_allow); salto do resíduo na entrada do wow mantido como DEVIATION honesto (opção a); resíduo na cor da TRACK em foco | Phase 5 | 05-05-EVIDENCE.md
- 2026-12-21: 05-05 APPLY Tasks 1–3: scope tap (limpo antes do WEAR, gasto após o limitador, DECIM 4, só com SIGNAL p1), tela SIGNAL p1/p2, FX LAYER, ALGORITHM = WEAR do master; goldens e 18 cenas iguais, 6 cenas novas; test_scope 73, mutantes scope 25/25 e antigos todos; SCOPE 23,9 ×2; RT aprovado com S3; emu-smoke pass | Phase 5 | 05-05-EVIDENCE.md
- 2026-12-21: Enterprise audit on 05-05-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | fase da dizimação carregada (motor sem contador de quadros), cópia do anel à prova de rasgo (≤ 64 entradas), FX segurado não liga passo em STEPS, tap só com a página 1 do SIGNAL aberta (scope_on), RMS do resíduo × WEAR (wow atrasa 48 quadros), bandas 0/5 sem fome, scripts antigos com ALGORITHM, régua de sync, regra de parada do .app_ram
- 2026-12-21 (Carlos, rascunho 05-05): "aprovado": fase 5 em 7 planos (05-05 tela SIGNAL + tap do resíduo + hit manual; 05-06 desgaste visual + CLEAN SCREEN, AC-15/AC-19; 05-07 fechamento); bloco FX no SEL LAYER (eco na página 1, reverb + chave da PUMP na página 2); resíduo = entrada do WEAR vs saída do limitador | Phase 5 | 05-05-PLAN.md
- 2026-12-21: 05-04 UNIFY: PUMP concluído (5 ACs pass); 8 correções automáticas (máscara na pilha, tabelas geradas, uma divisão por evento-chave, estado compactado, init/UI fora do HOT, no máx. 2 TRACKS abaixadas no custo, tour mais alto, sem libm no render); pump_beat a77518bb | Phase 5 | 05-04-SUMMARY.md
- 2026-12-21 (Carlos, checkpoint 05-04): demo ouvido, tudo ok; RAM opção b: pump_take, npiq_pump_set/targets/hit e leituras de tabela em XIP, npiq_render no ram_code_allow (.app_ram 45 516 → 44 872 de 45 056, nenhuma linha muda); custo opção a: PUMP 453,1 ×2 contra 30 registrado para o M0 (render inteiro 7 939,5 contra 4 496); buffer de envelope por pedaço não adotado | Phase 5 | docs/BUDGETS.md, 05-04-EVIDENCE.md
- 2026-12-21: 05-04 APPLY Tasks 1–2: core/pump (envelope por evento-chave, máscara de 256 bits na pilha do bus_chunk, tabelas geradas), regra da TRACK da chave (tecla do KIT nunca abaixa o KIT; no máx. 2 TRACKS), golden pump_beat a77518bb (antigos e 18 cenas iguais), test_pump 277, mutantes PUMP 35/35 e antigos todos; alias pior −87,5 dBFS; motor 24 452 (sobram 124); RT aprovado com S2/S3; emu-smoke pass | Phase 5 | 05-04-EVIDENCE.md
- 2026-12-21: Enterprise audit on 05-04-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | evento-chave definido (vel > 0, quiques contam, chave mutada ainda dispara), máscara de 256 bits por pedaço no lugar do teto de 8 gatilhos (teto dependia da divisão), envelope zerado enquanto pulado, piso do release em 14 τ, passo do ataque na amostra n0, RAM code só no laço, hit manual fora dos testes de divisão, estado ≤ 128 B
- 2026-12-21 (Carlos): rascunho da 05-04 aprovado: PUMP por evento-chave (bumbo por padrão; FM/CLOUD; hit manual), ataque/hold/release, quantidade por TRACK no byte signal[].pump, ducking antes do mix (sends caem, retornos não), TRACK da chave não é abaixada, bloco PUMP 8 B (padrão 2 792) | Phase 5 | 05-04-PLAN.md
- 2026-12-21: 05-03 UNIFY: eco + reverb nos sends concluídos (5 ACs pass); 9 correções automáticas (teto 0,8, snap do glide, arredondamento do reverb, T60 por ruído interrompido, LSB 2^-14, limpeza por tick, fase do wow, alias com seno contínuo, mutantes reforçados); ADAA1 do laço do eco adiado para 05-06 | Phase 5 | 05-03-SUMMARY.md
- 2026-12-21 (Carlos, checkpoint 05-03): "aprovado" com as recomendações: demo ouvido, ordem mix → retornos → WEAR → limitador mantida; custo ECHO 378,4 / REVERB 580,7 registrado para o M0 (nenhuma linha de ciclos muda); NPIQ_RAM_RAMCODE 40 960 → 45 056 (NPIQ_RAM_FREE 10 240 → 6 144); alias do soft clip do laço aceito, ADAA1 na 05-06 | Phase 5 | docs/BUDGETS.md "Decision"
- 2026-12-21: 05-03 APPLY Tasks 2–3: reverb (arredonda acima de 16 passos; T60 ±3 % de 0,3 a 8 s), golden fx_beat c14492f1, mutantes FX 35/35 e antigos todos; custo ECHO 378,4 vs 120, REVERB 580,7 vs 140 (conversores = metade); .app_ram 43 124 > 40 960; round trip 6/6, laço do eco com alias do soft clip a Fs/2 (ADAA1 é a cura barata); RT aprovado com S3; emu-smoke pass | Phase 5 | 05-03-EVIDENCE.md
- 2026-12-20: 05-03 APPLY Task 1: core/fx (bloco 8 B, attach, half-band IIR polifásico, eco int16 22 528 a Fs/2, driver com regra de rodar/pular, panic em pedaços); goldens antigos e 18 cenas iguais; test_echo 104 checagens (tempo ±0,08 amostra, wow ±0,2000 %, 120 % pico 0,916 em 60 s); motor 24 368 no alvo (sobram 208); .app_ram 42 816 > 40 960 (checkpoint); teto do laço 0,9 → 0,8 (overshoot do interpolador) | Phase 5 | 05-03-PLAN.md
- 2026-12-20: Enterprise audit on 05-03-PLAN.md. Applied 5 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | linha do eco sem potência de 2 (44 KiB), latência e fase ímpar dos conversores Fs/2, regra exata de rodar/pular (bloco FX zerado nunca roda, mesmo com sends), tempo sincronizado preso e contado, tabela de sync com 12 entradas, estado ≤ 360 B (sobra p/ PUMP), limites da cabeça, sem pre-delay, buffers do app contra as linhas de RAM, sequência do panic
- 2026-12-20 (Carlos): rascunho da 05-03 aprovado: bloco FX 8 B (padrão 2 784), linhas fora do motor via npiq_engine_fx_attach (buffers estáticos do app/host), eco e reverb a Fs/2 em int16, eco com saturação no laço (120 % auto-oscila limitado), FDN 4 linhas Hadamard, retornos antes do WEAR (ordem no checkpoint), números fixados antes de medir | Phase 5 | 05-03-PLAN.md
- 2026-12-20 (Carlos): checkpoint 05-02 aprovado com as recomendações: demo ouvido; custo WEAR 1 135,0 registrado para o M0 (nenhuma linha de ciclos muda); NPIQ_RAM_RAMCODE 36 864 → 40 960 (NPIQ_RAM_FREE 14 336 → 10 240); ADAA1 mantido, aliasing da saturação em drive alto vai para 05-06; imagens de rate/bits são o efeito | Phase 5 | 05-02-SUMMARY.md
- 2026-12-20: 05-02 APPLY Tasks 1–2: core/wear (6 estágios, tick de 32, ADAA1, anel int16 128, LCG próprio), bloco master 8 B (padrão 2 776), golden wear_beat 605a4d60 (antigos e 18 cenas iguais), test_wear 2 012 checagens, mutantes WEAR 27/27 e antigos todos; custo WEAR 1 135,0 vs 230; motor 24 056 de 24 576; .app_ram 37 680 > 36 864; alias saturação 12/16 falham (ADAA1 e plain); RT aprovado com S3; emu-smoke pass | Phase 5 | 05-02-EVIDENCE.md
- 2026-12-20: Enterprise audit on 05-02-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | números fixados no plano antes de medir (trechos do macro, alvos por estágio), continuidade em 0 e sem clique ao ligar/desligar (crossfade, pular só com alvo e suavizado em 0, estado limpo ao ligar), entrada saneada (NaN não envenena o estado), LCG próprio, RAM ≤ 900 B com assert, golden com troca fora do tick e volta a 0, custo por estágio
- 2026-12-20: 05-01 UNIFY: mix bus + limitador concluídos (5 ACs pass); 4 correções automáticas (ganho do limitador como d = 1 − g, helper bus_chunk, KIT escreve os sends primeiro, mutantes antigos re-apontados); peak hold de 5 ms adiado para 05-06 | Phase 5 | 05-01-SUMMARY.md
- 2026-12-20 (Carlos, checkpoint 05-01): "aprovado" com as recomendações: custo MIX 205,4 / LIMITER 154,4 / caminho do instrumento 3 421,9 registrados para o M0 (nenhuma linha de ciclos muda, reserva 407); NPIQ_RAM_RAMCODE 32 768 → 36 864 (NPIQ_RAM_FREE 18 432 → 14 336); aliasing do limitador aceito, peak hold de 5 ms na 05-06; demos aprovados | Phase 5 | docs/BUDGETS.md "Decision"
- 2026-12-20: Enterprise audit on 05-01-PLAN.md. Applied 2 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 5 | rampa fixa NPIQ_MIX_RAMP 64 amostras entre chamadas (mix_beat igual em todo bloco e random-blocks; troca no limite de chamada), limitador ≤ thr exato em float, sends pós-nível pré-pan, barramentos zerados ao desligar, estado do limitador (1.0 no init, panic não reinicia), divisão no pior caso, tabelas medidas
- 2026-12-20 (Carlos): fase 5 em 6 planos, em ordem: 05-01 barramento de mix + limitador → 05-02 WEAR → 05-03 eco + reverb (send) → 05-04 PUMP → 05-05 tela SIGNAL + desgaste visual (AC-15, AC-19) → 05-06 fechamento; pan de potência constante com centro normalizado em 1 (goldens iguais); bloco de sinal por TRACK no padrão (SCENE da fase 7 copia e faz morph) | Phase 5 | 05-01-PLAN.md
- 2026-12-20: 04-09 UNIFY: fechamento da fase 4 concluído (5 ACs pass); 9 correções automáticas, 4 ajustes de texto do plano (recusa MTS → 1, APP_SYSEX em app.h, testes em test_mts.c, bank_take no render); 2 adiados (fase 7); transição: fase 4 "In progress (9/9 host; [M0])", fase 5 pode começar no host | Phase 4 | 04-09-SUMMARY.md
- 2026-12-20 (Carlos, checkpoint 04-09): "yes, proceed": todos os vereditos de aliasing aceitos (A1–A4 FM, B1–B3 CLOUD, C1–C3 KIT), mts_demo.wav e roteamento aprovados, D-target confirmado; nenhuma linha do budget.h nem renúncia muda | Phase 4 | docs/ALIASING.md "Decision"
- 2026-12-20: 04-09 APPLY Tasks 2–3: core/pitch/mts (5 formas, C subtraído, clamp, checksum, programa 8–127 recusado), banco do motor (bank/bank_in, req/ack, bank_take 118 ciclos/chamada no render: KIT+SEQ 3 061,5 de 3 063), app_sysex + banco do app coalescido; goldens e 18 cenas iguais; mutantes MTS 20/20 e antigos todos; .app_ram 31 548 (sobram 1 220); AC-08 pelo som 0,035 cent; pendências da fase roteadas | Phase 4 | 04-09-EVIDENCE.md
- 2026-12-20 (Carlos): "sim" ao APPLY de 04-09; D-target confirmado (scale/octave → user1 = tabela 8; programa 0–7 → user1–8; 8–127 ignorado e contado); device ID não filtrado | Phase 4 | 04-09-PLAN.md
- 2026-12-19: Enterprise audit on 04-09-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | KIT medido sem mudar core/ em silêncio (só define guardado NPIQ_KIT_FS ou parciais previstas), MTS em rajada coalescido (nada descartado), banco do app é a fonte, nota de referência ≠ C gira a escala (testado 0 e 4), só USB, mts.c fora do RAM code, arredondamentos fixos, transição com [M0] aberto, banco mantido em panic/stop
- 2026-12-19: 04-08 UNIFY: SOUND concluído (6 ACs pass); 7 correções automáticas (demo_copy sem memcpy, mutante de modo, mutantes re-apontados, modelo de custo, layout, buffer, sound.txt); teste de knob → script do app; 4 adiados | Phase 4 | 04-08-SUMMARY.md
- 2026-12-19 (Carlos, checkpoint 04-08): "sim": sound_demo.wav e cenas SOUND aprovadas; FM_GLUE_MAX 142,3 → 143,5 e CLOUD_GLUE_MAX 87,9 → 89,5 (compare do bloco de som por chamada) aceitos; core/budget.h sem mudança | Phase 4 | 04-08-EVIDENCE.md
- 2026-12-19: Enterprise audit on 04-08-PLAN.md. Applied 3 must-have, 5 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | edição vale na próxima nota (vozes copiam o patch no note-on; documentado, testado, levado ao checkpoint), own 1 vence pedido de fábrica (lembrado para own 0), render seguro com bloco qualquer (guardas no prepare, teste aleatório sob sanitize), byte factory no bloco, bandas 3–4 definidas, teste de knob visível só nas bandas 1–4
- 2026-12-19: 04-07 UNIFY: PITCH por TRACK concluído (6 ACs pass); 7 correções automáticas (rótulo unison, rótulo único no vazio, foco redesenha knobs, vpitch always_inline, NPIQ_FAR em live_pitch, modelo de custo, RT-08); 3 adiados do audit | Phase 4 | 04-07-SUMMARY.md
- 2026-12-19 (Carlos, checkpoint 04-07): "ouvi e vi, tudo ok": pitch_demo.wav e cenas PITCH aprovadas; FM_POOL_WAIVER 846,8 → 848,6 (rise + clamp por note-on) e CLOUD_GLUE_MAX 84,0 → 87,9 (compare/apply do bloco PITCH + palavras) aceitos; core/budget.h sem mudança | Phase 4 | 04-07-EVIDENCE.md
- 2026-12-19: 04-07 APPLY Tasks 1–3: bloco PITCH por TRACK (aplicado no início da chamada quando muda), RICOCHET rise em FM e CLOUD, palavras de pitch; golden pitch_beat 66e60cb9 (antigos iguais); tela PITCH páginas 1–2, 4 cenas novas (9 antigas iguais); app: LFO, KNOB 1–4, SEL+KNOB 1, SEL+LFO; pitch.txt 66/66; RAM code 31 052 B; emu-smoke pass; mutantes pitch 20/20 | Phase 4 | 04-07-EVIDENCE.md
- 2026-12-19: Enterprise audit on 04-07-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | bloco aplicado comparado no início da chamada (contador de aplicações), pior caso patch + pitch na mesma chamada, rise preso a MIDI 0..127 e quique legato no mono, TUNING na próxima nota e pmod na hora, palavra única para o ponto da banda 2, SEL + LFO volta ao patch, CLOUD em XIP com NPIQ_CLOUD_FAR, edição pelo caminho dos knobs, tamanho do padrão declarado
- 2026-12-19 (Carlos): fase 4 segue em três planos, em ordem: 04-07 tela PITCH (desvio de PITCH por TRACK no padrão, RICOCHET rise) → 04-08 tela SOUND (patch salvo no padrão; mudar o formato salvo antes do M0 aprovado) → 04-09 fechamento (auditoria de aliasing, MTS SysEx entra aqui, transição) | Phase 4 | 04-07-PLAN.md
- 2026-12-19: 04-06 UNIFY: CLOUD na track 2 concluído (8 ACs pass; AC-2 com D3 ordem de entrada, AC-4 com D4 stop só do sequenciador); D1–D9 registrados | Phase 4 | 04-06-SUMMARY.md
- 2026-12-19 (Carlos): checkpoint de 04-06 → xip: pool do CLOUD em XIP até o M0 (NPIQ_CLOUD_RAM 0; RAM code 29 568 de 32 768, nenhuma linha muda, NPIQ_RAM_FREE 18 432); CLOUD_GLUE_MAX 84,0 aprovado; render inteiro ×2 5 061,3 contra 4 496 fica para o M0 | Phase 4 | docs/BUDGETS.md "The CLOUD in the render"
- 2026-12-19: 04-06 APPLY Tasks 1–2: roteamento único FM+CLOUD (route_*, npiq_vev), CLOUD na track 2, golden cloud_beat 4ce52326 (antigos iguais), KIT+SEQ 3 061,3, FM 138,9, pool CLOUD 930,3, código CLOUD 84,0; app com patches do CLOUD e KEYS na track 2; mutantes 17/17, 18/18, 20/20; emu-smoke pass; RAM code XIP 29 568 / RAM 36 032 | Phase 4 | 04-06-EVIDENCE.md
- 2026-12-19: Enterprise audit on 04-06-PLAN.md. Applied 3 must-have, 4 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | linha do render inteiro ×2 contra o teto impressa (sem falhar), crescimento do motor no RAM code e NPIQ_FAR, semente e início do transporte definidos e testados, set_patch no custo, divisão das notas ao vivo, mutantes do FM re-apontados, app inicia CLOUD OFF
- 2026-12-19: 04-05 UNIFY: reconhecimento do fm1-emu concluído (5 ACs pass; D1–D3 sem impacto); make emu-smoke sem gate antes de fechar planos de app/ e platform/ | Phase 4 | 04-05-SUMMARY.md
- 2026-12-19 (Carlos): checkpoint de 04-05 → (a): make emu-smoke fica, sem gate, rodado antes de fechar todo plano que mude app/ ou platform/ (resultado no EVIDENCE do plano; falha = achado para o checkpoint, não bloqueio) | Phase 4 | docs/EMULATOR.md
- 2026-12-19: 04-05 APPLY Tasks 1–2: fm1-emu pinado (6aa02258, Cargo.lock 6801cd6f), revisado (caminho --shot sem cpal/midir/janela/rede), build sem rede; hello boota; npiq boota em 160 ms, STAGE idêntico ao ui_render (0 de 57 600 pixels), áudio = render do host × 0,7715 (master) ±1 LSB, correlação 1,0000; FM1_STRICT igual, sem falha; make emu-smoke fora de todo gate | Phase 4 | 04-05-EVIDENCE.md
- 2026-12-19: Enterprise audit on 04-05-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | pin por sha (tag leve), crates de USB/MIDI/rede revisados, build e execuções sem rede (unshare -rn), run.txt por execução, limiares numéricos antes de rodar, tela antes do PLAY contra ref_demo, taxa do áudio lida
- 2026-12-19: 04-04 UNIFY: voz CLOUD concluída (8 ACs pass; AC-6 pela regra de parada e decisão de Carlos; AC-7 acima da linha, adiado para 04-05); D1 (DRIFT por passeio com coeficientes do pmod) | Phase 4 | 04-04-SUMMARY.md
- 2026-12-19 (Carlos): próximo passo depois da 04-04 = plano curto de reconhecimento do fm1-emu (joakimeriksson, MIT): clonar, revisar, compilar fm1-live, bootar o .fwsc do npiq, tela e áudio; make emu-smoke sem gate; só indício, nunca critério de aceite nem substituto do M0 | Phase 4 | conversa
- 2026-12-19 (Carlos): checkpoint de 04-04 → "aprovado": método por tabela (PolyBLEP removido: falha o aliasing, 9 de 13 notas, e custa mais); V = N = 2 provisório até a calibração no M0 (como o FM); pior caso do pool 948,0 a ×2 vira renúncia (CLOUD_POOL_WAIVER, make cost falha se crescer), NPIQ_CYC_CLOUD 170 decidido no M0, nenhuma linha do budget.h muda; RAM code (5 416 B contra 3 304 B livres) decidido na 04-05 | Phase 4 | 04-04-EVIDENCE.md
- 2026-12-19: 04-04 APPLY Tasks 1–4: voz CLOUD (tabelas mip-map, SAR ≥ 74,5 dB; SVF TPT com tan sem libm; DRIFT por oscilador, D1), pool V = N = 2, pior caso 930,3 a ×2, golden cloud_demo 03313963 (regravado uma vez no checkpoint), hash 981c5389, 20/20 mutações, RT aprovado com S3 (RT-03 tabelas em XIP [M0]) | Phase 4 | 04-04-EVIDENCE.md
- 2026-12-19: Enterprise audit on 04-04-PLAN.md. Applied 4 must-have, 7 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | limiar de aliasing fixo antes de medir (SAR ≥ 60 dB, alias ≥ 70 dB abaixo, até nota 96), método perdedor só sai após o checkpoint (Task 4 nova), pior caso de custo definido, sem gancho de teste no core/, fase livre semeada, tan sem libm, sem subnormais, roubo de voz em release primeiro, velocity por tabela, glide por voz
- 2026-12-18 (Carlos aprovou o rascunho): 04-04 = voz CLOUD no host (N osciladores limitados em banda em unísono com espalhamento em cents, DRIFT por oscilador, um SVF TPT por voz, envelopes lentos no tick), PolyBLEP vs tabela mip-map medidos e auditados, custo contra NPIQ_CYC_CLOUD 170, RAM code contra os 3 304 B restantes; motor/sequenciador/app na 04-05; checkpoint decide V, N e método | Phase 4 | 04-04-PLAN.md
- 2026-12-18: 04-03 UNIFY: FM TRACK concluída (7 ACs pass; AC-4 com desvios D1 sem carry e D2 stop só do sequenciador); D1–D13 aceitos | Phase 4 | 04-03-SUMMARY.md
- 2026-12-18 (Carlos): checkpoint de 04-03 → recomendações aceitas: NPIQ_RAM_RAMCODE 24 576 → 32 768 (NPIQ_RAM_FREE 26 624 → 18 432), FM_GLUE_MAX 142,3 aceito, patches e gate como construídos | Phase 4 | 04-03-EVIDENCE.md
- 2026-12-18: 04-03 APPLY Tasks 1–3: FM na track 1 (gate de um passo, notas ao vivo com soltura, posse por gate pendente + live_own, sem carry: 3 notas FM ao vivo por chamada), golden fm_beat 0e87274d (antigos iguais), make cost: KIT+SEQ 3 060,9/3 063, pool 846,8 (renúncia), código FM do motor 142,3 (provisório); RAM code 29 464 B > 24 576 (checkpoint); 18/18 mutações; app: patch em SEL+ALGORITHM, KEYS com soltura; desvios D1–D13 | Phase 4 | 04-03-EVIDENCE.md
- 2026-12-18: Enterprise audit on 04-03-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | ordem na mesma amostra (ON antes do OFF), gate tomado no início, tabela de offs limitada, dono da nota (sequenciador/ao vivo), stop/panic/troca, carry contado, goldens antigos nunca regenerados, limite e renúncia numa só fonte, contadores
- 2026-12-18 (Carlos aprovou o rascunho): 04-03 = FM no motor (track 1: eventos do sequenciador + notas ao vivo com vel 0 = soltura), gate de um passo, V = 2, patches de fábrica, golden fm_beat novo (goldens antigos iguais: patch padrão mudo), custo do FM impresso à parte com a renúncia de 846,8, RAM code medido (se não couber, checkpoint); sem CLOUD/telas PITCH e SOUND | Phase 4 | 04-03-PLAN.md
- 2026-12-18: 04-02 UNIFY: voz FM concluída (10 ACs pass; AC-10 com regra de parada não atingida, 846,8 a ×2); D1–D16 confirmados | Phase 4 | 04-02-SUMMARY.md
- 2026-12-18 (Carlos): checkpoint Task 5 de 04-02 → linha NPIQ_CYC_FM fica em 230 até a calibração ×2 no M0 decidir; V = 2 provisório no host para 04-03 (2 vozes/12 eventos = 846,8 a ×2, 423 a ×1); risco registrado: FM pode estourar a linha até a calibração; D11 (npiq_pmod_hold em core/pitch) aprovado; D12–D16 aceitos com as recomendações | Phase 4 | 04-02-EVIDENCE.md
- 2026-12-18: 04-02 Task 4: pmod uma vez por tick (npiq_pmod_hold, novo em core/pitch: D11), um operador por vez, velocity por tabela, pilha mono sem laço aninhado, crossfade contado uma vez por evento; estágios e despacho por bits (aperto do modelo, D12: 946,1 → 846,8); 1 voz 303,3 → 243,0 e 2 vozes/12 eventos 1 235,1 → 846,8 a ×2 (regra 570 não atingida); som a 6e-5 do pico; fm hash aeb52a04; npiq_fm_patch_init (band cap ligado, D13); 26/26 mutações; RT aprovado com S3 (RT-03 out fora do pool); "sobra do KIT ~340" estava errada: caminho do instrumento em 3 060,5 de 3 063 (D16) | Phase 4 | 04-02-EVIDENCE.md
- 2026-12-18 (Carlos): checkpoint de 04-02 → opção 3: rodada de custo como Task 4 (handler de eventos primeiro, 3 422 ciclos; pmod uma vez por tick e corte só da voz tocada; um operador por vez; velocity por tabela), depois o checkpoint de novo (Task 5). Regra de parada: 2 vozes com 12 eventos ≤ 570 ciclos/quadro a ×2 medido; se não couber, opção 2 com os números (sobra do KIT ~340, CLOUD 170). bandlimit ligado por padrão; resíduo do feedback (alg 7, fb 7: 37,5 dB na nota 96) aceito. Expectativa dita: 4–6 vozes no pior caso improvável | Phase 4 | 04-02-PLAN.md AC-10
- 2026-12-14: 04-02 Tasks 2–3: seno por tabela (mais preciso e mais barato, D4); passo de fase por tick (D5); band cap opcional por patch (Carson no grafo, +184 ciclos/nota, SAR ≥ 73 dB exceto op 4 portadora com fb 7); RT aprovado com 2 S3 (set_patch só no contexto do render, limitado por bloco); 14/14 mutações; 1 voz = 150,0 ciclos/frame (×2 300,1): nenhuma contagem cabe em 230 | Phase 4 | 04-02-EVIDENCE.md
- 2026-12-14: 04-02 Task 1: voz FM (8 algoritmos, envelopes no tick, início exato na amostra, independente de bloco, gcc = clang); feedback máx. medido 0,3 volta (D1: 0,5 volta é ruído); estado de envelope por fórmula (D2); API por vetor de eventos (D3); npiq_fm 2 896 B, fm.o .text 9,7 KB (RAM code em 04-03 não cabe como está) | Phase 4 | 04-02-EVIDENCE.md
- 2026-12-14: Enterprise audit on 04-02-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | início da nota exato na amostra (envelope no tick do pmod), contrato de eventos (NPIQ_FM_EV_MAX, ordem, entradas inválidas contadas), tolerâncias derivadas (AC-1, AC-4), custo no pior caminho, sizeof(npiq_fm) ≤ 4 096 B, curva de velocity
- 2026-12-14 (Carlos): 04-02 = voz FM + custo (motor/sequenciador/app em 04-03); 8 algoritmos de 4 operadores com feedback no op 4; barato por desenho (envelopes no tick de 32, um pmod por voz, seno polinomial vs tabela medidos); poly + mono-legato; contagem de vozes decidida no checkpoint com o custo medido | Phase 4 | 04-02-PLAN.md
- 2026-12-14 (Carlos): checkpoint de 04-01 aprovado (make demo-pitch); faixas (DRIFT 0–100 cents, glide até 10 s, vibrato 0–100 cents com atraso até 5 s), regra da nota de referência, tabelas autorais = 12-TET até Carlos definir e desvios D1–D5 confirmados | Phase 4 | 04-01-SUMMARY.md
- 2026-12-14: 04-01 APPLY (Tasks 1–3): core/pitch/ (TUNING 16 tabelas, nota → frequência em 0,006 cent; pmod: DRIFT dois polos 0,63 % acima de 4R, glide, vibrato; tick de 32 amostras, independente de bloco); custo 18,0 ciclos/quadro por voz (36,0 a ×2 = 16 % da linha FM), npiq_pmod 100 B; RT aprovado com S3 (piso de inc aplicado); 13 mutações pegas; desvios D1–D5 para Carlos | Phase 4 | 04-01-EVIDENCE.md
- 2026-12-13: Enterprise audit on 04-01-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 4 | DRIFT com dois polos (um polo deixa 15,6 % acima de 4R), correlação testada a 1 Hz, nota sem rampa no início, npiq_pmod_run_inc (exp2 por tick), contrato de escrita do banco, âncoras das tabelas
- 2026-12-13 (Carlos): fase 4 começa no host antes do M1 (risco aceito: se o aparelho não sustentar o M1, o trabalho pode ser refeito); 04-01 = núcleo de PITCH (TUNING, nota → frequência, DRIFT, glide, vibrato), sem motor; FM = motor próprio de 4 operadores em C99 (HANDOFF §12 #3; msfa é C++ e caro); contagem de vozes de FM/CLOUD sai do custo medido por voz, linhas só mudam com números e aprovação | Phase 4 | 04-01-PLAN.md
- 2026-12-13 (Carlos): checkpoint de 03-07 aprovado (make demo-rico); D-grav (grav sem unidade), D-fixture, D-hold, D-measure e rise em duas linhas confirmados | Phase 3 | 03-07-SUMMARY.md
- 2026-12-13: 03-07 APPLY (Tasks 1–3): npiq_rico_gaps / npiq_rico_keep16 compartilhados (SEQ 226,0 de 240, layout de 03-06 mantido); rico_k no engine; figura em ui/ (live_rico, 9 cenas na golden); app com páginas do ENV, knobs grav/bounce/count/decay, marcador; 24 mutações pegas; desvios D-fixture, D-hold, D-measure para Carlos | Phase 3 | 03-07-EVIDENCE.md
- 2026-12-13: Enterprise audit on 03-07-PLAN.md. Applied 3 must-have, 4 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 3 | régua até 5 s (bola de 22,3 s), SEQ_LOOP_TRIPS refeito após mover o laço, rico_k nas notas ao vivo e NONE no início, LENS na banda 3, marcador por quadro
- 2026-12-13 (Carlos): 03-07 = TIME página 2: figura nas bandas 1–2 (bola sobre régua em ms), banda 3 = LANE do foco da página 1, banda 4 = barras de velocity por quique; ENV alterna página 1 ↔ 2, HOME volta ao STAGE; rise e dir só desenhados (rise no PITCH, fase 4; dir na fase 7); marcador no quique que soou (só bandas 1–2) | Phase 3 | 03-07-PLAN.md
- 2026-12-13 (Carlos): checkpoint de 03-06 aprovado (make demo-time); D-groups, D-pages, D-rico4, D-chance, D1 (chance guardada como drop = 100 − chance) e D2 (rótulo branco além do comprimento) confirmados | Phase 3 | 03-06-SUMMARY.md
- 2026-12-13: 03-06 concluído: tela TIME página 1 (KIT em kick/snare/hats/rest, FM/CLOUD/TAPE em 4 páginas), JITTER e chance por instrumento no core/ (goldens idênticos), inst_hits[8]; 19 mutações pegas; sizeof 13 064; RAM code 18 420 B | Phase 3 | 03-06-SUMMARY.md
- 2026-12-13 (Carlos): 03-06 acima das linhas (sequenciador 230,3 de 220; render 3 058,9 de 3 043; parte é correção do limite @12 da escrita do quique, que era @34): SEQ 220 → 240, reserva 427 → 407 (8,3 %; piso do teste 8,5 → 8,3 %); render 3 058,9 de 3 063 | Phase 3 | docs/BUDGETS.md, 03-06-EVIDENCE.md
- Base aberta da cena; FM1 Open SDK descartado; GPL-3.0-only; C99 host-first; um núcleo (PROJECT.md › Key Decisions)
- Nada é gravado no aparelho antes do M0; passos que tocam o aparelho marcados [M0]
- Numeração PAUL 1–8 = HANDOFF 00–07 (ROADMAP.md)
- Base fm1-base + felucca-bsp; MPL-2.0 admitida; bloco 256; DSP em float + regra mul64; Unbricker primário (CONTEXT.md fase 1)
- Unidade de Carlos: flash 0xB36014, tela nova, softkey funciona, firmware de fábrica V15 (FM-1_015, 2026-12-12)
- Ferramentas de leitura rodam no Windows nativo (venv em $HOME\npiq-private); backup precisa de admin (UAC)
- 2026-12-12: Enterprise audit on 01-01-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 1 | Plan strengthened (varredura de tooling, .gitignore amplo, avisos MPL, EVIDENCE.md)

- 2026-12-12: 01-01 APPLY: desvios D1 (hash GPL do audit errado), D2 (toolchain à mão em ~/.jieli, sem setup_toolchain.sh), D3 (basic.txt sem BLE) | Phase 1 | ver 01-01-SUMMARY.md
- id_prefix provisório FM-1_4796 (docs/BUILDING.md)
- 2026-12-12: "do as much as you can for 6h" (Carlos, antes de dormir) tomado como aprovação para as tarefas só-host de 01-02; checkpoints de aparelho e a decisão do M0 continuam com Carlos | Phase 1 | 01-02 parado no checkpoint
- 2026-12-12: Carlos aprovou adiantar a parte de host de 01-03 antes do UNIFY de 01-02 (desvio D1 de 01-03); UF2 oficial v0.1.0 em vez de build local (D2)
- Repositório: branch phase-1-recon, remoto privado github.com/dobidu/npiq-fw1; .claude/ e .serena/ ignorados
- 2026-12-12 (Carlos): mul64×clock adiado para a fase 2 (M0 #3 aceito); M0 abre com a ida e volta do AC-01 (app/hello → full-restore --image dump próprio), uma vez, com Carlos; retorno = dump próprio; chave = Pico; orifício ENV/LFO sem nada (lanterna) → [FATO]
- 2026-12-12 (Carlos): fase 2 em 5 planos (02-01 core+host áudio; 02-02 orçamentos; 02-03 tela/fonte/STAGE; 02-04 app npiq + mapa de controles; 02-05 [M0] no aparelho); golden = renderizador próprio de core/ + simulador na integração; orçamentos a 360 MHz; testes em C puro + make
- 2026-12-12: Enterprise audit on 02-01-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 2 | golden protegido, gcc=clang, sem UB na saída, eventos por contagem regressiva
- 2026-12-12: 02-01 concluído: core/ C99 (gcc, clang, JieLi 4.0.1 sem avisos), golden d065e8d6 (gcc = clang), independência de bloco, símbolos checados host+alvo, RT aprovado com S3; sizeof(npiq_engine) 24 B | Phase 2 | 02-01-SUMMARY.md
- 2026-12-12 (Carlos): teto de CPU do AC-09 = 60 % do bloco a 360 MHz (4 896 ciclos/quadro), com FELUCCA_UAC_DEEP (+5,8 ms no áudio USB, ~4 KB) | Phase 2 | 02-02
- 2026-12-12: Enterprise audit on 02-02-PLAN.md. Applied 3 must-have, 4 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 2 | budget.h fonte única, reserva de plataforma, regras de plataforma vs unidade, fator ×2
- 2026-12-12: 02-02 concluído: core/budget.h fonte única; split de 4 896 ciclos (4 370 alocados, 526 livres); ram_layout packed (26 KiB livres; fixed falta 11 KiB com TAPE 256 KiB); make cost (sonda 206 ciclos/quadro); projetos como plat_file 12 KiB × 8 no data area (exige companion = true); nada em 0xFC000 | Phase 2 | 02-02-SUMMARY.md
- 2026-12-12: Enterprise audit on 02-03-PLAN.md. Applied 3 must-have, 4 strongly-recommended. Deferred 3. Verdict: conditionally acceptable → ready | Phase 2 | contraste medido nos pixels, pontos por coluna, LENS inteiro
- 2026-12-12: pesquisa m-bootloader (.paul/research/m-bootloader-2026-12-12.md): HANDOFF §3/§4.1 desatualizados (clock 360 MHz nas versões atuais; 0xB36014 confirmado). Corrigir HANDOFF só com aprovação de Carlos | Phase 2 | não dispensa a Pico
- 2026-12-12: 02-03 concluído e aprovado por Carlos: ui/ por banda (19 200 B, 6,2 KB no alvo), fonte npiq, 5 PNGs de referência; AC-13/14/18 medidos nos pixels | Phase 2 | 02-03-SUMMARY.md
- 2026-12-12: 02-04 concluído: app/npiq; áudio do simulador = render do core/ (10 s), STAGE idêntico ao ui_render, controles; pacote .fwsc construído com checagens do fm1-base ok, NÃO instalado; banda desenhada no canvas do fm1-base (ui_band.px ponteiro); lcd_blit exige bytes trocados | Phase 2 | 02-04-SUMMARY.md
- 2026-12-12: Carlos aprovou corrigir HANDOFF (0.9.1: m-bootloader atual 360 MHz, 0xB36014 ok, instalação não atômica, não dispensa a Pico) e começar a fase 3 no host enquanto o M0 espera | Phase 3 | 03-01-PLAN.md
- 2026-12-12: 03-01 concluído: passo do KIT = máscara de instrumentos (DRAG por instrumento no mesmo passo); troca de tempo mantém a fase exata; probabilidade varia por volta (semente fixa/viva só no JITTER); custo 35 ciclos/quadro (modelo, por bloco); RT-01 S3: entrega de edições da UI no limite de bloco em 03-03 | Phase 3 | 03-01-SUMMARY.md
- 2026-12-13: Enterprise audit on 03-02-PLAN.md. Applied 3 must-have, 7 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 3 | Q7 (overflow Q8), ajustes sempre limitados (AC-2b), oráculo nos valores quantizados, limiares numéricos do KIT, golden do KIT protegido
- 2026-12-12 (Carlos): orçamento de CPU rebalanceado em 03-02: KIT 880 → 2 460, sequenciador 120 → 220, reserva 490 (10 %), FM 320, CLOUD 260, WEAR 230, REVERB 140, ECHO 120, TAPE 100, MIX 60, LIMITER 60, PUMP 30; 6 ciclos livres. Contagem de vozes de FM/CLOUD segue essas linhas na fase 4; calibração no M0 pode devolver ciclos | Phase 3 | docs/BUDGETS.md
- 2026-12-12: 03-02 concluído e aprovado de ouvido por Carlos: KIT de 8 instrumentos sintetizados, RICOCHET exato (0 amostra no áudio), golden do KIT 8f882216 (gcc = clang, todo tamanho de bloco); evento 16 B (sem memcpy no alvo); envelopes zerados abaixo de 1e-20 (RT-02); KIT 1 180 e seq 109 ciclos/quadro | Phase 3 | 03-02-SUMMARY.md
- 2026-12-12 (Carlos): 03-03 dividido em dois planos (03-03 motor + entrega + STAGE vivo; 03-04 TIME, KEYS/STEPS, trava, gravação); plano de aparelho vira 03-05 [M0]; TRACKS 1–3 ficam mudas (sequenciadas) até 03-05 decidir os sons do M1 | Phase 3 | ROADMAP.md
- 2026-12-13 (Carlos): checkpoint de 03-03 aprovado; orçamento: opção (b) — KIT renderizado voz a voz (cada voz cortada só nos próprios golpes, mesmo som bit a bit), depois KIT 2 460 → 2 640, FM 320 → 230, CLOUD 260 → 170; render inteiro 1 484 ciclos/quadro, × 2 = 2 967 de 2 980 | Phase 3 | docs/BUDGETS.md, 03-03-EVIDENCE.md
- 2026-12-13 (Carlos): 03-04 dividido em dois: 03-04 = STEPS, LEDs, trava por passo; 03-05 = tela TIME, KEYS, gravação em tempo real; plano de aparelho vira 03-06 [M0]. Gravação em tempo real: nota fora da grade = passo mais próximo + trava de tempo (sem trava livre: só encaixa) | Phase 3 | ROADMAP.md, 03-04-PLAN.md
- 2026-12-13: Enterprise audit on 03-04-PLAN.md. Applied 4 must-have, 6 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 3 | alternância na soltura (segurar = trava), alcance da trava com DRAG + trava (dev_of), prova no áudio (kit_dev1 = 1 323), vermelho só com passo ligado segurado
- 2026-12-13: 03-03 concluído e aprovado por Carlos: o app toca no simulador (motor = golden do KIT em todo bloco, gcc = clang); entrega do padrão sem lock nem cópia no render (RT-01 fechado); knobs do STAGE editam o padrão; LANES vivas (ponto = som, 107 golpes); make cost compõe o render | Phase 3 | 03-03-SUMMARY.md
- 2026-12-13: app_panic não reinicia mais o motor sob a interrupção de áudio (RT-05 S1): npiq_panic pede silêncio, o render faz fade de 32 amostras | Phase 3 | docs/CORE.md
- 2026-12-13: Enterprise audit on 03-03-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 3 | troca vs fila de antecipação definida, estados EDITABLE/PENDING/STALE, gatilho do KIT sem tbh (make cost), limite do buffer de eventos provado
- 2026-12-13 (Carlos): orçamento de CPU para notas ao vivo (03-05): 8 por bloco (acorde junto, como tocado); KIT 2 640 → 2 703, reserva 490 → 427 (8,7 %; piso do teste 10 % → 8,5 %); make cost 3 042,6 de 3 043. Primeira proposta (+32) estava errada (×2 é na estimativa, não nas linhas), corrigida antes de aplicar | Phase 3 | docs/BUDGETS.md, 03-05-EVIDENCE.md
- 2026-12-13: Enterprise audit on 03-05-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 3 | carimbo exato em toda divisão (samples_since), "primeira vez que o passo toca depois da edição", carimbo leva len/div/meio passo (recusa se mudou), latência e quantização pelo quadro escritas
- 2026-12-13: Enterprise audit on 03-06-PLAN.md. Applied 4 must-have, 5 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 3 | página do STEPS visível no TIME, STAGE fiel aos campos novos, chance decide o arremesso do RICOCHET (notas ao vivo sem chance), custo no pior caso, inst_hits[8]
- 2026-12-13 (Carlos): 03-06 = tela TIME página 1; JITTER e chance por instrumento entram no core/ (padrões 0/100, goldens idênticos); página 2 (figura do RICOCHET) vira 03-07, aparelho vira 03-08 [M0]; FM/CLOUD/TAPE no TIME = 4 páginas de 16; knobs editam o instrumento em foco (SEL + ALGORITHM) | Phase 3 | 03-06-PLAN.md
- 2026-12-13 (Carlos): checkpoint de 03-05 aprovado (make demo-keys); D-vel, D-share, D-keysled, D-oct, D-rec, D-tie confirmados; desvios D1–D6 (steps_op 20 B, 3 linhas de steps.txt, caso na grade só no teste unitário) | Phase 3 | 03-05-EVIDENCE.md
- 2026-12-13: 03-05 APPLY: fila de notas ao vivo + carimbo no core/ (npiq_seq_where exato); keys.c; STEPS_OP_RECORD reaproveita a fila e o alcance de 03-04; replay ≤ 2 amostras (200 testes + simulador); 9 mutações pegas, 1 mutante equivalente substituído; latência ≤ 6,8 ms no simulador | Phase 3 | 03-05-SUMMARY.md
- 2026-12-13 (Carlos): 03-05 dividido: 03-05 = KEYS + gravação em tempo real; 03-06 = tela TIME; 03-07 [M0] = aparelho. Teclas lidas no laço principal, render toca no início do bloco e carimba a posição (o que se ouve é o que se grava); velocity fixa 100 até o aparelho; KIT no KEYS = brancas 1–8 | Phase 3 | 03-05-PLAN.md
- 2026-12-13: 03-04 concluído e aprovado: STEPS no simulador (teclado escreve o padrão, LEDs em 3 níveis, trava por passo com alcance exato, chance, vermelho só segurando passo ligado); fila de 32 + prévia; app +2,8 KiB de RAM; core/ intocado | Phase 3 | 03-04-SUMMARY.md
- 2026-12-13 (Carlos): checkpoint de 03-04 aprovado (make demo-steps); D-boot, D-inst, D-knobs, D-led, D-hold, D-lockoff e D2/D4/D13 confirmados | Phase 3 | 03-04-EVIDENCE.md
- 2026-12-13: 03-04 APPLY (aprovado por Carlos: "1"): steps.c puro + fila de 32; alcance da trava em amostras (DRAG + trava = ½ passo exato, D1); "passo ligado" no KIT = bit do instrumento em foco (D2); 11 mutações pegas (uma só depois do burst PENDING, D11); core/, goldens, custo, RAM code inalterados | Phase 3 | 03-04-EVIDENCE.md
- Backup por cabo: wrapper tools/recovery/backup_unit.py em volta do MvaveFM1Unbricker 331f848c (allowlist backup/extract); roteiro docs/RECOVERY.md
- 2026-12-12: dump de fábrica c8d3d829 (V15, 0x980F/0xB36014) em dois discos internos, verificado; backup_windows.ps1 espera 20 s após o softkey (WinError 31 nas 2 primeiras tentativas) | Phase 1 | 01-02-SUMMARY.md
- 2026-12-12: firmware de fábrica 8c1d13a5 ≠ pacote V15 público (0/143 setores; igual à unidade da issue #15) → volta preferida = full-restore --image <dump próprio> (ensaiado em mock: head inalterado, 152 setores, byte a byte); fallback restore --verify-v15 + repair-settings. Desvio D-01-02-1 (full-restore em mock, proibido pelo plano) | Phase 1 | rota confirmada por Carlos

### Deferred Issues
- Nota pode chegar a MIDI 127 + 50 cents (offset da PITCH DEVIATION depois do clamp da subida); declarado, fora das auditorias de aliasing (07-01)
- Render só-B da SCENE não feito no checkpoint 07-01 (B ouvido nos compassos a 100 % do scene_beat)
- Aliasing da TAPE aceito (06-01, Carlos): imagens do Hermite a 50/141 % (T2), transição do half-band (T3), dobra do varispeed acima de 100 % (T4; a 200 % sem o passa-baixa desde T1), clamp int16 (T5); remédios orçados em docs/ALIASING.md (6 pontos +30, polifásico +80 e 2 KiB, half-band maior +20, ADAA1 no clamp +25)
- TAPE em XIP: falhas de cache e o laço de leitura (701 ciclos por amostra a Fs/2 no pior caminho) — calibração [M0]; dividir o caminho estável é o primeiro corte barato
- Aliasing aceito na fase 5 (05-07, Carlos): limitador 1 kHz (4 de 16; hold de 10 ms ou true-peak se ouvido); laço do eco ainda acima do limiar na medida da grade (wow); saturação do WEAR (c) 4 de 16 — (b) 2× + crossfade de 16 ticks fica documentado (+818 ×2, +100 B) se ouvido
- Período do laço do eco = alvo − ida e volta dos conversores (≈ 5,04 amostras Fs desde 05-03): cada repetição depois da 1.ª chega 0,11 ms antes; achado na 05-07, não mexido
- Custo da UI do desgaste visual (05-06): passada + medidor ≈ 432 ciclos/quadro sustentado (tick a WEAR ≥ 66) e ≈ 1 619 no pior quadro contínuo (2 bandas desgastadas a cada 33 ms), estimativa estática ×2; sobram 196,8 ao lado do render ×2 (7 963,2); CLEAN SCREEN tira a passada — M0 decide, junto com a linha do render ×2
- Medidor de estrobo (05-06) é proxy por luminância média de corridas de bandas; telas escuras (0–8,3 %) nunca chegam ao passo de 10 %; rever com a captura do aparelho (AC-21) — M0
- [leitura] Teste da Pico (01-03 AC-3; M0 #8/#9): pico_readonly.ps1 pronto, aguarda peças
- Denormais/FTZ na FPU do pi32v2: não verificados (SPECIAL-FLOWS); FPU só simples confirmada pelo build; core/ usa piso 1e-6 (docs/CORE.md regra 5); o KIT zera envelopes abaixo de 1e-20 e não depende mais de FTZ (03-02 RT-02)
- Margem de CPU zero: render de instrumento a 100 % das linhas × 2 (3 058,9 de 3 063 após 03-06; reserva 8,3 %); a calibração no M0 (03-08) decide; choke contado 8 × 5 por bloco (~600 ciclos a mais) se precisar devolver
- RT-02 (02-01): medido em 02-02 (~35 de 206 ciclos da sonda); rever só se uma TRACK repetir o padrão
- Calibração do make cost com C0_TL_CKCNT e NPIQ_CYC_PLATFORM (400, chute) — 02-05 [M0]
- CI (make test target) adiado pelo audit de 02-01 — rever depois de 02-04
- id_prefix definitivo antes do primeiro lançamento público
- Níveis mid/dim das teclas iguais no "leds" do simulador; níveis reais e brilho dos botões (glow 1) conferidos no aparelho — 03-08 [M0]
- Combinações de teclas reservadas pela plataforma vs STEPS/KEYS: conferir antes da instalação — 03-08 [M0]
- RAM code: CLOUD, o bloco do PUMP (pump_take), scope_tap, a TAPE e npiq_seq_stop/npiq_kit_silence/npiq_pump_panic em XIP até o M0 (45 464 de 45 568 após 06-03, sobram 104 B; motor 24 532, sobram 44 B; SRAM livre 10 544 B com a linha de 256 KiB); falhas de cache do CLOUD em XIP e mover para RAM (NPIQ_CLOUD_RAM 1, linha subindo) decididas no M0
- Render inteiro ×2 9 643,1 contra 4 496 (214 %, após 06-03: TAPE 1 147,2 com o glitch; 9 518,2 após 06-02: TAPE 1 022,4 com as fatias; 9 347,3 após 06-01: TAPE 851,5, MIX 276,8, PUMP 669,6; 8 207,6 após 05-07: LIMITER 178,4, ECHO 487,4, SCOPE 135,2; 7 939,5 após 05-04; PUMP 453,1 contra 30; antes, 5 391,0 após 05-01; KIT+SEQ 3 062,0 de 3 063; MIX 205,4 e LIMITER 154,4 contra 60 cada, caminho do instrumento 3 421,9 de 3 063): impresso pelo make cost, decidido no M0 com as linhas das TRACKS
- CLOUD: pior caso 930,3 a ×2 (renúncia 948,0) contra NPIQ_CYC_CLOUD 170; V = N = 2 provisório (HANDOFF 5.1 pede 4 vozes) — M0
- RT-03 (04-04): tabelas do CLOUD (53 KB) lidas da flash XIP; falhas de cache fora do modelo de custo — calibração [M0]
- Edição dos 12 offsets das TUNINGs de usuário no aparelho (MTS já escreve pelo computador, 04-09) — plano futuro; guardar no projeto — fase 7
- MTS: tabelas não persistidas; dumps e pedidos de dump não respondidos — fase 7 (04-09)
- Palavras de pitch para o MIDI out — fase 7 (04-07 audit)
- Mudança de parâmetro no meio da nota (filtro numa nota segurada) — plano futuro (04-08 audit)
- Página SOUND do KIT — plano futuro (04-08 audit)
- Desfazer own 0 que descarta edições — fase 7 (04-08 audit)
- CLOUD: level, velocity e phase reset não editáveis na SOUND (valor de fábrica) — plano futuro (04-08 audit)
- Linha do FM (230) sem contagem que caiba: V = 2 provisório (846,8 a ×2 com 12 eventos); calibração ×2 no M0 decide a linha e V; fontes possíveis: reserva 407, CLOUD 170, linhas ainda não feitas — 02-05/03-08 [M0]
- Velocity e pressão das teclas (APP_KEY_SENSE), calibradas no aparelho; latência KEYS (quadro + bloco) medida — 03-08 [M0]
- Pressão do toque como intensidade do glitch (APP_GLITCH_PRESSURE fixo em 127 até o APP_TOUCH) — [M0] (06-03 audit)
- Janela do repeat não segue mudança de tempo com o gesto segurado (novo toque recalcula); início do gesto não quantizado — rever de ouvido (06-03 audit)
- Meia velocidade com TAPE abaixo de 50 % lê abaixo de 25 %, fora da grade T2 da 06-01; aceito como ouvido (06-03); revisitar na 06-05 se a escuta no aparelho pedir

### Skill Audit (Phase 7, 07-02)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Antes de core/seq/sanitize.c (previsão 7695e55) |
| /rt-safety-reviewer | ✓ | Depois das Tasks 1–2: reprovado até RT-01 (S2, apagamento parado com caudas) → corrigido; RT-02 corrigido; RT-03 (key-ups perdidos com fila cheia, anterior) → 07-05 |
| /aliasing-auditor | — | n/a: nenhum caminho de áudio novo |

### Skill Audit (Phase 7, 07-01)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Antes do código da Task 1 (previsão 5280b00) |
| /rt-safety-reviewer | ✓ | Depois da Task 1, antes da Task 2: aprovado com S3 (RT-01, RT-02 corrigidos; RT-03 por projeto) |
| /aliasing-auditor | — | n/a: nenhum caminho não linear novo (ganho a 0 na rampa; offset de altura em osciladores existentes) |

### Skill Audit (Phase 6, 06-06)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (fade de punch e decimador primado em core/tape); RT aprovado com S3 (invariante do snapshot comentado) |
| /aliasing-auditor | ○ | Não reinvocado: R4 remedido com o alias-phase6 da 06-05 (feito sob o método da skill); só o gate das linhas de punch mudou |

### Skill Audit (Phase 6, 06-03)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (cabeça de glitch em core/tape, palavra glitch_req); RT aprovado, RT-01 S3 corrigido |
| /aliasing-auditor | ✓ | Task 2 (nenhum caminho não linear novo; meia velocidade abaixo de 50 % anotada e aceita) |

### Skill Audit (Phase 6, 06-02)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (fatias em core/tape, palavra da tecla); RT aprovado sem achados |
| /aliasing-auditor | ✓ | Task 2 (nenhum caminho não linear novo; docs/ALIASING.md) |

### Skill Audit (Phase 6, 06-01)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/tape); RT aprovado com S3 (RT-01 flush de denormais no decimador corrigido, RT-02 custo) |
| /aliasing-auditor | ✓ | Task 2 (make alias-tape, T1–T5) |

### Skill Audit (Phase 5, 05-07)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (hold, ADAA1 no eco, D2); RT aprovado com S3 (RT-01 divisão no cruzamento do joelho, RT-02 hold, RT-03 scope_tap) |
| /aliasing-auditor | ✓ | Task 2 (auditoria da fase 5, opções do WEAR) |

### Skill Audit (Phase 5, 05-05)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (scope tap); RT aprovado com S3 (FAR para XIP, uma CPU, on lido 2×) |

### Skill Audit (Phase 5, 05-04)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Tasks 1–2 (core/pump); RT aprovado com S2/S3 (custo, .app_ram resolvido no checkpoint) |
| /aliasing-auditor | ✓ | Task 2, modulação de ganho (docs/PUMP.md) |

### Skill Audit (Phase 5, 05-01)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Tasks 1–2 (core/mix); RT aprovado com S3 (custo, .app_ram, tabelas em XIP) |
| /aliasing-auditor | ✓ | Task 2, limitador (docs/MIX.md) |

### Skill Audit (Phase 4, 04-09)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /aliasing-auditor | ✓ | Task 1, fechamento da fase 4 (docs/ALIASING.md) |
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 2 (core/); RT aprovado (S1 0, S2 0, S3 0) |

### Skill Audit (Phase 4, 04-08)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/); RT aprovado com S3 (RT-10 varredura de knob re-prepara, RT-11 set_patch do CLOUD em XIP) |
| /aliasing-auditor | – | nenhuma forma de onda nova; exigido no fechamento da fase 4 (04-09) |

### Skill Audit (Phase 4, 04-07)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/); RT aprovado com S3 (RT-08 corrigido, RT-09 documentado) |
| /aliasing-auditor | – | nenhuma forma de onda nova; exigido no fechamento da fase 4 (04-09) |

### Skill Audit (Phase 4, 04-06)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/); RT aprovado com S3 (RT-06 corrigido, RT-07 render inteiro [M0]) |
| /aliasing-auditor | – | nenhuma forma de onda nova; exigido no fechamento da fase 4 |

### Skill Audit (Phase 4, 04-05)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer, /embedded-systems | – | não exigidos: core/ e platform/ intocados; /embedded-systems opcional não usado (npiq bootou) |

### Skill Audit (Phase 4, 04-04)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer, /aliasing-auditor | ✓ | Task 1 e Task 2; RT aprovado com S3; aliasing em 04-04-EVIDENCE.md |

### Skill Audit (Phase 4, 04-03)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1; RT aprovado com S3 (RT-04 S1 memset corrigido). Reestruturação da Task 2 (cola fora de linha) não revista pela skill; regras conferidas à mão |
| /aliasing-auditor | – | nenhuma forma de onda nova; exigido no fechamento da fase 4 |

### Skill Audit (Phase 4, 04-02 Task 4)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | carregados; RT aprovado com S3 (RT-03 novo), 04-02-EVIDENCE.md |
| /aliasing-auditor | – | não recarregado: make alias-fm rodado de novo, relatórios idênticos aos da Task 2 |

### Skill Audit (Phase 4, 04-01)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | core/pitch novo: ambos carregados; RT aprovado com S3 (04-01-EVIDENCE.md) |
| /aliasing-auditor | – | exigido no fechamento da fase 4; nada aqui gera forma de onda (o seno é ferramenta de teste) |

### Skill Audit (Phase 3, 03-06)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | core/ mudou (Task 1); RT aprovado (S1 0, S2 0, S3 0), 03-06-EVIDENCE.md |
| /dataviz | ○ | opcional; regras do AC-18 checadas em check_stage_png.py |

### Skill Audit (Phase 3, 03-05)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | core/ mudou (Task 1): ambos carregados; relatório RT em 03-05-EVIDENCE.md (S2 corrigido, aprovado com S3) |

### Skill Audit (Phase 3, 03-07)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/): carregados; relatório RT em 03-07-EVIDENCE.md (S3 1 corrigida, aprovado) |

### Skill Audit (Phase 3, 03-04)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | – | não exigidos: core/ intocado (git diff --stat core/ vazio) |

### Skill Audit (Phase 3, 03-03)
| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ○ | não carregado em 03-03 (só em 03-02); verificações equivalentes feitas (independência de bloco, n = 0, silêncio, golden, sem alocação). Carregar antes do APPLY de 03-04 se tocar core/ |

### Git State
Last commit: 7245d8d (07-02 APPLY: Tasks 1-2 done, checkpoint pending); UNIFY commit follows
Branch: phase-1-recon
Feature branches merged: none

### Blockers/Concerns
- Firmware do Transporter limita escrita a 0x4000–0x92FFF mas não confere o ID da flash; só fm1t.py write confere. Nunca usar write/selftest-write/ramrun/runapp nem o web app
- Fase 1: M0 segurado (Carlos, 2026-12-12). Pendentes #8 (Pico em leitura) e #9. Carlos pode abrir o M0 sem a Pico testada, assumindo o risco (blackout em queda de energia durante escrita; nenhuma rota de escrita por Transporter testada em 0xB36014)
- Decisões abertas para Carlos: HANDOFF §12
- fm1t.py recusa flash 0xB36014: Pico só lê; fm1_transporter_recover.py do Unbricker aceita 0xB36014, feito para XIAO, nunca testado com Pico
- Dumps de flash contêm dados de fábrica da unidade (setor 0x93000, BT 0xE9000; key_mac 0xFF000 apagado nesta unidade — HANDOFF §10 ainda diz o contrário): privados, nunca no git
- [M0] Primeira instalação: objetos do template em 0xFC000 (globals Felucca, apagada de fábrica — sem perda) e 0xDC000/0xDE000 + atualizador 0xE0000–0xE4FFF (dentro do VM de configurações do V15 0x93000–0xE8FFF). Volta ao oficial = full-restore --image <dump próprio> (preferida) ou restore --verify-v15 + repair-settings --factory <dump próprio>. Corrigido 2026-12-12 (antes dizia que 0xFC000 era área de fábrica)
- fm1-base permite 396 MHz; decidido 360 MHz (Carlos, 2026-12-12)

## Session Continuity

Last session: 2026-12-28
Stopped at: 08-01 APPLY — sessão no aparelho parcial (idle/demo ok; W1 travou npiq_perf.py no PC)
Next action: /paul:resume no MacBook (ver .paul/HANDOFF-2026-12-28-mac.md): retomar DEVICE-TEST-08-01 no passo 3 com npiq_perf.py corrigido; decidir se W precisa do MIDI out desligado; rodar mutações restantes (live_tape em diante) no WSL
Resume file: .paul/HANDOFF-2026-12-28-mac.md
Git strategy: phase-1-recon (sem commits do Windows; saídas registradas no WSL)
Resume context:
- 07-06: SETUP (tela 5) no GLO: clean, tempo, clock auto/int, midi on/off, about; bits em settings_t.rsv[0] (SET_CLEAN 1, SET_CLK_INT 2, SET_MIDI_OFF 4), load mantém SET_BITS, grava parado e assentado, nova tentativa após falha (SU_FAILED); tempo_set(v, panel) no STAGE p2 KNOB 2 e na linha (1 BPM, 0,1 com SEL, gesto de undo, `ext` sob clock externo); midi off: midi_all_off + midi_take com tap vazio; clock int: RT/SPP contados; abertura ui/opening.[ch] (t por passada, 2 bandas/quadro, pulo mascarado; simulador só com `opening 1`); w = rot180 m; testes setup/opening/tempo/tempo_cmd.txt, check_app_sim same, mutate_setup 31/31
- Margens após 07-06: SRAM livre 12 384 (reserva 8 192); .app_ram 46 064 de 46 080 (16 B); imagem 284 788 B; custo inalterado
- 07-05: overlay ui_stage (ovl/hi/blk, ui_block 4x4, gate em ui_stage_band); app/npiq/layers.[ch] (8 tabelas LAYER, help[5][2], respiração 64 passos); legenda 300 ms, giro esconde; HOME tap na soltura, ajuda segurado; REC/SEL acendem a tabela; SAVE 1 Hz; testes legend/help/leds.txt, gen_layers_check (697), check_leds (+2 negativos), mutate_layers 38/38
- Margens após 07-05: SRAM livre 12 432 (reserva 8 192); .app_ram 46 064 de 46 080 (16 B); motor 24 572; custo inalterado; imagem 281 180 B
- 07-04: clock in (clockin.c: reta de 48 F8, lock P Kp 16, ±4 %/±0,5 %, zona 0,25 ms; start em stamp + D = 3 blocos; lost após 3 pulsos); npiq_render_start_at/npiq_seq_restart_at; fonte TAPE bus|usb (SOUND p2 KNOB 1), monitor TRACK 4 segue o bloco; SPP só via USB; TAPE 248 KiB
- Margens após 07-04: SRAM livre 12 464 (reserva 8 192; 6 144 p/ 07-05); .app_ram 46 064 de 46 080; motor 24 572 de 24 576; CPU: KIT+SEQ 3 069,1 de 3 071, UNALLOCATED 0, reserva 405 (8,2 %), MIDI 359,5 de 405; imagem 275 536 B
- 07-03: MIDI USB — tap no render (6 B/entrada, 24 por chamada), midi.c (linha linear L = 2 blocos, anel SPSC 64, reserva de offs), app_tick_fast XIP 4 pacotes; canais 1–4 = TRACKS, mapa em docs/MIDI.md (congelado p/ 1.0); clock de entrada só contado (midi_rt_in) → 07-04; PC 0–7 → load_ask
- Margens após 07-03: SRAM livre 8 208 (reserva 8 192: 16 B!); .app_ram 45 852 de 46 080; motor 24 568 de 24 576; custo MIDI 359,5 de 407 da reserva; imagem 269 244 B
- 07-01: SCENES A/B (scn[2] + morph no app, fonte de verdade de DRAG/JITTER/cents/WEAR/mutes; handover aplica por último e prende DRAG); mute no bloco SIGNAL (rampa); cents ±50 FM/CLOUD no evento da nota (route_cents) + npiq_pmod_set desloca nota soando; STAGE p2 KNOB 1 morph; OP5/OP6; REC+OP1–OP4 (KEYS e STEPS); scene_beat fb34ee15; ui +stage2-morph, stage-scenes
- 07-02: projetos em 8 slots (fm1-base A/B, 0xA0000 + 2·0x3000·k); formato v1 em docs/PROJECT-FORMAT.md (palavra 0x1993CD7B; mudar pattern.h/scene.h depois da 1.0 = major novo); SAVE toque/LAYER (branca k carrega, REC+k copia, soltar sem tecla = undo/redo); grava só parado 500 ms sem nota de KEYS, 1 apagamento/frame, slot 2 s após última troca; load_ask/save_ask servem ao Program Change da 07-03; tempo hoje só por "bpm N" no host (controle na 07-05)
- Margens após 07-02: .app_ram 45 784 de 46 080 (296 B); motor 24 564 (12 B); SRAM livre 9 520 (reserva 8 192); imagem 262 440 B
- Margens após 07-01: .app_ram 45 784 de 46 080 (296 B); motor 24 564 de 24 576 (12 B); SRAM livre 9 824; pool FM 848,6 = renúncia; KIT + SEQ 3 062,7 de 3 063
- 06-01: TAPE na TRACK 4 — linha int16 de 256 KiB a Fs/2 (5,94 s), grava o master depois do WEAR e antes do limitador, dub/input 0–100 %, varispeed 25–200 %, reverso, cabeça no inteiro 3 (T1), apagar O(1); tape_beat 206757f0
- 06-02: 8 fatias (nota & 7), salto com o crossfade da 06-01, ganho vel/127 em XF amostras; regras A1–A4, A7; tecla viva por key_req (npiq_note_push → npiq_tape_begin), teclas brancas w → fatia w & 7; STEPS na TAPE nota 48 + k & 7; boot sem passos na TRACK 4; tape_slices 32d9d299
- 06-03: cabeça de glitch (fl fluxo silencioso, rd soa), palavra glitch_req (npiq_glitch_push), G1–G6; ARP + brancas: 1 freeze, 2–6 repeat 1/4–1/64, 7 reverso, 8 meia; um LAYER por vez; contadores glitches/glitch_skips/glitch_late, glitch_mode/glitch_win para as telas; tape_glitch aac30ed1; mutantes 433/433
- 06-04: telas da TAPE — live_tape_scan (256 baldes de pico, 32 por ciclo de UI) e live_tape_fill (palavras volatile, posições presas); SOUND p1: carretéis (raio marcado ½ volta/s), régua 25–200 %, barras dub/input, onda do laço com 8 fatias, cabeças e janela do glitch; LANE 4 com onda pontilhada no eixo dos passos; carretel de status cinza/branco/vermelho (tape_rec 0/2/1) em caixas fixas; ui 90ef3054 (+4 cenas); SRAM livre 10 224
- 06-05: auditorias da fase 6 (P2 aceito, J1 pass, RT com S3, RT-01 escritor único para a fase 7); 06-06: fade de punch (pw em 32, cauda de 32 no disarm, rec IDLE), decimador roda tocando; tape_beat c88473b1, tape_slices 81ce2726, tape_glitch 0bad5489; stop/panic armado corta sem fade (aceito)
- Margens da fase 6: render ×2 9 695,8 contra 4 496 (216 %, M0); TAPE 1 199,9 (valores de .app_ram/motor/SRAM substituídos pela linha da 07-01 acima)
- Git strategy: branch phase-1-recon

---
*STATE.md — Updated after every significant action*
