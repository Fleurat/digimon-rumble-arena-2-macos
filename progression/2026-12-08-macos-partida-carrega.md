# Partida carrega no macOS

Multiplayer e single player chegam à arena a 60 quadros/s com entrada
gravada. Três defeitos impediam isso. O estado geral está em
[docs/macos.md](../docs/macos.md).

## `LOADING...` sem fim

O IOPHOOEY avisa o fim de cada leitura chamando o servidor RPC `0x20` do EE
(registrado em `0x003E94E8`, handler `0x003EA170`). O `callEeRpcFromIop`
copiava os dados para o buffer do servidor na hora da chamada e só enfileirava
o handler. Duas chamadas seguidas sobrescreviam a primeira, e
`menus/textures/characters/gomamon.res` nunca era marcado como pronto no
carregador (`0x002E4900`). Patch `0041`.

## Controle 2 espelhado

Todas as portas liam o mesmo teclado. Depois do carregamento, o jogo pedia para
reconectar o controle na porta 2. Patch `0042`.

## Congelamento intermitente

`[guest-branch:missing-target] pc=0x3a86fc`: a thread principal terminava ao
retomar um laço `BC0F` de espera de DMA. É o mesmo caso de `0x003A888C`. Uma
varredura de `generated/` achou quatro laços assim, todos cobertos em
`runtime/overrides/dra2_overrides.cpp`. Antes, 3 de 4 execuções em single
player congelaram; depois, 5 de 5 passaram.

## Próximos passos

Terminar uma partida, testar outras arenas e modos, e ouvir o som (o driver do
IOP registra erros de `keyOn`/`resetVoice`).
