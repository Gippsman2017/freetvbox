#include <stdio.h>
#include <stdlib.h>
#include "picture_maker.h"

int main(int argc, char **argv) {
  if (argc != 5) return 2;
  return picture_maker_main(argv[1], argv[2], atoi(argv[3]), atoi(argv[4]));
}
