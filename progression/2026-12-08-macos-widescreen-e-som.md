# Widescreen, resolução maior e som no macOS

Continuação de [partida carrega no macOS](2026-12-08-macos-partida-carrega.md).
Opções e estado em [docs/macos.md](../docs/macos.md).

## Widescreen

`DRA2_ASPECT` (patch `0043`) define a forma da janela e informa o fator de
alargamento. O override `runtime/overrides/dra2_widescreen.cpp` alarga o
frustum (`0x003A8990`, `f12`/`f13`) e estreita a camada 2D no envio de lotes
(`0x00428E80`): coordenadas 2D são centradas, e peças que ocupam a largura
toda (`x <= -318` até `>= 318`) ficam como estão. Os patches da comunidade
([PCSX2](https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-21067_568A5C78.pnach),
[OPL](https://github.com/PS2-Widescreen/OPL-Widescreen-Cheats/blob/main/CHT/SLUS_210.67.cht))
serviram de ponto de partida.

## Resolução

- 2x: 4x SSAA com scanout em alta resolução e `super_sampled_textures`
  (o jogo copia o quadro como textura antes de mostrar). Mesma velocidade do 1x.
- 4x: 16x SSAA e um quadro de saída por amostra (`patches/parallel_gs/0002`).
  O MoltenVK informa subgrupos de 4 a 32 sem poder fixá-los, o que limitava o
  paraLLEl-GS a 4x; a GPU da Apple sempre usa 32. A imagem sai correta, mas a
  28-46 quadros/s no M1 Max, então fica como experimental.

## Som

Não havia SPU2: os módulos do IOP escreviam nos registradores e nada
acontecia. O patch `0044` emula os dois cores (48 vozes ADPCM, envelope,
pitch, mixagem, DMA, entrada em blocos e interrupção por endereço), sem reverb,
ruído nem modulação de pitch. Os milhares de erros `keyOn`/`resetVoice` do
driver sumiram. A música é transmitida por DMA para dois buffers na RAM do SPU2.
Referência: [SPU2 do PCSX2](https://github.com/PCSX2/pcsx2/tree/master/pcsx2/SPU2)
e a descrição de envelopes do psx-spx.

Ao carregar a fase o jogo cai para 49-56 quadros/s, o que cortava a música em
dezenas de falhas curtas. O reprodutor agora repete trechos de poucos
milissegundos mantendo o tom: na mesma cena não houve mais nenhuma falha.

## Efeitos e vozes mudos

Mesmo com o SPU2, só a música saía. Um medidor por voz mostrou que as vozes de
efeito eram ligadas com volume normal, mas subiam blocos zerados para o SPU2. O
IOPHOOEY busca essas amostras na memória do EE com `sceSifGetOtherData`
(`sifcmd`, ordinal 23), que no runtime retornava sucesso sem copiar nada. O
patch `0046` faz a cópia. Depois dele as vozes de efeito aparecem na gravação,
sem saturação.

## Tela cheia

O pedido de tela cheia, feito logo depois do início, não tem efeito com a tela
bloqueada. O runtime agora confere o `styleMask` da janela e pede de novo
quando o app está ativo (patch `0043`).

Com a tela desbloqueada, abrindo o `Play DRA2.command` no Terminal, o jogo
ficou em tela cheia em até 3 s, ativo, em 3456x2168 abaixo do notch, com a
partida em widescreen e o HUD proporcional. Cmd+0 a Cmd+5 funcionaram.

Defeito: o Cmd+F só alternava uma vez sim, outra não. O `keyUp` do F chega
durante a animação e se perde, o GLFW continua achando que a tecla está
apertada e o aperto seguinte vira `GLFW_REPEAT`, que o runtime ignorava. O
patch `0047` aceita a repetição (com 1,5 s de pausa), só considera a tela cheia
feita depois que ela se mantém (um pedido feito com outro app na frente começa
e é desfeito) e dá à janela, ao sair da tela cheia, 3/4 da tela. Depois do
patch, com a tela desbloqueada, oito apertos (Cmd+F e F11) alternaram os oito,
inclusive os dois em que o `keyUp` se perdeu; a imagem continuou centrada e a
partida em tela cheia ficou em 60 quadros/s. A nova tentativa após um pedido
desfeito não foi confirmada: o desfazer só apareceu com a tela bloqueada, e
tirar o app do primeiro plano (`away` no roteiro) não o reproduz. Sintoma
parecido no Unity:
[teclas presas após trocar de tela cheia no macOS](https://discussions.unity.com/t/input-system-sends-keyboard-events-continuously-after-fullscreen-mode-change/902876).

Como foi testado sem permissão de gravação de tela: uma dylib em
`.cache/fs-tools/` carregada com `DYLD_INSERT_LIBRARIES` salva o back buffer
(`-[NSOpenGLContext flushBuffer]`), registra o que o raylib vê e injeta os
atalhos com `-[NSApplication postEvent:]`. Os limites da janela saem de
`CGWindowListCopyWindowInfo`.

## Outros

- O teclado continua ativo com um gamepad ligado (patch `0045`).
- `settings.txt`, ao lado do `Play DRA2.command`, guarda as opções.

## Luta longa

Um roteiro de ataques e pulos, a 32:9, jogou uma partida de nocaute até o fim
(~195 s): `MATCH OVER`, resultados, `CONTINUE?`, mapa de progresso e uma
segunda partida. O som não teve falhas depois da partida do programa. Efeitos e
marcadores que seguem os personagens (`1P`, `R1`) ficam proporcionais e
alinhados. Houve quedas curtas só ao carregar a fase.

O executável traz um único programa VU1: a seção `.vutext` inteira são os
blocos enviados à memória de microcódigo, iguais à imagem já capturada (as
seções `.DVP.overlay` estão zeradas). Outras arenas não devem cair no
interpretador, a menos que algum `.RES` traga microcódigo próprio.

## Salvamento e modos

O jogo salva sozinho. No primeiro início ele pergunta se deve criar o arquivo,
com `No` marcado; os roteiros anteriores respondiam `No`, e por isso `game/mc0`
ficava vazio. Com `Down` + `Cross` o `BASLUS-21067DRA2` é criado, e no início
seguinte aparece `Load Successful`. `Practice` chega à partida e `Options` abre.
Num save novo só a arena Jungle Ruins está liberada.

## App do macOS

`tools/make_macos_app.sh` monta o `Digimon Rumble Arena 2.app` na pasta acima
do repositório. A primeira versão tinha um script como executável e saía com
código 126: o `tccd` atribui o acesso à Mesa ao `/bin/bash` ("Platform binary
prompting is 'Deny'") e nega sem perguntar. Agora o executável é o próprio
`dra2`, e `runtime/overrides/dra2_macos_app.cpp` faz o papel do launcher quando
ele é aberto de dentro de um `.app` sem argumentos. Com isso o macOS perguntou
em nome do app, a permissão foi dada e o jogo subiu em tela cheia. O caminho do
disco passou para `disc =` no `settings.txt`. O ícone foi recortado da tela de
título (`.cache/app-icon/`, fora do git).

## Próximos passos

- Jogar de verdade, com teclado e gamepad, ouvindo o som.
- Liberar as outras arenas no modo single player e testá-las.
- Reverb do SPU2, se fizer falta ao ouvir.
- Vídeos: precisam do FFmpeg, que não foi baixado.
