# Controles, vibração e os efeitos sonoros que não tocavam

Continuação de [widescreen, resolução maior e som](2026-12-08-macos-widescreen-e-som.md).
Opções e estado em [docs/macos.md](../docs/macos.md).

## Efeitos sonoros descartados

Numa luta de teste de 130 s, 294 de 335 pedidos de som nunca ganhavam uma voz do
SPU2: golpes, pulos, passos e outros. O driver (`IOPHOOEY`) e a emulação do SPU2
não tinham culpa; o jogo desistia antes de enviar o comando.

O teste de audibilidade (`FUN_00389d80`) é `dist² < max²`, com o ouvinte em
`0x543ae0` (gravado por `FUN_00399018`). Os 294 pedidos tinham `max = FLT_MAX`,
usado como "sem limite". No R5900 não há NaN nem infinito: o expoente 255 é um
número comum e o estouro satura em `0x7FFFFFFF`
([ps2tek](https://israpps.github.io/ps2tek/PS2/EE/COP1Timers.html),
[FPU.cpp do PCSX2](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/FPU.cpp)).
`FLT_MAX²` satura nesse valor, que o processador do Mac lê como NaN, então o
`c.lt.s` dava falso. O upstream já emulava a aritmética (commit `eb8688b`), mas
as comparações, `MAX.S`, `MIN.S` e `CVT.W.S` ainda usavam as regras do
computador.

- Patch `0049`: comparações pela ordem sinal-magnitude do padrão de bits
  (expoente 0 vale zero); `MAX.S`/`MIN.S` do mesmo modo. O tradutor passou a
  emitir `FPU_MAX_S`/`FPU_MIN_S`, então o jogo foi traduzido de novo (420
  arquivos mudaram). O PCSX2 limita o expoente 255 antes de comparar; aqui
  seguimos o hardware.
- Patch `0050`: `CVT.W.S` arredondava para o mais próximo; o EE sempre trunca e
  satura o que não cabe. Isso muda contas do jogo inteiro, não só o som.

Pendente: `VMAX`/`VMINI` do VU0 ainda usam `_mm_max_ps` (aparecem em 2 arquivos
do jogo).

## Controles

- Patch `0048`: leitura pelo framework GameController do macOS (DualSense,
  DualShock 4, Xbox, Switch Pro, MFi) e vibração pelo Core Haptics, que o
  raylib não oferece. Até dois jogadores; o teclado continua valendo para o
  primeiro. `vibration` no `settings.txt` e `DRA2_VIBRATION`.
- Patch `0051`: mesmo com os motores ligados ao runtime, o jogo nunca pedia
  vibração. `FUN_003ed390` só a habilita se `scePadInfoAct` descrever os dois
  motores como um DualShock 2 (função, subfunção e tamanho: `1, 2, 0` e
  `1, 1, 1`), e o runtime respondia `1` a tudo. Valores conferidos no
  [PadDualshock2.cpp do PCSX2](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/SIO/Pad/PadDualshock2.cpp)
  e na [libpad do ps2sdk](https://github.com/ps2dev/ps2sdk/blob/master/ee/rpc/pad/src/libpad.c).

O mapeamento dos botões, direcionais e analógicos foi conferido com um controle
virtual (`controllerWithExtendedGamepad`).

## Testes

- `ps2x_tests`: 447 de 458 passam. As 11 falhas (10 de VU1 e a de
  `SifInitRpc`) acontecem também sem as mudanças de hoje (443 de 454).
- Os 51 patches aplicados sobre o `e563698` reproduzem exatamente o branch
  `dra2-patches`.
- Luta de 130 s com janela escondida e volume 0: 305 de 307 pedidos de som
  ganharam voz (os 2 restantes tinham volume -100), 317 `key on`, sem saturação
  e sem falhas de reprodução depois do início; 60 quadros/s, exceto ao carregar
  a fase e quando o adversário digivolveu (50-55).
- O jogo pediu vibração (motores desligados no teste) e um DualSense ligado foi
  reconhecido (`DualSense Wireless Controller (DualSense), vibration`).
- Uma segunda corrida, de 270 s, ficou lenta até parar. Todos os subsistemas
  ficaram cerca de 2x mais lentos por quadro ao mesmo tempo, como se o macOS
  tivesse rebaixado o processo escondido. Não confirmado; o fim de uma partida
  não foi testado depois da mudança no `CVT.W.S`.

## Próximos passos

- O jogo com o DualSense foi confirmado pelo usuário (2026-12-09). Falta
  confirmar a vibração e o som de ouvido.
- Levar uma partida até o fim e conferir a velocidade.
- `VMAX`/`VMINI` do VU0 com a ordem do PS2.
