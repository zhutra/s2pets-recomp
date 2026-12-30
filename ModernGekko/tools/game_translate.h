#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int s2pets_extract_disc(const char* image, const char* output);
int s2pets_translate_game(const char* program, const char* output, unsigned jobs);

#ifdef __cplusplus
}
#endif
