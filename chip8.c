#include "SDL.h"
#include "SDL_audio.h"
#include "SDL_events.h"
#include "SDL_keycode.h"
#include "SDL_platform.h"
#include "SDL_rect.h"
#include "SDL_render.h"
#include "SDL_timer.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  SDL_Window *window;
  SDL_Renderer *renderer;
  SDL_AudioSpec want, have;
  SDL_AudioDeviceID dev;
} sdl_t;
// emulator configurations
typedef struct {
  uint32_t window_width;
  uint32_t window_height;
  uint32_t fg_color;
  uint32_t bg_color;
  uint32_t scale_factor;
  bool pixels_outlines;
  uint32_t insts_per_second;
  uint32_t square_wave_freq;
  uint32_t audio_sample_rate;
  uint16_t volume;
  float color_learp_rate;
} config_t;
// emulator states
typedef enum {
  QUIT,
  RUNNING,
  PAUSED,
} emulator_state_t;
// CHIP8 Instructions format
typedef struct {
  uint16_t opcode;
  uint16_t NNN;
  uint16_t NN;
  uint8_t N;
  uint8_t X;
  uint8_t Y;
} instructions_t;
// Emulator objects
typedef struct {
  emulator_state_t state;
  uint8_t ram[4096];
  bool display[64 * 32];          // Emulate original CHIP* resolution pixels
  uint32_t pixels_color[64 * 32]; // pixel colors to draw
  uint16_t stack[12];             // sub rotine stack
  uint16_t *stack_ptr;
  uint8_t V[16];       // data register V0 VF
  uint16_t I;          // Index Register
  uint16_t PC;         // Program Counter
  uint8_t delay_timer; // Drecements at 60 hz when >0
  uint8_t sound_timer; // Drecements at 60hz and plays tone when >0
  bool keypad[16];
  const char *room_name;
  instructions_t inst;
  bool drawn;
} chip8_t;
uint32_t color_lerp(const uint32_t starting_color, const uint32_t end_color,
                    const float t) {
  const uint8_t s_r = (starting_color >> 24) & 0xFF;
  const uint8_t s_g = (starting_color >> 16) & 0xFF;
  const uint8_t s_b = (starting_color >> 8) & 0xFF;
  const uint8_t s_a = (starting_color >> 0) & 0xFF;

  const uint8_t e_r = (end_color >> 24) & 0xFF;
  const uint8_t e_g = (end_color >> 16) & 0xFF;
  const uint8_t e_b = (end_color >> 8) & 0xFF;
  const uint8_t e_a = (end_color >> 0) & 0xFF;

  const uint8_t ret_r = ((1 - t) * s_r) + (t * e_r);
  const uint8_t ret_g = ((1 - t) * s_g) + (t * e_g);
  const uint8_t ret_b = ((1 - t) * s_b) + (t * e_b);
  const uint8_t ret_a = ((1 - t) * s_a) + (t * e_a);

  return (ret_r << 24) | (ret_g << 16) | (ret_b << 8) | ret_a;
}

void audio_callback(void *userdata, uint8_t *stream, int len) {
  config_t *config = (config_t *)userdata;

  int16_t *audio_data = (int16_t *)stream;
  static int32_t running_sample_index = 0;
  const int32_t square_wave_freq =
      config->audio_sample_rate / config->square_wave_freq;
  const int32_t half_square_wave_period = square_wave_freq / 2;

  for (int i = 0; i < len / 2; i++) {
    audio_data[i] = ((running_sample_index++ / half_square_wave_period) % 2)
                        ? config->volume
                        : -config->volume;
  }
}

bool init_sdl(sdl_t *sdl, config_t *config) {
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
    SDL_Log("Could not initialize SDL subsystems! %s\n", SDL_GetError());
    return false;
  }
  sdl->window = SDL_CreateWindow(
      "CHIP8 Emulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
      config->window_width * config->scale_factor,
      config->window_height * config->scale_factor, 0);
  if (!sdl->window) {
    SDL_Log("Could not Create SDL Window %s", SDL_GetError());
    return false;
  }

  sdl->renderer = SDL_CreateRenderer(sdl->window, -1, 0);
  if (!sdl->renderer) {
    SDL_Log("Could not Create SDL Renderer %s\n", SDL_GetError());
    return false;
  }

  sdl->want = (SDL_AudioSpec){
      .freq = 44100,
      .format = AUDIO_S16LSB,
      .channels = 1,
      .samples = 4096,
      .callback = audio_callback,
      .userdata = config,
  };

  sdl->dev = (SDL_OpenAudioDevice(NULL, 0, &sdl->want, &sdl->have,
                                  SDL_AUDIO_ALLOW_ANY_CHANGE));

  if (sdl->dev == 0) {
    SDL_Log("Could not Create SDL Audio DEvice %s\n", SDL_GetError());
    return false;
  }
  if ((sdl->want.format != sdl->have.format ||
       sdl->want.channels != sdl->have.channels)) {
    SDL_Log("Could not get audio spec  %s\n", SDL_GetError());
    return false;
  }

  return true; // success
}
// set up emulator configurations from passed arguments
bool set_config_from_args(config_t *config, const int argc, char **argv) {
  // set default:
  *config = (config_t){.window_width = 64,  // chip-8 original x resolution
                       .window_height = 32, // chip-8 original y resolution
                       .fg_color = 0xFFFFFFFF,
                       .bg_color = 0x000000FF,
                       .scale_factor = 20,
                       .pixels_outlines = true,
                       .insts_per_second = 500,
                       .square_wave_freq = 440,
                       .audio_sample_rate = 44100,
                       .volume = 3000,
                       .color_learp_rate = 1.0};

  // override defaults configs from passed arguments
  for (int i = 1; i < argc; i++) {
    (void)argv[i];
    if (strncmp(argv[i], "--scale-factor", strlen("--scale-factor")) == 0) {
      i++;
      config->scale_factor = (uint32_t)strtol(argv[i], NULL, 10);
    }
  }
  return true;
}
void update_screen(const sdl_t sdl, config_t config, chip8_t *chip8) {
  SDL_Rect rect = {
      .x = 0, .y = 0, .w = config.scale_factor, .h = config.scale_factor};
  // const uint8_t fg_r = (config.fg_color >> 24) & 0xFF;
  // const uint8_t fg_g = (config.fg_color >> 16) & 0xFF;
  // const uint8_t fg_b = (config.fg_color >> 8) & 0xFF;
  // const uint8_t fg_a = (config.fg_color >> 0) & 0xFF;
  //
  const uint8_t bg_r = (config.bg_color >> 24) & 0xFF;
  const uint8_t bg_g = (config.bg_color >> 16) & 0xFF;
  const uint8_t bg_b = (config.bg_color >> 8) & 0xFF;
  const uint8_t bg_a = (config.bg_color >> 0) & 0xFF;

  for (uint32_t i = 0; i < sizeof chip8->display; i++) {
    rect.x = (i % config.window_width) * config.scale_factor;
    rect.y = (i / config.window_width) * config.scale_factor;
    if (chip8->display[i]) {
      if (chip8->pixels_color[i] != config.fg_color) {
        chip8->pixels_color[i] = color_lerp(
            chip8->pixels_color[i], config.fg_color, config.color_learp_rate);
      }
      const uint8_t r = (chip8->pixels_color[i] >> 24) & 0xFF;
      const uint8_t g = (chip8->pixels_color[i] >> 16) & 0xFF;
      const uint8_t b = (chip8->pixels_color[i] >> 8) & 0xFF;
      const uint8_t a = (chip8->pixels_color[i] >> 0) & 0xFF;

      SDL_SetRenderDrawColor(sdl.renderer, r, g, b, a);
      SDL_RenderFillRect(sdl.renderer, &rect);

      if (config.pixels_outlines) {
        SDL_SetRenderDrawColor(sdl.renderer, bg_r, bg_g, bg_b, bg_a);
        SDL_RenderDrawRect(sdl.renderer, &rect);
      }
    } else {
      if (chip8->pixels_color[i] != config.bg_color) {
        chip8->pixels_color[i] = color_lerp(
            chip8->pixels_color[i], config.bg_color, config.color_learp_rate);
      }
      const uint8_t r = (chip8->pixels_color[i] >> 24) & 0xFF;
      const uint8_t g = (chip8->pixels_color[i] >> 16) & 0xFF;
      const uint8_t b = (chip8->pixels_color[i] >> 8) & 0xFF;
      const uint8_t a = (chip8->pixels_color[i] >> 0) & 0xFF;

      SDL_SetRenderDrawColor(sdl.renderer, r, g, b, a);
      SDL_RenderFillRect(sdl.renderer, &rect);
    }
  }
  SDL_RenderPresent(sdl.renderer);
}
bool init_chip8(chip8_t *chip8, config_t *config, const char rom_name[]) {
  const uint32_t entry_point = 0x200;
  const uint8_t font[] = {
      0xF0, 0x90, 0x90, 0x90, 0xF0, // 0  11110000
      0x20, 0x60, 0x20, 0x20, 0x70, // 1  10010000
      0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2  10010000
      0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3  10010000
      0x90, 0x90, 0xF0, 0x10, 0x10, // 4  11110000
      0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
      0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
      0xF0, 0x10, 0x20, 0x40, 0x40, // 7
      0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
      0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
      0xF0, 0x90, 0xF0, 0x90, 0x90, // A
      0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
      0xF0, 0x80, 0x80, 0x80, 0xF0, // C
      0xE0, 0x90, 0x90, 0x90, 0xE0, // D
      0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
      0xF0, 0x80, 0xF0, 0x80, 0x80  // F

  };
  // Initialize entire chip8
  memset(chip8, 0, sizeof(chip8_t));
  // load Font
  memcpy(&chip8->ram[0], font, sizeof(font));
  //  load ROM
  FILE *rom = fopen(rom_name, "rb");
  if (!rom) {
    SDL_Log("Rom file %s is invalid or does not exist\n", rom_name);
    return false;
  }
  fseek(rom, 0, SEEK_END);
  const size_t rom_size = ftell(rom);
  const size_t max_size = sizeof chip8->ram - entry_point;
  rewind(rom);
  if (rom_size > max_size) {
    SDL_Log("Rom size maximum: %llu is exceded for %llu\n",
            (long long unsigned)max_size, (long long unsigned)rom_size);
    return false;
  }
  if (fread(&chip8->ram[entry_point], rom_size, 1, rom) != 1) {
    SDL_Log("could not read rom file %s\n", rom_name);
    return false;
  }

  fclose(rom);
  //  set CHIP8 machine defaults
  chip8->state = RUNNING;
  chip8->PC = entry_point;
  chip8->room_name = rom_name;
  chip8->stack_ptr = chip8->stack;
  memset(&chip8->pixels_color[0], config->bg_color, sizeof chip8->pixels_color);

  return true;
}

void final_cleanup(const sdl_t sdl) {
  SDL_DestroyRenderer(sdl.renderer);
  SDL_DestroyWindow(sdl.window);
  SDL_CloseAudioDevice(sdl.dev);
  SDL_Quit();
}
// clear screen / SDL window to background color
void clear_screen(sdl_t sdl, config_t config) {
  const uint8_t r = (config.bg_color >> 24) & 0xFF;
  const uint8_t g = (config.bg_color >> 16) & 0xFF;
  const uint8_t b = (config.bg_color >> 8) & 0xFF;
  const uint8_t a = (config.bg_color >> 0) & 0xFF;
  SDL_SetRenderDrawColor(sdl.renderer, r, g, b, a);
  SDL_RenderClear(sdl.renderer);
}
void event_handle(chip8_t *chip8, config_t *config) {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    switch (event.type) {
    case SDL_QUIT:
      // Usuário clicou no X da janela, ou fez Ctrl+C tratado pelo SDL, etc.
      chip8->state = QUIT;
      exit(EXIT_FAILURE);
      return;

    case SDL_KEYDOWN:
      switch (event.key.keysym.sym) {
      case SDLK_ESCAPE:
        chip8->state = QUIT;
        exit(EXIT_FAILURE);
        return;
      case SDLK_SPACE:
        if (chip8->state == RUNNING) {
          chip8->state = PAUSED;
          puts("=====PAUSED======");
        } else {
          chip8->state = RUNNING;
        }
        return;
      case SDLK_EQUALS:
        init_chip8(chip8, config, chip8->room_name);
        break;
      case SDLK_j:
        if (config->color_learp_rate > 0.1) {
          config->color_learp_rate -= 0.1;
        }
        break;
      case SDLK_k:
        if (config->color_learp_rate < 1.0) {
          config->color_learp_rate += 0.1;
        }
        break;
      case SDLK_o:
        if (config->volume > 0) {
          config->volume -= 500;
        }
        break;
      case SDLK_p:
        if (config->volume < INT16_MAX) {
          config->volume += 500;
        }
        break;

      case SDLK_1:
        chip8->keypad[0x1] = true;
        break;
      case SDLK_2:
        chip8->keypad[0x2] = true;
        break;
      case SDLK_3:
        chip8->keypad[0x3] = true;
        break;
      case SDLK_4:
        chip8->keypad[0xC] = true;
        break;

      case SDLK_q:
        chip8->keypad[0x4] = true;
        break;
      case SDLK_w:
        chip8->keypad[0x5] = true;
        break;
      case SDLK_e:
        chip8->keypad[0x6] = true;
        break;
      case SDLK_r:
        chip8->keypad[0xD] = true;
        break;

      case SDLK_a:
        chip8->keypad[0x7] = true;
        break;
      case SDLK_s:
        chip8->keypad[0x8] = true;
        break;
      case SDLK_d:
        chip8->keypad[0x9] = true;
        break;
      case SDLK_f:
        chip8->keypad[0xE] = true;
        break;

      case SDLK_z:
        chip8->keypad[0xA] = true;
        break;
      case SDLK_x:
        chip8->keypad[0x0] = true;
        break;
      case SDLK_c:
        chip8->keypad[0xB] = true;
        break;
      case SDLK_v:
        chip8->keypad[0xF] = true;
        break;

      default:
        break;
      }
      break;
    case SDL_KEYUP:
      switch (event.key.keysym.sym) {
      case SDLK_1:
        chip8->keypad[0x1] = false;
        break;
      case SDLK_2:
        chip8->keypad[0x2] = false;
        break;
      case SDLK_3:
        chip8->keypad[0x3] = false;
        break;
      case SDLK_4:
        chip8->keypad[0xC] = false;
        break;

      case SDLK_q:
        chip8->keypad[0x4] = false;
        break;
      case SDLK_w:
        chip8->keypad[0x5] = false;
        break;
      case SDLK_e:
        chip8->keypad[0x6] = false;
        break;
      case SDLK_r:
        chip8->keypad[0xD] = false;
        break;

      case SDLK_a:
        chip8->keypad[0x7] = false;
        break;
      case SDLK_s:
        chip8->keypad[0x8] = false;
        break;
      case SDLK_d:
        chip8->keypad[0x9] = false;
        break;
      case SDLK_f:
        chip8->keypad[0xE] = false;
        break;

      case SDLK_z:
        chip8->keypad[0xA] = false;
        break;
      case SDLK_x:
        chip8->keypad[0x0] = false;
        break;
      case SDLK_c:
        chip8->keypad[0xB] = false;
        break;
      case SDLK_v:
        chip8->keypad[0xF] = false;
        break;

      default:
        break;
      }
    default:
      break;
    }
  }
}
// CHIP8 Instructions
void emulate_instruction(chip8_t *chip8, config_t config) {
  chip8->inst.opcode = chip8->ram[chip8->PC] << 8 | chip8->ram[chip8->PC + 1];
  chip8->PC += 2;
  chip8->inst.NNN = chip8->inst.opcode & 0x0FFF;
  chip8->inst.NN = chip8->inst.opcode & 0x0FF;
  chip8->inst.N = chip8->inst.opcode & 0X0F;
  chip8->inst.X = (chip8->inst.opcode >> 8) & 0x0F;
  chip8->inst.Y = (chip8->inst.opcode >> 4) & 0x0F;

  switch ((chip8->inst.opcode >> 12) & 0x0F) {
  case 0x00:
    if (chip8->inst.NN == 0XE0) {
      memset(&chip8->display[0], false, sizeof chip8->display);
    } else if (chip8->inst.NN == 0xEE) {
      // 0x00EE: Return from subroutine
      chip8->PC = *--chip8->stack_ptr;
    }
    break;

  case 0x01:
    // 0x1NNN: Jump to NNN
    chip8->PC = chip8->inst.NNN;
    break;

  case 0x02:
    // 0x2NNN: Call subroutine at NNN
    *chip8->stack_ptr++ = chip8->PC;
    chip8->PC = chip8->inst.NNN;
    break;

  case 0x03:
    if (chip8->V[chip8->inst.X] == chip8->inst.NN) {
      chip8->PC += 2;
    }
    break;

  case 0x04:
    if (chip8->V[chip8->inst.X] != chip8->inst.NN) {
      chip8->PC += 2;
    }
    break;

  case 0x05:
    if (chip8->inst.N != 0) {
      break;
    }
    if (chip8->V[chip8->inst.X] == chip8->V[chip8->inst.Y]) {
      chip8->PC += 2;
    }
    break;

  case 0x06:
    chip8->V[chip8->inst.X] = chip8->inst.NN;
    break;

  case 0x07:
    // 0x7XNN: Vx += NN (sem afetar a flag de carry)
    chip8->V[chip8->inst.X] += chip8->inst.NN;
    break;

  case 0x08:
    switch (chip8->inst.N) {
    case 0:
      chip8->V[chip8->inst.X] = chip8->V[chip8->inst.Y];
      break;
    case 1:
      chip8->V[chip8->inst.X] |= chip8->V[chip8->inst.Y];
      break;
    case 2:
      chip8->V[chip8->inst.X] &= chip8->V[chip8->inst.Y];
      break;
    case 3:
      chip8->V[chip8->inst.X] ^= chip8->V[chip8->inst.Y];
      break;
    case 4:
      // ADD com carry: precisa zerar VF quando NÃO estoura
      if ((uint16_t)chip8->V[chip8->inst.X] + chip8->V[chip8->inst.Y] > 255) {
        chip8->V[0x0F] = 1;
      } else {
        chip8->V[0x0F] = 0;
      }
      chip8->V[chip8->inst.X] += chip8->V[chip8->inst.Y];
      break;
    case 5:
      // SUB com borrow: idem, precisa do else
      if (chip8->V[chip8->inst.Y] <= chip8->V[chip8->inst.X]) {
        chip8->V[0x0F] = 1;
      } else {
        chip8->V[0x0F] = 0;
      }
      chip8->V[chip8->inst.X] -= chip8->V[chip8->inst.Y];
      break;
    case 6:
      chip8->V[0xF] = chip8->V[chip8->inst.X] & 1;
      chip8->V[chip8->inst.X] >>= 1;
      break;
    case 7:
      if (chip8->V[chip8->inst.X] < chip8->V[chip8->inst.Y]) {
        chip8->V[0x0F] = 1;
      } else {
        chip8->V[0x0F] = 0;
      }
      chip8->V[chip8->inst.X] =
          chip8->V[chip8->inst.Y] - chip8->V[chip8->inst.X];
      break;
    case 0xE:
      // faltava normalizar VF (0/1) E fazer o shift em si
      chip8->V[0xF] = (chip8->V[chip8->inst.X] & 0x80) >> 7;
      chip8->V[chip8->inst.X] <<= 1;
      break;
    default:
      break;
    }
    break;

  case 0x09:
    // 9XY0: bug era comparar com V[V[Y]] em vez de V[Y]
    if (chip8->V[chip8->inst.X] != chip8->V[chip8->inst.Y]) {
      chip8->PC += 2;
    }
    break;

  case 0x0A:
    chip8->I = chip8->inst.NNN;
    break;

  case 0x0B:
    chip8->PC = chip8->V[0] + chip8->inst.NNN;
    break;

  case 0x0C:
    chip8->V[chip8->inst.X] = (rand() % 256) & chip8->inst.NN;
    break;

  case 0x0D: {
    uint8_t X_coord = chip8->V[chip8->inst.X] % config.window_width;
    uint8_t Y_coord = chip8->V[chip8->inst.Y] % config.window_height;
    const uint8_t orig_X = X_coord;
    chip8->V[0xF] = 0;
    for (uint8_t i = 0; i < chip8->inst.N; i++) {
      const uint8_t sprite_data = chip8->ram[chip8->I + i];
      X_coord = orig_X;
      for (int j = 7; j >= 0; j--) {
        bool *pixel = &chip8->display[Y_coord * config.window_width + X_coord];
        const bool sprite_bit = (sprite_data & (1 << j)) != 0;
        if (sprite_bit && *pixel) {
          chip8->V[0xF] = 1;
        }
        *pixel ^= sprite_bit;
        if (++X_coord >= config.window_width)
          break;
      }
      if (++Y_coord >= config.window_height)
        break;
    }
    chip8->drawn = true;
    break;
  }

  case 0x0E:
    // faltava a condição de fato: antes o PC sempre avançava
    if (chip8->inst.NN == 0x9E) {
      if (chip8->keypad[chip8->V[chip8->inst.X]]) {
        chip8->PC += 2;
      }
    } else if (chip8->inst.NN == 0xA1) {
      if (!chip8->keypad[chip8->V[chip8->inst.X]]) {
        chip8->PC += 2;
      }
    }
    break;

  case 0x0F:
    switch (chip8->inst.NN) {
    case 0x0A: {
      // Fx0A: bloqueia execução até uma tecla ser pressionada
      bool any_key_pressed = false;
      for (uint8_t i = 0; i < sizeof chip8->keypad; i++) {
        if (chip8->keypad[i]) {
          chip8->V[chip8->inst.X] = i;
          any_key_pressed = true;
          break;
        }
      }
      if (!any_key_pressed) {
        chip8->PC -= 2; // repete a instrução no próximo ciclo
      }
      break;
    }
    case 0x07:
      chip8->V[chip8->inst.X] = chip8->delay_timer;
      break;
    case 0x15:
      chip8->delay_timer = chip8->V[chip8->inst.X];
      break;
    case 0x18:
      chip8->sound_timer = chip8->V[chip8->inst.X];
      break;
    case 0x1E:
      chip8->I += chip8->V[chip8->inst.X];
      break;
    case 0x29:
      chip8->I = chip8->V[chip8->inst.X] * 5;
      break;
    case 0x33: {
      uint8_t bcd = chip8->V[chip8->inst.X];
      chip8->ram[chip8->I + 2] = bcd % 10;
      bcd /= 10;
      chip8->ram[chip8->I + 1] = bcd % 10;
      bcd /= 10; // faltava essa divisão antes de gravar a centena
      chip8->ram[chip8->I] = bcd;
      break;
    }
    case 0x55:
      for (uint8_t i = 0; i <= chip8->inst.X; i++) {
        chip8->ram[chip8->I + i] = chip8->V[i];
      }
      break;
    case 0x65:
      for (uint8_t i = 0; i <= chip8->inst.X; i++) {
        chip8->V[i] = chip8->ram[chip8->I + i];
      }
      break;
    default:
      break;
    }
    break;

  default:
    break;
  }
}
void update_timers(const sdl_t sdl, chip8_t *chip8) {
  if (chip8->delay_timer > 0) {
    chip8->delay_timer--;
  }

  if (chip8->sound_timer > 0) {
    chip8->sound_timer--;
    if (sdl.dev > 0) {
      SDL_PauseAudioDevice(sdl.dev, 0); // Unpause (Toca o som)
    }
  } else {
    if (sdl.dev > 0) {
      SDL_PauseAudioDevice(sdl.dev, 1); // Pause (Muta o som)
    }
  }
}
int main(int argc, char **argv) {
  // message for usage user
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <rom_name>\n", argv[0]);
    exit(EXIT_FAILURE);
  }

  config_t config = {0};
  if (!set_config_from_args(&config, argc, argv))
    exit(EXIT_FAILURE);

  // Initialize SDL
  sdl_t sdl = {0};
  if (!init_sdl(&sdl, &config))
    exit(EXIT_FAILURE);

  char *rom_name = argv[1];
  // initialize chip8 machine
  chip8_t chip8 = {0};
  if (!init_chip8(&chip8, &config, rom_name))
    exit(EXIT_FAILURE);

  // Main Emulator
  while (true) {
    // Get Time();
    // Emulate CHI8 Instructions
    uint64_t before_frame = SDL_GetPerformanceCounter();
    for (uint32_t i = 0; i < config.insts_per_second / 60; i++) {
      emulate_instruction(&chip8, config);
    }
    uint64_t after_frame = SDL_GetPerformanceCounter();
    // Get_Time() elapsed since last get_time();
    // handle input
    double time_elapsed = (double)((after_frame - before_frame) * 1000) /
                          SDL_GetPerformanceFrequency();

    SDL_Delay(16.67f > time_elapsed ? 16.67f - time_elapsed : 0);

    event_handle(&chip8, &config);
    if (chip8.state == PAUSED)
      continue;

    // Delay for 60HZ
    // Initial scren clear to back
    clear_screen(sdl, config);
    update_screen(sdl, config, &chip8);
    update_timers(sdl, &chip8);
  }

  // Final Cleanup
  final_cleanup(sdl);

  exit(EXIT_SUCCESS);
}
