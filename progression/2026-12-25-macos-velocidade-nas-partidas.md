# 2026-12-25 — macOS: partidas mais rápidas e sem "correria"

## Sintomas (medidos numa sessão do usuário, tela cheia)

- Menus a 60 fps; partidas com média 58 fps, mínimo 49. Lava Lake e a arena de
  fábrica (quatro lutadores) ficavam em 54–56; a selva em 60.
- Depois de trechos lentos o jogo acelerava para compensar, até 153 fps nos menus.

## Correria: vblanks atrasados eram reentregues

O `EeScheduler` processava cada vblank atrasado assim que podia. Agora, quando um
VBlankStart chega um período (ou mais) atrasado, a agenda dos vblanks anda períodos
inteiros para a frente, mantendo a fase, como
[`VMManager::Internal::Throttle` do PCSX2](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/VMManager.cpp)
(patch `0057`). Ciclos do convidado e alarmes não mudam.

Só o VBlankStart decide: o VBlankEnd vem 0,5 ms depois e parece "um quadro
atrasado" depois de qualquer quadro longo, o que cortava a taxa pela metade na
primeira versão da correção. Teste: congelar o processo por 10 s (`SIGSTOP`);
depois dele o jogo segue a 60, sem rajada.

## Lentidão: uma thread cheia

Numa partida pesada a GameThread usa quase um núcleo inteiro, com 17–21 ms por
quadro (`DRA2_FRAME_STATS=1`, patch `0058`). `sample` na Lava Lake: programa VU1
41%, DMA/VIF/GIF 10%, código do jogo 13,5%, tradução gráfica 6%, IOP 4%.

- **PGO** (`tools/macos_pgo.sh`): compila instrumentado, joga três partidas
  sozinho (sem janela e mudo, com cópia do save) e recompila com o perfil
  ([Clang PGO](https://clang.llvm.org/docs/UsersManual.html#profile-guided-optimization)).
  O treino encerra o jogo com SIGTERM, então o build instrumentado leva
  `tools/pgo_flush.cpp`, que grava o perfil antes de sair. Lava Lake: de 17–21 ms
  (47–58 fps) para 13–16 ms (59–60 fps).
- **Texturas HD**: na arena das caldeiras, 13% da thread era o upload para a
  cópia da VRAM, um pixel por vez com o endereço recalculado. Agora a posição
  dentro da página vem de uma tabela, e o PSMT8 alinhado copia 64 bytes por vez
  com NEON (`runtime/parallel_gs/dra2_vram_upload.h`). Conferido contra o
  `vram_upload` do paraLLEl-GS em 400 uploads aleatórios por formato.
- `getenv` a cada programa VU1 (patch `0059`) e QoS de tempo real para a
  GameThread (patch `0060`,
  [recomendação da Apple](https://developer.apple.com/documentation/apple-silicon/tuning-your-code-s-performance-for-apple-silicon)).

## Resultado (2026-12-26, apps do Mac e do cartão refeitos com este build)

Partidas roteirizadas com quatro lutadores, sem janela:

| Arena | Antes | Depois | Trabalho por quadro |
| --- | --- | --- | --- |
| Lava Lake | 47–58 fps | 59,8–60 fps | 14–16 ms |
| Fábrica das caldeiras | 42–57 fps | 57–60 fps, quase sempre 60 | 14–17 ms |

## Próximos passos

- O usuário jogar: os testes foram todos sem janela.
- Se as arenas mais pesadas ainda caírem abaixo de 60: passar o processamento do
  GS para outra thread (o maior item que dá para tirar da GameThread).
- `processVIF1Data` (10% da thread) é o outro candidato.
- Em algumas telas de menu parte dos quadros chega a 20–28 ms (a média segue em
  60 fps). Já aparecia antes do NEON e do QoS; não investigado.
