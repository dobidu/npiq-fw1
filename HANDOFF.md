# HANDOFF — npiq FW-1 (firmware autoral para M-VAVE FM-1)

Versão 0.9.2 · 2026-12-28 · insumo para `/paul:init` e para a primeira rodada de `/paul:discuss` + `/paul:research`. Mudanças da 0.9 na seção 13; evidências em `.paul/phases/01-reconhecimento-e-seguranca/RESEARCH.md`.
Nome: **npiq FW-1** — o FM-1 com o M de cabeça para baixo (e FW de firmware), assinado por npiq. O título de trabalho anterior foi abandonado. **Interface, operação, manual e código em inglês**; este handoff e o planejamento continuam em português, com os termos do vocabulário em inglês.

Convenção deste documento: **[FATO]** = levantado em fonte pública (seção 10); **[VERIFICAR]** = não confirmado, a Fase 0 resolve; **[DECISÃO]** = escolha de projeto, pode ser revista por Carlos.

---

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

## 3. Hardware-alvo

| Item | Estado |
|---|---|
| SoC JieLi AC791N (família WL82/AC79), dual-core pi32v2 com FPU de precisão simples. O segundo núcleo é considerado beta e não funciona em todas as unidades: **planejar para um núcleo** | [FATO] |
| Clock 360 MHz com o bootloader de fábrica (24 MHz → PLL1 540 MHz → 2/3), lido em registradores: 8.160 ciclos por amostra em um núcleo. O m-bootloader 1.2 baixava para 320 MHz (≈ 7.253 ciclos); as versões atuais (2.4, 3.0) mantêm 360/180/60 MHz como a V15 (pesquisa 2026-12-12). Ajustável até 396 MHz, fora de produção | [FATO] |
| RAM: 512 KiB de SRAM interna, sem RAM externa | [FATO] |
| Flash SPI NOR de 1 MiB, variantes Puya P25Q80 e UC25HQ80; slot de aplicação ≈ 581 KB; área de dados ≈ 292 KiB | [FATO] |
| Áudio: I2S (ALNK0) para DAC externo sem configuração, 24 bits estéreo; taxa real 44.117,647 Hz (24 MHz/544); **bloco de 256 quadros (≈ 5,8 ms) [DECISÃO 2026-12-12]**; render na interrupção de meio-buffer do DMA | [FATO] |
| Tela: IPS 240×240, ST7789V, RGB565, SPI com DMA. A 12 MHz, quadro inteiro = 115.200 bytes ≈ 77 ms, isto é, ≈ 13 fps no máximo. Unidades novas pedem a sequência completa de init da V15 (na ordem da M-VAVE) e SPI a 12 MHz; com init mínimo ficam com cor lavada ou em branco. Painéis antigos aceitam a mesma sequência | [FATO] (o teto de fps é cálculo, não medição) |
| Variantes de flash: Puya P25Q80H `0x856014` (antigas) e UCUN UC25HQ80 `0xB36014` (vendidas desde o outono de 2026); só o byte de fabricante do JEDEC muda. Firmware que só aceita `0x856014` perde o save no chip novo | [FATO] |
| **Unidade de Carlos (lido em 2026-12-12 com MvaveFM1Unbricker `info`):** chave do chip 0x980F; flash ID **0xB36014** (variante nova, UC25HQ80, 1 MiB, tipo 0x03); logo M-VAVE sob a tela (variante nova de tela). Firmware de fábrica **V15** (`softkey` em 2026-12-12: `FM-1_015 = M-VAVE stock firmware V15`): o retorno ao oficial é `restore --verify-v15`, só a região de firmware, sem tocar a área de boot. O `softkey` por USB-MIDI funciona no firmware de fábrica desta unidade, então backup e restauração só com cabo estão disponíveis enquanto houver firmware rodando. Consequências: `lcd_slow_newer = true` é obrigatório (SPI da tela a 12 MHz); o `write` do FM-1 Transporter recusa este chip, então a Pico serve só para entrar no modo download e ler; a variante antiga (`0x856014`) fica coberta por teste de host com driver simulado (AC-11) | [FATO] |
| 7 encoders com detente (sem fim): SELECT, ALGORITHM, PRESETS, KNOB 1–4; quadratura A/B na matriz de teclas, 1 detente = 4 transições. Potenciômetro MASTER de 10 bits (PB6, ADC canal 4) | [FATO] |
| Encoders **não** têm clique (push) | [FATO] |
| 14 botões com LED: FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC, OCT−, OCT+. LED de transporte em duas cores (verde + vermelho/âmbar) | [FATO] |
| 27 teclas (F3–G5): 16 brancas e 11 pretas. **Velocity 1–127 em todas; pressão 0–127 nas 20 mais graves (F3–C5)**. Cada tecla tem LED próprio, independente da tecla | [FATO] |
| LEDs multiplexados na matriz (dois 74HC595, 11 colunas, duty máx. ≈ 1/11), sem PWM de hardware. Níveis por LED: apagado, glow (um só nível para toda a camada fraca), mid (frame-skip) e aceso; respiração por dithering | [FATO] |
| Cor dos LEDs: brancos nas teclas e botões; REC vermelho; PLAY bicolor | [FATO] (acionamento) · provável (cores; conferir a olho) |
| Painel (confirmado por foto): à esquerda da tela, MASTER e SELECT na fileira de cima, PRESETS e ALGORITHM na de baixo, OCT−/OCT+ abaixo. À direita, KNOB 1–4 em fileira na altura do topo da tela; abaixo deles, grade 6×2: FX SEL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY-STOP REC | [FATO] |
| Teclas pretas têm legenda impressa, em grupos 3-2-3-2-1: OP1 OP2 OP3 · OP4 OP5 · OP6 PIT GLO · MONO POLY · (sem legenda). Cada tecla tem uma fenda de luz | [FATO] |
| Pontos impressos entre as teclas brancas marcam Dó e Fá (depois da 4ª, 7ª, 11ª e 14ª), não grupos de 4 passos | [FATO] |
| Pequeno orifício entre os botões ENV e LFO: na PCB, sob ele, só R58 e R5 — sem microfone, sensor ou chave. Provavelmente mecânico. Não há botão de reset; o único reset é PB1 em nível baixo por 8 s, inacessível pelo painel | [FATO] (Carlos, 2026-12-12: lanterna não mostra nada sob o orifício; manual não cita microfone) |
| Alto-falante, saída estéreo 3,5 mm (detecção de fone em PB5); o falante é mudo só pela chave do jack, sem GPIO | [FATO] |
| MIDI: USB full-speed, TRS IN (UART 31.250 baud), BLE | [FATO] |
| USB áudio é viável (Felucca, Melodee e Dinghy implementam) | [FATO] |
| **Não há** entrada de áudio analógica nem microfone (DAC sem ADC; codec interno do SoC não ligado). Única entrada de áudio = USB (UAC1) | [FATO] |
| Bateria legível por ADC (PB1, canal 3); flags de carga disponíveis | [FATO] |
| Um único banco de flash e nenhum botão de recovery no bootloader de fábrica; modo download só por soft key SysEx `F0 22 24 35 7D F7` com o firmware rodando, ou pela chave USB_KEY | [FATO] |
| **Falha da CPU** (não do compilador): multiplicação 32×32→64 inline perto de cargas de 16 bits (e, raramente, 32 bits) às vezes deixa um bit errado num registrador; vista a 360 MHz; causa raiz desconhecida. Contorno = cada multiplicação num helper `noinline` (regra em §4.11) | [FATO] (relato) · efeito do clock: adiado para a fase 2 [M0] (decisão de Carlos, 2026-12-12; até lá, regra §4.11 vale sempre) |

## 4. Restrições e decisões de base

1. **[DECISÃO 2026-12-12] Base: `fm1-base`** (https://github.com/charlesvestal/fm1-base, MPL-2.0), fixado num commit, com o submódulo `felucca-bsp` (https://github.com/hugelton/felucca-bsp, MPL-2.0). A aplicação só enxerga `include/plat.h`; o mesmo código roda no aparelho, no simulador de host (WAV, PNG, teclas, encoders, LEDs, MIDI, flash) e no navegador. Configuração obrigatória: `lcd_slow_newer = true`; nada de BT/WiFi binários da JieLi (`ble`/`wifi` desligados ou pilhas próprias). `plat.h` é beta e muda antes da 1.0 do fm1-base: atualizar o commit só por decisão explícita. Plano B: Dinghy (GPL-3.0-only). Felucca: referência de DSP e de testes de regressão. **m-bootloader: reavaliar depois do M0** (reescreve a área de boot e quebra o "Return to V15" da família Felucca; nas versões atuais mantém 360 MHz e funciona na flash 0xB36014; a instalação é uma escrita única e não atômica na área de boot: `.paul/research/m-bootloader-2026-12-12.md`).
2. **[DECISÃO] Não usar o FM1 Open SDK da M-VAVE.** Build só em Windows x64, motor de som é binário fechado (`libfm1_engine.a`), e a combinação com código GPL de terceiros é juridicamente disputada.
3. **[DECISÃO] Licença do projeto: GPL-3.0-only.** Dependências admitidas: MIT, Apache-2.0, CC0, OFL e **MPL-2.0** (acrescentada em 2026-12-12 para a base; combinação com GPL-3.0-only permitida pela MPL §3.3, desde que o arquivo não traga o aviso "Incompatible With Secondary Licenses"). Registrar cada uma em `LICENSES/`.
4. **Toolchain:** JieLi clang 4.0.1 para pi32v2 + JieLi AC79 SDK (tag `AC79NN_SDK_V1.2.1_2023-12-13`, Apache-2.0). Compilador antigo: escrever o núcleo em **C99**, sem depender de C++ moderno.
5. **Sem samples em flash** (slot de aplicação ≈ 581 KB). Toda percussão é sintetizada; o "sampler" é a TAPE em RAM, volátil.
6. **Host-first:** o núcleo DSP + sequenciador compila e roda no desktop sem nenhum header do SDK. O dispositivo é um adaptador fino. Nada vai para o hardware sem passar nos testes de host.
7. **Thread de áudio:** sem alocação, sem lock, sem I/O, sem flash, sem printf. Tela, flash e USB ficam fora dela (segundo núcleo ou tarefa de baixa prioridade — a Fase 0 define conforme a base).
8. **Orçamento de RAM (512 KiB no total) [DECISÃO inicial, medir na Fase 01]:** TAPE ≤ 256 KiB; tela ≤ 24 KiB (sem framebuffer inteiro, ver 5.5.8); o resto para vozes, eco, reverb, sequenciador e pilhas.
9. **Idioma:** tudo que é entregue está em inglês — textos de tela, manual (`docs/MANUAL.md`), mapa MIDI, README, nomes no código, comentários e mensagens de commit. Nenhuma string em português no binário.
9b. **Um núcleo só:** áudio na interrupção do DMA, interface no laço principal. A interface nunca bloqueia e nunca atrasa o áudio.
10. **Segurança de flash:** nunca escrever fora da região de aplicação; nunca tocar boot/loader (`0x0–0x3FFF`, o único passo capaz de quebrar toda a rota de recuperação); escrita de projeto com verificação e tolerante às duas variantes de flash. Dumps de flash são privados (os últimos 4 KiB, em `0xFF000`, guardam dados de fábrica da unidade): nunca vão para o git e nunca se restaura o dump de outra unidade.
11. **[DECISÃO 2026-12-12] Multiplicação de 64 bits:** o núcleo DSP é em `float`. Toda multiplicação `int64` em `core/` fica num helper `noinline`, e a checagem `mul64_near_loads` do build do fm1-base roda no build do alvo com aviso tratado como erro.

## 5. Arquitetura

```
core/        C99 puro, sem SDK         → compila em host, WASM e alvo
  clock/     relógio de alta resolução, DRAG, JITTER, RICOCHET, polimetria
  seq/       padrões, passos, param-locks, probabilidade, SCENES
  tune/      TUNING, DRIFT, glide
  voice/     KIT, FM, CLOUD
  tape/      TAPE
  wear/      WEAR, PUMP, eco, reverb
  mix/       soma, ganho, limitador de saída
platform/    adaptador do alvo (HAL da base escolhida): áudio, teclas, knobs, tela, flash, USB, TRS
host/        harness: render para WAV, testes, golden files, medição de custo
ui/          telas e mapeamento de controles (depende de core + interface de platform)
tools/       build, empacotamento, instalação
```

### 5.1 As quatro TRACKS

| Trilha | Motor | Vozes (alvo) | Papel |
|---|---|---|---|
| KIT | 8 instrumentos de percussão sintetizados (bumbo e tons por seno com pitch-envelope e FM, caixa tom+ruído, chimbais por FM metálico, palma, clique) | 8 mono | Batida; fonte padrão da PUMP |
| FM | 6 operadores. Avaliar `msfa`/Dexed (Apache-2.0), já provado neste hardware, com importação de SysEx DX7 | 4–6 | Baixo, sinos, leads |
| CLOUD | Osciladores desafinados em unísono com DRIFT por voz + filtro; ataque e release longos | 4 | Pads, drones |
| TAPE | Buffer em RAM do barramento master ou da entrada USB. Mono, com taxa e bits reduzidos (por falta de RAM e por estética); alvo ≥ 4 s dentro de 256 KiB | 1 mono | Loop regravado, fatiado, varispeed, reverso |

Contagens de voz são alvo; o número final sai do orçamento de CPU medido na Fase 1.

### 5.2 Desvio de TIME (o coração do projeto)

- Relógio interno com resolução de pelo menos 1/384 de tempo; eventos agendados com precisão de amostra dentro do bloco.
- **DRAG** por trilha e, dentro do KIT, por instrumento (é o que dá bumbo reto + caixa atrasada + chimbal apressado). Faixa: ±1/2 passo.
- **JITTER** por trilha, 0–100 %, com semente por padrão e chave fixo/vivo.
- Swing clássico existe, mas é só um caso particular de DRAG em passos pares.
- **Polimetria:** comprimento (1–64) e divisor de relógio independentes por trilha.
- **RICOCHET** como tipo de passo: parâmetros gravidade, restituição, nº máx. de quiques, queda de intensidade, subida de altura. Direção normal (acelera) ou invertida (desacelera).
- Probabilidade por passo e condições simples (1:2, 2:2, 1:4, só-em-fill).
- Até 16 param-locks por padrão [DECISÃO inicial; rever com a RAM real].

### 5.3 Desvio de PITCH

- **TUNING:** 8 tabelas de fábrica (12-TET, entonação justa, pitagórica, mesotônica, e quatro autorais a definir por Carlos) + 8 de usuário. Recepção por MIDI Tuning Standard (bulk/single note) via SysEx.
- TUNING por trilha: FM pode estar em justa enquanto CLOUD fica em 12-TET.
- **DRIFT** por voz: profundidade em cents e velocidade.
- Glide contínuo em modo mono-legato com tempo longo (até vários segundos) e vibrato com atraso de entrada.
- Unísono desafinado na CLOUD (espalhamento em cents).

### 5.4 Desvio de SIGNAL

- **WEAR** no master, um knob macro 0–100 % que percorre, nesta ordem: saturação suave → redução de taxa → redução de bits → wow/flutter → ruído/crepitação gerados proceduralmente → compressor de razão alta. Cada estágio também editável isoladamente.
- **PUMP:** envelope de ducking disparado pelo bumbo do KIT (ou outra chave), profundidade e release ajustáveis, roteável por trilha.
- **Eco** de fita: linha de atraso modulada, filtro no laço, realimentação acima de 100 % com saturação (auto-oscilação controlada).
- **Reverb** longo, barato (FDN pequeno ou Schroeder), só em send.
- **Glitch tocável:** com um modificador pressionado, as teclas viram gestos sobre a TAPE — congelar, repetir 1/4–1/64, reverso, meia velocidade. Solta a tecla, volta ao fluxo.
- Toda não-linearidade (saturação, bitcrush, FM com feedback alto) passa por auditoria de aliasing antes de ser aceita; o aliasing que ficar tem de ser escolha, não acidente.

### 5.5 Interface

Decisões de Carlos (2026-12-11): imagem central em **faixas lineares**; linguagem visual **instrumento de medição + psicodélico saturado**; uso principal em **palco** e em **estúdio com o Ableton**; **rótulo curto sempre visível, valor exato só enquanto gira**.

#### 5.5.1 Ideia única

Toda tela é um gráfico de resíduo. A ZERO-LINE horizontal é a GRID; a distância de cada ponto até ela é o DEVIATION, na unidade certa e em escala indicada. A mesma gramática serve aos três eixos:

| Tela | Eixo horizontal | Distância da ZERO-LINE |
|---|---|---|
| STAGE / TIME | passos do padrão | ms adiantado (acima) ou atrasado (abaixo) |
| PITCH | 12 classes de altura | cents acima ou abaixo do 12-TET |
| SIGNAL | janela de tempo do áudio | diferença entre o sinal limpo e o desgastado |

Padrão quantizado = fila reta de pontos sobre a linha. Batida "bêbada" = constelação. Isso é o que nenhum firmware da cena mostra: eles desenham o valor nominal, ou criaturas e cenários; aqui a imagem é a medida.

#### 5.5.2 Linguagem visual

- **Medição:** fundo preto; retícula e ZERO-LINE em linhas de 1 px, cinza; marcas de régua nos tempos fortes; escala da LENS escrita no canto da faixa; números com unidade (ms, ct, %).
- **Psicodelia:** o dado é saturado. Uma cor por TRACK: KIT laranja `#FF7A00`, FM ciano `#00E5FF`, CLOUD magenta `#FF2BD6`, TAPE verde-ácido `#C6FF00`. Texto em branco `#FFFFFF`, retícula `#3A3A3A`, faixa fora de foco a 40 % do brilho.
- **A tela se desgasta com o som.** O valor de WEAR governa o desenho do dado: até 33 %, traço limpo; de 33 a 66 %, rastro em faixas de gradiente atrás dos pontos e erro de registro (o ponto redesenhado 1–2 px ao lado em cor complementar); de 66 a 100 %, ondulação por linha de varredura, rotação de paleta e retícula de pontilhado. **Retícula, ZERO-LINE e texto nunca se desgastam**: mede-se sempre, só o dado derrete.
- Posição fixa é a pista redundante: KIT sempre na primeira faixa, TAPE sempre na quarta. Cor nunca é a única informação.
- Sem piscar área grande mais de 3 vezes por segundo. Opção CLEAN SCREEN no menu desliga todo o efeito de desgaste visual.
- **Vermelho é reservado** (`#FF2A2A`): só gravação e trava por passo. Nenhum outro elemento usa vermelho, em nenhuma tela.
- **Tipografia:** uma fonte bitmap própria, monoespaçada, em dois tamanhos — rótulo em minúsculas com altura-x de 8 px (12 px no total) e algarismo grande de 24 px. Tudo na tela em minúsculas. Desenhar b/q, d/p e n/u como rotações exatas de 180° uma da outra: é a assinatura npiq e custa poucos KB de flash. Abertura: "bidu" gira e vira "npiq", depois "FM-1" vira "FW-1".
- **Tudo que o usuário lê está em inglês:** rótulos, pictogramas com texto, legendas de LAYER, ajuda, menu SETUP e mensagens. Rótulos em minúsculas, até 6 letras: drag, jitter, length, div, chance, rico, tuning, drift, glide, unison, wear, pump, echo, reverb. No ricochete: grav, bounce, count, decay. Unidades: ms, ct, %, bpm. (Os termos do vocabulário ficam em maiúsculas no código e nos documentos; na tela, minúsculas.)

#### 5.5.3 Malha da tela

Seis bandas horizontais de 240×40 px, sempre nas mesmas posições:

```
 y   0 ┌────────────────────────────────────────┐
       │ drag     jitter   length   div         │  banda de knobs: KNOB 1–4
    40 ├────────────────────────────────────────┤
       │ kit    ──●──●────●──●────●───●───      │  faixa 1
    80 ├────────────────────────────────────────┤
       │ fm     ──●─────●───────●──────●──      │  faixa 2
   120 ├────────────────────────────────────────┤
       │ cloud  ──●━━━━━━━━━━──────●━━━━━━━      │  faixa 3
   160 ├────────────────────────────────────────┤
       │ tape   ▁▃▆█▆▃▁▁▃▆█▆▃▁  (onda + fatias) │  faixa 4
   200 ├────────────────────────────────────────┤
       │ 118  ▶ ● a  usb   (pictogramas fixos)  │  banda de status
   240 └────────────────────────────────────────┘
```

- A banda de knobs fica no topo porque KNOB 1–4 estão em fileira à direita da tela, na altura do topo dela: rótulo e knob ficam na mesma linha de visão, na mesma ordem.
- Banda de status (base): BPM em algarismo grande e uma fileira de **pictogramas fixos**, cada um sempre no mesmo lugar, que só acendem ou apagam como segmentos de LCD: tocando, gravando (vermelho), SCENE A/B, clock (int/usb/trs) travado, mute de cada TRACK, trava por passo ativa, TAPE gravando, bateria baixa. Nada nessa banda muda de posição, nunca.
- Bandas 1–4: uma LANE por TRACK. Em todas, a nota aparece na posição horizontal real. Na LANE em foco a LENS amplia o desvio no eixo vertical (±18 px úteis) e um fio de 1 px liga o ponto à ZERO-LINE. JITTER é a largura de um halo; RICOCHET é a série de pontos decrescentes; probabilidade é o preenchimento do ponto (cheio, meio, vazado); nota muda = contorno.
- Banda de knobs (topo): quatro colunas, na mesma ordem de KNOB 1–4. Rótulo sempre visível; ao girar, a coluna troca para o valor em algarismo grande com unidade e volta ao rótulo 1500 ms depois de parar (0.9.2; era 800 ms, ilegível no painel real).
- O cursor de reprodução anda por passo (não desliza) e é repetido nos LEDs das teclas brancas, que são o indicador de tempo real.

#### 5.5.4 Telas (no máximo dois níveis)

| Botão | Tela | Bandas 1–4 mostram | KNOB 1–4 (página 1) |
|---|---|---|---|
| HOME | STAGE | as quatro TRACKS, desvio de tempo | DRAG, JITTER, comprimento, divisor da TRACK em foco |
| ENV | TIME | a TRACK em foco aberta (no KIT: bumbo, caixa, chimbais, resto) | DRAG, JITTER, chance, RICOCHET do instrumento |
| LFO | PITCH | 12 classes de altura; notas soando acendem e vagam com a DRIFT | TUNING, DRIFT, glide, unísono |
| FX | SIGNAL | resíduo do sinal + curva da PUMP | WEAR, PUMP, eco, reverb |
| EDIT | SOUND | figura do motor da TRACK em foco (na TAPE: carretéis, onda e fatias) | quatro parâmetros do motor por página |
| GLO | SETUP | única tela em lista; linhas altas | navegação |

Segundo toque no mesmo botão = página 2 dos knobs daquela tela. Não existe terceiro nível.

ENV, LFO, FX e EDIT funcionam como as quatro teclas de módulo do OP-1: quatro vistas da mesma TRACK, sempre na mesma ordem, em qualquer TRACK.

#### 5.5.5 Controles

- **Os três encoders da esquerda são sempre os três desvios da TRACK em foco**, em ordem de leitura: SELECT (em cima) = TIME, PRESETS (embaixo, à esquerda) = PITCH, ALGORITHM (embaixo, à direita) = SIGNAL. MASTER, ao lado de SELECT, é o volume. Com **SEL pressionado**, voltam a valer as legendas impressas: SELECT escolhe a TRACK, PRESETS o padrão, ALGORITHM o som. Sem SEL é o sentido npiq; com SEL, o sentido de fábrica.
- Encoders são sem fim: não há salto de valor nem soft-takeover. Um detente = uma unidade (1 ms, 1 cent, 1 %), com aceleração por velocidade de giro. A pesquisa sobre groove indica que o efeito bom mora nos desvios pequenos e piora quando exagerado, então a resolução fina fica perto do zero.
- MASTER = volume final, depois do limitador.
- PLAY, REC, SAVE, HOME, SEQ, FX e EDIT fazem o que está impresso. SAVE segurado = desfazer um passo (0.9.2: segurado 1 s ou mais, sem tecla, com o aviso `undo` na tela antes de soltar; soltar entre 300 ms e 1 s não faz nada). OCT−/OCT+ = oitava ao tocar, página anterior/seguinte em STEPS, voltar/confirmar em SETUP.
- **Teclado em dois modos, alternados por SEQ:**
  - KEYS — as teclas tocam a TRACK em foco, com velocity; a pressão das 20 teclas graves vai para um destino por TRACK (padrão: profundidade da DRIFT).
  - STEPS — as 16 teclas brancas são os 16 passos da página; LED aceso = passo com nota, LED forte = cursor. Como os pontos impressos não marcam os tempos, os LEDs das brancas 1, 5, 9 e 13 ficam em brilho fraco como guia. As pretas seguem a legenda impressa onde ela ajuda: OP1–OP4 escolhem a TRACK 1–4 (kit, fm, cloud, tape); OP5 e OP6 escolhem a SCENE a e b; MONO = passo normal, POLY = passo de acorde, a última (sem legenda) = passo RICOCHET; PIT e GLO ficam reservadas. As páginas de 16 passos trocam em OCT−/OCT+.
- **Trava por passo:** segurar uma tecla branca em STEPS e girar um encoder grava aquele valor só naquele passo. Com o encoder de TIME, desloca o passo no tempo; a LANE mostra o ponto saindo da ZERO-LINE enquanto gira.
- **LAYERS:** segurar ARP = gestos de glitch sobre a TAPE nas teclas (congelar, repetir, reverso, meia velocidade), com a pressão da tecla como intensidade. Segurar REC = apagar/silenciar. Segurar SEL = foco e mute de TRACK nas pretas.
- **Isolar no KIT:** a faixa do KIT mostra todos os instrumentos de uma vez; segurar a tecla de um instrumento mostra só ele enquanto durar o toque.
- **Ajuda:** segurar HOME sobrepõe à tela atual o nome de cada elemento e de cada knob.
- **Legenda de LAYER:** 300 ms depois de segurar um botão, as bandas 1–4 mostram só as teclas que fazem algo e o que fazem, em blocos grandes; os LEDs dessas teclas acendem. Soltou, some. Nenhuma combinação fica escondida no manual.
- LEDs: três estados por tecla ou botão (apagado, fraco, forte). O que pode ser apertado respira devagar; nada pisca rápido. No hardware: fraco = glow (um só nível compartilhado por todos os LEDs fracos), forte = aceso; a respiração usa dithering/frame-skip.

O mapa físico exato (qual encoder da esquerda é qual, quais pretas) é fechado no emulador na Fase 01, depois de confirmados os itens [VERIFICAR] da seção 3.

#### 5.5.6 Palco e estúdio

- Palco: tudo que importa é lido em um relance a um braço de distância — BPM, TRACK em foco, SCENE, o que cada knob faz. Posições nunca mudam entre telas. Os LEDs das teclas dão o tempo sem olhar para a tela.
- Estúdio: cada TRACK pode enviar suas notas por USB-MIDI, em canal próprio, **com o microtiming preservado**, para o Ableton gravar a batida já deslocada. Mapa fixo e documentado de CC para os três desvios de cada TRACK, WEAR, morph de SCENE e mutes. Estado do clock sempre visível na banda de status.

#### 5.5.7 O que vem da Teenage Engineering

Pesquisa de 2026-12-11 sobre OP-1, OP-1 field, OP-XY, EP-133/EP-1320 e Pocket Operators. Entra o que reforça a leitura direta; o que a enfraquece fica de fora.

| Da TE | Como entra no npiq FW-1 |
|---|---|
| Quatro parâmetros por tela, um por encoder; nada a mais de dois toques | Já é a estrutura (banda de knobs, telas de dois níveis) |
| Quatro teclas de módulo por som (motor, envelope, efeito, LFO) | ENV, LFO, FX e EDIT = TIME, PITCH, SIGNAL e SOUND da TRACK em foco |
| Cada encoder move um elemento visível do desenho | Todo knob tem um elemento da tela que se mexe quando ele gira; knob sem efeito visível é defeito |
| Figura literal e bem-humorada por motor e por efeito (boxeador, vaca, carretéis de fita) | **Figura com régua**, só nas telas de detalhe (SOUND, SIGNAL, página 2 de TIME e PITCH): um objeto físico cuja geometria é o parâmetro. RICOCHET = bola quicando, altura e espaçamento dos quiques em ms; PUMP = êmbolo, curso = profundidade; eco = laço de fita, distância entre cabeças = tempo; TAPE = carretéis, velocidade de giro = varispeed; DRIFT = boia presa a uma âncora, comprimento do cabo = cents |
| OP-XY: tela em tons de cinza com um único vermelho para gravação e trava de parâmetro | Vermelho reservado (5.5.2) |
| OP-XY: todas as vozes de bateria juntas, isolar uma segurando a nota | Isolar no KIT (5.5.5) |
| EP-1320: tela de ícones fixos, cada ícone uma função | Pictogramas fixos na banda de status (5.5.3) |
| OP-1 field: botão de ajuda com sobreposição por tela | Segurar HOME (5.5.5) |
| Tipografia monoespaçada e em minúsculas | Fonte npiq em minúsculas (5.5.2); é também o que faz b/q, d/p e n/u girarem |
| Dados gravados sozinhos, sem diálogo de salvar | SAVE grava na hora, sem confirmação; gravação automática ao parar o transporte se a escrita em flash não interferir no áudio [VERIFICAR na Fase 01] |

O que **não** entra: figura sem escala (a crítica recorrente ao OP-1 é não ficar claro o que cada knob controla atrás do desenho), animação de tela cheia a 60 fps (a tela não comporta) e parâmetros com nome inventado. Regra: **toda figura tem régua** — a parte que se move é a parte medida, a escala está desenhada, e o número com unidade aparece ao girar. O STAGE continua sendo gráfico de resíduo, sem figura.

Cada figura ocupa no máximo duas bandas (240×80), para caber no orçamento de renderização.

#### 5.5.8 Renderização

- Sem framebuffer de tela inteira (custaria 115 KB dos 512). Renderizador por banda: cada banda de 240×40 é redesenhada do estado para um buffer de faixa RGB565 de 19.200 bytes e enviada por DMA (≈ 12,8 ms a 12 MHz).
- Orçamento: no máximo duas bandas por ciclo de interface de 33 ms (≈ 30 fps para o que está mudando). Tela inteira só em troca de tela.
- Desenho vetorial procedural (linhas, pontos, arcos, preenchimento em pontilhado). Nenhum bitmap além da fonte.
- O código de desenho mora em `ui/`, escreve num alvo abstrato e roda igual no host: cada tela gera PNG no simulador, comparado com imagem de referência.

### 5.6 Persistência e conectividade

- Projetos e presets em flash com escrita verificada; formato versionado desde o primeiro save.
- MIDI USB e TRS IN: notas, clock (interno/USB/TRS), CC para os três desvios e macro de WEAR, Program Change.
- MIDI USB OUT: notas por TRACK com microtiming preservado, clock, e os encoders como CC (ver 5.5.6). Mapa em `docs/MIDI.md`.
- USB áudio in (alimenta a TAPE) — depende do que a base oferece.

## 6. Fora de escopo na 1.0

Bluetooth MIDI; samples em flash ou cartão microSD; editor web; modo song além de encadear padrões; compatibilidade com projetos de outros firmwares; suporte a outros aparelhos (SMK-37 etc.); emulações nomeadas de máquinas clássicas.

## 7. Roadmap proposto (fases PAUL)

Modelo de investimento com portões: **M0** libera gravar no aparelho; **M1** libera o resto do escopo.

| Fase | Nome | Entrega | Portão |
|---|---|---|---|
| 00 | Reconhecimento e segurança | Base escolhida e justificada; toolchain no WSL2; tabela da seção 3 sem [VERIFICAR]; variante de flash e de tela da unidade identificadas; backup do firmware e presets de fábrica; rota de recuperação testada | **M0** |
| 01 | Esqueleto host-first | `core/` + `host/` renderizando WAV; golden files; orçamento de CPU e de RAM; renderizador por banda e fonte npiq; STAGE estático no simulador com PNG de referência; mapa físico de controles fechado; tom de teste, teclas, encoders, LEDs e tela no aparelho | — |
| 02 | Relógio, sequenciador e KIT | Seção 5.2 completa + KIT; STAGE e TIME vivos; modos KEYS e STEPS; trava por passo; gravação em tempo real e por passo | **M1** |
| 03 | FM, CLOUD e desvio de tom | Seções 5.1 (FM, CLOUD) e 5.3; telas PITCH e SOUND | — |
| 04 | Desvio de sinal | WEAR, PUMP, eco, reverb, limitador; tela SIGNAL; desgaste visual da interface | — |
| 05 | TAPE e glitch | Regravação, fatias, varispeed; LAYER de glitch com pressão | — |
| 06 | Persistência, MIDI e acabamento | Legendas de LAYER em tudo, SCENES A/B com morph, save/load, clock externo, MIDI OUT com microtiming, mapa de CC, SETUP, abertura | — |
| 07 | Endurecimento e 1.0 | Auditoria RT, auditoria de aliasing, teste de longa duração, instalador, retorno ao firmware oficial documentado | 1.0 |

**Critério do portão M1:** uma batida de 4 trilhas com DRAG, JITTER e RICOCHET toca no aparelho, sem falha de áudio, e Carlos julga de ouvido que o balanço está certo. Se o hardware não sustentar isso, o projeto é repensado antes de gastar em motores e efeitos.

Milestone pós-1.0 (não planejar agora): FORM — automações lentas de minutos, SCENES encadeadas, modo generativo.

## 8. Critérios de aceite iniciais (migrar para ACCEPTANCE.md)

- **AC-01 Recuperação.** Dado um FM-1 com o firmware oficial, quando o npiq FW-1 é instalado e depois o retorno ao oficial é executado, então o aparelho volta a funcionar com o firmware oficial. Pré-condições do primeiro flash: dump completo do flash de fábrica guardado e verificado; chave de hardware (Raspberry Pi Pico com FM-1 Transporter, ESP32-S3 ou atualizador JieLi) em mãos e testada em leitura. *(Pico: decisão de Carlos, 2026-12-12)*
- **AC-02 Determinismo.** Dado um projeto e uma semente fixos, quando o `host/` renderiza N compassos duas vezes, então os dois WAVs são idênticos bit a bit e batem com o golden file.
- **AC-03 Independência de bloco.** Dado o mesmo projeto, quando renderizado com tamanhos de bloco diferentes, então a saída é idêntica (ou difere abaixo de um limiar documentado).
- **AC-04 DRAG.** Dado DRAG de +X ms na caixa, quando o padrão toca, então cada ataque da caixa no render está deslocado X ms ± 1 amostra em relação à grade, e o bumbo permanece na grade.
- **AC-05 JITTER repetível.** Dado JITTER > 0 com semente fixa, quando o padrão dá duas voltas, então os deslocamentos da segunda volta são iguais aos da primeira; com semente livre, diferem.
- **AC-06 RICOCHET.** Dado um passo RICOCHET com restituição r, quando disparado, então os intervalos entre repetições formam progressão geométrica de razão r (± 1 amostra) e a intensidade decai monotonicamente.
- **AC-07 Polimetria.** Dadas trilhas de 16 e 5 passos, quando tocam 80 passos, então voltam a coincidir no passo 80 e não antes.
- **AC-08 TUNING.** Dada uma tabela com +N cents em uma classe de altura, quando essa nota soa, então a fundamental medida no render está a N cents (± 1) do 12-TET, em todas as oitavas.
- **AC-09 Orçamento de CPU.** Dado o pior caso definido (todas as trilhas, polifonia máxima, WEAR e eco no máximo), quando medido no aparelho, então a carga fica abaixo do teto fixado na Fase 01 e não há underrun em 30 minutos.
- **AC-10 Thread de áudio limpa.** Dado o código alcançável a partir do callback de áudio, quando auditado, então não há alocação, lock, I/O nem acesso a flash.
- **AC-11 Save seguro.** Dado um projeto salvo, quando o aparelho é desligado e religado, então o projeto recarrega idêntico, nas duas variantes de flash (a que não estiver disponível fisicamente é coberta por teste de host com o driver simulado).
- **AC-12 Sem menu no palco.** Dada a tela de performance, quando Carlos quer mutar trilha, trocar SCENE, mexer nos três desvios, disparar glitch e acionar PUMP, então consegue sem entrar em nenhuma página de edição.

- **AC-13 Resíduo legível.** Dado DRAG de +20 ms na caixa e LENS em ±25 ms, quando o STAGE é renderizado no simulador, então o ponto da caixa está 14 px (± 1) abaixo da ZERO-LINE, e o do bumbo sobre ela.
- **AC-14 Texto de palco.** Dada qualquer tela, quando renderizada, então todo rótulo tem altura-x ≥ 8 px, todo valor em edição ≥ 24 px, e o contraste do texto contra o fundo é ≥ 7:1.
- **AC-15 Medida não derrete.** Dado WEAR em 100 %, quando a tela é renderizada, então os pixels de texto, retícula e ZERO-LINE são idênticos aos do render com WEAR em 0 %.
- **AC-16 Orçamento de tela.** Dado o pior caso de animação, quando medido no aparelho, então nenhum ciclo de interface envia mais de duas bandas (exceto troca de tela) e não há underrun de áudio.
- **AC-17 Legenda de LAYER.** Dado qualquer botão com LAYER, quando segurado por 300 ms, então a tela lista apenas as teclas que agem, e os LEDs acesos coincidem com essa lista.
- **AC-18 Cor não é a única pista.** Dado o STAGE convertido para tons de cinza, quando comparadas as quatro faixas e os estados de passo (cheio, meio, vazado, mudo), então todos continuam distinguíveis por posição e forma.
- **AC-19 Sem estrobo.** Dado qualquer nível de WEAR, quando a interface anima, então nenhuma área maior que uma banda muda de luminância mais de 3 vezes por segundo; com CLEAN SCREEN ligada, o desgaste visual é zero.
- **AC-20 Microtiming no MIDI.** Dado um padrão com DRAG e JITTER, quando gravado no computador via USB-MIDI, então o instante de cada nota difere do render de host em no máximo 1 ms.
- **AC-21 Mesma tela em todo lugar.** Dado o mesmo estado, quando renderizado no simulador de host e capturado do aparelho, então as imagens são idênticas.

- **AC-22 Figura com régua.** Dada qualquer tela de detalhe com figura, quando um knob gira uma unidade, então a parte correspondente da figura se desloca de forma mensurável no render, a escala está desenhada, e o valor com unidade aparece na banda de knobs.
- **AC-23 Vermelho reservado.** Dado qualquer render de qualquer tela, quando não há gravação nem trava por passo ativa, então nenhum pixel é vermelho.
- **AC-24 Pictogramas fixos.** Dados dois estados quaisquer do aparelho, quando a banda de status é renderizada, então cada pictograma ocupa as mesmas coordenadas nos dois renders.

- **AC-25 Inglês.** Dado o binário e todos os renders de referência, quando inspecionados, então toda string visível está em inglês, em minúsculas, e pertence à lista de rótulos aprovada em `ui/strings.h`.

## 9. Riscos

| Risco | Mitigação |
|---|---|
| Brick (banco único de flash, sem botão de recovery) | AC-01 antes de qualquer flash; nunca escrever fora da região de app; usar só instaladores com caminho de volta ao V15/V16 |
| Variante nova de flash/tela na unidade de Carlos (confirmada: 0xB36014) | Base fm1-base com `lcd_slow_newer = true`; restauração pelo Unbricker, não pelo Transporter |
| 512 KiB de RAM para tudo | Orçamento da seção 4 medido desde a Fase 01; TAPE mono com taxa e bits reduzidos; tela sem framebuffer inteiro |
| Tela lenta (≈ 13 fps em quadro cheio) | Renderizador por banda, cursor por passo, tempo real nos LEDs das teclas; AC-16 |
| Interface bonita que atrapalha a leitura | AC-14, AC-15 e AC-18; a medida nunca se desgasta |
| Legendas impressas do painel não batem com as funções | Manter o sentido impresso onde existe; SEL devolve o sentido de fábrica aos encoders; legenda de LAYER na tela |
| CPU não fecha com 4 trilhas + cadeia de WEAR | Orçamento medido desde a Fase 01; contagem de vozes é variável de ajuste; portão M1 |
| Base (fm1-base) com `plat.h` beta, ainda mudando | Fixar commit; atualizar só por decisão explícita; isolar tudo atrás de `platform/`; Dinghy como plano B |
| Compilador clang 4.0.1 antigo | Núcleo em C99; CI de host com compilador moderno + build do alvo |
| Escopo inflar (cena com dezenas de features por firmware) | Seção 6 e vocabulário congelado; nada entra sem caber em TIME, PITCH ou SIGNAL |

## 10. Referências

- Felucca (base da maioria dos firmwares; HAL, testes, instalador): https://github.com/hugelton/Felucca — build: https://github.com/hugelton/Felucca/blob/main/BUILDING.md
- Lista curada da cena (firmwares, RE, flashers, recuperação): https://github.com/cicloid/awesome-fm-1
- Catálogo com notas de hardware por firmware: https://altstrument.org/devices/m-vave-fm-1
- Engenharia reversa do firmware de fábrica (mapa de memória, protocolo OTA): https://github.com/AL-255/FM-1-RE
- Notas de SDK/toolchain e diagnóstico por serial USB: https://github.com/Keitark/fm1-nes/blob/main/GETTING_STARTED.md
- Emulador desktop que roda imagens de firmware: https://github.com/simonjohansson/fm1-emulator
- Recuperação por RP2040: https://github.com/kurogedelic/FM-1-transporter
- Recuperação só com cabo USB e roteiro guiado do Transporter: https://github.com/Quixotic7/MvaveFM1Unbricker · no Mac: https://github.com/HuskiePJN/fm1-mac-recovery
- Recuperação com ESP32-S3: https://github.com/dagnazty/fm1-esp32-unbrick
- Guia de casos de brick e qual ferramenta usar: https://thesynthsource.com/unbrick-an-m-vave-fm-1/ · https://thefirmwarehub.com/tools/rescue/
- Dongle USB_KEY para forçar modo download: https://github.com/ip2k/lunar-modulator/blob/main/docs/10-usb-key-dongle.md
- FM1 Open (SDK oficial; consultar, não usar como base): https://thesynthsource.com/fm1-open/
- Panorama e ranking da cena: https://dreyandersson.com/blog/m-vave-fm-1-custom-firmware/
- Restrições de hardware e SDK levantadas pela cena: https://github.com/johnharkinz/40106-lab/issues/3
- BSP em Rust com o mapa de periféricos (tela, teclas com velocity e pressão, LEDs, encoders): https://docs.rs/fm1/latest/fm1/
- Dinghy (firmware mínimo para construir em cima): https://github.com/zvenson/dinghy
- fm1-base (base escolhida): https://github.com/charlesvestal/fm1-base · felucca-bsp: https://github.com/hugelton/felucca-bsp
- m-bootloader: https://github.com/jvitkauskas/m-bootloader
- Emuladores de imagem real: https://github.com/simonjohansson/fm1-emulator (QEMU) · https://github.com/joakimeriksson/fm1-emu
- Notas de hardware e recuperação com Pico 2 W: https://github.com/ip2k/lunar-modulator
- Interfaces da cena para não repetir: JIANT (seres térmicos) https://github.com/juanjiant-bit/JIANT · h1 (um desenho animado por instrumento) https://github.com/jakehandy/h1
- OP-1: encoders ligados a elementos gráficos, vetor em tempo real: https://teenage.engineering/guides/op-1/original/layout · módulos por som: https://teenage.engineering/guides/op-1/original/synthesizer-mode
- OP-XY (cinza + vermelho, isolar voz): https://www.soundonsound.com/reviews/teenage-engineering-op-xy · https://teenage.engineering/products/op-xy
- EP-1320 (tela de 60 ícones fixos): https://teenage.engineering/guides/ep-1320/screen
- Crítica ao OP-1 (figura esconde o parâmetro): https://musicradar.com/reviews/teenage-engineering-op-1
- Microtiming e groove (o exagero piora): https://www.ncbi.nlm.nih.gov/pmc/articles/PMC5050221/
- Crítica de combinações escondidas (Deluge): https://people.cs.gmu.edu/~sean/projects/synth/deluge.html
- PAUL: https://github.com/ChristopherKahler/paul

## 11. Como começar (passo a passo)

**Antes de qualquer código**

1. Recuperação em três camadas. Nada é gravado no aparelho antes do portão M0, e as fases 00 e 01 rodam quase inteiras no host, então dá para começar sem a placa.
   - **Camada 1, só cabo USB (ferramenta primária, fazer já):** com o firmware de fábrica rodando, soft key SysEx para o modo de download do chip e dump completo verificado em dupla leitura com o **MvaveFM1Unbricker** (loader `wl82loader.bin` da JieLi; aceita as duas flashes). **Não usar o loader do M-Flasher** (leu só dados em branco de um UC25HQ80). Guardar o dump em dois lugares, fora do repositório. Guardar também o pacote oficial V15, porque `restore` só aceita a V15 (a V16 é maior, traz bootloader próprio e exige `full-restore`, que escreve a área de boot).
   - **Camada 2, chave de hardware (comprada em 2026-12-12, a caminho) — só leitura e entrada no modo download:** Raspberry Pi Pico (RP2040, sem pinos, a soldar) rodando o FM-1 Transporter (`-DPICO_BOARD=pico`), em protoboard, ligada por três jumpers (GP0 = D+, GP1 = D−, GND = GND; **VBUS desligado**) a um módulo USB-A fêmea para DIP, e dali ao FM-1 por cabo USB-A/USB-C de dados. A Pico compila no Transporter mas não foi testada por ele. **O `write` do Transporter recusa a flash nova (`0xB36014`)**: se a unidade a tiver, a Pico só serve para entrar no modo download e ler; a restauração vai pelo Unbricker (`fm1_transporter_recover.py` aceita os dois chips). O plano B MicroPython para Pico **liga o VBUS de 5 V ao FM-1 e não tem resistores em série: não usar essa fiação como está.** Primeiro uso: ensaio só de leitura (`info` e `dump`). É a única saída quando o firmware não chega a rodar, que é o defeito típico de firmware em desenvolvimento.
   - **Camada 3, opcional — reavaliar depois do M0:** m-bootloader, que acrescenta entrada no modo de download pela tecla REC e dispensa a chave de hardware na maioria dos casos. A instalação dele é uma escrita única e não atômica na área de boot (falha nela só se conserta com a chave de hardware) e quebra o "Return to V15" da família Felucca; o retorno ao estoque passa pelo M-Flasher. Nas versões atuais (2.4, 3.0) o clock fica em 360 MHz e a flash 0xB36014 é suportada. Não dispensa a Pico: atualizadores que reescrevem a área de boot removem a tecla REC (pesquisa 2026-12-12, `.paul/research/m-bootloader-2026-12-12.md`).
2. Anotar o que a unidade mostra na tela de versão do firmware de fábrica e se há logo sob a tela (indica a variante nova de tela/flash).

**Preparar o repositório (WSL2)**

3. `mkdir npiq-fw1 && cd npiq-fw1 && git init`
4. Copiar este arquivo para a raiz como `HANDOFF.md` e fazer o primeiro commit.
5. `npx paul-framework --local` (instala os comandos em `./.claude/`). Abrir o Claude Code na pasta e conferir com `/paul:help`; se os comandos não aparecerem, reiniciar o Claude Code.

**Iniciar o PAUL**

6. `/paul:init` — tipo de projeto: app. Quando ele começar a perguntar, responder: "Leia HANDOFF.md inteiro e use-o como fonte. PROJECT.md deve conter as seções 1, 2, 4 e 6; o vocabulário da seção 2 entra literal."
7. Pedir em seguida: "Monte `.paul/ROADMAP.md` com as oito fases e os portões M0 e M1 da seção 7 (se a numeração do PAUL começar em 01, mantenha a ordem e registre a correspondência). Crie `ACCEPTANCE.md` na raiz com a seção 8, e `CLAUDE.md` na raiz apontando para HANDOFF.md, com o vocabulário e os limites abaixo."
8. Limites que todo PLAN herda (boundaries): não alterar boot/loader; não escrever em flash fora da API de persistência; nenhuma dependência do SDK em `core/`; nenhuma string de interface fora de `ui/strings.h`; nada é gravado no aparelho antes do M0.
9. `/paul:flows` — se as skills de áudio estiverem instaladas no Claude Code, exigir: implementação de DSP e revisão de real-time safety antes de APPLY em qualquer plano que toque `core/`; auditoria de aliasing antes de fechar as fases de PITCH/SOUND e de SIGNAL; harness de testes na fase 01.

**Primeira volta do laço (fase de reconhecimento)**

10. `/paul:research-phase <nº da fase de reconhecimento>` — entregar como perguntas todos os itens [VERIFICAR] da seção 3 e a escolha de base da seção 4.
11. `/paul:discuss <nº>` — registrar as decisões que a pesquisa permitir (base, bootloader, rota de recuperação).
12. `/paul:plan <nº>` — ler o plano, conferir critérios de aceite e limites, aprovar.
13. `/paul:apply` e, ao terminar, `/paul:unify` (obrigatório: fecha o laço e atualiza o estado).
14. Atualizar a seção 3 deste handoff com o que foi confirmado. Só então decidir o portão M0.

**Enquanto a chave de hardware não chega**

Tudo que roda no computador pode avançar: a fase de reconhecimento, a fase do esqueleto host-first e as partes de host e emulador da fase de relógio, sequenciador e KIT. Todo plano que tocar o aparelho fica marcado como bloqueado pelo M0. Nenhum comando de instalação ou gravação no FM-1 é executado, nem para "só testar".

**Daí em diante**

15. Uma fase por vez, sempre plan → apply → unify. `/paul:progress` diz o próximo passo; `/paul:pause` e `/paul:resume` entre sessões; `/paul:verify` para os testes de ouvido e de mão no aparelho (portão M1).

## 12. Decisões abertas para Carlos

1. ~~Nome~~ — decidido: npiq FW-1.
2. As quatro TUNINGS autorais de fábrica.
3. FM: 6 operadores via `msfa` com SysEx DX7, ou motor próprio de 4 operadores, mais leve e mais "seu".
4. A TAPE grava só o master, ou também a entrada USB desde a 1.0.
5. Comprar/montar o hardware de recuperação antes de começar (recomendado) ou aceitar o risco até o M0.
6. Cores das quatro TRACKS (proposta em 5.5.2) e o desenho final da fonte npiq.
7. Destino padrão da pressão das teclas em cada TRACK.
8. ~~Idioma~~ — decidido: interface e operação em inglês.
9. Uma figurinha npiq que reage à batida no descanso de tela, à maneira dos Pocket Operators: sim ou não.
10. m-bootloader depois do M0: instalar ou não.

## 13. Histórico de versões

**0.9.2 (2026-12-28)** — decisões de Carlos após a primeira sessão no aparelho (plano 07-08; "faz o recomendado").
- §5.5.3: o valor do knob fica 1500 ms na coluna (era 800 ms; M0-UI-01); mensagens 2000 ms.
- §5.5.4: SAVE segurado desfaz só a partir de 1 s, com aviso antes de soltar; entre 300 ms e 1 s nada (M0-UI-04: um toque lento desfazia o tempo).
- HOME e FX: soltos em até 600 ms sem uso da LAYER navegam; segurados mais, só espiam a ajuda ou a legenda (M0-UI-02).

**0.9.1 (2026-12-12)** — correção aprovada por Carlos após pesquisa sobre o m-bootloader.
- §3 (clock) e §4.1, §11 camada 3: o m-bootloader atual mantém 360 MHz (só a 1.2 baixava para 320 MHz) e funciona na flash 0xB36014; registrados o risco da instalação (escrita única na área de boot) e que ele não dispensa a Pico.

**0.9 (2026-12-12)** — resultado de `/paul:research-phase 1` e `/paul:discuss 1`.
- §3: clock, encoders, LEDs, entrada de áudio e falha mul64 deixam de ser [VERIFICAR]; variantes de tela e flash detalhadas; continuam abertos só o orifício (sem impacto) e o efeito do clock na falha mul64. A "falha do compilador" passa a ser falha da CPU.
- §3: unidade de Carlos lida com `fm1_unbrick.py info` (chave 0x980F, flash 0xB36014 UC25HQ80, tipo 0x03): tela e flash novas; softkey por USB-MIDI funciona no firmware de fábrica.
- §3: bloco de áudio fixado em 256 quadros.
- §4.1: base = fm1-base (charlesvestal) + felucca-bsp, com `lcd_slow_newer = true` e sem rádios binários; m-bootloader reavaliado depois do M0.
- §4.3: MPL-2.0 entra na lista de licenças admitidas.
- §4.10: área de boot e privacidade dos dumps. §4.11: regra da multiplicação de 64 bits.
- §5.5.5: mapeamento dos estados de LED para o hardware.
- §10: novas referências. §11: Unbricker como ferramenta primária; Pico só leitura se a flash for nova; alerta sobre o VBUS do plano B; m-bootloader adiado.
- §12: decisão aberta 10.
