add_library(darkstar_warnings INTERFACE)
target_compile_options(darkstar_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wold-style-cast -Wnon-virtual-dtor
  -Wimplicit-fallthrough -Wnull-dereference -Wdouble-promotion -Werror)
