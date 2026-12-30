# App portátil no macOS (cartão SD)

Continuação de [engasgos no macOS](2026-12-22-macos-engasgos.md). Uso em
[docs/macos.md](../docs/macos.md#self-contained-app-sd-card-or-another-drive).

Pedido: o app e os arquivos no cartão SD, ou um app único lá.

## O que foi feito

- `tools/make_macos_portable_app.sh <pasta>` monta um app que leva o programa,
  a ISO, as texturas HD e o MoltenVK, sem depender do Homebrew nem da pasta do
  projeto.
- Ajustes, saves (`mc0`/`mc1`) e caches ficam em `Digimon Rumble Arena 2 Data`,
  ao lado do app (`DRA2_SAVE_DIR` em `runtime/overrides/`): gravar dentro do app
  quebraria a assinatura.

## Descoberta sobre o jogo

Com `DRA2_ISO`, o jogo não abre os arquivos extraídos: menus e uma partida
rodaram só com `SLUS_210.67`, `SYSTEM.CNF` e `IOP/` na pasta do ELF, sem falha
de `sceCdSearchFile`. O app portátil leva só esses (1,2 GB e cerca de 2900
arquivos a menos). O MoltenVK carregado direto, sem o loader do Vulkan, também
funcionou.

## Testes

Do cartão, sem janela e sem som: a ISO, o MoltenVK e os saves vieram do cartão,
nenhum arquivo do Mac ficou aberto, não houve compilação durante a partida e o
jogo criou `mc0`/`mc1` na pasta de dados. A mesma partida gravada, uma execução
seguida da outra, ficou em 56-60 quadros/s no cartão e 58-60 no disco do Mac.
Uma execução anterior no cartão ficou em 47-54 nos primeiros 90 s; não se
repetiu.

Não testado: janela, tela cheia, o pedido de acesso ao cartão e gravar um save
pelo jogo.
