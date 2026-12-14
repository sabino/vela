// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "client.h"
#include <time.h>
enum { OP_KEEP = 64, OP_FOLLOW = 32 };
typedef struct {
  OpVideo video;
  int64_t position_ms;
} OpResume;
typedef struct {
  OpVideo saved[OP_KEEP], channels[OP_FOLLOW];
  OpResume watched[OP_KEEP];
  int nsaved, nchannels, nwatched, quality;
  bool private_mode, autoplay, locked;
  char salt[33], pin_hash[65];
  int failures;
  int64_t next_try;
} OpLibrary;
bool op_restore(OpLibrary *library);
bool op_store(const OpLibrary *library);
int op_saved(const OpLibrary *library, const char *id);
int op_followed(const OpLibrary *library, const char *channel);
void op_toggle_saved(OpLibrary *library, const OpVideo *video);
void op_toggle_channel(OpLibrary *library, const OpVideo *video);
int64_t op_resume(const OpLibrary *library, const char *id);
void op_remember(OpLibrary *library, const OpVideo *video, int64_t pos,
                 int64_t duration);
void op_forget(OpLibrary *library, const char *id);
bool op_set_pin(OpLibrary *library, const char *pin);
bool op_check_pin(OpLibrary *library, const char *pin, time_t now);
