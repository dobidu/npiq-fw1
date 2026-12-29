---
description: "Instrumento de quatro trilhas para o M-VAVE FM-1 em que todo parâmetro importante é um afastamento controlado de um ideal: do tempo, da afinação e da fidelidade."
type: Project
about: "npiq FW-1"
---

# npiq FW-1

Firmware autoral para o M-VAVE FM-1 — o FM-1 com o M de cabeça para baixo (e FW de firmware), assinado por npiq.
Fonte: `HANDOFF.md` v0.9 (2026-12-12; seções 1, 2, 4 e 6 abaixo copiadas da v0.8). Interface, operação, manual e código em inglês; planejamento em português, com os termos do vocabulário em inglês.

## What This Is

Firmware de quatro TRACKS (KIT, FM, CLOUD, TAPE) para o M-VAVE FM-1, construído sobre uma camada de plataforma aberta da cena, com aplicação e DSP próprios. Todo parâmetro importante é uma DEVIATION controlada da GRID em três eixos — TIME, PITCH e SIGNAL — e a interface mostra essa DEVIATION como gráfico de resíduo: a ZERO-LINE é a GRID, a distância até ela é a medida.

## Core Value

Um instrumento com ponto de vista estético em que o que se toca é o afastamento da grade — DRAG, JITTER, RICOCHET, TUNING, DRIFT, WEAR — medido, visível e tocável no palco e no estúdio.

## 1. Tese

A grade é só a referência. O instrumento é o quanto você se afasta dela.

A cena do FM-1 já tem groovebox, VA, DX7, 303/808/909, chopper de break e portes de Mutable em quantidade. Quase tudo é emulação de máquina clássica ou "mais engines". Falta um firmware com ponto de vista estético. npiq FW-1 é um instrumento de quatro trilhas em que todo parâmetro importante é um afastamento controlado de um ideal: do tempo, da afinação e da fidelidade.

Referências e o que cada uma pede da máquina:

| Referência | O que vira requisito |
|---|---|
| Aphex Twin | microafinação, FM metálico, ratchets acelerando/desacelerando, param-lock por passo, pads desafinados que respiram |
| Flying Lotus | microtiming por trilha (bumbo no lugar, caixa atrasada, chimbal adiantado), pump de sidechain exagerado, sujeira |
| Madlib | caráter de sampler barato: redução de bits/taxa, compressor que esmaga, loop regravado e picotado |
| Radiohead (fase Kid A) | polimetria entre trilhas, glide contínuo tipo ondes Martenot, stutter/glitch tocável |
| Pink Floyd | eco de fita que entra em auto-oscilação, evolução lenta, forma longa |
| Gaslamp Killer | peso, saturação, psicodelia — o master pode ser agressivo |

## 2. Vocabulário congelado

Termos em inglês, porque são os que aparecem na tela e no código. Usar com este sentido em código, telas, manual e documentos. Não criar sinônimos nem traduzir.

- **GRID** — a referência ideal: passo exato, 12-TET, sinal limpo.
- **DEVIATION** — afastamento mensurável da GRID. Sempre tem unidade (ms, cents, ou 0–100 % de WEAR).
- **DRAG** — desvio de tempo fixo por trilha, em ms ou fração de passo, positivo (atrasa) ou negativo (adianta).
- **JITTER** — desvio de tempo aleatório por nota, com semente. Semente fixa = "humano repetível"; semente livre = "vivo".
- **RICOCHET** — repetição de nota cujo intervalo segue a física de um corpo quicando (gravidade, restituição), com decaimento de intensidade e, opcionalmente, subida de altura.
- **DRIFT** — desvio lento e contínuo de altura por voz (passeio aleatório filtrado).
- **TUNING** — microafinação: 12 offsets em cents por classe de altura + nota de referência.
- **WEAR** — cadeia de degradação do sinal (bits, taxa, saturação, wow/flutter, ruído).
- **PUMP** — ducking das outras trilhas disparado por uma trilha-chave (pump).
- **TAPE** — buffer em RAM que regrava o próprio barramento (ou a entrada USB) e toca de volta com varispeed, reverso e fatias.
- **TRACK** — uma das 4 partes: KIT, FM, CLOUD, TAPE.
- **SCENE** — estado completo dos três desvios + mutes; duas cenas (A/B) com morph.
- **STAGE** — a tela principal: quatro faixas, uma por TRACK.
- **LANE** — o desenho de uma TRACK na tela: eixo horizontal = tempo (ou classe de altura, ou janela de sinal), linha central = GRID.
- **ZERO-LINE** — a linha central de uma LANE. Ponto sobre ela = sem DEVIATION.
- **LENS** — escala vertical da LANE em foco (±10, ±25, ±50 ms ou ±½ passo; ±50 cents), sempre indicada na tela.
- **LAYER** — conjunto de funções que as teclas assumem enquanto um botão está pressionado.

## Current State

| Attribute | Value |
|-----------|-------|
| Type | Application (firmware embarcado + harness de host) |
| Version | 0.0.0 |
| Status | 07-08 (acabamento no aparelho) antes da fase 8; M0 aberto 2026-12-28, npiq 07-07 no FM-1; M1 aprovado; 2.ª sessão (pacote 07-08) tudo ok |
| Last Updated | 2026-12-28 |

## Requirements

### Core Features

- **Desvio de TIME:** DRAG por TRACK e por instrumento do KIT, JITTER com semente, RICOCHET como tipo de passo, polimetria (comprimento 1–64 e divisor por TRACK), probabilidade/condições, param-locks (HANDOFF §5.2)
- **Quatro TRACKS:** KIT sintetizado (8 instrumentos), FM de 6 operadores, CLOUD (unísono desafinado com DRIFT), TAPE em RAM (HANDOFF §5.1)
- **Desvio de PITCH:** TUNING por TRACK (8 de fábrica + 8 de usuário, MTS via SysEx), DRIFT por voz, glide longo (HANDOFF §5.3)
- **Desvio de SIGNAL:** WEAR macro no master, PUMP, eco de fita com auto-oscilação, reverb em send, glitch tocável sobre a TAPE (HANDOFF §5.4)
- **Interface de resíduo:** STAGE com uma LANE por TRACK, ZERO-LINE = GRID, LENS indicada; seis telas em no máximo dois níveis; LAYERS com legenda na tela (HANDOFF §5.5)
- **Estúdio:** USB-MIDI OUT por TRACK com microtiming preservado; mapa fixo de CC (HANDOFF §5.5.6, §5.6)

### Validated (Shipped)
- ✓ Base, toolchain e app de teste no host e no alvo (fm1-base `146c05cb`, `app/hello`) — Phase 1
- ✓ Rota de recuperação: dump de fábrica verificado em dois lugares, wrapper só-leitura, roteiros de backup, chave e ida-e-volta — Phase 1
- ✓ (host) Esqueleto: core/ C99 determinístico com goldens, orçamentos (core/budget.h), ui/ por banda, app npiq no simulador — Phase 2
- ✓ (host) Desvio de TIME: sequenciador, KIT de 8 instrumentos, DRAG, JITTER, RICOCHET, STEPS/KEYS, telas TIME — Phase 3
- ✓ (host) Desvio de SIGNAL: barramento de mix com sends, limitador com peak hold de 5 ms, WEAR (6 estágios, macro), eco de fita com auto-oscilação (ADAA1 no laço), reverb FDN em send, PUMP; tela SIGNAL (resíduo com pico por grupo), desgaste visual + CLEAN SCREEN, guarda de estrobo; aliasing auditado e aceito — Phase 5
- ✓ (host) TAPE e glitch: linha int16 de 256 KiB a Fs/2 regravando o master depois do WEAR com dub, varispeed 25–200 %, reverso, 8 fatias no sequenciador, LAYER de glitch (freeze, repeat 1/4–1/64, reverso, meia velocidade), telas da TAPE, punch-in/out com fade; aliasing e RT auditados — Phase 6
- ✓ (host) Desvio de PITCH: TUNING (16 tabelas, MTS via SysEx nas 8 de usuário), DRIFT, glide, vibrato; FM próprio de 4 operadores e CLOUD; telas PITCH e SOUND; aliasing auditado e aceito — Phase 4

- ✓ (host) Persistência, MIDI e acabamento: SCENES A/B com morph, save/load versionado (8 slots, CRC, corte no meio), USB-MIDI IN/OUT com microtiming, clock externo USB/TRS, entrada USB na TAPE, legendas de LAYER e ajuda, SETUP e abertura; RT aprovado com S3 — Phase 7

### Active (In Progress)
- [ ] Endurecimento e 1.0 — Phase 8
- [ ] [M0] no aparelho: 02-05, 03-08 (M1), custo e escuta das fases 4 e 5, pressão das teclas e RAM real da fase 6, flash real / USB-MIDI / clock / áudio USB da fase 7

### Planned (Next)
Fases em `.paul/ROADMAP.md` (numeração PAUL 1–8 = HANDOFF 00–07). Passos que tocam o aparelho marcados **[M0]**.
- 1 Reconhecimento e segurança → **M0**
- 2 Esqueleto host-first
- 3 Relógio, sequenciador e KIT → **M1**
- 4 FM, CLOUD e desvio de tom
- 5 Desvio de sinal
- 6 TAPE e glitch
- 7 Persistência, MIDI e acabamento
- 8 Endurecimento e 1.0

### Out of Scope

#### 6. Fora de escopo na 1.0

Bluetooth MIDI; samples em flash ou cartão microSD; editor web; modo song além de encadear padrões; compatibilidade com projetos de outros firmwares; suporte a outros aparelhos (SMK-37 etc.); emulações nomeadas de máquinas clássicas.

Milestone pós-1.0 (não planejar agora): FORM — automações lentas de minutos, SCENES encadeadas, modo generativo.

## Constraints

### 4. Restrições e decisões de base

1. **[DECISÃO] Base: uma camada de plataforma aberta da cena, com aplicação e DSP próprios.** Candidatas, por ordem de preferência a confirmar na Fase 00: `fm1-base` (MPL-2.0; traz simulador de host e emulador de navegador rodando o mesmo código da aplicação), Dinghy (firmware mínimo com a infraestrutura pronta: update, resgate USB, USB-MIDI, USB áudio, painel, tela nova e antiga), e o HAL do Felucca (GPL-3.0; hoje sem manutenção ativa, usar como referência). Todas usam a toolchain Linux x86-64, que roda nativa no WSL2. Avaliar também o m-bootloader (acrescenta menu de recuperação e checagem antes do boot), pesando que a própria instalação dele tem risco de brick.
2. **[DECISÃO] Não usar o FM1 Open SDK da M-VAVE.** Build só em Windows x64, motor de som é binário fechado (`libfm1_engine.a`), e a combinação com código GPL de terceiros é juridicamente disputada.
3. **[DECISÃO] Licença do projeto: GPL-3.0-only.** Dependências admitidas: MIT, Apache-2.0, CC0, OFL. Registrar cada uma em `LICENSES/`.
   *(Atualizado em HANDOFF 0.9: MPL-2.0 admitida em 2026-12-12; base = fm1-base. Texto acima mantido literal da v0.8.)*
4. **Toolchain:** JieLi clang 4.0.1 para pi32v2 + JieLi AC79 SDK (tag `AC79NN_SDK_V1.2.1_2023-12-13`, Apache-2.0). Compilador antigo: escrever o núcleo em **C99**, sem depender de C++ moderno.
5. **Sem samples em flash** (slot de aplicação ≈ 581 KB). Toda percussão é sintetizada; o "sampler" é a TAPE em RAM, volátil.
6. **Host-first:** o núcleo DSP + sequenciador compila e roda no desktop sem nenhum header do SDK. O dispositivo é um adaptador fino. Nada vai para o hardware sem passar nos testes de host.
7. **Thread de áudio:** sem alocação, sem lock, sem I/O, sem flash, sem printf. Tela, flash e USB ficam fora dela (segundo núcleo ou tarefa de baixa prioridade — a Fase 0 define conforme a base).
8. **Orçamento de RAM (512 KiB no total) [DECISÃO inicial, medir na Fase 01]:** TAPE ≤ 256 KiB; tela ≤ 24 KiB (sem framebuffer inteiro, ver 5.5.8); o resto para vozes, eco, reverb, sequenciador e pilhas.
9. **Idioma:** tudo que é entregue está em inglês — textos de tela, manual (`docs/MANUAL.md`), mapa MIDI, README, nomes no código, comentários e mensagens de commit. Nenhuma string em português no binário.
9b. **Um núcleo só:** áudio na interrupção do DMA, interface no laço principal. A interface nunca bloqueia e nunca atrasa o áudio.
10. **Segurança de flash:** nunca escrever fora da região de aplicação; nunca tocar boot/loader; escrita de projeto com verificação e tolerante às duas variantes de flash.

### Boundaries herdados por todo PLAN (HANDOFF §11.8)

- Não alterar boot/loader.
- Não escrever em flash fora da API de persistência.
- Nenhuma dependência do SDK em `core/`.
- Nenhuma string de interface fora de `ui/strings.h`.
- Nada é gravado no aparelho antes do M0.

## Key Decisions

| Decision | Rationale | Date | Status |
|----------|-----------|------|--------|
| Nome: npiq FW-1 | FM-1 com o M invertido + FW de firmware; assinatura npiq | 2026-12-11 | Active |
| Base = fm1-base (charlesvestal) + felucca-bsp, commit fixado; `lcd_slow_newer = true`; sem rádios binários | Única com plat.h, host sim completo e emulador; mais mantida; trata flash/tela novas | 2026-12-12 | Active |
| MPL-2.0 admitida entre as licenças de dependência | Necessária para a base; compatível com GPL-3.0-only (MPL §3.3) | 2026-12-12 | Active |
| m-bootloader reavaliado só depois do M0 | Área de boot, 320 MHz, quebra Return to V15 | 2026-12-12 | Active |
| Recuperação: Unbricker primário; Pico só leitura | Transporter recusa flash 0xB36014; M-Flasher leu branco | 2026-12-12 | Active |
| Volta ao oficial = `full-restore --image <dump próprio>` | Firmware de fábrica ≠ pacote V15 público (0/143 setores) | 2026-12-12 | Active |
| M0 segurado; Carlos pode abrir sem a chave testada, assumindo o risco | Pico e adaptador ainda não chegaram; fase 2 é só host | 2026-12-12 | Done (aberto 2026-12-28) |
| M0 aberto sem a chave Pico (#8) | Decisão de Carlos ("sim"); AC-01 PASS no mesmo dia, volta por full-restore provada | 2026-12-28 | Active |
| Undo = SAVE segurado ≥ 1000 ms com sinal antes de soltar; 300–999 ms nada (D1-a, M0-UI-04) | Toque lento desfazia o tempo no aparelho | 2026-12-28 | Active |
| Valor do knob 1500 ms, mensagens 2000 ms (D2-a, M0-UI-01; HANDOFF 0.9.2) | 800 ms ilegível no painel real | 2026-12-28 | Active |
| HOME e FX navegam soltos em até 600 ms sem uso da LAYER; segurados mais = espiada (M0-UI-02) | Toque de 300–600 ms não navegava no painel; "qualquer duração" quebrava a espiada da 07-05 (AC-17). Recomendação de Claude na ausência de Carlos ("fazendo o recomendado") | 2026-12-28 | Active (a confirmar no aparelho) |
| Desenho de banda espera o DMA anterior (lcd_sync antes do canvas; M0-UI-05) | Banda rasgada no aparelho: duas linhas de tempo; o gfx.c do fm1-base já faz assim | 2026-12-28 | Active |
| Ato de abertura do M0 = ida e volta do AC-01 (`docs/M0-ROUNDTRIP.md`) | Prova instalação e retorno antes de código npiq | 2026-12-12 | Active |
| Efeito do clock na falha mul64 adiado para a fase 2 [M0] | Só mensurável no aparelho | 2026-12-12 | Active |
| Ferramentas do aparelho rodam no Windows nativo | Sem usbipd; backup com 20 s de espera após o softkey | 2026-12-12 | Active |
| Bloco de áudio 256 quadros | Padrão da base; 5,8 ms | 2026-12-12 | Active |
| DSP em float; int64 só em helper noinline + checagem mul64 | Falha da CPU com mul 64 bits perto de cargas | 2026-12-12 | Active |
| Não usar FM1 Open SDK | Só Windows, motor fechado, conflito com GPL | 2026-12-11 | Active |
| Licença GPL-3.0-only | Deps MIT/Apache-2.0/CC0/OFL em `LICENSES/` | 2026-12-11 | Active |
| Núcleo em C99, host-first | Compilador clang 4.0.1 antigo; testes no desktop antes do aparelho | 2026-12-11 | Active |
| Planejar para um núcleo | Segundo núcleo beta, não funciona em todas as unidades | 2026-12-11 | Active |
| Interface e operação em inglês | Decisão de Carlos | 2026-12-11 | Active |
| Interface em faixas lineares; medição + psicodélico; palco e estúdio com Ableton | Decisões de Carlos (HANDOFF §5.5) | 2026-12-11 | Active |
| FM = motor próprio de 4 operadores em C99 | msfa é C++ e caro para o AC791N | 2026-12-13 | Active |
| Fases 2–5 avançam no host antes do M0/M1, passos de aparelho marcados [M0] | Risco aceito por Carlos | 2026-12-13 | Active |
| Aliasing restante da fase 4 aceito (FM cap ligado, CLOUD por tabela, chimbais do KIT) | Patches de fábrica passam; correções movem goldens ou custam ciclos sem orçamento | 2026-12-20 | Active |
| MTS: scale/octave → user1; programa 0–7 → user1–8; device ID não filtrado | 8 tabelas de usuário; só USB | 2026-12-20 | Active |
| Aliasing restante da fase 5 aceito (limitador 1 kHz, laço do eco na medida da grade, saturação do WEAR ADAA1 4/16); 2× com crossfade documentado | Render ×2 já em 183 %; (b) custaria +818 ciclos ×2 | 2026-12-23 | Active |
| Eco: ADAA1 no laço, repetições mais escuras aceitas sem mudar o tom | Perda cos(πf/(Fs/2)) prevista; combina com fita | 2026-12-23 | Active |
| NPIQ_RAM_RAMCODE 45 056 → 45 568 | .app_ram 45 324 após 05-07; SRAM com 274 848 B livres | 2026-12-23 | Active |
| Meia velocidade sob TAPE lenta (P2) aceita, sem limite a 25 % | Imagens do Hermite (T2) com o mesmo nível em qualquer velocidade; o limite só mudaria a frequência (06-05) | 2026-12-26 | Active |
| Entrada USB da TAPE na fase 7, junto do USB-MIDI | Mesmo trabalho de driver; HANDOFF §12 #4 (06-05, 2a) | 2026-12-26 | Active |
| Custo da TAPE (1 147 %; render ×2 214 %) decidido no M0 | Calibração antes de otimizar, como fases 4–5 (06-05, 3a) | 2026-12-26 | Active |
| Punch-in/out da TAPE corrigido na 06-06 antes de fechar a fase 6 | Armar no meio do loop grava degrau 5× o limite de reinício (R4, 06-05, 4a) | 2026-12-26 | Done (06-06: 0,00520) |
| Fade de punch de 32 com cauda no disarm (rec IDLE); decimador roda sempre que a TAPE toca | R4 sem degrau; enum de rec intocado para o app | 2026-12-26 | Active |
| Stop/panic com a TAPE armada segue cortando a escrita sem fade | Cauda exigiria rodar parada; panic é emergência (06-06, Carlos) | 2026-12-26 | Active |

## Success Metrics

| Metric | Target | Current | Status |
|--------|--------|---------|--------|
| Portão M0 | Base escolhida, toolchain WSL2, [VERIFICAR] da §3 resolvidos, backup de fábrica, recuperação testada (AC-01) | Aberto 2026-12-28 sem #8; AC-01 PASS | Done |
| Portão M1 | Batida de 4 trilhas com DRAG, JITTER e RICOCHET no aparelho, sem falha de áudio, balanço aprovado de ouvido por Carlos | Aprovado 2026-12-28 (B1: "1min tocando sem corte") | Done |
| Critérios de aceite | AC-01 a AC-25 (`ACCEPTANCE.md`) | - | Not started |
| Determinismo de render | WAV bit a bit idêntico com semente fixa (AC-02) | - | Not started |
| CPU | Pior caso abaixo do teto da fase 2, sem underrun em 30 min (AC-09) | - | Not started |

## Tech Stack / Tools

| Layer | Technology | Notes |
|-------|------------|-------|
| Hardware | M-VAVE FM-1, SoC JieLi AC791N (pi32v2) a 360 MHz, 512 KiB SRAM, flash 1 MiB | Um núcleo; unidade de Carlos: flash 0xB36014 (UC25HQ80) e tela nova |
| Toolchain | JieLi clang 4.0.1 + AC79 SDK `AC79NN_SDK_V1.2.1_2023-12-13` | Linux x86-64, nativo no WSL2 |
| Linguagem | C99 | `core/` sem headers do SDK |
| Plataforma | fm1-base + felucca-bsp (MPL-2.0) | Atrás de `platform/`; commit fixado; Dinghy plano B |
| FM | Motor próprio de 4 operadores em C99 (`core/voice/fm.c`) | Decidido por Carlos 2026-12-13 (HANDOFF §12 #3) |
| Host | `host/` harness: WAV, golden files, PNG de telas | CI com compilador moderno + build do alvo |
| Recuperação | MvaveFM1Unbricker (primário); Pico RP2040 + FM-1 Transporter (só leitura) | Sem M-Flasher; m-bootloader reavaliado após M0 |
| MIDI | USB full-speed, TRS IN | BLE fora de escopo na 1.0 |

## Specialized Flows

See: .paul/SPECIAL-FLOWS.md

Quick Reference:
- /dsp-implementer → DSP em `core/` (required)
- /rt-safety-reviewer → código da thread de áudio (required)
- /aliasing-auditor → fases 4 e 5 (required)
- /plugin-test-harness → harness de host, fase 2 (required)
- /embedded-systems → `platform/`: ISR, DMA, flash (required)
- /paper-to-plugin-scout, /impeccable, /dataviz → optional

## Links

| Resource | URL |
|----------|-----|
| Fonte do projeto | `HANDOFF.md` (raiz) |
| Critérios de aceite | `ACCEPTANCE.md` (raiz) |
| Instruções para Claude | `CLAUDE.md` (raiz) |
| Referências | HANDOFF §10 |

---
*Created: 2026-12-12*
*Last updated: 2026-12-28 after Phase 7 (host)*
