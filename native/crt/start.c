typedef void (*InitFunction)(void);

extern InitFunction __init_array_start[];
extern InitFunction __init_array_end[];

int main(void);

void rnx_start(void) {
  for (InitFunction* init = __init_array_start; init < __init_array_end; init++) (*init)();
  main();
}
