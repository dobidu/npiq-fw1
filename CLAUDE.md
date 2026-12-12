# CLAUDE.md — npiq FW-1

Firmware autoral para o M-VAVE FM-1. **Fonte de verdade: [`HANDOFF.md`](HANDOFF.md)** — ler antes de planejar ou mudar qualquer coisa. Estado e plano: `.paul/STATE.md`, `.paul/ROADMAP.md`, `.paul/PROJECT.md`. Critérios de aceite: [`ACCEPTANCE.md`](ACCEPTANCE.md). Skills exigidas por tipo de trabalho: `.paul/SPECIAL-FLOWS.md`.

Planejamento em português; tudo que é entregue (telas, manual, README, mapa MIDI, nomes no código, comentários, mensagens de commit) em inglês.

## Vocabulário congelado (HANDOFF §2)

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

Na tela os termos aparecem em minúsculas; no código e nos documentos, em maiúsculas.

## Limites (HANDOFF §11) — todo PLAN herda

- Não alterar boot/loader.
- Não escrever em flash fora da API de persistência.
- Nenhuma dependência do SDK em `core/`.
- Nenhuma string de interface fora de `ui/strings.h`.
- **Nada é gravado no aparelho antes do M0.** Nenhum comando de instalação ou gravação no FM-1 é executado, nem para "só testar". Todo plano ou passo que tocar o aparelho fica marcado **[M0]** e bloqueado até Carlos aprovar o portão. Antes do M0 só é permitido acesso de leitura (`info`, `dump`) pela rota de recuperação.
- Tudo que roda no computador pode avançar antes do M0: reconhecimento, esqueleto host-first e as partes de host e emulador de relógio, sequenciador e KIT.
- Uma fase por vez, sempre plan → apply → unify. `/paul:unify` é obrigatório ao fim de cada plano.

## Regras técnicas que não mudam (HANDOFF §4)

- Núcleo em C99 (compilador alvo JieLi clang 4.0.1). Host-first: nada vai ao hardware sem passar nos testes de host.
- Thread de áudio: sem alocação, sem lock, sem I/O, sem flash, sem printf. Um núcleo só; a interface nunca bloqueia o áudio.
- Licença GPL-3.0-only; dependências só MIT, Apache-2.0, CC0, OFL, registradas em `LICENSES/`. Não usar o FM1 Open SDK.
- Sem samples em flash. Orçamento de RAM: TAPE ≤ 256 KiB, tela ≤ 24 KiB, sem framebuffer inteiro.
- Escopo: nada entra sem caber em TIME, PITCH ou SIGNAL; fora de escopo na 1.0 em HANDOFF §6.
