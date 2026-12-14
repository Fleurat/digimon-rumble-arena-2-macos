# Pausa em tela larga

Continuação de [imagem mais nítida no macOS](2026-12-09-macos-imagem-mais-nitida.md).
Opções e estado em [docs/macos.md](../docs/macos.md).

Pedido: o jogo estava "com alguns defeitos", sem mais detalhes.

## O que foi olhado

- O log do jogo aberto pelo usuário (`.cache/play.log`): sem erros, 60 quadros/s.
- Capturas com e sem as texturas HD, em 1x e 2x, em 4:3 e 21:9.

## O defeito

Na pausa, o escurecimento não chegava às bordas em 21:9: sobrava uma faixa
clara de uns 5% de cada lado. Não vinha das texturas HD nem da ampliação: já
aparece em 1x sem o pacote, e não aparece em 4:3.

O escurecimento é um plano 3D na frente da câmera
(`menus\pause\fx_pause_window`, textura `backdrop_dark`, 32x32 PSMT8, alfa
`0x1e`). Em 4:3 ele teria 1030 px de largura numa tela de 640; como o
widescreen abre a visão para os lados, ele cobre a tela só até cerca de 1,6 vez
a largura do 4:3. O patch da comunidade
([pnach](https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-21067_568A5C78.pnach))
só mexe nas duas câmeras e num valor de largura, não nesse plano.

Conserto: um gancho no paraLLEl-GS (`patches/parallel_gs/0005`) e
`PauseBackdrop` em `runtime/parallel_gs/dra2_parallel_gs.cpp`, que estica só
esse desenho (32x32 PSMT8, blend `0x44`, cor `0x808080` com alfa baixo, de cima
a baixo da tela) quando a proporção passa desse limite. No quadro de 1280 px
havia bordas retas em x=64 e x=1214; depois do conserto, nenhuma.

## Não era defeito

Os retângulos fracos sobre os ícones da pausa são a arena vista através dos
hexágonos translúcidos; aparecem do mesmo jeito em 1x.

## Testar sem janela

Com a tela do Mac bloqueada e apagada, a raylib não cria janela e o programa
cai na inicialização. `DRA2_HEADLESS=1` (`patches/ps2recomp/0054`) roda sem
janela: áudio, repetição de controle e o renderizador na GPU funcionam, e
`DRA2_SCREENSHOT_DIR` salva os quadros.

## Partida inteira

A repetição de controle longa (`.cache/fight.txt`, 420 s, 21:9, texturas HD)
levou duas partidas até `WINNER!`, com `CONTINUE?` entre elas. O conserto só
agiu durante a pausa que a repetição faz aos 54 s. Nas capturas (uma a cada
5 s) não apareceu outro defeito; a coluna azul translúcida e os respingos de
água parecem efeitos do próprio jogo (não comparei com um PS2).

O executável final, já sem o registro temporário usado nos testes, passou de
novo pela pausa: o escurecimento chega às duas bordas.

## Em aberto

- Compilar um shader pela primeira vez para o quadro: no log do usuário houve
  sete pausas, a maior de 270 ms. O renderizador não guarda o cache de
  pipelines do Vulkan, e nas execuções de teste os mesmos pipelines voltaram a
  pausar (quase sempre 5-50 ms, às vezes 100-220 ms).

## Deixado como está

A tela VS é um cartão com moldura própria; em 21:9 o túnel dos menus aparece
dos lados. Esticar deformaria os personagens.
