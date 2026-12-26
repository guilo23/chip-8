# CHIP-8 Emulator

[![CI](https://github.com/guilo23/chip-8/actions/workflows/ci.yml/badge.svg)](https://github.com/guilo23/chip-8/actions/workflows/ci.yml)

![Pong rodando no emulador](docs/pong.gif)

Um emulador de CHIP-8 escrito em C17 com SDL2 — vídeo, áudio e teclado.
Implementa o conjunto completo de instruções originais do CHIP-8 (`0x0` a `0xF`),
incluindo timers de delay/som a 60 Hz e beep por onda quadrada gerada em tempo real.

## Recursos

- Todas as 35 instruções do CHIP-8 original
- Display 64×32 com fator de escala configurável e contorno de pixel
- Fade de pixels (interpolação linear de cor) para suavizar o flicker típico do CHIP-8
- Áudio: onda quadrada de 440 Hz com volume ajustável em tempo de execução
- Loop travado em ~60 FPS com 500 instruções por segundo (padrão)
- Pausar, resetar e ajustar parâmetros sem sair do emulador

## Dependências

- GCC (ou outro compilador C compatível com C17)
- SDL2 (com `sdl2-config` disponível no `PATH`)

Arch Linux:

```sh
sudo pacman -S sdl2 gcc make
```

Debian/Ubuntu:

```sh
sudo apt install libsdl2-dev build-essential
```

## Compilando

```sh
make
```

Gera o executável `chip8` na raiz do projeto. As flags usadas são
`-std=c17 -Wall -Wextra -Werror`.

## Executando

```sh
./chip8 <caminho-da-rom>
```

Exemplos com as ROMs incluídas em `rom/`:

```sh
./chip8 rom/PONG
./chip8 rom/TETRIS
./chip8 "rom/IBM Logo.ch8"
./chip8 rom/test_opcode.ch8     # suíte de teste de opcodes
```

O alvo `make run` compila e executa forçando `SDL_VIDEODRIVER=x11`
(útil em sessões Wayland sem suporte nativo no SDL).

### Opções de linha de comando

| Opção | Descrição | Padrão |
| --- | --- | --- |
| `--scale-factor <n>` | Multiplicador de resolução da janela (64×32 × n) | `20` |

## Controles

O teclado hexadecimal do CHIP-8 é mapeado para o bloco esquerdo do teclado:

```
 CHIP-8            Teclado
1 2 3 C            1 2 3 4
4 5 6 D    ->      Q W E R
7 8 9 E            A S D F
A 0 B F            Z X C V
```

Teclas do emulador:

| Tecla | Ação |
| --- | --- |
| `Espaço` | Pausar / retomar |
| `=` | Resetar a ROM atual |
| `J` / `K` | Diminuir / aumentar a taxa de fade dos pixels |
| `O` / `P` | Diminuir / aumentar o volume |
| `Esc` | Sair |

## Configuração padrão

| Parâmetro | Valor |
| --- | --- |
| Resolução | 64×32 (escala 20×) |
| Cor de frente / fundo | `0xFFFFFFFF` / `0x000000FF` |
| Instruções por segundo | 500 |
| Frequência do beep | 440 Hz |
| Taxa de amostragem | 44100 Hz |
| Volume | 3000 |

Esses valores ficam em `set_config_from_args()` em `chip8.c`.

## Estrutura

```
chip8.c       # emulador completo (SDL, CPU, display, áudio, input)
makefile      # alvos: all, run
rom/          # ROMs de teste e jogos
```

## Limitações

- Não há testes automáticos de instruções. A conferência é feita com as ROMs de
  teste, como `rom/test_opcode.ch8`. O CI só garante que o projeto compila.
- As extensões SUPER-CHIP e XO-CHIP não são suportadas.

## Licença

O código está sob a licença [MIT](LICENSE). As ROMs em `rom/` pertencem aos
seus respectivos autores e estão incluídas apenas para testes.
