#include <cstdio>
#include <cstring>

#include "version.h"

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "--version") == 0) {
    std::printf("sendspin-nad %s (sendspin-cpp %s)\n", SENDSPIN_NAD_VERSION, SENDSPIN_CPP_VERSION);
    return 0;
  }
  std::fprintf(stderr, "usage: sendspin-nad --version\n");
  return 2;
}
