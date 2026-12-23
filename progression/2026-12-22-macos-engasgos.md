# Engasgos no macOS

Continuação de [pausa em tela larga](2026-12-14-macos-pausa-em-tela-larga.md).
Opções e estado em [docs/macos.md](../docs/macos.md#smooth-motion).

Pedido: o jogo estava engasgando.

## O que foi medido

O log do jogo aberto pelo usuário (20/12) tinha 26 compilações de shader no
meio de quadros, várias de 0,2 a 0,3 s. O monitor é um 3440x1440 a 100 Hz (o
painel do MacBook é de 120 Hz). O ISO, numa pasta sincronizada com a nuvem, está
todo no computador e as texturas HD custam no máximo 6 ms: nenhum dos dois era causa.

Execuções de 140 s com a janela escondida, tempo de cada quadro apresentado:

| Antes | Cache de shaders vazio | Cache cheio |
| --- | --- | --- |
| Compilações que pararam um quadro | 21 (2,9 s no total; uma parada de 2 s no começo) | 6 (0,1 s, no começo) |
| Quadros repetidos / pulados | 2,3% / 4,4% | 4,1% / 5,8% |

## Causas

1. **Compilação na hora.** O paraLLEl-GS pré-compila 3736 variantes em segundo
   plano, sem as que este jogo mais pede primeiro, e 5 núcleos ficam ocupados
   por mais de 2 minutos com o cache do sistema vazio (depois de atualizar o
   macOS ou o programa). O que não está pronto é compilado no meio do quadro.
2. **Dois relógios de 60 Hz.** O laço da janela usava o temporizador da raylib,
   independente do vblank do jogo, e amostrava o quadro ora duas vezes, ora
   nenhuma.
3. **Monitor a 100 Hz.** 60 quadros por segundo não cabem de maneira uniforme:
   uns ficam uma atualização na tela, outros duas.

## Consertos

- `runtime/parallel_gs/dra2_shader_list.cpp` e `patches/parallel_gs/0006`: a
  pré-compilação de 3736 variantes foi desligada; os shaders que o jogo usa são
  compilados juntos antes de ele começar, a partir de uma lista embutida e de
  `.cache/shaders.txt`, que cresce com o que aparecer de novo.
- `patches/ps2recomp/0055`: cada quadro do jogo é apresentado uma vez, quando
  chega o seu vblank.
- `patches/ps2recomp/0056`: em tela cheia, o monitor passa para 60 (ou 120) Hz
  enquanto o jogo está aberto
  ([`kCGConfigureForAppOnly`](https://developer.apple.com/documentation/coregraphics/cgconfigureoption):
  o macOS desfaz sozinho quando o programa termina). `refresh = keep` desliga.

## Depois

Os dois esquemas de apresentação, alternados, com a mesma carga (outro programa
usava cerca de 2,5 núcleos), 100 s cada, duas vezes:

| | Temporizador da raylib | Pelo vblank |
| --- | --- | --- |
| Jogo (vblanks/s) | 60,0 | 60,0 |
| Quadros mostrados/s | 57,7 | 60,0 |
| Repetidos / pulados | 3,7-4,4% / 7,7-8,1% | 0,0% / 0,0% |

Com a lista de shaders da execução anterior, nenhuma compilação no meio de um
quadro (21 shaders preparados antes de o jogo começar).

Nos testes, a troca da taxa do monitor só foi conferida no modo de relato
(`DRA2_REFRESH=report`: "would change 100 Hz to 60 Hz").

O executável final (lista embutida com os 34 shaders de partidas em 1x e 2x)
preparou tudo em 0,27 s antes de começar e não teve nenhuma compilação no meio
de um quadro em 110 s. O app foi refeito com ele.

## No monitor

23/12: com o app aberto no monitor do usuário, a taxa passou de 100 para 60 Hz,
os 34 shaders ficaram prontos em 0,2 s, não houve compilação no meio de um
quadro e o usuário confirmou que está fluido. Ao fechar o jogo, o
monitor voltou a 100 Hz.
