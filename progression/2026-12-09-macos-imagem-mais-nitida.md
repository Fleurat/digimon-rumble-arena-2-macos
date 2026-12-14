# Imagem mais nítida no macOS

Continuação de [controles, vibração e efeitos sonoros](2026-12-08-macos-controles-e-som.md).
Opções e estado em [docs/macos.md](../docs/macos.md).

Pedido: a imagem parecia de baixa resolução num monitor 3440x1440.

## Por que parecia borrada

- No 2x o quadro tem 1280x896; no 21:9 ele é esticado ~2,7 vezes na horizontal
  (o widescreen alarga a visão com a mesma largura em pixels).
- O jogo desenha o quadro em 32 bits e o copia com dithering (bit `DTHE`) para o
  buffer de tela, então o pontilhado aparecia ampliado.
- Os mipmaps são escolhidos pelo jogo pensando em 640x448.
- A ampliação até a janela era bilinear.

## O que mudou

- **Sem pontilhado:** `backbuffer_promotion` do paraLLEl-GS mostra o original de
  32 bits em vez da cópia. A heurística original ignora blend e cor de vértice,
  o que apagaria um fade feito na própria cópia; o patch
  `patches/parallel_gs/0003` só promove cópias opacas e sem tingimento. A cópia
  do DRA2 é sempre assim (combiner `0x14`, blend `0x280000`, RGBA `0x80808080`,
  região 0,0-640,448) nos menus e na partida de teste.
- **Texturas no detalhe máximo:** `disable_mipmaps` (`DRA2_TEXTURES=original`
  volta atrás). Prédio, pilares da ponte e pedras ficam visivelmente melhores
  em quadros parados; cintilação em movimento não foi avaliada.
- **Ampliação:** patch `0053`, Catmull-Rom com nitidez adaptativa ao contraste
  no estilo do [CAS da AMD](https://gpuopen.com/fidelityfx-cas/), escrito aqui.
  `filter = sharp` virou o padrão; o antigo "sharp" (vizinho mais próximo) agora
  é `pixel`.
- **Cópias do quadro:** patch `0052` e um laço vetorizável no sink. No 4x o
  processador gastava ~6 ms por quadro só copiando byte a byte, além de alocar e
  zerar buffers de 18 MB.

## 4x continua experimental

Com os timestamps do próprio paraLLEl-GS, num M1 Max, durante a partida: no 4x o
shading leva 11-21 ms e o upload de texturas até 12 ms por quadro, com a GPU em
97-100% (38-44 fps); no 2x, 6-10 ms e 0,5-1,4 ms (60 fps, GPU em ~70%). Otimizar
as cópias na CPU não muda isso. Uma grade 4x2 (mais amostras na horizontal)
custaria metade, mas o `ubershader` supõe amostras verticais >= horizontais.

## Ícones, menus, textos de abertura e mapas

Pedido seguinte, com uma foto do aviso de autosave em blocos. Capturas nessas
telas mostram que o renderer já as desenha na resolução alta:

- A camada 2D é feita de triângulos (Im2D), com filtro bilinear e sem o
  "snap" para 640x448. Sprites só aparecem na cópia para a tela e em
  partículas; liberar o snap deles não mudou nada e foi desfeito.
- O limite são as imagens do próprio jogo, pequenas e esticadas ~2,7 vezes na
  horizontal no 21:9. O 4x limpa as bordas das molduras, mas não acrescenta
  detalhe a retratos, glifos ou à miniatura da arena.
- O disco não tem vídeos; as aberturas são telas com imagens.

Portanto só imagens substitutas (o pacote HD) ou um filtro de ampliação nas
texturas mudam isso. Com o pacote carregado, o texto do aviso de autosave
continuou em blocos: ele é desenhado por um caminho que prende a interpolação à
grade nativa (ver "Texto e sprites", abaixo).

## Como testar sem tela

Com o monitor apagado o `InitWindow` falha (o raylib quebra em `rlLoadTexture`),
mas um contexto OpenGL fora da tela via `CGLCreateContext` funciona. Os testes
desta sessão usaram um modo temporário assim, que desenhava num alvo 3440x1440
(removido antes do commit). Os 458 testes do runtime: 447 passam, os mesmos 11
falham que antes.

## Próximos passos

- Jogar com as opções novas e procurar cintilação ou efeitos perdidos (pausa,
  transições).
- Medir o 2x final com o Mac livre; a comparação foi feita com outra cópia do
  jogo aberta (42-50 fps com as texturas novas, 42-46 com as originais).
- Pacote de texturas HD: carregado (abaixo). Falta uma partida inteira, a
  memória da GPU numa sessão longa e jogar com ele a olho.

## Pacote HD

Autorizado pelo usuário ("Get the HD pack") e agora carregado pelo renderer.

- Arquivos: `.cache/hdpack-download/pack.rar` (md5 confere com o archive.org),
  `external/xxhash/xxhash.h` 0.8.3 e 1688 DDS (DXT5, 4x, sem mips) em
  `../textures/SLUS-21067/replacements/`. Nada disso vai para o git.
- Nome = `TEX0Hash-CLUTHash-bits`; bits = PSM | TW<<6 | TH<<10, mais TEXA só nos
  formatos CT24 e CT16, com o bit 14 ignorado. São 1687 PSMT8 e uma PSMCT32.
- `TEX0Hash` = XXH3-64 dos blocos de 256 bytes da VRAM, linha a linha de blocos
  (textura menor que um bloco, ou PSMT8H/4HL/4HH/CT24: os índices ou pixels,
  linha a linha). `CLUTHash` = XXH3-64 da paleta em 32 bits, na ordem lógica.
  Fontes (só lidas; o código é nosso):
  [GSTextureCache.cpp](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureCache.cpp),
  [GSTextureReplacements.cpp](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureReplacements.cpp),
  [GSTextureReplacementLoaders.cpp](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureReplacementLoaders.cpp).
  Reproduz os nomes do pacote em 100% dos casos testados: 130-180 texturas
  achadas por execução e uma que falta (uma CT32 de 64x64 gerada em tempo de
  execução, que não está no pacote).

### Como foi feito

- **VRAM sombra.** O paraLLEl-GS mantém a VRAM na GPU e o runtime não recebe
  mais os uploads no modo `gpu-present` (`GS::processImageData` retorna cedo).
  `runtime/parallel_gs/dra2_hd_textures.cpp` guarda uma cópia de 4 MB na CPU,
  alimentada pelos mesmos eventos (transferência host para local, cópia local
  para local, carga de paleta), por três ganchos em `GSInterface`, reaproveitando
  `vram_upload<PSM>` e `swizzle_PS2`. Cópia de CLUT por tabela de deslocamentos:
  1763 ms em ~90 s antes; depois da tabela não foi medido de novo.
- **Gancho de textura.** Em `drawing_kick_update_texture`, quando o renderer ia
  criar a textura em cache: só se `samples == 1`, não é possível feedback, o
  retângulo é a textura inteira e há um nível de mip. Na prática a única
  rejeitada é o quadro supersampleado (1024x1024, 4 amostras, tbp 2240). A
  imagem BC3 devolvida só é lida; as coordenadas continuam nas unidades da
  original (`sizes` e a região usam o retângulo, não a imagem), e ela nunca
  entra no pool de imagens recicláveis (`recycle_image_handle` agora exige
  `STORAGE`).
- **Metal do M1.** A cópia direta da memória (host image copy) de uma textura
  comprimida do Granite faz o driver AGX acusar `bytes_per_row >=
  used_bytes_per_row` (131 avisos num teste). O DDS sobe por um buffer do host.
- **Alfa.** O pacote usa a mesma escala 0-255 do jogo (165 de 178 texturas
  carregadas num percurso têm o mesmo maior alfa que a original; as outras 13
  têm um pouco mais, de 3% a 80% em texturas translúcidas como rachaduras, e uma
  foi de 0 para 6). Uma versão inicial reduzia à metade, o que estava errado. Agora o maior alfa volta ao da original quando o
  arquivo passa de 10%, reescalando os blocos BC3 sem tocar nas cores. Isso
  atinge 6 das ~170 texturas de um percurso até a partida.
- **Texto e sprites.** O paraLLEl-GS prende a interpolação de atributos de
  sprites (e de triângulos planos de UI) à grade 640x448, para atlases não
  vazarem (`ubershader.comp` e `triangle_setup.comp`). Um teste com a textura
  tingida de vermelho mostrou que o atlas HD era amostrado no aviso de autosave,
  mas as bordas ficavam em degraus de texel nativo. Uma textura substituída
  agora marca a primitiva (`TEX_HIGH_RES_BIT`), que não prende nada. Isso mexe
  em `triangle_setup.comp`; o SPIR-V foi regenerado com
  `glslc --target-env=vulkan1.1 -O` (`triangle_setup_hd.hpp`), como no 0002.
  Depois disso as bordas do texto ficam lisas. Tudo isso é o patch
  `patches/parallel_gs/0004` (confirmado: paraLLEl-GS limpo + 0002 + 0003 + 0004
  igual à árvore).
- **Liga e desliga.** `hd_textures = on|off` no `settings.txt`
  (`DRA2_HD_TEXTURES` = pasta do pacote, ou `off`). Só vale em 2x e 4x: no 1x o
  pacote, sem mipmaps, cintilaria (não testado).

### O que foi conferido

Em quadros capturados com a janela escondida, a 2x: menu, seleção de
personagens (ícones nitidamente melhores que antes), tela de VS, partida
(arena, personagens, HUD, texto "Knockout Battle"), fundo do túnel, o aviso de
autosave e a escolha de arena (a miniatura de "Jungle Ruins" ganhou folhagem,
tábuas da ponte e água bem mais detalhadas; 101 texturas achadas e nenhuma
faltando). Também com `textures = original` (menu e seleção normais) e a 1x
(o pacote fica desligado: nenhuma linha do carregador no log). Nenhum aviso novo do Vulkan ou do Metal (só o de sempre, "Could not find a
suitable time domain for calibrated timestamps"), nenhuma textura trocada por
engano que se enxergasse. Custo da correspondência: ~3% de um núcleo antes da
tabela de CLUT; 183 cargas em 63 ms com os arquivos no cache do sistema.
Velocidade: quatro execuções da mesma rota de 82 s (duas com o pacote, duas
sem), com a cópia do jogo do usuário aberta em 4x na mesma GPU. Na partida:
35-47 quadros/s com o pacote e 32-43 sem, ou seja, nenhuma lentidão além do
ruído entre execuções.

### O que não foi conferido

- Memória da GPU numa sessão longa: as texturas carregadas nunca saem (o pacote
  todo tem 598 MB em disco).
- Uma partida inteira, outras arenas (estão bloqueadas num save novo) e o jogo
  a olho.

Uma execução (escolha de arena) caiu ao abrir a janela porque o monitor estava
apagado e a tela bloqueada, como descrito acima; repetida com o monitor aceso,
passou.
