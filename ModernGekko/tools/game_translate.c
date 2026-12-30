#include "game_translate.h"

#include "app/cli.h"
#include "app/paths.h"
#include "app/pipeline.h"
#include "frontend/container/disc_extract.h"
#include "frontend/container/dol.h"

#include <stdio.h>

int s2pets_extract_disc(const char* image, const char* output)
{
  char* arguments[] = {"extract", "--native-only", (char*)image, (char*)output, NULL};
  return disc_extract_main(4, arguments);
}

int s2pets_translate_game(const char* program, const char* output, unsigned jobs)
{
  CliOptions options = {0};
  options.input_path = program;
  options.output_arg = output;
  options.title_id_arg = "generated";
  options.llvm_targets = "host";
  options.cpu = DOLRECOMP_CPU_GEKKO;
  options.cpu_explicit = 1;
  options.backend = DOLRECOMP_BACKEND_C;
  options.gamecube_mode = 1;
  options.jobs = jobs;

  char path[1200];
  DOLFile dol;
  if (!build_gamecube_output_path(output, path, sizeof(path)) || !dol_load(&dol, program))
    return 1;
  dol_print_info(&dol, "GameCube DOL");
  const int done = emit_dol_split(&dol, path, options.cpu, options.jobs, 1, NULL, &options);
  dol_free(&dol);
  return done ? 0 : 1;
}
