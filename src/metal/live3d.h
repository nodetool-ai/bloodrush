#pragma once
// Linux native 3D hosts: load a private Blood cdylib generation, then let
// the game validate and stage its own state before committing at a tick
// boundary.
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  void *active;
  char last[4096];
} Live3D;

static void *live3dOpen(const char *path) {
  void *mod = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!mod)
    fprintf(stderr, "live3d: %s\n", dlerror());
  return mod;
}

static bool live3dBind(void *mod, const char *name, void *target) {
  void *symbol = dlsym(mod, name);
  if (!symbol) {
    fprintf(stderr, "live3d: missing %s\n", name);
    return false;
  }
  memcpy(target, &symbol, sizeof symbol);
  return true;
}

// The watcher publishes immutable paths via atomic rename. Never reopen a
// previously attempted generation. The callback must leave old state intact
// on rejection and release its old handles before returning success.
static bool live3dPoll(Live3D *host, const char *manifest,
                       bool (*stage)(void *)) {
  FILE *file = fopen(manifest, "r");
  if (!file)
    return false;
  char path[sizeof host->last];
  bool valid = fgets(path, sizeof path, file) && strchr(path, '\n');
  fclose(file);
  if (!valid)
    return false;
  path[strcspn(path, "\n")] = 0;
  if (!*path || !strcmp(host->last, path))
    return false;
  strcpy(host->last, path);
  void *candidate = live3dOpen(path);
  if (!candidate || !stage(candidate)) {
    if (candidate)
      dlclose(candidate);
    fprintf(stderr, "live3d: rejected %s; continuing previous build\n", path);
    return false;
  }
  dlclose(host->active);
  host->active = candidate;
  fprintf(stderr, "live3d: installed %s\n", path);
  return true;
}
